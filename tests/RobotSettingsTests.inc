// Self-test group 168: each robot starts from the settings the first robot found (src/testing/RobotSettings.h).
// Branch 1, 21 Dec: run 330's MIDI robot began with Mute Source When Converting to MIDI left on by an earlier robot,
// so its phrase was muted and Consolidate rendered it silent. Build 79 has the robots that change settings put them
// back as they finish; a robot the watchdog kills cannot. The robots step puts the app's own settings ("tk" keys and
// the fade presets) back before each robot; this group checks what that does and what it leaves alone.

#include "testing/RobotSettings.h"
#include <cstdlib>

namespace robotsettingstest
{
    inline void tests (const juce::File& dir)
    {
        namespace rs = tonkori::testing::settings;

        juce::PropertySet p;
        p.setValue ("tkMidiMuteSource", false);
        p.setValue ("tkNewSessionFrom", "Empty session");
        p.setValue ("tkGone", 3);
        p.setValue ("fadePresets", "<FADES/>");                         // the app's too, under the engine's kind of name
        p.setValue ("knownPluginList", "<KNOWNPLUGINS/>");              // the engine's: never the robots' to put back
        const auto snap = rs::snapshot (p);
        check (snap->getNumChildElements() == 4 && snap->getChildByAttribute ("name", "knownPluginList") == nullptr
                   && snap->getChildByAttribute ("name", "fadePresets") != nullptr,
               "The first robot keeps the app's own settings (4, the fade presets among them), and not the engine's: " + juce::String (snap->getNumChildElements()));

        // what an earlier robot does to them
        p.setValue ("tkMidiMuteSource", true);                          // the menus robot runs each command three times
        p.setValue ("tkMadeLater", "x");
        p.removeValue ("tkGone");
        p.setValue ("fadePresets", "<FADES><FADE/></FADES>");
        p.setValue ("knownPluginList", "<KNOWNPLUGINS><PLUGIN/></KNOWNPLUGINS>");
        const auto changed = rs::restore (p, *snap);
        check (! p.getBoolValue ("tkMidiMuteSource", true) && ! p.containsKey ("tkMadeLater") && p.getIntValue ("tkGone") == 3
                   && p.getValue ("tkNewSessionFrom") == "Empty session" && p.getValue ("fadePresets") == "<FADES/>",
               "Put back: a changed setting has its first value, one made since goes, one removed comes back, one unchanged stays");
        check (p.getValue ("knownPluginList") == "<KNOWNPLUGINS><PLUGIN/></KNOWNPLUGINS>",
               "The engine's settings (its plug-in list) are left as they are");
        check (changed == juce::StringArray { "fadePresets", "tkGone", "tkMadeLater", "tkMidiMuteSource" },
               "Those four are named, for the report: " + changed.joinIntoString (", "));
        check (rs::restore (p, *snap).isEmpty(), "Put back again, nothing changes");

        // as the robots step uses it: TONKORI_ROBOT_SETTINGS names the file; the first robot writes it, the next puts back
        const auto file = dir.getChildFile ("robot-settings-168.xml");
        file.deleteFile();
        const auto propsFile = dir.getChildFile ("robot-props-168.settings");
        propsFile.deleteFile();
        const auto before = juce::SystemStats::getEnvironmentVariable ("TONKORI_ROBOT_SETTINGS", {});
        {
            juce::PropertiesFile::Options o;
            juce::PropertiesFile props (propsFile, o);
            ::unsetenv ("TONKORI_ROBOT_SETTINGS");
            const auto off = rs::isolate (props);
            ::setenv ("TONKORI_ROBOT_SETTINGS", file.getFullPathName().toRawUTF8(), 1);
            props.setValue ("tkMidiMuteSource", false);
            const auto first = rs::isolate (props);
            props.setValue ("tkMidiMuteSource", true);
            const auto second = rs::isolate (props);
            check (off.isEmpty() && file.existsAsFile() && first.contains ("the first robot") && ! props.getBoolValue ("tkMidiMuteSource", true)
                       && second.contains ("tkMidiMuteSource"),
                   "Without the variable nothing happens; with it the first robot writes the file and the next puts Mute Source back off (\""
                   + second + "\")");
        }
        if (before.isNotEmpty()) ::setenv ("TONKORI_ROBOT_SETTINGS", before.toRawUTF8(), 1);
        else ::unsetenv ("TONKORI_ROBOT_SETTINGS");
        file.deleteFile();
        propsFile.deleteFile();
    }
}
