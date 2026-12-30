#pragma once
// The MIDI editor's grid beyond its list of values (MidiTools.h): the values as three ladders (straight, triplet, dotted),
// the finer and the wider one, a bar that is a bar in any metre, the grid that follows the zoom, the lines drawn when
// the chosen ones would stand too close to tell apart, and what each clip had chosen while the session is open.

#include "midi/MidiTools.h"

namespace tonkori::midi
{
    enum class GridKind { straight, triplet, dotted };

    /** The values of one kind, the widest first (as numbered in grids()). */
    inline const std::vector<int>& gridLadder (GridKind k)
    {
        static const std::vector<int> straight { 15, 14, 13, 0, 1, 2, 3, 4, 5, 6 }, triplet { 16, 7, 8, 9, 17, 18 }, dotted { 19, 10, 11, 12, 20, 21 };
        return k == GridKind::triplet ? triplet : k == GridKind::dotted ? dotted : straight;
    }
    /** Where 1/2 stands on the straight ladder: the triplet and the dotted ladders begin beside it (bars have neither). */
    constexpr int firstNoteValue = 4;

    inline int clampedGrid (int index) { return juce::jlimit (0, (int) grids().size() - 1, index); }

    struct GridPlace { GridKind kind = GridKind::straight; int step = 0; };
    inline GridPlace gridPlace (int index)
    {
        for (auto k : { GridKind::straight, GridKind::triplet, GridKind::dotted })
        {
            const auto& l = gridLadder (k);
            if (const auto at = std::find (l.begin(), l.end(), index); at != l.end()) return { k, (int) std::distance (l.begin(), at) };
        }
        return { GridKind::straight, 7 };                           // (1/16)
    }
    inline int gridAt (GridKind k, int step)
    {
        const auto& l = gridLadder (k);
        return l[(size_t) juce::jlimit (0, (int) l.size() - 1, step)];
    }
    inline GridKind gridKind (int index) { return gridPlace (index).kind; }

    /** The next finer value of its kind, or the next wider; at the end of a ladder, itself. */
    inline int narrowerGrid (int index) { const auto p = gridPlace (index); return gridAt (p.kind, p.step + 1); }
    inline int widerGrid (int index)    { const auto p = gridPlace (index); return gridAt (p.kind, p.step - 1); }

    /** The same note value as a straight one, a triplet or dotted (a bar as a triplet or dotted: the half note). */
    inline int gridAs (int index, GridKind to)
    {
        const auto p = gridPlace (index);
        const int value = p.kind == GridKind::straight ? p.step - firstNoteValue : p.step;          // 0: a half note
        return gridAt (to, to == GridKind::straight ? value + firstNoteValue : juce::jmax (0, value));
    }
    /** Cmd 3: triplets, and back. */
    inline int tripletOf (int index) { return gridAs (index, gridKind (index) == GridKind::triplet ? GridKind::straight : GridKind::triplet); }
    inline int dottedOf (int index)  { return gridAs (index, gridKind (index) == GridKind::dotted ? GridKind::straight : GridKind::dotted); }

    /** A value's length in beats, where a bar has so many. */
    inline double gridBeats (int index, double barBeats)
    {
        const auto& g = grids()[(size_t) clampedGrid (index)];
        return g.bars > 0 ? (double) g.bars * barBeats : g.beats;
    }

    /** The grid that follows the zoom: the closest value whose lines stand 16 pixels apart or more, wider or closer by
        the steps asked for. Parts of a beat, beats, two beats where a bar divides into them, then whole bars. */
    inline double adaptiveGridBeats (double pxPerBeat, int step, double barBeats)
    {
        const double least = 16.0 * std::pow (2.0, (double) step) / juce::jmax (1.0, pxPerBeat);
        for (double b = 1.0 / 32.0; b < 1.0 + 1.0e-9; b *= 2.0) if (b >= least) return b;
        const int beats = juce::roundToInt (barBeats);
        if (beats > 2 && beats % 2 == 0 && 2.0 >= least) return 2.0;
        for (double b = barBeats; b < barBeats * 8.0 - 1.0e-9; b *= 2.0) if (b >= least) return b;
        return barBeats * 8.0;
    }

    /** What a length in beats is called: "1/16", "2 bars". */
    inline juce::String gridNameFor (double beats, double barBeats)
    {
        for (auto& g : grids()) if (g.bars == 0 && std::abs (g.beats - beats) < 1.0e-9 && g.beats < barBeats - 1.0e-9) return g.name;
        if (beats >= barBeats - 1.0e-9)
        {
            const double bars = beats / barBeats;
            const bool whole = std::abs (bars - std::round (bars)) < 1.0e-9;       // (a whole number is written as one: no decimals asked of juce::String)
            return (whole ? juce::String (juce::roundToInt (bars)) : juce::String (bars, 2)) + (std::abs (bars - 1.0) < 1.0e-9 ? " bar" : " bars");
        }
        return "1/" + juce::String (juce::roundToInt (4.0 / beats));
    }

    /** The lines drawn for a grid. Its own, while they stand far enough apart to be told from one another; else every
        second, fourth ... of them up to the beat, then the beats, then the bars, two bars, four ... What snaps is still
        the grid itself. (Zoomed out, a fine grid drew no line at all in the rows, not a bar's; and every one of them in
        the drum grid, a grey wash.) */
    inline double shownGrid (double grid, double pxPerBeat, double barBeats, double leastPixels = 5.0)
    {
        auto shows = [&] (double g) { return g * pxPerBeat >= leastPixels; };
        if (! (grid > 0.0) || ! (pxPerBeat > 0.0) || shows (grid)) return grid;
        for (double g = grid * 2.0; g < 1.0 - 1.0e-9; g *= 2.0) if (shows (g)) return g;
        if (grid < 1.0 - 1.0e-9 && barBeats > 1.0 + 1.0e-9 && shows (1.0)) return 1.0;
        double g = juce::jmax (1.0, barBeats);
        for (int i = 0; i < 40 && (g < grid - 1.0e-9 || ! shows (g)); ++i) g *= 2.0;
        return g;
    }

    //==============================================================================
    /** The grid an editor has chosen. */
    struct GridChoice
    {
        int index = 4;                                              // 1/16
        bool snap = true, adaptive = false;
        int adaptiveStep = 0;
        bool operator== (const GridChoice& o) const { return index == o.index && snap == o.snap && adaptive == o.adaptive && adaptiveStep == o.adaptiveStep; }
    };

    /** What each clip had chosen, for as long as its session is open: a clip opened again has its grid as it was left
        (every clip opened at 1/16 with Snap on, whatever had been chosen for it). Never saved, so choosing a grid is no
        change of the session. */
    class GridMemory
    {
    public:
        static GridMemory& get() { static GridMemory m; return m; }

        std::optional<GridChoice> of (te::MidiClip& c)
        {
            for (auto& e : entries) if (e.clip.get() == &c) return e.choice;
            return {};
        }
        void keep (te::MidiClip& c, const GridChoice& choice)
        {
            for (auto& e : entries) if (e.clip.get() == &c) { e.choice = choice; return; }
            entries.erase (std::remove_if (entries.begin(), entries.end(), [] (const Entry& e) { return e.clip.get() == nullptr; }), entries.end());
            if (entries.size() >= 512) entries.erase (entries.begin());
            entries.push_back ({ te::Selectable::WeakRef (&c), choice });
        }

    private:
        struct Entry { te::Selectable::WeakRef clip; GridChoice choice; };
        std::vector<Entry> entries;
    };
}
