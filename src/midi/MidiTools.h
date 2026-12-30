#pragma once
// MIDI tools: the functions behind the MIDI editor's Tools menu and keys. Each works on the
// selected notes (or all notes when none are selected) of one MIDI clip, as one undo step.

#include <JuceHeader.h>
#include <set>
#include "notes/NotesCore.h"
#include "midi/Mpe.h"

namespace te = tracktion;

namespace tonkori::midi
{
    using Notes = std::vector<te::MidiNote*>;

    inline Notes allNotes (te::MidiClip& c)
    {
        Notes n;
        for (auto* x : c.getSequence().getNotes()) n.push_back (x);
        return n;
    }

    inline Notes orAll (te::MidiClip& c, const Notes& sel) { return sel.empty() ? allNotes (c) : sel; }

    inline void sortByTime (Notes& n)
    {
        std::stable_sort (n.begin(), n.end(), [] (te::MidiNote* a, te::MidiNote* b)
        {
            return a->getStartBeat() != b->getStartBeat() ? a->getStartBeat() < b->getStartBeat() : a->getNoteNumber() < b->getNoteNumber();
        });
    }

    inline juce::UndoManager* um (te::MidiClip& c) { return &c.edit.getUndoManager(); }

    /** Content beats (inside the clip) to edit beats and back: the grid follows the session's bars. */
    /** Where the content's first beat lies in the session; in a clip that repeats, on its first time round. */
    inline double contentStart (te::MidiClip& c)
    {
        const double at = c.edit.tempoSequence.toBeats (c.getPosition().getStartOfSource()).inBeats();
        return c.isLooping() ? at - c.getLoopStartBeats().inBeats() : at;
    }
    /** The earliest beat of the content a note can be put at: its first. (It was the start of the session for a clip that
        does not repeat: but the engine keeps no note before the content's first beat. One drawn there, before a clip that
        begins later in the session, lay where no clip's edge can reach, and leapt to the first beat when it was moved.) */
    inline double earliest (te::MidiClip&) { return 0.0; }
    inline double toEdit (te::MidiClip& c, double b)  { return b + contentStart (c); }
    inline double toContent (te::MidiClip& c, double b) { return b - contentStart (c); }

    inline double start (te::MidiNote* n)  { return n->getStartBeat().inBeats(); }
    inline double length (te::MidiNote* n) { return n->getLengthBeats().inBeats(); }

    inline void set (te::MidiClip& c, te::MidiNote* n, double startBeats, double lengthBeats)
    {
        n->setStartAndLength (te::BeatPosition::fromBeats (startBeats), te::BeatDuration::fromBeats (juce::jmax (1.0 / 256.0, lengthBeats)), um (c));
    }

    //==============================================================================
    /** Grid position (edit beats) for a beat, with swing on every second grid step. */
    inline double gridPoint (double editBeat, double grid, double swing)
    {
        const double k = std::round (editBeat / grid);
        double p = k * grid;
        if (swing > 0 && ((long long) k) % 2 != 0) p += swing * grid / 3.0;   // swing 100 % = triplet feel
        return p;
    }

    struct QuantiseOptions
    {
        double grid = 0.25;        // beats (1/16 = 0.25)
        double strength = 1.0;     // 0..1
        double swing = 0.0;        // 0..1
        bool starts = true, ends = false;
    };

    /** Notes just put somewhere (moved, drawn, pasted, made longer) win over what was there at their pitch: a note they begin
        inside ends where they begin; one that begins inside them loses that part; one wholly under them goes. */
    inline void settleOverlaps (te::MidiClip& c, const std::set<te::MidiNote*>& placed)
    {
        constexpr double near = 1.0e-6;
        struct Span { double from, to; int pitch; };
        std::vector<Span> over;
        for (auto* n : placed) over.push_back ({ start (n), start (n) + length (n), n->getNoteNumber() });
        for (auto* n : allNotes (c))
        {
            if (placed.count (n)) continue;
            double from = start (n), to = from + length (n);
            const double wasFrom = from, wasTo = to;
            bool gone = false;
            for (auto& s : over)
            {
                if (s.pitch != n->getNoteNumber() || s.to <= from + near || s.from >= to - near) continue;
                if (s.from > from + near) to = s.from;
                else if (s.to < to - near) from = s.to;
                else gone = true;
            }
            if (gone) c.getSequence().removeNote (*n, um (c));
            else if (from != wasFrom || to != wasTo) set (c, n, from, to - from);
        }
    }

    /** Notes moved together (quantised): of those that now begin together at one pitch one is kept, the longest; one that
        sounds into the next of its pitch ends where that begins; and they win over what they were moved onto. */
    inline void settleMoved (te::MidiClip& c, const Notes& moved)
    {
        constexpr double near = 1.0e-6;
        auto byPitch = moved;
        std::stable_sort (byPitch.begin(), byPitch.end(), [] (te::MidiNote* a, te::MidiNote* b)
        {
            if (a->getNoteNumber() != b->getNoteNumber()) return a->getNoteNumber() < b->getNoteNumber();
            if (std::abs (start (a) - start (b)) > near)  return start (a) < start (b);
            return length (a) > length (b);
        });
        std::set<te::MidiNote*> kept;
        Notes gone;
        te::MidiNote* last = nullptr;
        for (auto* n : byPitch)
        {
            if (last != nullptr && last->getNoteNumber() == n->getNoteNumber())
            {
                if (std::abs (start (n) - start (last)) <= near) { gone.push_back (n); continue; }
                if (start (last) + length (last) > start (n) + near) set (c, last, start (last), start (n) - start (last));
            }
            kept.insert (n);
            last = n;
        }
        for (auto* n : gone) c.getSequence().removeNote (*n, um (c));
        settleOverlaps (c, kept);
    }

    /** Starts, ends or both moved toward the grid. A note quantised by its start keeps its length, however short; an end
        that would land on its start, or before it, goes to the next line after it. */
    inline void quantise (te::MidiClip& c, const Notes& sel, QuantiseOptions o)
    {
        if (! (o.grid > 0.0)) return;
        const auto notes = orAll (c, sel);
        for (auto* n : notes)
        {
            const double s = toEdit (c, start (n)), e = s + length (n);
            double ns = s, ne = e;
            if (o.starts) ns = s + (gridPoint (s, o.grid, o.swing) - s) * o.strength;
            if (o.ends)
            {
                ne = e + (gridPoint (e, o.grid, o.swing) - e) * o.strength;
                if (ne - ns < 1.0e-6) ne = (std::floor (ns / o.grid + 1.0e-9) + 1.0) * o.grid;
            }
            else ne = ns + (e - s);
            set (c, n, toContent (c, ns), ne - ns);
        }
        settleMoved (c, notes);
    }

    /** Random timing (± beats) and velocity (± steps), repeatable from a seed. */
    /** A random sequence for a seed. (The first number of juce::Random from a small seed is close to nothing: with Seed 1 to
        99 the first note always went as early, and as much softer, as it could.) */
    inline juce::Random seeded (int seed)
    {
        auto z = (juce::uint64) (juce::int64) seed + 0x9e3779b97f4a7c15ull;         // (SplitMix64, as the Miniatures' serials)
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return juce::Random ((juce::int64) (z ^ (z >> 31)));
    }

    inline void humanise (te::MidiClip& c, const Notes& sel, double timingBeats, int velocityRange, int seed = 1)
    {
        auto r = seeded (seed);
        const auto notes = orAll (c, sel);
        for (auto* n : notes)
        {
            const double dt = (r.nextDouble() * 2.0 - 1.0) * timingBeats;
            set (c, n, juce::jmax (0.0, start (n) + dt), length (n));
            if (velocityRange > 0)
                n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + r.nextInt ({ -velocityRange, velocityRange + 1 })), um (c));
        }
        if (timingBeats > 0.0) settleMoved (c, notes);              // (a note pushed into the next of its pitch ends where that begins)
    }

    /** Each note lasts until the next note starts (chords end together). */
    inline void legato (te::MidiClip& c, const Notes& sel, double overlapBeats = 0.0)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        for (size_t i = 0; i < n.size(); ++i)
        {
            double next = -1;
            for (size_t j = i + 1; j < n.size(); ++j)
                if (start (n[j]) > start (n[i]) + 1e-6) { next = start (n[j]); break; }
            if (next > 0) set (c, n[i], start (n[i]), next - start (n[i]) + overlapBeats);
        }
    }

    inline void fixedLength (te::MidiClip& c, const Notes& sel, double lengthBeats)
    {
        for (auto* n : orAll (c, sel)) set (c, n, start (n), lengthBeats);
    }

    inline void transpose (te::MidiClip& c, const Notes& sel, int semitones)
    {
        for (auto* n : orAll (c, sel)) n->setNoteNumber (juce::jlimit (0, 127, n->getNoteNumber() + semitones), um (c));
    }

    inline void snapToScale (te::MidiClip& c, const Notes& sel, const notes::Scale& scale)
    {
        for (auto* n : orAll (c, sel)) n->setNoteNumber (juce::jlimit (0, 127, (int) std::lround (scale.snap (n->getNoteNumber()))), um (c));
    }

    //==============================================================================
    // velocity
    inline void setVelocity (te::MidiClip& c, const Notes& sel, int v)
    {
        for (auto* n : orAll (c, sel)) n->setVelocity (juce::jlimit (1, 127, v), um (c));
    }

    inline void offsetVelocity (te::MidiClip& c, const Notes& sel, int dv)
    {
        for (auto* n : orAll (c, sel)) n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + dv), um (c));
    }

    /** Compress (< 1) or expand (> 1) the dynamics around their average. */
    inline void scaleVelocity (te::MidiClip& c, const Notes& sel, double factor)
    {
        auto n = orAll (c, sel);
        if (n.empty()) return;
        double mean = 0;
        for (auto* x : n) mean += x->getVelocity();
        mean /= (double) n.size();
        for (auto* x : n) x->setVelocity (juce::jlimit (1, 127, (int) std::lround (mean + (x->getVelocity() - mean) * factor)), um (c));
    }

    /** A straight line of velocities from the first note to the last (crescendo / diminuendo). */
    inline void rampVelocity (te::MidiClip& c, const Notes& sel, int from, int to)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        if (n.empty()) return;
        const double s0 = start (n.front()), s1 = start (n.back());
        for (auto* x : n)
        {
            const double t = s1 > s0 ? (start (x) - s0) / (s1 - s0) : 0.0;
            x->setVelocity (juce::jlimit (1, 127, (int) std::lround (from + (to - from) * t)), um (c));
        }
    }

    inline void randomiseVelocity (te::MidiClip& c, const Notes& sel, int range, int seed = 1)
    {
        juce::Random r (seed);
        for (auto* n : orAll (c, sel)) n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + r.nextInt ({ -range, range + 1 })), um (c));
    }

    //==============================================================================
    // shape
    inline juce::Range<double> span (const Notes& n)
    {
        if (n.empty()) return {};
        double s = 1e12, e = -1e12;
        for (auto* x : n) { s = juce::jmin (s, start (x)); e = juce::jmax (e, start (x) + length (x)); }
        return { s, e };
    }

    /** Plays the selection backwards (retrograde). */
    inline void reverse (te::MidiClip& c, const Notes& sel)
    {
        auto n = orAll (c, sel);
        const auto r = span (n);
        for (auto* x : n) set (c, x, r.getStart() + (r.getEnd() - (start (x) + length (x))), length (x));
    }

    /** Mirrors pitches around an axis (default: the middle of the selection's range). */
    inline void invert (te::MidiClip& c, const Notes& sel, int axis = -1)
    {
        auto n = orAll (c, sel);
        if (n.empty()) return;
        int lo = 127, hi = 0;
        for (auto* x : n) { lo = juce::jmin (lo, x->getNoteNumber()); hi = juce::jmax (hi, x->getNoteNumber()); }
        const int sum = axis >= 0 ? 2 * axis : lo + hi;
        for (auto* x : n) x->setNoteNumber (juce::jlimit (0, 127, sum - x->getNoteNumber()), um (c));
    }

    /** Time stretch from the selection's start (2 = twice as long, 0.5 = double speed). */
    inline void stretch (te::MidiClip& c, const Notes& sel, double factor)
    {
        auto n = orAll (c, sel);
        const double s0 = span (n).getStart();
        for (auto* x : n) set (c, x, s0 + (start (x) - s0) * factor, length (x) * factor);
    }

    /** Spreads chord notes in time, like strumming (down = low to high). */
    inline void strum (te::MidiClip& c, const Notes& sel, double stepBeats, bool down = true)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        size_t i = 0;
        while (i < n.size())
        {
            size_t j = i;
            while (j + 1 < n.size() && std::abs (start (n[j + 1]) - start (n[i])) < 1e-6) ++j;
            std::vector<te::MidiNote*> chord (n.begin() + (long) i, n.begin() + (long) j + 1);
            std::sort (chord.begin(), chord.end(), [down] (te::MidiNote* a, te::MidiNote* b)
                       { return down ? a->getNoteNumber() < b->getNoteNumber() : a->getNoteNumber() > b->getNoteNumber(); });
            for (size_t k = 0; k < chord.size(); ++k)
            {
                const double s = start (chord[k]), e = s + length (chord[k]);
                const double ns = s + (double) k * stepBeats;
                set (c, chord[k], ns, juce::jmax (stepBeats, e - ns));
            }
            i = j + 1;
        }
    }

    //==============================================================================
    // harmony
    enum class ChordType { triad, seventh, sus4, power, octave };

    inline juce::StringArray chordTypeNames() { return { "Triad", "Seventh", "Sus4", "Power (5th)", "Octave" }; }

    /** Builds a chord on every selected note, inside the scale (chromatic scale = major / dominant forms). */
    inline void chordify (te::MidiClip& c, const Notes& sel, ChordType type, const notes::Scale& scale)
    {
        auto n = orAll (c, sel);
        auto& seq = c.getSequence();
        auto steps = scale.steps();
        if (scale.type == 0) steps = { 0, 2, 4, 5, 7, 9, 11 };   // chromatic: stack on the major scale
        auto diatonicUp = [&] (int root, int degreesUp)
        {
            // move up by scale degrees from the nearest scale tone at or below the root
            auto inScale = [&] (int p) { const int pc = ((p - scale.root) % 12 + 12) % 12; return std::find (steps.begin(), steps.end(), pc) != steps.end(); };
            int p = root;
            while (! inScale (p) && p > 0) --p;
            for (int d = 0; d < degreesUp; ++d) { ++p; while (! inScale (p) && p < 127) ++p; }
            return p + (root - p >= 0 ? 0 : 0);
        };
        for (auto* x : n)
        {
            const int r = x->getNoteNumber();
            std::vector<int> add;
            switch (type)
            {
                case ChordType::triad:   add = { diatonicUp (r, 2), diatonicUp (r, 4) }; break;
                case ChordType::seventh: add = { diatonicUp (r, 2), diatonicUp (r, 4), diatonicUp (r, 6) }; break;
                case ChordType::sus4:    add = { diatonicUp (r, 3), diatonicUp (r, 4) }; break;
                case ChordType::power:   add = { r + 7 }; break;
                case ChordType::octave:  add = { r + 12 }; break;
            }
            for (int p : add)
                if (p > r && p <= 127)
                    seq.addNote (p, x->getStartBeat(), x->getLengthBeats(), x->getVelocity(), x->getColour(), um (c));
        }
    }

    enum class ArpPattern { up, down, upDown, random };
    inline juce::StringArray arpPatternNames() { return { "Up", "Down", "Up and down", "Random" }; }

    /** Turns each chord into a run of its notes at the grid rate, for the chord's length. */
    inline void arpeggiate (te::MidiClip& c, const Notes& sel, double rateBeats, ArpPattern pattern, int seed = 1)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        auto& seq = c.getSequence();
        juce::Random rnd (seed);
        size_t i = 0;
        while (i < n.size())
        {
            size_t j = i;
            while (j + 1 < n.size() && std::abs (start (n[j + 1]) - start (n[i])) < 1e-6) ++j;
            std::vector<te::MidiNote*> chord (n.begin() + (long) i, n.begin() + (long) j + 1);
            i = j + 1;
            if (chord.size() < 2) continue;
            std::sort (chord.begin(), chord.end(), [] (te::MidiNote* a, te::MidiNote* b) { return a->getNoteNumber() < b->getNoteNumber(); });
            std::vector<int> pitches, vels;
            for (auto* x : chord) { pitches.push_back (x->getNoteNumber()); vels.push_back (x->getVelocity()); }
            const double s0 = start (chord.front());
            double len = 0;
            for (auto* x : chord) len = juce::jmax (len, length (x));
            std::vector<int> order;
            const int k = (int) pitches.size();
            if (pattern == ArpPattern::up)     for (int q = 0; q < k; ++q) order.push_back (q);
            if (pattern == ArpPattern::down)   for (int q = k - 1; q >= 0; --q) order.push_back (q);
            if (pattern == ArpPattern::upDown) { for (int q = 0; q < k; ++q) order.push_back (q); for (int q = k - 2; q > 0; --q) order.push_back (q); }
            const int colour = chord.front()->getColour();
            for (auto* x : chord) seq.removeNote (*x, um (c));
            const int steps = juce::jmax (1, (int) std::floor (len / rateBeats + 1e-6));
            for (int s = 0; s < steps; ++s)
            {
                const int q = pattern == ArpPattern::random ? rnd.nextInt (k) : order[(size_t) (s % (int) order.size())];
                seq.addNote (pitches[(size_t) q], te::BeatPosition::fromBeats (s0 + s * rateBeats), te::BeatDuration::fromBeats (rateBeats * 0.95),
                             vels[(size_t) q], colour, um (c));
            }
        }
    }

    //==============================================================================
    // cut and join
    /** Cuts notes into pieces of the grid length ("chop", for rolls and stutters). */
    inline void chop (te::MidiClip& c, const Notes& sel, double grid)
    {
        auto& seq = c.getSequence();
        for (auto* n : orAll (c, sel))
        {
            const double s = start (n), e = s + length (n);
            if (e - s <= grid * 1.001) continue;
            const int p = n->getNoteNumber(), v = n->getVelocity(), col = n->getColour();
            set (c, n, s, grid);
            for (double t = s + grid; t < e - 1e-6; t += grid)
                seq.addNote (p, te::BeatPosition::fromBeats (t), te::BeatDuration::fromBeats (juce::jmin (grid, e - t)), v, col, um (c));
        }
    }

    /** Splits notes at a beat (content beats). */
    inline void splitAt (te::MidiClip& c, const Notes& sel, double beat)
    {
        auto& seq = c.getSequence();
        for (auto* n : orAll (c, sel))
        {
            const double s = start (n), e = s + length (n);
            if (beat <= s + 1e-6 || beat >= e - 1e-6) continue;
            auto* second = tonkori::mpe::copyNote (seq, *n, te::BeatPosition::fromBeats (beat), um (c));
            set (c, n, s, beat - s);
            if (second != nullptr)
            {
                second->setStartAndLength (te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (e - beat), um (c));
                tonkori::mpe::splitExpression (*n, *second, beat - s, um (c));    // each half keeps its own bend, pressure and slide
            }
        }
    }

    /** Joins notes of the same pitch that touch or overlap. */
    inline void glue (te::MidiClip& c, const Notes& sel, double gapBeats = 1.0 / 64.0)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        auto& seq = c.getSequence();
        std::vector<te::MidiNote*> removed;
        for (size_t i = 0; i < n.size(); ++i)
        {
            if (std::find (removed.begin(), removed.end(), n[i]) != removed.end()) continue;
            for (size_t j = i + 1; j < n.size(); ++j)
            {
                if (n[j]->getNoteNumber() != n[i]->getNoteNumber()) continue;
                if (std::find (removed.begin(), removed.end(), n[j]) != removed.end()) continue;
                const double e = start (n[i]) + length (n[i]);
                if (start (n[j]) > e + gapBeats) break;
                set (c, n[i], start (n[i]), juce::jmax (e, start (n[j]) + length (n[j])) - start (n[i]));
                removed.push_back (n[j]);
            }
        }
        for (auto* x : removed) seq.removeNote (*x, um (c));
    }

    /** Removes stacked duplicates and trims same-pitch overlaps; drops notes shorter than a minimum. */
    inline int cleanUp (te::MidiClip& c, const Notes& sel, double minLengthBeats = 0.0)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        auto& seq = c.getSequence();
        std::vector<te::MidiNote*> removed;
        for (size_t i = 0; i < n.size(); ++i)
        {
            if (std::find (removed.begin(), removed.end(), n[i]) != removed.end()) continue;
            if (length (n[i]) < minLengthBeats) { removed.push_back (n[i]); continue; }
            for (size_t j = i + 1; j < n.size(); ++j)
            {
                if (n[j]->getNoteNumber() != n[i]->getNoteNumber()) continue;
                if (std::abs (start (n[j]) - start (n[i])) < 1e-6) { removed.push_back (n[j]); continue; }
                if (start (n[j]) < start (n[i]) + length (n[i])) set (c, n[i], start (n[i]), start (n[j]) - start (n[i]));
                break;
            }
        }
        for (auto* x : removed) seq.removeNote (*x, um (c));
        return (int) removed.size();
    }

    //==============================================================================
    /** Euclidean rhythm: k hits spread as evenly as possible over n steps (Bjorklund). */
    inline std::vector<bool> euclid (int hits, int steps, int rotate = 0)
    {
        std::vector<bool> out ((size_t) juce::jmax (0, steps), false);
        if (steps <= 0 || hits <= 0) return out;
        hits = juce::jmin (hits, steps);
        for (int i = 0; i < steps; ++i)
            out[(size_t) (((i + rotate) % steps + steps) % steps)] = ((i * hits) % steps) < hits;
        return out;
    }

    //==============================================================================
    /** Grid choices shown in the editor. beats: its length where a bar is four quarters; bars: how many bars it is (0 for
        a part of one), so that a bar is a bar in any metre. The first thirteen keep their places: they are numbered in the
        panel's tools and in the tests. The ladders of midi/MidiGrid.h put them all in order. */
    struct Grid { const char* name; double beats; int bars = 0; };
    inline const std::vector<Grid>& grids()
    {
        static const std::vector<Grid> g {
            { "1 bar", 4.0, 1 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 }, { "1/64", 0.0625 },
            { "1/4 triplet", 2.0 / 3.0 }, { "1/8 triplet", 1.0 / 3.0 }, { "1/16 triplet", 1.0 / 6.0 },
            { "1/4 dotted", 1.5 }, { "1/8 dotted", 0.75 }, { "1/16 dotted", 0.375 },
            { "2 bars", 8.0, 2 }, { "4 bars", 16.0, 4 }, { "8 bars", 32.0, 8 },
            { "1/2 triplet", 4.0 / 3.0 }, { "1/32 triplet", 1.0 / 12.0 }, { "1/64 triplet", 1.0 / 24.0 },
            { "1/2 dotted", 3.0 }, { "1/32 dotted", 0.1875 }, { "1/64 dotted", 0.09375 } };
        return g;
    }

    /** General MIDI drum names (for the drum view). */
    inline juce::String gmDrumName (int note)
    {
        static const std::map<int, const char*> names {
            { 35, "Acoustic Kick" }, { 36, "Kick" }, { 37, "Side Stick" }, { 38, "Snare" }, { 39, "Clap" }, { 40, "Electric Snare" },
            { 41, "Low Floor Tom" }, { 42, "Closed Hi-Hat" }, { 43, "High Floor Tom" }, { 44, "Pedal Hi-Hat" }, { 45, "Low Tom" },
            { 46, "Open Hi-Hat" }, { 47, "Low-Mid Tom" }, { 48, "Hi-Mid Tom" }, { 49, "Crash" }, { 50, "High Tom" }, { 51, "Ride" },
            { 52, "China" }, { 53, "Ride Bell" }, { 54, "Tambourine" }, { 55, "Splash" }, { 56, "Cowbell" }, { 57, "Crash 2" },
            { 58, "Vibraslap" }, { 59, "Ride 2" }, { 60, "Hi Bongo" }, { 61, "Low Bongo" }, { 62, "Mute Hi Conga" }, { 63, "Open Hi Conga" },
            { 64, "Low Conga" }, { 65, "High Timbale" }, { 66, "Low Timbale" }, { 67, "High Agogo" }, { 68, "Low Agogo" }, { 69, "Cabasa" },
            { 70, "Maracas" }, { 71, "Short Whistle" }, { 72, "Long Whistle" }, { 73, "Short Guiro" }, { 74, "Long Guiro" }, { 75, "Claves" },
            { 76, "Hi Wood Block" }, { 77, "Low Wood Block" }, { 78, "Mute Cuica" }, { 79, "Open Cuica" }, { 80, "Mute Triangle" }, { 81, "Open Triangle" } };
        auto it = names.find (note);
        return it != names.end() ? juce::String (it->second) : notes::noteName (note);
    }
}
