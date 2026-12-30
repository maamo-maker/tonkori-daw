#pragma once

#include <JuceHeader.h>
#include "FrequencyColour.h"

namespace te = tracktion;

/*  Frequency-coloured waveforms, as in Samplitude / Sequoia.

    Each source file is analysed once in the background: every 1024 samples, eight band levels
    (20-60-150-400 Hz-1-2.5-6-12-22 kHz), the level and the spectral flatness are stored
    (about 11 bytes per segment). The waveform is then drawn in narrow strips, each in the
    colour of the audio under it.

      Comparisonics: the colour of the dominant frequency region, blue for sub-bass, magenta for
        bass, red for lows, orange for low mids, then yellow, green and cyan up to white for air
        (Comparisonics Corp.'s US patent 6,184,898 expired in 2018);
      WaveColor (pitch): hue from the spectral centre, low = red, mid = green, high = blue, with
        saturation from tonality, so noise looks grey and tones look vivid (Sequoia 2025).

    Find Similar Sound compares the band-and-level signature of a stretch of audio with every
    other place in the session (the expired patent's navigation idea, and Sequoia's WaveColor
    audio search). */

namespace tonkori::ui::spectral
{
    struct Analysis
    {
        double hopSeconds = 1024.0 / 48000.0;
        std::vector<Segment> segments;
        std::atomic<bool> complete { false };

        const Segment* at (double sourceSeconds) const
        {
            if (! complete || segments.empty() || sourceSeconds < 0) return nullptr;
            const auto i = (size_t) (sourceSeconds / hopSeconds);
            return i < segments.size() ? &segments[i] : nullptr;
        }
    };

    //==============================================================================
    enum class Mode { trackColour, comparisonics, waveColor };

    inline juce::Colour colourFor (const Segment& s, Mode mode)
    {
        if (s.level < 30) return juce::Colour (0xff6a7080);     // near silence: neutral grey
        const double pos = spectralPosition (s);
        if (mode == Mode::comparisonics) return lerpPalette (regionColours(), pos);
        // WaveColor: red -> green -> blue by pitch, saturation by tonality
        const float hue = (float) juce::jmap (pos, 0.0, 7.0, 0.0, 0.66);
        const float sat = juce::jmap ((float) s.flatness, 0.0f, 255.0f, 0.95f, 0.15f);
        return juce::Colour::fromHSV (hue, sat, 0.95f, 1.0f);
    }

    //==============================================================================
    /** Analyses one file (background thread). */
    inline void analyse (juce::AudioFormatReader& reader, Analysis& out, std::function<bool()> shouldStop)
    {
        constexpr int hop = 1024, size = Measurer::size;
        const double fs = reader.sampleRate > 0 ? reader.sampleRate : 48000.0;
        out.hopSeconds = hop / fs;
        const auto total = reader.lengthInSamples;
        const int numSegs = (int) ((total + hop - 1) / hop);
        std::vector<Segment> segs ((size_t) juce::jmax (0, numSegs));
        Measurer measurer; measurer.setRate (fs);

        // (every channel: a field recorder's file or a film's stem may have nothing on its first two, and was grey)
        const int nch = juce::jmax (1, (int) reader.numChannels);
        juce::AudioBuffer<float> buf (nch, size);
        const float part = nch > 1 ? 0.5f : 1.0f;

        for (int s = 0; s < numSegs; ++s)
        {
            if ((s & 63) == 0 && shouldStop && shouldStop()) return;
            const juce::int64 start = (juce::int64) s * hop - (size - hop) / 2;
            buf.clear();
            reader.read (&buf, 0, size, start, true, nch > 1);
            segs[(size_t) s] = measurer.measure ([&] (int i) { float v = 0.0f; for (int c = 0; c < nch; ++c) v += buf.getSample (c, i); return v * part; });
        }
        out.segments = std::move (segs);
        out.complete = true;
    }

    //==============================================================================
    /** The analysis of each file drawn. The drawing never waits for the disk: whether the file is there, and whether it has
        changed, is asked on a thread of its own every few seconds while it is drawn. (A session on a disk that had gone to
        sleep froze the interface for as long as the disk took to wake, 10 to 16 s, at the first waveform drawn.) */
    class Cache : public juce::ChangeBroadcaster, private juce::AsyncUpdater
    {
    public:
        explicit Cache (te::Engine& e) : engine (e) {}
        ~Cache() override { stopping = true; pool.removeAllJobs (true, 30000); cancelPendingUpdate(); }

        /** The interface's: what is known of the file now. Nothing until it has been read once; a change message follows.
            passing: a file made for playing (a stretched clip's), one of many while a clip is trimmed; forgotten a minute after it
            was last drawn. */
        std::shared_ptr<Analysis> get (const juce::File& f, bool passing = false)
        {
            auto& known = files[f.getFullPathName()];
            const double now = juce::Time::getMillisecondCounterHiRes();
            known.passing = passing; known.wanted = now;
            if (! known.asking && (known.asked == 0.0 || now - known.asked >= askAgainAfterMs))
            {
                known.asking = true;
                pool.addJob ([this, f, was = known.stamp]
                {
                    Answer a { f.getFullPathName(), stampOf (f), nullptr };
                    if (a.stamp != 0 && a.stamp != was)
                    {
                        a.analysis = std::make_shared<Analysis>();
                        std::unique_ptr<juce::AudioFormatReader> reader (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
                        if (reader != nullptr) analyse (*reader, *a.analysis, [this] { return stopping.load(); });
                    }
                    { const juce::ScopedLock sl (lock); answers.push_back (std::move (a)); }
                    triggerAsyncUpdate();
                });
            }
            return known.analysis;
        }

        /** A finished analysis, by file (for searching the session). */
        std::shared_ptr<Analysis> find (const juce::File& f)
        {
            if (auto it = files.find (f.getFullPathName()); it != files.end() && it->second.analysis != nullptr && it->second.analysis->complete) return it->second.analysis;
            return {};
        }

        /** When a file was last changed; 0 when it is not there. Asked away from the interface. (The tests put a slow disk here.) */
        std::function<juce::int64 (const juce::File&)> stampOf = [] (const juce::File& f) { return f.existsAsFile() ? juce::jmax ((juce::int64) 1, f.getLastModificationTime().toMilliseconds()) : 0; };
        double askAgainAfterMs = 5000.0, passingForMs = 60000.0;
        int filesKnown() const { return (int) files.size(); }

    private:
        struct Known { std::shared_ptr<Analysis> analysis; juce::int64 stamp = 0; double asked = 0.0; bool asking = false, passing = false; double wanted = 0.0; };
        struct Answer { juce::String path; juce::int64 stamp; std::shared_ptr<Analysis> analysis; };
        te::Engine& engine;
        std::map<juce::String, Known> files;                 // (the interface's own)
        juce::CriticalSection lock;
        std::vector<Answer> answers;
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (2) };
        std::atomic<bool> stopping { false };

        void handleAsyncUpdate() override
        {
            std::vector<Answer> in;
            { const juce::ScopedLock sl (lock); in.swap (answers); }
            bool news = false;
            for (auto& a : in)
            {
                auto& known = files[a.path];
                known.asking = false;
                known.asked = juce::Time::getMillisecondCounterHiRes();
                if (a.stamp == known.stamp) continue;
                known.stamp = a.stamp;
                known.analysis = a.analysis;                 // (none when the file is gone)
                news = true;
            }
            for (auto i = files.begin(); i != files.end();)
                if (i->second.passing && ! i->second.asking && juce::Time::getMillisecondCounterHiRes() - i->second.wanted > passingForMs) i = files.erase (i); else ++i;
            if (news) sendChangeMessage();
        }
    };

    //==============================================================================
    /** Distance between two runs of segments: spectral shape (level-independent) and level contour. */
    inline double distance (const std::vector<Segment>& a, size_t ia, const std::vector<Segment>& b, size_t ib, size_t len)
    {
        double d = 0;
        for (size_t k = 0; k < len; ++k)
        {
            const auto& x = a[ia + k];
            const auto& y = b[ib + k];
            double mx = 0, my = 0;
            for (int i = 0; i < numBands; ++i) { mx += x.band[(size_t) i]; my += y.band[(size_t) i]; }
            mx /= numBands; my /= numBands;
            double shape = 0;
            for (int i = 0; i < numBands; ++i) shape += std::abs ((x.band[(size_t) i] - mx) - (y.band[(size_t) i] - my));
            d += shape / numBands + 0.5 * std::abs ((double) x.level - (double) y.level);
        }
        return d / (double) len;
    }

    struct Match { juce::File file; double sourceStart = 0, sourceEnd = 0, score = 0; };

    /** Places in `files` that sound like [patternStart, patternEnd) of `patternFile`, best first.
        Score is 0-100 % similarity; matches overlapping a better one are dropped. */
    inline std::vector<Match> findSimilar (Cache& cache, const juce::File& patternFile, double patternStart, double patternEnd,
                                           const juce::Array<juce::File>& files, int maxResults = 40)
    {
        std::vector<Match> out;
        auto pa = cache.find (patternFile);
        if (pa == nullptr) return out;
        const size_t p0 = (size_t) juce::jmax (0.0, patternStart / pa->hopSeconds);
        const size_t len = (size_t) juce::jlimit (4.0, 400.0, (patternEnd - patternStart) / pa->hopSeconds);
        if (p0 + len > pa->segments.size()) return out;

        std::vector<std::pair<double, Match>> all;
        for (auto& f : files)
        {
            auto fa = cache.find (f);
            if (fa == nullptr || fa->segments.size() < len || std::abs (fa->hopSeconds - pa->hopSeconds) > 1e-9) continue;
            for (size_t i = 0; i + len <= fa->segments.size(); ++i)
            {
                if (f == patternFile && i + len > p0 && i < p0 + len) continue;     // the pattern itself
                if (fa->segments[i].level < 30 && fa->segments[i + len / 2].level < 30) continue;  // silence
                const double d = distance (pa->segments, p0, fa->segments, i, len);
                if (d < 3.6)   // 60 % similarity or better
                    all.push_back ({ d, { f, i * fa->hopSeconds, (i + len) * fa->hopSeconds, juce::jlimit (0.0, 100.0, 100.0 - d * 100.0 / 9.0) } });
            }
        }
        std::sort (all.begin(), all.end(), [] (auto& x, auto& y) { return x.first < y.first; });
        for (auto& [d, m] : all)
        {
            bool overlaps = false;
            for (auto& o : out)
                if (o.file == m.file && m.sourceStart < o.sourceEnd && o.sourceStart < m.sourceEnd) { overlaps = true; break; }
            if (! overlaps) out.push_back (m);
            if ((int) out.size() >= maxResults) break;
        }
        return out;
    }
}
