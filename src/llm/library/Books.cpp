#include "Books.h"
#include "PlainText.h"
#include "../../net/Fetch.h"
#include <TonkoriLlmData.h>

namespace tonkori::llm
{
    static juce::StringArray strings (const juce::var& v) { juce::StringArray s; if (auto* a = v.getArray()) for (auto& x : *a) s.add (x.toString()); return s; }

    ManualRows parseManuals (const juce::String& json)
    {
        ManualRows out;
        const auto root = juce::JSON::parse (json);
        if (auto* list = root["manuals"].getArray())
            for (auto& m : *list)
                out.push_back ({ m["program"].toString(), m["kind"].toString(), m["maker"].toString(), m["page"].toString(), m["how"].toString(), m["licence"].toString(), m["release"].toString(), m["asset"].toString(), strings (m["names"]), strings (m["apps"]), strings (m["installed"]) });
        return out;
    }

    const ManualRows& manualRows()
    {
        static const auto rows = parseManuals (juce::String::fromUTF8 (TonkoriLlmData::manuals_json, TonkoriLlmData::manuals_jsonSize));
        return rows;
    }

    /** Where a name stands in a text, as whole words; -1: nowhere. `written`: the text as it was typed, for its capitals. */
    static int placeOf (const juce::String& name, const std::vector<text::Word>& words, const std::string& written, bool needsCapital)
    {
        const auto want = text::words (name.toStdString());
        if (want.empty()) return -1;
        for (size_t i = 0; i + want.size() <= words.size(); ++i)
        {
            bool all = true;
            for (size_t k = 0; k < want.size() && all; ++k) all = words[i + k].folded == want[k].folded;
            if (all && (! needsCapital || std::isupper ((unsigned char) written[words[i].from]))) return (int) i;
        }
        return -1;
    }

    static bool isOrdinaryWord (const juce::String& name)
    {
        static const juce::StringArray ordinary { "live", "logic", "reason", "max", "resolve", "fl", "pd", "audition", "sequoia", "vital", "serum", "rx", "vegas", "luna", "waveform", "premiere", "reaper", "blender", "sonar", "fairlight" };
        return ordinary.contains (name.toLowerCase());
    }

    juce::String programIn (const juce::String& question, const ManualRows& rows)
    {
        const auto written = question.toStdString();
        const auto words = text::words (written);
        juce::String best;
        size_t most = 0;
        int first = 1 << 20;
        for (auto& r : rows)
        {
            auto names = r.names;
            names.insert (0, r.program);
            for (auto& n : names)
            {
                const int at = placeOf (n, words, written, isOrdinaryWord (n));
                // "Live" or "Reason" beginning the question is a word like any other
                if (at < 0 || (at == 0 && isOrdinaryWord (n) && words.size() > 1)) continue;
                const auto size = text::words (n.toStdString()).size();
                // the one the question is about comes first in it; of two at one place, the longer name
                if (at < first || (at == first && size > most)) { best = r.program; most = size; first = at; }
            }
        }
        return best;
    }

    juce::StringArray otherNames (const juce::String& asked, int most)
    {
        static const auto rows = []
        {
            std::vector<juce::StringArray> out;
            const auto root = juce::JSON::parse (juce::String::fromUTF8 (TonkoriLlmData::names_json, TonkoriLlmData::names_jsonSize));
            if (auto* list = root["names"].getArray()) for (auto& n : *list) out.push_back (strings (n));
            return out;
        }();
        const auto written = asked.toStdString();
        const auto words = text::words (written);
        juce::StringArray out;
        for (auto& row : rows)
        {
            bool here = false;
            for (int i = 1; i < row.size() && ! here; ++i) here = placeOf (row[i], words, written, false) >= 0;
            if (here) for (int i = 1; i < row.size(); ++i) if (placeOf (row[i], words, written, false) < 0) out.addIfNotAlreadyThere (row[i]);
            if (out.size() >= most) break;
        }
        while (out.size() > most) out.remove (out.size() - 1);
        return out;
    }

    //==============================================================================
    static juce::String versionAt (const juce::String& s)             // "12.2 Reference": "12.2"; "v9": "9"; a year counts
    {
        auto t = s.trimStart();
        if (t.startsWithIgnoreCase ("version")) t = t.substring (7).trimStart();
        else if (t.startsWithIgnoreCase ("v") && juce::CharacterFunctions::isDigit (t[1])) t = t.substring (1);
        if (! juce::CharacterFunctions::isDigit (t[0])) return {};
        auto v = t.initialSectionContainingOnly ("0123456789.").trimCharactersAtEnd (".");
        return v.length() <= 12 && v.upToFirstOccurrenceOf (".", false, false).length() <= 4 ? v : juce::String();
    }

    static juce::String versionAfter (juce::String t)                 // "Manual 3.7", "User Guide, version 7": what stands between is not a version
    {
        for (bool again = true; again;)
        {
            again = false;
            t = t.trimCharactersAtStart (" \t\r\n:-,").trimCharactersAtStart (juce::String::fromUTF8 ("®™©"));
            for (auto* w : { "Pro", "Studio", "User", "Users", "Reference", "Manual", "Guide", "Handbook", "Documentation", "Operation" })
                if (const juce::String word (w); t.startsWithIgnoreCase (word) && ! juce::CharacterFunctions::isLetter (t[word.length()])) { t = t.substring (word.length()); again = true; }
        }
        return versionAt (t);
    }

    ManualIs recogniseManual (const juce::String& title, const juce::String& fileName, const juce::String& firstPages, const ManualRows& rows)
    {
        ManualIs is;
        const auto file = fileName.replaceCharacters ("_-", "  ");
        for (auto& source : { title, file, firstPages.substring (0, 1500) })
        {
            // a manual is named after its program; its first page often names others too
            is.program = programIn ("x " + source.replaceCharacters ("\r\n", "  "), rows);
            if (is.program.isNotEmpty()) break;
        }
        juce::StringArray names { is.program };
        for (auto& r : rows) if (r.program == is.program) names.addArray (r.names);
        for (auto& source : { title, file, firstPages.substring (0, 3000) })
        {
            if (is.version.isNotEmpty()) break;
            for (auto& n : names)
                for (int at = 0; n.isNotEmpty() && is.version.isEmpty() && (at = source.indexOfIgnoreCase (at, n)) >= 0; at += n.length())
                    is.version = versionAfter (source.substring (at + n.length()));
            for (int at = 0; is.version.isEmpty() && (at = source.indexOfIgnoreCase (at, "version")) >= 0; at += 7) is.version = versionAt (source.substring (at));
        }
        return is;
    }

    bool isNewer (const juce::String& program, const juce::String& manual)
    {
        const auto a = juce::StringArray::fromTokens (program, ".", {}), b = juce::StringArray::fromTokens (manual, ".", {});
        if (program.isEmpty() || manual.isEmpty()) return false;
        for (int i = 0; i < b.size(); ++i)
            if (const int x = a[i].getIntValue(), y = b[i].getIntValue(); x != y) return x > y;
        return false;
    }

    juce::String olderManualWords (const juce::String& program, const juce::String& manual, const std::vector<Installed>& here)
    {
        for (auto& i : here) if (i.program == program && isNewer (i.version, manual)) return "This manual is for " + program + " " + manual + "; this Mac has " + i.version + ".";
        return {};
    }

    static juce::String versionOf (const juce::File& app)
    {
        const auto plist = app.getChildFile ("Contents/Info.plist");
        const auto number = [] (const juce::String& v) { return v.trim().initialSectionContainingOnly ("0123456789.").trimCharactersAtEnd ("."); };       // "12.3.1 (2026-12-01)"
        const auto t = plist.loadFileAsString();
        if (t.contains ("<plist")) return number (t.fromFirstOccurrenceOf ("CFBundleShortVersionString", false, false).fromFirstOccurrenceOf ("<string>", false, false).upToFirstOccurrenceOf ("</string>", false, false));
       #if JUCE_MAC
        juce::ChildProcess p;                                        // written the short way: the system's own tool reads it
        if (plist.existsAsFile() && p.start (juce::StringArray { "/usr/libexec/PlistBuddy", "-c", "Print :CFBundleShortVersionString", plist.getFullPathName() }, juce::ChildProcess::wantStdOut)) return number (p.readAllProcessOutput());
       #endif
        return {};
    }

    std::vector<Installed> installedPrograms (const juce::Array<juce::File>& folders, const ManualRows& rows)
    {
        std::vector<Installed> out;
        juce::Array<juce::File> apps;
        for (auto& f : folders)
        {
            if (! f.isDirectory()) continue;
            f.findChildFiles (apps, juce::File::findDirectories, false, "*.app");
            for (auto& sub : f.findChildFiles (juce::File::findDirectories, false)) if (! sub.hasFileExtension ("app")) sub.findChildFiles (apps, juce::File::findDirectories, false, "*.app");
        }
        for (auto& r : rows)
        {
            Installed best;
            for (auto& a : apps)
            {
                const auto name = a.getFileNameWithoutExtension();
                bool is = false;
                // "Ableton Live 12 Suite", "Cubase 14": its name, then a version or an edition
                for (auto& n : r.apps) is = is || name.equalsIgnoreCase (n) || (name.startsWithIgnoreCase (n + " ") && juce::CharacterFunctions::isDigit (name.substring (n.length()).trimStart()[0]));
                if (! is) continue;
                const auto v = versionOf (a);
                if (best.app == juce::File() || isNewer (v, best.version)) best = { r.program, v, a };
            }
            if (best.app != juce::File()) out.push_back (best);
        }
        return out;
    }

    std::vector<Carried> carriedManuals (const std::vector<Installed>& programs, const ManualRows& rows)
    {
        std::vector<Carried> out;
        auto isManual = [] (const juce::File& f)
        {
            const auto n = f.getFileNameWithoutExtension().toLowerCase();
            return (n.contains ("manual") || n.contains ("guide") || n.contains ("reference") || n.contains ("handbook") || n.contains ("userguide")) && ! n.contains ("install") && ! n.contains ("license")
                && (! n.contains ("german") && ! n.contains ("spanish") && ! n.contains ("japanese") && ! n.contains ("chinese") && ! n.contains ("italian") && ! n.contains ("korean"));
        };
        for (auto& p : programs)
        {
            juce::Array<juce::File> found;
            for (auto* sub : { "Contents/Resources", "Contents/SharedSupport", "Contents/Documentation" })
                if (const auto dir = p.app.getChildFile (sub); dir.isDirectory())
                    for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*.pdf", juce::File::findFiles)) { found.add (e.getFile()); if (found.size() > 200) break; }
            if (const auto beside = p.app.getParentDirectory(); beside.getFileName() != "Applications" && beside.getFileName() != "apps")
                for (const auto& e : juce::RangedDirectoryIterator (beside, true, "*.pdf", juce::File::findFiles)) if (! e.getFile().getFullPathName().contains (".app/")) { found.addIfNotAlreadyThere (e.getFile()); if (found.size() > 400) break; }
            for (auto& f : found) if (isManual (f)) out.push_back ({ p.program, f });
        }
        for (auto& r : rows) for (auto& path : r.installed) if (const juce::File f (path); f.existsAsFile()) out.push_back ({ r.program, f });
        return out;
    }

    //==============================================================================
    BookFolder::Item BookFolder::itemFrom (const Reader::Listed& l)
    {
        const auto e = juce::JSON::parse (l.extra);
        Item i;
        i.file = l.doc; i.title = e["title"].toString(); i.author = e["author"].toString(); i.program = e["program"].toString(); i.version = e["version"].toString();
        i.confirmed = (bool) e["confirmed"]; i.pages = (int) e["pages"]; i.pictures = (int) e["pictures"];
        return i;
    }

    int BookFolder::scan (const Cancelled& cancelled, const Say& say, juce::String* problem)
    {
        const auto dir = folder();
        if (! dir.isDirectory()) { if (hooks.library() != juce::File() && hooks.library().getParentDirectory().isDirectory()) dir.createDirectory(); if (! dir.isDirectory()) return 0; }      // the drive is away: what is known stays known
        juce::String why;
        std::map<juce::String, juce::String> before;
        {
            // the reader is asked once, and not at every round: a program is not kept running, nor a drive awake, to hear the same
            const juce::ScopedLock sl (lock);
            if (askedIndex && ! inIndex.empty() && ! reader.indexes().contains (index())) askedIndex = false;       // thrown away: it was damaged
            if (askedIndex) before = inIndex;
        }
        if (! askedIndex)
        {
            if (reader.indexes().contains (index())) for (auto& l : reader.contents (index(), why)) before[l.doc] = l.extra;
            const juce::ScopedLock sl (lock);
            askedIndex = why.isEmpty();
            inIndex = before;
        }
        const auto confirmed = juce::JSON::parse (confirmedFile());
        std::vector<Item> now;
        int dealt = 0;
        auto stopped = [&] { return cancelled && cancelled(); };
        juce::Array<juce::File> files;
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles)) if (canRead (e.getFile()) && ! e.getFile().getFileName().startsWithChar ('.')) files.add (e.getFile());
        files.sort();
        for (auto& f : files)
        {
            if (stopped()) break;
            const auto name = f.getRelativePathFrom (dir).replaceCharacter ('\\', '/');
            const auto stamp = juce::String (f.getSize()) + "/" + juce::String (f.getLastModificationTime().toMilliseconds());
            const auto his = confirmed[juce::Identifier (name)];
            if (auto b = before.find (name); b != before.end())
            {
                const auto e = juce::JSON::parse (b->second);
                auto item = itemFrom ({ b->first, {}, b->second, 0 });
                before.erase (b);
                if (e["stamp"].toString() == stamp && (! his.isObject() || (item.program == his["program"].toString() && item.version == his["version"].toString()))) { now.push_back (item); continue; }
            }
            const bool ours = [&] { const juce::ScopedLock sl (lock); return copied.count (name) > 0; }();
            if (! ours && ! isWhole (f)) { Item i; i.file = name; i.title = f.getFileNameWithoutExtension(); i.problem = "Still being saved."; now.push_back (i); continue; }
            { const juce::ScopedLock sl (lock); if (auto u = unread.find (name); u != unread.end() && u->second == f.getLastModificationTime().toMilliseconds()) { for (auto& k : known) if (k.file == name) now.push_back (k); continue; } }
            ReadingOptions o;
            o.cancelled = cancelled;
            o.step = [&] (int page, int of)
            {
                if (say) say ("Reading " + f.getFileNameWithoutExtension() + ": page " + juce::String (page) + " of " + juce::String (of), of > 0 ? (double) page / of : -1.0);
                while (hooks.wait && hooks.wait() && ! stopped()) { if (say) say ("Waiting: the session is playing from the library's drive.", -1.0); juce::Thread::sleep (300); }
            };
            if (say) say ("Reading " + f.getFileNameWithoutExtension(), -1.0);
            const auto book = readBook (f, o);
            if (book.problem == "cancelled" || stopped()) break;
            ++dealt;
            Item i;
            i.file = name; i.title = book.title; i.author = kind == Kind::yours ? book.author : juce::String(); i.pages = book.pages; i.pictures = book.pictures; i.problem = book.problem;
            if (book.ok())
            {
                if (kind == Kind::manuals)
                {
                    juce::String first;
                    for (auto& p : book.pieces) if (p.page <= 3 && first.length() < 3000) first << p.heading << "\n" << p.text << "\n";
                    const auto is = recogniseManual (book.title, f.getFileNameWithoutExtension(), first, rows);
                    i.program = is.program; i.version = is.version;
                    if (his.isObject()) { i.program = his["program"].toString(); i.version = his["version"].toString(); i.confirmed = true; }
                }
                auto extra = std::make_unique<juce::DynamicObject>();
                extra->setProperty ("stamp", stamp); extra->setProperty ("title", i.title); extra->setProperty ("author", i.author); extra->setProperty ("program", i.program); extra->setProperty ("version", i.version);
                extra->setProperty ("confirmed", i.confirmed); extra->setProperty ("pages", i.pages); extra->setProperty ("pictures", i.pictures);
                const auto written = juce::JSON::toString (juce::var (extra.release()), true);
                i.problem = reader.add (index(), name, i.label() + (i.author.isNotEmpty() ? ", " + i.author : juce::String()), written, book.pieces);
                const juce::ScopedLock sl (lock);
                if (i.problem.isEmpty()) inIndex[name] = written; else askedIndex = false;
            }
            else { const juce::ScopedLock sl (lock); unread[name] = f.getLastModificationTime().toMilliseconds(); }
            now.push_back (i);
        }
        if (! stopped()) for (auto& [name, l] : before) { reader.remove (index(), name); ++dealt; const juce::ScopedLock sl (lock); inIndex.erase (name); }
        if (problem != nullptr) *problem = why;
        const juce::ScopedLock sl (lock);
        if (! stopped() || known.empty()) known = std::move (now);
        return dealt;
    }

    juce::String BookFolder::add (const juce::File& f)
    {
        const auto dir = folder();
        if (dir == juce::File()) return "Choose Tonkori LLM's folder first.";
        if (! canRead (f)) return f.getFileName() + " is of a kind Tonkori does not read.";
        dir.createDirectory();
        if (! dir.isDirectory()) return "The drive with Tonkori LLM's folder is not connected.";
        if (f.getParentDirectory() == dir) return {};
        auto to = dir.getChildFile (f.getFileName());
        if (to.existsAsFile() && ! to.hasIdenticalContentTo (f)) to = to.getNonexistentSibling();
        // under another name until it is whole: a drive pulled out in the middle leaves no half book
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        if (! to.existsAsFile() && ! (f.copyFileTo (part) && part.moveFileTo (to))) { part.deleteFile(); return f.getFileName() + " could not be copied to the drive."; }
        const juce::ScopedLock sl (lock);
        copied.insert (to.getFileName());
        return {};
    }

    juce::String BookFolder::download (const ManualRow& r, const Cancelled& cancelled, const Say& say, bool* already)
    {
        if (already != nullptr) *already = false;
        if (r.release.isEmpty()) return "Its maker's page is where it is.";
        const auto dir = folder();
        if (dir == juce::File()) return "Choose Tonkori LLM's folder first.";
        dir.createDirectory();
        if (! dir.isDirectory()) return "The drive with Tonkori LLM's folder is not connected.";
        if (say) say ("Looking for the newest manual of " + r.program, -1.0);
        const juce::URL list ("https://api.github.com/repos/" + r.release + "/releases/latest");
        juce::String refused;
        int status = 0;
        const auto in = net::open (net::What::library, list, juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (15000).withStatusCode (&status).withExtraHeaders ("Accept: application/vnd.github+json"), refused);
        if (in == nullptr || status != 200) return "The manual of " + r.program + " was not downloaded: " + (refused.isNotEmpty() ? refused : "its publisher did not answer.");
        const auto latest = juce::JSON::parse (in->readEntireStreamAsString());
        net::Wanted w;
        w.what = net::What::library;
        juce::String name;
        if (auto* assets = latest["assets"].getArray())
            for (auto& a : *assets)
                if (const auto n = a["name"].toString(); n.startsWith (r.asset) && n.endsWith (".zip"))
                { name = juce::File::createLegalFileName (n); w.addresses = { a["browser_download_url"].toString() }; w.bytes = (juce::int64) a["size"]; w.sha256 = a["digest"].toString().fromFirstOccurrenceOf ("sha256:", false, false).toLowerCase(); }
        if (name.isEmpty() || ! w.addresses[0].startsWith ("https://github.com/" + r.release + "/")) return "The manual of " + r.program + " was not downloaded: its publisher does not list it any more.";
        if (w.sha256.length() != 64) return "The manual of " + r.program + " was not downloaded: its publisher gives no SHA-256 for it, so it could not be checked.";
        w.to = dir.getChildFile (name);
        if (w.to.existsAsFile()) { if (already != nullptr) *already = true; return {}; }
        const auto why = net::fetch (w, [&] (const net::Progress& p)
        {
            if (say) say ((p.checking ? "Checking" : "Downloading") + juce::String (" the manual of ") + r.program, w.bytes > 0 ? (double) p.done / (double) w.bytes : -1.0);
            return ! (cancelled && cancelled());
        });
        if (why.isNotEmpty()) return why == "cancelled" ? why : "The manual of " + r.program + " was not downloaded: " + why;
        for (const auto& e : juce::RangedDirectoryIterator (dir, false, r.asset + "*.zip", juce::File::findFiles)) if (e.getFile() != w.to) e.getFile().deleteFile();
        return {};
    }

    juce::String BookFolder::remove (const juce::String& file)
    {
        const auto f = folder().getChildFile (file);
        if (f.existsAsFile() && ! f.deleteFile()) return "It could not be removed: the drive would not allow it.";
        const auto why = reader.remove (index(), file);
        const juce::ScopedLock sl (lock);
        inIndex.erase (file);
        known.erase (std::remove_if (known.begin(), known.end(), [&] (const Item& i) { return i.file == file; }), known.end());
        return why;
    }

    juce::String BookFolder::confirm (const juce::String& file, const juce::String& program, const juce::String& version)
    {
        auto v = juce::JSON::parse (confirmedFile());
        if (! v.isObject()) v = juce::var (new juce::DynamicObject());
        auto o = std::make_unique<juce::DynamicObject>();
        o->setProperty ("program", program.trim()); o->setProperty ("version", version.trim());
        v.getDynamicObject()->setProperty (juce::Identifier (file), juce::var (o.release()));
        return confirmedFile().replaceWithText (juce::JSON::toString (v), false, false, "\n") ? juce::String() : juce::String ("The drive would not take it.");
    }
}
