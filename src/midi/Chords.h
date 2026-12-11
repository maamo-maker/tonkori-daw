#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <set>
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
        if (pitches.empty()) return {};
        std::set<int> pcs;
        for (int p : pitches) pcs.insert (((p % 12) + 12) % 12);
        if (pcs.size() < 2) return {};
        const int bass = ((*std::min_element (pitches.begin(), pitches.end())) % 12 + 12) % 12;

        int bestScore = -1;
        juce::String best;
        for (int root : pcs)
        {
            std::set<int> rel;
            for (int pc : pcs) rel.insert ((pc - root + 12) % 12);
            for (size_t k = 0; k < shapes().size(); ++k)
            {
                const auto& sh = shapes()[k];
                const std::set<int> full (sh.intervals.begin(), sh.intervals.end());
                bool match = rel == full;
                if (! match && full.size() >= 4 && full.count (7) && ! rel.count (7))
                {
                    // the fifth left out of a seventh (or richer) chord
                    auto no5 = full;
                    no5.erase (7);
                    match = rel == no5;
                }
                if (! match) continue;
                // the root in the bass counts most; then the simpler shape
                const int score = (root == bass ? 1000 : 0) + (int) (shapes().size() - k);
                if (score > bestScore)
                {
                    bestScore = score;
                    best = pitchClassName (root, flats) + sh.suffix + (root == bass ? juce::String() : "/" + pitchClassName (bass, flats));
                }
            }
        }
        return best;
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
        size_t i = 0;
        while (i < notes.size())
        {
            const double t = notes[i].start;
            size_t j = i;
            while (j < notes.size() && notes[j].start - t <= together) ++j;
            if (j - i >= 2)
            {
                // the group, and what is still held under it
                std::vector<int> sounding;
                double end = 0.0;
                for (size_t k = 0; k < j; ++k)
                    if (notes[k].start + notes[k].length > t + together)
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
