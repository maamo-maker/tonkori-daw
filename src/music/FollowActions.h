#pragma once
// What a launched clip does once it has played for a while: play again, go to another clip of its track, stop, or give the track
// back to the arrangement. The engine carries it out on the beat, to the sample, by itself; here is what a person chooses from.
//   The clips of a track that touch each other, with no empty slot between them, are a group. Most choices stay inside it, so one
//   track can hold several chains, set apart by an empty slot.
//   Two choices can share the turn, each with its chance.

#include <JuceHeader.h>
#include "../util/NumberText.h"

namespace te = tracktion;

namespace tonkori::launcher::follow
{
    using What = te::FollowAction;

    struct Choice { What what; const char* name; };

    /** In the order of the menu; a nullptr name is a line across it. */
    inline const std::vector<Choice>& choices()
    {
        static const std::vector<Choice> c {
            { What::globalPlayAgain,           "Play again" },
            { What::globalStop,                "Stop" },
            { What::globalReturnToArrangement, "Back to the arrangement" },
            { What::none,                      nullptr },
            { What::currentGroupRoundRobin,    "Next clip, then round again" },
            { What::currentGroupNext,          "Next clip, and stop after the last" },
            { What::currentGroupPrevious,      "Previous clip" },
            { What::currentGroupFirst,         "First clip" },
            { What::currentGroupLast,          "Last clip" },
            { What::currentGroupAny,           "Any clip" },
            { What::currentGroupOther,         "Any other clip" },
            { What::none,                      nullptr },
            { What::nextGroupFirst,            "Next group, first clip" },
            { What::previousGroupFirst,        "Previous group, first clip" },
            { What::otherGroupAny,             "Another group, any clip" },
        };
        return c;
    }

    inline juce::String nameOf (What w)
    {
        for (auto& c : choices()) if (c.name != nullptr && c.what == w) return c.name;
        return te::toString (w);            // (one set by another version: told as the engine calls it)
    }

    struct Action { What what = What::currentGroupRoundRobin; double chance = 1.0; };

    struct Follow
    {
        enum class Unit { loops, beats };
        Unit unit = Unit::loops;
        double after = 1.0;                         // so many times round the clip, or so many beats
        std::vector<Action> actions;                // none: the clip goes round until it is stopped

        bool isOn() const { return ! actions.empty() && after > 0.0; }
    };

    inline Follow get (te::Clip& c)
    {
        Follow f;
        for (auto a : c.state.getChildWithName (te::IDs::FOLLOWACTIONS))
            if (a.hasType (te::IDs::ACTION))
                f.actions.push_back ({ te::followActionFromString (a[te::IDs::type].toString()).value_or (What::currentGroupRoundRobin),
                                       juce::jmax (0.0, (double) a.getProperty (te::IDs::weight, 1.0)) });
        if (c.followActionDurationType.get() == te::Clip::FollowActionDurationType::loops) { f.unit = Follow::Unit::loops; f.after = c.followActionNumLoops.get(); }
        else if (c.followActionBeats.get() > te::BeatDuration())                           { f.unit = Follow::Unit::beats; f.after = c.followActionBeats.get().inBeats(); }
        return f;
    }

    /** What it does from now on. The undo step is the caller's. */
    inline void set (te::Clip& c, const Follow& f, juce::UndoManager* um)
    {
        // the engine's object keeps hold of this tree: it is made once, outside Undo, and never taken away
        auto list = c.state.getOrCreateChildWithName (te::IDs::FOLLOWACTIONS, nullptr);
        const bool on = f.isOn();
        const int n = on ? (int) f.actions.size() : 0;
        while (list.getNumChildren() > n) list.removeChild (list.getNumChildren() - 1, um);
        for (int i = 0; i < n; ++i)
        {
            const auto& a = f.actions[(size_t) i];
            if (i < list.getNumChildren())
            {
                list.getChild (i).setProperty (te::IDs::type, te::toString (a.what), um);
                list.getChild (i).setProperty (te::IDs::weight, a.chance, um);
            }
            else
            {
                juce::ValueTree v (te::IDs::ACTION);
                v.setProperty (te::IDs::type, te::toString (a.what), nullptr);
                v.setProperty (te::IDs::weight, a.chance, nullptr);
                list.appendChild (v, um);
            }
        }
        // off is 0 beats and 0 loops: the clip goes round until it is stopped (a number above 0 makes the engine choose an action itself)
        const auto beats = on && f.unit == Follow::Unit::beats ? f.after : 0.0;
        c.state.setProperty (te::IDs::followActionBeats, beats, um);
        c.state.setProperty (te::IDs::followActionNumLoops, on && f.unit == Follow::Unit::loops ? f.after : 0.0, um);
        c.state.setProperty (te::IDs::followActionDurationType,
                             te::details::toString (on && f.unit == Follow::Unit::loops ? te::Clip::FollowActionDurationType::loops : te::Clip::FollowActionDurationType::beats), um);
    }

    /** "After 2 loops: next clip, then round again (70 %), or stop (30 %)". */
    inline juce::String describe (const Follow& f)
    {
        if (! f.isOn()) return "Goes round until it is stopped";
        const auto n = tonkori::numbers::fixed (f.after, f.after == std::floor (f.after) ? 0 : 2);
        juce::String s = "After " + n + (f.unit == Follow::Unit::loops ? (f.after == 1.0 ? " loop: " : " loops: ") : (f.after == 1.0 ? " beat: " : " beats: "));
        double total = 0.0;
        for (auto& a : f.actions) total += a.chance;
        for (size_t i = 0; i < f.actions.size(); ++i)
        {
            const auto name = nameOf (f.actions[i].what);
            s << (i > 0 ? ", or " : "") << name.substring (0, 1).toLowerCase() << name.substring (1);
            if (f.actions.size() > 1) s << " (" << juce::roundToInt (total > 0.0 ? 100.0 * f.actions[i].chance / total : 0.0) << " %)";
        }
        return s;
    }
}
