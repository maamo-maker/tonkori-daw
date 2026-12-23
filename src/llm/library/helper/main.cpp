/*  Tonkori Library: the program that reads Tonkori LLM's shelves (Contents/Helpers/Tonkori Library in the app).

    It is a program of its own, like the engine's, so that a damaged file cannot touch the session. It:

      - listens on one UNIX socket file and nothing else, and enters the system's sandbox before it opens a file: from then
        on it has no network, this Mac's own included
      - opens only what is in the folders it is given: a file is asked for by its name, never by a path, and a link that
        leads out of the folder is refused
      - reads the shelves' files with the word index each carries (libzim), and keeps the index of the small shelves (the
        owner's books, the manuals, the notebook) in a folder on the Mac's own disk (Xapian). It writes nowhere else
      - reads the drive behind everything else, and leaves when the program that started it is gone

    What it can be asked, one question to a connection, answered in JSON:
      GET  /health
      GET  /about?file=            what a shelf's file says of itself
      GET  /look?file=&words=      passages for these words, from the best pages (pages=, each=)
      GET  /page?file=&path=       one page, whole, as plain text
      POST /close?file=            lets go of a file, so that it can be replaced or its drive taken away
      POST /add?index=&doc=&title= a document's passages into a small shelf's index (the body: see addDocument)
      POST /remove?index=&doc=
      GET  /find?index=&words=     passages from a small shelf (count=, doc= for one document only)
      GET  /leaf?index=&doc=&page= one page of a document, whole
      GET  /contents?index=        its documents
    Apart from that: --make-index builds the index of Tonkori's own shelf when the app is built. */

#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#if defined (__APPLE__)
 #include <sandbox.h>
#endif

#include <xapian.h>
#include <zim/archive.h>
#include <zim/error.h>
#include <zim/item.h>
#include <zim/search.h>
#include <zim/search_iterator.h>
#include <zim/zim.h>

#include "PlainText.h"

namespace text = tonkori::llm::text;

namespace
{
    constexpr int refused = 64;                                      // EX_USAGE
    constexpr char fieldMark = '\x1f', recordMark = '\x1e';

    std::vector<std::string> shelfRoots;                             // folders with the shelves' files, read only
    std::string indexRoot;                                           // the small shelves' indexes, read and written
    std::vector<std::string> readyRoots;                             // indexes that came with the app, read only
    std::mutex reading;                                              // one thing at a time: the shelves are on one drive
    std::mutex indexing;                                             // and the small ones on another

    struct Problem { int status; std::string words; };               // what went wrong, for a person

    int refuse (const std::string& why) { std::fprintf (stderr, "Tonkori Library: not started: %s\n", why.c_str()); return refused; }

    //==============================================================================
    std::string inJson (const std::string& s)
    {
        std::string out = "\"";
        for (size_t i = 0; i < s.size();)
        {
            const auto c = text::nextLetter (s, i);
            if (c == '"') out += "\\\""; else if (c == '\\') out += "\\\\"; else if (c == '\n') out += "\\n"; else if (c == '\t') out += ' ';
            else if (c < 0x20) {} else text::addLetter (out, c);
        }
        return out + "\"";
    }

    using Values = std::map<std::string, std::string>;
    std::string unescape (const std::string& s)
    {
        std::string out;
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] == '+') out += ' ';
            else if (s[i] == '%' && i + 2 < s.size()) { out += (char) std::strtol (s.substr (i + 1, 2).c_str(), nullptr, 16); i += 2; }
            else out += s[i];
        }
        return out;
    }
    std::string value (const Values& v, const char* name) { const auto f = v.find (name); return f == v.end() ? std::string() : f->second; }
    size_t number (const Values& v, const char* name, size_t otherwise, size_t most) { const auto s = value (v, name); return s.empty() ? otherwise : std::min ((size_t) std::strtoul (s.c_str(), nullptr, 10), most); }

    /** A plain file name: nothing that could lead anywhere else. */
    bool isName (const std::string& s) { return ! s.empty() && s.size() < 200 && s[0] != '.' && s.find ('/') == std::string::npos && s.find ('\0') == std::string::npos; }

    std::string wholePath (const std::string& p) { char room[PATH_MAX]; return ::realpath (p.c_str(), room) != nullptr ? std::string (room) : std::string(); }

    /** A shelf's file, by its name, in the folders it was given. */
    std::string shelfFile (const std::string& name)
    {
        if (! isName (name)) throw Problem { 400, "That is not a file's name." };
        for (auto& root : shelfRoots)
        {
            const auto top = wholePath (root), whole = wholePath (root + "/" + name);
            if (top.empty() || whole.empty()) continue;
            if (whole.compare (0, top.size() + 1, top + "/") != 0) throw Problem { 403, "That file is not in the library's folder." };
            struct stat st {};
            if (::stat (whole.c_str(), &st) == 0 && S_ISREG (st.st_mode)) return whole;
        }
        throw Problem { 404, "That file is not in the library." };
    }

    //==============================================================================
    struct Opened { std::unique_ptr<zim::Archive> archive; std::unique_ptr<zim::Searcher> searcher; double seconds = 0; time_t changed = 0; long long bytes = 0; };
    std::map<std::string, Opened> open;

    double secondsNow() { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

    Opened& archive (const std::string& name)
    {
        const auto path = shelfFile (name);
        struct stat st {};
        ::stat (path.c_str(), &st);
        auto f = open.find (path);
        if (f != open.end() && f->second.changed == st.st_mtime && f->second.bytes == (long long) st.st_size) return f->second;
        if (f != open.end()) open.erase (f);
        try
        {
            Opened o;
            const auto began = secondsNow();
            // nothing is read ahead: on a spinning drive every read ahead is one more wait before the first answer
            o.archive = std::make_unique<zim::Archive> (path, zim::OpenConfig().preloadXapianDb (false).preloadDirentRanges (0));
            o.changed = st.st_mtime; o.bytes = (long long) st.st_size;
            o.seconds = secondsNow() - began;
            return open[path] = std::move (o);
        }
        catch (const std::exception& e)
        {
            std::fprintf (stderr, "Tonkori Library: %s: %s\n", name.c_str(), e.what());
            throw Problem { 422, "This file is damaged or not whole, and was not opened. Remove it and download it again." };
        }
    }

    std::string metadata (const zim::Archive& a, const char* key)
    {
        try { return a.getMetadata (key); } catch (const std::exception&) { return {}; }
    }

    /** "oeuvre" is written "œuvre" in the index, and is not found otherwise: the other spelling, or nothing. */
    std::string otherSpelling (const std::string& s)
    {
        std::string out = s;
        const auto swap = [&out] (const std::string& a, const std::string& b) { int did = 0; for (size_t at = 0; (at = out.find (a, at)) != std::string::npos; at += b.size()) { out.replace (at, a.size(), b); ++did; } return did; };
        if (swap ("œ", "oe") + swap ("Œ", "Oe") + swap ("æ", "ae") + swap ("Æ", "Ae") > 0) return out;
        bool did = false;
        for (auto* root : { "oeuvre", "coeur", "choeur", "soeur", "oeil", "voeu", "noeud", "moeurs", "boeuf", "manoeuvre", "oeuf" })
        {
            std::string with = root;
            with.replace (with.find ("oe"), 2, "œ");
            did = swap (root, with) || did;
            std::string big = root, bigWith = with;
            if (big[0] == 'o') { big[0] = 'O'; bigWith = "Œ" + with.substr (std::strlen ("œ")); } else { big[0] = (char) std::toupper (big[0]); bigWith[0] = big[0]; }
            did = swap (big, bigWith) || did;
        }
        return did ? out : std::string();
    }

    std::vector<std::string> wordsThatCount (const std::string& asked)
    {
        std::vector<std::string> out;
        for (auto& w : text::words (asked))
            if (! text::isSmallWord (w.folded)) { const auto as = asked.substr (w.from, w.to - w.from); if (std::find (out.begin(), out.end(), as) == out.end()) out.push_back (as); }
        return out;
    }
    std::string joined (const std::vector<std::string>& v, size_t n) { std::string s; for (size_t i = 0; i < std::min (n, v.size()); ++i) s += (i ? " " : "") + v[i]; return s; }

    /** The pages for these words, best first: the page of that very title, then the index's own order with every word, then
        with the last words left out while there is too little, then without one word at a time. */
    std::vector<std::pair<std::string, std::string>> pagesFor (Opened& o, const std::string& asked, size_t count)
    {
        std::vector<std::pair<std::string, std::string>> out;        // path, title
        const auto add = [&] (const std::string& path, const std::string& title) { for (auto& p : out) if (p.first == path) return; out.push_back ({ path, title }); };
        auto& a = *o.archive;
        auto byTitle = [&] (std::string t)
        {
            try { const auto item = a.getEntryByTitle (t).getItem (true); if (item.getMimetype().compare (0, 9, "text/html") == 0) { add (item.getPath(), item.getTitle()); return true; } }
            catch (const std::exception&) {}
            return false;
        };
        auto trimmed = asked;
        while (! trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '?' || trimmed.back() == '.')) trimmed.pop_back();
        if (trimmed.size() < 80 && ! byTitle (trimmed) && ! trimmed.empty() && std::islower ((unsigned char) trimmed[0])) { trimmed[0] = (char) std::toupper ((unsigned char) trimmed[0]); byTitle (trimmed); }

        if (! a.hasFulltextIndex()) return out;
        if (o.searcher == nullptr) o.searcher = std::make_unique<zim::Searcher> (a);
        const auto search = [&] (const std::string& q)
        {
            if (q.empty()) return;
            const auto s = o.searcher->search (zim::Query (q));
            const auto results = s.getResults (0, (int) count);
            for (auto it = results.begin(); it != results.end() && out.size() < count + 2; ++it) add (it.getPath(), it.getTitle());
        };
        const auto want = wordsThatCount (asked);
        for (size_t n = want.size(); n > 0; --n)
        {
            const auto q = joined (want, n);
            search (q);
            if (const auto other = otherSpelling (q); ! other.empty()) search (other);
            if (out.size() >= std::min<size_t> (count, 3) || n <= 2 || want.size() - n >= 3) break;
        }
        // one word that no page has ("who wrote ...") must not hide the page: each is left out in turn, then the longest is tried alone
        if (out.empty() && want.size() >= 2)
        {
            for (size_t leave = 0; leave < std::min<size_t> (want.size(), 5); ++leave)
            {
                std::vector<std::string> rest;
                for (size_t i = 0; i < want.size(); ++i) if (i != leave) rest.push_back (want[i]);
                search (joined (rest, 6));
            }
            if (out.empty()) search (*std::max_element (want.begin(), want.end(), [] (const std::string& x, const std::string& y) { return x.size() < y.size(); }));
        }
        if (out.size() > count) out.resize (count);
        return out;
    }

    std::string plainPage (const zim::Archive& a, const std::string& path, std::string& title, std::string& where)
    {
        try
        {
            const auto entry = a.getEntryByPath (path);
            const auto item = entry.getItem (true);
            title = item.getTitle(); where = item.getPath();
            const auto mime = item.getMimetype();
            if (item.getSize() > 64u * 1024u * 1024u) throw Problem { 413, "That page is too long to read." };
            const std::string data = item.getData();
            if (mime.compare (0, 9, "text/html") == 0 || mime.find ("xhtml") != std::string::npos) return text::fromHtml (data);
            if (mime.compare (0, 5, "text/") == 0) return data;
            throw Problem { 415, "That is a picture or a sound, not a page." };
        }
        catch (const zim::EntryNotFound&) { throw Problem { 404, "That page is not in this edition." }; }
        catch (const Problem&) { throw; }
        catch (const std::exception& e)
        {
            std::fprintf (stderr, "Tonkori Library: %s: %s\n", path.c_str(), e.what());
            throw Problem { 422, "This page could not be read: the file is damaged there. Remove it and download it again." };
        }
    }

    std::string about (const Values& v)
    {
        auto& o = archive (value (v, "file"));
        const auto& a = *o.archive;
        std::ostringstream s;
        s << "{\"ok\":true,\"title\":" << inJson (metadata (a, "Title")) << ",\"name\":" << inJson (metadata (a, "Name")) << ",\"date\":" << inJson (metadata (a, "Date"))
          << ",\"licence\":" << inJson (metadata (a, "License")) << ",\"language\":" << inJson (metadata (a, "Language")) << ",\"publisher\":" << inJson (metadata (a, "Publisher"))
          << ",\"entries\":" << a.getEntryCount() << ",\"index\":" << (a.hasFulltextIndex() ? "true" : "false") << ",\"openSeconds\":" << o.seconds << "}";
        return s.str();
    }

    void writePassage (std::ostream& s, const text::Passage& p, const std::string& title, const std::string& at, const char* key)
    {
        s << "{\"" << key << "\":" << inJson (at) << ",\"title\":" << inJson (title) << ",\"page\":" << p.page << ",\"heading\":" << inJson (p.heading) << ",\"from\":" << p.from << ",\"score\":" << p.score << ",\"text\":" << inJson (p.text) << "}";
    }

    std::string look (const Values& v)
    {
        const auto began = secondsNow();
        auto& o = archive (value (v, "file"));
        const auto asked = value (v, "words");
        const size_t each = number (v, "each", 2, 8);
        std::ostringstream s;
        s << "{\"ok\":true,\"date\":" << inJson (metadata (*o.archive, "Date")) << ",\"found\":[";
        bool first = true;
        int unread = 0;
        for (auto& p : pagesFor (o, asked, number (v, "pages", 5, 20)))
        {
            std::string title, where, plain;
            try { plain = plainPage (*o.archive, p.first, title, where); }
            catch (const Problem& e) { ++unread; continue; }         // one bad page does not hide the others
            if (title.empty()) title = p.second;
            // the title counts as said in every passage: asked for "Boléro 1928", the page Boléro need not repeat its name
            for (auto& passage : text::best (text::passages (plain), asked, each)) { s << (first ? "" : ","); first = false; writePassage (s, passage, title, where, "path"); }
        }
        s << "],\"unread\":" << unread << ",\"seconds\":" << secondsNow() - began << "}";
        return s.str();
    }

    std::string page (const Values& v)
    {
        auto& o = archive (value (v, "file"));
        std::string title, where;
        const auto plain = plainPage (*o.archive, value (v, "path"), title, where);
        return "{\"ok\":true,\"title\":" + inJson (title) + ",\"path\":" + inJson (where) + ",\"text\":" + inJson (plain) + "}";
    }

    std::string letGo (const Values& v)
    {
        const auto name = value (v, "file");
        for (auto it = open.begin(); it != open.end();)
            it = name.empty() || it->first.substr (it->first.rfind ('/') + 1) == name ? open.erase (it) : std::next (it);
        return "{\"ok\":true}";
    }

    //==============================================================================
    // the small shelves: one index each, one document a passage. Every passage is indexed twice, by the stems of English
    // and of French, so that a question in either finds a page in either form of its words
    std::string indexFolder (const std::string& name, bool toWrite)
    {
        for (char c : name) if (! std::isalnum ((unsigned char) c) && c != '-') throw Problem { 400, "That is not an index's name." };
        if (name.empty()) throw Problem { 400, "No index was named." };
        if (! indexRoot.empty())
        {
            const auto here = indexRoot + "/" + name;
            if (toWrite || ::access (here.c_str(), F_OK) == 0) return here;
        }
        for (auto& r : readyRoots) if (::access ((r + "/" + name).c_str(), F_OK) == 0) return r + "/" + name;
        throw Problem { 404, "There is nothing on that shelf yet." };
    }

    std::string idTerm (const std::string& doc) { return "Q" + (doc.size() < 200 ? doc : doc.substr (0, 200)); }

    void indexText (Xapian::Document& d, const std::string& t, int weight)
    {
        const auto folded = text::fold (t);
        Xapian::TermGenerator g;
        g.set_document (d);
        g.set_stemming_strategy (Xapian::TermGenerator::STEM_ALL);
        g.set_stemmer (Xapian::Stem ("en")); g.index_text_without_positions (folded, (Xapian::termcount) weight, "XE");
        g.set_stemmer (Xapian::Stem ("fr")); g.index_text_without_positions (folded, (Xapian::termcount) weight, "XF");
    }

    /** The body: records, each `page US heading US text`, set apart by RS. Put in whole, in place of what the document was. */
    void addDocument (Xapian::WritableDatabase& db, const std::string& doc, const std::string& title, const std::string& extra, const std::string& body)
    {
        db.delete_document (idTerm (doc));
        int count = 0;
        for (size_t from = 0; from < body.size();)
        {
            auto to = body.find (recordMark, from);
            if (to == std::string::npos) to = body.size();
            const auto record = body.substr (from, to - from);
            from = to + 1;
            const auto a = record.find (fieldMark), b = a == std::string::npos ? a : record.find (fieldMark, a + 1);
            if (b == std::string::npos) continue;
            const auto leaf = record.substr (0, a), heading = record.substr (a + 1, b - a - 1), words = record.substr (b + 1);
            if (words.empty()) continue;
            Xapian::Document d;
            d.set_data (doc + fieldMark + title + fieldMark + leaf + fieldMark + heading + fieldMark + words);
            indexText (d, words, 1);
            indexText (d, heading, 3);
            indexText (d, title, 1);
            d.add_boolean_term (idTerm (doc));
            d.add_boolean_term ("P" + leaf + ":" + idTerm (doc));
            d.add_value (0, Xapian::sortable_serialise (count++));
            db.add_document (d);
        }
        db.set_metadata ("doc:" + doc, title + fieldMark + std::to_string (count) + fieldMark + extra);
    }

    std::string add (const Values& v, const std::string& body)
    {
        const auto folder = indexFolder (value (v, "index"), true);
        const auto doc = value (v, "doc");
        if (doc.empty()) throw Problem { 400, "The document has no name." };
        Xapian::WritableDatabase db (folder, Xapian::DB_CREATE_OR_OPEN);
        db.begin_transaction();
        addDocument (db, doc, value (v, "title"), value (v, "extra"), body);
        db.commit_transaction();
        return "{\"ok\":true,\"passages\":" + std::to_string (db.get_doccount()) + "}";
    }

    std::string takeAway (const Values& v)
    {
        const auto folder = indexFolder (value (v, "index"), true);
        if (::access (folder.c_str(), F_OK) == 0)
        {
            Xapian::WritableDatabase db (folder, Xapian::DB_OPEN);
            db.delete_document (idTerm (value (v, "doc")));
            db.set_metadata ("doc:" + value (v, "doc"), "");
            db.commit();
        }
        return "{\"ok\":true}";
    }

    std::vector<std::string> fields (const std::string& s, size_t n)
    {
        std::vector<std::string> out;
        size_t from = 0;
        while (out.size() + 1 < n) { const auto to = s.find (fieldMark, from); if (to == std::string::npos) break; out.push_back (s.substr (from, to - from)); from = to + 1; }
        out.push_back (s.substr (from));
        out.resize (n);
        return out;
    }

    /** One passage of a small shelf, as every answer about them gives it. */
    void writeStored (std::ostream& s, const Xapian::Document& d, Xapian::docid id, double score)
    {
        const auto f = fields (d.get_data(), 5);
        text::Passage p;
        p.page = std::atoi (f[2].c_str()); p.heading = f[3]; p.text = f[4]; p.score = score;
        p.from = (size_t) Xapian::sortable_unserialise (d.get_value (0));
        s << "{\"id\":" << id << ",\"passage\":";
        writePassage (s, p, f[1], f[0], "doc");
        s << "}";
    }

    /** The passages after a number, in order: how the app goes through a shelf once, for its meaning index. */
    std::string every (const Values& v)
    {
        Xapian::Database db (indexFolder (value (v, "index"), false));
        const auto after = (Xapian::docid) number (v, "after", 0, 4000000000u);
        const auto count = number (v, "count", 32, 256);
        std::ostringstream s;
        s << "{\"ok\":true,\"uuid\":" << inJson (db.get_uuid()) << ",\"passages\":" << db.get_doccount() << ",\"last\":" << db.get_lastdocid() << ",\"found\":[";
        size_t n = 0;
        for (auto it = db.postlist_begin (""); it != db.postlist_end ("") && n < count; ++it)
        {
            if (n == 0 && *it <= after) { it.skip_to (after + 1); if (it == db.postlist_end ("")) break; }
            s << (n == 0 ? "" : ",");
            writeStored (s, db.get_document (*it), *it, 0);
            ++n;
        }
        s << "]}";
        return s.str();
    }

    /** These ones, by number; those that are gone are left out. */
    std::string these (const Values& v)
    {
        Xapian::Database db (indexFolder (value (v, "index"), false));
        std::ostringstream s;
        s << "{\"ok\":true,\"uuid\":" << inJson (db.get_uuid()) << ",\"found\":[";
        std::istringstream ids (value (v, "ids"));
        bool first = true;
        int n = 0;
        for (std::string one; std::getline (ids, one, ',') && n < 256; ++n)
        {
            const auto id = (Xapian::docid) std::strtoul (one.c_str(), nullptr, 10);
            if (id == 0) continue;
            try { const auto d = db.get_document (id); s << (first ? "" : ","); first = false; writeStored (s, d, id, 0); }
            catch (const Xapian::DocNotFoundError&) {}
        }
        s << "]}";
        return s.str();
    }

    std::string find (const Values& v)
    {
        Xapian::Database db (indexFolder (value (v, "index"), false));
        const auto asked = value (v, "words"), only = value (v, "doc");
        std::vector<Xapian::Query> any;
        const Xapian::Stem en ("en"), fr ("fr");
        for (auto& w : text::words (asked))
            if (! text::isSmallWord (w.folded))
                // one word, whichever language's ending it lost. (Not OP_MAX: under an OR it reads through a null pointer in 1.4.33
                // once one side of the OR runs out, MaxPostList::recalc_maxweight; the group's test asks 300 questions that did.)
                any.push_back (Xapian::Query (Xapian::Query::OP_SYNONYM, Xapian::Query ("XE" + en (w.folded)), Xapian::Query ("XF" + fr (w.folded))));
        std::ostringstream s;
        s << "{\"ok\":true,\"found\":[";
        if (! any.empty())
        {
            Xapian::Query q (Xapian::Query::OP_OR, any.begin(), any.end());
            if (! only.empty()) q = Xapian::Query (Xapian::Query::OP_FILTER, q, Xapian::Query (idTerm (only)));
            Xapian::Enquire e (db);
            e.set_query (q);
            const auto m = e.get_mset (0, (Xapian::doccount) number (v, "count", 8, 200));
            bool first = true;
            for (auto it = m.begin(); it != m.end(); ++it) { s << (first ? "" : ","); first = false; writeStored (s, it.get_document(), *it, it.get_weight()); }
        }
        s << "]}";
        return s.str();
    }

    std::string leaf (const Values& v)
    {
        Xapian::Database db (indexFolder (value (v, "index"), false));
        const auto doc = value (v, "doc"), which = value (v, "page");
        Xapian::Enquire e (db);
        e.set_query (Xapian::Query (which.empty() ? idTerm (doc) : "P" + which + ":" + idTerm (doc)));
        e.set_weighting_scheme (Xapian::BoolWeight());
        e.set_sort_by_value (0, false);
        std::string all, heading, title;
        const auto m = e.get_mset (0, 4000);
        for (auto it = m.begin(); it != m.end(); ++it)
        {
            const auto f = fields (it.get_document().get_data(), 5);
            title = f[1];
            if (f[3] != heading && ! f[3].empty()) { heading = f[3]; all += (all.empty() ? "" : "\n") + std::string (text::headingMark) + heading + "\n"; }
            all += f[4] + "\n";
        }
        if (m.empty()) throw Problem { 404, "That page is not on the shelf any more." };
        return "{\"ok\":true,\"title\":" + inJson (title) + ",\"text\":" + inJson (all) + "}";
    }

    std::string contents (const Values& v)
    {
        std::ostringstream s;
        s << "{\"ok\":true,\"documents\":[";
        try
        {
            Xapian::Database db (indexFolder (value (v, "index"), false));
            bool first = true;
            for (auto k = db.metadata_keys_begin ("doc:"); k != db.metadata_keys_end ("doc:"); ++k)
            {
                const auto f = fields (db.get_metadata (*k), 3);
                s << (first ? "" : ",") << "{\"doc\":" << inJson ((*k).substr (4)) << ",\"title\":" << inJson (f[0]) << ",\"passages\":" << (f[1].empty() ? "0" : f[1]) << ",\"extra\":" << inJson (f[2]) << "}";
                first = false;
            }
        }
        catch (const Problem& p) { if (p.status != 404) throw; }     // nothing on it yet is an empty shelf
        s << "]}";
        return s.str();
    }

    //==============================================================================
    /** Tonkori's own shelf, made when the app is built: Markdown files, each a document, its headings kept. */
    int makeIndex (const std::string& folder, const std::vector<std::string>& files)
    {
        Xapian::WritableDatabase db (folder, Xapian::DB_CREATE_OR_OVERWRITE);
        int made = 0;
        for (auto& path : files)
        {
            std::ifstream in (path);
            if (! in) { std::fprintf (stderr, "%s could not be read\n", path.c_str()); return 1; }
            std::string line, plain, title;
            bool code = false;
            while (std::getline (in, line))
            {
                if (line.compare (0, 3, "```") == 0) { code = ! code; continue; }
                size_t marks = 0;
                while (marks < line.size() && line[marks] == '#') ++marks;
                if (! code && marks > 0 && marks < line.size() && line[marks] == ' ')
                {
                    if (title.empty() && marks == 1) title = line.substr (2);
                    plain += std::string ("\n") + text::headingMark + line.substr (marks + 1) + "\n";
                    continue;
                }
                std::string l;
                for (size_t i = 0; i < line.size(); ++i)
                {
                    if (line[i] == '*' || line[i] == '`') continue;
                    if (line[i] == '!' && i + 1 < line.size() && line[i + 1] == '[') { const auto e = line.find (')', i); i = e == std::string::npos ? line.size() : e; continue; }
                    if (line[i] == ']' && i + 1 < line.size() && line[i + 1] == '(') { const auto e = line.find (')', i); if (e != std::string::npos) { i = e; continue; } }
                    if (line[i] == '[') continue;
                    l += line[i];
                }
                plain += l + "\n";
            }
            const auto name = path.substr (path.rfind ('/') + 1);
            if (title.empty()) title = name;
            std::string body;
            for (auto& p : text::passages (plain)) body += std::string ("0") + fieldMark + p.heading + fieldMark + p.text + recordMark;
            addDocument (db, name, title, "", body);
            ++made;
        }
        db.commit();
        std::printf ("%d documents, %u passages\n", made, db.get_doccount());
        return made > 0 ? 0 : 1;
    }

    //==============================================================================
    bool enterSandbox()
    {
       #if defined (__APPLE__)
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        char* why = nullptr;
        if (sandbox_init (kSBXProfileNoInternet, SANDBOX_NAMED, &why) == 0) { std::fprintf (stderr, "Tonkori Library: sandbox: entered, no network\n"); return true; }
        std::fprintf (stderr, "Tonkori Library: sandbox: not entered: %s\n", why != nullptr ? why : "no reason given");
        if (why != nullptr) sandbox_free_error (why);
        #pragma clang diagnostic pop
       #else
        std::fprintf (stderr, "Tonkori Library: sandbox: none on this system\n");
       #endif
        return false;
    }

    int tryNetwork (const std::string& address, int port)
    {
        const int s = ::socket (AF_INET, SOCK_STREAM, 0);
        int result = -1, reason = errno;
        if (s >= 0)
        {
            sockaddr_in a {};
            a.sin_family = AF_INET;
            a.sin_port = htons ((unsigned short) port);
            inet_pton (AF_INET, address.c_str(), &a.sin_addr);
            result = ::connect (s, reinterpret_cast<sockaddr*> (&a), sizeof (a));
            reason = errno;
            ::close (s);
        }
        std::printf ("%s\n", result == 0 ? "connected" : std::strerror (reason));
        return result == 0 ? 1 : 0;
    }

    bool sandboxed = false;

    std::string answer (const std::string& method, const std::string& path, const Values& v, const std::string& body)
    {
        if (path == "/health") return std::string ("{\"ok\":true,\"sandbox\":") + (sandboxed ? "true" : "false") + "}";
        // the small shelves are on the Mac's own disk: they do not wait for an encyclopedia on a slow drive
        const bool small = path == "/find" || path == "/leaf" || path == "/contents" || path == "/every" || path == "/these" || path == "/add" || path == "/remove";
        const std::lock_guard<std::mutex> one (small ? indexing : reading);
        if (method == "GET")
        {
            if (path == "/every") return every (v);
            if (path == "/these") return these (v);
            if (path == "/about") return about (v);
            if (path == "/look") return look (v);
            if (path == "/page") return page (v);
            if (path == "/find") return find (v);
            if (path == "/leaf") return leaf (v);
            if (path == "/contents") return contents (v);
        }
        else if (method == "POST")
        {
            if (path == "/close") return letGo (v);
            if (path == "/add") return add (v, body);
            if (path == "/remove") return takeAway (v);
        }
        throw Problem { 404, "It does not know that question." };
    }

    void serve (int c)
    {
        std::string in;
        char room[65536];
        size_t head = std::string::npos;
        while (head == std::string::npos && in.size() < 1u << 20)
        {
            const auto n = ::read (c, room, sizeof (room));
            if (n <= 0) { ::close (c); return; }
            in.append (room, (size_t) n);
            head = in.find ("\r\n\r\n");
        }
        if (head == std::string::npos) { ::close (c); return; }
        std::string top = in.substr (0, head), body = in.substr (head + 4);
        std::string lower = top;
        std::transform (lower.begin(), lower.end(), lower.begin(), [] (unsigned char ch) { return (char) std::tolower (ch); });
        size_t length = 0;
        if (const auto at = lower.find ("content-length:"); at != std::string::npos) length = std::strtoul (lower.c_str() + at + 15, nullptr, 10);
        if (length > 256u << 20) { ::close (c); return; }
        while (body.size() < length) { const auto n = ::read (c, room, sizeof (room)); if (n <= 0) break; body.append (room, (size_t) n); }

        std::istringstream line (top.substr (0, top.find ("\r\n")));
        std::string method, target;
        line >> method >> target;
        const auto q = target.find ('?');
        Values v;
        if (q != std::string::npos)
        {
            std::istringstream parts (target.substr (q + 1));
            for (std::string part; std::getline (parts, part, '&');)
                if (const auto e = part.find ('='); e != std::string::npos) v[part.substr (0, e)] = unescape (part.substr (e + 1));
        }
        int status = 200;
        std::string out;
        try { out = answer (method, target.substr (0, q), v, body); }
        catch (const Problem& p) { status = p.status; out = "{\"ok\":false,\"why\":" + inJson (p.words) + "}"; }
        catch (const Xapian::Error& e)
        {
            std::fprintf (stderr, "Tonkori Library: index: %s\n", e.get_description().c_str());
            const std::string kind = e.get_type();
            status = 500;
            // a full disk or an index in use is not a damaged one: it is not made again for that
            if (kind != "DatabaseCorruptError" && kind != "DatabaseOpeningError" && kind != "DatabaseVersionError" && kind != "DatabaseNotFoundError") out = "{\"ok\":false,\"why\":" + inJson ("This shelf's index could not be used just now (" + kind + "). Try again.") + "}";
            else out = "{\"ok\":false,\"index\":true,\"why\":\"This shelf's index is damaged. It is made again from its files.\"}";
        }
        catch (const std::exception& e)
        {
            std::fprintf (stderr, "Tonkori Library: %s\n", e.what());
            status = 422; out = "{\"ok\":false,\"why\":\"This file could not be read: it is damaged. Remove it and download it again.\"}";
        }
        const auto reply = "HTTP/1.1 " + std::to_string (status) + (status == 200 ? " OK" : " No") + "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string (out.size()) + "\r\nConnection: close\r\n\r\n" + out;
        for (size_t sent = 0; sent < reply.size();) { const auto n = ::write (c, reply.data() + sent, reply.size() - sent); if (n <= 0) break; sent += (size_t) n; }
        ::close (c);
    }
}

int main (int argc, char** argv)
{
    if (argc >= 4 && std::strcmp (argv[1], "--try-network") == 0) { enterSandbox(); return tryNetwork (argv[2], std::atoi (argv[3])); }
    if (argc >= 4 && std::strcmp (argv[1], "--make-index") == 0)
    {
        try { return makeIndex (argv[2], std::vector<std::string> (argv + 3, argv + argc)); }
        catch (const Xapian::Error& e) { std::fprintf (stderr, "%s\n", e.get_description().c_str()); return 1; }
    }

    std::string host;
    long parent = 0;
    for (int i = 1; i < argc; i += 2)
    {
        const std::string name = argv[i];
        if (i + 1 >= argc) return refuse (name + " has no value");
        const std::string val = argv[i + 1];
        if (name == "--host") { if (! host.empty()) return refuse ("two addresses"); host = val; }
        else if (name == "--parent-pid") parent = std::atol (val.c_str());
        else if (name == "--shelves" || name == "--index" || name == "--ready")
        {
            if (val.empty() || val[0] != '/') return refuse ("a folder has to be a whole path");
            if (name == "--shelves") shelfRoots.push_back (val); else if (name == "--ready") readyRoots.push_back (val); else indexRoot = val;
        }
        else return refuse ("it does not take " + name);
    }
    if (host.size() < 7 || host[0] != '/' || host.compare (host.size() - 5, 5, ".sock") != 0) return refuse ("it listens on a socket file (a whole path ending in .sock), never on a network address");
    sockaddr_un a {};
    if (host.size() >= sizeof (a.sun_path)) return refuse ("the socket file's path is too long");

    sandboxed = enterSandbox();
    umask (077);
    signal (SIGPIPE, SIG_IGN);
    ::setpriority (PRIO_PROCESS, 0, 10);
   #if defined (__APPLE__)
    ::setiopolicy_np (IOPOL_TYPE_DISK, IOPOL_SCOPE_PROCESS, IOPOL_UTILITY);      // its reads wait for everyone else's
   #endif
    if (! indexRoot.empty()) ::mkdir (indexRoot.c_str(), 0700);

    const int s = ::socket (AF_UNIX, SOCK_STREAM, 0);
    a.sun_family = AF_UNIX;
    std::strcpy (a.sun_path, host.c_str());
    ::unlink (host.c_str());
    if (s < 0 || ::bind (s, reinterpret_cast<sockaddr*> (&a), sizeof (a)) != 0 || ::listen (s, 16) != 0) return refuse (std::string ("its socket file could not be made: ") + std::strerror (errno));
    std::fprintf (stderr, "Tonkori Library: ready\n");

    if (parent > 1)
        std::thread ([parent, host] { while ((long) getppid() == parent) std::this_thread::sleep_for (std::chrono::milliseconds (250)); ::unlink (host.c_str()); _exit (0); }).detach();

    for (;;)
    {
        const int c = ::accept (s, nullptr, nullptr);
        if (c < 0) { if (errno == EINTR || errno == ECONNABORTED) continue; return 1; }
        std::thread (serve, c).detach();
    }
}
