// Included by EngineSelfTest.cpp: group 214 (Tonkori LLM, stage 1: the helper program and the transport;
// docs/prompts/TONKORI-LLM.md, items 1 and 2). Written before the code, against a scripted helper (tests/LlmStandIn.h):
//   - the helper starts, its "still loading" is waited for, and it says it is ready; its socket file sits in a folder
//     only the owner can read; stopping Tonkori's side stops it
//   - killed in the middle of an answer: Tonkori keeps running, the words say what happened, the next question starts it
//     again. Silent in the middle of an answer: it is stopped, and that is said
//   - the request the Assistant builds goes over with what the engine has no field for taken out, and nothing else changed;
//     words arrive in pieces, a tool call, Stop in the middle, a stream cut off, an error
//   - with the engine itself and the CI model (TONKORI_REQUIRE_LLM on the build Mac): no network port, one streamed
//     answer, one tool call valid for its schema

#include "llm/LlmService.h"
#include "llm/LlmLocal.h"
#include "LlmStandIn.h"

namespace llmtest
{
    namespace llm = tonkori::llm;
    namespace ai = tonkori::ai;

    //==============================================================================
    // the engine's own streams, as recorded from it (tests/llm/prove_engine.py, tag b13642)
    inline juce::String ev (const char* type, const juce::String& json) { return juce::String ("event: ") + type + "\ndata: " + json + "\n\n"; }
    inline juce::String start (int in = 40, int cached = 0)
    {
        return ev ("message_start", "{\"type\":\"message_start\",\"message\":{\"id\":\"chatcmpl-1\",\"type\":\"message\",\"role\":\"assistant\",\"content\":[],\"model\":\"tonkori-llm\",\"stop_reason\":null,"
                                    "\"stop_sequence\":null,\"usage\":{\"cache_read_input_tokens\":" + juce::String (cached) + ",\"input_tokens\":" + juce::String (in) + ",\"output_tokens\":0}}}");
    }
    inline juce::String blockStart (int i, const juce::String& block) { return ev ("content_block_start", "{\"type\":\"content_block_start\",\"index\":" + juce::String (i) + ",\"content_block\":" + block + "}"); }
    inline juce::String delta (int i, const juce::String& d) { return ev ("content_block_delta", "{\"type\":\"content_block_delta\",\"index\":" + juce::String (i) + ",\"delta\":" + d + "}"); }
    inline juce::String textDelta (int i, const juce::String& t) { return delta (i, "{\"type\":\"text_delta\",\"text\":" + juce::JSON::toString (juce::var (t)) + "}"); }
    inline juce::String blockStop (int i) { return ev ("content_block_stop", "{\"type\":\"content_block_stop\",\"index\":" + juce::String (i) + "}"); }
    inline juce::String end (const char* stop, int out = 12)
    {
        return ev ("message_delta", juce::String ("{\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"") + stop + "\",\"stop_sequence\":null},\"usage\":{\"output_tokens\":" + juce::String (out)
                                        + "},\"timings\":{\"predicted_n\":" + juce::String (out) + ",\"predicted_per_second\":31.5,\"prompt_per_second\":400.0}}")
             + ev ("message_stop", "{\"type\":\"message_stop\"}");
    }

    inline juce::var answer (const juce::StringArray& pieces, const char* then = "end", int gapMs = 2)
    {
        juce::Array<juce::var> p;
        for (auto& s : pieces) p.add (s);
        return ai::object ({ { "status", 200 }, { "pieces", juce::var (p) }, { "gapMs", gapMs }, { "then", then } });
    }
    inline juce::var words (const juce::StringArray& w)
    {
        juce::StringArray p { start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}") };
        for (auto& s : w) p.add (textDelta (0, s));
        p.add (blockStop (0)); p.add (end ("end_turn"));
        return answer (p);
    }
    inline juce::var toolCall (const char* name, const juce::String& a, const juce::String& b)
    {
        return answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "I will look."),
                         blockStart (1, juce::String ("{\"type\":\"tool_use\",\"id\":\"call_1\",\"name\":\"") + name + "\"}"),
                         delta (1, "{\"type\":\"input_json_delta\",\"partial_json\":" + juce::JSON::toString (juce::var (a)) + "}"),
                         delta (1, "{\"type\":\"input_json_delta\",\"partial_json\":" + juce::JSON::toString (juce::var (b)) + "}"),
                         blockStop (0), blockStop (1), end ("tool_use") });
    }

    //==============================================================================
    /** A service whose helper is the stand-in, whose folder and settings are the test's own, and whose session, memory
        and drives are what the test says they are. */
    struct Rig
    {
        juce::File dir, folder, local, script;
        std::unique_ptr<juce::PropertiesFile> props;
        std::shared_ptr<llm::Service> service;
        std::vector<llm::Model> list;
        std::atomic<bool> recording { false }, rolling { false };
        juce::File sessionAudio;
        llm::MemoryNow memory { 32000000000, 24000000000, 1500000000 };
        juce::CriticalSection lock;
        juce::StringArray statusLines;
        std::map<juce::String, llm::DriveFacts> drives;                  // by the folder they hold
        std::function<std::unique_ptr<juce::InputStream> (const juce::File&)> open;
        std::function<juce::int64 (const juce::File&)> freeBytes;
        std::atomic<bool> stop { false };

        Rig (const juce::File& base, const juce::String& name) : dir (base.getChildFile ("llm-" + name))
        {
            dir.deleteRecursively();
            folder = dir.getChildFile ("Drive"); local = dir.getChildFile ("Mac"); script = dir.getChildFile ("script.json");
            folder.createDirectory();
            juce::PropertiesFile::Options o;
            o.millisecondsBeforeSaving = -1;
            props = std::make_unique<juce::PropertiesFile> (dir.getChildFile ("settings.xml"), o);
            // two small models whose files, sizes and hashes are real
            list = { model ("quick", llm::Role::quick, "Tonkori LLM, Quick", "small-quick.gguf", 300000, 4000000000),
                     model ("deep", llm::Role::deep, "Tonkori LLM, Deep", "small-deep.gguf", 900000, 4000000000) };
            llm::Settings s;
            s.folder = folder;
            s.keepCopy["quick"] = false;                                 // the tests that want copies say so
            llm::saveSettings (*props, s);
        }
        ~Rig() { service = nullptr; }

        /** A model of `bytes` pseudo-random bytes, its hash worked out by JUCE's own SHA-256 (not the code under test). */
        llm::Model model (const char* id, llm::Role role, const char* name, const char* file, int bytes, juce::int64 working)
        {
            llm::Model m;
            m.id = id; m.role = role; m.name = name; m.file = file; m.bytes = bytes; m.workingBytes = working;
            m.licence = "Apache-2.0"; m.weights = juce::String ("Weights ") + id; m.context = 16384; m.thinking = "off";
            m.sha256 = juce::SHA256 (contents (m)).toHexString();
            return m;
        }
        static juce::MemoryBlock contents (const llm::Model& m)
        {
            juce::MemoryBlock b ((size_t) m.bytes);
            juce::Random r (m.bytes + (juce::int64) m.id.hashCode());
            for (size_t i = 0; i < b.getSize(); ++i) b[i] = (char) r.nextInt (256);
            return b;
        }
        juce::File put (const llm::Model& m, const juce::File& where) const
        {
            where.createDirectory();
            const auto f = where.getChildFile (m.file);
            f.replaceWithData (contents (m).getData(), (size_t) m.bytes);
            return f;
        }

        void play (const std::vector<juce::var>& answers, int loadMs = 50, bool dieLoading = false)
        {
            script.replaceWithText (juce::JSON::toString (ai::object ({ { "loadMs", loadMs }, { "dieLoading", dieLoading }, { "answers", ai::array (answers) } })));
            dir.getChildFile ("next.txt").deleteFile();
            dir.getChildFile ("requests.txt").deleteFile();
        }
        juce::StringArray requests() const
        {
            auto l = juce::StringArray::fromLines (dir.getChildFile ("requests.txt").loadFileAsString());
            l.removeEmptyStrings();
            return l;
        }
        int startsMade() const { auto l = juce::StringArray::fromLines (dir.getChildFile ("starts.txt").loadFileAsString()); l.removeEmptyStrings(); return l.size(); }
        juce::String lastStart() const { auto l = juce::StringArray::fromLines (dir.getChildFile ("starts.txt").loadFileAsString()); l.removeEmptyStrings(); return l[l.size() - 1]; }

        llm::Service& make()
        {
            llm::Hooks h;
            h.program = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
            h.firstArguments = { llmstandin::flag, script.getFullPathName() };
            h.localFolder = local;
            h.recording = [this] { return recording.load(); };
            h.rolling = [this] { return rolling.load() || recording.load(); };
            h.sessionAudio = [this] { return sessionAudio; };
            h.memory = [this] { const juce::ScopedLock sl (lock); return memory; };
            h.drive = [this] (const juce::File& f)
            {
                for (auto& [path, facts] : drives) if (f == juce::File (path) || f.isAChildOf (juce::File (path))) return facts;
                llm::DriveFacts d; d.device = "test-disk"; d.volume = dir.getFullPathName(); d.kind = llm::DriveKind::solid; d.format = "APFS"; return d;
            };
            h.open = open;
            h.freeBytes = freeBytes;
            h.silentMs = 1500;
            h.tickMs = 0;                                                // the tests call tick() themselves
            service = std::make_shared<llm::Service> (*props, h, list);
            return *service;
        }

        /** The Assistant's Local side on this service. */
        std::unique_ptr<llm::Local> talk (std::vector<ai::Tool> tools = {}, std::function<bool()> sessionOpen = [] { return true; })
        {
            llm::Local::Host h;
            h.sessionOpen = std::move (sessionOpen);
            h.runTool = [] (const ai::Tool& t, const juce::var& in, juce::String& error) { return t.run (in, error); };
            h.say = [this] (const juce::String& who, const juce::String& text) { const juce::ScopedLock sl (lock); said.add (who + ": " + text); };
            h.sayPartial = [this] (const juce::String& who, const juce::String& piece, bool starts) { const juce::ScopedLock sl (lock); if (starts) said.add (who + ": "); said.getReference (said.size() - 1) << piece; pieces.add (piece); if (onPiece) onPiece(); };
            h.status = [this] (const juce::String& line, double) { const juce::ScopedLock sl (lock); statusLines.addIfNotAlreadyThere (line); };
            h.cancelled = [this] { return stop.load(); };
            return std::make_unique<llm::Local> (service, std::move (tools), h);
        }
        juce::StringArray said, pieces;
        std::function<void()> onPiece;
    };

    inline ai::Tool readTool (const char* name, juce::StringArray& ran)
    {
        ai::Tool t;
        t.name = name; t.description = juce::String ("Test tool ") + name; t.kind = ai::Tool::Kind::reads;
        t.inputSchema = ai::schema ({ { "track", "integer", "The track's number", true } });
        t.run = [name, &ran] (const juce::var& in, juce::String&) { ran.add (juce::String (name) + ":" + in["track"].toString()); return ai::object ({ { "name", "Lead Vocal" }, { "fader_db", -3.5 } }); };
        return t;
    }

    inline bool gone (int pid)
    {
        for (int i = 0; i < 100; ++i) { if (::kill (pid, 0) != 0) return true; juce::Thread::sleep (30); }
        return false;
    }
    inline int permissions (const juce::File& f) { struct stat st {}; return ::stat (f.getFullPathName().toRawUTF8(), &st) == 0 ? (int) (st.st_mode & 0777) : -1; }

    //==============================================================================
    inline void helperTests (const juce::File& dir)
    {
        // ===== the list of models kept in the app
        {
            const auto& all = llm::models();
            bool sound = all.size() == 5;
            juce::StringArray shown;
            for (auto& m : all)
            {
                sound = sound && m.bytes > 500000000 && m.sha256.length() == 64 && m.sha256.containsOnly ("0123456789abcdef") && m.link.startsWith ("https://") && m.link.endsWith (m.file)
                     && m.licence == "Apache-2.0" && m.weights.isNotEmpty() && m.context >= 8192 && m.workingBytes > 0 && (m.thinking == "off" || m.thinking == "low");
                shown.add (m.name);
            }
            check (sound, "Tonkori LLM: the app's list has five models, each with its file, size, SHA-256, licence and direct link");
            bool plain = true;
            for (auto& n : shown) for (auto* word : { "Qwen", "Gemma", "Google", "GGUF", "llama" }) plain = plain && ! n.containsIgnoreCase (word);
            check (plain && shown.contains ("Tonkori LLM, Quick") && shown.contains ("Tonkori LLM, Deep"), "Tonkori LLM: the names shown carry no maker's or model's name (" + shown.joinIntoString ("; ") + ")");
            juce::String error;
            const bool unread = llm::parseModels ("{ not a list", error).empty() && error.isNotEmpty();
            check (unread, "Tonkori LLM: a list that cannot be read gives no models and says so (" + error + ")");
            const bool refused = llm::parseModels (R"({"models":[{"id":"x","role":"quick","name":"X","file":"../x.gguf","bytes":10,"sha256":"ab"}]})", error).empty() && error.isNotEmpty();
            check (refused,
                   "Tonkori LLM: a row with a short hash, or a file name that leaves its folder, is refused (" + error + ")");
        }

        // ===== SHA-256, in pieces, against the standard's own examples
        {
            llm::Sha256 a, b, c;
            a.add ("abc", 3);
            for (int i = 0; i < 1000; ++i) b.add (std::string (1000, 'a').data(), 1000);
            const std::string t = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
            c.add (t.data(), 5); c.add (t.data() + 5, t.size() - 5);
            check (a.finish() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
                   && b.finish() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"
                   && c.finish() == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "Tonkori LLM: SHA-256 gives the standard's three published values");
        }

        // ===== it starts, "still loading" is waited for, and it says it is ready
        {
            Rig r (dir, "start");
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "Hello", " there." }) }, 400);
            auto& s = r.make();
            check (! s.isLoaded() && r.startsMade() == 0, "Tonkori LLM: nothing runs until it is asked something");
            const auto t0 = juce::Time::getMillisecondCounter();
            const auto why = s.load (r.list[0], [] { return false; }, [&] (const juce::String& l, double) { r.statusLines.addIfNotAlreadyThere (l); });
            const auto ms = (int) (juce::Time::getMillisecondCounter() - t0);
            check (why.isEmpty() && s.isLoaded() && ms >= 350, "Tonkori LLM: it starts, \"still loading\" is waited for, and it is ready after " + juce::String (ms) + " ms " + why);
            check (r.startsMade() == 1 && r.lastStart().contains ("--host /") && r.lastStart().contains (".sock") && ! r.lastStart().contains ("127.0.0.1") && ! r.lastStart().contains ("--port"),
                   "Tonkori LLM: it is told to listen on a socket file, and on no address");
            const auto sock = s.helper().socketFile();
            check (permissions (sock.getParentDirectory()) == 0700 && (permissions (sock) & 077) == 0,
                   "Tonkori LLM: the socket file (" + juce::String::toHexString (permissions (sock)) + ") sits in a folder only its owner can read (" + juce::String (permissions (sock.getParentDirectory()) == 0700 ? "0700" : "not 0700") + ")");
            const auto pid = s.helper().pid();
            const auto priv = sock.getParentDirectory();
            r.service = nullptr;                                         // Tonkori quits
            check (pid > 0 && gone (pid) && ! priv.exists(), "Tonkori LLM: quitting Tonkori stops the helper and takes its folder away");
        }

        // ===== it cannot start: said in plain words, with nothing left running
        {
            Rig r (dir, "die");
            r.put (r.list[0], r.folder);
            r.play ({}, 200, true);
            auto& s = r.make();
            const auto why = s.load (r.list[0], [] { return false; }, {});
            check (why.contains ("could not start") && ! s.isLoaded(), "Tonkori LLM: a helper that dies while loading is said plainly (" + why + ")");
        }

        // ===== one answer: the words in pieces, under Tonkori LLM's own name
        {
            Rig r (dir, "words");
            r.put (r.list[0], r.folder);
            r.play ({ words ({ "Ravel ", "wrote ", "it for ", "piano ", "first." }) });
            r.make();
            auto t = r.talk();
            const auto o = t->ask ("Who orchestrated it?");
            check (o.problem.isEmpty() && r.pieces.size() == 5 && r.said.size() == 1 && r.said[0] == "Tonkori LLM, Quick: Ravel wrote it for piano first.",
                   "Transport: the words arrive in pieces, under \"Tonkori LLM, Quick\" (" + juce::String (r.pieces.size()) + " pieces: " + r.said.joinIntoString (" / ") + ") " + o.problem);

            // what went over: the Assistant's request, less what the engine has no field for
            const auto body = juce::JSON::parse (r.requests()[0]);
            check (! r.requests()[0].contains ("cache_control") && body["stream"] && body["max_tokens"].isInt() && body["messages"].size() == 1 && body["messages"][0]["content"].toString() == "Who orchestrated it?",
                   "Transport: the request is the Assistant's own, the cache marks taken out");
            check (! r.requests()[0].containsIgnoreCase ("claude") && ! r.requests()[0].containsIgnoreCase ("bearer"), "Transport: no other model's name and no key goes over");
        }

        // ===== a tool call: run, its result handed back, the answer after it
        {
            Rig r (dir, "tool");
            r.put (r.list[0], r.folder);
            r.play ({ toolCall ("track_detail", "{\"tra", "ck\":3}"), words ({ "It is at -3.5 dB." }) });
            r.make();
            juce::StringArray ran;
            auto t = r.talk ({ readTool ("track_detail", ran) });
            const auto o = t->ask ("How loud is track 3?");
            const auto second = juce::JSON::parse (r.requests()[1]);
            check (o.problem.isEmpty() && ran.joinIntoString (",") == "track_detail:3" && second["messages"].size() == 3
                   && r.requests()[1].contains ("Lead Vocal") && r.said[r.said.size() - 1].endsWith ("It is at -3.5 dB."),
                   "Transport: a tool call in two pieces runs once with its input whole, and its result goes back (" + ran.joinIntoString (",") + ") " + o.problem);
            check (! r.requests()[1].contains ("cache_control"), "Transport: the cache marks are out of a request that carries a tool's result too");
        }

        // ===== thinking is not an answer: it is not shown, and not kept in the conversation
        {
            Rig r (dir, "thinking");
            r.put (r.list[0], r.folder);
            r.play ({ answer ({ start(), blockStart (0, "{\"type\":\"thinking\",\"thinking\":\"\"}"), delta (0, "{\"type\":\"thinking_delta\",\"thinking\":\"Hmm, secret.\"}"),
                                delta (0, "{\"type\":\"signature_delta\",\"signature\":\"\"}"), blockStop (0), blockStart (1, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (1, "In 1928."), blockStop (1), end ("end_turn") }) });
            r.make();
            auto t = r.talk();
            const auto o = t->ask ("When?");
            check (o.problem.isEmpty() && r.said.joinIntoString (" ") == "Tonkori LLM, Quick: In 1928." && ! juce::JSON::toString (t->history()).contains ("secret")
                   && ! juce::JSON::toString (t->history()).contains ("\"thinking\""), "Transport: what the model thinks to itself is neither shown nor kept (" + r.said.joinIntoString (" / ") + ") " + o.problem);
            check (r.statusLines.contains ("Thinking"), "Transport: while it thinks, that is what is shown (" + r.statusLines.joinIntoString (" / ") + ")");
        }

        // ===== Stop in the middle
        {
            Rig r (dir, "stop");
            r.put (r.list[0], r.folder);
            juce::StringArray many { start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}") };
            for (int i = 0; i < 400; ++i) many.add (textDelta (0, "word "));
            r.play ({ answer (many, "end", 10), words ({ "Again." }) });
            auto& s = r.make();
            auto t = r.talk();
            r.onPiece = [&r] { if (r.pieces.size() == 5) r.stop = true; };
            const auto t0 = juce::Time::getMillisecondCounter();
            const auto o = t->ask ("Go on");
            const auto ms = (int) (juce::Time::getMillisecondCounter() - t0);
            check (o.problem == "Stopped." && ms < 1500 && t->numMessages() == 0, "Transport: Stop in the middle stops there (" + juce::String (ms) + " ms, " + juce::String (r.pieces.size()) + " pieces) and leaves no half-told story");
            for (int i = 0; i < 60 && ! r.requests().contains ("(hung up)"); ++i) juce::Thread::sleep (50);
            check (r.requests().contains ("(hung up)") && s.isLoaded(), "Transport: the helper is told by the closed line, and stays loaded");
            r.stop = false; r.onPiece = nullptr;
            check (t->ask ("And now?").problem.isEmpty() && r.said[r.said.size() - 1].endsWith ("Again."), "Transport: the next question is answered by the same helper (" + juce::String (r.startsMade()) + " start)");
        }

        // ===== killed in the middle of an answer
        {
            Rig r (dir, "killed");
            r.put (r.list[0], r.folder);
            r.play ({ answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "The first ") }, "crash"), words ({ "Back." }) });
            auto& s = r.make();
            auto t = r.talk();
            const auto o = t->ask ("Tell me");
            check (o.problem.contains ("stopped unexpectedly") && o.problem.contains ("session") && ! s.isLoaded(), "Tonkori LLM: killed in the middle of an answer, it says what happened (" + o.problem + ")");
            const auto again = t->ask ("Once more");
            check (again.problem.isEmpty() && r.startsMade() == 2 && r.said[r.said.size() - 1].endsWith ("Back."), "Tonkori LLM: the next question starts it again (" + juce::String (r.startsMade()) + " starts) " + again.problem);
        }

        // ===== silent in the middle of an answer (30 s in the app; 1.5 s here)
        {
            Rig r (dir, "silent");
            r.put (r.list[0], r.folder);
            r.play ({ answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "The first ") }, "hang"), words ({ "Back." }) });
            auto& s = r.make();
            const auto wasSilentMs = llm::Hooks().silentMs;
            auto t = r.talk();
            const auto pid = [&] { return s.helper().pid(); };
            const auto o = t->ask ("Tell me");
            const auto left = pid();
            check (o.problem.contains ("went silent") && ! s.isLoaded() && (left <= 0 || gone (left)), "Tonkori LLM: silent in the middle of an answer, it is stopped and that is said (" + o.problem + ")");
            check (wasSilentMs == 30000, "Tonkori LLM: silence is 30 s in the app");
            check (t->ask ("Once more").problem.isEmpty(), "Tonkori LLM: and the next question starts it again");
        }

        // ===== a stream cut off, an error in the stream, an error instead of one
        {
            Rig r (dir, "errors");
            r.put (r.list[0], r.folder);
            r.play ({ answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "The first ") }, "cut"),
                      answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "The "), ev ("error", "{\"code\":500,\"message\":\"compute error\",\"type\":\"server_error\"}") }),
                      ai::object ({ { "status", 400 }, { "body", "{\"error\":{\"code\":400,\"message\":\"the request exceeds the available context size\",\"type\":\"exceed_context_size_error\"}}" } }),
                      answer ({ start(), blockStart (0, "{\"type\":\"text\",\"text\":\"\"}"), textDelta (0, "Long"), blockStop (0), end ("max_tokens") }) });
            r.make();
            auto t = r.talk();
            const auto cut = t->ask ("a"), inStream = t->ask ("b"), refused = t->ask ("c"), tooLong = t->ask ("d");
            check (cut.problem.contains ("cut off"), "Transport: a stream cut off is said (" + cut.problem + ")");
            check (inStream.problem.contains ("compute error"), "Transport: an error inside the stream is said, with its reason (" + inStream.problem + ")");
            check (refused.problem.contains ("too long"), "Transport: a question longer than it can hold is said in plain words (" + refused.problem + ")");
            check (tooLong.problem.contains ("length limit"), "Transport: an answer that reached its limit is said (" + tooLong.problem + ")");
            for (auto* o : { &cut, &inStream, &refused, &tooLong }) check (! o->problem.contains ("Claude"), "Transport: and never as Claude's doing (" + o->problem + ")");
        }

        // ===== a long conversation: its oldest part is left out, never a tool's result without its call
        {
            juce::Array<juce::var> m;
            for (int i = 0; i < 12; ++i)
            {
                m.add (ai::object ({ { "role", "user" }, { "content", "Question " + juce::String (i) } }));
                m.add (ai::object ({ { "role", "assistant" }, { "content", ai::array ({ ai::object ({ { "type", "tool_use" }, { "id", "c" + juce::String (i) }, { "name", "track_detail" }, { "input", juce::var (new juce::DynamicObject()) } }) }) } }));
                m.add (ai::object ({ { "role", "user" }, { "content", ai::array ({ ai::object ({ { "type", "tool_result" }, { "tool_use_id", "c" + juce::String (i) }, { "content", juce::String::repeatedString ("x", 4000) } }) }) } }));
                m.add (ai::object ({ { "role", "assistant" }, { "content", ai::array ({ ai::object ({ { "type", "text" }, { "text", "Answer " + juce::String (i) } }) }) } }));
            }
            m.add (ai::object ({ { "role", "user" }, { "content", "The last question" } }));
            auto count = [] (const juce::var& msgs) { return juce::JSON::toString (msgs, true).length() / 4; };
            const auto fitted = llm::fitConversation (juce::var (m), 6000, count);
            const auto text = juce::JSON::toString (fitted, true);
            bool whole = fitted[0]["role"].toString() == "user" && fitted[0]["content"].isString();
            for (int i = 0; i < 12; ++i) whole = whole && text.contains ("\"tool_use_id\": \"c" + juce::String (i) + "\"") == text.contains ("\"id\": \"c" + juce::String (i) + "\"");
            check (count (fitted) <= 6000 && whole && text.contains ("The last question") && text.contains ("Answer 11") && ! text.contains ("Question 0\""),
                   "Transport: a conversation too long for the model loses its oldest exchanges whole (" + juce::String (m.size()) + " messages to " + juce::String (fitted.size()) + ", " + juce::String (count (fitted)) + " tokens)");
            juce::Array<juce::var> one;
            one.add (ai::object ({ { "role", "user" }, { "content", "What is in it?" } }));
            one.add (ai::object ({ { "role", "assistant" }, { "content", ai::array ({ ai::object ({ { "type", "tool_use" }, { "id", "z" }, { "name", "session_overview" }, { "input", juce::var (new juce::DynamicObject()) } }) }) } }));
            one.add (ai::object ({ { "role", "user" }, { "content", ai::array ({ ai::object ({ { "type", "tool_result" }, { "tool_use_id", "z" }, { "content", juce::String::repeatedString ("y", 60000) } }) }) } }));
            const auto cut = llm::fitConversation (juce::var (one), 6000, count);
            check (cut.size() == 3 && count (cut) <= 6000 && juce::JSON::toString (cut).contains ("cut"), "Transport: when one tool's result alone is too long, that is what is shortened, and it says so");
            check (m.size() == 49 && one[2]["content"][0]["content"].toString().length() == 60000, "Transport: the conversation kept is not touched");
        }
    }

    //==============================================================================
    /** The engine itself, with the smallest model: what the stand-in cannot prove. */
    inline void engineTests (const juce::File& dir)
    {
        const auto env = [] (const char* n) { return juce::SystemStats::getEnvironmentVariable (n, {}); };
        const bool required = env ("TONKORI_REQUIRE_LLM").isNotEmpty();
        const juce::File program (env ("TONKORI_LLM_HELPER").isNotEmpty() ? env ("TONKORI_LLM_HELPER") : juce::String (TONKORI_SOURCE_DIR) + "/llm-helper/Tonkori LLM");
        const juce::File file (env ("TONKORI_LLM_MODEL"));
        if (! program.existsAsFile() || env ("TONKORI_LLM_MODEL").isEmpty() || ! file.existsAsFile())
        {
            if (required) check (false, "Tonkori LLM: the helper (" + program.getFullPathName() + ") and the test model (" + env ("TONKORI_LLM_MODEL") + ") are here");
            else std::cout << "        (no helper or no test model here: the engine itself is not asked anything)" << std::endl;
            return;
        }
        Rig r (dir, "engine");
        const auto* ci = llm::findModel ("ci");
        llm::Model m = *ci;
        const bool real = file.getSize() == ci->bytes;                   // the CI model; or a tiny one of random weights, for the plumbing
        m.file = file.getFileName(); m.bytes = file.getSize(); m.role = llm::Role::quick;
        if (! real) m.sha256 = juce::SHA256 (file).toHexString();
        r.list = { m };
        llm::Settings st = llm::loadSettings (*r.props);
        st.folder = file.getParentDirectory(); st.keepCopy[m.id] = false;
        llm::saveSettings (*r.props, st);
        r.memory = llm::memoryNow();
        llm::Hooks h;
        h.program = program; h.localFolder = r.local; h.tickMs = 0;
        r.service = std::make_shared<llm::Service> (*r.props, h, r.list);
        auto& s = *r.service;

        const auto t0 = juce::Time::getMillisecondCounter();
        const auto why = s.load (m, [] { return false; }, {});
        check (why.isEmpty() && s.isLoaded(), "Engine: it loads and says it is ready (" + juce::String ((juce::Time::getMillisecondCounter() - t0) / 1000.0, 1) + " s) " + why);
        if (why.isNotEmpty()) { std::cout << s.helper().log() << std::endl; return; }
        const auto facts = s.engineFacts();
        std::cout << "        " << facts.describe() << std::endl;
       #if JUCE_MAC
        check (facts.onGpu() && facts.device.isNotEmpty(), "Engine: its model runs on the Mac's graphics processor (" + facts.describe() + ")");
       #endif

       #if JUCE_MAC
        const auto ports = [&] { juce::ChildProcess p; p.start (juce::StringArray { "/usr/sbin/lsof", "-nP", "-a", "-p", juce::String (s.helper().pid()), "-i" }); return p.readAllProcessOutput().trim(); };
        check (ports().isEmpty(), "Engine: no network port is open (" + ports() + ")");
       #endif

        juce::StringArray ran;
        auto t = r.talk ({ readTool ("track_detail", ran) });
        const auto o = t->ask ("Say hello in one short sentence.");
        check ((o.problem.isEmpty() || (! real && o.problem.contains ("length limit"))) && r.pieces.size() > 1 && r.said.size() >= 1, "Engine: one streamed answer, " + juce::String (r.pieces.size()) + " pieces: \"" + r.said.joinIntoString (" / ").substring (0, 120) + "\" " + o.problem);

        // one tool call, held to the tool's schema: asked for outright, so that even a model that knows nothing must make one
        // (the real one at its likeliest words, the same every time; the one of noise at random, with its seed)
        const auto body = ai::object ({ { "model", "tonkori-llm" }, { "max_tokens", 140 }, { "temperature", real ? 0.0 : 1.5 }, { "tool_choice", ai::object ({ { "type", "any" } }) },
                                        { "tools", ai::array ({ ai::object ({ { "name", "track_detail" }, { "description", "One track" }, { "input_schema", ai::schema ({ { "track", "integer", "The track's number", true } }) } }) }) },
                                        { "messages", ai::array ({ ai::object ({ { "role", "user" }, { "content", "How loud is track 3?" } }) }) } });
        // (a model of noise never opens a call by itself: pushed into opening one, what it writes inside is the engine's doing alone)
        if (! real)
        {
            const auto token = juce::JSON::parse (llm::exchange (s.helper().socketFile(), "POST", "/tokenize", R"({"content":"<tool_call>","parse_special":true})", {}).text())["tokens"][0];
            body.getDynamicObject()->setProperty ("extra_params", ai::object ({ { "seed", 3 }, { "logit_bias", ai::array ({ ai::array ({ token, juce::var (12.0) }) }) } }));
        }
        const auto pid = s.helper().pid();
        llm::ExchangeOptions eo;
        eo.silentMs = 120000;                                            // not streamed, as the app's own always are: nothing comes until all of it is written
        const auto asked = juce::Time::getMillisecondCounter();
        const auto x = llm::exchange (s.helper().socketFile(), "POST", "/v1/messages", juce::JSON::toString (body, true), eo);
        const auto noAnswer = [&]
        {
            juce::Thread::sleep (300);                                   // the line closes a moment before the system calls the process dead
            const bool running = s.helper().isRunning();
            return juce::String (! x.connected ? "it took no connection" : x.silent ? "silent" : x.status == 0 ? "it closed the line without an answer" : ("HTTP " + juce::String (x.status)).toRawUTF8())
                   + " after " + juce::String ((juce::Time::getMillisecondCounter() - asked) / 1000.0, 1) + " s; the helper " + (running ? "is running" : s.helper().howItEnded())
                   + "; free memory " + llm::gigabytes (llm::memoryNow().available, 1) + "; its last words: " + s.helper().log().trim().replace ("\n", " | ").getLastCharacters (500) + "; " + x.text().substring (0, 300);
        };
        const auto got = juce::JSON::parse (x.text());
        juce::var call;
        if (auto* blocks = got["content"].getArray()) for (auto& b : *blocks) if (b["type"].toString() == "tool_use" && call.isVoid()) call = b;
        check (x.status == 200 && call["name"].toString() == "track_detail" && (call["input"]["track"].isInt() || call["input"]["track"].isInt64()) && call["input"].getDynamicObject()->getProperties().size() == 1,
               "Engine: one tool call, valid for its schema (" + (call.isVoid() ? noAnswer() : juce::JSON::toString (call, true).substring (0, 160)) + ")");
        t = nullptr;
        r.service = nullptr;
        check (gone (pid), "Engine: quitting stops it");
    }
}
