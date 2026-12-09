#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Remove Silence (Clip > Remove Silence): cuts an audio clip at its silences and keeps the
    sound. Nothing is written to the audio file: the clip becomes several clips on the same
    file, each with a short fade at its cut edges, and one Undo brings the clip back.

    A stretch is silence when the level stays under the threshold for at least the minimum
    length. Each sound keeps a little before it (so a breath or a pick isn't clipped) and more
    after it (so its tail rings out). */

namespace tonkori::silence
{
    struct Options
    {
        double thresholdDb = -45.0;        // dBFS, peak
        double minSilenceMs = 300.0;
        double prePadMs = 20.0, postPadMs = 120.0;
        double fadeMs = 8.0;
        bool closeGaps = false;            // slide the kept pieces together
    };

    struct Preset { const char* name; Options o; };

    inline const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> p {
            { "Vocals",        { -42.0, 350.0, 30.0, 180.0, 10.0, false } },      // breaths stay with their phrase
            { "Dialogue",      { -45.0, 500.0, 60.0, 250.0, 15.0, false } },      // pauses inside a sentence stay
            { "Podcast",       { -40.0, 800.0, 80.0, 300.0, 20.0, true } },       // long gaps go, and the talk closes up
            { "Instruments",   { -50.0, 250.0, 10.0, 150.0, 8.0, false } },
            { "Sound effects", { -55.0, 150.0, 5.0, 80.0, 3.0, false } },
        };
        return p;
    }

    /** The stretches of sound in a file, in seconds from the file's start, within `span`.
        progress (0..1) returns false to stop: the result is then empty and `stopped` is set. */
    inline std::vector<juce::Range<double>> soundIn (juce::AudioFormatReader& reader, juce::Range<double> span, const Options& o,
                                                     const std::function<bool (double)>& progress = {}, bool* stopped = nullptr)
    {
        std::vector<juce::Range<double>> kept;
        if (stopped != nullptr) *stopped = false;
        const double rate = reader.sampleRate;
        const auto first = (juce::int64) std::llround (juce::jmax (0.0, span.getStart()) * rate);
        const auto last = juce::jmin (reader.lengthInSamples, (juce::int64) std::llround (span.getEnd() * rate));
        if (rate <= 0 || last <= first) return kept;

        // the level in steps of 5 ms: the largest sample of any channel
        const int step = juce::jmax (1, (int) (rate * 0.005)), block = step * 512;
        const float threshold = juce::Decibels::decibelsToGain ((float) o.thresholdDb);
        std::vector<bool> loud;
        loud.reserve ((size_t) ((last - first) / step + 1));
        juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader.numChannels), block);
        for (auto at = first; at < last; at += block)
        {
            if (progress && ! progress ((double) (at - first) / (double) (last - first))) { if (stopped != nullptr) *stopped = true; return {}; }
            const int n = (int) juce::jmin ((juce::int64) block, last - at);
            reader.read (&buf, 0, n, at, true, true);
            for (int s = 0; s < n; s += step)
            {
                float peak = 0;
                for (int c = 0; c < buf.getNumChannels(); ++c) peak = juce::jmax (peak, buf.getMagnitude (c, s, juce::jmin (step, n - s)));
                loud.push_back (peak >= threshold);
            }
        }

        // sounds: runs of level, joined across quiet that is shorter than the minimum silence
        const double stepSec = step / rate, start = first / rate, end = last / rate;
        const int minQuiet = juce::jmax (1, (int) std::ceil (o.minSilenceMs * 0.001 / stepSec));
        int soundFrom = -1, quiet = 0;
        auto close = [&] (int lastLoud)
        {
            if (soundFrom < 0) return;
            const double a = juce::jmax (start, start + soundFrom * stepSec - o.prePadMs * 0.001), b = juce::jmin (end, start + (lastLoud + 1) * stepSec + o.postPadMs * 0.001);
            if (! kept.empty() && a <= kept.back().getEnd()) kept.back().setEnd (juce::jmax (kept.back().getEnd(), b));      // the pads met: one piece
            else kept.push_back ({ a, b });
            soundFrom = -1;
        };
        int lastLoud = -1;
        for (int i = 0; i < (int) loud.size(); ++i)
        {
            if (loud[(size_t) i]) { if (soundFrom < 0) soundFrom = i; lastLoud = i; quiet = 0; }
            else if (soundFrom >= 0 && ++quiet >= minQuiet) close (lastLoud);
        }
        close (lastLoud);
        return kept;
    }

    struct Outcome
    {
        int pieces = 0, skipped = 0;
        double removedSeconds = 0;
        bool stopped = false;
        juce::Array<te::Clip*> kept;
    };

    /** Whether a clip can be cut this way: plain audio at its own speed. */
    inline bool canCut (te::WaveAudioClip& c)
    {
        return ! c.isLooping() && ! c.getAutoTempo() && ! c.getWarpTime() && ! c.getIsReversed() && std::abs (c.getSpeedRatio() - 1.0) < 1.0e-6;
    }

    /** What a cut needs to know about a clip, read on the message thread. */
    struct Span { juce::File file; double clipStart = 0, clipEnd = 0, offset = 0; };

    inline Span spanOf (te::WaveAudioClip& c)
    {
        const auto pos = c.getPosition();
        auto file = c.getSourceFileReference().getFile();
        if (! file.existsAsFile()) file = c.getOriginalFile();
        return { file, pos.getStart().inSeconds(), pos.getEnd().inSeconds(), pos.getOffset().inSeconds() };
    }

    /** The sounds within a clip's stretch of its file. Reads the file only: safe on a worker thread. */
    inline std::vector<juce::Range<double>> soundIn (const Span& span, juce::AudioFormatManager& fm, const Options& o,
                                                     const std::function<bool (double)>& progress, bool& stopped, bool& unreadable)
    {
        stopped = false;
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (span.file));
        unreadable = reader == nullptr;
        if (unreadable) return {};
        return soundIn (*reader, { span.offset, span.offset + (span.clipEnd - span.clipStart) }, o, progress, &stopped);
    }

    /** Cuts the clip to its sounds (message thread; the caller opens the undo transaction, so several clips are one step). */
    inline void apply (te::WaveAudioClip& clip, const Span& span, const std::vector<juce::Range<double>>& sounds, const Options& o, Outcome& out)
    {
        const double clipStart = span.clipStart, clipEnd = span.clipEnd, offset = span.offset;
        if (sounds.size() == 1 && std::abs (sounds[0].getStart() - offset) < 0.002 && std::abs (sounds[0].getEnd() - (offset + clipEnd - clipStart)) < 0.002)
        {
            out.kept.add (&clip); ++out.pieces;             // no silence in it: left as it is
            return;
        }
        auto toEdit = [&] (double fileSeconds) { return te::TimePosition::fromSeconds (clipStart + fileSeconds - offset); };
        const auto fade = te::TimeDuration::fromSeconds (o.fadeMs * 0.001);
        te::Clip* rest = &clip;
        double keptSeconds = 0, packAt = clipStart;
        for (auto& s : sounds)
        {
            if (rest == nullptr) break;
            const auto from = toEdit (s.getStart()), to = toEdit (s.getEnd());
            bool cutIn = false, cutOut = false;
            if (from.inSeconds() > rest->getPosition().getStart().inSeconds() + 0.001)
            {
                auto* right = te::split (*rest, from);            // the silence before this sound goes
                if (right == nullptr) break;
                rest->removeFromParent();
                rest = right; cutIn = true;
            }
            te::Clip* piece = rest;
            if (to.inSeconds() < rest->getPosition().getEnd().inSeconds() - 0.001)
            {
                rest = te::split (*piece, to);
                cutOut = true;
            }
            else rest = nullptr;

            if (auto* ac = dynamic_cast<te::AudioClipBase*> (piece))
            {
                const auto half = te::TimeDuration::fromSeconds (piece->getPosition().getLength().inSeconds() * 0.5);
                if (cutIn && o.fadeMs > 0) ac->setFadeIn (juce::jmin (fade, half));
                if (cutOut && o.fadeMs > 0) ac->setFadeOut (juce::jmin (fade, half));
            }
            if (o.closeGaps)
            {
                piece->setStart (te::TimePosition::fromSeconds (packAt), false, true);
                packAt += piece->getPosition().getLength().inSeconds();
            }
            keptSeconds += piece->getPosition().getLength().inSeconds();
            out.kept.add (piece);
            ++out.pieces;
        }
        if (rest != nullptr) rest->removeFromParent();          // the silence after the last sound
        out.removedSeconds += juce::jmax (0.0, (clipEnd - clipStart) - keptSeconds);
    }

    /** Finds and cuts in one go (tests, and anything already on the message thread with a short file). */
    inline void cut (te::WaveAudioClip& clip, const Options& o, Outcome& out, const std::function<bool (double)>& progress = {})
    {
        if (! canCut (clip)) { ++out.skipped; return; }
        const auto span = spanOf (clip);
        bool stopped = false, unreadable = false;
        const auto sounds = soundIn (span, clip.edit.engine.getAudioFileFormatManager().readFormatManager, o, progress, stopped, unreadable);
        if (unreadable) { ++out.skipped; return; }
        if (stopped) { out.stopped = true; return; }
        apply (clip, span, sounds, o, out);
    }
}
