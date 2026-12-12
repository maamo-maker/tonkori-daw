#pragma once

#include "Actions.h"

/*  Macros: lists of actions, recorded or edited, kept as files.

    A macro is a .tkmacro file (JSON) in ~/Library/Application Support/Tonkori DAW/Macros:

        { "tonkoriMacro": 1, "uid": "...", "name": "Add, name and bounce", "created": "2026-12-11T09:30:00",
          "steps": [ { "action": "track.insertAudioTrack" },
                     { "action": "edit.rename", "values": { "name": "Lead" } },
                     { "action": "file.exportMix", "values": { "name": "Lead bounce", "format": "wav", "bits": 24 } } ] }

    A step names an action (see Actions.h) and may carry values: what its dialog would otherwise ask for. Every macro
    in the folder is read at launch, so macros survive a restart; a file that cannot be read is listed with the
    reason and the others are read. */

namespace tonkori::script
{
    struct Step
    {
        juce::String action;
        juce::var values;                    // void, or an object of the values

        bool operator== (const Step& o) const { return action == o.action && juce::JSON::toString (values, true) == juce::JSON::toString (o.values, true); }
    };

    struct Macro
    {
        static constexpr int formatVersion = 1;
        juce::String uid, name;
        std::vector<Step> steps;
        juce::Time created;
        juce::File file;                     // where it is kept (empty until saved)

        juce::String actionId() const { return macroActionId (uid); }
    };

    inline juce::var toVar (const Macro& m)
    {
        juce::Array<juce::var> steps;
        for (auto& s : m.steps)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("action", s.action);
            if (s.values.isObject()) o->setProperty ("values", s.values);
            steps.add (juce::var (o));
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("tonkoriMacro", Macro::formatVersion);
        o->setProperty ("uid", m.uid);
        o->setProperty ("name", m.name);
        o->setProperty ("created", m.created.toISO8601 (true));
        o->setProperty ("steps", juce::var (steps));
        return juce::var (o);
    }

    inline bool fromVar (const juce::var& v, Macro& m, juce::String& error)
    {
        if (! v.isObject()) { error = "not a macro (no JSON object)"; return false; }
        const int version = (int) v.getProperty ("tonkoriMacro", 0);
        if (version <= 0) { error = "not a macro (no \"tonkoriMacro\" version)"; return false; }
        if (version > Macro::formatVersion) { error = "made by a newer Tonkori (macro format " + juce::String (version) + ")"; return false; }
        m.uid = v["uid"].toString().trim();
        m.name = v["name"].toString().trim();
        if (m.uid.isEmpty() || m.name.isEmpty()) { error = "it has no uid or no name"; return false; }
        m.created = juce::Time::fromISO8601 (v["created"].toString());
        m.steps.clear();
        if (auto* a = v["steps"].getArray())
            for (auto& s : *a)
            {
                const auto action = s["action"].toString().trim();
                if (action.isEmpty()) { error = "a step names no action"; return false; }
                m.steps.push_back ({ action, s["values"].isObject() ? s["values"] : juce::var() });
            }
        return true;
    }

    //==============================================================================
    /** The Macros folder. Every call works on the message thread. */
    class MacroStore
    {
    public:
        explicit MacroStore (juce::File f) : folder (std::move (f)) { reload(); }

        /** Reads every macro in the folder again, as at launch. */
        void reload()
        {
            macros.clear();
            problems.clear();
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*." + juce::String (extension)))
            {
                Macro m;
                juce::String error;
                if (fromVar (juce::JSON::parse (f.loadFileAsString()), m, error))
                {
                    if (findByUid (m.uid) != nullptr) { problems.add (f.getFileName() + ": the same macro as another file (uid " + m.uid + ")"); continue; }
                    m.file = f;
                    macros.push_back (std::move (m));
                }
                else problems.add (f.getFileName() + ": " + error);
            }
            std::sort (macros.begin(), macros.end(), [] (const Macro& a, const Macro& b) { return a.name.compareNatural (b.name) < 0; });
        }

        const std::vector<Macro>& all() const noexcept { return macros; }
        /** The files that could not be read, each with why. */
        const juce::StringArray& unreadable() const noexcept { return problems; }

        const Macro* findByUid (const juce::String& uid) const
        {
            for (auto& m : macros) if (m.uid == uid) return &m;
            return nullptr;
        }
        const Macro* findByName (const juce::String& name) const
        {
            for (auto& m : macros) if (m.name == name) return &m;
            for (auto& m : macros) if (m.name.equalsIgnoreCase (name.trim())) return &m;
            return nullptr;
        }

        /** "Macro", or "Macro 2" when that is taken. */
        juce::String uniqueName (juce::String base) const
        {
            base = base.trim();
            if (base.isEmpty()) base = "Macro";
            if (findByName (base) == nullptr) return base;
            for (int n = 2;; ++n)
                if (findByName (base + " " + juce::String (n)) == nullptr) return base + " " + juce::String (n);
        }

        /** Writes it (a new uid and file if it has none) and keeps it in the list. */
        bool save (Macro m, juce::String& error)
        {
            m.name = m.name.trim();
            if (m.name.isEmpty()) { error = "A macro needs a name."; return false; }
            if (auto* other = findByName (m.name); other != nullptr && other->uid != m.uid) { error = "There is already a macro called " + m.name + "."; return false; }
            if (m.uid.isEmpty()) m.uid = juce::Uuid().toString();
            if (m.created == juce::Time()) m.created = juce::Time::getCurrentTime();
            if (! folder.createDirectory()) { error = "The Macros folder could not be made: " + folder.getFullPathName(); return false; }
            const auto old = findByUid (m.uid) != nullptr ? findByUid (m.uid)->file : juce::File();
            auto f = folder.getChildFile (juce::File::createLegalFileName (m.name) + "." + extension);
            if (f != old && f.exists()) f = f.getNonexistentSibling (false);
            const auto text = juce::JSON::toString (toVar (m), false);
            juce::TemporaryFile temp (f);
            if (! temp.getFile().replaceWithText (text) || ! temp.overwriteTargetFileWithTemporary()) { error = "The macro could not be written to " + f.getFullPathName(); return false; }
            if (old != juce::File() && old != f) old.deleteFile();
            m.file = f;
            if (auto* there = find (m.uid)) *there = m;
            else macros.push_back (m);
            std::sort (macros.begin(), macros.end(), [] (const Macro& a, const Macro& b) { return a.name.compareNatural (b.name) < 0; });
            return true;
        }

        bool rename (const juce::String& uid, const juce::String& newName, juce::String& error)
        {
            auto* m = find (uid);
            if (m == nullptr) { error = "There is no such macro."; return false; }
            auto copy = *m;
            copy.name = newName;
            return save (copy, error);
        }

        bool remove (const juce::String& uid)
        {
            for (auto it = macros.begin(); it != macros.end(); ++it)
                if (it->uid == uid)
                {
                    it->file.deleteFile();
                    macros.erase (it);
                    return true;
                }
            return false;
        }

        const juce::File& getFolder() const noexcept { return folder; }
        static constexpr const char* extension = "tkmacro";

    private:
        juce::File folder;
        std::vector<Macro> macros;
        juce::StringArray problems;

        Macro* find (const juce::String& uid)
        {
            for (auto& m : macros) if (m.uid == uid) return &m;
            return nullptr;
        }
    };

    //==============================================================================
    /** The macro recorder: while on, every action run by hand (menu, key, toolbar, the Actions list) is a step;
        the values given to its dialog are kept with it, so the macro plays back without the dialog. */
    class Recorder
    {
    public:
        void start()                       { steps.clear(); recording = true; changed(); }
        bool isRecording() const noexcept  { return recording; }
        int size() const noexcept          { return (int) steps.size(); }
        const std::vector<Step>& recorded() const noexcept { return steps; }

        /** Stops and hands over what was recorded. */
        std::vector<Step> stop()
        {
            recording = false;
            auto out = std::move (steps);
            steps.clear();
            changed();
            return out;
        }

        /** An action run by hand. The recorder's own command is not a step. */
        void note (const juce::String& action)
        {
            if (! recording || action.isEmpty() || ignored.contains (action)) return;
            steps.push_back ({ action, {} });
            changed();
        }

        /** The values given to the dialog of the last step that ran this action. */
        void setValues (const juce::String& action, const juce::var& values)
        {
            if (! recording) return;
            for (auto it = steps.rbegin(); it != steps.rend(); ++it)
                if (it->action == action) { it->values = values; changed(); return; }
        }

        /** Its dialog was cancelled: the step goes. */
        void dropLast (const juce::String& action)
        {
            if (! recording || steps.empty() || steps.back().action != action) return;
            steps.pop_back();
            changed();
        }

        juce::StringArray ignored;                 // actions that are never steps (Record Macro itself, the windows of the recorder)
        std::function<void()> onChange;

    private:
        bool recording = false;
        std::vector<Step> steps;
        void changed() { if (onChange) onChange(); }
    };

    //==============================================================================
    /** The Scripts folder: one .js file per script, each an action ("script.<file name>"). */
    class ScriptStore
    {
    public:
        explicit ScriptStore (juce::File f) : folder (std::move (f)) {}

        juce::StringArray names() const
        {
            juce::StringArray n;
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.js")) n.add (f.getFileNameWithoutExtension());
            n.sortNatural();
            return n;
        }
        juce::File fileFor (const juce::String& name) const { return folder.getChildFile (juce::File::createLegalFileName (name.trim()) + ".js"); }
        bool exists (const juce::String& name) const       { return name.trim().isNotEmpty() && fileFor (name).existsAsFile(); }
        juce::String read (const juce::String& name) const { return fileFor (name).loadFileAsString(); }

        bool save (const juce::String& name, const juce::String& code, juce::String& error)
        {
            if (juce::File::createLegalFileName (name.trim()).isEmpty()) { error = "A script needs a name."; return false; }
            if (! folder.createDirectory()) { error = "The Scripts folder could not be made: " + folder.getFullPathName(); return false; }
            if (! fileFor (name).replaceWithText (code)) { error = "The script could not be written to " + fileFor (name).getFullPathName(); return false; }
            return true;
        }
        bool remove (const juce::String& name) { return fileFor (name).deleteFile(); }
        const juce::File& getFolder() const noexcept { return folder; }

    private:
        juce::File folder;
    };
}
