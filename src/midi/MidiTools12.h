#pragma once
// MIDI Tools after Ableton Live 12: the transformations (Connect, Ornament, Recombine, Span, Time Warp, Velocity
// Shaper) and generators (Rhythm, Seed, Shape, Stacks, Euclidean), and the editing commands Live 12 added
// (Join, Fit to Time Range, Deactivate, transpose within the scale). Each works on the selected notes (or all of
// them) of one clip, in content beats, with deterministic seeds so a preview repeats exactly.

#include "midi/MidiTools.h"
#include "midi/NoteVariation.h"

namespace tonkori::midi
{
    /** Live 12 Join (Cmd-J): the selected notes of each pitch become one note, from the first start to the last end. */
    inline void join (te::MidiClip& c, const Notes& sel)
    {
        std::map<int, std::vector<te::MidiNote*>> byPitch;
        for (auto* n : sel) byPitch[n->getNoteNumber()].push_back (n);
        auto& seq = c.getSequence();
        for (auto& [p, notes] : byPitch)
        {
            if (notes.size() < 2) continue;
            sortByTime (notes);
            double s = 1e12, e = -1e12;
            for (auto* n : notes) { s = juce::jmin (s, start (n)); e = juce::jmax (e, start (n) + length (n)); }
            set (c, notes.front(), s, e - s);
            for (size_t i = 1; i < notes.size(); ++i) seq.removeNote (*notes[i], um (c));
        }
    }

    /** Live 12 Fit to Time Range (Cmd-Opt-J): the notes' span scaled onto a range (content beats). */
    inline void fitToRange (te::MidiClip& c, const Notes& sel, juce::Range<double> target)
    {
        auto n = orAll (c, sel);
        const auto sp = span (n);
        if (sp.getLength() <= 1e-9 || target.getLength() <= 1e-9) return;
        const double k = target.getLength() / sp.getLength();
        for (auto* x : n) set (c, x, target.getStart() + (start (x) - sp.getStart()) * k, length (x) * k);
    }

    /** Deactivate (0): toggles; if any selected note plays, all become deactivated, else all play again. */
    inline void toggleDeactivated (te::MidiClip& c, const Notes& sel)
    {
        bool anyActive = false;
        for (auto* n : sel) anyActive = anyActive || ! n->isMute();
        for (auto* n : sel) n->setMute (anyActive, um (c));
    }

    /** Pitch moved by scale degrees (the scale's own steps), as Live 12 does with the arrow keys in scale mode. */
    inline int stepInScale (int pitch, int degrees, const notes::Scale& scale)
    {
        auto steps = scale.steps();
        auto inScale = [&] (int p) { const int pc = ((p - scale.root) % 12 + 12) % 12; return std::find (steps.begin(), steps.end(), pc) != steps.end(); };
        int p = pitch;
        const int dir = degrees >= 0 ? 1 : -1;
        for (int d = 0; d < std::abs (degrees); ++d)
        {
            p += dir;
            while (p > 0 && p < 127 && ! inScale (p)) p += dir;
        }
        return juce::jlimit (0, 127, p);
    }

    inline void transposeInScale (te::MidiClip& c, const Notes& sel, int degrees, const notes::Scale& scale)
    {
        for (auto* n : orAll (c, sel)) n->setNoteNumber (stepInScale (n->getNoteNumber(), degrees, scale), um (c));
    }

    //==============================================================================
    // Transformations

    /** Connect: notes between notes. Between each note and the next (in time), passing notes on the rate's grid walk
        from the one's pitch toward the next's within the scale. Density (0..1) is the chance of each passing note. */
    struct ConnectOptions { double rate = 0.25; double density = 1.0; int seed = 1; double velocityScale = 0.8; bool tie = false; };
    inline int connect (te::MidiClip& c, const Notes& sel, const ConnectOptions& o, const notes::Scale& scale)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        auto& seq = c.getSequence();
        juce::Random rnd (o.seed);
        int made = 0;
        struct Add { int p, v; double s, l; };
        std::vector<Add> adds;
        for (size_t i = 0; i + 1 < n.size(); ++i)
        {
            const double from = start (n[i]) + juce::jmax (length (n[i]), o.rate), to = start (n[i + 1]);
            if (to - from < o.rate - 1e-9) continue;
            const int steps = (int) std::floor ((to - from) / o.rate + 1e-9);
            const int p0 = n[i]->getNoteNumber(), p1 = n[i + 1]->getNoteNumber();
            for (int k = 0; k < steps; ++k)
            {
                if (rnd.nextDouble() >= o.density) continue;
                const double frac = (double) (k + 1) / (double) (steps + 1);
                int p = (int) std::lround (p0 + (p1 - p0) * frac);
                if (scale.type != 0) p = (int) scale.snap (p);
                const int v = juce::jlimit (1, 127, (int) std::lround (n[i]->getVelocity() * o.velocityScale));
                adds.push_back ({ p, v, from + k * o.rate, o.tie ? o.rate : o.rate * 0.9 });
            }
        }
        for (auto& a : adds) { seq.addNote (a.p, te::BeatPosition::fromBeats (a.s), te::BeatDuration::fromBeats (a.l), a.v, 0, um (c)); ++made; }
        return made;
    }

    /** Ornament: a flam (a softer copy just before each note) or grace notes (a run into each note from above or below). */
    enum class OrnamentKind { flam, graceAbove, graceBelow };
    struct OrnamentOptions { OrnamentKind kind = OrnamentKind::flam; double offset = 1.0 / 32.0; int count = 1; double velocityScale = 0.6; };
    inline int ornament (te::MidiClip& c, const Notes& sel, const OrnamentOptions& o, const notes::Scale& scale)
    {
        auto n = orAll (c, sel);
        auto& seq = c.getSequence();
        int made = 0;
        struct Add { int p, v; double s, l; };
        std::vector<Add> adds;
        for (auto* x : n)
        {
            const int v = juce::jlimit (1, 127, (int) std::lround (x->getVelocity() * o.velocityScale));
            for (int k = o.count; k >= 1; --k)
            {
                const double s = start (x) - o.offset * k;
                if (s < 0) continue;
                int p = x->getNoteNumber();
                if (o.kind == OrnamentKind::graceAbove) p = scale.type != 0 ? stepInScale (p, k, scale) : p + k;
                if (o.kind == OrnamentKind::graceBelow) p = scale.type != 0 ? stepInScale (p, -k, scale) : p - k;
                adds.push_back ({ juce::jlimit (0, 127, p), v, s, o.offset * 0.9 });
            }
        }
        for (auto& a : adds) { seq.addNote (a.p, te::BeatPosition::fromBeats (a.s), te::BeatDuration::fromBeats (a.l), a.v, 0, um (c)); ++made; }
        return made;
    }

    /** Recombine: one dimension of the notes (pitch, length or velocity) moved among them: rotated, mirrored or
        shuffled, the notes' positions staying. */
    enum class Dimension { pitch, length, velocity };
    enum class RecombineMode { rotate, mirror, shuffle };
    inline void recombine (te::MidiClip& c, const Notes& sel, Dimension d, RecombineMode m, int amount = 1, int seed = 1)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        if (n.size() < 2) return;
        std::vector<double> vals;
        for (auto* x : n) vals.push_back (d == Dimension::pitch ? (double) x->getNoteNumber() : d == Dimension::length ? length (x) : (double) x->getVelocity());
        if (m == RecombineMode::rotate)
        {
            const int k = ((amount % (int) vals.size()) + (int) vals.size()) % (int) vals.size();
            std::rotate (vals.begin(), vals.begin() + k, vals.end());
        }
        else if (m == RecombineMode::mirror) std::reverse (vals.begin(), vals.end());
        else
        {
            juce::Random r (seed);
            for (size_t i = vals.size() - 1; i > 0; --i) std::swap (vals[i], vals[(size_t) r.nextInt ((int) i + 1)]);
        }
        for (size_t i = 0; i < n.size(); ++i)
        {
            if (d == Dimension::pitch) n[i]->setNoteNumber ((int) vals[i], um (c));
            else if (d == Dimension::length) set (c, n[i], start (n[i]), vals[i]);
            else n[i]->setVelocity ((int) vals[i], um (c));
        }
    }

    /** Span: lengths by articulation. Legato runs to the next note, tenuto to a fixed length, staccato to a fraction;
        variation (0..1) loosens each length at random. */
    enum class SpanMode { legato, tenuto, staccato };
    struct SpanOptions { SpanMode mode = SpanMode::legato; double length = 0.5; double fraction = 0.4; double variation = 0.0; double offset = 0.0; int seed = 1; };
    inline void spanLengths (te::MidiClip& c, const Notes& sel, const SpanOptions& o)
    {
        auto n = orAll (c, sel);
        sortByTime (n);
        juce::Random r (o.seed);
        for (size_t i = 0; i < n.size(); ++i)
        {
            double len = length (n[i]);
            if (o.mode == SpanMode::legato)
            {
                double next = -1;
                for (size_t j = i + 1; j < n.size(); ++j) if (start (n[j]) > start (n[i]) + 1e-6) { next = start (n[j]); break; }
                if (next > 0) len = next - start (n[i]) + o.offset;
            }
            else if (o.mode == SpanMode::tenuto) len = o.length;
            else len = length (n[i]) * o.fraction;
            if (o.variation > 0) len *= 1.0 + o.variation * (r.nextDouble() * 2.0 - 1.0) * 0.5;
            set (c, n[i], start (n[i]), juce::jmax (1.0 / 128.0, len));
        }
    }

    /** Time Warp: the notes' times bent by a curve over their span (accelerando: the notes bunch toward the end;
        ritardando: toward the start); amount -1..1. Lengths follow the local speed. */
    inline void timeWarp (te::MidiClip& c, const Notes& sel, double amount)
    {
        auto n = orAll (c, sel);
        const auto sp = span (n);
        if (sp.getLength() <= 1e-9 || std::abs (amount) < 1e-9) return;
        const double g = std::pow (2.0, -amount * 1.5);         // the curve's exponent: below 1 (accelerando) the steps shrink toward the end
        auto warp = [&] (double t) { const double u = (t - sp.getStart()) / sp.getLength(); return sp.getStart() + sp.getLength() * std::pow (juce::jlimit (0.0, 1.0, u), g); };
        for (auto* x : n)
        {
            const double s = warp (start (x)), e = warp (juce::jmin (sp.getEnd(), start (x) + length (x)));
            set (c, x, s, juce::jmax (1.0 / 128.0, e - s));
        }
    }

    /** Velocity Shaper: velocities drawn from a shape over the notes' span: ramp up, ramp down, arch, dip, or a
        wave with a number of cycles; between minimum and maximum. */
    enum class Shape { rampUp, rampDown, arch, dip, sine, saw, square };
    inline double shapeAt (Shape s, double u, double cycles = 1.0)
    {
        switch (s)
        {
            case Shape::rampUp:   return u;
            case Shape::rampDown: return 1.0 - u;
            case Shape::arch:     return std::sin (juce::MathConstants<double>::pi * u);
            case Shape::dip:      return 1.0 - std::sin (juce::MathConstants<double>::pi * u);
            case Shape::sine:     return 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * cycles * u);
            case Shape::saw:      { const double p = cycles * u; return p - std::floor (p); }
            case Shape::square:   { const double p = cycles * u; return (p - std::floor (p)) < 0.5 ? 1.0 : 0.0; }
        }
        return u;
    }
    inline juce::StringArray shapeNames() { return { "Ramp up", "Ramp down", "Arch", "Dip", "Sine", "Saw", "Square" }; }

    inline void velocityShape (te::MidiClip& c, const Notes& sel, Shape s, int lo, int hi, double cycles = 1.0)
    {
        auto n = orAll (c, sel);
        double first = 1e12, last = -1e12;
        for (auto* x : n) { first = juce::jmin (first, start (x)); last = juce::jmax (last, start (x)); }
        for (auto* x : n)
        {
            // over the onsets: the first note at the shape's start, the last at its end
            const double u = last - first > 1e-9 ? (start (x) - first) / (last - first) : 0.0;
            x->setVelocity (juce::jlimit (1, 127, (int) std::lround (lo + (hi - lo) * shapeAt (s, u, cycles))), um (c));
        }
    }

    //==============================================================================
    // Generators: they write into a range (content beats), replacing what is there when asked.

    inline void clearRange (te::MidiClip& c, juce::Range<double> r)
    {
        auto& seq = c.getSequence();
        Notes kill;
        for (auto* n : seq.getNotes()) if (start (n) >= r.getStart() - 1e-9 && start (n) < r.getEnd() - 1e-9) kill.push_back (n);
        for (auto* n : kill) seq.removeNote (*n, um (c));
    }

    /** Rhythm: one pitch on a pattern: steps of the rate, a density (0..1) of hits, accents on the beat. */
    struct RhythmOptions { int pitch = 36; double rate = 0.25; double density = 0.5; int seed = 1; int accent = 110, soft = 80; double length = 0.2; };
    inline int rhythm (te::MidiClip& c, juce::Range<double> r, const RhythmOptions& o)
    {
        juce::Random rnd (o.seed);
        int made = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1e-9; b += o.rate)
        {
            const bool onBeat = std::abs (b - std::round (b)) < 1e-6;
            if (! onBeat && rnd.nextDouble() >= o.density) continue;
            if (onBeat && rnd.nextDouble() >= juce::jmin (1.0, o.density * 1.6)) continue;
            c.getSequence().addNote (o.pitch, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (juce::jmin (o.length, o.rate)),
                                     onBeat ? o.accent : o.soft, 0, um (c));
            ++made;
        }
        return made;
    }

    /** Seed: random notes within a pitch range and the scale: how many, how long, how loud. */
    struct SeedOptions { int count = 8; int low = 60, high = 72; double minLength = 0.25, maxLength = 1.0; int minVel = 70, maxVel = 110; double grid = 0.25; int seed = 1; };
    inline int seedNotes (te::MidiClip& c, juce::Range<double> r, const SeedOptions& o, const notes::Scale& scale)
    {
        juce::Random rnd (o.seed);
        const int slots = juce::jmax (1, (int) std::floor (r.getLength() / o.grid + 1e-9));
        int made = 0;
        for (int i = 0; i < o.count; ++i)
        {
            const double s = r.getStart() + rnd.nextInt (slots) * o.grid;
            int p = o.low + rnd.nextInt (juce::jmax (1, o.high - o.low + 1));
            if (scale.type != 0) p = juce::jlimit (o.low, o.high, (int) scale.snap (p));
            const double len = juce::jmin (r.getEnd() - s, o.minLength + rnd.nextDouble() * (o.maxLength - o.minLength));
            const int v = o.minVel + rnd.nextInt (juce::jmax (1, o.maxVel - o.minVel + 1));
            c.getSequence().addNote (p, te::BeatPosition::fromBeats (s), te::BeatDuration::fromBeats (juce::jmax (o.grid * 0.5, len)), v, 0, um (c));
            ++made;
        }
        return made;
    }

    /** Shape: a melodic contour from a shape over the range, at the rate, mapped onto the scale between two pitches. */
    inline int shapeNotes (te::MidiClip& c, juce::Range<double> r, Shape s, int low, int high, double rate, double cycles, const notes::Scale& scale, int velocity = 100)
    {
        int made = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1e-9; b += rate)
        {
            const double u = (b - r.getStart()) / juce::jmax (1e-9, r.getLength());
            int p = (int) std::lround (low + (high - low) * shapeAt (s, u, cycles));
            if (scale.type != 0) p = juce::jlimit (0, 127, (int) scale.snap (p));
            c.getSequence().addNote (p, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (rate * 0.9), velocity, 0, um (c));
            ++made;
        }
        return made;
    }

    /** Stacks: a chord progression from scale degrees (1-7), one chord per length, voiced as triads or sevenths near a
        centre pitch. */
    struct StacksOptions { std::vector<int> degrees { 1, 6, 4, 5 }; double chordLength = 4.0; bool sevenths = false; int centre = 60; int velocity = 96; };
    inline int stacks (te::MidiClip& c, juce::Range<double> r, const StacksOptions& o, const notes::Scale& scaleIn)
    {
        notes::Scale scale = scaleIn;
        if (scale.type == 0) scale.type = 1;                                  // chromatic: major
        auto steps = scale.steps();
        int made = 0;
        int k = 0;
        for (double b = r.getStart(); b < r.getEnd() - 1e-9; b += o.chordLength, ++k)
        {
            const int degree = o.degrees.empty() ? 1 : o.degrees[(size_t) (k % (int) o.degrees.size())];
            const int ns = (int) steps.size();
            // the root: the degree's step from the key's root, in the octave nearest the centre
            const int idx = ((degree - 1) % ns + ns) % ns;
            int root = scale.root + steps[(size_t) idx];
            root += 12 * (int) std::lround ((o.centre - root) / 12.0);       // the octave nearest the centre
            std::vector<int> chord { root, stepInScale (root, 2, scale), stepInScale (root, 4, scale) };
            if (o.sevenths) chord.push_back (stepInScale (root, 6, scale));
            const double len = juce::jmin (o.chordLength, r.getEnd() - b);
            for (int p : chord)
            {
                c.getSequence().addNote (juce::jlimit (0, 127, p), te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (len * 0.98), o.velocity, 0, um (c));
                ++made;
            }
        }
        return made;
    }

    /** Euclidean: hits spread as evenly as can be (Toussaint), up to four voices each with its own pitch and count. */
    struct EuclidVoice { int pitch = 36; int hits = 4; int steps = 16; int rotate = 0; int velocity = 100; };
    inline int euclidean (te::MidiClip& c, juce::Range<double> r, const std::vector<EuclidVoice>& voices, double rate)
    {
        int made = 0;
        for (auto& v : voices)
        {
            if (v.hits <= 0 || v.steps <= 0) continue;
            const auto pat = euclid (v.hits, v.steps, v.rotate);
            int k = 0;
            for (double b = r.getStart(); b < r.getEnd() - 1e-9; b += rate, ++k)
                if (pat[(size_t) (k % v.steps)])
                {
                    c.getSequence().addNote (v.pitch, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (rate * 0.9), v.velocity, 0, um (c));
                    ++made;
                }
        }
        return made;
    }

    //==============================================================================
    /** Shapes to draw controller and velocity lanes with (Cubase's line, parabola, sine, triangle and square tools;
        Bitwig's and FL Studio's saw). Free is the hand's own line. */
    enum class DrawShape { free, line, curve, sine, triangle, square, saw };

    inline const char* drawShapeName (DrawShape k)
    {
        switch (k)
        {
            case DrawShape::free:     return "Freehand";
            case DrawShape::line:     return "Line";
            case DrawShape::curve:    return "Curve";
            case DrawShape::sine:     return "Sine";
            case DrawShape::triangle: return "Triangle";
            case DrawShape::square:   return "Square";
            case DrawShape::saw:      return "Saw";
        }
        return "";
    }

    inline bool isWave (DrawShape k) { return k == DrawShape::sine || k == DrawShape::triangle || k == DrawShape::square || k == DrawShape::saw; }

    /** A shape's level: for a line or curve, 0 at the drag's start to 1 at its end (t, 0..1 along it); for a wave,
        -1..1 around the start (the first half-period rises toward where the drag went), at `phase` periods in. */
    inline double shapeLevel (DrawShape k, double t, double phase)
    {
        const double f = phase - std::floor (phase);
        switch (k)
        {
            case DrawShape::free:
            case DrawShape::line:     return t;
            case DrawShape::curve:    return t * t;
            case DrawShape::sine:     return std::sin (juce::MathConstants<double>::twoPi * phase);
            case DrawShape::triangle: return 2.0 / juce::MathConstants<double>::pi * std::asin (std::sin (juce::MathConstants<double>::twoPi * phase));
            case DrawShape::square:   return f < 0.5 ? 1.0 : -1.0;
            case DrawShape::saw:      { const double g = f + 0.5; return 2.0 * (g - std::floor (g)) - 1.0; }
        }
        return t;
    }
}
