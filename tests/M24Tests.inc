// Included by EngineSelfTest.cpp. Build 41: AI in the DAW, the core, against a scripted Claude.
//   - Off and Local never make a request
//   - the request: endpoint, headers, body; the key is in the Authorization header and nowhere else
//   - the tool exchange follows the documented shape (assistant content back unchanged, then
//     a user message holding only tool results)
//   - Advise is given no tool that changes, and refuses one if asked anyway
//   - Act: a plan first; a declined plan runs nothing; removals ask even when asking is waived
//   - turning the mode down mid-exchange stops it there
//   - errors (401, no network, unreadable answer, unknown tool, too many steps) leave no half-told story

#include "ai/AiCore.h"
#include "ai/AiDawTools.h"
#include "engine/MixAnalysis.h"

namespace aitest
{
    namespace ai = tonkori::ai;

    inline ai::Response answer (const juce::String& contentJson, const char* stop)
    {
        return { 200, "{\"id\":\"msg_1\",\"type\":\"message\",\"role\":\"assistant\",\"model\":\"m\",\"content\":" + contentJson
                          + ",\"stop_reason\":\"" + stop + "\",\"usage\":{\"input_tokens\":10,\"output_tokens\":5}}", {} };
    }
    inline ai::Response words (const juce::String& text) { return answer ("[{\"type\":\"text\",\"text\":\"" + text + "\"}]", "end_turn"); }
    inline ai::Response use (const char* tool, const char* id = "toolu_1", const char* input = "{\"what\":\"tracks\"}")
    {
        return answer (juce::String ("[{\"type\":\"text\",\"text\":\"Let me look.\"},{\"type\":\"tool_use\",\"id\":\"") + id + "\",\"name\":\"" + tool + "\",\"input\":" + input + "}]", "tool_use");
    }

    struct Rig
    {
        ai::Settings settings;
        std::vector<ai::Request> sent;
        std::vector<ai::Response> script;
        juce::StringArray said, log, ran, plans;
        bool approveAnswer = true;
        int approvals = 0;
        juce::String key { "sk-test-KEY-123" };
        std::function<void (int)> afterRequest;

        std::vector<ai::Tool> tools()
        {
            auto make = [this] (const char* name, ai::Tool::Kind kind)
            {
                ai::Tool t;
                t.name = name; t.description = juce::String ("Test tool ") + name; t.kind = kind;
                t.inputSchema = ai::schema ({ { "what", "string", "What to act on", true } });
                t.run = [this, name] (const juce::var& in, juce::String&) { ran.add (juce::String (name) + ":" + in["what"].toString()); return ai::object ({ { "tracks", 3 } }); };
                t.describe = [name] (const juce::var& in) { return juce::String (name) + " " + in["what"].toString(); };
                return t;
            };
            return { make ("read_thing", ai::Tool::Kind::reads), make ("set_thing", ai::Tool::Kind::changes), make ("remove_thing", ai::Tool::Kind::removes) };
        }

        std::unique_ptr<ai::Conversation> make()
        {
            ai::Conversation::Host h;
            h.settings = [this] { return settings; };
            h.apiKey = [this] { return key; };
            h.runTool = [] (const ai::Tool& t, const juce::var& in, juce::String& e) { return t.run (in, e); };
            h.approve = [this] (const juce::StringArray& p) { ++approvals; plans.addArray (p); return approveAnswer; };
            h.say = [this] (const juce::String& who, const juce::String& text) { said.add (who + ": " + text); };
            h.log = [this] (const juce::String& line) { log.add (line); };
            h.cancelled = [] { return false; };
            auto transport = [this] (const ai::Request& rq, const std::function<bool()>&)
            {
                sent.push_back (rq);
                const int i = (int) sent.size() - 1;
                auto rs = i < (int) script.size() ? script[(size_t) i] : script.back();
                if (afterRequest) afterRequest (i);
                return rs;
            };
            return std::make_unique<ai::Conversation> (tools(), transport, h);
        }
    };

    inline juce::String lastResult (const Rig& r)
    {
        const auto body = juce::JSON::parse (r.sent.back().body);
        const auto* m = body["messages"].getArray();
        return m != nullptr && m->size() > 0 ? m->getLast()["content"][0]["content"].toString() : juce::String();
    }

    inline void tests (const juce::File& dir)
    {
        // Off and Local: nothing goes out
        {
            bool ok = true; juce::String why;
            for (auto mode : { ai::Mode::off, ai::Mode::local })
            {
                Rig r; r.settings.mode = mode; r.script = { words ("hello") };
                auto c = r.make();
                why = c->ask ("How many tracks?");
                ok = ok && why.contains (ai::modeName (mode)) && r.sent.empty() && c->requestsMade() == 0 && c->numMessages() == 0;
            }
            check (ok, "AI: in Off and in Local no request is made and nothing is kept (\"" + why + "\")");
        }

        // the request, and where the key is
        {
            Rig r; r.settings.mode = ai::Mode::advise; r.script = { words ("Three tracks.") };
            auto c = r.make();
            const auto why = c->ask ("How many tracks?");
            const auto& rq = r.sent.front();
            const auto body = juce::JSON::parse (rq.body);
            const auto* tools = body["tools"].getArray();
            const bool request = rq.url == "https://api.anthropic.com/v1/messages" && rq.headers["Authorization"] == "Bearer sk-test-KEY-123"
                                  && rq.headers["anthropic-version"] == "2026-10-21" && rq.headers["Content-Type"] == "application/json"
                                  && body["model"].toString() == "claude-sonnet-5-5" && (int) body["max_tokens"] > 0 && body["system"][0]["type"].toString() == "text" && body["system"][0]["text"].toString().length() > 100
                                  && body["messages"][0]["role"].toString() == "user" && body["messages"][0]["content"].toString() == "How many tracks?";
            check (why.isEmpty() && request && r.said.contains ("Claude: Three tracks."), "AI: the request goes to the documented endpoint with the documented headers and body, and the answer is shown");
            bool leaked = rq.body.contains ("sk-test");
            for (auto& l : r.log) leaked = leaked || l.contains ("sk-test");
            check (! leaked && ! r.log.isEmpty(), "AI: the key is in the Authorization header only: not in the body, not in the log of what was sent");
            check (tools != nullptr && tools->size() == 1 && (*tools)[0]["name"].toString() == "read_thing" && (*tools)[0]["input_schema"]["type"].toString() == "object",
                   "AI: Advise is given only the tools that read (1 of 3)");
        }

        // the tool exchange
        {
            Rig r; r.settings.mode = ai::Mode::advise; r.script = { use ("read_thing"), words ("Three.") };
            auto c = r.make();
            const auto why = c->ask ("How many tracks?");
            const auto second = juce::JSON::parse (r.sent.back().body);
            const auto* m = second["messages"].getArray();
            const auto first = juce::JSON::parse (r.script[0].body);
            const bool shape = m != nullptr && m->size() == 3 && (*m)[1]["role"].toString() == "assistant"
                                && juce::JSON::toString ((*m)[1]["content"], true) == juce::JSON::toString (first["content"], true)
                                && (*m)[2]["role"].toString() == "user" && (*m)[2]["content"].size() == 1
                                && (*m)[2]["content"][0]["type"].toString() == "tool_result" && (*m)[2]["content"][0]["tool_use_id"].toString() == "toolu_1"
                                && (*m)[2]["content"][0]["content"].toString().contains ("3");
            check (why.isEmpty() && r.sent.size() == 2 && r.ran.joinIntoString (",") == "read_thing:tracks" && shape,
                   "AI: a tool call runs the tool; Claude's content goes back unchanged, followed by a message holding only the tool's result");
        }

        // Advise refuses a change even if asked for one
        {
            Rig r; r.settings.mode = ai::Mode::advise; r.script = { use ("set_thing"), words ("ok") };
            auto c = r.make(); c->ask ("Turn it up");
            check (r.ran.isEmpty() && r.approvals == 0 && lastResult (r).contains ("nothing may be changed"), "AI: in Advise a change is refused even if Claude asks for one (\"" + lastResult (r) + "\")");
        }

        // Act: plan, approval, refusal
        {
            Rig yes; yes.settings.mode = ai::Mode::act; yes.script = { use ("set_thing"), words ("done") };
            yes.make()->ask ("Turn it up");
            Rig no; no.settings.mode = ai::Mode::act; no.approveAnswer = false; no.script = { use ("set_thing"), words ("ok") };
            no.make()->ask ("Turn it up");
            check (yes.ran.joinIntoString (",") == "set_thing:tracks" && yes.plans.joinIntoString (",") == "set_thing tracks" && yes.said.contains ("Done: set_thing tracks")
                       && no.ran.isEmpty() && no.approvals == 1 && lastResult (no).contains ("declined"),
                   "AI: in Act a change is shown as a plan first; approved, it runs; declined, nothing runs and Claude is told");

            Rig waived; waived.settings.mode = ai::Mode::act; waived.settings.askBeforeChanges = false; waived.script = { use ("set_thing"), use ("remove_thing", "toolu_2"), words ("done") };
            waived.make()->ask ("Tidy up");
            check (waived.ran.joinIntoString (",") == "set_thing:tracks,remove_thing:tracks" && waived.approvals == 1 && waived.plans.joinIntoString (",") == "remove_thing tracks",
                   "AI: with asking waived an ordinary change runs at once, and a removal still asks");
        }

        // the mode turned down in the middle
        {
            Rig r; r.settings.mode = ai::Mode::act; r.script = { use ("set_thing"), words ("done") };
            r.afterRequest = [&r] (int i) { if (i == 0) r.settings.mode = ai::Mode::off; };
            auto c = r.make();
            const auto why = c->ask ("Turn it up");
            check (r.ran.isEmpty() && r.sent.size() == 1 && why.contains ("Off") && c->numMessages() == 0, "AI: switched to Off while Claude was answering: its change does not run and no further request is made");
        }

        // errors
        {
            Rig r; r.settings.mode = ai::Mode::advise;
            r.script = { { 401, "{\"type\":\"error\",\"error\":{\"type\":\"authentication_error\",\"message\":\"invalid key\"}}", {} }, words ("Now it works.") };
            auto c = r.make();
            const auto bad = c->ask ("hello");
            const int kept = c->numMessages();
            const auto good = c->ask ("hello again");
            check (bad.contains ("401") && bad.contains ("API key was not accepted") && bad.contains ("invalid key") && kept == 0 && good.isEmpty() && c->numMessages() == 2,
                   "AI: a refused key is reported in words, and the failed exchange leaves nothing behind (\"" + bad + "\")");

            Rig net; net.settings.mode = ai::Mode::advise; net.script = { { 0, {}, "no connection" } };
            Rig junk; junk.settings.mode = ai::Mode::advise; junk.script = { { 200, "<html>not json</html>", {} } };
            Rig nokey; nokey.settings.mode = ai::Mode::advise; nokey.key = {}; nokey.script = { words ("x") };
            const auto a = net.make()->ask ("hi"), b = junk.make()->ask ("hi"), k = nokey.make()->ask ("hi");
            check (a.contains ("could not be reached") && b.contains ("could not be read") && k.contains ("no API key") && nokey.sent.empty(),
                   "AI: no network, an unreadable answer and a missing key each say so; without a key nothing is sent");

            Rig unknown; unknown.settings.mode = ai::Mode::advise; unknown.script = { use ("format_disk"), words ("ok") };
            const auto u = unknown.make()->ask ("hi");
            Rig loop; loop.settings.mode = ai::Mode::advise; loop.settings.maxSteps = 3; loop.script = { use ("read_thing") };
            const auto l = loop.make()->ask ("hi");
            check (u.isEmpty() && lastResult (unknown).contains ("no tool called format_disk") && l.contains ("3 steps") && loop.sent.size() == 3,
                   "AI: a tool that doesn't exist is answered with an error and the exchange goes on; an exchange that won't end stops after its step limit");
        }

        // settings: Off to begin with; the key is not among them
        {
            juce::PropertiesFile::Options o; o.applicationName = "ai-test"; o.filenameSuffix = "settings";
            auto file = dir.getChildFile ("ai-test.settings"); file.deleteFile();
            {
                juce::PropertiesFile p (file, o);
                const auto fresh = ai::loadSettings (p);
                ai::Settings s; s.mode = ai::Mode::act; s.model = "claude-opus-5-5"; s.askBeforeChanges = false;
                ai::saveSettings (p, s); p.saveIfNeeded();
                const auto back = ai::loadSettings (p);
                check (fresh.mode == ai::Mode::off && fresh.askBeforeChanges && back.mode == ai::Mode::act && back.model == "claude-opus-5-5" && ! back.askBeforeChanges,
                       "AI: the mode is Off until it is chosen; mode, model and the asking rule are remembered");
            }
           #if ! JUCE_MAC
            ai::keys::save ("  sk-held-for-this-run  ");
            const bool held = ai::keys::load() == "sk-held-for-this-run" && ! ai::keys::kept();
            ai::keys::remove();
            check (held && ai::keys::load().isEmpty() && ! file.loadFileAsString().contains ("sk-"), "AI: the key is kept apart from the settings (here, for this run only) and can be removed");
           #endif
        }
    }
    //==============================================================================
    /** The DAW's own tools, run directly on a session. */
    inline void dawTests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("ai.tki"));
        edit->ensureNumberOfAudioTracks (2);
        auto tracks = te::getAudioTracks (*edit);
        tracks[0]->setName ("Lead Vocal"); tracks[1]->setName ("Bass");
        edit->getUndoManager().clearUndoHistory();
        auto tools = ai::dawTools ([&] { return edit.get(); });
        auto call = [&] (const char* name, const juce::String& json, juce::String& error) -> juce::var
        {
            error.clear();
            for (auto& t : tools) if (t.name == name) return t.run (juce::JSON::parse (json), error);
            error = "no such tool";
            return {};
        };
        auto plan = [&] (const char* name, const juce::String& json) { for (auto& t : tools) if (t.name == name) return t.describe (juce::JSON::parse (json)); return juce::String(); };
        juce::String e;

        auto o = call ("session_overview", "{}", e);
        check (e.isEmpty() && o["tracks"].size() == 2 && o["tracks"][0]["name"].toString() == "Lead Vocal" && (int) o["tracks"][1]["number"] == 2
                   && std::abs ((double) o["tracks"][0]["fader_db"]) < 0.01 && (double) o["tempo_bpm"] > 0 && o["master_inserts"].size() == 0,
               "AI tools: the session overview lists the tracks with their names, numbers and faders");

        const auto before = edit->getUndoManager().getNumActionsInCurrentTransaction();
        juce::ignoreUnused (before);
        auto r = call ("set_track", "{\"track\":1,\"fader_db\":-6,\"name\":\"Vox\",\"mute\":true}", e);
        auto* vol = tracks[0]->getVolumePlugin();
        const bool set = e.isEmpty() && tracks[0]->getName() == "Vox" && std::abs (vol->getVolumeDb() + 6.0f) < 0.05f && tracks[0]->isMuted (false)
                          && plan ("set_track", "{\"track\":1,\"fader_db\":-6}") == "Vox: fader to -6.0 dB";
        edit->getUndoManager().undo();
        const bool undone = tracks[0]->getName() == "Lead Vocal" && std::abs (vol->getVolumeDb()) < 0.05f && ! tracks[0]->isMuted (false);
        check (set && undone, "AI tools: set_track renames, moves the fader and mutes; one undo puts all three back (" + tracks[0]->getName() + ", "
                                  + juce::String (vol->getVolumeDb(), 1) + " dB" + (tracks[0]->isMuted (false) ? ", muted" : "") + ")");

        r = call ("add_insert", "{\"track\":1,\"processor\":\"compressor\"}", e);
        const auto chain = tracks[0]->pluginList.getPlugins();
        int compAt = -1, volAt = -1;
        for (int i = 0; i < chain.size(); ++i) { if (chain[i]->getName() == "Compressor") compAt = i; if (dynamic_cast<te::VolumeAndPanPlugin*> (chain[i].get()) != nullptr) volAt = i; }
        const bool added = e.isEmpty() && (int) r["slot"] == 1 && compAt >= 0 && compAt < volAt;
        call ("add_insert", "{\"track\":1,\"processor\":\"Flux Capacitor\"}", e);
        check (added && e.contains ("no processor called Flux Capacitor") && e.contains ("Limiter"), "AI tools: add_insert puts a Compressor before the fader; a name that doesn't exist is answered with the list of those that do");

        auto params = call ("plugin_parameters", "{\"track\":1,\"slot\":1}", e);
        bool hasThreshold = false;
        if (auto* a = params["parameters"].getArray()) for (auto& prm : *a) hasThreshold = hasThreshold || prm["name"].toString() == "Threshold";
        r = call ("set_plugin_parameter", "{\"track\":1,\"slot\":1,\"parameter\":\"threshold\",\"value\":\"-30\"}", e);
        const auto now = r["now"].toString();
        call ("set_plugin_parameter", "{\"track\":1,\"slot\":1,\"parameter\":\"sparkle\",\"value\":\"1\"}", e);
        check (hasThreshold && now.startsWith ("-30") && e.contains ("no parameter called sparkle"), "AI tools: a Compressor's parameters are listed; its threshold set to -30 reads back \"" + now + "\"");

        // both of these undo, too
        auto* comp = ai::daw::inserts (tracks[0]->pluginList).getFirst();
        auto thresholdText = [&] { for (auto* a : comp->getAutomatableParameters()) if (a->getParameterName() == "Threshold") return a->getCurrentValueAsString(); return juce::String(); };
        call ("set_plugin_parameter", "{\"track\":1,\"slot\":1,\"parameter\":\"Threshold\",\"value\":\"-12\"}", e);
        const auto at12 = thresholdText();
        edit->getUndoManager().undo();
        const auto backTo30 = thresholdText();
        call ("bypass_insert", "{\"track\":1,\"slot\":1,\"bypassed\":true}", e);
        const bool wasOff = ! comp->isEnabled();
        edit->getUndoManager().undo();
        check (at12.startsWith ("-12") && backTo30.startsWith ("-30") && wasOff && comp->isEnabled(), "AI tools: a parameter change and a bypass each undo (" + at12 + " back to " + backTo30 + ")");

        r = call ("bypass_insert", "{\"track\":1,\"slot\":1,\"bypassed\":true}", e);
        const bool bypassed = e.isEmpty() && (bool) r["bypassed"];
        r = call ("add_marker", "{\"time_seconds\":12.5,\"name\":\"Chorus\"}", e);
        o = call ("session_overview", "{}", e);
        const bool marked = o["markers"].size() == 1 && o["markers"][0]["name"].toString() == "Chorus" && std::abs ((double) o["markers"][0]["time_seconds"] - 12.5) < 0.01
                             && o["tracks"][0]["inserts"].size() == 1 && (bool) o["tracks"][0]["inserts"][0]["bypassed"];
        r = call ("remove_insert", "{\"track\":1,\"slot\":1}", e);
        const bool removed = e.isEmpty() && r["removed"].toString() == "Compressor" && ai::daw::inserts (tracks[0]->pluginList).isEmpty();
        call ("remove_insert", "{\"track\":7,\"slot\":1}", e);
        check (bypassed && marked && removed && e.contains ("no track 7"), "AI tools: bypass, a marker at 12.5 s, and removing the insert all show in the session; a track that isn't there is answered in words");

        // Undo after an autosave. A save or autosave snapshots every plug-in's settings into the session; the engine wrote that
        // snapshot through the undo history, so it became the newest undo step and the next Undo undid it instead of the last edit.
        {
            call ("add_insert", "{\"track\":2,\"processor\":\"Compressor\"}", e);
            auto* plug = dynamic_cast<te::ExternalPlugin*> (ai::daw::inserts (tracks[1]->pluginList).getFirst());
            auto nudge = [&] (float v) { if (plug != nullptr) if (auto* inst = plug->getAudioPluginInstance()) for (auto* prm : inst->getParameters()) if (prm->getName (32) == "Threshold") prm->setValueNotifyingHost (v); };
            nudge (0.3f);
            edit->flushState();
            edit->getUndoManager().clearUndoHistory();
            nudge (0.6f);                                             // a knob turned since the last snapshot
            edit->getUndoManager().beginNewTransaction ("Rename");
            tracks[1]->setName ("Renamed");
            edit->getUndoManager().beginNewTransaction();             // (the engine closes a transaction a moment after any edit)
            edit->flushState();                                       // what an autosave or a save does
            const auto wouldUndo = edit->getUndoManager().getUndoDescription();
            edit->getUndoManager().undo();
            check (plug != nullptr && wouldUndo == "Rename" && tracks[1]->getName() == "Bass",
                   "Undo after an autosave undoes the last edit, not the autosave's snapshot of the plug-ins (would undo \"" + wouldUndo + "\"; the track is \"" + tracks[1]->getName() + "\")");
            for (auto* p2 : ai::daw::inserts (tracks[1]->pluginList)) p2->deleteFromParent();

            // and a plug-in inserted without an undo step, first snapshotted after an edit: its bus layout is part of the snapshot
            auto proc = tonkori::fx::create ("eq.passive");
            juce::PluginDescription d; proc->fillInPluginDescription (d);
            auto fresh = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            tracks[1]->pluginList.insertPlugin (fresh, 0, nullptr);
            edit->getUndoManager().clearUndoHistory();
            edit->getUndoManager().beginNewTransaction ("Rename");
            tracks[1]->setName ("Renamed again");
            edit->getUndoManager().beginNewTransaction();
            edit->flushState();
            const auto would2 = edit->getUndoManager().getUndoDescription();
            edit->getUndoManager().undo();
            check (would2 == "Rename" && tracks[1]->getName() == "Bass" && fresh->state.hasProperty (te::IDs::layout),
                   "Undo after the first snapshot of a new plug-in undoes the last edit, not the plug-in's bus layout (would undo \"" + would2 + "\")");
            fresh->deleteFromParent();

            // the built-in synth (what a dropped MIDI file gets): its modulation matrix, written at every save, is not an undo step either
            auto synth = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});
            tracks[1]->pluginList.insertPlugin (synth, 0, nullptr);
            edit->getUndoManager().clearUndoHistory();
            edit->getUndoManager().beginNewTransaction ("Rename");
            tracks[1]->setName ("Renamed a third time");
            edit->getUndoManager().beginNewTransaction ("Save");               // every command opens a step named for it, as Save does
            edit->flushState();
            const auto would3 = edit->getUndoManager().getUndoDescription();
            edit->getUndoManager().undo();
            check (would3 == "Rename" && tracks[1]->getName() == "Bass",
                   "Undo after a save with the built-in synth on a track undoes the last edit, not the synth's snapshot (would undo \"" + would3 + "\")");
            synth->deleteFromParent();
        }

        // the mix's figures: a file with known content
        {
            const double rate = 48000.0;
            juce::AudioBuffer<float> b (2, (int) (rate * 8.0));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / rate;
                const float tone = 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t), low = 0.05f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 63.0 * t);
                b.setSample (0, i, tone + low); b.setSample (1, i, tone - low);      // 1 kHz in the middle, 63 Hz out of phase
            }
            auto file = dir.getChildFile ("mix-figures.wav"); file.deleteFile();
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (file), rate, 2, 32, {}, 0));
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            const auto f = tonkori::mix::analyse (file, fm);
            // 1 kHz at 0.1 peak is -23.0 dBFS RMS; 63 Hz at 0.05 is -29.0; correlation = (0.005 - 0.00125) / (0.005 + 0.00125) = 0.6
            check (f.complete && std::abs (f.octaveDb[5] + 23.0) < 0.3 && std::abs (f.octaveDb[1] + 29.0) < 0.3 && f.octaveDb[8] < -80.0
                       && std::abs (f.correlation - 0.6) < 0.01 && std::abs (f.loud.integrated + 20.0) < 0.5 && std::abs (f.seconds - 8.0) < 0.01 && f.crestDb > 3.0 && f.crestDb < 6.5,
                   "Mix figures: a 1 kHz tone and an out-of-phase 63 Hz tone read " + juce::String (f.octaveDb[5], 1) + " and " + juce::String (f.octaveDb[1], 1)
                       + " dBFS in their octaves, correlation " + juce::String (f.correlation, 2) + ", " + juce::String (f.loud.integrated, 1) + " LUFS");
            const auto v = tonkori::mix::toVar (f);
            check (v["octaves"].size() == 10 && std::abs ((double) v["left_right_correlation"] - 0.6) < 0.01 && tonkori::mix::describe (f, "the test file").contains ("63 -6."),
                   "Mix figures: the same figures as numbers for Claude and as words for the Local mode");
        }

        int reads = 0, changes = 0, removes = 0;
        for (auto& t : tools) { reads += t.kind == ai::Tool::Kind::reads; changes += t.kind == ai::Tool::Kind::changes; removes += t.kind == ai::Tool::Kind::removes; }
        std::unique_ptr<te::Edit> none;
        auto closed = ai::dawTools ([&] { return none.get(); });
        closed[0].run ({}, e);
        check (reads == 2 && changes == 5 && removes == 1 && e == "No session is open.", "AI tools: 2 that read, 5 that change, 1 that removes; with no session open each says so");
    }
}
