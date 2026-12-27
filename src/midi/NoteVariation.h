#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Live 12's note chance, velocity range and probability groups.

    Each note may carry:
      - a chance (0 to 100 %): how likely it is to play each time the clip comes round;
      - a velocity range (velocity deviation): each time it plays, its velocity is moved by a random
        amount between 0 and the range (a negative range plays softer, a positive one louder);
      - a probability group: of the notes in one group, exactly one plays each pass, picked by their
        chances as weights (Cmd-G in the MIDI editor).
    They live on the note's own state, so they save, undo and copy with it.

    Playback: a clip with any of these is marked with how many variations to make; the engine (patch 0013)
    builds that many playback sequences, each rolled afresh here, and plays a different one each pass,
    as it does for its step clips' probability. A MIDI file export writes every note, as written. */

namespace tonkori::notevar
{
    inline const juce::Identifier chanceProp ("tkChance"), velRangeProp ("tkVelDev"), groupProp ("tkChanceGroup"), groupAllProp ("tkChanceGroupAll"),
                                  variantsProp ("tkNoteVariants");
    constexpr int variations = 64;

    inline double chanceOf (const te::MidiNote& n)    { return juce::jlimit (0.0, 1.0, (double) n.state.getProperty (chanceProp, 1.0)); }
    inline int velRangeOf (const te::MidiNote& n)     { return juce::jlimit (-127, 127, (int) n.state.getProperty (velRangeProp, 0)); }
    inline int groupOf (const te::MidiNote& n)        { return (int) n.state.getProperty (groupProp, 0); }

    /** Its group plays all of its notes or none, by the group's chance (else one of them, by theirs). */
    inline bool groupPlaysAll (const te::MidiNote& n) { return groupOf (n) > 0 && (bool) n.state.getProperty (groupAllProp, false); }

    inline bool varies (const te::MidiNote& n)        { return chanceOf (n) < 1.0 || velRangeOf (n) != 0 || groupOf (n) > 0; }
    inline bool varies (const te::MidiList& l)
    {
        for (auto* n : l.getNotes()) if (varies (*n)) return true;
        return false;
    }

    /** Marks the clip so the engine makes variations (or stops), after its notes' chances changed. Not an undo
        step of its own: it follows the notes (and is put right again after an undo, by the editor). */
    inline void refresh (te::MidiClip& clip)
    {
        const bool v = varies (clip.getSequence());
        if (v && (int) clip.state.getProperty (variantsProp, 1) != variations) clip.state.setProperty (variantsProp, variations, nullptr);
        else if (! v && clip.state.hasProperty (variantsProp)) clip.state.removeProperty (variantsProp, nullptr);
    }

    inline void setChance (te::MidiNote& n, double chance, juce::UndoManager* um)
    {
        chance = juce::jlimit (0.0, 1.0, chance);
        if (chance >= 1.0) n.state.removeProperty (chanceProp, um);
        else n.state.setProperty (chanceProp, chance, um);
    }

    inline void setVelRange (te::MidiNote& n, int range, juce::UndoManager* um)
    {
        range = juce::jlimit (-127, 127, range);
        if (range == 0) n.state.removeProperty (velRangeProp, um);
        else n.state.setProperty (velRangeProp, range, um);
    }

    inline void setGroup (te::MidiNote& n, int group, juce::UndoManager* um, bool all = false)
    {
        if (group <= 0) n.state.removeProperty (groupProp, um);
        else n.state.setProperty (groupProp, group, um);
        if (group > 0 && all) n.state.setProperty (groupAllProp, true, um);
        else n.state.removeProperty (groupAllProp, um);
    }

    inline int nextGroup (const te::MidiList& l)
    {
        int g = 0;
        for (auto* n : l.getNotes()) g = juce::jmax (g, groupOf (*n));
        return g + 1;
    }

    /** True while a MIDI file is being written: every note, as written, no dice. */
    inline bool& exporting() { static thread_local bool e = false; return e; }

    /** One pass of the clip: which notes play, at what velocity. The notes that don't play are taken out of a
        copy of the list; the copy then goes through the engine's own export, so nothing else changes. */
    inline juce::MidiMessageSequence rolled (const te::MidiList& list, te::MidiClip& clip, te::MidiList::TimeBase tb, bool mpe, juce::Random& rng)
    {
        te::MidiList copy (list.state.createCopy(), nullptr);
        // groups first: one winner each, weighted by chance; in a clip that repeats, each time round has its own roll
        std::map<std::pair<int, int>, std::vector<te::MidiNote*>> groups;
        const double each = clip.isLooping() && &list != &clip.getSequence() ? clip.getLoopLengthBeats().inBeats() : 0.0;       // (the notes as written are one round)
        for (auto* n : copy.getNotes()) if (groupOf (*n) > 0) groups[{ groupOf (*n), each > 0.0 ? (int) std::floor (n->getStartBeat().inBeats() / each + 1.0e-6) : 0 }].push_back (n);
        std::set<te::MidiNote*> drop;
        for (auto& [id, members] : groups)
        {
            if (groupPlaysAll (*members.front()))
            {
                // all of them or none, by the chance the first of them has (the group's: setting it sets them all)
                if (rng.nextDouble() >= chanceOf (*members.front())) for (auto* n : members) drop.insert (n);
                continue;
            }
            double total = 0;
            for (auto* n : members) total += chanceOf (*n);
            te::MidiNote* winner = nullptr;
            if (total > 0)
            {
                double r = rng.nextDouble() * total;
                for (auto* n : members) { r -= chanceOf (*n); if (r < 0) { winner = n; break; } }
                if (winner == nullptr) winner = members.back();
            }
            for (auto* n : members) if (n != winner) drop.insert (n);
        }
        for (auto* n : copy.getNotes())
        {
            if (groupOf (*n) == 0 && chanceOf (*n) < 1.0 && rng.nextDouble() >= chanceOf (*n)) drop.insert (n);
            if (const int r = velRangeOf (*n); r != 0 && ! drop.count (n))
            {
                const int offset = (int) std::lround (rng.nextDouble() * (double) r);
                n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + offset), nullptr);
            }
        }
        for (auto* n : drop) copy.removeNote (*n, nullptr);
        return te::MidiList::createDefaultPlaybackMidiSequence (copy, clip, tb, mpe);
    }

    /** The engine behaviour's playback sequence: rolled when the clip varies and nothing is being exported. */
    inline juce::MidiMessageSequence playbackSequence (const te::MidiList& list, te::MidiClip& clip, te::MidiList::TimeBase tb, bool mpe)
    {
        if (exporting() || ! clip.state.hasProperty (variantsProp) || ! varies (list))
            return te::MidiList::createDefaultPlaybackMidiSequence (list, clip, tb, mpe);
        static thread_local juce::Random rng (juce::Time::currentTimeMillis() ^ (juce::int64) (std::uintptr_t) &rng);
        return rolled (list, clip, tb, mpe, rng);
    }
}
