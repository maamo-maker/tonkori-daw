#pragma once

#include <JuceHeader.h>
#include <map>

/*  Actions: everything Tonkori can be told to do, by one name each.

    Kinds
      command    a menu command (File > Export Mix...), named by its category and name: "file.exportMix"
      tool       one of the session tools the Assistant has (add_track, set_clip, export_mix...), with values:
                 "tool:add_track"
      macro      a recorded or edited list of actions: "macro.<its uid>"
      script     a JavaScript file in the Scripts folder: "script.<its file name>"
      extension  an action of an extension: "ext.<extension id>.<action id>"

    A menu command's ID was made from its category and name once, at lane D, and is kept in a table
    (script/CommandIds.inc): later builds may rename a command without breaking a macro or script that names it.
    A command added after that table gets the ID makeId gives it. */

namespace tonkori::script
{
    enum class Kind { command, tool, macro, script, extension };

    inline juce::String kindName (Kind k)
    {
        static const char* n[] { "Command", "Session tool", "Macro", "Script", "Extension" };
        return n[(int) k];
    }

    /** "File" and "Export Mix..." give "file.exportMix"; "Edit" and "Clip Gain +1 dB" give "edit.clipGainPlus1Db". */
    inline juce::String makeId (const juce::String& category, const juce::String& name)
    {
        auto words = [] (juce::String s)
        {
            s = s.trim();
            while (s.endsWith (".")) s = s.dropLastCharacters (1);
            s = s.replace ("+", " plus ").replace ("&", " and ").replace ("%", " ");
            // a minus sign before a number ("-1 dB") is a word; a hyphen inside a word ("Plug-in") is not
            juce::String out;
            for (int i = 0; i < s.length(); ++i)
            {
                const auto c = s[i];
                const bool minus = c == '-' && (i == 0 || s[i - 1] == ' ') && i + 1 < s.length() && juce::CharacterFunctions::isDigit (s[i + 1]);
                if (minus) out << " minus ";
                else out << juce::String::charToString (c);
            }
            juce::StringArray w;
            juce::String current;
            for (auto c : out)
            {
                if (juce::CharacterFunctions::isLetterOrDigit (c) && c < 128) current << juce::String::charToString (c);
                else if (current.isNotEmpty()) { w.add (current); current.clear(); }
            }
            if (current.isNotEmpty()) w.add (current);
            return w;
        };
        juce::String cat;
        for (auto& w : words (category)) cat << w.toLowerCase();
        juce::String id;
        for (auto& w : words (name))
            id << (id.isEmpty() ? w.toLowerCase() : w.substring (0, 1).toUpperCase() + w.substring (1).toLowerCase());
        return (cat.isEmpty() ? juce::String ("action") : cat) + "." + (id.isEmpty() ? juce::String ("unnamed") : id);
    }

    /** One action, as the Actions list shows it. */
    struct ActionInfo
    {
        juce::String id, name, category;
        Kind kind = Kind::command;
        juce::CommandID command = 0;        // its number in the command manager (0: a tool, which takes no key)
        juce::String description;           // one line, or empty
        juce::StringArray values;           // the values it takes (a tool's, or a command's dialog's), if any
        bool available = true;              // false: an extension action whose extension did not load
    };

    //==============================================================================
    /** Numbers in the command manager for actions that come and go (macros, scripts, extension actions): the same
        number for the same action at every launch, kept in the preferences, so a key given to one is still its key
        after a restart. A number once given is never given to another action. */
    class CommandNumbers
    {
    public:
        static constexpr juce::CommandID first = 0x7000, last = 0x7fff;
        static bool isDynamic (juce::CommandID c) noexcept { return c >= first && c <= last; }

        explicit CommandNumbers (juce::PropertiesFile* p) : props (p) { load(); }

        /** Its number, given now if it has none yet. 0 once all 4096 are used. */
        juce::CommandID numberFor (const juce::String& actionId)
        {
            if (auto it = byId.find (actionId); it != byId.end()) return it->second;
            if (next > last) return 0;
            const auto n = next++;
            byId[actionId] = n;
            byNumber[n] = actionId;
            store();
            return n;
        }

        juce::String actionFor (juce::CommandID n) const
        {
            if (auto it = byNumber.find (n); it != byNumber.end()) return it->second;
            return {};
        }

    private:
        juce::PropertiesFile* props = nullptr;
        std::map<juce::String, juce::CommandID> byId;
        std::map<juce::CommandID, juce::String> byNumber;
        juce::CommandID next = first;
        static constexpr const char* key = "tkActionNumbers";

        void load()
        {
            if (props == nullptr) return;
            const auto v = juce::JSON::parse (props->getValue (key));
            if (auto* o = v["numbers"].getDynamicObject())
                for (auto& p : o->getProperties())
                {
                    const auto n = (juce::CommandID) (int) p.value;
                    if (! isDynamic (n)) continue;
                    byId[p.name.toString()] = n;
                    byNumber[n] = p.name.toString();
                }
            next = (juce::CommandID) juce::jlimit ((int) first, (int) last + 1, (int) v.getProperty ("next", (int) first));
            for (auto& [n, id] : byNumber) next = juce::jmax (next, n + 1);
        }

        void store()
        {
            if (props == nullptr) return;
            auto* numbers = new juce::DynamicObject();
            for (auto& [id, n] : byId) numbers->setProperty (id, (int) n);
            auto* o = new juce::DynamicObject();
            o->setProperty ("next", (int) next);
            o->setProperty ("numbers", juce::var (numbers));
            props->setValue (key, juce::JSON::toString (juce::var (o), true));
            props->saveIfNeeded();
        }
    };

    //==============================================================================
    /** Where macros, scripts and extensions are kept: ~/Library/Application Support/Tonkori DAW on the Mac. */
    inline juce::File dataFolder()
    {
        if (const auto env = juce::SystemStats::getEnvironmentVariable ("TONKORI_SCRIPTING_FOLDER", {}); env.isNotEmpty())
            return juce::File (env);
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               #if JUCE_MAC
                .getChildFile ("Application Support")
               #endif
                .getChildFile ("Tonkori DAW");
    }

    /** "macro.<uid>" and the like. */
    inline juce::String macroActionId (const juce::String& uid)                       { return "macro." + uid; }
    inline juce::String scriptActionId (const juce::String& name)                     { return "script." + name; }
    inline juce::String extensionActionId (const juce::String& ext, const juce::String& action) { return "ext." + ext + "." + action; }
    inline juce::String toolActionId (const juce::String& tool)                       { return "tool:" + tool; }
}
