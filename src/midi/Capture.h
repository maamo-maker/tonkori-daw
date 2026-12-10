#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Capture MIDI (Live's Cmd-Shift-C): what was just played on a MIDI keyboard, recording or not, becomes a clip.

    The engine keeps the last two minutes of every MIDI input (its retrospective buffer). Capture takes them onto the
    chosen track. Then, as Live does:
      - the clip is trimmed to what was played (the silence before the first note and after the last goes);
      - with the transport stopped, the clip starts on a bar line, and is as long as whole bars;
      - into an empty session with the transport stopped, the tempo is found from the playing and set first, so the
        bars land where the music's beats are. */

namespace tonkori::capture
{
    /** Seconds of MIDI each input keeps for Capture. */
    constexpr double bufferSeconds = 120.0;

    /** The tempo of a played phrase, from its note starts (seconds): the beat length that puts the most onsets
        (weighted by velocity) on a sixteenth grid, searched from 70 to 170 bpm, then refined. 0 if too few notes. */
    inline double detectTempo (const std::vector<std::pair<double, int>>& onsets)
    {
        if (onsets.size() < 6) return 0.0;
        const double t0 = onsets.front().first;
        std::vector<double> gaps;
        for (size_t i = 1; i < onsets.size(); ++i)
            if (const double g = onsets[i].first - onsets[i - 1].first; g > 0.06) gaps.push_back (g);     // chords count once
        if (gaps.empty()) return 0.0;
        std::nth_element (gaps.begin(), gaps.begin() + (long) gaps.size() / 2, gaps.end());
        const double medianGap = gaps[gaps.size() / 2];
        auto score = [&] (double bpm)
        {
            const double beat = 60.0 / bpm;
            // the best phase for this tempo, from the onsets' circular mean on the beat
            double cs = 0, sn = 0;
            for (auto& [t, v] : onsets)
            {
                const double a = juce::MathConstants<double>::twoPi * (t - t0) / beat;
                cs += std::cos (a) * v; sn += std::sin (a) * v;
            }
            const double phase = std::atan2 (sn, cs) / juce::MathConstants<double>::twoPi * beat;
            double s = 0;
            for (auto& [t, v] : onsets)
            {
                // closeness to the sixteenth grid (Gaussian, 25 ms); beats and eighths count more
                const double x = (t - t0 - phase) / (beat / 4.0);
                const double k = std::round (x);
                const double d = std::abs (x - k) * (beat / 4.0);
                const int pos = ((int) k % 4 + 4) % 4;
                const double w = pos == 0 ? 1.0 : pos == 2 ? 0.6 : 0.35;
                s += w * v * std::exp (-(d * d) / (2.0 * 0.025 * 0.025));
            }
            // a gentle preference for the middle of the range (no runaway to double or half time), and for the
            // reading in which the commonest gap between notes is an eighth (played lines move in eighths and
            // sixteenths far more than in whole beats): that settles double against half time
            const double ioiBeats = medianGap / beat;
            return s * std::exp (-std::pow (std::log2 (bpm / 115.0), 2.0) * 0.6)
                     * std::exp (-std::pow (std::log2 (ioiBeats / 0.5), 2.0) * 0.35);
        };
        double best = 0, bestBpm = 0;
        for (double bpm = 70.0; bpm <= 170.0; bpm += 0.5)
            if (const double s = score (bpm); s > best) { best = s; bestBpm = bpm; }
        for (double bpm = bestBpm - 0.5; bpm <= bestBpm + 0.5; bpm += 0.05)
            if (const double s = score (bpm); s > best) { best = s; bestBpm = bpm; }
        return std::round (bestBpm * 10.0) / 10.0;
    }

    /** Trims a captured clip to its notes; with the transport stopped, to whole bars from a bar line. */
    inline void tidyClip (te::MidiClip& clip, bool alignToBars)
    {
        auto& ts = clip.edit.tempoSequence;
        auto& notes = clip.getSequence().getNotes();
        if (notes.isEmpty()) return;
        te::TimePosition first = clip.getPosition().getEnd(), last = clip.getPosition().getStart();
        for (auto* n : notes)
        {
            first = juce::jmin (first, n->getEditStartTime (clip));
            last = juce::jmax (last, n->getEditEndTime (clip));
        }
        auto start = first, end = last;
        if (alignToBars)
        {
            const auto bb = ts.toBarsAndBeats (first);
            start = ts.toTime (te::tempo::BarsAndBeats { bb.bars, te::BeatDuration() });
            auto lastBB = ts.toBarsAndBeats (last);
            int endBar = lastBB.bars + (lastBB.beats > te::BeatDuration::fromBeats (1.0e-6) ? 1 : 0);
            end = ts.toTime (te::tempo::BarsAndBeats { juce::jmax (bb.bars + 1, endBar), te::BeatDuration() });
        }
        // the notes' times in the session, then the clip's window moved and the notes put back where they played
        std::vector<std::pair<te::MidiNote*, double>> at;
        for (auto* n : notes) at.push_back ({ n, ts.toBeats (n->getEditStartTime (clip)).inBeats() });
        std::vector<std::pair<te::MidiControllerEvent*, double>> cc;
        const double contentStart = ts.toBeats (clip.getPosition().getStartOfSource()).inBeats();
        for (auto* e : clip.getSequence().getControllerEvents()) cc.push_back ({ e, contentStart + e->getBeatPosition().inBeats() });
        clip.setPosition ({ { start, end }, te::TimeDuration() });
        const double base = ts.toBeats (start).inBeats();
        auto* um = &clip.edit.getUndoManager();
        for (auto& [n, b] : at) n->setStartAndLength (te::BeatPosition::fromBeats (b - base), n->getLengthBeats(), um);
        for (auto& [e, b] : cc) e->setBeatPosition (te::BeatPosition::fromBeats (b - base), um);
    }
}
