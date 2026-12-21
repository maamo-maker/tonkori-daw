#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"

namespace te = tracktion;

/*  One bypass per plug-in (Build 71). The owner, 20 Dec: "Bypass on the plugin does not communicate with the console
    plugin bypass." There were two switches: the console's insert slot set the engine's enable flag, and a Tonkori
    effect's window set the effect's own Bypass parameter, and neither read the other.

    A Tonkori effect's own Bypass is now the switch everywhere: it crossfades to the dry signal in 10 ms, lined up with
    the effect's latency (the engine's enable flag drops the plug-in from the graph at once, with a click). The console,
    the insert menus and the window all read and set it here, as one undo step. Another maker's plug-in keeps the
    engine's flag, which its window's Bypass (GenericPluginEditor) and the console already share.

    A session saved before Build 71 can hold a Tonkori effect bypassed with the engine's flag: open() moves that onto
    the effect's own Bypass. Tested in group 196. */

namespace tonkori::bypass
{
    inline fx::Processor* tonkoriOf (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
            return dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance());
        return nullptr;
    }

    inline juce::RangedAudioParameter* ownBypass (te::Plugin& p)
    {
        if (auto* proc = tonkoriOf (p))
            return dynamic_cast<juce::RangedAudioParameter*> (proc->apvts.getParameter ("bypass"));
        return nullptr;
    }

    /** Whether the plug-in is bypassed, however it was switched. */
    inline bool isBypassed (te::Plugin& p)
    {
        if (! p.isEnabled()) return true;
        if (auto* b = ownBypass (p)) return b->getValue() >= 0.5f;
        return false;
    }

    /** Sets it without an undo step (undo() and redo() use this). */
    inline void apply (te::Plugin& p, bool bypassed)
    {
        if (auto* b = ownBypass (p))
        {
            if (! p.isEnabled()) p.setEnabled (true);
            b->setValueNotifyingHost (bypassed ? 1.0f : 0.0f);
        }
        else
        {
            p.setEnabled (! bypassed);
        }
    }

    struct Step : public juce::UndoableAction
    {
        Step (te::Edit& e, te::EditItemID i, bool to, bool from) : edit (e), id (i), now (to), before (from) {}
        bool perform() override { if (auto p = te::findPluginForID (edit, id)) apply (*p, now); return true; }
        bool undo() override    { if (auto p = te::findPluginForID (edit, id)) apply (*p, before); return true; }
        int getSizeInUnits() override { return 8; }
        te::Edit& edit;
        const te::EditItemID id;
        const bool now, before;
    };

    /** Sets it as one step of the session's undo history. */
    inline void set (te::Plugin& p, bool bypassed)
    {
        const bool was = isBypassed (p);
        if (was == bypassed && p.isEnabled()) return;
        auto& um = p.edit.getUndoManager();
        const juce::String name = (bypassed ? "Bypass " : "Switch in ") + p.getName();
        um.beginNewTransaction (name);
        if (ownBypass (p) != nullptr)
        {
            // a Tonkori effect: its own Bypass. A plug-in switched off with the engine's flag (an older session) is
            // switched on again in the same step, so Undo puts back exactly what was there
            if (! p.isEnabled()) p.setEnabled (true);
            um.perform (new Step (p.edit, p.itemID, bypassed, was), name);
        }
        else
        {
            p.setEnabled (! bypassed);
        }
        um.beginNewTransaction();
    }

    inline void toggle (te::Plugin& p) { set (p, ! isBypassed (p)); }

    /** A session saved before Build 71: a Tonkori effect bypassed with the engine's flag takes its own Bypass instead
        (not an undo step: the session sounds the same). Returns how many were moved. */
    inline int open (te::Edit& edit)
    {
        int moved = 0;
        for (auto* p : te::getAllPlugins (edit, false))
            if (! p->isEnabled())
                if (auto* b = ownBypass (*p))
                {
                    p->state.setProperty (te::IDs::enabled, true, nullptr);
                    b->setValueNotifyingHost (1.0f);
                    ++moved;
                }
        return moved;
    }
}
