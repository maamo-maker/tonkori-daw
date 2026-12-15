#pragma once

#include <JuceHeader.h>
#include "ViewState.h"
#include "../model/Automation.h"
#include "../model/TrackAutomation.h"

/*  The Automation section of a track's right-click menu: the same on the mixer strip, the track header and the track's
    lane in the arrangement (the owner, 13 Dec: "automation function should also be in the right click menu when clicking
    on the channel strip or the arrangement view. One should be able to turn automation on and off quickly"). */

namespace tonkori::ui
{
    inline void addAutomationMenu (juce::PopupMenu& m, ViewState& vs, te::AudioTrack& t)
    {
        namespace ta = tonkori::trackauto;
        namespace au = tonkori::automation;
        te::Track::Ptr keep (&t);
        juce::PopupMenu a;

        a.addItem ("Automation On (this track)", true, ta::isOn (t), [&vs, keep]
        {
            ta::setOn (*keep, ! ta::isOn (*keep));
            vs.changed();
        });

        const bool lanesOpen = ! au::lanes (t).isEmpty() && ! au::folded (t);
        a.addItem (lanesOpen ? "Hide Automation Lanes" : "Show Automation Lanes", [&vs, keep] { au::toggleLanes (*keep); vs.changed(); });
        if (auto* v = au::volumeOf (t))
            a.addItem ("Volume Lane", true, au::isShown (t, *v) && ! au::folded (t), [&vs, keep]
            {
                if (auto* p = au::volumeOf (*keep)) au::show (*keep, *p, ! (au::isShown (*keep, *p) && ! au::folded (*keep)));
                vs.changed();
            });
        if (auto* p = au::panOf (t))
            a.addItem ("Pan Lane", true, au::isShown (t, *p) && ! au::folded (t), [&vs, keep]
            {
                if (auto* q = au::panOf (*keep)) au::show (*keep, *q, ! (au::isShown (*keep, *q) && ! au::folded (*keep)));
                vs.changed();
            });

        // Dry/Wet of each effect on the track, as a lane like Volume's (the owner, 14 Dec: "control the mix intensity of
        // the effect in the timeline ... automate it")
        {
            juce::PopupMenu dw;
            for (auto* p : t.pluginList)
                if (auto* mix = au::dryWetOf (*p))
                {
                    te::Plugin::Ptr plug (p);
                    dw.addItem (p->getName(), true, au::isShown (t, *mix) && ! au::folded (t), [&vs, keep, plug]
                    {
                        if (auto* m = au::dryWetOf (*plug)) au::show (*keep, *m, ! (au::isShown (*keep, *m) && ! au::folded (*keep)));
                        vs.changed();
                    });
                }
            a.addSubMenu ("Dry/Wet Lanes", dw, dw.getNumItems() > 0);
        }
        a.addSeparator();
        a.addSectionHeader ("Whole session");
        vs.addCommands (a, { "Automation Read", "Automation Write (Touch)" });
        a.addSubMenu ("Mode", vs.commandMenu ({ "Automation Mode: Read", "Automation Mode: Touch", "Automation Mode: Latch",
                                                "Automation Mode: Write", "Automation Mode: Trim" }));
        a.addSeparator();
        a.addItem ("Clear This Track's Automation", ta::hasAutomation (t), false, [&vs, keep]
        {
            auto& um = keep->edit.getUndoManager();
            um.beginNewTransaction ("Clear Automation");
            ta::clear (*keep, &um);
            vs.changed();
        });

        m.addSubMenu (ta::isOn (t) ? "Automation" : "Automation (off)", a);
    }
}
