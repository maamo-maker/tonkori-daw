#include "Fetch.h"
#include "Sha256.h"

#include <deque>

namespace tonkori::net
{
    juce::String timeWords (double s)
    {
        if (s < 0.0) return {};
        const int n = juce::roundToInt (s);
        if (n < 60) return juce::String (juce::jmax (1, n)) + " s";
        if (n < 3600) return juce::String ((n + 30) / 60) + " min";
        return juce::String (n / 3600) + " h " + juce::String ((n % 3600) / 60) + " min";
    }

    namespace
    {
        /** How fast it comes, over the last ten seconds. */
        struct Pace
        {
            std::deque<std::pair<double, juce::int64>> seen;
            double secondsLeft (juce::int64 done, juce::int64 total)
            {
                const double t = juce::Time::getMillisecondCounterHiRes() / 1000.0;
                seen.emplace_back (t, done);
                while (seen.size() > 2 && t - seen.front().first > 10.0) seen.pop_front();
                const double dt = t - seen.front().first;
                const auto db = (double) (done - seen.front().second);
                return dt < 0.1 || db <= 0.0 || total <= 0 ? -1.0 : (double) (total - done) / (db / dt);
            }
        };

        enum class End { whole, cut, stopped, failed };

        /** One connection: what the part lacks, from one address. */
        End receive (const Wanted& w, const juce::URL& url, const juce::File& part, juce::int64& total, Pace& pace, const std::function<bool (const Progress&)>& step, juce::String& problem, bool& answered)
        {
            const auto have = part.getSize();
            int status = 0;
            juce::StringPairArray headers;
            juce::String refused;
            auto in = open (w.what, url, juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (20000).withNumRedirectsToFollow (8)
                                             .withStatusCode (&status).withResponseHeaders (&headers).withExtraHeaders (have > 0 ? "Range: bytes=" + juce::String (have) + "-" : juce::String()), refused);
            if (refused.isNotEmpty()) { problem = refused; return End::failed; }
            if (status == 416) { part.deleteFile(); problem = "it would not go on from where it stopped"; return End::cut; }       // the part is longer than the file: from the start
            if (in == nullptr || status >= 400) { problem = "could not reach " + url.getDomain() + (status >= 400 ? " (" + juce::String (status) + ")" : juce::String()); return status >= 400 && status < 500 ? End::failed : End::cut; }

            answered = true;
            juce::int64 at = have;
            if (have > 0)
            {
                juce::String range;
                for (auto& k : headers.getAllKeys()) if (k.equalsIgnoreCase ("Content-Range")) range = headers[k];
                const auto from = range.fromFirstOccurrenceOf ("bytes ", false, true).upToFirstOccurrenceOf ("-", false, false).trim();
                if (status != 206 || from != juce::String (have)) at = 0;                 // it sends the whole file: start over
            }
            if (const auto length = in->getTotalLength(); total <= 0 && length > 0) total = at + length;

            juce::FileOutputStream out (part);
            if (! out.openedOk()) { problem = "could not write " + part.getFullPathName(); return End::failed; }
            out.setPosition (at);
            if (at == 0) out.truncate();
            constexpr int chunk = 1 << 16;                       // a read waits until its bytes arrive, and Stop is heard only between reads
            juce::HeapBlock<char> buf (chunk);
            while (total <= 0 || at < total)
            {
                const int n = in->read (buf.getData(), chunk);
                if (n <= 0) break;
                if (! out.write (buf.getData(), (size_t) n)) { out.flush(); problem = "the disk is full"; return End::failed; }
                at += n;
                Progress p;
                p.done = at; p.total = total; p.from = url.getDomain(); p.secondsLeft = pace.secondsLeft (at, total);
                if (! step (p)) { out.flush(); return End::stopped; }
            }
            out.flush();
            if (unplugged()) { problem = whyNot (w.what); return End::failed; }
            if (total > 0 && at < total) { problem = "the line was cut at " + juce::String (at) + " of " + juce::String (total) + " bytes"; return End::cut; }
            return End::whole;
        }

        /** The file read back from the disk. */
        juce::String wrongWith (const Wanted& w, const juce::File& f, const std::function<bool (const Progress&)>& step, bool& stopped)
        {
            if (w.bytes > 0 && f.getSize() != w.bytes) return "incomplete (" + juce::String (f.getSize()) + " of " + juce::String (w.bytes) + " bytes)";
            if (w.sha256.isNotEmpty())
            {
                juce::FileInputStream in (f);
                if (! in.openedOk()) return "it could not be read back";
                Sha256 sum;
                constexpr int block = 4 << 20;
                juce::HeapBlock<char> buf (block);
                Progress p;
                p.checking = true; p.total = f.getSize();
                for (int n; (n = in.read (buf.getData(), block)) > 0;)
                {
                    sum.add (buf.getData(), (size_t) n);
                    p.done += n;
                    if (! step (p)) { stopped = true; return {}; }
                }
                if (sum.finish() != w.sha256) return "its SHA-256 is not the expected one (thrown away)";
            }
            return w.check ? w.check (f) : juce::String();
        }
    }

    juce::String fetch (const Wanted& w, const std::function<bool (const Progress&)>& given)
    {
        const std::function<bool (const Progress&)> step = given ? given : [] (const Progress&) { return true; };
        if (const auto no = whyNot (w.what); no.isNotEmpty()) return no;
        w.to.getParentDirectory().createDirectory();
        const auto part = partOf (w.to);
        juce::StringArray tried;
        for (auto& address : w.addresses)
        {
            const juce::URL url (address);
            juce::String problem;
            // a part that was here before may be of another file: found wrong at the end, the whole is fetched once more
            for (int round = 0; round < 2; ++round)
            {
                const bool wentOn = part.getSize() > 0;
                juce::int64 total = w.bytes;
                Pace pace;
                End end = End::cut;
                bool came = false;                                                        // somebody is there, even if the line was cut before the first byte: worth going on with
                for (int nothing = 0; end == End::cut && nothing < 5;)
                {
                    const auto before = part.getSize();
                    end = receive (w, url, part, total, pace, step, problem, came);
                    if (end != End::cut) break;
                    if (! came) break;                                                    // nobody there: the next address, not half a minute of trying
                    nothing = part.getSize() > before ? 0 : nothing + 1;
                    for (int waited = 0, ms = w.retryMs << juce::jmin (nothing, 4); waited < ms; waited += 50)
                    {
                        Progress p;
                        p.done = part.getSize(); p.total = total; p.from = url.getDomain();
                        if (! step (p)) return "cancelled";
                        juce::Thread::sleep (juce::jmin (50, ms));
                    }
                }
                if (end == End::stopped) return "cancelled";                              // the part stays: the next time goes on from it
                if (unplugged()) return whyNot (w.what);
                if (end != End::whole) break;
                bool stopped = false;
                problem = wrongWith (w, part, step, stopped);
                if (stopped) return "cancelled";
                if (problem.isEmpty())
                {
                    w.to.deleteFile();
                    return part.moveFileTo (w.to) ? juce::String() : "could not move it into place";
                }
                part.deleteFile();
                if (! wentOn) break;
            }
            tried.add (url.getDomain() + ": " + problem);
        }
        return tried.joinIntoString ("; ");
    }
}
