#pragma once

#include "midi/MidiTools.h"
#include "midi/MidiTools12.h"
#include "midi/Mpe.h"
#include "midi/NoteExpression.h"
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

    /** The pitches of a scale, low to high. */
    inline std::vector<int> pitchesOf (const notes::Scale& scale)
    {
        std::vector<int> all;
        const auto steps = scale.steps();
        for (int p = 0; p < 128; ++p) if (std::find (steps.begin(), steps.end(), ((p - scale.root) % 12 + 12) % 12) != steps.end()) all.push_back (p);
        return all;
    }

    /** The highest and the lowest change places, in steps of the scale. */
    inline void invertInScale (te::MidiClip& c, const Notes& sel, const notes::Scale& scale)
    {
        const auto notes = orAll (c, sel);
        const auto all = pitchesOf (scale);
        if (notes.empty() || all.empty()) return;
        auto degree = [&all] (int p) { return juce::jmax (0, (int) std::distance (all.begin(), std::upper_bound (all.begin(), all.end(), p)) - 1); };
        int lo = 1000, hi = -1;
        for (auto* n : notes) { const int d = degree (n->getNoteNumber()); lo = juce::jmin (lo, d); hi = juce::jmax (hi, d); }
        for (auto* n : notes) n->setNoteNumber (all[(size_t) juce::jlimit (0, (int) all.size() - 1, lo + hi - degree (n->getNoteNumber()))], um (c));
    }

    /** To each note another, so far above it (or below): semitones, or steps of a scale. */
    inline Notes addInterval (te::MidiClip& c, const Notes& sel, int size, const notes::Scale* scale)
    {
        Notes made;
        if (size == 0) return made;
        for (auto* n : orAll (c, sel))
        {
            const int p = scale != nullptr ? stepInScale (n->getNoteNumber(), size, *scale) : n->getNoteNumber() + size;
            if (p < 0 || p > 127) continue;
            if (auto* m = tonkori::mpe::copyNote (c.getSequence(), *n, n->getStartBeat(), um (c))) { m->setNoteNumber (p, um (c)); made.push_back (m); }
        }
        return made;
    }

    /** Stretched in time, each note's own bend, slide and pressure with it. */
    inline void stretchWhole (te::MidiClip& c, const Notes& sel, double factor)
    {
        const auto notes = orAll (c, sel);
        stretch (c, notes, factor);
        for (auto* n : notes) tonkori::expression::stretch (*n, factor, um (c));
    }

    /** A note's chance; a group that plays all of its notes or none has one, so setting it for one sets it for all. */
    inline void setChanceWithGroup (te::MidiClip& c, te::MidiNote& n, double chance)
    {
        if (! notevar::groupPlaysAll (n)) { notevar::setChance (n, chance, um (c)); return; }
        const int g = notevar::groupOf (n);
        for (auto* o : c.getSequence().getNotes()) if (notevar::groupOf (*o) == g) notevar::setChance (*o, chance, um (c));
    }

    /** Chances scattered: each note's lowered by up to so much. */
    inline void randomiseChance (te::MidiClip& c, const Notes& sel, double amount, int seed)
    {
        juce::Random r (seed);
        for (auto* n : orAll (c, sel)) setChanceWithGroup (c, *n, 1.0 - r.nextDouble() * juce::jlimit (0.0, 1.0, amount));
    }
}
