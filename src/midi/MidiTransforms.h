#pragma once

#include "midi/MidiEdits.h"
#include "midi/ClipTime.h"

/*  The fuller forms of the MIDI tools (editing feel, 2): what the Transform and Generate pages do with all their controls. The
    shorter forms in MidiTools.h and MidiTools12.h stay for the menus. Everything random is repeatable from its seed. */

namespace tonkori::midi
{
    /** A drawn line from 0 to 1: points in order, straight between them. */
    using Curve = std::vector<std::pair<double, double>>;
    inline double valueOn (const Curve& c, double u)
    {
        if (c.empty()) return 0.5;
        if (u <= c.front().first) return c.front().second;
        for (size_t i = 1; i < c.size(); ++i)
            if (u <= c[i].first)
            {
                const double w = c[i].first - c[i - 1].first;
                return w <= 1.0e-9 ? c[i].second : c[i - 1].second + (c[i].second - c[i - 1].second) * (u - c[i - 1].first) / w;
            }
        return c.back().second;
    }
    /** A preset as points: enough of them for a wave to look like one. */
    inline Curve curveOf (Shape s)
    {
        switch (s)
        {
            case Shape::rampUp:   return { { 0.0, 0.0 }, { 1.0, 1.0 } };
            case Shape::rampDown: return { { 0.0, 1.0 }, { 1.0, 0.0 } };
            case Shape::saw:      return { { 0.0, 0.0 }, { 0.999, 1.0 }, { 1.0, 0.0 } };
            case Shape::square:   return { { 0.0, 1.0 }, { 0.499, 1.0 }, { 0.5, 0.0 }, { 1.0, 0.0 } };
            case Shape::arch: case Shape::dip: case Shape::sine: break;
        }
        Curve c;
        for (int i = 0; i <= 8; ++i) c.push_back ({ i / 8.0, juce::jlimit (0.0, 1.0, shapeAt (s, i / 8.0)) });
        return c;
    }

    /** Notes that begin together, low to high, group by group in time. */
    inline std::vector<Notes> chordsOf (Notes n)
    {
        sortByTime (n);
        std::vector<Notes> out;
        for (auto* x : n)
        {
            if (out.empty() || std::abs (start (x) - start (out.back().front())) > 1.0e-6) out.emplace_back();
            out.back().push_back (x);
        }
        for (auto& g : out) std::sort (g.begin(), g.end(), [] (auto* a, auto* b) { return a->getNoteNumber() < b->getNoteNumber(); });
        return out;
    }
    inline int moved (int pitch, int by, const notes::Scale* scale) { return scale != nullptr ? stepInScale (pitch, by, *scale) : pitch + by; }

    //==============================================================================
    enum class ArpStyle { up, down, upDown, downUp, upAndDown, downAndUp, converge, diverge, conDiverge, pinkyUp, pinkyUpDown, thumbUp, thumbUpDown, asPlayed, chord, random, randomOther, randomOnce };
    inline juce::StringArray arpStyleNames()
    {
        return { "Up", "Down", "Up, down", "Down, up", "Up and down (ends twice)", "Down and up (ends twice)", "Converge", "Diverge", "Converge, diverge",
                 "Top note between, up", "Top note between, up and down", "Low note between, up", "Low note between, up and down", "As written", "Chord", "Random", "Random, each once", "Random, then the same" };
    }
    struct ArpOptions { ArpStyle style = ArpStyle::up; double rate = 0.25, gate = 0.95; int distance = 12, repeats = 0, seed = 1; };

    /** The order a chord of k notes is played in, once through (indices from the lowest). */
    inline std::vector<int> arpOrder (ArpStyle style, int k, juce::Random& r)
    {
        std::vector<int> up, down, o;
        for (int i = 0; i < k; ++i) { up.push_back (i); down.push_back (k - 1 - i); }
        auto add = [&o] (const std::vector<int>& v, int from = 0, int less = 0) { o.insert (o.end(), v.begin() + juce::jmin (from, (int) v.size()), v.end() - juce::jmin (less, (int) v.size() - juce::jmin (from, (int) v.size()))); };
        std::vector<int> in;
        for (int a = 0, b = k - 1; a <= b; ++a, --b) { in.push_back (a); if (b != a) in.push_back (b); }
        const std::vector<int> out (in.rbegin(), in.rend());
        switch (style)
        {
            case ArpStyle::up: case ArpStyle::asPlayed: case ArpStyle::chord: return up;
            case ArpStyle::down:       return down;
            case ArpStyle::upDown:     add (up); if (k > 2) add (down, 1, 1); return o;
            case ArpStyle::downUp:     add (down); if (k > 2) add (up, 1, 1); return o;
            case ArpStyle::upAndDown:  add (up); add (down); return o;
            case ArpStyle::downAndUp:  add (down); add (up); return o;
            case ArpStyle::converge:   return in;
            case ArpStyle::diverge:    return out;
            case ArpStyle::conDiverge: add (in); if (k > 2) add (out, 1, 1); return o;
            case ArpStyle::pinkyUp:    for (int i = 0; i < juce::jmax (1, k - 1); ++i) { o.push_back (i); if (k > 1) o.push_back (k - 1); } return o;
            case ArpStyle::pinkyUpDown: { auto w = arpOrder (ArpStyle::upDown, juce::jmax (1, k - 1), r); for (int i : w) { o.push_back (i); if (k > 1) o.push_back (k - 1); } return o; }
            case ArpStyle::thumbUp:    if (k < 2) return up; for (int i = 1; i < k; ++i) { o.push_back (0); o.push_back (i); } return o;
            case ArpStyle::thumbUpDown: { if (k < 2) return up; auto w = arpOrder (ArpStyle::upDown, k - 1, r); for (int i : w) { o.push_back (0); o.push_back (i + 1); } return o; }
            case ArpStyle::random:     for (int i = 0; i < k; ++i) o.push_back (r.nextInt (k)); return o;
            case ArpStyle::randomOther: case ArpStyle::randomOnce: o = up; for (int i = k - 1; i > 0; --i) std::swap (o[(size_t) i], o[(size_t) r.nextInt (i + 1)]); return o;
        }
        return up;
    }

    /** Each chord becomes a run of its notes, for as long as it lasts; with repeats, each time through it goes on by a distance. */
    inline void arpeggio (te::MidiClip& c, const Notes& sel, const ArpOptions& o, const notes::Scale* scale)
    {
        auto& seq = c.getSequence();
        juce::Random r (o.seed);
        for (auto& chord : chordsOf (orAll (c, sel)))
        {
            if (chord.size() < 2 && o.repeats == 0) continue;
            struct Was { int pitch, velocity; };
            std::vector<Was> was;
            auto written = chord;
            if (o.style == ArpStyle::asPlayed) std::sort (written.begin(), written.end(), [&seq] (auto* a, auto* b) { return seq.state.indexOf (a->state) < seq.state.indexOf (b->state); });
            double len = 0;
            for (auto* n : written) { was.push_back ({ n->getNoteNumber(), n->getVelocity() }); len = juce::jmax (len, length (n)); }
            const double from = start (chord.front());
            const int colour = chord.front()->getColour(), k = (int) was.size();
            for (auto* n : chord) seq.removeNote (*n, um (c));
            auto order = arpOrder (o.style, k, r);
            const int steps = juce::jmax (1, (int) std::floor (len / o.rate + 1.0e-6));
            for (int s = 0, at = 0, round = 0; s < steps; ++s)
            {
                const int by = o.distance * (round % (o.repeats + 1));
                auto put = [&] (int i)
                {
                    const int p = moved (was[(size_t) i].pitch, by, scale);
                    if (p >= 0 && p < 128) seq.addNote (p, te::BeatPosition::fromBeats (from + s * o.rate), te::BeatDuration::fromBeats (juce::jmax (1.0 / 128.0, o.rate * o.gate)), was[(size_t) i].velocity, colour, um (c));
                };
                if (o.style == ArpStyle::chord) { for (int i = 0; i < k; ++i) put (i); ++round; continue; }
                put (order[(size_t) at]);
                if (++at < (int) order.size()) continue;
                at = 0; ++round;
                if (o.style == ArpStyle::random || o.style == ArpStyle::randomOther) order = arpOrder (o.style, k, r);
            }
        }
    }

    /** Notes cut into parts, some of them silent. on: a bit for each step of the pattern (16 at most), taken round and round. */
    struct ChopOptions { int parts = 4, patternLength = 4; juce::uint32 on = 0xf; double emphasis = 0.0, stretch = 0.0, variation = 0.0; int seed = 1; };
    inline Notes chopInto (te::MidiClip& c, const Notes& sel, const ChopOptions& o)
    {
        Notes left;
        auto& seq = c.getSequence();
        juce::Random r (o.seed);
        for (auto* n : orAll (c, sel))
        {
            const double from = start (n), len = length (n);
            const int parts = juce::jlimit (1, 64, o.parts), v = n->getVelocity();
            // each part's share of the note: equal; the first of each round longer (or shorter); loosened at random
            std::vector<double> share;
            double all = 0;
            for (int k = 0; k < parts; ++k)
            {
                const double w = (k % o.patternLength == 0 ? std::pow (2.0, o.stretch) : 1.0) * (1.0 + o.variation * (r.nextDouble() * 1.6 - 0.8));
                share.push_back (juce::jmax (0.05, w)); all += share.back();
            }
            double at = from;
            std::vector<std::array<double, 3>> pieces;                // start, length, velocity
            for (int k = 0; k < parts; ++k)
            {
                const double w = len * share[(size_t) k] / all;
                if ((o.on >> (k % o.patternLength)) & 1u) pieces.push_back ({ at, w, k % o.patternLength == 0 ? (double) v : v * (1.0 - o.emphasis * 0.7) });
                at += w;
            }
            for (auto& p : pieces)
                if (auto* m = tonkori::mpe::copyNote (seq, *n, te::BeatPosition::fromBeats (p[0]), um (c)))
                {
                    set (c, m, p[0], p[1]);
                    m->setVelocity (juce::jlimit (1, 127, juce::roundToInt (p[2])), um (c));
                    left.push_back (m);
                }
            seq.removeNote (*n, um (c));
        }
        return left;
    }

    /** Passing notes that wander from the straight line between two notes by up to so many semitones. */
    inline int connectSpread (te::MidiClip& c, const Notes& sel, const ConnectOptions& o, int spread, const notes::Scale& scale)
    {
        const auto before = allNotes (c);
        const int made = connect (c, sel, o, scale);
        if (spread <= 0) return made;
        juce::Random r (o.seed + 1000);
        for (auto* n : allNotes (c))
        {
            if (std::find (before.begin(), before.end(), n) != before.end()) continue;
            int p = n->getNoteNumber() + r.nextInt ({ -spread, spread + 1 });
            if (scale.type != 0) p = (int) scale.snap (p);
            n->setNoteNumber (juce::jlimit (0, 127, p), um (c));
        }
        return made;
    }

    /** A flam or grace notes, on some of the notes; from above, below, or at the same pitch. */
    inline Notes ornamentSome (te::MidiClip& c, const Notes& sel, double chance, int seed)
    {
        Notes some;
        juce::Random r (seed);
        for (auto* n : orAll (c, sel)) if (r.nextDouble() < chance) some.push_back (n);
        return some;
    }

    /** The notes' places in time passed among them (rotated, turned round, shuffled); or all moved along by grid steps, those
        that leave the end coming in again at the start. */
    inline void recombinePlaces (te::MidiClip& c, const Notes& sel, RecombineMode m, int amount, bool onGrid, double grid, int seed)
    {
        auto groups = chordsOf (orAll (c, sel));
        if (groups.empty()) return;
        if (onGrid && m == RecombineMode::rotate)
        {
            const auto sp = span (orAll (c, sel));
            const double len = juce::jmax (grid, std::ceil (sp.getLength() / grid - 1.0e-6) * grid);
            for (auto& g : groups) for (auto* n : g)
            {
                const double at = std::fmod (start (n) - sp.getStart() + amount * grid, len);
                set (c, n, sp.getStart() + (at < -1.0e-9 ? at + len : juce::jmax (0.0, at)), length (n));
            }
            return;
        }
        if (groups.size() < 2) return;
        std::vector<double> at;
        for (auto& g : groups) at.push_back (start (g.front()));
        const int k = (int) at.size();
        if (m == RecombineMode::rotate) std::rotate (at.begin(), at.begin() + ((amount % k) + k) % k, at.end());
        else if (m == RecombineMode::mirror) std::reverse (at.begin(), at.end());
        else { juce::Random r (seed); for (int i = k - 1; i > 0; --i) std::swap (at[(size_t) i], at[(size_t) r.nextInt (i + 1)]); }
        for (size_t i = 0; i < groups.size(); ++i) for (auto* n : groups[i]) set (c, n, at[i], length (n));
    }

    /** A chord's notes later or earlier, from the low end and from the high end; tension bends what lies between. Ends stay. */
    inline void strumEnds (te::MidiClip& c, const Notes& sel, double low, double high, double tension)
    {
        for (auto& chord : chordsOf (orAll (c, sel)))
        {
            const int k = (int) chord.size();
            if (k < 2) continue;
            for (int i = 0; i < k; ++i)
            {
                const double u = std::pow ((double) i / (k - 1), std::pow (2.0, tension * 2.0));
                const double s = start (chord[(size_t) i]), e = s + length (chord[(size_t) i]), to = juce::jmax (earliest (c), s + low * (1.0 - u) + high * u);
                set (c, chord[(size_t) i], to, juce::jmax (1.0 / 64.0, e - to));
            }
        }
    }

    /** Time runs faster or slower along the notes: speed is a line of octaves (0.5: as it was, 1: four times as fast, 0: a quarter). */
    struct WarpOptions { Curve speed; bool keepRange = true, ends = true; double quantise = 0.0; };
    inline void warpBySpeed (te::MidiClip& c, const Notes& sel, const WarpOptions& o)
    {
        const auto n = orAll (c, sel);
        const auto sp = span (n);
        if (sp.getLength() <= 1.0e-9) return;
        constexpr int steps = 512;
        std::vector<double> time (steps + 1, 0.0);
        for (int i = 0; i < steps; ++i) time[(size_t) i + 1] = time[(size_t) i] + std::pow (2.0, -4.0 * (valueOn (o.speed, (i + 0.5) / steps) - 0.5)) / steps;
        const double scale = o.keepRange ? 1.0 / time.back() : 1.0;
        auto warp = [&] (double t)
        {
            const double u = juce::jlimit (0.0, 1.0, (t - sp.getStart()) / sp.getLength()) * steps;
            const int i = juce::jmin (steps - 1, (int) u);
            return sp.getStart() + sp.getLength() * scale * (time[(size_t) i] + (time[(size_t) i + 1] - time[(size_t) i]) * (u - i));
        };
        for (auto* x : n)
        {
            double s = warp (start (x));
            const double e = o.ends ? warp (start (x) + length (x)) : s + length (x);
            if (o.quantise > 0) s = toContent (c, std::round (toEdit (c, s) / o.quantise) * o.quantise);
            set (c, x, s, juce::jmax (1.0 / 128.0, e - s));
        }
    }

    /** Velocities from a drawn line, along the notes' time or round and round in parts of it. */
    inline void velocityFrom (te::MidiClip& c, const Notes& sel, const Curve& curve, int lo, int hi, int cycles, double rotate, double every = 0.0)
    {
        const auto n = orAll (c, sel);
        double first = 1.0e12, last = -1.0e12;
        for (auto* x : n) { first = juce::jmin (first, start (x)); last = juce::jmax (last, start (x)); }
        for (auto* x : n)
        {
            double u = every > 0.0 ? (start (x) - first) / every : last - first > 1.0e-9 ? (start (x) - first) / (last - first) * cycles : 0.0;
            const bool atTheEnd = every <= 0.0 && rotate == 0.0 && start (x) >= last - 1.0e-9 && last > first;
            u = atTheEnd ? 1.0 : std::fmod (u + rotate, 1.0);
            x->setVelocity (juce::jlimit (1, 127, (int) std::lround (lo + (hi - lo) * valueOn (curve, u))), um (c));
        }
    }

    //==============================================================================
    // Generators
    inline te::MidiNote* put (te::MidiClip& c, int pitch, double at, double len, int velocity)
    {
        if (pitch < 0 || pitch > 127) return nullptr;
        return c.getSequence().addNote (pitch, te::BeatPosition::fromBeats (at), te::BeatDuration::fromBeats (juce::jmax (1.0 / 128.0, len)), juce::jlimit (1, 127, velocity), 0, um (c));
    }

    /** One pitch on a pattern of up to 16 steps: how many of them sound, in which order they come in, and where the accents fall. */
    struct PatternOptions { int pitch = 36, steps = 8, pattern = 1, density = 4; double rate = 0.25; double split = 0.0; int shift = 0, velocity = 80, accent = 112, accentEvery = 4, accentFrom = 0, seed = 1; };
    inline std::vector<bool> patternOf (const PatternOptions& o)
    {
        const int n = juce::jlimit (1, 16, o.steps), hits = juce::jlimit (0, n, o.density);
        std::vector<bool> on ((size_t) n, false);
        if (o.pattern <= 1) on = euclid (hits, n, 0);                      // the first: spread as evenly as can be
        else
        {
            std::vector<int> order;
            for (int i = 0; i < n; ++i) order.push_back (i);
            juce::Random r (o.pattern);
            for (int i = 0; i < 8; ++i) r.nextInt();
            for (int i = n - 1; i > 0; --i) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
            for (int i = 0; i < hits; ++i) on[(size_t) order[(size_t) i]] = true;
        }
        std::rotate (on.begin(), on.begin() + ((-o.shift % n) + n) % n, on.end());
        return on;
    }
    inline int pattern (te::MidiClip& c, juce::Range<double> r, const PatternOptions& o)
    {
        const auto on = patternOf (o);
        juce::Random rnd (o.seed);
        int made = 0, k = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1.0e-9; b += o.rate, ++k)
        {
            if (! on[(size_t) k % on.size()]) continue;
            const bool accent = o.accentEvery > 0 && ((k - o.accentFrom) % o.accentEvery + o.accentEvery) % o.accentEvery == 0;
            const int v = accent ? o.accent : o.velocity;
            const bool two = rnd.nextDouble() < o.split;
            if (put (c, o.pitch, b, o.rate * (two ? 0.45 : 0.9), v)) ++made;
            if (two && put (c, o.pitch, b + o.rate * 0.5, o.rate * 0.45, juce::roundToInt (v * 0.85))) ++made;
        }
        return made;
    }

    /** Notes by chance: on so much of the grid's steps, never more at once than there are voices. */
    inline int seedVoices (te::MidiClip& c, juce::Range<double> r, const SeedOptions& o, int voices, double density, const notes::Scale& scale)
    {
        juce::Random rnd (o.seed);
        std::vector<double> busy ((size_t) juce::jmax (1, voices), -1.0e9);           // when each voice is free again
        int made = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1.0e-9; b += o.grid)
            for (auto& until : busy)
            {
                if (until > b + 1.0e-9 || rnd.nextDouble() >= density) continue;
                int p = o.low + rnd.nextInt (juce::jmax (1, o.high - o.low + 1));
                if (scale.type != 0) p = juce::jlimit (o.low, o.high, (int) scale.snap (p));
                const double len = juce::jmin (r.getEnd() - b, juce::jmax (o.grid * 0.5, std::round ((o.minLength + rnd.nextDouble() * (o.maxLength - o.minLength)) / o.grid * 2.0) * o.grid * 0.5));
                if (put (c, p, b, len, o.minVel + rnd.nextInt (juce::jmax (1, o.maxVel - o.minVel + 1)))) ++made;
                until = b + len;
            }
        return made;
    }

    /** A melody from a drawn line. Density: how many of the steps sound; tie: how many last until the next that does; jitter:
        how far each may stray from the line, of the range. */
    struct LineOptions { Curve line; int low = 60, high = 79; double rate = 0.5, density = 1.0, tie = 0.0, jitter = 0.0; int velocity = 100, seed = 1; };
    inline int melodyFrom (te::MidiClip& c, juce::Range<double> r, const LineOptions& o, const notes::Scale& scale)
    {
        juce::Random rnd (o.seed);
        te::MidiNote* last = nullptr;
        bool tied = false;
        int made = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1.0e-9; b += o.rate)
        {
            const bool sounds = rnd.nextDouble() < o.density;
            const double stray = (rnd.nextDouble() * 2.0 - 1.0) * o.jitter, holds = rnd.nextDouble();
            if (! sounds) continue;
            if (last != nullptr && tied) set (c, last, start (last), b - start (last));
            int p = (int) std::lround (o.low + (o.high - o.low) * juce::jlimit (0.0, 1.0, valueOn (o.line, (b - r.getStart()) / juce::jmax (1.0e-9, r.getLength())) + stray));
            if (scale.type != 0) p = (int) scale.snap (p);
            last = put (c, juce::jlimit (0, 127, p), b, o.rate * 0.9, o.velocity);
            tied = holds < o.tie;
            if (last != nullptr) ++made;
        }
        if (last != nullptr && tied) set (c, last, start (last), r.getEnd() - start (last));
        return made;
    }

    /** One chord of a progression: a degree of the scale, what stands on it, which note is lowest, how long, how late. */
    struct ChordCell { int degree = 1, kind = 0, inversion = 0; double beats = 4.0, late = 0.0; };
    inline juce::StringArray chordKindNames() { return { "Triad", "Seventh", "Ninth", "Sixth", "Sus 2", "Sus 4", "Fifth" }; }
    inline std::vector<int> pitchesOf (const ChordCell& cell, int centre, notes::Scale scale)
    {
        if (scale.type == 0) scale.type = 1;
        static const std::vector<std::vector<int>> stacks { { 0, 2, 4 }, { 0, 2, 4, 6 }, { 0, 2, 4, 6, 8 }, { 0, 2, 4, 5 }, { 0, 1, 4 }, { 0, 3, 4 }, { 0, 4 } };
        const auto steps = scale.steps();
        const int ns = (int) steps.size(), at = ((cell.degree - 1) % ns + ns) % ns;
        int root = scale.root + steps[(size_t) at];
        root += 12 * (int) std::lround ((centre - root) / 12.0);
        std::vector<int> p;
        for (int d : stacks[(size_t) juce::jlimit (0, (int) stacks.size() - 1, cell.kind)]) p.push_back (d == 0 ? root : stepInScale (root, d, scale));
        for (int i = 0; i < cell.inversion; ++i) { p.push_back (p.front() + 12); p.erase (p.begin()); }
        for (int i = 0; i > cell.inversion; --i) { p.insert (p.begin(), p.back() - 12); p.pop_back(); }
        return p;
    }
    inline int progression (te::MidiClip& c, juce::Range<double> r, const std::vector<ChordCell>& cells, int centre, int velocity, const notes::Scale& scale)
    {
        int made = 0;
        if (cells.empty()) return 0;
        double b = r.getStart();
        for (size_t k = 0; b < r.getEnd() - 1.0e-9; ++k)
        {
            const auto& cell = cells[k % cells.size()];
            const double len = juce::jmin (juce::jmax (0.25, cell.beats), r.getEnd() - b), late = juce::jlimit (0.0, len * 0.9, cell.late);
            for (int p : pitchesOf (cell, centre, scale)) if (put (c, p, b + late, (len - late) * 0.98, velocity)) ++made;
            b += juce::jmax (0.25, cell.beats);
        }
        return made;
    }
}
