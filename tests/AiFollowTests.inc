// Included by EngineSelfTest.cpp: group 211 (Branch 1, item 9, Phase 1: answers you can follow and trust;
// docs/PLAN-CLAUDE-IN-DAW.md, section 3, with the owner's US$5 daily cap). Written before the code, against a scripted
// Claude (no network):
//   - streaming: Claude's words arrive as they are written; Stop leaves the history whole; a cut-off stream is an error
//   - waiting when the API says to: 429 and 529 (and an overloaded stream) wait and try again, three times at most
//   - prompt caching: the tools, the system prompt and the conversation so far are marked for the cache
//   - one Undo per plan: an approved plan's changes are one transaction
//   - the cost: each answer's tokens priced at the published rates; the day's spend stops Claude at the cap (US$5)

#include "ai/AiCore.h"

namespace aifollow
{
    namespace ai = tonkori::ai;

    /** An array's item, or nothing: a var's own [int] reads past its end (and into a string) without a check. */
    inline juce::var at (const juce::var& v, int i)
    {
        if (auto* a = v.getArray()) if (juce::isPositiveAndBelow (i, a->size())) return a->getReference (i);
        return {};
    }

    /** A server-sent event, as the Messages API streams them. */
    inline juce::String sse (const char* type, const juce::String& dataJson) { return juce::String ("event: ") + type + "\ndata: " + dataJson + "\n\n"; }

    /** A streamed answer: words, then (optionally) a tool use whose input arrives in two pieces. */
    inline juce::String streamed (const juce::StringArray& pieces, const char* tool = nullptr, const char* stop = "end_turn", int inTokens = 40, int outTokens = 12,
                                  int cacheRead = 0, int cacheWrite = 0, bool finish = true)
    {
        juce::String s;
        s << sse ("message_start", "{\"type\":\"message_start\",\"message\":{\"id\":\"msg_s\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[],\"model\":\"m\",\"stop_reason\":null,"
                                   "\"usage\":{\"input_tokens\":" + juce::String (inTokens) + ",\"output_tokens\":1,\"cache_read_input_tokens\":" + juce::String (cacheRead)
                                   + ",\"cache_creation_input_tokens\":" + juce::String (cacheWrite) + "}}}");
        s << sse ("ping", "{\"type\":\"ping\"}");
        s << sse ("content_block_start", "{\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"text\",\"text\":\"\"}}");
        for (auto& p : pieces) s << sse ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"" + p + "\"}}");
        if (! finish) return s;
        s << sse ("content_block_stop", "{\"type\":\"content_block_stop\",\"index\":0}");
        if (tool != nullptr)
        {
            s << sse ("content_block_start", juce::String ("{\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"tool_use\",\"id\":\"toolu_s1\",\"name\":\"") + tool + "\",\"input\":{}}}");
            s << sse ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"{\\\"wh\"}}");
            s << sse ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"at\\\":\\\"x\\\"}\"}}");
            s << sse ("content_block_stop", "{\"type\":\"content_block_stop\",\"index\":1}");
        }
        s << sse ("message_delta", juce::String ("{\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"") + stop + "\",\"stop_sequence\":null},\"usage\":{\"output_tokens\":" + juce::String (outTokens) + "}}");
        s << sse ("message_stop", "{\"type\":\"message_stop\"}");
        return s;
    }

    struct Rig
    {
        ai::Settings settings;
        std::vector<ai::Request> sent;
        std::vector<ai::Response> script;
        juce::StringArray said, pieces, ran, log;
        std::vector<int> waited;
        std::vector<juce::StringArray> begun;
        int ended = 0, chunkSize = 7, cancelAfterChunks = -1, chunks = 0;
        std::vector<std::pair<ai::Usage, double>> spent;
        juce::String refusal;
        std::atomic<bool> stop { false };

        Rig() { settings.mode = ai::Mode::act; settings.askBeforeChanges = false; }

        std::unique_ptr<ai::Conversation> make()
        {
            auto tool = [this] (const char* name, ai::Tool::Kind kind)
            {
                ai::Tool t;
                t.name = name; t.description = juce::String ("Test tool ") + name; t.kind = kind;
                t.inputSchema = ai::schema ({ { "what", "string", "What to act on", true } });
                t.run = [this, name] (const juce::var& in, juce::String&) { ran.add (juce::String (name) + ":" + in["what"].toString()); return ai::object ({ { "ok", true } }); };
                t.describe = [name] (const juce::var& in) { return juce::String (name) + " " + in["what"].toString(); };
                return t;
            };
            ai::Conversation::Host h;
            h.settings = [this] { return settings; };
            h.apiKey = [] { return juce::String ("sk-test"); };
            h.runTool = [] (const ai::Tool& t, const juce::var& in, juce::String& e) { return t.run (in, e); };
            h.approve = [] (const juce::StringArray&) { return true; };
            h.say = [this] (const juce::String& who, const juce::String& text) { said.add (who + ": " + text); };
            h.sayPartial = [this] (const juce::String& piece, bool startsBlock) { pieces.add ((startsBlock ? "|" : "") + piece); };
            h.log = [this] (const juce::String& line) { log.add (line); };
            h.cancelled = [this] { return stop.load(); };
            h.wait = [this] (int ms) { waited.push_back (ms); };
            h.beginChanges = [this] (const juce::StringArray& plan) { begun.push_back (plan); };
            h.endChanges = [this] { ++ended; };
            h.spent = [this] (const ai::Usage& u, double usd) { spent.push_back ({ u, usd }); };
            h.refuse = [this] { return refusal; };
            auto transport = [this] (const ai::Request& rq, const std::function<bool()>& cancelled)
            {
                sent.push_back (rq);
                const int i = (int) sent.size() - 1;
                auto rs = i < (int) script.size() ? script[(size_t) i] : script.back();
                if (rq.onChunk && rs.status == 200 && rs.body.startsWith ("event:"))
                {
                    // the body arrives in small pieces, cut anywhere (in the middle of a line, of a word, of a UTF-8 letter)
                    const auto utf8 = rs.body.toStdString();
                    for (size_t at = 0; at < utf8.size(); at += (size_t) chunkSize)
                    {
                        if (cancelAfterChunks >= 0 && chunks++ == cancelAfterChunks) stop = true;
                        if (cancelled && cancelled()) { ai::Response cut; cut.networkError = "stopped"; return cut; }
                        rq.onChunk (utf8.data() + at, (int) std::min ((size_t) chunkSize, utf8.size() - at));
                    }
                }
                return rs;
            };
            return std::make_unique<ai::Conversation> (std::vector<ai::Tool> { tool ("read_thing", ai::Tool::Kind::reads), tool ("set_thing", ai::Tool::Kind::changes) }, transport, h);
        }
    };

    inline ai::Response ok (const juce::String& body) { ai::Response r; r.status = 200; r.body = body; return r; }
    inline ai::Response busy (int status, const juce::String& retryAfter = {})
    {
        ai::Response r;
        r.status = status;
        r.body = status == 529 ? "{\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}"
                               : "{\"type\":\"error\",\"error\":{\"type\":\"rate_limit_error\",\"message\":\"Number of request tokens has exceeded your rate limit\"}}";
        if (retryAfter.isNotEmpty()) r.headers.set ("retry-after", retryAfter);
        return r;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // ===== streaming: the words as they are written, a tool use put together from its pieces, the history exact
        {
            Rig r;
            const juce::String ete (juce::CharPointer_UTF8 ("\xc3\xa9t\xc3\xa9."));     // two letters of two bytes: a piece may end inside one
            r.script = { ok (streamed ({ "Hel", "lo th", "ere, " + ete }, "read_thing", "tool_use", 40, 12)), ok (streamed ({ "Done." })) };
            auto c = r.make();
            const auto why = c->ask ("Look, please.");
            const auto first = juce::JSON::parse (r.sent.front().body);
            const auto second = juce::JSON::parse (r.sent.back().body);
            const auto history = at (second["messages"], 1)["content"];
            const bool asked = (bool) first["stream"] && r.sent.size() == 2;
            const bool shown = r.pieces.joinIntoString ("") == "|Hello there, " + ete + "|Done."
                               && r.said.joinIntoString ("\n").contains ("Hello") == false;
            const bool exact = history.size() == 2 && at (history, 0)["type"].toString() == "text" && at (history, 0)["text"].toString().startsWith ("Hello there, ")
                               && at (history, 1)["type"].toString() == "tool_use" && at (history, 1)["id"].toString() == "toolu_s1" && at (history, 1)["name"].toString() == "read_thing"
                               && at (history, 1)["input"]["what"].toString() == "x" && at (at (second["messages"], 2)["content"], 0)["tool_use_id"].toString() == "toolu_s1";
            check (why.isEmpty() && asked && shown && exact && r.ran.joinIntoString (",") == "read_thing:x",
                   "Claude's answers stream: the words arrive as written (" + r.pieces.joinIntoString ("") + "), cut anywhere, a tool's input is put together from its pieces, "
                   "and the history keeps the answer exactly as it was sent");

            // Stop in the middle of a sentence: the history is as it was before the question
            Rig s;
            s.script = { ok (streamed ({ "One ", "two ", "three ", "four ", "five ", "six ", "seven ", "eight." })) };
            s.cancelAfterChunks = 100;                                     // about 700 bytes: two or three words in
            auto cs = s.make();
            const auto whyStop = cs->ask ("Count.");
            check (whyStop == "Stopped." && cs->numMessages() == 0 && ! s.pieces.isEmpty(),
                   "Claude's answers stream: Stop in the middle of a sentence ends it there (" + juce::String (s.pieces.size()) + " pieces shown) and leaves the history as it was");

            // the connection ends in the middle of the answer
            Rig u;
            u.script = { ok (streamed ({ "Half an ", "answ" }, nullptr, "end_turn", 40, 12, 0, 0, false)) };
            auto cu = u.make();
            const auto whyCut = cu->ask ("Talk.");
            check (whyCut.contains ("cut off") && cu->numMessages() == 0, "Claude's answers stream: an answer cut off by the network is an error, and the history is as it was (\"" + whyCut + "\")");

            // a plain (not streamed) answer is still read, from a server or a test that sends one
            Rig p;
            p.script = { ok ("{\"id\":\"m\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[{\"type\":\"text\",\"text\":\"Plain.\"}],\"stop_reason\":\"end_turn\",\"usage\":{\"input_tokens\":3,\"output_tokens\":2}}") };
            auto cp = p.make();
            check (cp->ask ("Hi.").isEmpty() && p.said.contains ("Claude: Plain."), "Claude's answers stream: an answer that comes whole is read as before");
        }

        // ===== waiting when the API says to
        {
            Rig r;
            r.script = { busy (529), busy (429, "3"), ok (streamed ({ "At last." })) };
            auto c = r.make();
            const auto why = c->ask ("Hello?");
            const bool waited = r.waited.size() == 2 && r.waited[0] >= 1000 && r.waited[1] == 3000;
            check (why.isEmpty() && c->requestsMade() == 3 && waited && r.said.joinIntoString ("\n").contains ("trying again in 3 s"),
                   "Claude busy: a 529 waits and tries again, a 429 waits as long as its retry-after says (3 s), and the answer comes (waited "
                   + juce::String (r.waited.size() > 0 ? r.waited[0] : 0) + " then " + juce::String (r.waited.size() > 1 ? r.waited[1] : 0) + " ms; " + r.said.joinIntoString (" / ") + ")");

            Rig n;
            n.script = { busy (429), busy (429), busy (429), busy (429), ok (streamed ({ "Never." })) };
            auto cn = n.make();
            const auto whyN = cn->ask ("Hello?");
            check (cn->requestsMade() == 4 && n.waited.size() == 3 && whyN.contains ("busy") && whyN.contains ("429") && cn->numMessages() == 0,
                   "Claude busy: after three tries the fourth 429 is the answer, and nothing is kept (\"" + whyN + "\")");

            Rig o;
            o.script = { ok (sse ("message_start", "{\"type\":\"message_start\",\"message\":{\"id\":\"m\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[],\"usage\":{\"input_tokens\":5,\"output_tokens\":0}}}")
                             + sse ("error", "{\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}")),
                         ok (streamed ({ "Back." })) };
            auto co = o.make();
            check (co->ask ("Hello?").isEmpty() && co->requestsMade() == 2 && o.waited.size() == 1,
                   "Claude busy: a stream that says \"overloaded\" before any word waits and tries again");

            Rig k;
            k.stop = false;
            k.script = { busy (529), ok (streamed ({ "No." })) };
            auto ck = k.make();
            k.stop = true;
            check (ck->ask ("Hello?") == "Stopped." && ck->requestsMade() == 0, "Claude busy: Stop is heard before a request, and while waiting");
        }

        // ===== prompt caching: what repeats is marked for the cache, and the log says what was read from it
        {
            Rig r;
            r.script = { ok (streamed ({ "Looking." }, "read_thing", "tool_use", 7, 10, 0, 2100)), ok (streamed ({ "Done." }, nullptr, "end_turn", 9, 4, 2100, 30)) };
            auto c = r.make();
            c->ask ("Look.");
            const auto first = juce::JSON::parse (r.sent.front().body);
            const auto second = juce::JSON::parse (r.sent.back().body);
            const auto* tools = first["tools"].getArray();
            int marks = 0;
            if (tools != nullptr) for (auto& t : *tools) if (t.hasProperty ("cache_control")) ++marks;
            const bool lastTool = tools != nullptr && tools->getLast()["cache_control"]["type"].toString() == "ephemeral";
            const bool system = at (first["system"], 0)["cache_control"]["type"].toString() == "ephemeral";
            const auto* msgs = second["messages"].getArray();
            const auto lastContent = msgs != nullptr ? msgs->getLast()["content"] : juce::var();
            const auto lastBlock = at (lastContent, lastContent.size() - 1);
            const bool history = lastBlock["cache_control"]["type"].toString() == "ephemeral" && at (first["messages"], 0)["content"].toString() == "Look.";
            check (marks == 1 && lastTool && system && history, "Prompt caching: the last tool, the system prompt and the conversation so far are marked for the cache (the first question stays plain text)");
            check (r.log.joinIntoString ("\n").contains ("2100 read from the cache"), "Prompt caching: the log says how many tokens were read from the cache and how many were written to it");
        }

        // ===== one Undo per plan
        {
            Rig r;
            r.script = { ok (sse ("message_start", "{\"type\":\"message_start\",\"message\":{\"id\":\"m\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[],\"usage\":{\"input_tokens\":5,\"output_tokens\":0}}}")
                             + juce::String ([] { juce::String s; for (int i = 0; i < 3; ++i) {
                                   s << sse ("content_block_start", "{\"type\":\"content_block_start\",\"index\":" + juce::String (i) + ",\"content_block\":{\"type\":\"tool_use\",\"id\":\"t" + juce::String (i) + "\",\"name\":\"set_thing\",\"input\":{}}}");
                                   s << sse ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":" + juce::String (i) + ",\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"{\\\"what\\\":\\\"n" + juce::String (i) + "\\\"}\"}}");
                                   s << sse ("content_block_stop", "{\"type\":\"content_block_stop\",\"index\":" + juce::String (i) + "}"); } return s; }())
                             + sse ("message_delta", "{\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"tool_use\"},\"usage\":{\"output_tokens\":30}}") + sse ("message_stop", "{\"type\":\"message_stop\"}")),
                         ok (streamed ({ "Done." })) };
            auto c = r.make();
            c->ask ("Three changes.");
            check (r.begun.size() == 1 && r.begun[0].size() == 3 && r.ended == 1 && r.ran.size() == 3,
                   "One Undo per plan: an approved plan of three changes is begun once and ended once around all three");

            // in a session: three faders through the DAW's tools, one Undo takes back all three
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("ai-follow.tki"));
            edit->ensureNumberOfAudioTracks (3);
            edit->getUndoManager().clearUndoHistory();
            auto tools = ai::dawTools ([&] { return edit.get(); });
            juce::String e;
            ai::daw::beginPlan (*edit, { "Track 1 fader", "Track 2 fader", "Track 3 fader" });
            for (int t = 1; t <= 3; ++t)
                for (auto& tool : tools) if (tool.name == "set_track") tool.run (juce::JSON::parse ("{\"track\":" + juce::String (t) + ",\"fader_db\":-9}"), e);
            ai::daw::endPlan();
            // read as numbers: a fader brought back to 0 dB may read -0.00001 dB (the Mac's run 49622558386 printed "-0.0")
            auto faders = [&] { juce::StringArray f; for (auto* t : te::getAudioTracks (*edit)) f.add (juce::String (t->getVolumePlugin()->getVolumeDb() + 0.0f, 1).replace ("-0.0", "0.0")); return f.joinIntoString (" "); };
            auto allAt = [&] (float db) { bool same = te::getAudioTracks (*edit).size() == 3; for (auto* t : te::getAudioTracks (*edit)) same = same && std::abs (t->getVolumePlugin()->getVolumeDb() - db) < 0.05f; return same; };
            const bool atNine = allAt (-9.0f);
            const auto after = faders();
            edit->getUndoManager().undo();
            const bool atZero = allAt (0.0f);
            const auto undone = faders();
            check (atNine && atZero && ! ai::daw::planOpen(),
                   "One Undo per plan: three faders set by one plan (" + after + ") come back together with one Undo (" + undone + ")");

            // and when the plan takes its time: the engine begins a new step by itself a third of a second after a change
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            ai::daw::beginPlan (*edit, { "Track 1 fader", "Track 2 fader", "Track 3 fader" });
            for (int t = 1; t <= 3; ++t)
            {
                for (auto& tool : tools) if (tool.name == "set_track") tool.run (juce::JSON::parse ("{\"track\":" + juce::String (t) + ",\"fader_db\":-6}"), e);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            }
            ai::daw::endPlan();
            const bool atSix = allAt (-6.0f);
            edit->getUndoManager().undo();
            const auto slowly = faders();
            check (atSix && allAt (0.0f), "One Undo per plan: and so do three set more than half a second apart (" + slowly + ")");

            // what he does after it is a step of its own
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            auto& um = edit->getUndoManager();
            auto one = te::getAudioTracks (*edit)[0]->state, two = te::getAudioTracks (*edit)[1]->state;
            one.setProperty ("tkAfterPlan", 1, &um);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            two.setProperty ("tkAfterPlan", 1, &um);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            um.undo();
            check (one.hasProperty ("tkAfterPlan") && ! two.hasProperty ("tkAfterPlan"), "One Undo per plan: after it, each change is a step of its own again");
        }

        // ===== the cost, and the owner's daily cap
        {
            ai::Usage m; m.input = 1000000; m.output = 1000000;
            ai::Usage cached; cached.cacheRead = 1000000; cached.cacheWrite = 1000000;
            ai::Usage shortPrompt; shortPrompt.input = 50000; shortPrompt.output = 1000000;      // Haiku under 100,000 tokens in: its lower prices
            const bool prices = std::abs (ai::costOf ("claude-opus-5-5", m) - 24.0) < 1e-9 && std::abs (ai::costOf ("claude-sonnet-5-5", m) - 12.0) < 1e-9
                                && std::abs (ai::costOf ("claude-haiku-5-5", m) - 3.00) < 1e-9 && std::abs (ai::costOf ("claude-haiku-5-5", shortPrompt) - 0.505) < 1e-9
                                && std::abs (ai::costOf ("claude-fable-5-2", m) - 48.0) < 1e-9
                                && std::abs (ai::costOf ("claude-opus-5-5", cached) - 5.20) < 1e-9 && std::abs (ai::costOf ("claude-unknown-9", m) - 48.0) < 1e-9;
            check (prices, "Cost: a million tokens in and out priced at the published rates (Opus 5.5 US$24, Sonnet 5.5 US$12, Haiku 5.5 US$3 above 100,000 tokens in and US$0.505 for 50,000 in and a million out, Fable 5.2 US$48; "
                           "Opus's cache writes and reads US$5.20 a million each way; a model not in the table priced as the dearest)");

            juce::PropertiesFile::Options opt;
            opt.applicationName = "ai-follow-test"; opt.filenameSuffix = "settings"; opt.folderName = dir.getFullPathName();
            juce::PropertiesFile p (dir.getChildFile ("ai-follow.settings"), opt);
            p.clear();
            const juce::Time day1 (2026, 11, 15, 10, 0), later (2026, 11, 15, 23, 50), day2 (2026, 11, 16, 0, 5);
            ai::spend::add (p, 1.25, day1);
            ai::spend::add (p, 2.00, later);
            const double sameDay = ai::spend::today (p, later), nextDay = ai::spend::today (p, day2);
            check (std::abs (sameDay - 3.25) < 1e-9 && nextDay == 0.0, "Cost: the day's spend adds up (US$3.25) and starts again the next day");

            ai::Settings s;
            check (std::abs (s.dailyCapUsd - 5.0) < 1e-9, "Cost: the daily cap is US$5 unless changed (the owner, 14 Dec)");
            s.dailyCapUsd = 7.5;
            ai::saveSettings (p, s);
            check (std::abs (ai::loadSettings (p).dailyCapUsd - 7.5) < 1e-9, "Cost: the daily cap is kept with the settings");

            Rig r;
            r.script = { ok (streamed ({ "Hi." }, nullptr, "end_turn", 1000, 500, 2000, 100)) };
            auto c = r.make();
            c->ask ("Hi.");
            const double want = (1000 * 4.0 + 500 * 20.0 + 2000 * 0.20 + 100 * 5.0) / 1.0e6;
            check (r.spent.size() == 1 && r.spent[0].first.input == 1000 && r.spent[0].first.output == 500 && r.spent[0].first.cacheRead == 2000
                       && r.spent[0].first.cacheWrite == 100 && std::abs (r.spent[0].second - want) < 1e-12,
                   "Cost: each answer reports its tokens and its price (US$" + juce::String (want, 6) + " for this one)");

            Rig capped;
            capped.refusal = "Today's cap is reached.";
            capped.script = { ok (streamed ({ "Hi." })) };
            auto cc = capped.make();
            const auto why = cc->ask ("Hi.");
            check (why == "Today's cap is reached." && cc->requestsMade() == 0 && cc->numMessages() == 0, "Cost: at the cap, Claude is not asked, and nothing is kept");
            check (ai::spend::capMessage (5.0, 5.02).contains ("US$5.00") && ai::spend::capMessage (5.0, 5.02).contains ("US$5.02")
                       && ai::spend::capMessage (5.0, 4.99).isEmpty(),
                   "Cost: the cap's message names the cap and the day's spend, and there is none under the cap");
        }
    }
}
