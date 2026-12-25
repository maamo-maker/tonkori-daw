#include "Reader.h"

namespace tonkori::llm
{
    juce::String Reader::makeReady (const std::function<bool()>& cancelled)
    {
        const juce::ScopedLock sl (starting);
        const auto f = folders();
        juce::StringArray args = f.firstArguments;
        for (auto& s : f.shelves) args.addArray ({ "--shelves", s.getFullPathName() });
        if (f.index != juce::File()) { f.index.createDirectory(); args.addArray ({ "--index", f.index.getFullPathName() }); }
        for (auto& r : f.ready) args.addArray ({ "--ready", r.getFullPathName() });
        const auto with = f.program.getFullPathName() + "\n" + args.joinIntoString ("\n");
        if (process.isRunning() && with == startedWith) return {};       // another folder: started again with it
        if (const auto why = process.start (f.program, args); why.isNotEmpty()) return "The library could not be opened: " + why;
        startedWith = with;
        ++starts;
        for (int i = 0; i < 400; ++i)
        {
            if (cancelled && cancelled()) return "Stopped.";
            ExchangeOptions o;
            o.silentMs = 5000;
            if (exchange (process.socketFile(), "GET", "/health", {}, o).status == 200) return {};
            if (! process.isRunning()) return "The library's reader did not start: " + process.lastLine();
            juce::Thread::sleep (25);
        }
        process.stop();
        return "The library's reader did not start in time.";
    }

    Reader::Answer Reader::ask (const juce::String& path, const std::function<bool()>& cancelled, const juce::String& body, bool post)
    {
        Answer a;
        ++asking;
        const juce::ScopeGuard done { [this] { lastAsked = juce::Time::getMillisecondCounter(); --asking; } };
        if (a.problem = makeReady (cancelled); a.problem.isNotEmpty()) return a;
        ExchangeOptions o;
        o.cancelled = cancelled;
        o.silentMs = 60000;                                          // a sleeping drive takes seconds to turn; a minute of nothing is not that
        const auto x = exchange (process.socketFile(), post || body.isNotEmpty() ? "POST" : "GET", path, body, o);
        if (x.cancelled || (cancelled && cancelled())) { a.problem = "Stopped."; return a; }
        for (int i = 0; i < 40 && ! x.whole && process.isRunning(); ++i) juce::Thread::sleep (20);
        if (! process.isRunning()) { a.problem = "The library's reader stopped unexpectedly while it read that. The session is untouched. It starts again with the next question."; return a; }
        if (x.silent) { process.stop(); a.problem = "The library's drive did not answer for a minute, so the reading was stopped."; return a; }
        a.json = juce::JSON::parse (x.text());
        if (x.status != 200)
        {
            a.problem = a.json["why"].toString().isNotEmpty() ? a.json["why"].toString() : "The library's reader did not answer.";
            a.damagedIndex = (bool) a.json["index"];
        }
        return a;
    }

    /** The same, of a small shelf: an index found damaged is thrown away there and then, so that it is made again. */
    Reader::Answer Reader::askIndex (const juce::String& index, const juce::String& path, const std::function<bool()>& cancelled, const juce::String& body, bool post)
    {
        auto a = ask (path, cancelled, body, post);
        if (a.damagedIndex) forget (index);
        return a;
    }

    void Reader::forget (const juce::String& index)
    {
        const auto dir = folders().index;
        if (dir != juce::File() && index.isNotEmpty() && index.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-")) dir.getChildFile (index).deleteRecursively();
    }

    static std::vector<Found> foundIn (const juce::var& json, const juce::String& shelf)
    {
        std::vector<Found> out;
        const auto edition = json["date"].toString();
        if (auto* list = json["found"].getArray())
            for (auto& each : *list)
            {
                const auto f = each["passage"].isObject() ? each["passage"] : each;
                Found x;
                x.id = (juce::uint32) (juce::int64) each["id"];
                x.shelf = shelf; x.edition = edition;
                x.path = f["path"].toString(); x.doc = f["doc"].toString();
                x.title = f["title"].toString(); x.heading = f["heading"].toString(); x.text = f["text"].toString();
                x.page = (int) f["page"]; x.from = (int) f["from"]; x.score = (double) f["score"];
                out.push_back (x);
            }
        return out;
    }

    std::vector<Found> Reader::look (const juce::String& shelf, const juce::File& file, const juce::String& words, int pages, int each, juce::String& problem, const std::function<bool()>& cancelled)
    {
        const auto a = ask ("/look?file=" + escaped (file.getFileName()) + "&words=" + escaped (words) + "&pages=" + juce::String (pages) + "&each=" + juce::String (each), cancelled);
        problem = a.problem;
        auto out = foundIn (a.json, shelf);
        for (auto& f : out) f.file = file.getFileName();
        return out;
    }

    std::vector<Found> Reader::find (const juce::String& index, const juce::String& words, int count, juce::String& problem, const std::function<bool()>& cancelled, const juce::String& onlyDoc)
    {
        const auto a = askIndex (index, "/find?index=" + index + "&words=" + escaped (words) + "&count=" + juce::String (count) + (onlyDoc.isNotEmpty() ? "&doc=" + escaped (onlyDoc) : juce::String()), cancelled);
        problem = a.problem;
        auto out = foundIn (a.json, index);
        for (auto& f : out) f.index = index;
        return out;
    }

    static Reader::Run runIn (const Reader::Answer& a, const juce::String& index, juce::String& problem)
    {
        problem = a.problem;
        Reader::Run r;
        r.uuid = a.json["uuid"].toString(); r.last = (juce::uint32) (juce::int64) a.json["last"]; r.passages = (int) a.json["passages"];
        r.found = foundIn (a.json, index);
        for (auto& f : r.found) f.index = index;
        return r;
    }

    Reader::Run Reader::every (const juce::String& index, juce::uint32 after, int count, juce::String& problem)
    {
        return runIn (askIndex (index, "/every?index=" + index + "&after=" + juce::String ((juce::int64) after) + "&count=" + juce::String (count)), index, problem);
    }

    Reader::Run Reader::these (const juce::String& index, const std::vector<juce::uint32>& ids, juce::String& problem)
    {
        juce::StringArray s;
        for (auto i : ids) s.add (juce::String ((juce::int64) i));
        return runIn (askIndex (index, "/these?index=" + index + "&ids=" + s.joinIntoString (",")), index, problem);
    }

    juce::StringArray Reader::indexes() const
    {
        const auto f = folders();
        juce::StringArray out;
        auto places = f.ready;
        places.insert (0, f.index);
        for (auto& p : places)
            if (p.isDirectory())
                for (const auto& e : juce::RangedDirectoryIterator (p, false, "*", juce::File::findDirectories))
                    if (e.getFile().getFileName().containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-")) out.addIfNotAlreadyThere (e.getFile().getFileName());
        return out;
    }

    juce::String Reader::wholePage (const Found& f, juce::String& title, juce::String& problem)
    {
        const auto a = f.file.isNotEmpty() ? ask ("/page?file=" + escaped (f.file) + "&path=" + escaped (f.path))
                                           : askIndex (f.index, "/leaf?index=" + f.index + "&doc=" + escaped (f.doc) + (f.page > 0 ? "&page=" + juce::String (f.page) : juce::String()));
        problem = a.problem;
        title = a.json["title"].toString();
        return a.json["text"].toString();
    }

    juce::String Reader::add (const juce::String& index, const juce::String& doc, const juce::String& title, const juce::String& extra, const std::vector<Piece>& pieces)
    {
        juce::String body;
        for (auto& p : pieces)
        {
            auto clean = [] (const juce::String& s) { return s.removeCharacters (juce::String::fromUTF8 ("\x1e\x1f")); };
            body << p.page << "\x1f" << clean (p.heading) << "\x1f" << clean (p.text) << "\x1e";
        }
        return askIndex (index, "/add?index=" + index + "&doc=" + escaped (doc) + "&title=" + escaped (title) + "&extra=" + escaped (extra), {}, body, true).problem;
    }

    juce::String Reader::remove (const juce::String& index, const juce::String& doc) { return askIndex (index, "/remove?index=" + index + "&doc=" + escaped (doc), {}, {}, true).problem; }

    std::vector<Reader::Listed> Reader::contents (const juce::String& index, juce::String& problem)
    {
        std::vector<Listed> out;
        const auto a = askIndex (index, "/contents?index=" + index);
        problem = a.problem;
        if (auto* list = a.json["documents"].getArray())
            for (auto& d : *list) out.push_back ({ d["doc"].toString(), d["title"].toString(), d["extra"].toString(), (int) d["passages"] });
        return out;
    }

    void Reader::letGo (const juce::String& fileName)
    {
        if (process.isRunning()) ask ("/close?file=" + escaped (fileName), {}, {}, true);
    }

    void Reader::stop()
    {
        const juce::ScopedLock sl (starting);
        process.stop();
        startedWith = {};
    }

    void Reader::tidy (juce::uint32 idleMs)
    {
        if (asking.load() == 0 && process.pid() > 0 && juce::Time::getMillisecondCounter() - lastAsked.load() > idleMs) stop();
    }
}
