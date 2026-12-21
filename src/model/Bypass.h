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
    would cost the CPU of each. Its data is left as it is, so a session opens exactly as it was saved; its window,
    linked to its host when it opens (connect()), shows Bypass on while the host has it resting, and a click there
    brings it in through the console's switch. The console's switch brings it in; Undo puts it back to rest.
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

    /** Switched out at rest: off the engine's graph (see above); nothing else of it changes. Not an undo step. */
    inline void rest (te::Plugin& p)
    {
        p.state.setProperty (te::IDs::enabled, false, nullptr);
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

    /** One switch of a Tonkori effect's own Bypass: the parameter's value before and after, so Undo puts back exactly
        what was there (the plug-in's place on the graph is undone by its own property, in the same step). */
    struct Step : public juce::UndoableAction
    {
        Step (te::Edit& e, te::EditItemID i, float to, float from) : edit (e), id (i), now (to), before (from) {}
        bool perform() override { setOwn (now);    return true; }
        bool undo() override    { setOwn (before); return true; }
        int getSizeInUnits() override { return 8; }
        void setOwn (float v)
        {
            if (auto p = te::findPluginForID (edit, id))
                if (auto* b = ownBypass (*p)) b->setValueNotifyingHost (v);
        }
        te::Edit& edit;
        const te::EditItemID id;
        const float now, before;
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
            auto* b = ownBypass (p);
            const float from = b->getValue(), to = bypassed ? 1.0f : 0.0f;
            if (! p.isEnabled()) p.setEnabled (true);
            if (from != to) um.perform (new Step (p.edit, p.itemID, to, from), name);
        }
        else
        {
            p.setEnabled (! bypassed);
        }
        um.beginNewTransaction();
    }

    inline void toggle (te::Plugin& p) { set (p, ! isBypassed (p)); }

    /** Links a Tonkori effect's window to its host (called as the window opens): the window's Bypass shows the host's
        rest, and a click on it while resting switches the effect in, one undo step. Returns false for another
        maker's plug-in (its window is its own). */
    inline bool connect (te::Plugin& p)
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (&p);
        auto* proc = ext != nullptr ? dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
        if (proc == nullptr) return false;
        te::SafeSelectable<te::Plugin> safe (p);                   // the window may outlive the plug-in, never the reverse
        proc->hostResting = [safe] { return safe != nullptr && ! safe->isEnabled(); };
        proc->bringIn = [safe]
        {
            if (safe == nullptr) return;
            safe->edit.getUndoManager().beginNewTransaction ("Bypass off");
            set (*safe, false);
        };
        return true;
    }}
