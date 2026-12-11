// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 1 (Build 53): the scene model and the speaker layouts.
// Written before the scene and layout code, as docs/DESIGN-IMMERSIVE.md section 4 lists them.

#include "../src/immersive/Layouts.h"
#include "../src/immersive/Scene.h"

namespace immersivescenetest
{
    namespace im = tonkori::immersive;

    // BS.2051's tables, as EAR's 2051_layouts.yaml carries them: label, azimuth, elevation, LFE
    struct Ref { const char* label; double az, el; bool lfe; };

    inline juce::String compare (const im::Layout& l, const std::vector<Ref>& ref)
    {
        if (l.speakers.size() != ref.size()) return l.name + ": " + juce::String ((int) l.speakers.size()) + " speakers, BS.2051 has " + juce::String ((int) ref.size());
        for (size_t i = 0; i < ref.size(); ++i)
        {
            const auto& s = l.speakers[i];
            if (s.label != ref[i].label || std::abs (s.azimuth - ref[i].az) > 1e-9 || std::abs (s.elevation - ref[i].el) > 1e-9 || s.lfe != ref[i].lfe)
                return l.name + ": speaker " + juce::String ((int) i + 1) + " is " + s.label + " (" + juce::String (s.azimuth) + ", " + juce::String (s.elevation)
                       + "), BS.2051 has " + ref[i].label + " (" + juce::String (ref[i].az) + ", " + juce::String (ref[i].el) + ")";
        }
        return {};
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // the eight presets, and three of them against BS.2051's table speaker by speaker
        const auto& presets = im::presets();
        juce::StringArray names;
        for (auto& p : presets) names.add (p.name + " " + juce::String (p.channels()));
        check (names.joinIntoString (", ") == "2.0 2, 5.1 6, 7.1 8, 5.1.4 10, 7.1.4 12, 9.1.4 14, 9.1.6 16, 22.2 24",
               "Immersive layouts: the eight presets and their channel counts (" + names.joinIntoString (", ") + ")");
        const auto byName = [&] (const juce::String& n) -> const im::Layout& { for (auto& p : presets) if (p.name == n) return p; return presets.front(); };
        const std::vector<Ref> b51 { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                     { "M+110", 110, 0, false }, { "M-110", -110, 0, false } };
        const std::vector<Ref> j714 { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+135", 135, 30, false }, { "U-135", -135, 30, false } };
        const std::vector<Ref> h222 { { "M+060", 60, 0, false }, { "M-060", -60, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+135", 135, 0, false }, { "M-135", -135, 0, false }, { "M+030", 30, 0, false }, { "M-030", -30, 0, false },
                                      { "M+180", 180, 0, false }, { "LFE2", -45, -30, true }, { "M+090", 90, 0, false }, { "M-090", -90, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+000", 0, 30, false }, { "T+000", 0, 90, false },
                                      { "U+135", 135, 30, false }, { "U-135", -135, 30, false }, { "U+090", 90, 30, false }, { "U-090", -90, 30, false },
                                      { "U+180", 180, 30, false }, { "B+000", 0, -30, false }, { "B+045", 45, -30, false }, { "B-045", -45, -30, false } };
        juce::String why = compare (byName ("5.1"), b51);
        if (why.isEmpty()) why = compare (byName ("7.1.4"), j714);
        if (why.isEmpty()) why = compare (byName ("22.2"), h222);
        int lfe = 0;
        for (auto& s : byName ("22.2").speakers) lfe += s.lfe ? 1 : 0;
        check (why.isEmpty() && lfe == 2, "Immersive layouts: 5.1, 7.1.4 and 22.2 (24 channels, two LFE) match BS.2051 speaker by speaker" + (why.isEmpty() ? juce::String() : ": " + why));
        check (byName ("9.1.6").bs2051.isEmpty() && byName ("7.1.4").bs2051 == "4+7+0" && byName ("22.2").bs2051 == "9+10+3",
               "Immersive layouts: each preset names its BS.2051 system; 9.1.6 (Tonkori's own) names none");

        // a custom layout: any count, any positions, with trim, delay and mute per speaker, through the session and back
        im::Layout custom;
        custom.id = "custom-test"; custom.name = "Room A";
        for (int i = 0; i < 5; ++i)
        {
            im::Speaker s;
            s.label = "S" + juce::String (i + 1); s.azimuth = -60.0 + 30.0 * i; s.elevation = i == 4 ? 45.0 : 0.0;
            s.trimDb = -0.5f * (float) i; s.delayMs = 0.25 * i; s.muted = i == 2;
            custom.speakers.push_back (s);
        }
        check (im::Layout::fromState (custom.toState()) == custom, "Immersive layouts: a custom layout of 5 speakers, with trim, delay and mute, survives its saved form");

        // a scene of 2 beds and 16 objects saves, reopens and compares equal
        const auto folder = dir.getChildFile ("immersive-scene");
        folder.deleteRecursively(); folder.createDirectory();
        const auto file = folder.getChildFile ("Scene.tracktionedit");
        juce::ValueTree before;
        {
            auto edit = te::createEmptyEdit (engine, file);
            edit->ensureNumberOfAudioTracks (18);
            auto tracks = te::getAudioTracks (*edit);
            auto& um = edit->getUndoManager();
            im::scene::setOutputLayout (*edit, byName ("7.1.4"), nullptr);
            im::scene::addBed (*edit, tracks[0]->itemID, "7.1.4", nullptr);
            im::scene::addBed (*edit, tracks[1]->itemID, "5.1", nullptr);
            for (int i = 0; i < 16; ++i)
            {
                im::ObjectMeta m;
                m.position.cartesian = (i % 2) == 0;
                m.position.x = -1.0 + i / 8.0; m.position.y = 0.5; m.position.z = 0.1 * (i % 4);
                m.position.azimuth = -170.0 + 21.0 * i; m.position.elevation = 5.0 * (i % 7); m.position.distance = 1.0;
                m.gain = 0.5 + i / 32.0; m.width = i; m.height = i * 0.5; m.depth = 0.1 * i;
                m.divergence = (i % 3) * 0.25; m.divergenceRange = 30.0;
                if (i == 5) m.zones.push_back ({ true, -1.0, -0.5, -1.0, 1.0, -1.0, 1.0 });
                im::scene::addObject (*edit, tracks[2 + i]->itemID, m, nullptr);
            }
            juce::ignoreUnused (um);
            before = im::scene::get (*edit).createCopy();
            te::EditFileOperations (*edit).save (true, true, false);
        }
        {
            auto edit = te::loadEditFromFile (engine, file, te::Edit::forEditing);
            auto after = im::scene::get (*edit);
            const bool equal = after.isValid() && after.isEquivalentTo (before);
            check (equal && im::scene::objects (*edit).size() == 16 && im::scene::beds (*edit).size() == 2 && (int) after[im::schemaProp] == im::schemaVersion,
                   "Immersive scene: 2 beds and 16 objects save, reopen and compare equal, at scene schema " + juce::String (im::schemaVersion));

            // undo restores each edit: a position, the output layout, an object added, a bed removed
            auto& um = edit->getUndoManager();
            const auto tracks = te::getAudioTracks (*edit);
            auto m = im::scene::objectMeta (*edit, tracks[2]->itemID);
            const auto snapshot = im::scene::get (*edit).createCopy();
            um.beginNewTransaction ("move");
            auto moved = m; moved.position.x = 0.75;
            im::scene::setObjectMeta (*edit, tracks[2]->itemID, moved, &um);
            um.beginNewTransaction ("layout");
            im::scene::setOutputLayout (*edit, byName ("22.2"), &um);
            um.beginNewTransaction ("remove bed");
            im::scene::remove (*edit, tracks[1]->itemID, &um);
            const bool changed = ! im::scene::get (*edit).isEquivalentTo (snapshot) && im::scene::beds (*edit).size() == 1
                                 && im::scene::outputLayout (*edit).name == "22.2" && std::abs (im::scene::objectMeta (*edit, tracks[2]->itemID).position.x - 0.75) < 1e-12;
            um.undo(); um.undo(); um.undo();
            check (changed && im::scene::get (*edit).isEquivalentTo (snapshot),
                   "Immersive scene: a position, the output layout and a removed bed each change the scene, and three Undos restore it exactly");

            // what a build that cannot play the scene says (Build 52's reader)
            const auto said = im::scene::unreadableMessage (*edit, im::schemaVersion - 1);
            check (said.contains ("Tonkori Immersive") && said.contains ("schema " + juce::String (im::schemaVersion)) && im::scene::unreadableMessage (*edit, im::schemaVersion).isEmpty(),
                   "Immersive scene: a build that knows an older schema says what it cannot play (\"" + said + "\"); this build says nothing");
        }

        // the edges: positions out of range clamp, NaN keeps the last valid one
        im::Position p;
        p.cartesian = true; p.x = 3.0; p.y = -7.0; p.z = std::numeric_limits<double>::quiet_NaN();
        const auto c = im::clamped (p, im::Position());
        check (c.x == 1.0 && c.y == -1.0 && c.z == 0.0 && std::isfinite (c.z), "Immersive scene: a position beyond the range clamps, and NaN keeps the last valid value");
    }
}
