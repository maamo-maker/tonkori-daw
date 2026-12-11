#pragma once

#include "Engine.h"

/*  Extensions: tools that work across the whole session, in a format of Tonkori's own (docs/EXTENSIONS.md).

    An extension is a folder whose name ends in .tkext:

        Session Tools.tkext/
            extension.json      the manifest
            main.js             the script it names

        {
          "tonkoriExtension": 1,
          "id": "studio.tonkori.session-tools",
          "name": "Session Tools",
          "version": "1.0.0",
          "author": "Tonkori",
          "description": "Numbers tracks, adds a vocal set, bounces with the date.",
          "main": "main.js",
          "actions": [
            { "id": "numberTracks", "name": "Number the Selected Tracks", "function": "numberTracks",
              "description": "Puts 01, 02... before the selected tracks' names." }
          ]
        }

    Loaded at launch from the app itself and from ~/Library/Application Support/Tonkori DAW/Extensions. Each runs
    in a context of its own on the script worker: main.js runs once when it loads (it defines the functions its
    actions name, and may define onSessionOpened(session) and onSessionClosed()); an action calls its function
    with the values it was given. An extension that fails to load is listed with the reason; the others load. */

namespace tonkori::script
{
    struct Manifest
    {
        static constexpr int interfaceVersion = 1;
        struct Action { juce::String id, name, function, description; };
        int api = 0;
        juce::String id, name, version, author, description, main;
        std::vector<Action> actions;
    };

    namespace ext
    {
        inline bool isIdentifier (const juce::String& s)
        {
            if (s.isEmpty() || juce::CharacterFunctions::isDigit (s[0])) return false;
            for (auto c : s) if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '_' || c == '$') || c > 127) return false;
            return true;
        }
        inline bool isExtensionId (const juce::String& s)
        {
            if (s.length() < 3 || s.length() > 100 || ! s.containsChar ('.') || s.startsWithChar ('.') || s.endsWithChar ('.')) return false;
            for (auto c : s) if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '.' || c == '-' || c == '_') || c > 127) return false;
            return true;
        }
        inline bool isActionId (const juce::String& s)
        {
            if (s.isEmpty() || s.length() > 64) return false;
            for (auto c : s) if (! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '-' || c == '_') || c > 127) return false;
            return true;
        }
    }

    /** Reads and checks a manifest. False with the reason when it cannot be used. */
    inline bool parseManifest (const juce::String& json, Manifest& m, juce::String& error)
    {
        juce::var v;
        if (const auto r = juce::JSON::parse (json, v); r.failed()) { error = "extension.json is not valid JSON (" + r.getErrorMessage() + ")"; return false; }
        if (! v.isObject()) { error = "extension.json holds no object"; return false; }
        m = {};
        m.api = (int) v.getProperty ("tonkoriExtension", 0);
        if (m.api <= 0) { error = "extension.json has no \"tonkoriExtension\" (the interface version, 1)"; return false; }
        if (m.api > Manifest::interfaceVersion) { error = "it is made for a newer Tonkori (interface " + juce::String (m.api) + "; this one has " + juce::String (Manifest::interfaceVersion) + ")"; return false; }
        m.id = v["id"].toString().trim();
        m.name = v["name"].toString().trim();
        m.version = v.getProperty ("version", "1.0").toString().trim();
        m.author = v["author"].toString().trim();
        m.description = v["description"].toString().trim();
        m.main = v.getProperty ("main", "main.js").toString().trim();
        if (! ext::isExtensionId (m.id)) { error = "its id \"" + m.id + "\" is not of the form studio.example.name (letters, digits, dots, - and _)"; return false; }
        if (m.name.isEmpty() || m.name.length() > 80) { error = "it has no name (or one longer than 80 characters)"; return false; }
        if (m.main.isEmpty() || m.main.containsAnyOf ("/\\:") || m.main.startsWithChar ('.') || ! m.main.endsWithIgnoreCase (".js"))
        { error = "its \"main\" must be the name of a .js file in its own folder"; return false; }
        if (auto* a = v["actions"].getArray())
        {
            if (a->size() > 200) { error = "it has more than 200 actions"; return false; }
            for (auto& x : *a)
            {
                Manifest::Action act { x["id"].toString().trim(), x["name"].toString().trim(), x["function"].toString().trim(), x["description"].toString().trim() };
                if (! ext::isActionId (act.id)) { error = "an action's id \"" + act.id + "\" is not letters, digits, - and _"; return false; }
                if (act.name.isEmpty()) { error = "the action \"" + act.id + "\" has no name"; return false; }
                if (! ext::isIdentifier (act.function)) { error = "the action \"" + act.id + "\" names no function"; return false; }
                for (auto& other : m.actions) if (other.id == act.id) { error = "two actions are called \"" + act.id + "\""; return false; }
                m.actions.push_back (act);
            }
        }
        else if (! v["actions"].isVoid()) { error = "\"actions\" is not a list"; return false; }
        return true;
    }

    /** An extension as found: its manifest, its script and where it came from. */
    struct Bundle
    {
        Manifest manifest;
        juce::String code;
        juce::File folder;                   // empty for one inside the app
        bool builtIn = false;
        juce::String problem;                // why it cannot load (empty when it can be tried)
        juce::String label() const { return manifest.name.isNotEmpty() ? manifest.name : folder.getFileNameWithoutExtension(); }
    };

    inline Bundle readBundle (const juce::File& folder)
    {
        Bundle b;
        b.folder = folder;
        const auto mf = folder.getChildFile ("extension.json");
        if (! mf.existsAsFile()) { b.problem = "there is no extension.json in it"; return b; }
        if (mf.getSize() > 256 * 1024) { b.problem = "extension.json is larger than 256 KB"; return b; }
        if (! parseManifest (mf.loadFileAsString(), b.manifest, b.problem)) return b;
        const auto main = folder.getChildFile (b.manifest.main);
        if (! main.existsAsFile()) { b.problem = "its script " + b.manifest.main + " is not in its folder"; return b; }
        if (main.getSize() > 4 * 1024 * 1024) { b.problem = "its script is larger than 4 MB"; return b; }
        b.code = main.loadFileAsString();
        return b;
    }

    inline Bundle bundleFromText (const juce::String& manifestJson, const juce::String& code)
    {
        Bundle b;
        b.builtIn = true;
        if (parseManifest (manifestJson, b.manifest, b.problem)) b.code = code;
        return b;
    }

    /** Every .tkext folder in a folder, sorted by name. */
    inline std::vector<Bundle> bundlesIn (const juce::File& folder)
    {
        std::vector<Bundle> out;
        auto dirs = folder.findChildFiles (juce::File::findDirectories, false, "*.tkext");
        dirs.sort();
        for (auto& d : dirs) out.push_back (readBundle (d));
        return out;
    }

    //==============================================================================
    /** An extension that loaded: its context lives on the worker (made and freed there). */
    struct Loaded
    {
        Bundle bundle;
        std::unique_ptr<Context> context;
        bool ok = false;
        juce::String status;                 // "loaded", or why not
    };
}
