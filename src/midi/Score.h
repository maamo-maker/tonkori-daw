#pragma once
// Score layout: turns MIDI notes into notation (measures, note values, rests, ties, accidentals,
// staff positions) for the MIDI editor's score view. Pure logic, tested in the self-test.

#include <JuceHeader.h>

namespace tonkori::score
{
    struct InNote { int pitch; double start, length; int id; };   // beats from bar 1 of the session

    enum class Value { whole, half, quarter, eighth, sixteenth, thirtySecond };

    inline double quarters (Value v)
    {
        switch (v) { case Value::whole: return 4; case Value::half: return 2; case Value::quarter: return 1;
                     case Value::eighth: return 0.5; case Value::sixteenth: return 0.25; case Value::thirtySecond: return 0.125; }
        return 1;
    }

    struct Head
    {
        int pitch = 60, staffPos = 0;      // staffPos: 0 = bottom line, 2 = next line up, odd = spaces
        int accidental = 99;               // -1 flat, 0 natural, 1 sharp, 99 none
        int id = -1;                       // source note
    };

    struct Event
    {
        double pos = 0, dur = 0;           // quarters from the measure start
        Value value = Value::quarter;
        bool dotted = false, rest = true, tieToNext = false, wholeMeasureRest = false;
        std::vector<Head> heads;
    };

    struct Measure
    {
        double startQ = 0, lengthQ = 4;
        std::vector<Event> staff[2];       // 0 treble, 1 bass
    };

    struct Layout
    {
        int keySharps = 0;                 // > 0 sharps, < 0 flats
        int numerator = 4, denominator = 4;
        bool grand = true;                 // both staves (else treble only, or bass only)
        bool trebleOnly = false, bassOnly = false;
        std::vector<Measure> measures;
    };

    //==============================================================================
    /** Number of sharps (+) or flats (-) for a key: root pitch class and a Tonkori Notes scale type. */
    inline int keySignature (int rootPc, int scaleType)
    {
        // relative major tonic for each scale type
        static const int toMajor[] = { 0, 0, 3, 3, 3, -2, -4, -5, -7, -11, 0, 3, 3, 0 };
        const int t = juce::jlimit (0, 13, scaleType);
        if (t == 0) return 0;   // chromatic: no key signature
        const int pc = (((rootPc + toMajor[t]) % 12) + 12) % 12;
        static const int sharps[] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
        return sharps[pc];
    }

    /** Spelling: letter (C=0 .. B=6) and alteration for a pitch in a key. */
    inline std::pair<int, int> spell (int pitch, int keySharps)
    {
        const int pc = ((pitch % 12) + 12) % 12;
        static const int sharpLetter[] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        static const int sharpAlt[]    = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
        static const int flatLetter[]  = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        static const int flatAlt[]     = { 0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0 };
        // C major: the usual C#, Eb, F#, G#, Bb
        static const int cLetter[]     = { 0, 0, 1, 2, 2, 3, 3, 4, 4, 5, 6, 6 };
        static const int cAlt[]        = { 0, 1, 0, -1, 0, 0, 1, 0, 1, 0, -1, 0 };
        if (keySharps > 0)  return { sharpLetter[pc], sharpAlt[pc] };
        if (keySharps < 0)  return { flatLetter[pc], flatAlt[pc] };
        return { cLetter[pc], cAlt[pc] };
    }

    /** Alteration the key signature gives a letter. */
    inline int keyAlteration (int letter, int keySharps)
    {
        static const int sharpOrder[] = { 3, 0, 4, 1, 5, 2, 6 };   // F C G D A E B
        static const int flatOrder[]  = { 6, 2, 5, 1, 4, 0, 3 };   // B E A D G C F
        for (int i = 0; i < std::abs (keySharps) && i < 7; ++i)
            if ((keySharps > 0 ? sharpOrder[i] : flatOrder[i]) == letter) return keySharps > 0 ? 1 : -1;
        return 0;
    }

    /** Diatonic step number (C-1 = 0). */
    inline int diatonic (int pitch, int letter, int alteration)
    {
        const int octave = (pitch - alteration) / 12 - 1;
        return (octave + 1) * 7 + letter;
    }

    inline int staffPosition (int diatonicStep, bool bass)
    {
        // treble bottom line E4, bass bottom line G2
        return diatonicStep - (bass ? (3 * 7 + 4) : (5 * 7 + 2));
    }

    //==============================================================================
    /** Splits a duration at a position into notatable values that sit well in the bar. */
    inline std::vector<std::pair<Value, bool>> decompose (double pos, double dur, bool allowDots = true)
    {
        struct Cand { double q; Value v; bool dot; double align; };
        static const Cand cands[] = {
            { 4, Value::whole, false, 4 }, { 3, Value::half, true, 2 }, { 2, Value::half, false, 2 }, { 1.5, Value::quarter, true, 1 },
            { 1, Value::quarter, false, 1 }, { 0.75, Value::eighth, true, 0.5 }, { 0.5, Value::eighth, false, 0.5 },
            { 0.375, Value::sixteenth, true, 0.25 }, { 0.25, Value::sixteenth, false, 0.25 }, { 0.125, Value::thirtySecond, false, 0.125 } };
        std::vector<std::pair<Value, bool>> out;
        double p = pos, left = dur;
        int guard = 0;
        while (left > 1e-6 && ++guard < 64)
        {
            bool placed = false;
            for (auto& c : cands)
            {
                const double rem = std::fmod (p, c.align);
                if ((allowDots || ! c.dot) && c.q <= left + 1e-6 && (rem < 1e-6 || c.align - rem < 1e-6))
                {
                    out.push_back ({ c.v, c.dot });
                    p += c.q; left -= c.q; placed = true;
                    break;
                }
            }
            if (! placed) { out.push_back ({ Value::thirtySecond, false }); p += 0.125; left -= 0.125; }
        }
        return out;
    }

    /** Builds the notation for the notes. Beats are converted to quarters with the denominator. */
    inline Layout layout (const std::vector<InNote>& notes, int numerator, int denominator, int keySharps,
                          double gridQuarters = 0.25, int splitPitch = 60, double minMeasures = 1)
    {
        Layout L;
        L.keySharps = keySharps;
        L.numerator = numerator; L.denominator = denominator;
        const double beatQ = 4.0 / (double) denominator;
        const double measureQ = numerator * beatQ;

        int lo = 127, hi = 0;
        for (auto& n : notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        L.trebleOnly = ! notes.empty() && lo >= splitPitch - 5;
        L.bassOnly = ! notes.empty() && hi < splitPitch - 3;
        L.grand = ! L.trebleOnly && ! L.bassOnly;

        // quantise onto the grid, in quarters
        struct Q { int pitch, id; double s, e; int staff; };
        std::vector<Q> q;
        double lastEnd = 0;
        for (auto& n : notes)
        {
            Q x;
            x.pitch = n.pitch; x.id = n.id;
            x.s = std::round (n.start * beatQ / gridQuarters) * gridQuarters;
            x.e = juce::jmax (x.s + gridQuarters, std::round ((n.start + n.length) * beatQ / gridQuarters) * gridQuarters);
            x.staff = L.trebleOnly ? 0 : L.bassOnly ? 1 : (n.pitch >= splitPitch ? 0 : 1);
            q.push_back (x);
            lastEnd = juce::jmax (lastEnd, x.e);
        }
        const int numMeasures = juce::jmax ((int) minMeasures, (int) std::ceil (lastEnd / measureQ - 1e-9));
        for (int m = 0; m < numMeasures; ++m)
        {
            Measure me;
            me.startQ = m * measureQ;
            me.lengthQ = measureQ;
            L.measures.push_back (me);
        }

        for (int staff = 0; staff < 2; ++staff)
        {
            if ((staff == 0 && L.bassOnly) || (staff == 1 && L.trebleOnly)) continue;
            // chords: notes starting together; each lasts until the next onset at most
            std::map<double, std::vector<const Q*>> onsets;
            for (auto& x : q) if (x.staff == staff) onsets[x.s].push_back (&x);
            struct Chord { double s, e; std::vector<const Q*> notes; };
            std::vector<Chord> chords;
            for (auto it = onsets.begin(); it != onsets.end(); ++it)
            {
                Chord c;
                c.s = it->first;
                double e = 0;
                for (auto* x : it->second) e = juce::jmax (e, x->e);
                auto next = std::next (it);
                c.e = next != onsets.end() ? juce::jmin (e, next->first) : e;
                c.notes = it->second;
                chords.push_back (c);
            }

            // walk the measures, placing chords and rests
            size_t ci = 0;
            for (auto& me : L.measures)
            {
                auto& out = me.staff[staff];
                const double m0 = me.startQ, m1 = me.startQ + me.lengthQ;
                double t = m0;
                // accidentals carried within the measure: (diatonic step) -> alteration
                std::map<int, int> carried;
                auto addPieces = [&] (double from, double to, const Chord* chord, bool tieOut, bool continuation = false)
                {
                    auto pieces = decompose (from - m0, to - from, chord != nullptr);   // rests are not dotted
                    double p = from - m0;
                    for (size_t k = 0; k < pieces.size(); ++k)
                    {
                        Event e;
                        e.pos = p; e.value = pieces[k].first; e.dotted = pieces[k].second;
                        e.dur = quarters (e.value) * (e.dotted ? 1.5 : 1.0);
                        e.rest = chord == nullptr;
                        if (chord != nullptr)
                        {
                            for (auto* x : chord->notes)
                            {
                                Head h;
                                h.pitch = x->pitch; h.id = x->id;
                                const auto [letter, alt] = spell (x->pitch, L.keySharps);
                                const int d = diatonic (x->pitch, letter, alt);
                                h.staffPos = staffPosition (d, staff == 1);
                                const int expected = carried.count (d) ? carried[d] : keyAlteration (letter, L.keySharps);
                                if (k == 0 && ! continuation && alt != expected) h.accidental = alt;
                                carried[d] = alt;
                                e.heads.push_back (h);
                            }
                            std::sort (e.heads.begin(), e.heads.end(), [] (const Head& a, const Head& b) { return a.staffPos < b.staffPos; });
                            e.tieToNext = (k + 1 < pieces.size()) || tieOut;
                        }
                        out.push_back (e);
                        p += e.dur;
                    }
                };
                while (ci < chords.size() && chords[ci].s < m1 - 1e-9)
                {
                    auto& c = chords[ci];
                    const double s = juce::jmax (c.s, m0);
                    if (s > t + 1e-9) addPieces (t, s, nullptr, false);
                    const double e = juce::jmin (c.e, m1);
                    // a chord that started in an earlier measure continues here, tied
                    addPieces (s, e, &c, c.e > m1 + 1e-9, c.s < m0 - 1e-9);
                    t = e;
                    if (c.e > m1 + 1e-9) break;   // continues in the next measure
                    ++ci;
                }
                if (t < m1 - 1e-9) addPieces (t, m1, nullptr, false);
                if (out.size() == 1 && out[0].rest) { out[0].wholeMeasureRest = true; }
                else
                {
                    // whole measure of rests in pieces: one whole-measure rest
                    bool allRest = true;
                    for (auto& e : out) allRest = allRest && e.rest;
                    if (allRest && ! out.empty()) { Event e; e.pos = 0; e.dur = me.lengthQ; e.wholeMeasureRest = true; e.value = Value::whole; out = { e }; }
                }
            }
        }
        return L;
    }
}
