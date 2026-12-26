#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <vector>

/*  Chord names over the piano roll (Cubase's and Studio One's chord track, Logic's chord detection): what the notes
    sounding together are, named as a player would write them over a bar.

    Naming: every pitch class that sounds is tried as the root; the intervals above it are matched against the chord
    shapes below (the fifth may be left out of a chord of four notes or more, as voicings do). Of the matches, the one
    whose root is in the bass wins, then the simpler shape. The bass, if it is not the root, is written after a slash
    (C/E). Two notes are named only as a power chord (C5): any other pair is an interval, not a chord. */

namespace tonkori::chords
{
    struct Shape { const char* suffix; std::vector<int> intervals; };

    inline const std::vector<Shape>& shapes()
    {
        // simplest first: a tie goes to the earlier one
        static const std::vector<Shape> s {
            { "",      { 0, 4, 7 } },        { "m",     { 0, 3, 7 } },        { "5",       { 0, 7 } },
            { "sus4",  { 0, 5, 7 } },        { "sus2",  { 0, 2, 7 } },        { "dim",     { 0, 3, 6 } },
            { "aug",   { 0, 4, 8 } },        { "7",     { 0, 4, 7, 10 } },    { "maj7",    { 0, 4, 7, 11 } },
            { "m7",    { 0, 3, 7, 10 } },    { "6",     { 0, 4, 7, 9 } },     { "m6",      { 0, 3, 7, 9 } },
            { "m7b5",  { 0, 3, 6, 10 } },    { "dim7",  { 0, 3, 6, 9 } },     { "mMaj7",   { 0, 3, 7, 11 } },
            { "7sus4", { 0, 5, 7, 10 } },    { "add9",  { 0, 2, 4, 7 } },     { "madd9",   { 0, 2, 3, 7 } },
            { "aug7",  { 0, 4, 8, 10 } },    { "9",     { 0, 2, 4, 7, 10 } }, { "maj9",    { 0, 2, 4, 7, 11 } },
            { "m9",    { 0, 2, 3, 7, 10 } }, { "6/9",   { 0, 2, 4, 7, 9 } },  { "7b9",     { 0, 1, 4, 7, 10 } },
            { "7#9",   { 0, 3, 4, 7, 10 } }, { "m11",   { 0, 2, 3, 5, 7, 10 } }, { "11",   { 0, 2, 4, 5, 7, 10 } },
            { "13",    { 0, 2, 4, 7, 9, 10 } }, { "maj13", { 0, 2, 4, 7, 9, 11 } }, { "7#11", { 0, 4, 6, 7, 10 } },
        };
        return s;
    }

    /** How note names are spelt: as lead sheets do with no key given (C# Eb F# Ab Bb), or by a key's sharps or flats. */
    enum class Spelling { common, sharps, flats };

    inline juce::String pitchClassName (int pc, Spelling sp)
    {
        static const char* common[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        static const char* sharp[]  = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* flat[]   = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        pc = ((pc % 12) + 12) % 12;
        return sp == Spelling::flats ? flat[pc] : sp == Spelling::sharps ? sharp[pc] : common[pc];
    }

    /** A key's spelling: flats for F, Bb, Eb, Ab, Db, Gb major and their relative minors, sharps otherwise. */
    inline Spelling spellingForKey (int root, bool minor)
    {
        const int major = minor ? (root + 3) % 12 : root % 12;
        return (major == 5 || major == 10 || major == 3 || major == 8 || major == 1 || major == 6) ? Spelling::flats : Spelling::sharps;
    }

    /** The chord a set of MIDI pitches makes ("Am7", "G/B", "C5"), or empty if it is not one. */
    inline juce::String name (const std::vector<int>& pitches, Spelling flats = Spelling::common)
    {
        // pitch classes as twelve bits, C the lowest: a chord is a pattern of them, turned so that its root is bit 0
        // (named again at every step of a drag, so nothing here may cost much)
        static const auto patterns = []
        {
            std::vector<std::pair<int, int>> p;         // the whole chord, and with its fifth left out (0: it may not be)
            for (auto& sh : shapes())
            {
                int full = 0;
                for (int i : sh.intervals) full |= 1 << (i % 12);
                p.push_back ({ full, sh.intervals.size() >= 4 && (full & (1 << 7)) != 0 ? full & ~(1 << 7) : 0 });
            }
            return p;
        }();
        if (pitches.empty()) return {};
        int pcs = 0;
        for (int p : pitches) pcs |= 1 << (((p % 12) + 12) % 12);
        if ((pcs & (pcs - 1)) == 0) return {};          // one pitch class
        const int bass = ((*std::min_element (pitches.begin(), pitches.end())) % 12 + 12) % 12;

        int bestScore = -1, bestRoot = 0;
        size_t bestShape = 0;
        for (int root = 0; root < 12; ++root)
        {
            if ((pcs & (1 << root)) == 0) continue;
            const int rel = ((pcs >> root) | (pcs << (12 - root))) & 0xfff;
            for (size_t k = 0; k < patterns.size(); ++k)
            {
                if (rel != patterns[k].first && rel != patterns[k].second) continue;
                // the root in the bass counts most; then the simpler shape
                const int score = (root == bass ? 1000 : 0) + (int) (patterns.size() - k);
                if (score > bestScore) { bestScore = score; bestRoot = root; bestShape = k; }
            }
        }
        if (bestScore < 0) return {};
        return pitchClassName (bestRoot, flats) + shapes()[bestShape].suffix + (bestRoot == bass ? juce::String() : "/" + pitchClassName (bass, flats));
    }

    struct Note { double start, length; int pitch; };
    struct Span { double start, end; juce::String name; std::vector<int> pitches; };

    /** The chords of a part: at each onset of two or more notes together (within `together` beats), the notes
        sounding then (with any still held) are named; a chord lasts until the next one with another name, or until
        its notes have all ended. Times are in beats. */
    inline std::vector<Span> spans (std::vector<Note> notes, Spelling flats = Spelling::common, double together = 1.0 / 32.0)
    {
        std::vector<Span> out;
        if (notes.empty()) return out;
        std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        std::vector<size_t> held;                       // what may still sound: a note that ended is never looked at again
        size_t i = 0;
        while (i < notes.size())
        {
            const double t = notes[i].start;
            size_t j = i;
            while (j < notes.size() && notes[j].start - t <= together) held.push_back (j++);
            held.erase (std::remove_if (held.begin(), held.end(), [&] (size_t k) { return notes[k].start + notes[k].length <= t + together; }), held.end());
            if (j - i >= 2)
            {
                // the group, and what is still held under it
                std::vector<int> sounding;
                double end = 0.0;
                for (size_t k : held)
                {
                    sounding.push_back (notes[k].pitch);
                    if (k >= i) end = std::max (end, notes[k].start + notes[k].length);
                }
                std::sort (sounding.begin(), sounding.end());
                sounding.erase (std::unique (sounding.begin(), sounding.end()), sounding.end());
                const auto n = name (sounding, flats);
                if (n.isNotEmpty())
                {
                    if (! out.empty() && out.back().end > t) out.back().end = t;          // the last chord gives way
                    if (! out.empty() && out.back().name == n && out.back().end >= t - together) out.back().end = std::max (out.back().end, end);
                    else out.push_back ({ t, end, n, sounding });
                }
            }
            i = j;
        }
        return out;
    }
}
