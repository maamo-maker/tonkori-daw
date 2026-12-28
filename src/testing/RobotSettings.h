#pragma once

#include <JuceHeader.h>

/*  Each robot starts from the settings the first robot found (Branch 1, 21 Dec; brought up to Build 79 on 22 Dec).

    The robots run one after another on the build Mac, in one app installation, so a setting one robot changes is
    still changed when the next one starts. Main's runs 307, 310 and 332 showed what that did: the menus robot left
    Clip > Convert to MIDI > Mute Source When Converting to MIDI on, the MIDI robot's first Convert Melody to MIDI
    muted its phrase, and Consolidate rendered the muted pieces as silence.

    Build 79 fixed that at the robot's end: the menus and the chaos robot put back, as they finish, the settings they
    changed (Robot.inc, putSettingsBack). A robot that does not reach its end cannot: one the watchdog kills when it
    hangs, or one that crashes. This is for those runs.

    With TONKORI_ROBOT_SETTINGS set to a file (the build Mac's robots step sets it), the first robot writes the app's
    own settings there (the keys that start with "tk", the fade presets and the count-in) and every later robot puts them back
    before it starts: changed values get their first value back, settings made since go, settings removed since come
    back. The engine's own settings (its plug-in list among them) are left alone. Without the variable nothing
    changes. */

namespace tonkori::testing::settings
{
    /** The app's own settings: the robots' to put back. One definition, for this and for Robot.inc's putSettingsBack. */
    /** (countInMode is the engine's own key for Record > Count-In: left on by the menus robot, it had the transport robot's short
        take end inside the bar counted in, so there was no take to find. Main's run 479 and the two after it.) */
    inline bool isAppSetting (const juce::String& key)     { return key.startsWith ("tk") || key == "fadePresets" || key == "countInMode"; }

    /** The app's own settings, as an XML element. */
    inline std::unique_ptr<juce::XmlElement> snapshot (juce::PropertySet& props)
    {
        auto xml = std::make_unique<juce::XmlElement> ("TONKORI_ROBOT_SETTINGS");
        const auto& all = props.getAllProperties();                // (JUCE gives it only from a non-const set)
        for (int i = 0; i < all.size(); ++i)
        {
            const auto key = all.getAllKeys()[i];
            if (! isAppSetting (key)) continue;
            auto* v = xml->createNewChildElement ("VALUE");
            v->setAttribute ("name", key);
            v->setAttribute ("val", all.getAllValues()[i]);
        }
        return xml;
    }

    /** Puts the app's own settings back as the snapshot has them; returns the names of those it changed. */
    inline juce::StringArray restore (juce::PropertySet& props, const juce::XmlElement& snap)
    {
        juce::StringPairArray want;
        for (auto* v : snap.getChildWithTagNameIterator ("VALUE"))
            want.set (v->getStringAttribute ("name"), v->getStringAttribute ("val"));

        juce::StringArray changed;
        const auto now = props.getAllProperties();                 // a copy: the loops below change the set
        for (auto& key : now.getAllKeys())
            if (isAppSetting (key) && ! want.containsKey (key))
            {
                props.removeValue (key);
                changed.add (key);
            }
        for (auto& key : want.getAllKeys())
            if (! now.containsKey (key) || now[key] != want[key])
            {
                props.setValue (key, want[key]);
                changed.add (key);
            }
        changed.sort (true);
        return changed;
    }

    /** The first robot writes the file; a later one puts the settings back from it. Returns what it did, for the
        report (empty when TONKORI_ROBOT_SETTINGS is not set). */
    inline juce::String isolate (juce::PropertiesFile& props)
    {
        const auto path = juce::SystemStats::getEnvironmentVariable ("TONKORI_ROBOT_SETTINGS", {});
        if (path.isEmpty() || ! juce::File::isAbsolutePath (path)) return {};
        const juce::File file (path);
        if (auto saved = juce::XmlDocument::parse (file))
        {
            const auto changed = restore (props, *saved);
            props.saveIfNeeded();
            return changed.isEmpty() ? juce::String ("the settings are as the first robot found them")
                                     : "the settings put back as the first robot found them (" + juce::String (changed.size()) + "): "
                                       + changed.joinIntoString (", ");
        }
        if (! snapshot (props)->writeTo (file)) return "the settings could not be written to " + path;
        return "the settings as this, the first robot, found them: kept in " + file.getFileName();
    }
}
