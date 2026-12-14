#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  The session's pan law (Build 67, the owner's decision of 13 Dec).

    Linear by default: centre is unity on both sides, so the unity path stays bit-exact. A session can choose a
    centre of -3, -4.5 or -6 dB instead (sine-cosine, raised to the power the law needs). The choice is kept with the
    session and applied to every track's and bus's volume stages, including those of tracks added later; the
    master is a balance and is left as it is. Changing it is one undo step. */

namespace tonkori::panlaw
{
    enum class Law { linear, minus3, minus4point5, minus6 };

    inline const juce::Identifier prop ("tkPanLaw");

    inline juce::String name (Law l)
    {
        switch (l)
        {
            case Law::linear:       return "linear (0 dB centre)";
            case Law::minus3:       return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "3 dB centre"));
            case Law::minus4point5: return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "4.5 dB centre"));
            case Law::minus6:       return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92" "6 dB centre"));
        }
        return {};
    }

    inline te::PanLaw toEngine (Law l)
    {
        switch (l)
        {
            case Law::minus3:       return te::PanLaw3dBCenter;
            case Law::minus4point5: return te::PanLaw4point5dBCenter;
            case Law::minus6:       return te::PanLaw6dBCenter;
            case Law::linear:       break;
        }
        return te::PanLawLinear;
    }

    inline Law stored (const juce::ValueTree& editState)
    {
        const int v = (int) editState.getProperty (prop, 0);
        return v >= 0 && v <= 3 ? (Law) v : Law::linear;
    }

    inline Law get (te::Edit& e) { return stored (e.state); }

    /** A volume stage's state (not the master's): whether it should follow the session's law. */
    inline bool follows (const juce::ValueTree& plugin)
    {
        return plugin.hasType (te::IDs::PLUGIN) && plugin[te::IDs::type].toString() == te::VolumeAndPanPlugin::xmlTypeName
               && ! plugin.getParent().hasType (te::IDs::MASTERVOLUME);
    }

    /** Sets the law on one volume stage (linear: back to the engine's own default, which Tonkori keeps linear). */
    inline void applyTo (juce::ValueTree plugin, Law l, juce::UndoManager* um)
    {
        if (! follows (plugin)) return;
        const int want = l == Law::linear ? (int) te::PanLawDefault : (int) toEngine (l);
        if ((int) plugin.getProperty (te::IDs::panLaw, (int) te::PanLawDefault) != want)
            plugin.setProperty (te::IDs::panLaw, want, um);
    }

    inline void applyAll (const juce::ValueTree& tree, Law l, juce::UndoManager* um)
    {
        if (follows (tree)) { applyTo (tree, l, um); return; }
        for (auto child : tree) applyAll (child, l, um);
    }

    inline void set (te::Edit& e, Law l)
    {
        auto& um = e.getUndoManager();
        if (get (e) != l) e.state.setProperty (prop, (int) l, &um);
        applyAll (e.state, l, &um);
    }

    /** Keeps the session's volume stages on its law: tracks added later, and an undone or redone change. */
    class Keeper : private juce::ValueTree::Listener
    {
    public:
        explicit Keeper (te::Edit& e) : edit (e), state (e.state) { state.addListener (this); }
        ~Keeper() override { state.removeListener (this); }

    private:
        te::Edit& edit;
        juce::ValueTree state;

        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override
        {
            const auto l = get (edit);
            applyAll (child, l, l == Law::linear ? nullptr : &edit.getUndoManager());
        }

        void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& id) override
        {
            if (tree == state && id == prop) applyAll (state, get (edit), nullptr);
        }
    };
}
