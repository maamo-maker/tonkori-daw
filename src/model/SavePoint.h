#pragma once

#include <JuceHeader.h>
#include <optional>
#include <cstring>

namespace te = tracktion;

/*  Saved or edited, as every Mac app does it (the owner, 13 Dec: "make sure that all behaviours abide by the status quo").

    File > Save is greyed while there is nothing to save, and so is Revert to Saved. Undoing back to the saved point
    makes the session clean again (the title loses "Edited", the close button its dot, Save greys), and redoing makes it
    edited again. An autosave or a backup never counts as a save.

    How: when the session is saved or opened, a fingerprint of what it holds is kept. After an Undo or Redo, if the
    fingerprint is the saved one, the session is clean. The fingerprint leaves out where the playhead and
    the loop sit (Tracktion's TRANSPORT) and the time of the last change, which no app counts as an edit. */

namespace tonkori::savepoint
{
    /** FNV-1a over the session's content. */
    inline juce::uint64 fingerprint (const te::Edit& e)
    {
        juce::MemoryOutputStream mo;
        for (int i = 0; i < e.state.getNumProperties(); ++i)
        {
            const auto name = e.state.getPropertyName (i);
            if (name == juce::Identifier ("lastSignificantChange")) continue;      // a clock, stamped on every change
            mo << name.toString() << '=' << e.state[name].toString() << '\n';
        }
        for (auto child : e.state)
        {
            if (child.hasType (te::IDs::TRANSPORT)) continue;              // where the playhead is, the loop: not an edit
            child.writeToStream (mo);
        }
        juce::uint64 h = 1469598103934665603ull;
        auto* p = static_cast<const juce::uint8*> (mo.getData());
        for (size_t i = 0; i < mo.getDataSize(); ++i) { h ^= p[i]; h *= 1099511628211ull; }
        return h;
    }

    /** What the File menu offers. Save only with unsaved changes; Revert only with unsaved changes and a saved file. */
    struct FileMenu { bool save = false, revert = false, saveAs = true, saveCopy = true; };

    inline FileMenu fileMenu (bool edited, bool savedFileExists)
    {
        FileMenu m;
        m.save = edited;
        m.revert = edited && savedFileExists;
        return m;
    }

    /** "Undo Duplicate Track", "Redo Move track": the menu item named for what it does, as on every Mac. */
    inline juce::String undoName (juce::UndoManager& um, bool redo)
    {
        const auto what = redo ? um.getRedoDescription() : um.getUndoDescription();
        const juce::String verb (redo ? "Redo" : "Undo");
        return what.trim().isEmpty() ? verb : verb + " " + what.trim();
    }

    /** The plug-ins' own settings, those not drawn as automation: a third-party plug-in's knob turned in its window
        reaches the session only at the next save, so it is looked at here. */
    inline juce::uint64 parameters (const te::Edit& e)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (auto* p : te::getAllPlugins (e, true))
            for (auto* ap : p->getAutomatableParameters())
                if (! ap->hasAutomationPoints())
                {
                    const float v = ap->getCurrentBaseValue();
                    juce::uint32 bits;
                    std::memcpy (&bits, &v, sizeof (bits));
                    for (int i = 0; i < 4; ++i) { h ^= (bits >> (8 * i)) & 0xff; h *= 1099511628211ull; }
                }
        return h;
    }

    /** Anything that changes the session outside the undo history (a MIDI mapping, a lane shown, a height) marks it
        edited too, as Tracktion only counts what goes through Undo. Left out: the transport, the clock of the last
        change, and what a save or an autosave writes (each plug-in's stored state, where its window sits). */
    struct Watch : private juce::ValueTree::Listener
    {
        explicit Watch (te::Edit& e) : edit (e) { edit.state.addListener (this); }
        ~Watch() override { edit.state.removeListener (this); }

        /** Hold one while saving or autosaving. */
        struct Quiet
        {
            explicit Quiet (Watch* w) : watch (w) { if (watch != nullptr) ++watch->quiet; }
            ~Quiet() { if (watch != nullptr) --watch->quiet; }
            Watch* watch;
        };

    private:
        te::Edit& edit;
        int quiet = 0;

        static bool inTransport (juce::ValueTree v)
        {
            for (; v.isValid(); v = v.getParent()) if (v.hasType (te::IDs::TRANSPORT)) return true;
            return false;
        }

        void touched (const juce::ValueTree& v)
        {
            if (quiet == 0 && ! edit.isLoading() && ! inTransport (v)) edit.markAsChanged();
        }

        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            static const juce::Identifier clock ("lastSignificantChange"), stateBlob ("state");
            if (id == clock) return;
            if (id == te::IDs::windowX || id == te::IDs::windowY || id == te::IDs::windowPos) return;
            if (id == stateBlob && v.hasType (te::IDs::PLUGIN)) return;
            touched (v);
        }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree&) override          { touched (p); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree&, int) override   { touched (p); }
        void valueTreeChildOrderChanged (juce::ValueTree& p, int, int) override           { touched (p); }
    };

    /** Keeps the saved point of one session. */
    struct Tracker
    {
        std::optional<juce::uint64> saved, savedParameters;

        void noteSaved (te::Edit& e)  { saved = fingerprint (e); savedParameters = parameters (e); e.resetChangedStatus(); }
        void noteClean (te::Edit& e)  { saved = fingerprint (e); savedParameters = parameters (e); }
        void forget()                 { saved.reset(); savedParameters.reset(); }

        /** Now and then while the session is clean: a plug-in setting moved since the save marks it edited. */
        void poll (te::Edit& e)
        {
            if (e.hasChangedSinceSaved() || ! savedParameters) return;
            if (parameters (e) != *savedParameters) e.markAsChanged();
        }

        /** After an Undo or Redo: back at the saved point means clean again. Returns true if it is. */
        bool afterUndoRedo (te::Edit& e)
        {
            e.getUndoManager().dispatchPendingMessages();
            if (saved && fingerprint (e) == *saved) { e.resetChangedStatus(); return true; }
            return false;
        }
    };
}
