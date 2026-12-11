#pragma once

#include <JuceHeader.h>
#include "TempoWarp.h"

namespace te = tracktion;

/*  Build 51, row 5: Beat Detective across tracks (Pro Tools' Beat Detective in Clip Conform).

    Analyse: the selected tracks are one group. Every attack on every track (the detector the warp markers use) is
    collected; attacks within 30 ms of each other are one beat, placed at the earliest of them (a kick mic, then the
    overheads a little later, make one beat). Those are the beat markers.

    Conform: every track's clips are separated a few milliseconds before each beat, and each piece moves by the same
    amount on every track, so the beat lands on the grid (by the strength, with swing on the off-beats). Then the
    pieces are smoothed: each one runs on to where the next begins, with a short crossfade. Nothing is stretched, so
    an attack lands on its grid line to the sample, and the lag between tracks stays exactly what it was. */

namespace tonkori::beatdetective
{
    inline constexpr double gridChoices[] { 1.0, 0.5, 0.25, 1.0 / 3.0, 1.0 / 6.0 };
    inline const juce::StringArray gridNames { "Quarter notes", "Eighth notes", "Sixteenth notes", "Eighth-note triplets", "Sixteenth-note triplets" };

    struct Settings
    {
        double gridBeats = 1.0;      // 1 = quarter notes, 0.5 = eighths, 0.25 = sixteenths
        double strength = 1.0;       // 0..1: how far each beat moves toward its grid line
        double swing = 0.0;          // 0..1: off-beat grid lines delayed by this share of half a grid step
        double padSeconds = 0.005;   // the cut comes this long before the beat, so its attack stays whole
        double fadeSeconds = 0.002;  // the crossfade where pieces meet
    };

    /** The attack's leading edge to the sample: near where the detector put it (its steps are a few milliseconds),
        the first sample that rises above a quarter of the attack's peak. Edit seconds. */
    inline double refine (const juce::AudioBuffer<float>& mono, double fs, double clipStart, double edit)
    {
        const auto toIndex = [&] (double e) { return (int) std::llround ((e - clipStart) * fs); };
        const int c = toIndex (edit), n = mono.getNumSamples();
        const int a = juce::jlimit (0, n, c - (int) (0.012 * fs)), b = juce::jlimit (0, n, c + (int) (0.025 * fs));
        if (b <= a) return edit;
        float peak = 0;
        for (int i = a; i < b; ++i) peak = std::max (peak, std::abs (mono.getSample (0, i)));
        if (peak <= 0) return edit;
        for (int i = a; i < b; ++i)
            if (std::abs (mono.getSample (0, i)) >= 0.25f * peak) return clipStart + i / fs;
        return edit;
    }

    /** Beat markers (edit seconds) for these tracks over the range, in order. */
    inline std::vector<double> analyse (const juce::Array<te::AudioTrack*>& tracks, te::TimeRange range, double clusterSeconds = 0.03)
    {
        std::vector<double> all;
        for (auto* t : tracks)
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c); ac != nullptr && c->getPosition().time.overlaps (range))
                {
                    juce::AudioBuffer<float> mono;
                    double fs = 0, sourceStart = 0;
                    const bool haveAudio = std::abs (ac->getSpeedRatio() - 1.0) < 1e-9 && tempo::readSource (*ac, mono, fs, sourceStart);
                    for (auto a : tempo::attackTimes (*ac, 0.05))
                    {
                        if (haveAudio) a = refine (mono, fs, c->getPosition().getStart().inSeconds(), a);
                        if (a >= range.getStart().inSeconds() && a < range.getEnd().inSeconds()) all.push_back (a);
                    }
                }
        std::sort (all.begin(), all.end());
        std::vector<double> beats;
        for (auto a : all)
            if (beats.empty() || a - beats.back() > clusterSeconds) beats.push_back (a);
        return beats;
    }

    /** Where a beat goes: its grid line (with swing), by the strength. */
    inline double targetOf (te::Edit& e, double beat, const Settings& s)
    {
        auto& ts = e.tempoSequence;
        const double b = ts.toBeats (te::TimePosition::fromSeconds (beat)).inBeats();
        const double k = std::round (b / s.gridBeats);
        double gridBeat = k * s.gridBeats;
        if (((long long) std::llround (k)) % 2 != 0) gridBeat += s.swing * 0.5 * s.gridBeats;
        const double grid = ts.toTime (te::BeatPosition::fromBeats (gridBeat)).inSeconds();
        return beat + (grid - beat) * s.strength;
    }

    /** The shortest piece Conform leaves: a millisecond. */
    inline constexpr double minPieceSeconds = 0.001;

    /** Separates, moves and smooths the tracks' clips so each beat lands where targetOf puts it. Call inside an
        undo transaction. Returns how many pieces moved. */
    inline int conform (te::Edit& e, const juce::Array<te::AudioTrack*>& tracks, const std::vector<double>& beats, const Settings& s)
    {
        if (beats.empty()) return 0;
        std::vector<double> cuts, deltas;
        for (auto b : beats) { cuts.push_back (b - s.padSeconds); deltas.push_back (targetOf (e, b, s) - b); }
        int moved = 0;
        for (auto* t : tracks)
        {
            // separate at every cut, on every clip the cut falls in
            for (auto cut : cuts)
            {
                juce::Array<te::Clip*> clips;
                for (auto* c : t->getClips()) clips.add (c);
                for (auto* c : clips)
                    if (dynamic_cast<te::AudioClipBase*> (c) != nullptr && c->getPosition().time.contains (te::TimePosition::fromSeconds (cut))
                        && c->getPosition().getStart().inSeconds() < cut - 1e-6)
                        t->splitClip (*c, te::TimePosition::fromSeconds (cut));
            }
            // each piece that starts at a cut moves with its beat (the piece before the first beat stays). A piece the
            // move would start before the session's start begins at 0 instead, its audio from the same point, so its
            // attack still lands on the grid; one that would end before 0 is taken out. (The engine clamped such a
            // piece to 0 and kept its length: it lay over the piece before it, or came out empty.)
            struct Piece { te::Clip* clip; double start, origin, delta; bool gone = false; };
            std::vector<Piece> pieces;
            for (auto* c : t->getClips())
                if (dynamic_cast<te::AudioClipBase*> (c) != nullptr)
                    pieces.push_back ({ c, c->getPosition().getStart().inSeconds(), c->getPosition().getStart().inSeconds(), 0.0 });
            // in time order; pieces that start together, the later audio last (it is the one a move brought there)
            auto inOrder = [] (const Piece& a, const Piece& b) { return a.start != b.start ? a.start < b.start : a.origin < b.origin; };
            std::sort (pieces.begin(), pieces.end(), inOrder);
            for (auto& p : pieces)
                for (size_t i = 0; i < cuts.size(); ++i)
                    if (std::abs (p.start - cuts[i]) < 1e-6 && deltas[i] != 0.0)
                    {
                        const auto pos = p.clip->getPosition();
                        const double to = p.start + deltas[i], length = pos.getLength().inSeconds();
                        if (to + length <= minPieceSeconds)
                        {
                            p.clip->removeFromParent();
                            p.gone = true;
                        }
                        else if (to < 0.0)
                            p.clip->setPosition ({ { te::TimePosition(), te::TimePosition::fromSeconds (to + length) },
                                                   pos.getOffset() + te::TimeDuration::fromSeconds (-to) });
                        else
                            p.clip->setStart (te::TimePosition::fromSeconds (to), false, true);
                        p.start = std::max (0.0, to);
                        p.delta = deltas[i];
                        ++moved;
                        break;
                    }
            pieces.erase (std::remove_if (pieces.begin(), pieces.end(), [] (const Piece& p) { return p.gone; }), pieces.end());
            // smoothing: each piece runs on to the next one's start, with a short crossfade. It is trimmed where they
            // overlap; where a gap opened, it runs on only until just before the next beat's attack in its own audio
            // (further would play that attack early, a flam), and the rest of the gap is silence. A piece left with
            // less than a millisecond before the next one (a move brought the next onto it) is taken out.
            std::sort (pieces.begin(), pieces.end(), inOrder);
            for (size_t i = 0; i + 1 < pieces.size(); ++i)
            {
                auto* a = pieces[i].clip;
                auto* b = pieces[i + 1].clip;
                const double end = a->getPosition().getEnd().inSeconds(), next = pieces[i + 1].start;
                const double limit = pieces[i + 1].origin + s.padSeconds - 0.001 + pieces[i].delta;      // its own audio, before the next attack
                const double want = std::min (next, std::max (end, std::min (next, limit)));
                if (want - pieces[i].start < minPieceSeconds)
                {
                    a->removeFromParent();
                    pieces[i].gone = true;
                }
                else
                {
                    if (std::abs (want - end) > 1e-6)
                        a->setLength (te::TimeDuration::fromSeconds (want - pieces[i].start), true);
                    if (auto* aa = dynamic_cast<te::AudioClipBase*> (a)) aa->setFadeOut (te::TimeDuration::fromSeconds (s.fadeSeconds));
                }
                if (auto* bb = dynamic_cast<te::AudioClipBase*> (b)) bb->setFadeIn (te::TimeDuration::fromSeconds (s.fadeSeconds));
            }
        }
        return moved;
    }
}
