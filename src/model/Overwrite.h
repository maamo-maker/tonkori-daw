#pragma once

#include <JuceHeader.h>
#include "Takes.h"

namespace te = tracktion;

/*  Dropping clips onto other clips (Pro Tools, Ableton Live): the dropped clip wins.
    What it now covers on its track and lane is cut away from the clips underneath: a clip
    overlapping one edge is trimmed (split there, the covered part removed, so its audio stays
    where it was), one inside is removed, one spanning the dropped clip is split around it.
    With Command held at the drop, the dropped clip goes onto a new take lane instead and
    nothing underneath changes (comp from it later). Every change is in the drop's undo step. */

namespace tonkori::overwrite
{
    enum class Drop { overwrite, layer, overlap };

    /** Removes everything in range on one lane of a track, except the clips in keep. */
    inline int clearLane (te::ClipTrack& t, int lane, te::TimeRange range, const juce::Array<te::Clip*>& keep)
    {
        int changed = 0;
        const auto eps = te::TimeDuration::fromSeconds (1.0e-7);
        for (auto edge : { range.getStart(), range.getEnd() })
        {
            te::SelectableList toSplit;
            for (auto* c : takes::clipsOnLane (t, lane))
            {
                const auto p = c->getPosition().time;
                if (! keep.contains (c) && p.getStart() + eps < edge && edge + eps < p.getEnd())
                    toSplit.add (c);
            }
            if (! toSplit.isEmpty()) { te::splitClips (toSplit, edge); changed += toSplit.size(); }
        }

        juce::Array<te::Clip*> doomed;
        for (auto* c : takes::clipsOnLane (t, lane))
        {
            const auto p = c->getPosition().time;
            if (! keep.contains (c) && p.getStart() + eps >= range.getStart() && p.getEnd() <= range.getEnd() + eps)
                doomed.add (c);
        }
        for (auto* c : doomed) { c->removeFromParent(); ++changed; }
        return changed;
    }

    /** True if c overlaps (more than touches) another clip on its lane that isn't in others. */
    inline bool overlapsAnother (te::Clip& c, const juce::Array<te::Clip*>& others)
    {
        auto* t = dynamic_cast<te::ClipTrack*> (c.getTrack());
        if (t == nullptr) return false;
        const auto eps = te::TimeDuration::fromSeconds (1.0e-7);
        const auto r = c.getPosition().time;
        for (auto* o : takes::clipsOnLane (*t, takes::laneOf (c)))
        {
            if (o == &c || others.contains (o)) continue;
            const auto p = o->getPosition().time;
            if (p.getStart() + eps < r.getEnd() && r.getStart() + eps < p.getEnd()) return true;
        }
        return false;
    }

    /** After clips were moved or copied to where they now are: apply the drop rule to each. */
    inline int applyDrop (const juce::Array<te::Clip*>& dropped, Drop mode)
    {
        if (mode == Drop::overlap) return 0;
        int changed = 0;
        if (mode == Drop::layer)
        {
            for (auto* c : dropped)
                if (overlapsAnother (*c, dropped))
                    if (auto* t = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                    {
                        takes::setLane (*c, takes::numLanes (*t) + 1);
                        takes::showLanes (*t, true);
                        ++changed;
                    }
            return changed;
        }
        for (auto* c : dropped)
            if (auto* t = dynamic_cast<te::ClipTrack*> (c->getTrack()))
                changed += clearLane (*t, takes::laneOf (*c), c->getPosition().time, dropped);
        return changed;
    }

    /** The session's choice (Edit > Overwrite on Drop), and Command at the drop to layer. */
    inline const juce::Identifier dropModeProp ("tkDropMode");
    inline Drop sessionDropMode (te::Edit& e) { return (Drop) juce::jlimit (0, 2, (int) e.state.getProperty (dropModeProp, (int) Drop::overwrite)); }
}
