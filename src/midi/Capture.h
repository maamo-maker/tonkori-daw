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

    /** Where the phrase just played begins, as Live finds "a meaningful musical phrase": after the last silence of at
        least 2.5 s (or six times the usual gap between notes, if that is longer). Notes are (start, end) in seconds,
        sorted by start; returns the index of the phrase's first note (0: it is all one phrase). What came before is
        not lost: the clip keeps it before its start, where trimming the start back reveals it. */
    inline size_t phraseStart (const std::vector<std::pair<double, double>>& notes)
    {
        if (notes.size() < 2) return 0;
        std::vector<double> gaps;
        for (size_t i = 1; i < notes.size(); ++i)
            if (const double g = notes[i].first - notes[i - 1].first; g > 0.06) gaps.push_back (g);     // chords count once
        double median = 0.0;
        if (! gaps.empty())
        {
            std::nth_element (gaps.begin(), gaps.begin() + (long) gaps.size() / 2, gaps.end());
            median = gaps[gaps.size() / 2];
        }
        const double pause = std::max (2.5, 6.0 * median);
        double soundingUntil = notes[0].second;
        size_t start = 0;
        for (size_t i = 1; i < notes.size(); ++i)
        {
            if (notes[i].first - soundingUntil >= pause) start = i;          // silence: nothing held, nothing played
            soundingUntil = std::max (soundingUntil, notes[i].second);
        }
        return start;
    }

    /** The edit time the phrase begins at in a captured clip (see phraseStart). */
    inline te::TimePosition phraseStartTime (te::MidiClip& clip)
    {
        std::vector<std::pair<double, double>> ns;
        for (auto* n : clip.getSequence().getNotes()) ns.push_back ({ n->getEditStartTime (clip).inSeconds(), n->getEditEndTime (clip).inSeconds() });
        if (ns.empty()) return clip.getPosition().getStart();
        std::sort (ns.begin(), ns.end());
        return te::TimePosition::fromSeconds (ns[phraseStart (ns)].first);
    }

    /** Notes of a clip that play (inside its window). */
    inline int notesInWindow (te::MidiClip& clip)
    {
        int n = 0;
        const auto r = clip.getPosition().time;
        for (auto* x : clip.getSequence().getNotes())
            if (const auto t = x->getEditStartTime (clip); t >= r.getStart() - te::TimeDuration::fromSeconds (1.0e-6) && t < r.getEnd()) ++n;
        return n;
    }

    /** Trims a captured clip to the phrase just played; with the transport stopped, to whole bars from a bar line.
        Anything played before the phrase stays in the clip, before its start. */
    inline void tidyClip (te::MidiClip& clip, bool alignToBars)
    {
        auto& ts = clip.edit.tempoSequence;
        auto& notes = clip.getSequence().getNotes();
        if (notes.isEmpty()) return;
        const auto phraseFrom = phraseStartTime (clip);
        te::TimePosition first = clip.getPosition().getEnd(), last = clip.getPosition().getStart(), earliest = first;
        for (auto* n : notes)
        {
            earliest = juce::jmin (earliest, n->getEditStartTime (clip));
            if (n->getEditStartTime (clip) < phraseFrom - te::TimeDuration::fromSeconds (1.0e-6)) continue;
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
        // the clip's content begins with the earliest note (on its bar line), the window with the phrase
        auto source = juce::jmin (start, earliest);
        if (alignToBars && source < start)
            source = ts.toTime (te::tempo::BarsAndBeats { ts.toBarsAndBeats (source).bars, te::BeatDuration() });
        clip.setPosition ({ { start, end }, start - source });
        const double base = ts.toBeats (source).inBeats();
        auto* um = &clip.edit.getUndoManager();
        for (auto& [n, b] : at) n->setStartAndLength (te::BeatPosition::fromBeats (b - base), n->getLengthBeats(), um);
        for (auto& [e, b] : cc) e->setBeatPosition (te::BeatPosition::fromBeats (b - base), um);
    }
}
