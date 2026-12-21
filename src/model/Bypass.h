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

    Resting: an effect switched out with nothing to cross back from (the Classic Console's modules as they are put on
    every channel, an effect from a session saved before Build 71) stays off the engine's graph, because a bypassed
    Tonkori effect keeps processing so it can cross back in without a click, and switching every resting effect on
    would cost the CPU of each. Its own Bypass is set too, so its window says what the console says (rest(); open()
    does it for a session as it opens). The console's switch brings a resting effect in; Undo puts it back to rest.
    Tested in group 196. */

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

    /** Switched out at rest: off the engine's graph and, a Tonkori effect, its own Bypass on (see above). Not an undo step. */
    inline void rest (te::Plugin& p)
    {
        if (ownBypass (p) == nullptr) p.initialiseFully();          // the effect's instance, if it is not made yet
        p.state.setProperty (te::IDs::enabled, false, nullptr);
        if (auto* b = ownBypass (p)) b->setValueNotifyingHost (1.0f);
    }

    /** Sets it without an undo step (undo() and redo() use this; it never records one, since an undo step cannot be
        recorded while another is being undone). */
    inline void apply (te::Plugin& p, bool bypassed)
    {
        if (auto* b = ownBypass (p))
        {
            if (! p.isEnabled()) p.state.setProperty (te::IDs::enabled, true, nullptr);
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
        if (was == bypassed) return;
        auto& um = p.edit.getUndoManager();
        const juce::String name = (bypassed ? "Bypass " : "Switch in ") + p.getName();
        um.beginNewTransaction (name);
        if (ownBypass (p) != nullptr)
        {
            // a Tonkori effect: its own Bypass. A resting one is put on the graph in the same step, so Undo puts it
            // back to rest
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

    /** As a session opens: every Tonkori effect resting off the graph has its own Bypass set, so its window agrees (a
        session saved before Build 71 had only the engine's flag). It stays off the graph. Not an undo step: the session
        sounds the same. Returns how many were set. */
    inline int open (te::Edit& edit)
    {
        int moved = 0;
        for (auto* p : te::getAllPlugins (edit, false))
            if (! p->isEnabled())
                if (auto* b = ownBypass (*p))
                    if (b->getValue() < 0.5f) { b->setValueNotifyingHost (1.0f); ++moved; }
        return moved;
    }
}
