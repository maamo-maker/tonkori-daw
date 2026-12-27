#pragma once

#include "midi/MidiTools.h"
#include "midi/Mpe.h"
#include "midi/NoteVariation.h"
#include <set>

/*  What the MIDI editor does to notes beyond the tools of MidiTools.h (editing feel, 2): notes that would sound over one
    another at one pitch settled, a note cut into equal parts, the next note found from the keyboard. */

namespace tonkori::midi
{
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

    /** Each note cut into this many equal parts; gives all the parts. */
    inline Notes cutInto (te::MidiClip& c, const Notes& notes, int parts)
    {
        Notes made;
        for (auto* n : notes)
        {
            const double s = start (n), each = length (n) / juce::jmax (1, parts);
            for (int k = 1; k < parts; ++k)
                if (auto* piece = tonkori::mpe::copyNote (c.getSequence(), *n, te::BeatPosition::fromBeats (s + each * k), um (c)))
                {
                    set (c, piece, s + each * k, each);
                    made.push_back (piece);
                }
            set (c, n, s, each);
            made.push_back (n);
        }
        return made;
    }

    /** From a note, the next in time (dir 1) or the one before (-1), in its own row alone if asked; from none, the note nearest
        to a beat (content beats). */
    inline te::MidiNote* neighbour (te::MidiClip& c, te::MidiNote* from, double beat, int dir, bool sameRow)
    {
        auto all = allNotes (c);
        if (all.empty()) return nullptr;
        if (from == nullptr)
            return *std::min_element (all.begin(), all.end(), [beat] (auto* a, auto* b)
            {
                const double da = std::abs (start (a) - beat), db = std::abs (start (b) - beat);
                return da != db ? da < db : a->getNoteNumber() < b->getNoteNumber();
            });
        std::sort (all.begin(), all.end(), [] (auto* a, auto* b)
        {
            return start (a) != start (b) ? start (a) < start (b) : a->getNoteNumber() != b->getNoteNumber() ? a->getNoteNumber() < b->getNoteNumber() : a < b;
        });
        if (sameRow) all.erase (std::remove_if (all.begin(), all.end(), [&] (auto* n) { return n->getNoteNumber() != from->getNoteNumber(); }), all.end());
        const auto at = std::find (all.begin(), all.end(), from);
        if (at == all.end()) return nullptr;
        const auto i = (int) std::distance (all.begin(), at) + dir;
        return i >= 0 && i < (int) all.size() ? all[(size_t) i] : nullptr;
    }

    /** The next place a note begins or ends, before or after a beat (content beats). */
    inline std::optional<double> nextEdge (te::MidiClip& c, double beat, int dir)
    {
        std::optional<double> best;
        for (auto* n : allNotes (c))
            for (double e : { start (n), start (n) + length (n) })
                if ((dir > 0 ? e > beat + 1.0e-6 : e < beat - 1.0e-6) && (! best || (dir > 0 ? e < *best : e > *best))) best = e;
        return best;
    }
}
