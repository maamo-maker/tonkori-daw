#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  One track's automation on or off, from a right-click (the owner, 13 Dec: "One should be able to turn automation on
    and off quickly from the right click").

    Off: every curve on the track (fader, pan, sends, every plug-in parameter) is bypassed through the engine's own
    switch (AutomationCurve::bypass), so its parameters hold their manual values; the curves are kept, untouched, and
    come back on with one click. Saved with the session. Clear removes the track's curves in one undo step. */

namespace tonkori::trackauto
{
    inline const juce::Identifier offProp ("tkAutomationOff");

    inline juce::Array<te::AutomatableParameter*> params (te::Track& t) { return t.getAllAutomatableParams(); }

    inline bool hasAutomation (te::Track& t)
    {
        for (auto* p : params (t)) if (p->getCurve().getNumPoints() > 0) return true;
        return false;
    }

    inline bool isOn (const te::Track& t) { return ! (bool) t.state.getProperty (offProp, false); }

    inline void setOn (te::Track& t, bool on)
    {
        if (on) t.state.removeProperty (offProp, nullptr);
        else    t.state.setProperty (offProp, true, nullptr);
        for (auto* p : params (t))
        {
            auto& c = p->getCurve();
            if (c.getNumPoints() == 0 && on) continue;
            c.bypass = ! on;
            p->updateStream();
        }
    }

    /** A curve made while the track's automation is off starts off too. Call after drawing or recording on it. */
    inline void keepOff (te::Track& t)
    {
        if (! isOn (t)) setOn (t, false);
    }

    inline int clear (te::Track& t, juce::UndoManager* um)
    {
        int n = 0;
        for (auto* p : params (t))
            if (p->getCurve().getNumPoints() > 0) { p->getCurve().clear (um); ++n; }
        return n;
    }
}
