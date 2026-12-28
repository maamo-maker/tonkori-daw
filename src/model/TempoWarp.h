#pragma once
// Tempo map and warp: tempo detection (tempo and first beat), the session's tempo and metre,
// clips that follow the session tempo, and warp markers (manual, from transients, quantised).

#include <JuceHeader.h>
#include "util/ReadWhole.h"
#include "midi/AudioToMidi.h"
#include <rubberband/rubberband/RubberBandStretcher.h>

namespace te = tracktion;

namespace tonkori::tempo
{
    struct Estimate { double bpm = 0, firstBeat = 0, confidence = 0; };

    /** Onset strength (positive spectral flux, local mean removed), one value per hop. */
    inline std::vector<float> onsetEnvelope (const float* x, juce::int64 n, double fs, int& hopOut)
    {
        const int order = fs > 60000 ? 12 : 11;
        const int hop = (1 << order) / 8;
        a2m::Stft s (x, n, fs, order, hop);
        std::vector<float> e ((size_t) s.numFrames, 0.0f);
        for (int f = 1; f < s.numFrames; ++f)
        {
            double sum = 0;
            for (int k = 1; k < s.bins; ++k) sum += juce::jmax (0.0, std::log1p (100.0 * s.frame (f)[k]) - std::log1p (100.0 * s.frame (f - 1)[k]));
            e[(size_t) f] = (float) sum;
        }
        // remove the slow average (about one second), keep the rises
        const int w = juce::jmax (4, (int) (fs / hop * 0.5));
        std::vector<float> out (e.size(), 0.0f);
        double run = 0;
        std::deque<float> win;
        for (size_t i = 0; i < e.size(); ++i)
        {
            win.push_back (e[i]); run += e[i];
            if ((int) win.size() > 2 * w) { run -= win.front(); win.pop_front(); }
            out[i] = juce::jmax (0.0f, e[i] - (float) (run / (double) win.size()));
        }
        hopOut = hop;
        return out;
    }

    /** Tempo (BPM) and the time of the first beat. Prefers 80-160 BPM (an octave choice when ambiguous). */
    inline Estimate detect (const float* x, juce::int64 n, double fs)
    {
        Estimate est;
        int hop = 256;
        const auto e = onsetEnvelope (x, n, fs, hop);
        const double frameRate = fs / hop;
        if (e.size() < 64) return est;

        // 1. coarse: autocorrelation over 60-200 BPM with a gentle preference for ~120
        auto acf = [&] (int lag)
        {
            double s = 0;
            for (size_t i = (size_t) lag; i < e.size(); ++i) s += (double) e[i] * e[i - (size_t) lag];
            return s / (double) (e.size() - (size_t) lag);
        };
        double bestScore = -1, bestBpm = 120;
        for (double bpm = 60; bpm <= 200; bpm += 0.5)
        {
            const double lag = frameRate * 60.0 / bpm;
            const int l0 = (int) std::floor (lag);
            const double fr = lag - l0;
            const double r = (1 - fr) * acf (l0) + fr * acf (l0 + 1);
            const double r2 = (1 - fr) * acf (2 * l0) + fr * acf (2 * l0 + 1);
            const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.8, 2.0));
            const double score = (r + 0.5 * r2) * prior;
            if (score > bestScore) { bestScore = score; bestBpm = bpm; }
        }

        // 2. fine: comb of pulses, period and phase, interpolating the envelope
        auto at = [&] (double frame)
        {
            if (frame < 0 || frame >= (double) e.size() - 1) return 0.0f;
            const int i = (int) frame;
            const float f = (float) (frame - i);
            return e[(size_t) i] * (1 - f) + e[(size_t) i + 1] * f;
        };
        double bestComb = -1, bestPeriod = 60.0 / bestBpm, bestPhase = 0;
        const double total = (double) e.size() / frameRate;
        for (double period = 60.0 / bestBpm * 0.97; period <= 60.0 / bestBpm * 1.03; period += 0.0002)
            for (double phase = 0; phase < period; phase += 0.004)
            {
                double s = 0; int k = 0;
                for (double t = phase; t < total; t += period, ++k) s += at (t * frameRate) + 0.5 * at (t * frameRate + 1) + 0.5 * at (t * frameRate - 1);
                s /= juce::jmax (1, k);
                if (s > bestComb) { bestComb = s; bestPeriod = period; bestPhase = phase; }
            }
        // envelope frames are indexed by window start; the flux peaks as an attack crosses
        // the window's rising slope, three quarters of a window in
        const double latency = (double) (hop * 8) * 0.75 / fs;
        est.bpm = 60.0 / bestPeriod;
        est.firstBeat = bestPhase + latency;
        while (est.firstBeat - bestPeriod >= 0) est.firstBeat -= bestPeriod;
        double mean = 0;
        for (auto v : e) mean += v;
        mean /= (double) e.size();
        est.confidence = mean > 0 ? juce::jlimit (0.0, 1.0, (bestComb / mean - 1.0) / 4.0) : 0.0;
        return est;
    }

    //==============================================================================
    /** Mono mix of a clip's source (the part the clip plays) and where it starts in the source. */
    inline bool readSource (te::AudioClipBase& clip, juce::AudioBuffer<float>& mono, double& fs, double& sourceStart)
    {
        auto& fm = clip.edit.engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (clip.getOriginalFile()));
        if (r == nullptr) return false;
        fs = r->sampleRate;
        sourceStart = clip.getPosition().getOffset().inSeconds();
        const auto s0 = (juce::int64) (sourceStart * fs);
        const auto len = (juce::int64) juce::jmin ((double) r->lengthInSamples - (double) s0, clip.getPosition().getLength().inSeconds() * fs + fs);
        if (len <= 0) return false;
        juce::AudioBuffer<float> all ((int) r->numChannels, (int) len);
        r->read (&all, 0, (int) len, s0, true, true);
        mono.setSize (1, (int) len);
        mono.clear();
        for (int c = 0; c < all.getNumChannels(); ++c) mono.addFrom (0, 0, all, c, 0, (int) len, 1.0f / (float) all.getNumChannels());
        return true;
    }

    //==============================================================================
    // the session's tempo map
    inline void setSessionTempo (te::Edit& edit, double bpm)
    {
        if (auto* t = edit.tempoSequence.getTempo (0)) t->setBpm (juce::jlimit (20.0, 400.0, bpm));
    }

    /** Adds (or updates) a tempo change at a beat. Engine convention: curve 1 = jump at the change,
        0 = straight ramp to the next change. */
    inline bool isRamp (const te::TempoSetting& t) { return t.getCurve() > -1.0f && t.getCurve() < 1.0f; }

    inline te::TempoSetting* setTempoAt (te::Edit& edit, double beat, double bpm, float curve = 1.0f)
    {
        auto& ts = edit.tempoSequence;
        for (auto* t : ts.getTempos())
            if (std::abs (t->getStartBeat().inBeats() - beat) < 1e-6) { t->setBpm (bpm); t->setCurve (curve); return t; }
        return ts.insertTempo (te::BeatPosition::fromBeats (beat), juce::jlimit (20.0, 400.0, bpm), curve).get();
    }

    inline te::TimeSigSetting* setTimeSigAt (te::Edit& edit, double beat, int numerator, int denominator)
    {
        auto& ts = edit.tempoSequence;
        te::TimeSigSetting* sig = nullptr;
        for (auto* s : ts.getTimeSigs()) if (std::abs (s->getStartBeat().inBeats() - beat) < 1e-6) sig = s;
        if (sig == nullptr) sig = ts.insertTimeSig (te::BeatPosition::fromBeats (beat)).get();
        if (sig != nullptr) { sig->numerator = numerator; sig->denominator = denominator; }
        ts.updateTempoData();
        return sig;
    }

    //==============================================================================
    // clips and the tempo
    /** The clip follows the session tempo (and its changes): its own tempo is given. */
    inline void followSessionTempo (te::AudioClipBase& clip, double clipBpm)
    {
        auto info = clip.getAudioFile().getInfo();
        clip.getLoopInfo().setBpm (clipBpm, info);
        if (clip.getTimeStretchMode() == te::TimeStretcher::disabled) clip.setTimeStretchMode (te::TimeStretcher::defaultMode);
        clip.setUsesProxy (false);    // stretch in real time (follows tempo edits at once, no proxy file)
        clip.setAutoTempo (true);
    }

    //==============================================================================
    // Warp markers. Each marker pins a moment of the source (seconds in the file) to where it should
    // play (seconds on the same axis); audio between markers stretches. The warped audio is rendered
    // offline with Rubber Band R3 (keyframes on the markers, transients kept sharp) into the session's
    // "Warped Audio" folder, and the clip plays that file; Clear Warp restores the original.
    inline const juce::Identifier warpProp { "tkWarpMarkers" }, warpSourceProp { "tkWarpSource" };

    struct Marker { double source, target; };

    inline std::vector<Marker> markers (te::AudioClipBase& clip)
    {
        std::vector<Marker> out;
        for (auto& tok : juce::StringArray::fromTokens (clip.state.getProperty (warpProp).toString(), ";", {}))
        {
            auto parts = juce::StringArray::fromTokens (tok, ",", {});
            if (parts.size() == 2) out.push_back ({ parts[0].getDoubleValue(), parts[1].getDoubleValue() });
        }
        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.source < b.source; });
        return out;
    }

    inline void setMarkers (te::AudioClipBase& clip, std::vector<Marker> m, juce::UndoManager* um)
    {
        std::sort (m.begin(), m.end(), [] (const Marker& a, const Marker& b) { return a.source < b.source; });
        juce::StringArray toks;
        for (auto& x : m) toks.add (juce::String (x.source, 6) + "," + juce::String (x.target, 6));
        clip.state.setProperty (warpProp, toks.joinIntoString (";"), um);
    }

    /** The original (unwarped) file of a clip. */
    inline juce::File originalOf (te::AudioClipBase& clip)
    {
        const auto o = clip.state.getProperty (warpSourceProp).toString();
        return o.isNotEmpty() ? juce::File (o) : clip.getOriginalFile();
    }

    /** Where a source moment plays now (piecewise linear between markers; outside them, unmoved offsets). */
    inline double warpedTime (const std::vector<Marker>& m, double source)
    {
        if (m.empty()) return source;
        if (source <= m.front().source) return source + (m.front().target - m.front().source);
        for (size_t i = 0; i + 1 < m.size(); ++i)
            if (source <= m[i + 1].source)
            {
                const double f = (source - m[i].source) / juce::jmax (1e-9, m[i + 1].source - m[i].source);
                return m[i].target + f * (m[i + 1].target - m[i].target);
            }
        return source + (m.back().target - m.back().source);
    }

    inline double editTimeOfSource (te::AudioClipBase& clip, double sourceTime)
    {
        const auto p = clip.getPosition();
        return p.getStart().inSeconds() + warpedTime (markers (clip), sourceTime) - p.getOffset().inSeconds();
    }

    /** Offline Rubber Band render of a whole buffer through the markers (pins at both ends). */
    inline juce::AudioBuffer<float> renderWarp (const juce::AudioBuffer<float>& in, double fs, std::vector<Marker> m, const std::function<bool (double)>& progress = {})
    {
        const int len = in.getNumSamples(), nch = juce::jmax (1, in.getNumChannels());
        const double dur = len / fs;
        // pin the ends where they are (relative to the nearest marker's shift)
        if (m.empty() || m.front().source > 1e-6) m.insert (m.begin(), { 0.0, m.empty() ? 0.0 : juce::jmax (0.0, m.front().target - m.front().source) });
        if (m.back().source < dur - 1e-6) m.push_back ({ dur, dur + (m.back().target - m.back().source) });
        const double outDur = juce::jmax (0.01, m.back().target);
        const int outLen = (int) std::round (outDur * fs);
        using RB = RubberBand::RubberBandStretcher;
        RB rb ((size_t) fs, (size_t) nch, RB::OptionProcessOffline | RB::OptionEngineFiner | RB::OptionChannelsTogether);
        rb.setExpectedInputDuration ((size_t) len);
        rb.setTimeRatio ((double) outLen / (double) len);
        std::map<size_t, size_t> keys;
        for (auto& x : m)
        {
            const auto a = (size_t) juce::jlimit (0, len, (int) std::round (x.source * fs));
            const auto b = (size_t) juce::jlimit (0, outLen, (int) std::round (x.target * fs));
            if (a > 0 && a < (size_t) len) keys[a] = b;
        }
        rb.setKeyFrameMap (keys);
        std::vector<const float*> ip ((size_t) nch);
        constexpr int piece = 16384;
        for (int fed = 0; fed < len; fed += piece)
        {
            const int n = juce::jmin (piece, len - fed);
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            rb.study (ip.data(), (size_t) n, fed + n >= len);
            if (progress && ! progress (0.1 + 0.25 * (fed + n) / len)) return {};
        }
        juce::AudioBuffer<float> out (nch, outLen + 32768);
        out.clear();
        int pos = 0;
        std::vector<float*> op ((size_t) nch);
        auto drain = [&]
        {
            for (int av = (int) rb.available(); av > 0; av = (int) rb.available())
            {
                const int k = juce::jmin (av, out.getNumSamples() - pos);
                if (k <= 0) { juce::AudioBuffer<float> sink (nch, av); std::vector<float*> sp ((size_t) nch); for (int c = 0; c < nch; ++c) sp[(size_t) c] = sink.getWritePointer (c); rb.retrieve (sp.data(), (size_t) av); continue; }
                for (int c = 0; c < nch; ++c) op[(size_t) c] = out.getWritePointer (c, pos);
                rb.retrieve (op.data(), (size_t) k);
                pos += k;
            }
        };
        for (int fed = 0; fed < len;)
        {
            const int want = juce::jlimit (1, len - fed, (int) std::max ((size_t) 1024, rb.getSamplesRequired()));
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            fed += want;
            rb.process (ip.data(), (size_t) want, fed >= len);
            drain();
            if (progress && ! progress (0.35 + 0.65 * fed / len)) return {};
        }
        for (int guard = 0; guard < 2000 && rb.available() >= 0; ++guard) { drain(); if (rb.available() == 0) juce::Thread::sleep (1); }
        out.setSize (nch, outLen, true);
        return out;
    }

    /** Inverse of warpedTime: which source moment plays at a warped time. */
    inline double sourceOfWarped (const std::vector<Marker>& m, double w)
    {
        if (m.empty()) return w;
        if (w <= m.front().target) return w - (m.front().target - m.front().source);
        for (size_t i = 0; i + 1 < m.size(); ++i)
            if (w <= m[i + 1].target)
            {
                const double f = (w - m[i].target) / juce::jmax (1e-9, m[i + 1].target - m[i].target);
                return m[i].source + f * (m[i + 1].source - m[i].source);
            }
        return w - (m.back().target - m.back().source);
    }

    /** What applying a clip's warp needs: worked out on the message thread, rendered anywhere. */
    struct WarpPlan
    {
        juce::File original, dest;
        std::vector<Marker> markers;
        bool identity = true;
    };

    inline WarpPlan planWarp (te::AudioClipBase& clip, juce::File folder = {})
    {
        WarpPlan p;
        p.original = originalOf (clip);
        p.markers = markers (clip);
        for (auto& x : p.markers) p.identity = p.identity && std::abs (x.target - x.source) < 1e-6;
        if (folder == juce::File())
            folder = te::EditFileOperations (clip.edit).getEditFile().getParentDirectory().getChildFile ("Warped Audio");
        juce::String key;
        for (auto& x : p.markers) key << juce::String (x.source, 5) << ">" << juce::String (x.target, 5) << ";";
        p.dest = folder.getChildFile (p.original.getFileNameWithoutExtension() + " warp " + juce::String::toHexString (key.hashCode64()) + ".wav");
        return p;
    }

    /** Renders the warped file (safe on a background thread: files only). `progress` (0 to 1) may return false to stop it. */
    inline bool renderWarpFile (const WarpPlan& p, juce::AudioFormatManager& fm, const std::function<bool (double)>& progress = {})
    {
        if (p.identity || p.dest.existsAsFile()) return true;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (p.original));
        if (r == nullptr) return false;
        auto in = tonkori::readWhole (*r, [&] (double v) { return ! progress || progress (0.1 * v); });
        if (in.getNumSamples() == 0) return false;
        auto out = renderWarp (in, r->sampleRate, p.markers, progress);
        in.setSize (0, 0);
        if (out.getNumSamples() == 0) return false;
        p.dest.getParentDirectory().createDirectory();
        auto tmp = p.dest.getSiblingFile (p.dest.getFileNameWithoutExtension() + ".partial");
        {
            juce::WavAudioFormat wav;
            auto os = tmp.createOutputStream();
            if (os == nullptr) return false;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->sampleRate, (unsigned int) out.getNumChannels(), 32, {}, 0));
            if (w == nullptr) return false;
            os.release();
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        }
        return tmp.moveFileTo (p.dest);
    }

    /** Points the clip at the rendered file (or back at its original). Message thread. */
    inline void finishWarp (te::AudioClipBase& clip, const WarpPlan& p)
    {
        auto& um = clip.edit.getUndoManager();
        const auto style = te::SourceFileReference::PathStyle::chooseBest;
        if (p.identity)
        {
            if (clip.state.hasProperty (warpSourceProp)) { clip.getSourceFileReference().setToFile (p.original, style, false); clip.state.removeProperty (warpSourceProp, &um); }
            return;
        }
        if (! p.dest.existsAsFile()) return;
        if (! clip.state.hasProperty (warpSourceProp)) clip.state.setProperty (warpSourceProp, p.original.getFullPathName(), &um);
        clip.getSourceFileReference().setToFile (p.dest, style, false);
    }

    /** Plan, render and finish in one go (on the message thread). */
    inline bool applyWarp (te::AudioClipBase& clip, juce::File folder = {})
    {
        const auto p = planWarp (clip, folder);
        if (! renderWarpFile (p, clip.edit.engine.getAudioFileFormatManager().readFormatManager)) return false;
        finishWarp (clip, p);
        return true;
    }

    inline int addMarker (te::AudioClipBase& clip, double sourceTime, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        for (auto& x : m) if (std::abs (x.source - sourceTime) < 0.002) return -1;
        m.push_back ({ sourceTime, warpedTime (m, sourceTime) });
        setMarkers (clip, m, um);
        auto sorted = markers (clip);
        for (int i = 0; i < (int) sorted.size(); ++i) if (std::abs (sorted[(size_t) i].source - sourceTime) < 1e-6) return i;
        return -1;
    }

    /** Moves a marker so that its source moment plays at a new edit time; keeps the order. */
    inline void moveMarkerToEditTime (te::AudioClipBase& clip, int index, double editTime, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        if (index < 0 || index >= (int) m.size()) return;
        const auto p = clip.getPosition();
        double target = editTime - p.getStart().inSeconds() + p.getOffset().inSeconds();
        const double lo = index > 0 ? m[(size_t) index - 1].target + 0.005 : -1e9;
        const double hi = index + 1 < (int) m.size() ? m[(size_t) index + 1].target - 0.005 : 1e9;
        m[(size_t) index].target = juce::jlimit (lo, hi, target);
        setMarkers (clip, m, um);
    }

    /** Markers on the attacks of the clip's audio (from the original file). */
    inline int addMarkersAtTransients (te::AudioClipBase& clip, double minGapSeconds = 0.08)
    {
        auto& fm = clip.edit.engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (originalOf (clip)));
        if (r == nullptr) return 0;
        juce::AudioBuffer<float> all ((int) r->numChannels, (int) r->lengthInSamples), mono (1, (int) r->lengthInSamples);
        r->read (&all, 0, all.getNumSamples(), 0, true, true);
        mono.clear();
        for (int c = 0; c < all.getNumChannels(); ++c) mono.addFrom (0, 0, all, c, 0, all.getNumSamples(), 1.0f / (float) all.getNumChannels());
        const double s0 = clip.getPosition().getOffset().inSeconds(), s1 = s0 + clip.getPosition().getLength().inSeconds();
        int added = 0;
        for (auto t : a2m::onsets (mono.getReadPointer (0), mono.getNumSamples(), r->sampleRate, minGapSeconds))
            if (t >= s0 - 0.001 && t <= s1 && addMarker (clip, t) >= 0) ++added;
        return added;
    }

    /** Where the attacks of a clip's audio play on the timeline (seconds), in order: the detector the warp markers
        use, on the clip's original file, for the part the clip shows. Tab to Transient steps through these. */
    inline std::vector<double> attackTimes (te::AudioClipBase& clip, double minGapSeconds = 0.08)
    {
        auto& fm = clip.edit.engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (originalOf (clip)));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> all ((int) r->numChannels, (int) r->lengthInSamples), mono (1, (int) r->lengthInSamples);
        r->read (&all, 0, all.getNumSamples(), 0, true, true);
        mono.clear();
        for (int c = 0; c < all.getNumChannels(); ++c) mono.addFrom (0, 0, all, c, 0, all.getNumSamples(), 1.0f / (float) all.getNumChannels());
        const auto pos = clip.getPosition();
        const double speed = juce::jmax (0.001, clip.getSpeedRatio());
        const double s0 = pos.getOffset().inSeconds() * speed, s1 = s0 + pos.getLength().inSeconds() * speed;
        std::vector<double> out;
        for (auto t : a2m::onsets (mono.getReadPointer (0), mono.getNumSamples(), r->sampleRate, minGapSeconds))
            if (t >= s0 - 0.001 && t <= s1) out.push_back (pos.getStart().inSeconds() + (t - s0) / speed);
        return out;
    }

    /** The attack after (or before) a time, from a list in order; nothing when there is none that way. */
    inline std::optional<double> attackFrom (const std::vector<double>& attacks, double from, bool forward)
    {
        const double eps = 0.0005;      // half a millisecond: the attack the cursor already stands on is not "next"
        if (forward) { for (auto t : attacks) if (t > from + eps) return t; }
        else for (auto it = attacks.rbegin(); it != attacks.rend(); ++it) if (*it < from - eps) return *it;
        return std::nullopt;
    }

    /** Moves every marker so its moment plays on the nearest grid line (audio quantise). */
    inline int quantiseMarkers (te::AudioClipBase& clip, double gridBeats, double strength = 1.0)
    {
        auto m = markers (clip);
        auto& ts = clip.edit.tempoSequence;
        const auto p = clip.getPosition();
        for (auto& x : m)
        {
            const double edit = p.getStart().inSeconds() + x.target - p.getOffset().inSeconds();
            const double beat = ts.toBeats (te::TimePosition::fromSeconds (edit)).inBeats();
            const double grid = ts.toTime (te::BeatPosition::fromBeats (std::round (beat / gridBeats) * gridBeats)).inSeconds();
            x.target += (grid - edit) * strength;
        }
        setMarkers (clip, m, &clip.edit.getUndoManager());
        return (int) m.size();
    }

    inline void removeMarker (te::AudioClipBase& clip, int index, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        if (index >= 0 && index < (int) m.size()) m.erase (m.begin() + index);
        setMarkers (clip, m, um);
    }

    inline void clearWarp (te::AudioClipBase& clip)
    {
        auto& um = clip.edit.getUndoManager();
        if (clip.state.hasProperty (warpSourceProp))
        {
            clip.getSourceFileReference().setToFile (originalOf (clip), te::SourceFileReference::PathStyle::chooseBest, false);
            clip.state.removeProperty (warpSourceProp, &um);
        }
        clip.state.removeProperty (warpProp, &um);
    }
}
