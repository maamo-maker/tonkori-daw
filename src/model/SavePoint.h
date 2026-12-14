#pragma once

#include <JuceHeader.h>
#include <optional>
#include <map>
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
        explicit Watch (te::Edit& e) : edit (e) { learn (edit.state); edit.state.addListener (this); }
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

        /** Tracktion tells some properties changed when they did not: a MIDI clip's mute after every tempo update (so
            the MIDI editor redraws), a track's height after a freeze. Their values are kept here to tell the two apart. */
        std::map<juce::uint64, juce::var> midiMute, trackHeight;

        static juce::uint64 idOf (const juce::ValueTree& v) { return te::EditItemID::fromID (v).getRawID(); }

        std::map<juce::uint64, juce::var>* resent (const juce::ValueTree& v, const juce::Identifier& id)
        {
            if (id == te::IDs::mute && v.hasType (te::IDs::MIDICLIP)) return &midiMute;
            if (id == te::IDs::height && v.hasType (te::IDs::TRACK)) return &trackHeight;
            return nullptr;
        }

        void learn (const juce::ValueTree& v)
        {
            if (v.hasType (te::IDs::MIDICLIP)) midiMute[idOf (v)] = v[te::IDs::mute];
            if (v.hasType (te::IDs::TRACK)) trackHeight[idOf (v)] = v[te::IDs::height];
            for (const auto& c : v) learn (c);
        }

        /** True when the property holds what it held: told again, not changed. */
        bool unchanged (const juce::ValueTree& v, const juce::Identifier& id)
        {
            auto* known = resent (v, id);
            if (known == nullptr) return false;
            const auto key = idOf (v);
            const auto now = v[id];
            if (auto it = known->find (key); it != known->end() && it->second == now) return true;
            (*known)[key] = now;
            return false;
        }

        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            static const juce::Identifier clock ("lastSignificantChange"), stateBlob ("state");
            if (id == clock) return;
            if (unchanged (v, id)) return;
            if (id == te::IDs::windowX || id == te::IDs::windowY || id == te::IDs::windowPos) return;
            if (id == stateBlob && v.hasType (te::IDs::PLUGIN)) return;
            if (v.hasType (te::IDs::PLUGIN) && followsItsCurve (v, id)) return;
            touched (v);
        }

        /** A parameter that follows its automation writes its value into the session as the session plays (a fader's
            volume, a pan): playing, not an edit. What it saves is its curve, and a change to that counts. */
        bool followsItsCurve (const juce::ValueTree& v, const juce::Identifier& id) const
        {
            if (auto p = edit.getPluginCache().getPluginFor (v))
                if (auto param = p->getAutomatableParameterByID (id.toString()))
                    return param->isAutomationActive();
            return false;
        }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override        { learn (c); touched (p); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree&, int) override   { touched (p); }
        void valueTreeChildOrderChanged (juce::ValueTree& p, int, int) override           { touched (p); }
    };

    inline juce::uint64 hashOf (const juce::String& s)
    {
        juce::uint64 h = 1469598103934665603ull;
        for (auto p = s.toRawUTF8(); *p != 0; ++p) { h ^= (juce::uint8) *p; h *= 1099511628211ull; }
        return h;
    }

    /** Each hosted plug-in's settings as the session holds them (what the last save wrote, or what was opened). */
    inline std::map<te::EditItemID, juce::uint64> savedSettings (const te::Edit& e)
    {
        std::map<te::EditItemID, juce::uint64> m;
        for (auto* p : te::getAllPlugins (e, true))
            if (dynamic_cast<te::ExternalPlugin*> (p) != nullptr)
                m[p->itemID] = hashOf (p->state[te::IDs::state].toString());
        return m;
    }

    /** A hosted plug-in's settings now, in the form a save writes them; nothing if it can't be asked. */
    inline std::optional<juce::uint64> settingsNow (te::ExternalPlugin& p)
    {
        auto* pi = p.getAudioPluginInstance();
        if (pi == nullptr) return {};
        juce::MemoryBlock chunk;
        if (! p.guarded ("saving its state", [&] { pi->getStateInformation (chunk); })) return {};
        return hashOf (chunk.getSize() > 0 ? chunk.toBase64Encoding() : juce::String());
    }

    /** Keeps the saved point of one session. */
    struct Tracker
    {
        std::optional<juce::uint64> saved, savedParameters;
        std::map<te::EditItemID, juce::uint64> savedPlugins;

        void noteSaved (te::Edit& e)  { noteClean (e); e.resetChangedStatus(); }
        void noteClean (te::Edit& e)  { saved = fingerprint (e); savedParameters = parameters (e); savedPlugins = savedSettings (e); }
        void forget()                 { saved.reset(); savedParameters.reset(); savedPlugins.clear(); }

        /** The owner, 14 Dec: Save came back by itself after saving. Many plug-ins tell the host something changed when
            nothing did (as their window opens, a general refresh, a knob touched and let go where it was), and the
            engine counted each report as an edit half a second later. Now it asks this first: a report counts only if
            the plug-in's settings differ from those saved. */
        bool reportsMatter (te::Edit& e, const juce::Array<te::EditItemID>& ids)
        {
            if (e.hasChangedSinceSaved() || ! saved) return true;        // edited already, or no saved point yet: nothing to decide
            for (auto id : ids)
            {
                const auto plugin = te::findPluginForID (e, id);
                auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
                if (ext == nullptr) return true;                           // gone, or not one whose settings can be read
                const auto was = savedPlugins.find (id);
                const auto now = settingsNow (*ext);
                if (was == savedPlugins.end() || ! now || *now != was->second) return true;
            }
            return false;
        }

        /** The engine asks reportsMatter before a plug-in's report marks the session edited. */
        void attach (te::Edit& e)
        {
            e.pluginReportsChangedSomething = [this, &e] (const juce::Array<te::EditItemID>& ids) { return reportsMatter (e, ids); };
        }
        void detach (te::Edit& e) { e.pluginReportsChangedSomething = nullptr; }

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
