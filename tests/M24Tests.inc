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
                                  && body["model"].toString() == "claude-sonnet-5-5" && (int) body["max_tokens"] > 0 && body["system"].toString().length() > 100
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
}
