#include "Shelves.h"
#include "net/Fetch.h"
#include <TonkoriLlmData.h>

namespace tonkori::llm
{
    std::vector<ShelfRow> parseShelves (const juce::String& json)
    {
        std::vector<ShelfRow> out;
        const auto root = juce::JSON::parse (json);
        if (auto* list = root["shelves"].getArray())
            for (auto& s : *list)
            {
                ShelfRow r;
                auto of = [&s] (const char* k) { return s[k].toString(); };
                r.id = of ("id"); r.group = of ("group"); r.name = of ("name"); r.what = of ("what"); r.licence = of ("licence"); r.from = of ("from"); r.page = of ("page"); r.language = of ("language");
                r.folder = of ("folder"); r.series = of ("series"); r.link = of ("link"); r.file = of ("file"); r.sha256 = of ("sha256"); r.edition = of ("edition"); r.bytes = (juce::int64) s["bytes"];
                const auto how = of ("read");
                r.read = how == "book" ? ShelfRow::Read::book : how == "scores" ? ShelfRow::Read::scores : how == "analyses" ? ShelfRow::Read::analyses : how == "solos" ? ShelfRow::Read::solos : how == "built-in" ? ShelfRow::Read::builtIn : ShelfRow::Read::file;
                if (r.id.isNotEmpty()) out.push_back (std::move (r));
            }
        return out;
    }

    const std::vector<ShelfRow>& shelfRows()
    {
        static const auto rows = parseShelves (juce::String::fromUTF8 (TonkoriLlmData::shelves_json, TonkoriLlmData::shelves_jsonSize));
        return rows;
    }

    juce::String Shelves::editionWords (const juce::String& date)
    {
        static const char* const months[] { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
        const int m = date.substring (5, 7).getIntValue();
        return date.length() >= 7 && date[4] == '-' && m >= 1 && m <= 12 ? juce::String (months[m - 1]) + " " + date.substring (0, 4) : date;
    }

    //==============================================================================
    static juce::URL::InputStreamOptions options (juce::StringPairArray* headers, int* status, const juce::String& method = {})
    {
        auto o = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (20000).withResponseHeaders (headers).withStatusCode (status).withNumRedirectsToFollow (6)
                     .withExtraHeaders ("User-Agent: TonkoriDAW (library)");
        return method.isEmpty() ? o : o.withHttpRequestCmd (method);
    }

    juce::String Shelves::fetchText (const juce::String& address, juce::String& problem, const Cancelled& cancelled)
    {
        problem = {};
        int status = 0;
        juce::String refused;
        const auto in = net::open (net::What::library, juce::URL::createWithoutParsing (address), options (nullptr, &status), refused);
        if (refused.isNotEmpty()) { problem = refused; return {}; }
        if (in == nullptr || status >= 400) { problem = in == nullptr ? "Its publisher's site did not answer. Is this Mac online?" : "Its publisher's site answered with an error (" + juce::String (status) + ")."; return {}; }
        juce::MemoryOutputStream out;
        char room[16384];
        while (! in->isExhausted() && out.getDataSize() < 8 * 1024 * 1024)
        {
            if (cancelled && cancelled()) { problem = "cancelled"; return {}; }
            const int n = in->read (room, (int) sizeof (room));
            if (n <= 0) break;
            out.write (room, (size_t) n);
        }
        return out.toUTF8();
    }

    juce::int64 Shelves::sizeAt (const juce::String& address)
    {
        int status = 0;
        juce::StringPairArray headers;
        juce::String refused;
        const auto in = net::open (net::What::library, juce::URL::createWithoutParsing (address), options (&headers, &status, "HEAD"), refused);
        return in != nullptr && status == 200 ? headers.getValue ("Content-Length", "0").getLargeIntValue() : 0;
    }

    static bool isEdition (const juce::String& name, const juce::String& series, juce::String& date)
    {
        if (! name.startsWith (series + "_") || ! name.endsWith (".zim")) return false;
        date = name.substring (series.length() + 1, name.length() - 4);
        return date.length() >= 7 && date.length() <= 8 && date.substring (0, 4).containsOnly ("0123456789") && date[4] == '-' && date.substring (5, 7).containsOnly ("0123456789");
    }

    juce::String Shelves::newestIn (const juce::String& listing, const juce::String& series, juce::String& date)
    {
        juce::String best;
        date = {};
        for (int at = 0; (at = listing.indexOf (at, series + "_")) >= 0; ++at)
        {
            const auto name = listing.substring (at, juce::jmin (listing.length(), at + series.length() + 14)).upToFirstOccurrenceOf (".zim", true, false);
            juce::String d;
            // not the end of a longer name: "x_wikipedia_en..." is another series
            if (at > 0 && (juce::CharacterFunctions::isLetterOrDigit (listing[at - 1]) || listing[at - 1] == '_' || listing[at - 1] == '.' || listing[at - 1] == '-')) continue;
            if (isEdition (name, series, d) && d > date) { best = name; date = d; }
        }
        return best;
    }

    //==============================================================================
    juce::var Shelves::readRecord() const { const auto v = juce::JSON::parse (record()); return v.isObject() ? v : juce::var (new juce::DynamicObject()); }

    void Shelves::note (const juce::String& id, const juce::var& what)
    {
        const juce::ScopedLock sl (lock);
        auto v = readRecord();
        if (what.isVoid()) v.getDynamicObject()->removeProperty (id); else v.getDynamicObject()->setProperty (id, what);
        library().createDirectory();
        juce::TemporaryFile t (record());
        t.getFile().replaceWithText (juce::JSON::toString (v), false, false, "\n");
        t.overwriteTargetFileWithTemporary();
    }

    juce::StringArray Shelves::filesOf (const ShelfRow& r) const
    {
        juce::StringArray out;
        const auto dir = library();
        if (dir.isDirectory())
            for (const auto& e : juce::RangedDirectoryIterator (dir, false, r.series + "_*.zim", juce::File::findFiles))
            { juce::String d; if (isEdition (e.getFile().getFileName(), r.series, d)) out.add (e.getFile().getFileName()); }
        out.sort (false);
        juce::StringArray newestFirst;
        for (int i = out.size(); --i >= 0;) newestFirst.add (out[i]);
        return newestFirst;
    }

    Shelves::State Shelves::state (const ShelfRow& r) const
    {
        State s;
        if (r.read == ShelfRow::Read::builtIn) { s.here = true; s.words = "Comes with Tonkori."; return s; }
        const auto dir = library();
        if (dir == juce::File()) { s.words = "Choose the folder first."; return s; }
        juce::var mine;
        { const juce::ScopedLock sl (lock); mine = readRecord()[juce::Identifier (r.id)]; }
        if (r.isSeries())
        {
            const auto files = filesOf (r);
            for (auto& name : files)
            {
                s.file = dir.getChildFile (name);
                s.byHand = mine["file"].toString() != name;
                juce::String d; isEdition (name, r.series, d);
                s.edition = editionWords (d);
                s.here = true;
                if (! s.byHand) break;                               // the one that was checked, before one put there by hand
            }
            for (const auto& e : juce::RangedDirectoryIterator (dir, false, r.series + "_*.zim.part", juce::File::findFiles)) { juce::ignoreUnused (e); s.partly = true; }
        }
        else
        {
            s.file = dir.getChildFile (r.file);
            s.here = s.file.existsAsFile() && mine["sha256"].toString() == r.sha256;
            s.partly = net::partOf (s.file).existsAsFile();
            s.edition = r.edition;
            // its index is on this Mac: a drive that comes from another one has the file and the record, and no index here
            s.needsIndex = s.here && (! (bool) mine["indexed"] || (int) mine.getProperty ("reading", 1) < readingNow (r.id) || ! reader.indexes().contains (r.id));
        }
        s.bytes = s.here ? s.file.getSize() : 0;
        s.words = s.here ? (s.byHand ? "On the drive, put there by hand." : s.needsIndex ? "On the drive; not read in yet." : "On the drive.") : s.partly ? "Partly downloaded." : "Not on the drive.";
        if (! s.here) s.edition = {};
        return s;
    }

    std::vector<Shelves::Open> Shelves::open() const
    {
        std::vector<Open> out;
        for (auto& r : rows)
            if (const auto s = state (r); s.here && ! s.needsIndex) out.push_back ({ &r, s.file, s.edition });
        return out;
    }

    juce::String Shelves::newest (const ShelfRow& r, Edition& e, const Cancelled& cancelled) const
    {
        juce::String problem;
        if (! r.isSeries()) { e = { r.file, r.link, r.sha256, r.edition, r.bytes }; return {}; }
        const auto listing = fetchText (r.folder, problem, cancelled);
        if (problem.isNotEmpty()) return problem;
        e.name = newestIn (listing, r.series, e.date);
        if (e.name.isEmpty()) return "Its publisher does not list it any more (" + r.folder + ").";
        e.address = r.folder + e.name;
        const auto sum = fetchText (e.address + ".sha256", problem, cancelled).trim();
        if (problem == "cancelled") return problem;
        e.sha256 = sum.substring (0, 64).toLowerCase();
        if (e.sha256.length() != 64 || ! e.sha256.containsOnly ("0123456789abcdef")) return "Its publisher gives no SHA-256 for this edition yet, so it could not be checked. Try again in a few days.";
        e.bytes = sizeAt (e.address);
        return {};
    }

    juce::String Shelves::tooBig (juce::int64 more) const
    {
        const auto dir = hooks.folder();
        const auto free = hooks.freeBytes ? hooks.freeBytes (dir) : dir.getBytesFreeOnVolume();
        return free < more + 1000000000 ? "There is not enough room for it on the drive: it needs " + sizeWords (more) + " more, and " + sizeWords (free) + " is free." : juce::String();
    }

    juce::String Shelves::download (const ShelfRow& r, const Cancelled& cancelled, const Say& say, bool* already)
    {
        if (already != nullptr) *already = false;
        if (r.read == ShelfRow::Read::builtIn) return {};
        const auto root = hooks.folder();
        if (root == juce::File()) return "Choose Tonkori LLM's folder first.";
        if (! root.isDirectory()) return "The drive with Tonkori LLM's folder is not connected (" + root.getFullPathName() + ").";
        const juce::ScopedLock one (changing);
        const auto before = state (r);
        if (say) say ("Looking for the newest edition of " + r.name, -1.0);
        Edition e;
        if (const auto why = newest (r, e, cancelled); why.isNotEmpty()) return why == "cancelled" ? why : r.name + " was not downloaded: " + why;
        const auto to = library().getChildFile (e.name);
        library().createDirectory();
        if (before.here && ! before.byHand && before.file == to) { if (already != nullptr) *already = true; return before.needsIndex ? makeIndex (r, cancelled, say) : juce::String(); }
        const auto size = e.bytes > 0 ? e.bytes : r.bytes;
        const auto have = net::partOf (to).getSize();
        if (const auto why = tooBig (size - have); why.isNotEmpty()) return why;

        net::Wanted w;
        w.what = net::What::library;
        w.addresses = { e.address };
        w.to = to;
        w.bytes = e.bytes;
        w.sha256 = e.sha256;
        // another edition's half is of no use to this one
        if (r.isSeries()) for (const auto& f : juce::RangedDirectoryIterator (library(), false, r.series + "_*.zim.part", juce::File::findFiles)) if (f.getFile() != net::partOf (to)) f.getFile().deleteFile();
        const auto why = net::fetch (w, [&] (const net::Progress& p)
        {
            if (say)
            {
                const auto left = net::timeWords (p.secondsLeft);
                say ((p.checking ? "Checking " : "Downloading ") + r.name + ": " + sizeWords (p.done) + " of " + sizeWords (size) + (left.isNotEmpty() ? ", " + left + " left" : juce::String()), size > 0 ? (double) p.done / (double) size : -1.0);
            }
            return ! (cancelled && cancelled());
        });
        if (why == "cancelled") return why;
        if (why.isNotEmpty())
            return r.name + " was not downloaded: " + why + (r.isSeries() ? juce::String() : juce::String (" If its publisher has changed the file since this Tonkori was made, nothing is kept, and the next Tonkori brings the new edition."));

        auto rec = std::make_unique<juce::DynamicObject>();
        rec->setProperty ("file", e.name); rec->setProperty ("sha256", e.sha256); rec->setProperty ("edition", r.isSeries() ? editionWords (e.date) : e.date);
        rec->setProperty ("licence", r.licence); rec->setProperty ("from", r.from); rec->setProperty ("page", r.page); rec->setProperty ("got", juce::Time::getCurrentTime().toISO8601 (true));
        note (r.id, juce::var (rec.release()));
        // the old edition goes only now, and the reader lets go of it first
        if (r.isSeries()) for (auto& name : filesOf (r)) if (name != e.name) { reader.letGo (name); library().getChildFile (name).deleteFile(); }
        return r.hasIndex() ? makeIndex (r, cancelled, say) : juce::String();
    }

    juce::String Shelves::makeIndex (const ShelfRow& r, const Cancelled& cancelled, const Say& say)
    {
        const auto file = library().getChildFile (r.file);
        if (! r.hasIndex() || r.read == ShelfRow::Read::builtIn) return {};
        if (! file.existsAsFile()) return r.name + " is not on the drive.";
        ReadingOptions o;
        o.cancelled = cancelled;
        o.step = [&] (int n, int of)
        {
            if (say) say ("Reading in " + r.name + ": " + juce::String (n) + " of " + juce::String (of), of > 0 ? (double) n / of : -1.0);
            while (hooks.wait && hooks.wait() && ! (cancelled && cancelled())) { if (say) say (r.name + " waits: the session is playing from that drive.", -1.0); juce::Thread::sleep (300); }
        };
        juce::String wrong;
        std::set<juce::String> kept;
        const Put put = [&] (const Document& d) { kept.insert (d.id); wrong = reader.add (r.id, d.id, d.title, d.extra, d.pieces); return wrong.isEmpty(); };
        int leftOut = 0;
        auto why = r.read == ShelfRow::Read::book ? readBookExport (file, put, o) : r.read == ShelfRow::Read::scores ? readScoreSet (file, put, o)
                 : r.read == ShelfRow::Read::analyses ? readAnalyses (file, put, o, &leftOut) : readSolos (file, put, o);
        if (wrong.isNotEmpty()) why = wrong;
        if (why.isNotEmpty()) return why == "cancelled" ? why : r.name + " could not be read in: " + why;
        // what an earlier edition had and this one has not
        juce::String problem;
        for (auto& d : reader.contents (r.id, problem)) if (kept.count (d.doc) == 0) reader.remove (r.id, d.doc);
        const juce::ScopedLock sl (lock);
        auto rec = readRecord()[juce::Identifier (r.id)];
        if (auto* o2 = rec.getDynamicObject()) { o2->setProperty ("indexed", true); o2->setProperty ("reading", readingNow (r.id)); o2->setProperty ("documents", (int) kept.size()); if (leftOut > 0) o2->setProperty ("leftOut", leftOut); note (r.id, rec); }
        return {};
    }

    juce::String Shelves::remove (const ShelfRow& r)
    {
        const juce::ScopedLock one (changing);
        juce::StringArray names;
        if (r.isSeries()) names = filesOf (r); else names.add (r.file);
        for (auto& n : names)
        {
            reader.letGo (n);
            const auto f = library().getChildFile (n);
            net::partOf (f).deleteFile();
            if (f.existsAsFile() && ! f.deleteFile()) return r.name + " could not be removed: the drive would not allow it.";
        }
        if (r.isSeries()) for (const auto& f : juce::RangedDirectoryIterator (library(), false, r.series + "_*.zim.part", juce::File::findFiles)) f.getFile().deleteFile();
        if (r.hasIndex()) { juce::String problem; for (auto& d : reader.contents (r.id, problem)) reader.remove (r.id, d.doc); }
        note (r.id, {});
        return {};
    }
}
