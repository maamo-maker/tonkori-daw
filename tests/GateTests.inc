// Included by EngineSelfTest.cpp (and tests/llm/quick): group 216 (Tonkori LLM, stage 2: Unplugged; docs/prompts/TONKORI-LLM.md,
// items 7 to 10). Written before the code:
//   - one gate: every connection that leaves the Mac goes through src/net/Gate; the source is read, and a connection
//     opened anywhere else fails this test (a socket file, and the interface's own mixer control, never leave the Mac)
//   - the switch: with Unplugged on, each path is asked to go out and none is let through (counted: 0); with it off, each
//     still works, against stand-ins; turned on in the middle of a transfer, the transfer ends there
//   - downloads that resume: cut at half, gone on with, checked; a wrong file thrown away; a server that will not resume
// The helper's own proof (it cannot reach the network, asked from inside) is in tests/llm/prove_engine.py and group 214.

#include "net/Gate.h"
#include "net/Fetch.h"

namespace gatetest
{
    namespace net = tonkori::net;

    /** A small web server on this machine: gives one file, whole or from where it is asked to go on, and misbehaves on request. */
    struct TinyServer : juce::Thread
    {
        juce::MemoryBlock file;
        std::atomic<int> cutAfter { -1 };                                // closes the line after this many bytes of a body, once each time it is set
        std::atomic<bool> ignoresRange { false }, missing { false };
        std::atomic<int> msPerBlock { 0 };
        int port = 0;
        juce::CriticalSection lock;
        juce::StringArray asked;                                         // each request's Range, or "whole"

        TinyServer() : juce::Thread ("tiny server")
        {
            for (port = 38471; port < 38571; ++port) if (listener.createListener (port, "127.0.0.1")) break;
            startThread();
        }
        ~TinyServer() override { signalThreadShouldExit(); listener.close(); stopThread (4000); }
        juce::String address (const juce::String& name = "file.bin") const { return "http://127.0.0.1:" + juce::String (port) + "/" + name; }
        juce::StringArray ranges() { const juce::ScopedLock sl (lock); return asked; }

        void run() override
        {
            while (! threadShouldExit())
            {
                std::unique_ptr<juce::StreamingSocket> s (listener.waitForNextConnection());
                if (s == nullptr) continue;
                juce::String head;
                char c = 0;
                while (! head.endsWith ("\r\n\r\n") && s->read (&c, 1, true) == 1) head << juce::String::charToString ((juce::juce_wchar) (juce::uint8) c);
                const auto range = head.fromFirstOccurrenceOf ("Range: bytes=", false, true).upToFirstOccurrenceOf ("-", false, false).trim();
                { const juce::ScopedLock sl (lock); asked.add (range.isEmpty() ? juce::String ("whole") : range); }
                juce::int64 from = ignoresRange ? 0 : range.getLargeIntValue();
                const auto total = (juce::int64) file.getSize();
                juce::String reply;
                if (missing || from > total) { reply << "HTTP/1.1 " << (missing ? "404 Not Found" : "416 Range Not Satisfiable") << "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"; s->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8()); continue; }
                if (from > 0) reply << "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " << from << "-" << (total - 1) << "/" << total << "\r\n";
                else          reply << "HTTP/1.1 200 OK\r\n";
                reply << "Content-Type: application/octet-stream\r\nContent-Length: " << (total - from) << "\r\nConnection: close\r\n\r\n";
                s->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
                const int cut = cutAfter.exchange (-1);
                auto left = cut >= 0 ? juce::jmin ((juce::int64) cut, total - from) : total - from;
                auto* d = static_cast<const char*> (file.getData()) + from;
                while (left > 0 && ! threadShouldExit())
                {
                    const int n = (int) juce::jmin ((juce::int64) 16384, left);
                    if (s->write (d, n) != n) break;
                    d += n; left -= n;
                    if (msPerBlock > 0) sleep (msPerBlock);
                }
            }
        }
        juce::StreamingSocket listener;
    };

    /** The source files, each with its path from src/. */
    inline std::map<juce::String, juce::String> sources()
    {
        std::map<juce::String, juce::String> all;
        const auto root = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
        for (auto& f : root.findChildFiles (juce::File::findFiles, true, "*.h;*.cpp;*.inc;*.mm;*.m;*.in"))
            if (const auto p = f.getRelativePathFrom (root).replaceCharacter ('\\', '/'); ! p.startsWith ("vendor/")) all[p] = f.loadFileAsString();
        return all;
    }

    /** What in a source file opens a connection by itself; empty when nothing does. Comments do not count. */
    inline juce::String opensByItself (juce::String text)
    {
        juce::String code;
        for (;;)                                                         // block comments out
        {
            code << text.upToFirstOccurrenceOf ("/*", false, false);
            if (! text.contains ("/*")) break;
            text = text.fromFirstOccurrenceOf ("/*", false, false).fromFirstOccurrenceOf ("*/", false, false);
        }
        juce::StringArray lines;
        for (auto& l : juce::StringArray::fromLines (code)) lines.add (l.contains ("//") && ! l.contains ("://") ? l.upToFirstOccurrenceOf ("//", false, false) : l);
        const auto all = lines.joinIntoString ("\n");
        for (auto* word : { "launchInDefaultBrowser", "StreamingSocket", "DatagramSocket", "WebInputStream", "downloadToFile", "readEntireTextStream", "readEntireBinaryStream", "readEntireXmlStream",
                            "getaddrinfo", "gethostbyname", "AF_INET", "OSCSender", "OSCReceiver", "NSURLSession", "NSURLConnection", "CFReadStreamCreateForHTTP", "nw_connection", "curl_easy", "avformat_network_init", "openURL" })
            if (all.contains (word)) return word;
        // a URL's stream (a file's has no address to go to)
        for (int at = 0; (at = all.indexOf (at, "createInputStream")) >= 0; ++at)
            if (all.substring (juce::jmax (0, at - 200), at).fromLastOccurrenceOf (";", false, false).contains ("URL")) return "a URL's createInputStream";
        // Link's library opens its own line when it is switched on: whoever switches it on has asked the gate
        if ((all.contains ("link.setEnabled (true)") || all.contains ("link.setEnabled (on)")) && ! all.contains ("mayUse (")) return "Ableton Link switched on without asking";
        return {};
    }

    inline juce::MemoryBlock bytes (int n)
    {
        juce::MemoryBlock b ((size_t) n);
        juce::Random r (n);
        for (size_t i = 0; i < b.getSize(); ++i) b[i] = (char) r.nextInt (256);
        return b;
    }

    inline void tests (const juce::File& base)
    {
        const auto dir = base.getChildFile ("gate");
        dir.deleteRecursively();
        dir.createDirectory();
        const bool before = net::unplugged();
        net::setUnplugged (false);

        // ===== one gate: the source is read
        {
            const auto all = sources();
            // the one file that opens connections; and the interface's own mixer control, whose usual address is this machine:
            // it asks the gate before it goes to any other
            const std::map<juce::String, juce::String> allowed { { "net/Gate.cpp", "the gate" }, { "hw/TotalMix.cpp", "asks" }, { "hw/TotalMix.h", "its sockets, declared" }, { "testing/Robot.inc", "a mixer of the robot's own, on this machine" },
                                                                         { "llm/helper/main.cpp", "tries to get out of its own sandbox, for the proof that it cannot" },
                                                                         { "llm/library/helper/main.cpp", "the same proof, for the library's reader" } };
            juce::StringArray outside;
            for (auto& [path, text] : all)
                if (allowed.count (path) == 0)
                    if (const auto what = opensByItself (text); what.isNotEmpty()) outside.add (path + ": " + what);
            check (all.size() > 150 && outside.isEmpty(), "One gate: in " + juce::String ((int) all.size()) + " source files, nothing opens a connection but the gate " + outside.joinIntoString ("; "));
            check (all.count ("net/Gate.cpp") > 0 && opensByItself (all.at ("net/Gate.cpp")).isNotEmpty(), "One gate: and the gate does (this reader sees it)");
            check (opensByItself ("auto s = juce::URL (x)\n   .createInputStream (o);").isNotEmpty() && opensByItself ("link.setEnabled (true);").isNotEmpty() && opensByItself ("juce::URL (x).launchInDefaultBrowser();").isNotEmpty()
                   && opensByItself ("// launchInDefaultBrowser\nauto in = file.createInputStream();").isEmpty(), "One gate: this reader catches each way of going round it, and not a file's own stream or a comment");
            const auto mixer = all.count ("hw/TotalMix.cpp") > 0 ? all.at ("hw/TotalMix.cpp") : juce::String();
            const auto asks = mixer.indexOf ("net::isThisMac (s.host)"), opens = mixer.indexOf ("std::make_unique<juce::DatagramSocket>");
            check (asks > 0 && opens > asks, "One gate: the interface's mixer control asks before it opens its line, unless the mixer is on this Mac");
            check (net::isThisMac ("127.0.0.1") && net::isThisMac ("localhost") && ! net::isThisMac ("192.168.1.20") && ! net::isThisMac ("127.example.org") && ! net::isThisMac ("studio.local"), "One gate: and knows this Mac's own address from another's");
        }

        // ===== the switch: every path asked, none let out
        {
            const std::vector<net::What> every { net::What::claude, net::What::speechModel, net::What::stemModel, net::What::llmModel, net::What::library, net::What::webPage, net::What::link, net::What::mixer, net::What::sounds };
            int opened = 0, browsed = 0;
            net::StandIns si;
            si.open = [&opened] (const juce::URL&, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { ++opened; return std::make_unique<juce::MemoryInputStream> ("hello", 5, true); };
            si.browse = [&browsed] (const juce::URL&) { ++browsed; return true; };
            net::setStandIns (si);

            net::setUnplugged (true);
            auto c0 = net::counts();
            juce::StringArray why;
            int came = 0;
            for (auto w : every)
            {
                juce::String no;
                if (w == net::What::webPage) came += net::browse ("https://example.org", no) ? 1 : 0;
                else if (w == net::What::link || w == net::What::mixer) came += net::mayUse (w, no) ? 1 : 0;
                else came += net::open (w, juce::URL ("https://example.org"), juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress), no) != nullptr ? 1 : 0;
                why.addIfNotAlreadyThere (no);
            }
            auto c1 = net::counts();
            check (came == 0 && opened == 0 && browsed == 0 && c1.asked - c0.asked == 9 && c1.letOut - c0.letOut == 0, "Unplugged: nine paths asked to go out, " + juce::String (c1.letOut - c0.letOut) + " let through");
            bool said = why.size() == 9;
            for (auto& w : why) said = said && w.contains ("Unplugged is on") && w.contains ("Settings > AI");
            check (said, "Unplugged: each says why it is off (" + why[0] + ")");

            net::setUnplugged (false);
            c0 = net::counts();
            came = 0;
            for (auto w : every)
            {
                juce::String no;
                if (w == net::What::webPage) came += net::browse ("https://example.org", no) ? 1 : 0;
                else if (w == net::What::link || w == net::What::mixer) came += net::mayUse (w, no) ? 1 : 0;
                else if (auto in = net::open (w, juce::URL ("https://example.org"), juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress), no)) came += in->readEntireStreamAsString() == "hello" ? 1 : 0;
            }
            c1 = net::counts();
            check (came == 9 && opened == 6 && browsed == 1 && c1.letOut - c0.letOut == 9, "Plugged in: each of the nine works as before");

            // turned on in the middle: what is open ends there
            si.open = [] (const juce::URL&, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { return std::make_unique<juce::MemoryInputStream> (bytes (100000), true); };
            net::setStandIns (si);
            juce::String no;
            auto in = net::open (net::What::llmModel, juce::URL ("https://example.org"), juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress), no);
            char b[1000];
            const int first = in != nullptr ? in->read (b, 1000) : 0;
            net::setUnplugged (true);
            const int after = in != nullptr ? in->read (b, 1000) : 1;
            check (first == 1000 && after <= 0 && in->isExhausted(), "Unplugged: turned on in the middle of a transfer, nothing more comes in");
            net::setUnplugged (false);
            net::setStandIns ({});
        }

        // ===== it stays on across launches
        {
            juce::PropertiesFile::Options o;
            o.millisecondsBeforeSaving = -1;
            juce::PropertiesFile p (dir.getChildFile ("settings.xml"), o);
            net::loadSwitch (p);
            const bool offAtFirst = ! net::unplugged();
            net::setUnplugged (true, &p);
            p.save();
            net::setUnplugged (false);
            juce::PropertiesFile again (dir.getChildFile ("settings.xml"), o);
            net::loadSwitch (again);
            check (offAtFirst && net::unplugged(), "Unplugged: off until chosen, and it stays on across launches");
            net::setUnplugged (false);
        }

        // ===== downloads that resume
        {
            TinyServer server;
            server.file = bytes (1000000);
            net::Wanted w;
            w.what = net::What::llmModel;
            w.addresses = { server.address() };
            w.to = dir.getChildFile ("models").getChildFile ("small.gguf");
            w.bytes = (juce::int64) server.file.getSize();
            w.sha256 = juce::SHA256 (server.file).toHexString();
            w.retryMs = 10;
            const auto part = net::partOf (w.to);
            auto same = [&] { juce::MemoryBlock got; return w.to.loadFileAsData (got) && got == server.file; };

            // whole
            juce::int64 lastDone = 0; bool counted = true;
            const auto one = net::fetch (w, [&] (const net::Progress& p) { counted = counted && p.done >= lastDone && p.total == w.bytes; if (! p.checking) lastDone = p.done; return true; });
            check (one.isEmpty() && same() && ! part.exists() && counted && lastDone == w.bytes, "Download: whole, checked, and the bytes counted as they come " + one);
            w.to.deleteFile();

            // stopped by the person at half; asked again, it goes on from there
            const auto stopped = net::fetch (w, [&] (const net::Progress& p) { return p.done < 500000; });
            const auto kept = part.getSize();
            server.ranges();
            const auto rest = net::fetch (w, [] (const net::Progress&) { return true; });
            const auto asked = server.ranges();
            check (stopped == "cancelled" && kept >= 500000 && kept < w.bytes && rest.isEmpty() && same() && asked[asked.size() - 1] == juce::String (kept),
                   "Download: stopped at half (" + juce::String (kept) + " bytes), it goes on from that byte the next time, and is whole and right " + rest);
            w.to.deleteFile();

            // the line cut at half, twice: it goes on by itself
            server.cutAfter = 500000;
            int cuts = 0;
            const auto before2 = server.ranges().size();
            const auto cut = net::fetch (w, [&] (const net::Progress& p) { if (p.done >= 700000 && cuts++ == 0) server.cutAfter = 100000; return true; });
            // cut before the first byte came, though the server had answered (a Mac's system throws away what was on its way when
            // a line is cut: run 51385211048): that is a line to try again, not an address where nobody is
            {
                net::StandIns si;
                int opened = 0;
                si.open = [&] (const juce::URL&, const juce::URL::InputStreamOptions& o) -> std::unique_ptr<juce::InputStream>
                {
                    if (auto* st = o.getStatusCode()) *st = 200;
                    struct Nothing : juce::MemoryInputStream { using juce::MemoryInputStream::MemoryInputStream; juce::int64 getTotalLength() override { return 1000000; } int read (void*, int) override { return 0; } };
                    if (++opened <= 2) return std::make_unique<Nothing> ("", 0, true);
                    return std::make_unique<juce::MemoryInputStream> (server.file, true);
                };
                net::setStandIns (si);
                auto w2 = w; w2.to = w.to.getSiblingFile ("cut-at-once.gguf");
                const auto atOnce = net::fetch (w2, {});
                net::setStandIns ({});
                check (atOnce.isEmpty() && opened == 3 && w2.to.getSize() == w.bytes, "Download: the line cut before its first byte, twice, it goes on too (" + juce::String (opened) + " connections) " + atOnce);
                w2.to.deleteFile();
            }
            check (cut.isEmpty() && same() && server.ranges().size() - before2 >= 2, "Download: the line cut in the middle, it goes on by itself (" + juce::String (server.ranges().size() - before2) + " connections) " + cut);
            w.to.deleteFile();

            // a server that will not go on from the middle: from the start, and still right
            net::fetch (w, [] (const net::Progress& p) { return p.done < 300000; });
            server.ignoresRange = true;
            const auto fresh = net::fetch (w, [] (const net::Progress&) { return true; });
            server.ignoresRange = false;
            check (fresh.isEmpty() && same(), "Download: from a server that will not resume, it starts again and is right " + fresh);
            w.to.deleteFile();

            // a wrong file; a part of another file under the same name
            auto wrong = w;
            wrong.sha256 = juce::String::repeatedString ("0", 64);
            const auto no = net::fetch (wrong, [] (const net::Progress&) { return true; });
            check (no.contains ("SHA-256") && ! w.to.exists() && ! part.exists(), "Download: a file whose SHA-256 is not the expected one is thrown away (" + no + ")");
            part.getParentDirectory().createDirectory();
            part.replaceWithData (bytes (400000).getData(), 400000);
            const auto healed = net::fetch (w, [] (const net::Progress&) { return true; });
            check (healed.isEmpty() && same(), "Download: a part left by something else does not spoil it: found wrong at the end, it is fetched whole once more " + healed);
            w.to.deleteFile();

            // not there: the next address
            auto two = w;
            two.addresses = { "http://127.0.0.1:1/file.bin", server.address() };
            const auto second = net::fetch (two, [] (const net::Progress&) { return true; });
            check (second.isEmpty() && same(), "Download: from the second address when the first is not there " + second);
            w.to.deleteFile();
            server.missing = true;
            const auto none = net::fetch (w, [] (const net::Progress&) { return true; });
            server.missing = false;
            check (none.contains ("404") && ! w.to.exists(), "Download: nowhere, said with the reason (" + none + ")");

            // how long is left
            server.msPerBlock = 12;
            double left = -1.0;
            net::fetch (w, [&] (const net::Progress& p) { if (p.done > 400000 && p.secondsLeft > 0 && left < 0) left = p.secondsLeft; return true; });
            server.msPerBlock = 0;
            check (left > 0.05 && left < 6.0, "Download: it says how long is left (" + juce::String (left, 2) + " s, at about 1.3 MB/s with 0.6 MB to go)");
            w.to.deleteFile();

            // Unplugged
            net::setUnplugged (true);
            const auto n = server.ranges().size();
            const auto off = net::fetch (w, [] (const net::Progress&) { return true; });
            check (off.contains ("Unplugged is on") && server.ranges().size() == n && ! part.exists(), "Download: with Unplugged on it says so, and nothing is asked for");
            net::setUnplugged (false);
        }
        net::setUnplugged (before);
    }
}
