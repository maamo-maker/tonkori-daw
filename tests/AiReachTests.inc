// Included by EngineSelfTest.cpp: group 210 (Branch 1, item 9, Phase 2: reach; docs/PLAN-CLAUDE-IN-DAW.md, section 3).
// Written before the tools. Each new tool: its schema, its result on a session made here, its plan line, and its Undo.
//   - reads: track_detail, routing, automation, find_presets, measure_track
//   - changes: apply_preset, draw_automation, set_fade, set_output, freeze_track, set_tempo, move_marker
//   - removes (always asked): clear_automation
//   - session_overview stays short above 32 tracks; the default model is Claude Opus 5.5 (the owner, 14 Dec)

#include "ai/AiCore.h"
#include "ai/AiDawTools.h"
#include "engine/MixAnalysis.h"
#include "model/Automation.h"
#include "model/FadeSpec.h"

namespace aireach
{
    namespace ai = tonkori::ai;

    inline juce::File tone (const juce::File& f, double hz, float amplitude, double seconds)
    {
        const double rate = 48000.0;
        juce::AudioBuffer<float> b (1, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, amplitude * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate));
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), rate, 1, 24, {}, 0));
        if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    /** The number in a read-out ("-6.0 dB", "+0.0 dB"). */
    inline double number (const juce::String& shown) { return shown.retainCharacters ("0123456789.-").getDoubleValue(); }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("ai-reach.tki"));
        edit->ensureNumberOfAudioTracks (2);
        auto tracks = te::getAudioTracks (*edit);
        tracks[0]->setName ("Vox"); tracks[1]->setName ("Synth");
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);          // so the clips' files resolve beside it (else nothing renders)
        tracks[0]->insertWaveClip ("Take", tone (dir.getChildFile ("ai-reach-vox.wav"), 440.0, 0.25f, 8.0), { { te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, {} }, false);
        tracks[1]->insertWaveClip ("Loud", tone (dir.getChildFile ("ai-reach-synth.wav"), 220.0, 0.9f, 8.0), { { te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, {} }, false);
        tonkori::routing::createBus (*edit, "Plate");
        edit->getUndoManager().clearUndoHistory();

        auto tools = ai::dawTools ([&] { return edit.get(); });
        const ai::Tool* found = nullptr;
        auto tool = [&] (const char* name) -> const ai::Tool* { for (auto& t : tools) if (t.name == name) return &t; return nullptr; };
        auto call = [&] (const char* name, const juce::String& json, juce::String& error) -> juce::var
        {
            error.clear();
            if (auto* t = tool (name)) return t->run (juce::JSON::parse (json), error);
            error = "no such tool";
            return {};
        };
        auto plan = [&] (const char* name, const juce::String& json) { if (auto* t = tool (name)) return t->describe (juce::JSON::parse (json)); return juce::String(); };
        auto undo = [&] { edit->getUndoManager().undo(); };
        juce::String e;
        juce::ignoreUnused (found);

        // the tools are there, each of the right kind, each with an object schema
        {
            using K = ai::Tool::Kind;
            const std::vector<std::pair<const char*, K>> wanted { { "track_detail", K::reads }, { "routing", K::reads }, { "automation", K::reads }, { "find_presets", K::reads },
                                                                  { "measure_track", K::reads }, { "apply_preset", K::changes }, { "draw_automation", K::changes },
                                                                  { "set_fade", K::changes }, { "set_output", K::changes }, { "freeze_track", K::changes },
                                                                  { "set_tempo", K::changes }, { "move_marker", K::changes }, { "clear_automation", K::removes } };
            juce::StringArray missing;
            for (auto& [name, kind] : wanted)
            {
                auto* t = tool (name);
                if (t == nullptr || t->kind != kind || t->inputSchema["type"].toString() != "object" || t->description.length() < 40) missing.add (name);
            }
            check (missing.isEmpty(), "Claude's reach: the 13 new tools are there, each of its kind (reads, changes, removes) with a schema and a description"
                                      + (missing.isEmpty() ? juce::String() : " (missing or wrong: " + missing.joinIntoString (", ") + ")"));
        }

        // track_detail: one track, all of it
        {
            call ("add_insert", "{\"track\":1,\"processor\":\"Compressor\"}", e);
            call ("set_send", "{\"track\":1,\"bus\":\"Plate\",\"level_db\":-10}", e);
            edit->getUndoManager().clearUndoHistory();
            auto d = call ("track_detail", "{\"track\":1}", e);
            const bool ok = e.isEmpty() && d["name"].toString() == "Vox" && d["output"].toString() == "Master" && d["inserts"].size() == 1
                            && d["inserts"][0]["name"].toString() == "Compressor" && (int) d["inserts"][0]["slot"] == 1 && d["sends"].size() == 1
                            && d["sends"][0]["bus"].toString() == "Plate" && std::abs ((double) d["sends"][0]["level_db"] + 10.0) < 0.1
                            && d["clips"].size() == 1 && d["clips"][0]["name"].toString() == "Take" && d["automated"].size() == 0 && ! (bool) d["is_bus"];
            call ("track_detail", "{\"track\":9}", e);
            check (ok && e.contains ("no track 9"), "Claude's reach: track_detail gives one track whole (output, inserts, sends, clips, automation); a track that isn't there is answered in words");
        }

        // routing and set_output: one Undo puts the output back
        {
            auto r = call ("routing", "{}", e);
            bool listed = e.isEmpty() && r["tracks"].size() == 3;
            if (listed) listed = r["tracks"][0]["output"].toString() == "Master" && (bool) r["tracks"][2]["is_bus"] && r["tracks"][0]["sends"].size() == 1;
            juce::StringArray choices;
            if (auto* a = r["destinations"].getArray()) for (auto& d : *a) choices.add (d.toString());
            listed = listed && choices.contains ("Master") && choices.contains ("Plate");
            auto s = call ("set_output", "{\"track\":2,\"to\":\"plate\"}", e);
            const bool moved = e.isEmpty() && s["output"].toString() == "Plate" && tonkori::routing::currentDestination (*tracks[1]) == "Plate"
                               && plan ("set_output", "{\"track\":2,\"to\":\"Plate\"}") == "Synth: output to Plate";
            undo();
            const bool back = tonkori::routing::currentDestination (*tracks[1]) == "Master";
            call ("set_output", "{\"track\":2,\"to\":\"Nowhere\"}", e);
            check (listed && moved && back && e.contains ("Master") && e.contains ("Plate"),
                   "Claude's reach: routing lists each track's output and sends and where an output can go; set_output sends Synth to Plate and one Undo brings it back ("
                   + tonkori::routing::currentDestination (*tracks[1]) + "); an output that isn't there is answered with those that are");
        }

        // find_presets and apply_preset: the preset's every setting, one Undo
        {
            auto all = call ("find_presets", "{}", e);
            const bool overview = e.isEmpty() && all["categories"].size() > 3 && all["processors"].size() > 10;
            auto r = call ("find_presets", "{\"processor\":\"Compressor\"}", e);
            bool sameProcessor = e.isEmpty() && r["results"].size() > 0 && (int) r["matches"] >= r["results"].size();
            if (auto* a = r["results"].getArray())
                for (auto& p : *a) sameProcessor = sameProcessor && p["processor"].toString() == "Compressor" && p["preset"].toString().isNotEmpty() && p["description"].toString().isNotEmpty();
            auto q = call ("find_presets", "{\"query\":\"vocal\"}", e);
            bool wordFound = e.isEmpty() && q["results"].size() > 0;
            if (auto* a = q["results"].getArray())
                for (auto& p : *a)
                    wordFound = wordFound && (p["preset"].toString() + " " + p["description"].toString() + " " + p["basis"].toString() + " " + p["category"].toString() + " " + p["tags"].toString()).containsIgnoreCase ("vocal");
            auto none = call ("find_presets", "{\"query\":\"zzqx unheard-of\"}", e);
            check (overview && sameProcessor && wordFound && e.isEmpty() && (int) none["matches"] == 0,
                   "Claude's reach: find_presets lists the categories and processors, finds a processor's presets and those whose words match, and says when none match");

            auto* plug = ai::daw::inserts (tracks[0]->pluginList).getFirst();
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug);
            auto* proc = ext != nullptr ? dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
            auto matches = [&] (const tonkori::fx::Preset& pr) -> int
            {
                int wrong = 0;
                if (proc == nullptr) return -1;
                for (auto* p : proc->getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp != nullptr && rp->getParameterID() != "bypass")
                    {
                        auto it = pr.values.find (rp->getParameterID());
                        const float want = it != pr.values.end() ? rp->convertTo0to1 (it->second) : rp->getDefaultValue();
                        if (std::abs (rp->getValue() - want) > 1.0e-3f) ++wrong;
                    }
                return wrong;
            };
            // the first of them that differs from the settings a new Compressor has
            juce::String name;
            tonkori::fx::Preset preset;
            for (auto& p : tonkori::fx::libraryPresets ("dyn.compressor")) if (name.isEmpty() && matches (p) > 0) { name = p.name; preset = p; }
            const int beforeWrong = matches (preset);
            auto a = call ("apply_preset", "{\"track\":1,\"slot\":1,\"preset\":\"" + name + "\"}", e);
            const int afterWrong = matches (preset);
            const bool applied = e.isEmpty() && a["preset"].toString() == name && afterWrong == 0 && beforeWrong != 0
                                 && plan ("apply_preset", "{\"track\":1,\"slot\":1,\"preset\":\"" + name + "\"}") == "Vox, Compressor: preset \"" + name + "\"";
            undo();
            const int undoneWrong = matches (tonkori::fx::Preset());
            call ("apply_preset", "{\"track\":1,\"slot\":1,\"preset\":\"Not A Preset\"}", e);
            check (applied && undoneWrong == 0 && e.contains ("no preset called Not A Preset") && e.contains (name),
                   "Claude's reach: apply_preset sets every setting of \"" + name + "\" (" + juce::String (beforeWrong) + " differed, " + juce::String (afterWrong)
                   + " after), one Undo puts back the defaults (" + juce::String (undoneWrong) + " differ); a name that isn't there is answered with those that are");
        }

        // draw_automation, automation, clear_automation
        {
            auto d = call ("draw_automation", "{\"track\":1,\"parameter\":\"volume\",\"points\":[{\"time_seconds\":0,\"value\":\"-6\"},{\"time_seconds\":2,\"value\":\"0\"}]}", e);
            auto a = call ("automation", "{\"track\":1,\"parameter\":\"volume\"}", e);
            bool drawn = e.isEmpty() && (int) d["points"] == 2 && a["points"].size() == 2 && a["parameter"].toString() == "Volume";
            if (drawn) drawn = std::abs (number (a["points"][0]["value"].toString()) + 6.0) < 0.2 && std::abs ((double) a["points"][1]["time_seconds"] - 2.0) < 0.001
                               && std::abs (number (a["points"][1]["value"].toString())) < 0.2;
            const auto line = plan ("draw_automation", "{\"track\":1,\"parameter\":\"volume\",\"points\":[{\"time_seconds\":0,\"value\":\"-6\"},{\"time_seconds\":2,\"value\":\"0\"}]}");
            call ("draw_automation", "{\"track\":1,\"parameter\":\"volume\",\"from_seconds\":4,\"to_seconds\":6,\"from_value\":\"-20\",\"to_value\":\"-3\"}", e);
            auto* vol = tonkori::automation::volumeOf (*tracks[0]);
            const auto at5 = vol != nullptr ? vol->valueToString (tonkori::automation::valueAt (*vol, te::TimePosition::fromSeconds (5.0))) : juce::String();
            const int withRamp = vol != nullptr ? vol->getCurve().getNumPoints() : 0;
            undo();
            const int afterUndo = vol != nullptr ? vol->getCurve().getNumPoints() : 0;
            check (drawn && line == "Vox, Volume: 2 points from 0.00 to 2.00 s" && withRamp > 2 && afterUndo == 2 && number (at5) < -3.5 && number (at5) > -19.5,
                   "Claude's reach: draw_automation draws points and a ramp (Volume at 5 s: " + at5 + "), automation reads them back as the fader shows them, one Undo takes the ramp alone ("
                   + juce::String (withRamp) + " points, then " + juce::String (afterUndo) + "); plan: " + line);

            call ("draw_automation", "{\"track\":1,\"slot\":1,\"parameter\":\"Threshold\",\"points\":[{\"time_seconds\":1,\"value\":\"-30\"},{\"time_seconds\":3,\"value\":\"-10\"}]}", e);
            const bool insertDrawn = e.isEmpty();
            auto list = call ("automation", "{\"track\":1}", e);
            juce::StringArray names;
            if (auto* l = list["automated"].getArray()) for (auto& p : *l) names.add (p["parameter"].toString());
            call ("draw_automation", "{\"track\":1,\"parameter\":\"sparkle\",\"points\":[{\"time_seconds\":0,\"value\":\"1\"}]}", e);
            check (insertDrawn && names.contains ("Volume") && names.contains ("Compressor: Threshold") && e.contains ("no parameter called sparkle"),
                   "Claude's reach: an insert's parameter is drawn too, and automation without a parameter lists what is automated (" + names.joinIntoString (", ") + ")");

            auto c = call ("clear_automation", "{\"track\":1,\"parameter\":\"volume\"}", e);
            const bool cleared = e.isEmpty() && (int) c["removed_points"] == 2 && vol != nullptr && vol->getCurve().getNumPoints() == 0
                                 && plan ("clear_automation", "{\"track\":1,\"parameter\":\"volume\"}") == "Vox, Volume: remove its automation";
            undo();
            check (cleared && vol != nullptr && vol->getCurve().getNumPoints() == 2, "Claude's reach: clear_automation removes a curve (it is always asked first) and one Undo brings it back");
        }

        // set_fade: length and shape, one Undo
        {
            auto* clip = dynamic_cast<te::AudioClipBase*> (ai::daw::clipsInOrder (*tracks[0]).getFirst());
            auto f = call ("set_fade", "{\"track\":1,\"clip\":1,\"which\":\"in\",\"length_ms\":500,\"shape\":\"s_curve\"}", e);
            const bool set = e.isEmpty() && clip != nullptr && std::abs (clip->getFadeIn().inSeconds() - 0.5) < 0.001
                             && tonkori::fades::getSpec (*clip, true).shape == tonkori::FadeSpec::Shape::sCurve && f["shape"].toString() == "s_curve"
                             && plan ("set_fade", "{\"track\":1,\"clip\":1,\"which\":\"in\",\"length_ms\":500,\"shape\":\"s_curve\"}") == "\"Take\" on Vox: fade in 500 ms, s_curve";
            undo();
            const bool back = clip != nullptr && clip->getFadeIn().inSeconds() < 0.001 && tonkori::fades::getSpec (*clip, true).shape != tonkori::FadeSpec::Shape::sCurve;
            call ("set_fade", "{\"track\":1,\"clip\":1,\"which\":\"in\",\"shape\":\"wobbly\"}", e);
            check (set && back && e.contains ("equal_power"), "Claude's reach: set_fade gives a clip a 500 ms S-curve fade in, one Undo takes it back; a shape that isn't there is answered with those that are");
        }

        // set_tempo and move_marker
        {
            const double was = edit->tempoSequence.getTempo (0)->getBpm();
            auto t = call ("set_tempo", "{\"bpm\":96}", e);
            const bool set = e.isEmpty() && std::abs (edit->tempoSequence.getTempo (0)->getBpm() - 96.0) < 0.01 && std::abs ((double) t["bpm"] - 96.0) < 0.01
                             && plan ("set_tempo", "{\"bpm\":96}") == "Tempo to 96 BPM";
            undo();
            const bool back = std::abs (edit->tempoSequence.getTempo (0)->getBpm() - was) < 0.01;
            call ("set_tempo", "{\"bpm\":2000}", e);
            check (set && back && e.contains ("20") && e.contains ("300"), "Claude's reach: set_tempo sets 96 BPM and one Undo puts back " + juce::String (was, 1) + "; a tempo out of range is answered with the range");

            call ("add_marker", "{\"time_seconds\":5,\"name\":\"Verse\"}", e);
            edit->getUndoManager().clearUndoHistory();
            auto m = call ("move_marker", "{\"marker\":\"verse\",\"time_seconds\":7.5,\"name\":\"Verse 1\"}", e);
            auto o = call ("session_overview", "{}", e);
            const bool moved = o["markers"].size() == 1 && o["markers"][0]["name"].toString() == "Verse 1" && std::abs ((double) o["markers"][0]["time_seconds"] - 7.5) < 0.01
                               && plan ("move_marker", "{\"marker\":\"1\",\"time_seconds\":7.5}") == "Marker \"Verse 1\" to 7.50 s";
            undo();
            o = call ("session_overview", "{}", e);
            const bool back2 = o["markers"].size() == 1 && o["markers"][0]["name"].toString() == "Verse" && std::abs ((double) o["markers"][0]["time_seconds"] - 5.0) < 0.01;
            call ("move_marker", "{\"marker\":\"Bridge\",\"time_seconds\":1}", e);
            check (moved && back2 && e.contains ("Verse"), "Claude's reach: move_marker moves and renames a marker found by name or number, one Undo puts it back; a marker that isn't there is answered with those that are");
        }

        // measure_track: one track alone, through its own inserts and fader, without the others and without the master's inserts
        {
            auto m = call ("measure_track", "{\"track\":1}", e);
            const auto e1 = e;
            // alone: Vox's 440 Hz tone is in its 500 Hz octave and nothing of Synth's 220 Hz tone in its 250 Hz one; Synth the other way round.
            // (Vox's level is not the file's: its Compressor makes up gain, and its fader has a curve by now.)
            auto band = [] (const juce::var& v, double centre)
            {
                if (auto* a = v["octaves"].getArray()) for (auto& o : *a) if (std::abs ((double) o["centre_hz"] - centre) < 1.0) return (double) o["rms_dbfs"];
                return 0.0;
            };
            const double vox500 = band (m, 500.0), vox250 = band (m, 250.0);
            const bool alone = e1.isEmpty() && vox500 > -40.0 && vox500 - vox250 > 30.0 && m["measured"].toString().contains ("Vox");
            auto loud = call ("measure_track", "{\"track\":2}", e);
            const auto e2 = e;
            const double synth250 = band (loud, 250.0), synth500 = band (loud, 500.0);
            call ("measure_track", "{\"track\":3}", e);
            check (alone && e2.isEmpty() && synth250 - synth500 > 30.0 && e.contains ("bus"),
                   "Claude's reach: measure_track measures each track alone (Vox's 500 Hz octave " + juce::String (vox500, 1) + " dBFS, its 250 Hz " + juce::String (vox250, 1)
                   + "; Synth's 250 Hz " + juce::String (synth250, 1) + ", its 500 Hz " + juce::String (synth500, 1) + "); a bus is answered in words"
                   + (e1.isNotEmpty() || e2.isNotEmpty() ? " [" + e1 + " / " + e2 + "]" : juce::String()));
        }

        // freeze_track: frozen, then not
        {
            auto f = call ("freeze_track", "{\"track\":2,\"frozen\":true}", e);
            const auto e1 = e;
            const bool frozen = e.isEmpty() && tonkori::power::isFrozen (*tracks[1]) && (bool) f["frozen"] && plan ("freeze_track", "{\"track\":2,\"frozen\":true}") == "Freeze Synth";
            call ("freeze_track", "{\"track\":2,\"frozen\":false}", e);
            check (frozen && e.isEmpty() && ! tonkori::power::isFrozen (*tracks[1]) && plan ("freeze_track", "{\"track\":2,\"frozen\":false}") == "Unfreeze Synth",
                   "Claude's reach: freeze_track freezes Synth and unfreezes it" + (e1.isNotEmpty() || e.isNotEmpty() ? " (" + e1 + " / " + e + ")" : juce::String()));
        }

        // session_overview stays short at scale
        {
            auto big = te::createEmptyEdit (engine, dir.getChildFile ("ai-reach-128.tki"));
            big->ensureNumberOfAudioTracks (128);
            auto bigTools = ai::dawTools ([&] { return big.get(); });
            juce::var o;
            for (auto& t : bigTools) if (t.name == "session_overview") o = t.run (juce::var (new juce::DynamicObject()), e);
            const auto text = juce::JSON::toString (o, true);
            const bool shortForm = o["tracks"].size() == 128 && ! o["tracks"][0].hasProperty ("inserts") && o["tracks"][0].hasProperty ("fader_db")
                                   && o["note"].toString().contains ("track_detail") && text.length() < 20000;
            auto small = call ("session_overview", "{}", e);
            check (shortForm && small["tracks"][0].hasProperty ("inserts"),
                   "Claude's reach: above 32 tracks session_overview lists names and levels only (" + juce::String (text.length()) + " characters at 128 tracks) and points to track_detail; a small session keeps the whole view");
        }

        // the default model: Claude Opus 5.5 (the owner, 14 Dec); a choice made before is kept, the old default moves once
        {
            juce::PropertiesFile::Options opt;
            opt.applicationName = "ai-reach-test"; opt.filenameSuffix = "settings"; opt.folderName = dir.getFullPathName();
            juce::PropertiesFile fresh (dir.getChildFile ("ai-reach-fresh.settings"), opt);
            fresh.clear();
            juce::PropertiesFile oldDefault (dir.getChildFile ("ai-reach-old.settings"), opt);
            oldDefault.clear(); oldDefault.setValue ("tkAiModel", "claude-sonnet-5-5");
            juce::PropertiesFile chosen (dir.getChildFile ("ai-reach-chosen.settings"), opt);
            chosen.clear(); chosen.setValue ("tkAiModel", "claude-sonnet-5-5"); chosen.setValue ("tkAiModelChosen", true);
            const auto a = ai::loadSettings (fresh).model, b = ai::loadSettings (oldDefault).model, c = ai::loadSettings (chosen).model;
            auto s = ai::loadSettings (fresh); s.model = "claude-haiku-5-5";
            ai::saveSettings (fresh, s);
            const auto d = ai::loadSettings (fresh).model;
            check (ai::Settings().model == "claude-opus-5-5" && a == "claude-opus-5-5" && b == "claude-opus-5-5" && c == "claude-sonnet-5-5" && d == "claude-haiku-5-5"
                       && juce::String (ai::modelChoices().front().id) == "claude-opus-5-5",
                   "Claude's reach: the default model is Claude Opus 5.5, first in the list; Sonnet kept as the old default moves to Opus once, a model chosen in Settings stays ("
                   + a + ", " + b + ", " + c + ", " + d + ")");
        }
    }
}
