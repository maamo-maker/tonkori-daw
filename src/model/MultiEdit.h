#pragma once

#include <JuceHeader.h>
#include <vector>
#include "ClipFades.h"
#include "ClipGroups.h"

namespace te = tracktion;

/*  Editing many clips at once, as Ableton Live does it (the owner, 13 Dec: "When trim multiple tracks with the same trim
    make it that I can do it to multiple clips that require the same edit like a fade, a splice etc... have it like
    Ableton in this respect").

    With several clips selected, grabbing an edge of one of them trims every selected clip by the same amount, each
    stopping at its own limits; grabbing a fade handle gives every selected audio clip the same fade (and, with Option,
    the same shape); the Cut tool cuts every selected clip that crosses the point clicked. A clip that is not part of
    the selection is edited on its own, and the selection becomes that clip, as before. */

namespace tonkori::multiedit
{
    /** The clips an edit on `grabbed` acts on: the whole selection if `grabbed` is in it, else `grabbed` alone. */
    inline juce::Array<te::Clip*> targets (te::Clip& grabbed, const juce::Array<te::Clip*>& selected)
    {
        if (! selected.contains (&grabbed) || selected.size() < 2) return { &grabbed };
        auto r = selected;
        r.removeAllInstancesOf (nullptr);
        r.removeFirstMatchingValue (&grabbed);
        r.insert (0, &grabbed);                                // the grabbed clip first: it leads (its edge snaps)
        return r;
    }

    /** One clip as it was when the drag began. */
    struct Original
    {
        te::Clip::Ptr clip;
        te::ClipPosition pos;
    };

    inline std::vector<Original> capture (const juce::Array<te::Clip*>& clips)
    {
        std::vector<Original> r;
        for (auto* c : clips) if (c != nullptr) r.push_back ({ c, c->getPosition() });
        return r;
    }

    inline const te::TimeDuration minLength() { return te::TimeDuration::fromSeconds (0.002); }

    /** Moves every start by `delta` from where it was, each within its own limits (not before its source starts,
        never past its own end). */
    inline void trimStart (const std::vector<Original>& clips, te::TimeDuration delta)
    {
        for (auto& o : clips)
        {
            if (o.clip == nullptr || o.clip->getParent() == nullptr) continue;
            const auto minStart = juce::jmax (te::TimePosition(), o.pos.getStart() - o.pos.getOffset());
            const auto maxStart = o.pos.getEnd() - minLength();
            auto s = o.pos.getStart() + delta;
            s = juce::jlimit (minStart, juce::jmax (minStart, maxStart), s);
            o.clip->setStart (s, true, false);
        }
    }

    /** Moves every end by `delta` from where it was, each within its own limits (not past its source's end unless it
        loops, never before its own start). */
    inline void trimEnd (const std::vector<Original>& clips, te::TimeDuration delta)
    {
        for (auto& o : clips)
        {
            if (o.clip == nullptr || o.clip->getParent() == nullptr) continue;
            auto e = juce::jmax (o.pos.getStart() + minLength(), o.pos.getEnd() + delta);
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (o.clip.get()))
                if (ac->getSourceLength() > te::TimeDuration() && ! ac->isLooping())
                    e = juce::jmin (e, o.pos.getStart() + (ac->getSourceLength() - o.pos.getOffset()));
            o.clip->setEnd (e, true);
        }
    }

    /** The same fade on every audio clip among them, each no longer than the clip. A clip with no fade shape of its
        own takes `shape`, the grabbed clip's. */
    inline void fadeLength (const std::vector<Original>& clips, bool fadeIn, te::TimeDuration len, const FadeSpec& shape)
    {
        for (auto& o : clips)
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (o.clip.get()); ac != nullptr && ac->getParent() != nullptr)
            {
                const auto l = juce::jlimit (te::TimeDuration(), ac->getPosition().getLength(), len);
                fades::setLength (*ac, fadeIn, l);
                if (! ac->state.hasProperty (fadeIn ? ids::fadeInSpec : ids::fadeOutSpec))
                    fades::setSpec (*ac, fadeIn, shape);
            }
    }

    inline void fadeShape (const std::vector<Original>& clips, bool fadeIn, const FadeSpec& shape)
    {
        for (auto& o : clips)
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (o.clip.get()); ac != nullptr && ac->getParent() != nullptr)
                fades::setSpec (*ac, fadeIn, shape);
    }

    /** The Cut tool, or Cmd-E at a point: cuts each of the clips that crosses `t` (with the rest of its clip group). */
    inline te::SelectableList cut (te::Edit& e, const juce::Array<te::Clip*>& clips, te::TimePosition t, juce::UndoManager* um)
    {
        te::SelectableList l;
        for (auto* c : clips)
            if (c != nullptr && c->getPosition().time.contains (t) && c->getPosition().getStart() != t) l.add (c);
        if (l.isEmpty()) return {};
        return clipgroups::split (e, l, t, um);
    }
}
