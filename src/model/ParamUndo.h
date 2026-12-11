#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Undo for a track's fader and pan (lane D, stability).

    The engine keeps a parameter's value in the session with no undo manager: AutomatableParameter writes its
    attached value with setValue (v, nullptr), so a fader drag inside an undo transaction leaves nothing to undo.
    This records the move itself: a Gesture notes the value when a drag starts and, when it ends, adds one undoable
    step from that value to the new one (none if it ended where it began). set() does the same for a single change,
    a typed level or a menu's "Fader to 0 dB".

    The step finds its parameter again by the plug-in's ID and the parameter's ID each time it is undone or redone,
    so it still reaches a track that was deleted and brought back by undo (a new object). Undoing sets the value as
    a person would, with notification, so linked faders follow and automation recording sees it. */

namespace tonkori::paramundo
{
    struct Address
    {
        te::EditItemID plugin;
        juce::String param;
    };

    inline Address addressOf (te::AutomatableParameter& p)
    {
        return { p.getPlugin() != nullptr ? p.getPlugin()->itemID : te::EditItemID(), p.paramID };
    }

    inline te::AutomatableParameter* find (te::Edit& edit, const Address& a)
    {
        if (! a.plugin.isValid()) return nullptr;
        if (auto plugin = te::findPluginForID (edit, a.plugin))
            for (auto* p : plugin->getAutomatableParameters())
                if (p->paramID == a.param) return p;
        return nullptr;
    }

    /** One move of one parameter, from one value to another. */
    struct Move : public juce::UndoableAction
    {
        Move (te::Edit& e, Address a, float f, float t) : edit (e), address (std::move (a)), from (f), to (t) {}

        bool perform() override { return apply (to); }
        bool undo() override    { return apply (from); }
        int getSizeInUnits() override { return 16; }

        bool apply (float v)
        {
            if (auto* p = find (edit, address))
                if (p->getCurrentBaseValue() != v) p->setParameter (v, juce::sendNotification);
            return true;                             // a parameter that is gone leaves nothing to do, which is not a failure
        }

        te::Edit& edit;
        const Address address;
        const float from, to;
    };

    /** A drag: begin() when it starts, end() when it lets go. */
    class Gesture
    {
    public:
        void begin (te::AutomatableParameter& p)
        {
            edit = &p.getEdit();
            address = addressOf (p);
            from = p.getCurrentBaseValue();
            active = true;
        }

        /** Adds the drag to the undo manager as one step if the value moved. Returns whether it did. */
        bool end (juce::UndoManager& um)
        {
            if (! active || edit == nullptr) return false;
            active = false;
            auto* p = find (*edit, address);
            if (p == nullptr) return false;
            const float to = p->getCurrentBaseValue();
            if (to == from) return false;
            return um.perform (new Move (*edit, address, from, to));
        }

        bool isActive() const noexcept { return active; }

    private:
        te::Edit* edit = nullptr;
        Address address;
        float from = 0.0f;
        bool active = false;
    };

    /** A single change, set and recorded as one undo step. */
    inline void set (te::AutomatableParameter& p, float value, juce::UndoManager& um)
    {
        const float from = p.getCurrentBaseValue();
        p.setParameter (value, juce::sendNotification);
        const float to = p.getCurrentBaseValue();
        if (to != from) um.perform (new Move (p.getEdit(), addressOf (p), from, to));
    }
}
