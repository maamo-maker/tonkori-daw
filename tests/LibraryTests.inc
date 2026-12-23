// Group 207: Tonkori LLM's library (docs/prompts/TONKORI-LLM.md, items 11 to 18). Included by the engine self-test and by the
// quick test (tests/llm/quick). It uses the real reader (scripts/build-library-helper.sh), small shelves and books written for
// it (tests/llm/shelves, tests/llm/books), and a publisher that is not on any network.
// (Group 208 is another pull request's, so the whole library is in this one.)
#pragma once

#include <iostream>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#include "llm/library/Reader.h"
#include "llm/library/Reading.h"
#include "llm/library/Shelves.h"
#include "llm/library/PlainText.h"
#include "llm/library/FactCheck.h"
#include "net/Fetch.h"

namespace librarytest
{
    namespace llm = tonkori::llm;
    namespace net = tonkori::net;

    inline juce::File source() { return juce::File (TONKORI_SOURCE_DIR); }
    inline juce::File program()
    {
        const auto named = juce::SystemStats::getEnvironmentVariable ("TONKORI_LIBRARY_HELPER", {});
        return named.isNotEmpty() ? juce::File (named) : source().getChildFile ("library-helper/Tonkori Library");
    }
    inline juce::File book (const juce::String& n) { return source().getChildFile ("tests/llm/books").getChildFile (n); }
    inline juce::File smallShelf (const juce::String& n) { return source().getChildFile ("tests/llm/shelves").getChildFile (n); }

    /** The network lines a process has open. */
    inline juce::StringArray networkSockets (int pid)
    {
        juce::StringArray out;
       #if JUCE_MAC
        juce::ChildProcess p;
        p.start (juce::StringArray { "/usr/sbin/lsof", "-nP", "-a", "-p", juce::String (pid), "-i" });
        out = juce::StringArray::fromLines (p.readAllProcessOutput().trim());
        out.removeEmptyStrings();
       #else
        juce::StringArray mine;
        for (const auto& e : juce::RangedDirectoryIterator (juce::File ("/proc/" + juce::String (pid) + "/fd"), false, "*", juce::File::findFilesAndDirectories))
        { char room[256] = {}; if (::readlink (e.getFile().getFullPathName().toRawUTF8(), room, 255) > 0) mine.add (juce::String (room).fromFirstOccurrenceOf ("socket:[", false, false).upToFirstOccurrenceOf ("]", false, false)); }
        for (auto* table : { "tcp", "tcp6", "udp", "udp6" })
            for (auto& l : juce::StringArray::fromLines (juce::File ("/proc/" + juce::String (pid) + "/net/" + table).loadFileAsString()))
            { auto parts = juce::StringArray::fromTokens (l, " ", {}); parts.removeEmptyStrings(); if (parts.size() > 9 && mine.contains (parts[9])) out.add (l.trim()); }
       #endif
        return out;
    }

    /** A drive of the test's own, with Tonkori LLM's folder on it, and a Mac's disk beside it. */
    struct Room
    {
        juce::File base, drive, mac;
        std::shared_ptr<llm::Reader> reader;
        explicit Room (const juce::File& in) : base (in), drive (in.getChildFile ("drive")), mac (in.getChildFile ("mac"))
        {
            base.deleteRecursively();
            library().createDirectory(); mac.createDirectory();
            reader = std::make_shared<llm::Reader> ([this]
            {
                llm::Reader::Folders f;
                f.program = program(); f.shelves = { library() }; f.index = mac.getChildFile ("library");
                if (ready != juce::File()) f.ready = { ready };
                return f;
            });
        }
        juce::File library() const { return drive.getChildFile ("library"); }
        juce::File ready;
    };

    inline juce::String said (const std::vector<llm::Found>& f) { juce::StringArray s; for (auto& x : f) s.add (x.title + (x.page > 0 ? " p" + juce::String (x.page) : juce::String()) + " [" + x.heading + "]"); return s.joinIntoString ("; "); }
    inline juce::MemoryBlock data (const juce::File& f) { juce::MemoryBlock b; f.loadFileAsData (b); return b; }

    //==============================================================================
    /** The words: folding, pages from HTML, passages. */
    inline void textTests()
    {
        namespace t = llm::text;
        check (t::fold ("Boléro, ŒUVRE & l’élève") == "bolero oeuvre l eleve" && t::fold ("Dvořák Łódź") == "dvorak lodz", "Text: letters without their accents, a ligature as two (" + juce::String (t::fold ("Boléro, ŒUVRE & l’élève")) + ")");
        const auto p = t::fromHtml ("<html><head><title>x</title><style>a{b}</style></head><body><h2>One</h2><p>A&nbsp;b &amp; c<sup class=\"reference\">[1]</sup>.</p><table><tr><td>1</td><td>2</td></tr></table><div class=\"navbox\"><div>no</div></div><ul><li>x<li>y</ul></body></html>");
        check (p == "## One\n\nA b & c.\n\n1 | 2\n\n- x\n- y", "Text: a web page as plain text, without its styles, footnote numbers and navigation (" + juce::String (p).replace ("\n", "/") + ")");
        std::string longOne;
        for (int i = 0; i < 400; ++i) longOne += "Sentence number " + std::to_string (i) + " ends here. ";
        const auto cut = t::passages ("## A\n\nshort\n\n## B\n\n" + longOne);
        bool sizes = cut.size() > 5 && cut[0].heading == "A" && cut[1].heading == "B";
        for (auto& x : cut) sizes = sizes && x.text.size() < 2300 && ! x.text.empty();
        check (sizes, "Text: a long page is cut into " + juce::String ((int) cut.size()) + " passages under their headings, none too long");
    }

    /** Item 11: the reader. */
    inline void readerTests (const juce::File& dir)
    {
        Room r (dir.getChildFile ("reader"));
        for (auto* n : { "test_en_all_2026-11.zim", "test_fr_all_2026-10.zim", "test_bare_2026-11.zim" }) smallShelf (n).copyFileTo (r.library().getChildFile (n));
        const auto en = r.library().getChildFile ("test_en_all_2026-11.zim"), fr = r.library().getChildFile ("test_fr_all_2026-10.zim");
        juce::String why;
        auto first = [&] (const juce::File& f, const juce::String& w) { const auto x = r.reader->look ("s", f, w, 4, 1, why); return x.empty() ? llm::Found() : x[0]; };
        auto f = first (en, "stem harmon mute");
        check (why.isEmpty() && f.title == "Harmon mute" && f.text.contains ("The stem can be pulled out"), "Reader: words are found with the index the file carries (" + f.title + ") " + why);
        f = first (en, "bass clarinet low written note");
        check (f.title == "The Long Book of Ranges" && f.heading == "Chapter 41: the bass clarinet" && f.text.length() < 400, "Reader: in a page as long as a book, the passage and not the page (" + f.heading + ")");
        check (first (en, "Who wrote bolero, and when was it performed?").text.contains ("22 November 1928"), "Reader: a whole question finds its page, though one of its words is nowhere");
        check (first (en, "oeuvre choeur").title == "Coeur and choeur" && first (fr, "oeuvre orchestre ravel").text.contains (juce::String::fromUTF8 ("œuvre pour orchestre")), "Reader: \"oeuvre\" finds a page that writes it with a ligature");
        check (r.reader->look ("s", en, "zymurgy", 4, 1, why).empty(), "Reader: what is only in a page's navigation is not found");
        juce::String title;
        f = first (en, "bolero");
        const auto page = r.reader->wholePage (f, title, why);
        check (title == juce::String::fromUTF8 ("Boléro") && page.contains ("## Music") && page.contains ("The composer, 1930 | 15:50") && ! page.containsChar ('<') && page.contains (juce::String::fromUTF8 ("1875–1937")), "Reader: a page comes back whole and as plain text");
        check (r.reader->look ("s", r.library().getChildFile ("test_bare_2026-11.zim"), "Maurice Ravel", 4, 1, why).size() == 1 && r.reader->look ("s", r.library().getChildFile ("test_bare_2026-11.zim"), "snare rhythm", 4, 1, why).empty(), "Reader: a file without a word index is still opened by title");

        // it is a program apart: no port, its own socket, behind the session
        check (networkSockets (r.reader->pid()).isEmpty() && r.reader->socketFile().getFullPathName().endsWith (".sock"), "Reader: no network port is open " + networkSockets (r.reader->pid()).joinIntoString (", "));
        check (::getpriority (PRIO_PROCESS, (id_t) r.reader->pid()) >= 10, "Reader: it runs behind everything else (nice " + juce::String (::getpriority (PRIO_PROCESS, (id_t) r.reader->pid())) + ")");
        {
            juce::ChildProcess p;
            const bool ran = p.start (juce::StringArray { program().getFullPathName(), "--host", "127.0.0.1" }) && p.waitForProcessToFinish (5000);
            check (ran && p.getExitCode() == 64, "Reader: asked for a network address, it does not start");
        }
        // only what is in its folder
        dir.getChildFile ("outside.zim").replaceWithData (data (en).getData(), data (en).getSize());
        dir.getChildFile ("outside.zim").createSymbolicLink (r.library().getChildFile ("link.zim"), true);
        const auto up = r.reader->ask ("/look?file=" + llm::Reader::escaped ("../outside.zim") + "&words=bolero"), link = r.reader->ask ("/look?file=link.zim&words=bolero");
        check (! up.ok() && ! link.ok() && link.problem.contains ("not in the library's folder"), "Reader: nothing outside the library's folder, by a path or by a link (" + link.problem + ")");

        // damaged files
        auto whole = data (en);
        const auto half = r.library().getChildFile ("half_2026-11.zim"), bent = r.library().getChildFile ("bent_2026-11.zim"), none = r.library().getChildFile ("none_2026-11.zim");
        half.replaceWithData (whole.getData(), whole.getSize() / 2);
        none.replaceWithData ("not a shelf at all", 18);
        juce::Random rnd (11);
        int crashed = 0, sentences = 0, tried = 0;
        const int before = r.reader->timesStarted();
        for (auto& x : { half, none }) { r.reader->look ("s", x, "bolero", 4, 1, why); sentences += why.contains ("damaged or not whole") ? 1 : 0; }
        check (sentences == 2 && r.reader->timesStarted() == before, "Reader: half a file, and a file of another kind, are refused in plain words (" + why + ")");
        for (int round = 0; round < 40; ++round)
        {
            auto b = whole;
            for (int k = 0; k < 24; ++k) b[(size_t) rnd.nextInt ((int) b.getSize() - 100) + 100] = (char) rnd.nextInt (256);
            r.reader->letGo ({});
            bent.replaceWithData (b.getData(), b.getSize());
            for (auto* w : { "bolero", "snare rhythm marches", "clarinet" }) { r.reader->look ("s", bent, w, 4, 1, why); ++tried; if (why.contains ("stopped unexpectedly")) ++crashed; }
        }
        bent.deleteFile();
        check (first (en, "harmon mute").title == "Harmon mute", "Reader: " + juce::String (tried) + " questions to 40 damaged files (it stopped at " + juce::String (crashed) + " of them, each a sentence), and the next question to a good one is answered");
        const int pid = r.reader->pid();
        ::kill (pid, SIGKILL);
        juce::Thread::sleep (50);
        check (first (en, "harmon mute").title == "Harmon mute" && r.reader->pid() != pid, "Reader: killed, it starts again with the next question");
    }

    /** Items 12 and 13: what turns into pages. */
    inline void readingTests (const juce::File& dir)
    {
        auto has = [] (const llm::Book& b, const juce::String& words, int page = -1) { for (auto& p : b.pieces) if (p.text.contains (words) && (page < 0 || p.page == page)) return true; return false; };
        auto pdf = llm::readBook (book ("a-book.pdf"));
        check (pdf.ok() && pdf.pages == 3 && has (pdf, "Voice four horns in close position", 3), "Books: a PDF, page by page (" + juce::String (pdf.pages) + ") " + pdf.problem);
        const auto epub = llm::readBook (book ("a-novel.epub"));
        check (epub.ok() && epub.title == "Le carnet du chef" && epub.author == "A. Testeur" && has (epub, "Le hautbois donne le la", 0) && has (epub, "une octave sous les violoncelles", 17) && has (epub, "Avant la page", 0), "Books: an EPUB, its chapters in order, with the printed book's page when it says so " + epub.problem);
        check (has (llm::readBook (book ("a-note.txt")), "The kick sits at 55 Hz") && has (llm::readBook (book ("old-letters.txt")), juce::String::fromUTF8 ("le timbre du célesta")), "Books: a text, in today's letters or yesterday's");
        const auto web = llm::readBook (book ("a-page.html"));
        check (web.title == "Gating a snare & keeping the tail" && has (web, "Set the hold to 90 ms") && ! has (web, "Menu"), "Books: a saved web page, by its title (" + web.title + ")");
        const auto song = llm::readBook (book ("a-song.musicxml"));
        juce::String all; for (auto& p : song.pieces) all << p.heading << ": " << p.text << "\n";
        check (song.ok() && song.title == "Winter Tide" && song.author == "T. Este" && all.contains ("C minor from bar 1") && all.contains ("Winter tide falls slowly home now") && all.contains ("Voice: from C5 to C6") && all.contains ("Voice, bars 1 to 2: C5 Eb5 G5 Bb5 | C6 G5 Eb5 C5")
               && all.contains ("Piano, bars 1 to 2: C3+G3 C3 C3 C3") && all.contains ("\"Langsam\" at bar 1"), "Books: a score, with its key, its words, its ranges and its notes (" + all.replace ("\n", " / ").substring (0, 900) + "...)");
        const auto tune = llm::readBook (book ("a-tune.mid"));
        all = {}; for (auto& p : tune.pieces) all << p.heading << ": " << p.text << "\n";
        check (tune.ok() && all.contains ("Bassoon: 3 notes, from D3 to D4") && all.contains ("120 beats a minute") && all.contains ("3/4") && all.contains ("D major") && all.contains ("D3 (1) A3 (2) D4 (3)"), "Books: a MIDI file (" + all.replace ("\n", " / ").substring (0, 200) + ")");
        check (llm::readBook (book ("locked-title.pdf")).title == "locked-title", "Books: a title that a page-making program left behind is not the book's");
       #if JUCE_MAC
        const auto scan = llm::readBook (book ("a-scan.pdf"));
        check (scan.ok() && scan.pictures == 1 && has (scan, "Ten violas", 2) && has (scan, "Mark the divisi", 2), "Books: a page that is only a picture is read by the system's own text recognition (" + juce::String (scan.pictureWords) + " words) " + scan.problem);
       #endif
        const auto bad = dir.getChildFile ("bad.pdf");
        dir.createDirectory();
        bad.replaceWithText ("%PDF-1.4 and nothing more");
        const auto half = dir.getChildFile ("half.epub");
        const auto e = data (book ("a-novel.epub"));
        half.replaceWithData (e.getData(), e.getSize() / 2);
        check (! llm::readBook (bad).ok() && ! llm::readBook (half).ok() && ! llm::isWhole (bad) && ! llm::isWhole (half) && llm::isWhole (book ("a-book.pdf")), "Books: a damaged one says so (" + llm::readBook (half).problem + "), and a file half saved is seen to be");

        // the four downloads that are not encyclopedia files
        std::vector<llm::Document> d;
        const llm::Put put = [&d] (const llm::Document& x) { d.push_back (x); return true; };
        auto text = [&d] (size_t i) { juce::String s; if (i < d.size()) for (auto& p : d[i].pieces) s << p.heading << ": " << p.text << "\n"; return s; };
        auto why = llm::readBookExport (book ("theory.xml"), put, {});
        check (why.isEmpty() && d.size() == 2 && d[0].title == "Species & steps (Counterpoint)" && d[1].title == "Voice leading (Counterpoint)" && text (1).contains ("Parallels: Two voices"), "Shelves: the theory book, its chapters in order, without its authors' drafts " + why);
        d.clear(); why = llm::readScoreSet (book ("songs.zip"), put, {});
        check (why.isEmpty() && d.size() == 2 && d[0].title == "Este, Tess, 3 Tides, Op.1, 1 Winter Tide" && text (0).contains ("Winter tide falls") && d[1].title == juce::String::fromUTF8 ("Autre, Aurélie, Été"), "Shelves: the songs, by composer, set and title; one that is broken does not hold up the rest " + why + (d.empty() ? "" : d[0].title));
        d.clear(); int out = 0; why = llm::readAnalyses (book ("analyses.zip"), put, {}, &out);
        check (why.isEmpty() && d.size() == 1 && out == 1 && d[0].title == "Este, Tess, Op1 No1, 1, harmonic analysis" && text (0).contains ("m1 G: I b3 V6"), "Shelves: the analyses, without those that carry another licence (" + juce::String (out) + " left out) " + why);
        d.clear(); why = llm::readSolos (book ("solos.db"), put, {});
        check (why.isEmpty() && d.size() == 1 && d[0].title == "Tess Player, Small Blues" && text (0).contains ("Tess Player on tenor saxophone in Small Blues, composed by P. Writer") && text (0).contains ("Recorded: 11.05.1957") && text (0).contains ("1 (Bb7): Bb4 Db5 | 2 (Eb7): Eb5"),
               "Shelves: the solos, with their players, dates, changes and notes " + why + text (0).replace ("\n", " / ").substring (0, 120));
    }

    //==============================================================================
    /** A publisher on no network: addresses and what is there. */
    struct Publisher
    {
        std::map<juce::String, juce::MemoryBlock> there;
        std::map<juce::String, int> cutAfter;                        // the line is cut after this many bytes, once
        int asked = 0, ranges = 0;
        void put (const juce::String& address, const juce::String& t) { there[address] = juce::MemoryBlock (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
        void edition (const juce::String& folder, const juce::String& name, const juce::MemoryBlock& b, bool withSum = true)
        {
            there[folder + name] = b;
            if (withSum) put (folder + name + ".sha256", juce::SHA256 (b).toHexString() + "  " + name + "\n");
            juce::String list = "<html><a href=\"../\">up</a>";
            for (auto& [a, x] : there) if (a.startsWith (folder) && a.endsWith (".zim")) list << "<a href=\"" << a.fromLastOccurrenceOf ("/", false, false) << "\">" << a.fromLastOccurrenceOf ("/", false, false) << "</a>  2026-11-30 " << (int) x.getSize() << "\n";
            put (folder, list);
        }
        void install()
        {
            net::StandIns si;
            si.open = [this] (const juce::URL& u, const juce::URL::InputStreamOptions& o) -> std::unique_ptr<juce::InputStream>
            {
                ++asked;
                const auto a = u.toString (true);
                const auto f = there.find (a);
                if (auto* s = o.getStatusCode()) *s = f == there.end() ? 404 : 200;
                if (f == there.end()) return nullptr;
                int from = 0;
                if (const auto r = o.getExtraHeaders().fromFirstOccurrenceOf ("bytes=", false, true); r.isNotEmpty()) { from = r.getIntValue(); ++ranges; if (auto* s = o.getStatusCode()) *s = 206; }
                if (auto* h = o.getResponseHeaders()) { h->set ("Content-Length", juce::String ((int) f->second.getSize() - from)); if (from > 0) h->set ("Content-Range", "bytes " + juce::String (from) + "-" + juce::String ((int) f->second.getSize() - 1) + "/" + juce::String ((int) f->second.getSize())); }
                int n = (int) f->second.getSize() - from;
                if (auto c = cutAfter.find (a); c != cutAfter.end() && o.getHttpRequestCmd() != "HEAD") { n = juce::jmin (n, c->second); cutAfter.erase (c); }
                return std::make_unique<juce::MemoryInputStream> (static_cast<const char*> (f->second.getData()) + from, (size_t) n, true);
            };
            net::setStandIns (si);
        }
        ~Publisher() { net::setStandIns ({}); }
    };

    /** Item 12: the shelves. */
    inline void shelfTests (const juce::File& dir)
    {
        const auto& rows = llm::shelfRows();
        bool whole = rows.size() >= 12;
        for (auto& r : rows)
        {
            whole = whole && r.name.isNotEmpty() && r.licence.isNotEmpty() && r.from.isNotEmpty() && r.group.isNotEmpty() && r.what.isNotEmpty();
            if (r.read != llm::ShelfRow::Read::builtIn) whole = whole && r.bytes > 1000000 && (r.isSeries() ? r.folder.startsWith ("https://") && r.folder.endsWith ("/") : r.link.startsWith ("https://") && r.sha256.length() == 64 && r.edition.isNotEmpty() && r.file.isNotEmpty());
        }
        check (whole, "Shelves: " + juce::String ((int) rows.size()) + " on the list, each with its licence, where it is from, its size, and either a series or one exact edition with its SHA-256");
        juce::String date;
        const juce::String list = "href=\"wiki_en_all_nopic_2026-06.zim\" href=\"wiki_en_all_nopic_2026-11a.zim\" href=\"wiki_en_all_nopic_2026-11.zim\" href=\"wiki_en_all_nopic_2025-12.zim\" href=\"other_wiki_en_all_nopic_2027-01.zim\" href=\"wiki_en_all_nopic_2027.zim\"";
        check (llm::Shelves::newestIn (list, "wiki_en_all_nopic", date) == "wiki_en_all_nopic_2026-11a.zim" && llm::Shelves::editionWords (date) == "November 2026" && llm::Shelves::newestIn (list, "wiki_fr", date).isEmpty(), "Shelves: the newest edition is picked out of a publisher's listing");

        Room r (dir.getChildFile ("shelves"));
        Publisher p;
        const juce::String at = "https://publisher.test/zim/", exact = "https://books.test/theory.xml";
        const auto en = data (smallShelf ("test_en_all_2026-11.zim")), fr = data (smallShelf ("test_fr_all_2026-10.zim")), th = data (book ("theory.xml"));
        auto list2 = llm::parseShelves ("{\"shelves\":[{\"id\":\"enc\",\"group\":\"G\",\"name\":\"Encyclopedia\",\"read\":\"file\",\"folder\":\"" + at + "\",\"series\":\"small_en\",\"bytes\":60000,\"licence\":\"CC0\"},"
                                        "{\"id\":\"theory\",\"group\":\"G\",\"name\":\"Theory\",\"read\":\"book\",\"link\":\"" + exact + "\",\"file\":\"theory.xml\",\"sha256\":\"" + juce::SHA256 (th).toHexString() + "\",\"bytes\":" + juce::String ((int) th.getSize()) + ",\"edition\":\"version 2\",\"licence\":\"CC BY-SA\"}]}");
        juce::int64 room = 100000000000;
        llm::Shelves::Hooks h;
        h.folder = [&r] { return r.drive; };
        h.freeBytes = [&room] (const juce::File&) { return room; };
        llm::Shelves s (*r.reader, h, list2);
        const auto& enc = *s.row ("enc");
        const auto& theory = *s.row ("theory");
        p.edition (at, "small_en_2026-10.zim", fr);
        p.install();
        juce::String why;
        juce::StringArray steps;
        const llm::Say say = [&steps] (const juce::String& l, double) { steps.addIfNotAlreadyThere (l.upToFirstOccurrenceOf (":", false, false)); };
        check (! s.state (enc).here && s.open().empty(), "Shelves: nothing is there before it is downloaded (" + s.state (enc).words + ")");
        why = s.download (enc, {}, say);
        auto st = s.state (enc);
        check (why.isEmpty() && st.here && st.edition == "October 2026" && ! st.byHand && ! r.library().getChildFile ("small_en_2026-10.zim.part").exists() && s.open().size() == 1, "Shelves: downloaded, checked against its publisher's SHA-256, its edition known (" + st.edition + ") " + why);
        bool already = false;
        why = s.download (enc, {}, say, &already);
        check (why.isEmpty() && already, "Shelves: nothing newer, nothing downloaded");
        // a new edition, cut in the middle: the old one answers until it is whole
        p.edition (at, "small_en_2026-11.zim", en);
        p.cutAfter[at + "small_en_2026-11.zim"] = 20000;
        juce::String during;
        why = s.download (enc, {}, [&] (const juce::String& l, double) { if (l.startsWith ("Downloading") && during.isEmpty()) { juce::String w; const auto f = r.reader->look ("enc", s.state (enc).file, "musique acadienne", 3, 1, w); during = f.empty() ? "nothing" : f[0].title; } });
        st = s.state (enc);
        check (why.isEmpty() && during == "Musique acadienne" && st.edition == "November 2026" && p.ranges > 0 && ! r.library().getChildFile ("small_en_2026-10.zim").exists(), "Shelves: a new edition found, resumed after a cut, and the old one answering until it was whole (" + during + ", then " + st.edition + ") " + why);
        const auto now = r.reader->look ("enc", st.file, "harmon mute", 3, 1, why);
        check (! now.empty() && now[0].edition == "2026-11-14", "Shelves: and the new one answers after it");
        // a wrong file
        p.edition (at, "small_en_2026-12.zim", en);
        p.there[at + "small_en_2026-12.zim"][500] = (char) (p.there[at + "small_en_2026-12.zim"][500] ^ 1);
        why = s.download (enc, {}, say);
        check (why.contains ("Encyclopedia was not downloaded") && s.state (enc).edition == "November 2026" && r.library().getNumberOfChildFiles (juce::File::findFiles, "small_en_2026-12*") == 0, "Shelves: a wrong file is thrown away and the old edition kept (" + why + ")");
        p.there.erase (at + "small_en_2026-12.zim.sha256");
        why = s.download (enc, {}, say);
        check (why.contains ("no SHA-256") && s.state (enc).here, "Shelves: an edition its publisher has not summed yet is not taken (" + why + ")");
        p.there.erase (at + "small_en_2026-12.zim"); p.edition (at, "small_en_2026-11.zim", en);
        // room, Unplugged
        room = 1000;
        p.edition (at, "small_en_2027-01.zim", en);
        why = s.download (enc, {}, say);
        check (why.contains ("not enough room"), "Shelves: room is checked first (" + why + ")");
        room = 100000000000;
        net::setUnplugged (true);
        const int askedBefore = p.asked;
        why = s.download (enc, {}, say);
        net::setUnplugged (false);
        check (why.contains ("Unplugged is on") && p.asked == askedBefore, "Shelves: with Unplugged on nothing is asked of anyone (" + why + ")");
        // one exact edition, read into an index
        p.there[exact] = th;
        why = s.download (theory, {}, say);
        auto f = r.reader->find ("theory", "parallel fifths", 3, why);
        check (s.state (theory).here && ! s.state (theory).needsIndex && ! f.empty() && f[0].title.startsWith ("Voice leading") && s.open().size() == 2, "Shelves: one exact edition, checked and read in (" + said (f) + ") " + why);
        check (steps.contains ("Reading in Theory") && steps.contains ("Downloading Encyclopedia"), "Shelves: each step says what it is doing");
        why = s.remove (theory);
        check (why.isEmpty() && ! s.state (theory).here && r.reader->find ("theory", "parallel fifths", 3, why).empty(), "Shelves: removed, it is found no more");
        p.there[exact][3] = 'x';
        why = s.download (theory, {}, say);
        check (why.contains ("its publisher has changed the file") && ! s.state (theory).here && ! r.library().getChildFile ("theory.xml").exists(), "Shelves: changed by its publisher since, nothing is kept and it says so");
        // a file somebody put there by hand
        s.remove (enc);
        smallShelf ("test_en_all_2026-11.zim").copyFileTo (r.library().getChildFile ("small_en_2026-09.zim"));
        st = s.state (enc);
        check (st.here && st.byHand && st.edition == "September 2026", "Shelves: a file fetched on another computer and put there by hand is used, and marked so (" + st.words + ")");
    }

    inline void tests (const juce::File& base)
    {
        const auto dir = base.getChildFile ("library");
        dir.deleteRecursively();
        dir.createDirectory();
        textTests();
        if (! program().existsAsFile()) { check (false, "The library's reader is here (" + program().getFullPathName() + "): scripts/build-library-helper.sh makes it"); return; }
        readerTests (dir);
        readingTests (dir.getChildFile ("reading"));
        shelfTests (dir);
    }
}
