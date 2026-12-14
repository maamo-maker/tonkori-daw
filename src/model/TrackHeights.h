#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Track heights in the arrangement, as Ableton Live does them (the owner, 13 Dec: "Use the Ableton option-click the edge
    and minimize to my liking. Also have a button that minimizes 100%").

    Drag a track's bottom edge to resize it; with several tracks selected, dragging one's edge sizes all of them; with
    Option held, every track. Collapse All brings every track down to one thin row (colour, name), and pressed again
    brings each back to the height it had. Heights are saved with the session; they are a view, so they are not undo
    steps and do not mark the session edited. */

namespace tonkori::heights
{
    inline const juce::Identifier heightProp ("tkHeight"), beforeCollapseProp ("tkHeightBeforeCollapse");

    constexpr int collapsed = 22, compact = 33, standard = 86, tallest = 366;

    inline int get (const te::Track& t)       { return juce::jlimit (collapsed, tallest, (int) t.state.getProperty (heightProp, standard)); }
    inline void set (te::Track& t, int h)     { t.state.setProperty (heightProp, juce::jlimit (collapsed, tallest, h), nullptr); }
    inline bool isCollapsed (const te::Track& t) { return get (t) <= collapsed; }

    /** The tracks a drag on `grabbed`'s edge sizes: every track with Option; the selection if `grabbed` is in it;
        else `grabbed` alone. */
    inline juce::Array<te::Track*> resizeTargets (te::Track& grabbed, const juce::Array<te::Track*>& selected, bool option)
    {
        if (option)
        {
            juce::Array<te::Track*> all;
            for (auto* t : te::getAudioTracks (grabbed.edit)) all.add (t);
            return all;
        }
        if (selected.contains (&grabbed) && selected.size() > 1) return selected;
        return { &grabbed };
    }

    inline void setAll (const juce::Array<te::Track*>& tracks, int h)
    {
        for (auto* t : tracks) if (t != nullptr) set (*t, h);
    }

    inline void collapse (te::Track& t)
    {
        if (isCollapsed (t)) return;
        t.state.setProperty (beforeCollapseProp, get (t), nullptr);
        set (t, collapsed);
    }

    inline void expand (te::Track& t)
    {
        if (! isCollapsed (t)) return;
        set (t, (int) t.state.getProperty (beforeCollapseProp, standard));
        t.state.removeProperty (beforeCollapseProp, nullptr);
    }

    inline bool allCollapsed (te::Edit& e)
    {
        auto tracks = te::getAudioTracks (e);
        if (tracks.isEmpty()) return false;
        for (auto* t : tracks) if (! isCollapsed (*t)) return false;
        return true;
    }

    /** Collapse All, or, when every track is collapsed already, each back to its own height. Returns true if it
        collapsed them. */
    inline bool toggleAll (te::Edit& e)
    {
        const bool collapse_ = ! allCollapsed (e);
        for (auto* t : te::getAudioTracks (e))
        {
            if (collapse_) collapse (*t);
            else expand (*t);
        }
        return collapse_;
    }

    /** One track's collapse control: collapses or expands it; with Option, does the same to every track, as in Live. */
    inline void toggleOne (te::Track& t, bool option)
    {
        const bool toCollapsed = ! isCollapsed (t);
        if (option)
        {
            for (auto* o : te::getAudioTracks (t.edit))
                toCollapsed ? collapse (*o) : expand (*o);
            return;
        }
        toCollapsed ? collapse (t) : expand (t);
    }
}
