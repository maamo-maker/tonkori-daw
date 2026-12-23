#pragma once

/*  A scripted helper for groups 214 and 215: a small stand-in for Tonkori LLM's helper program that plays recorded
    streams. The self-test is its own stand-in, as it is its own plug-in helper: started with

        --llm-standin SCRIPT.json --model FILE --host /…/llm.sock …

    it listens on the socket file, says "Loading model" for as long as the script says, then plays the script's answers,
    one per question. The number of the next answer is kept in a file beside the script, so a stand-in started again after
    a crash goes on with the next. Each question it is asked is written, whole, to requests.txt beside the script.

        { "loadMs": 200, "dieLoading": false,
          "answers": [ { "status": 200, "pieces": ["event: …\n\n", …], "gapMs": 5,
                         "then": "end" | "cut" | "hang" | "crash" } ] }

      end    the answer ends as an answer does
      cut    the connection closes in the middle
      hang   nothing more is said, and the connection stays open
      crash  the program dies there */

#include <JuceHeader.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <csignal>

namespace llmstandin
{
    inline constexpr const char* flag = "--llm-standin";

    inline bool sendAll (int fd, const char* d, size_t n)
    {
        while (n > 0)
        {
            const auto k = ::send (fd, d, n, 0);
            if (k <= 0) return false;
            d += k; n -= (size_t) k;
        }
        return true;
    }
    inline bool sendText (int fd, const juce::String& s) { return sendAll (fd, s.toRawUTF8(), s.getNumBytesAsUTF8()); }
    inline bool sendChunk (int fd, const juce::String& s)
    {
        return sendText (fd, juce::String::toHexString ((juce::int64) s.getNumBytesAsUTF8()) + "\r\n") && sendText (fd, s) && sendText (fd, "\r\n");
    }

    struct Heard { juce::String method, path, body; };

    inline bool hear (int fd, Heard& h)
    {
        std::string raw;
        char b[4096];
        size_t head = std::string::npos;
        while ((head = raw.find ("\r\n\r\n")) == std::string::npos)
        {
            const auto n = ::recv (fd, b, sizeof (b), 0);
            if (n <= 0) return false;
            raw.append (b, (size_t) n);
        }
        const auto top = juce::String::fromUTF8 (raw.data(), (int) head);
        h.method = top.upToFirstOccurrenceOf (" ", false, false);
        h.path = top.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
        const auto length = (size_t) top.fromFirstOccurrenceOf ("Content-Length:", false, true).upToFirstOccurrenceOf ("\r\n", false, false).trim().getLargeIntValue();
        while (raw.size() < head + 4 + length)
        {
            const auto n = ::recv (fd, b, sizeof (b), 0);
            if (n <= 0) return false;
            raw.append (b, (size_t) n);
        }
        h.body = juce::String::fromUTF8 (raw.data() + head + 4, (int) length);
        return true;
    }

    inline void reply (int fd, int status, const juce::String& json)
    {
        sendText (fd, "HTTP/1.1 " + juce::String (status) + " X\r\nContent-Type: application/json\r\nContent-Length: " + juce::String ((int) json.getNumBytesAsUTF8())
                      + "\r\nConnection: close\r\n\r\n" + json);
    }

    inline int run (const juce::StringArray& args)
    {
        std::signal (SIGPIPE, SIG_IGN);
        const juce::File scriptFile (args[args.indexOf (flag) + 1]);
        const auto script = juce::JSON::parse (scriptFile.loadFileAsString());
        const auto sock = args[args.indexOf ("--host") + 1];
        const auto parent = args.contains ("--parent-pid") ? args[args.indexOf ("--parent-pid") + 1].getIntValue() : 0;
        const auto started = juce::Time::getMillisecondCounter();
        const int loadMs = (int) script.getProperty ("loadMs", 50);
        const bool dieLoading = (bool) script.getProperty ("dieLoading", false);
        const auto counter = scriptFile.getSiblingFile ("next.txt"), requests = scriptFile.getSiblingFile ("requests.txt"), starts = scriptFile.getSiblingFile ("starts.txt");
        starts.appendText (args.joinIntoString (" ") + "\n");
        std::cerr << "llama_model_load_from_file_impl: using device MTL0 (Apple Stand-in) (unknown id) - 5461 MiB free\nload_tensors: offloaded 2/2 layers to GPU\nTonkori LLM: sandbox: entered, no network" << std::endl;

        umask (077);
        ::unlink (sock.toRawUTF8());
        const int listener = ::socket (AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a {};
        a.sun_family = AF_UNIX;
        sock.copyToUTF8 (a.sun_path, sizeof (a.sun_path));
        if (::bind (listener, (sockaddr*) &a, sizeof (a)) != 0 || ::listen (listener, 8) != 0) { std::cerr << "stand-in: cannot listen" << std::endl; return 1; }
        std::thread ([parent] { while (parent == 0 || getppid() == parent) usleep (100000); _exit (0); }).detach();

        for (;;)
        {
            const int fd = ::accept (listener, nullptr, nullptr);
            if (fd < 0) continue;
            std::thread ([=]
            {
                Heard h;
                if (! hear (fd, h)) { ::close (fd); return; }
                const bool loading = (int) (juce::Time::getMillisecondCounter() - started) < loadMs;
                if (loading && dieLoading) { std::cerr << "stand-in: error loading model: this file is not one" << std::endl; _exit (1); }
                if (h.path == "/health") reply (fd, loading ? 503 : 200, loading ? "{\"error\":{\"code\":503,\"message\":\"Loading model\",\"type\":\"unavailable_error\"}}" : "{\"status\":\"ok\"}");
                else if (loading) reply (fd, 503, "{\"error\":{\"code\":503,\"message\":\"Loading model\",\"type\":\"unavailable_error\"}}");
                else if (h.path == "/slots") reply (fd, 200, "[]");
                else if ((bool) script.getProperty ("places", false) && (h.path == "/apply-template" || h.path == "/tokenize" || h.path == "/completion" || h.path.startsWith ("/slots/") || h.path == "/v1/messages/count_tokens"))
                {
                    // enough of an engine for a saved beginning: a word is a token; what was done is written to places.txt
                    const auto b = juce::JSON::parse (h.body);
                    auto written = [] (const juce::var& v, bool anthropic)
                    {
                        juce::String s = anthropic ? v["system"].toString() : v["messages"][0]["content"].toString();
                        if (auto* tools = v["tools"].getArray()) for (auto& t : *tools) s << " " << (anthropic ? t["name"] : t["function"]["name"]).toString() << " " << (anthropic ? t["description"] : t["function"]["description"]).toString();
                        return s + " user: " + v["messages"][anthropic ? 0 : 1]["content"].toString();
                    };
                    auto count = [] (const juce::String& s) { return juce::StringArray::fromTokens (s, " ", {}); };
                    juce::String what;
                    if (h.path == "/apply-template") reply (fd, 200, juce::JSON::toString (juce::var (new juce::DynamicObject()), true).replace ("{}", "{\"prompt\":" + juce::JSON::toString (juce::var (written (b, false)), true) + "}"));
                    else if (h.path == "/tokenize") { juce::Array<juce::var> n; for (auto& w : count (b["content"].toString())) n.add (std::abs (w.hashCode()) % 100000); reply (fd, 200, "{\"tokens\":" + juce::JSON::toString (juce::var (n), true) + "}"); }
                    else if (h.path == "/v1/messages/count_tokens") reply (fd, 200, "{\"input_tokens\":" + juce::String (count (written (b, true)).size()) + "}");
                    else if (h.path == "/completion") { what = "read " + juce::String (b["prompt"].size()) + " into " + b["id_slot"].toString(); reply (fd, 200, "{}"); }
                    else
                    {
                        const auto f = juce::File (args[args.indexOf ("--slot-save-path") + 1]).getChildFile (b["filename"].toString());
                        if (h.path.contains ("save")) { f.replaceWithText ("state"); what = "saved"; reply (fd, 200, "{\"n_saved\":1}"); }
                        else { const bool good = f.loadFileAsString() == "state"; what = good ? "given back" : "refused"; reply (fd, good ? 200 : 400, good ? "{\"n_restored\":900}" : "{}"); }
                    }
                    if (what.isNotEmpty()) scriptFile.getSiblingFile ("places.txt").appendText (what + "\n");
                }
                else if (h.path == "/v1/messages/count_tokens") reply (fd, 200, "{\"input_tokens\":" + juce::String (h.body.length() / 4) + "}");
                else if (h.path == "/v1/chat/completions")            // the searches, held to a form: a list of their own, "plans"
                {
                    scriptFile.getSiblingFile ("plans.txt").appendText (h.body.replace ("\n", " ") + "\n");
                    const auto at = scriptFile.getSiblingFile ("nextplan.txt");
                    const int which = at.loadFileAsString().getIntValue();
                    at.replaceWithText (juce::String (which + 1));
                    const auto* plans = script["plans"].getArray();
                    if (plans == nullptr || which >= plans->size()) { reply (fd, 500, "{}"); ::close (fd); return; }
                    juce::DynamicObject::Ptr m (new juce::DynamicObject()), c (new juce::DynamicObject()), o (new juce::DynamicObject());
                    m->setProperty ("role", "assistant"); m->setProperty ("content", plans->getReference (which)); c->setProperty ("message", m.get());
                    o->setProperty ("choices", juce::Array<juce::var> { juce::var (c.get()) });
                    reply (fd, 200, juce::JSON::toString (juce::var (o.get()), true));
                }
                else if (h.path == "/v1/embeddings")                  // a meaning: its words, those of one row of "alike" being one word
                {
                    const auto asked = juce::JSON::parse (h.body);
                    juce::Array<juce::var> data;
                    if (auto* in = asked["input"].getArray())
                        for (auto& t : *in)
                        {
                            std::vector<float> n (1024, 0.0f);
                            auto say = juce::StringArray::fromTokens (t.toString().toLowerCase().replaceCharacters (".,:;?!()\"'\n|", "               "), " ", {});
                            for (auto& w : say)
                            {
                                if (w.length() < 4 || w == "instruct" || w == "given" || w == "question" || w == "retrieve" || w == "passages" || w == "answer" || w == "query" || w == "that") continue;
                                juce::String root = w;
                                if (auto* rows = script["alike"].getArray()) for (auto& row : *rows) if (auto* r = row.getArray(); r != nullptr && r->contains (w)) root = (*r)[0].toString();
                                n[(size_t) (1 + std::abs (root.hashCode()) % 255)] += 1.0f;
                            }
                            // as with a real one, two texts with nothing in common are still a little alike (0.39)
                            float sum = 0; for (auto v : n) sum += v * v;
                            n[0] += 0.8f * std::sqrt (juce::jmax (1.0f, sum));
                            juce::DynamicObject::Ptr o (new juce::DynamicObject());
                            o->setProperty ("index", data.size()); o->setProperty ("embedding", juce::Base64::toBase64 (n.data(), n.size() * 4));
                            data.add (juce::var (o.get()));
                        }
                    juce::DynamicObject::Ptr o (new juce::DynamicObject());
                    o->setProperty ("data", data);
                    reply (fd, 200, juce::JSON::toString (juce::var (o.get()), true));
                }
                else if (h.path == "/v1/messages")
                {
                    requests.appendText (h.body.replace ("\n", " ") + "\n");
                    const int which = counter.loadFileAsString().getIntValue();
                    counter.replaceWithText (juce::String (which + 1));
                    const auto* answers = script["answers"].getArray();
                    const auto one = answers != nullptr && which < answers->size() ? answers->getReference (which) : juce::var();
                    const int status = (int) one.getProperty ("status", 200);
                    if (status != 200) { reply (fd, status, one["body"].toString()); ::close (fd); return; }
                    sendText (fd, "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n");
                    const int gap = (int) one.getProperty ("gapMs", 2);
                    if (auto* pieces = one["pieces"].getArray())
                        for (auto& p : *pieces)
                        {
                            if (! sendChunk (fd, p.toString())) { requests.appendText ("(hung up)\n"); ::close (fd); return; }
                            usleep ((useconds_t) gap * 1000);
                        }
                    const auto then = one.getProperty ("then", "end").toString();
                    if (then == "crash")
                    {
                        // the line first and the program a moment later, as macOS has it (run 51261671479): the hard order
                        ::shutdown (fd, SHUT_RDWR);
                        usleep (150000);
                        _exit (139);
                    }
                    if (then == "hang")
                    {
                        char b[16];
                        if (::recv (fd, b, sizeof (b), 0) <= 0) requests.appendText ("(hung up)\n");       // until the other end closes
                    }
                    if (then == "end") sendText (fd, "0\r\n\r\n");
                }
                else reply (fd, 404, "{}");
                ::close (fd);
            }).detach();
        }
    }
}
