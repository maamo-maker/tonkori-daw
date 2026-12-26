#include "../../util/NumberText.h"
#include "Reading.h"
#include "PlainText.h"
#include "ReadPdf.h"
#if TONKORI_SQLITE
 #include <sqlite3.h>
#endif

namespace tonkori::llm
{
    static bool stopped (const ReadingOptions& o) { return o.cancelled && o.cancelled(); }

    juce::String realAuthor (const juce::String& a)
    {
        static const juce::StringArray nobody { "anonymous", "unknown", "author", "user", "admin", "administrator", "untitled", "none", "owner", "default", "(anonymous)", "(unspecified)", "unspecified" };
        const auto t = a.trim();
        return t.length() < 2 || nobody.contains (t, true) ? juce::String() : t;
    }

    bool canRead (const juce::File& f) { return f.hasFileExtension ("pdf;epub;txt;md;html;htm;xhtml;musicxml;xml;mxl;mid;midi;zip"); }

    bool isWhole (const juce::File& f)
    {
        if (! f.existsAsFile() || f.getSize() == 0) return false;
        // what browsers call a file they are still writing
        if (f.hasFileExtension ("download;crdownload;part;partial")) return false;
        for (auto* other : { ".download", ".crdownload", ".part" }) if (f.getSiblingFile (f.getFileName() + other).exists()) return false;
        juce::FileInputStream in (f);
        if (in.failedToOpen()) return false;
        if (f.hasFileExtension ("pdf"))
        {
            in.setPosition (juce::jmax ((juce::int64) 0, f.getSize() - 2048));
            return in.readEntireStreamAsString().contains ("%%EOF");
        }
        if (f.hasFileExtension ("epub;mxl;zip")) return juce::ZipFile (f).getNumEntries() > 0;         // its table is at its end
        if (f.hasFileExtension ("html;htm;xhtml"))
        {
            in.setPosition (juce::jmax ((juce::int64) 0, f.getSize() - 4096));
            return in.readEntireStreamAsString().containsIgnoreCase ("</html>") || juce::Time::getCurrentTime().toMilliseconds() - f.getLastModificationTime().toMilliseconds() > 10000;
        }
        return juce::Time::getCurrentTime().toMilliseconds() - f.getLastModificationTime().toMilliseconds() > 2000;
    }

    /** A text file's letters, whatever it was saved as. */
    static juce::String lettersOf (const juce::MemoryBlock& b)
    {
        const auto* d = static_cast<const char*> (b.getData());
        const auto n = b.getSize();
        if (n >= 2 && (((juce::uint8) d[0] == 0xff && (juce::uint8) d[1] == 0xfe) || ((juce::uint8) d[0] == 0xfe && (juce::uint8) d[1] == 0xff))) return juce::String::createStringFromData (d, (int) n);
        if (juce::CharPointer_UTF8::isValidString (d, (int) n)) return juce::String::fromUTF8 (d, (int) n).trimCharactersAtStart (juce::String::charToString ((juce::juce_wchar) 0xfeff));
        std::string s;                                               // Latin-1, one letter a byte
        for (size_t i = 0; i < n; ++i) text::addLetter (s, (juce::uint8) d[i]);
        return juce::String::fromUTF8 (s.data(), (int) s.size());
    }

    void addPieces (Book& b, const juce::String& t, int page, const juce::String& heading)
    {
        juce::String under = heading;
        for (auto& p : text::passages (t.toStdString()))
        {
            const auto h = juce::String::fromUTF8 (p.heading.data(), (int) p.heading.size());
            b.pieces.push_back ({ page, h.isNotEmpty() ? h : under, juce::String::fromUTF8 (p.text.data(), (int) p.text.size()) });
        }
    }

    Book readPlain (const juce::String& t, const juce::String& title)
    {
        Book b;
        b.title = title;
        juce::StringArray lines;
        for (auto& l : juce::StringArray::fromLines (t))             // Markdown's headings are headings; a form feed is a page
            lines.add (l.startsWithChar ('#') && l.trimCharactersAtStart ("#").startsWithChar (' ') ? "## " + l.trimCharactersAtStart ("# ") : l);
        const auto whole = lines.joinIntoString ("\n");
        const auto pages = juce::StringArray::fromTokens (whole, "\f", {});
        for (int i = 0; i < pages.size(); ++i) addPieces (b, pages[i], pages.size() > 1 ? i + 1 : 0);
        b.pages = pages.size() > 1 ? pages.size() : 0;
        if (b.pieces.empty()) b.problem = "There is no text in it.";
        return b;
    }

    static juce::String between (const juce::String& s, const juce::String& a, const juce::String& z)
    {
        const int i = s.indexOfIgnoreCase (a);
        if (i < 0) return {};
        const auto rest = s.substring (i).fromFirstOccurrenceOf (">", false, false);
        const int j = rest.indexOfIgnoreCase (z);
        return j < 0 ? juce::String() : rest.substring (0, j);
    }
    static juce::String plainOf (const juce::String& html) { const auto s = text::fromHtml (html.toStdString()); return juce::String::fromUTF8 (s.data(), (int) s.size()); }

    Book readWebPage (const juce::String& html, const juce::String& title)
    {
        Book b;
        b.title = plainOf ("<p>" + between (html, "<title", "</title>") + "</p>").trim();
        if (b.title.isEmpty()) b.title = title;
        addPieces (b, plainOf (html), 0);
        if (b.pieces.empty()) b.problem = "There is no text in it.";
        return b;
    }

    //==============================================================================
    static juce::String zipText (juce::ZipFile& z, const juce::String& name, juce::int64 most = 32 * 1024 * 1024)
    {
        const int i = z.getIndexOfFileName (name, true);
        if (i < 0 || z.getEntry (i)->uncompressedSize > most) return {};
        std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i));
        if (in == nullptr) return {};
        juce::MemoryBlock b;
        in->readIntoMemoryBlock (b, (ssize_t) most);
        return lettersOf (b);
    }

    static juce::String zipPath (const juce::String& folder, const juce::String& href)
    {
        juce::StringArray parts;
        for (auto& p : juce::StringArray::fromTokens (folder + "/" + juce::URL::removeEscapeChars (href.upToFirstOccurrenceOf ("#", false, false)), "/", {}))
        {
            if (p == "..") parts.remove (parts.size() - 1);
            else if (p.isNotEmpty() && p != ".") parts.add (p);
        }
        return parts.joinIntoString ("/");
    }

    Book readEpub (const juce::File& f, const ReadingOptions& o)
    {
        Book b;
        juce::ZipFile z (f);
        const auto container = zipText (z, "META-INF/container.xml");
        const auto opf = container.fromFirstOccurrenceOf ("full-path=\"", false, true).upToFirstOccurrenceOf ("\"", false, false);
        const auto package = opf.isNotEmpty() ? juce::parseXML (zipText (z, opf)) : nullptr;
        if (package == nullptr) { b.problem = zipText (z, "META-INF/encryption.xml").isNotEmpty() ? "It is locked by its shop, and cannot be read." : "It is damaged, or not an EPUB."; return b; }
        if (zipText (z, "META-INF/rights.xml").isNotEmpty() || zipText (z, "META-INF/sinf.xml").isNotEmpty()) { b.problem = "It is locked by its shop, and cannot be read."; return b; }
        const auto folder = opf.contains ("/") ? opf.upToLastOccurrenceOf ("/", false, false) : juce::String();
        std::map<juce::String, juce::String> files;
        juce::StringArray order;
        for (auto* part : package->getChildIterator())
        {
            const auto tag = part->getTagNameWithoutNamespace();
            for (auto* x : part->getChildIterator())
            {
                const auto t = x->getTagNameWithoutNamespace();
                if (tag == "metadata" && t == "title" && b.title.isEmpty()) b.title = x->getAllSubText().trim();
                if (tag == "metadata" && t == "creator" && b.author.isEmpty()) b.author = x->getAllSubText().trim();
                if (tag == "metadata" && t == "rights") b.licence = x->getAllSubText().trim().substring (0, 200);
                if (tag == "manifest" && t == "item") files[x->getStringAttribute ("id")] = x->getStringAttribute ("href");
                if (tag == "spine" && t == "itemref") order.add (x->getStringAttribute ("idref"));
            }
        }
        if (b.title.isEmpty()) b.title = f.getFileNameWithoutExtension();
        int page = 0;
        for (int i = 0; i < order.size(); ++i)
        {
            if (stopped (o)) { b.problem = "cancelled"; return b; }
            if (o.step) o.step (i + 1, order.size());
            auto html = zipText (z, zipPath (folder, files[order[i]]));
            // where the printed book's pages begin, when the file says so
            for (;;)
            {
                const auto at = html.indexOf ("pagebreak");
                const int open = at < 0 ? -1 : html.substring (0, at).lastIndexOfChar ('<');
                if (open < 0) break;
                const auto rest = html.substring (open);
                const auto tag = rest.upToFirstOccurrenceOf (">", true, false);
                auto number = tag.fromFirstOccurrenceOf ("title=\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
                if (number.getIntValue() <= 0) number = tag.fromFirstOccurrenceOf ("aria-label=\"", false, false).upToFirstOccurrenceOf ("\"", false, false).retainCharacters ("0123456789");
                addPieces (b, plainOf (html.substring (0, open)), page);
                if (number.getIntValue() > 0) page = number.getIntValue();
                html = rest.substring (tag.length());
            }
            addPieces (b, plainOf (html), page);
        }
        b.pages = page;
        if (b.pieces.empty()) b.problem = "There is no text in it.";
        return b;
    }

    //==============================================================================
    juce::String noteName (int midi, bool flats)
    {
        static const char* const sharp[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* const flat[]  { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        return juce::String ((flats ? flat : sharp)[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
    }

    static juce::String keyName (int fifths, bool minor)
    {
        static const char* const major[] { "C flat", "G flat", "D flat", "A flat", "E flat", "B flat", "F", "C", "G", "D", "A", "E", "B", "F sharp", "C sharp" };
        static const char* const minors[] { "A flat", "E flat", "B flat", "F", "C", "G", "D", "A", "E", "B", "F sharp", "C sharp", "G sharp", "D sharp", "A sharp" };
        return juce::String ((minor ? minors : major)[juce::jlimit (-7, 7, fifths) + 7]) + (minor ? " minor" : " major");
    }

    /** "one flat (F major or D minor)": what a signature says when nobody says which of the two it is. */
    static juce::String signatureWords (int fifths)
    {
        static const char* const count[] { "no sharps and no flats", "one", "two", "three", "four", "five", "six", "seven" };
        const int n = juce::jlimit (0, 7, std::abs (fifths));
        return juce::String (count[n]) + (n == 0 ? "" : fifths > 0 ? (n == 1 ? " sharp" : " sharps") : (n == 1 ? " flat" : " flats")) + " (" + keyName (fifths, false) + " or " + keyName (fifths, true) + ")";
    }

    juce::String keysInWords (const juce::String& t)
    {
        juce::String out;
        out.preallocateBytes (t.getNumBytesAsUTF8() + 64);
        for (int i = 0; i < t.length();)
        {
            const auto c = t[i];
            const bool letter = (c >= 'A' && c <= 'G') || (c >= 'a' && c <= 'g');
            const auto before = i > 0 ? t[i - 1] : juce::juce_wchar (' ');
            int k = i + 1, sharp = 0, flat = 0;
            if (letter && juce::CharacterFunctions::isWhitespace (before))
            {
                for (; t[k] == '#' || t[k] == '-' || t[k] == 'b'; ++k) (t[k] == '#' ? sharp : flat)++;
                if (t[k] == ':' && (t[k + 1] == 0 || juce::CharacterFunctions::isWhitespace (t[k + 1])) && sharp + flat <= 1)
                {
                    out << juce::String::charToString (juce::CharacterFunctions::toUpperCase (c)) << (sharp > 0 ? " sharp" : flat > 0 ? " flat" : "") << (c >= 'a' ? " minor" : " major") << ":";
                    i = k + 1;
                    continue;
                }
            }
            out << juce::String::charToString (c);
            ++i;
        }
        return out;
    }

    Book readScore (const juce::String& xmlText, const juce::String& title)
    {
        Book b;
        b.title = title;
        const auto root = juce::parseXML (xmlText);
        if (root == nullptr || ! (root->hasTagName ("score-partwise") || root->hasTagName ("score-timewise"))) { b.problem = "It is damaged, or not a MusicXML score."; return b; }
        if (root->hasTagName ("score-timewise")) { b.problem = "It is written measure by measure (score-timewise), which Tonkori does not read. Export it again as an ordinary MusicXML file."; return b; }
        juce::String composer, poet;
        if (auto* w = root->getChildByName ("work")) if (auto* t = w->getChildByName ("work-title"); t != nullptr && t->getAllSubText().trim().isNotEmpty()) b.title = t->getAllSubText().trim();
        if (auto* m = root->getChildByName ("movement-title"); m != nullptr && m->getAllSubText().trim().isNotEmpty()) b.title = b.title == title || b.title == m->getAllSubText().trim() ? m->getAllSubText().trim() : b.title + ": " + m->getAllSubText().trim();
        if (auto* id = root->getChildByName ("identification"))
        {
            for (auto* c : id->getChildWithTagNameIterator ("creator"))
                (c->getStringAttribute ("type") == "composer" ? composer : poet) = c->getAllSubText().trim();
            if (auto* r = id->getChildByName ("rights")) b.licence = r->getAllSubText().trim().substring (0, 200);
        }
        b.author = composer;
        juce::StringArray names;
        std::map<juce::String, juce::String> nameOf;
        if (auto* list = root->getChildByName ("part-list"))
            for (auto* p : list->getChildWithTagNameIterator ("score-part")) { const auto n = p->getChildElementAllSubText ("part-name", {}).trim(); nameOf[p->getStringAttribute ("id")] = n; names.add (n); }

        juce::String facts, words;
        juce::StringArray keys, metres, tempi;
        std::vector<Reader::Piece> music;
        int bars = 0;
        for (auto* part : root->getChildWithTagNameIterator ("part"))
        {
            const auto name = nameOf[part->getStringAttribute ("id")];
            int bar = 0, fifths = 0, low = 200, high = -1;
            juce::String line, verse;
            int lineFrom = 1;
            auto putLine = [&] (int to) { if (line.trim().isNotEmpty() && music.size() < 400) music.push_back ({ 0, name + ", bars " + juce::String (lineFrom) + " to " + juce::String (to), line.trim() }); line = {}; lineFrom = to + 1; };
            for (auto* m : part->getChildWithTagNameIterator ("measure"))
            {
                ++bar;
                line << (line.isEmpty() ? "" : " |");
                for (auto* e : m->getChildIterator())
                {
                    if (e->hasTagName ("attributes"))
                    {
                        if (auto* k = e->getChildByName ("key")) { fifths = k->getChildElementAllSubText ("fifths", "0").getIntValue(); const auto mode = k->getChildElementAllSubText ("mode", {}).trim(); keys.addIfNotAlreadyThere ((mode == "major" || mode == "minor" ? keyName (fifths, mode == "minor") : signatureWords (fifths)) + " from bar " + juce::String (bar)); }
                        if (auto* t = e->getChildByName ("time")) metres.addIfNotAlreadyThere (t->getChildElementAllSubText ("beats", {}) + "/" + t->getChildElementAllSubText ("beat-type", {}) + " from bar " + juce::String (bar));
                    }
                    if (e->hasTagName ("direction"))
                    {
                        if (auto* d = e->getChildByName ("direction-type")) if (auto* w = d->getChildByName ("words")) if (const auto s = w->getAllSubText().trim(); s.isNotEmpty() && tempi.size() < 30) tempi.addIfNotAlreadyThere ("\"" + s + "\" at bar " + juce::String (bar));
                        if (auto* s = e->getChildByName ("sound")) if (s->hasAttribute ("tempo")) tempi.addIfNotAlreadyThere (tonkori::numbers::whole (s->getDoubleAttribute ("tempo")) + " a minute at bar " + juce::String (bar));
                    }
                    if (! e->hasTagName ("note")) continue;
                    if (auto* p = e->getChildByName ("pitch"))
                    {
                        static const int semis[] { 9, 11, 0, 2, 4, 5, 7 };
                        const auto step = p->getChildElementAllSubText ("step", "C");
                        const int alter = p->getChildElementAllSubText ("alter", "0").getIntValue(), octave = p->getChildElementAllSubText ("octave", "4").getIntValue();
                        const int midi = 12 * (octave + 1) + semis[juce::jlimit (0, 6, (int) step[0] - 'A')] + alter;
                        low = juce::jmin (low, midi); high = juce::jmax (high, midi);
                        line << (e->getChildByName ("chord") != nullptr ? "+" : " ") << step << juce::String::repeatedString (alter < 0 ? "b" : "#", std::abs (alter)) << octave;
                    }
                    if (auto* l = e->getChildByName ("lyric"); l != nullptr && l->getStringAttribute ("number", "1") == "1")
                    {
                        const auto syllable = l->getChildElementAllSubText ("syllabic", "single");
                        verse << l->getChildElementAllSubText ("text", {}) << (syllable == "begin" || syllable == "middle" ? "" : " ");
                    }
                }
                if (bar % 8 == 0) putLine (bar);
            }
            putLine (bar);
            bars = juce::jmax (bars, bar);
            if (high >= 0) facts << name << ": from " << noteName (low, fifths < 0) << " to " << noteName (high, fifths < 0) << ".\n";
            if (verse.trim().isNotEmpty()) words << verse.trim() << "\n";
        }
        juce::String about;
        about << b.title << (composer.isNotEmpty() ? ", by " + composer : juce::String()) << (poet.isNotEmpty() ? ", words by " + poet : juce::String()) << ".\n"
              << "Written for: " << names.joinIntoString (", ") << ". " << bars << " bars.\n";
        if (! keys.isEmpty()) about << "Key signatures: " << keys.joinIntoString ("; ") << ".\n";
        if (! metres.isEmpty()) about << "Metre: " << metres.joinIntoString ("; ") << ".\n";
        if (! tempi.isEmpty()) about << "Tempo and expression: " << tempi.joinIntoString ("; ") << ".\n";
        about << facts;
        addPieces (b, about, 0, "The score");
        if (words.isNotEmpty()) addPieces (b, words, 0, "The words sung");
        b.pieces.insert (b.pieces.end(), music.begin(), music.end());
        b.pages = 0;
        if (bars == 0) b.problem = "There is no music in it.";
        return b;
    }

    Book readMidi (const juce::File& f)
    {
        Book b;
        b.title = f.getFileNameWithoutExtension();
        juce::FileInputStream in (f);
        juce::MidiFile m;
        if (in.failedToOpen() || ! m.readFrom (in)) { b.problem = "It is damaged, or not a MIDI file."; return b; }
        const double ppq = m.getTimeFormat() > 0 ? m.getTimeFormat() : 480.0;
        juce::String about = "A MIDI file with " + juce::String (m.getNumTracks()) + (m.getNumTracks() == 1 ? " track.\n" : " tracks.\n");
        juce::StringArray heads;
        for (int t = 0; t < m.getNumTracks(); ++t)
        {
            juce::String name, line;
            int low = 200, high = -1, notes = 0, program = -1, shown = 0;
            for (auto* e : *m.getTrack (t))
            {
                const auto& x = e->message;
                const auto beat = juce::String (x.getTimeStamp() / ppq + 1.0, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
                if (x.isTrackNameEvent()) name = x.getTextFromTextMetaEvent();
                if (x.isTempoMetaEvent()) heads.addIfNotAlreadyThere (juce::String (60.0 / x.getTempoSecondsPerQuarterNote(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " beats a minute from beat " + beat);
                if (x.isTimeSignatureMetaEvent()) { int n = 4, d = 4; x.getTimeSignatureInfo (n, d); heads.addIfNotAlreadyThere (juce::String (n) + "/" + juce::String (d) + " from beat " + beat); }
                if (x.isKeySignatureMetaEvent()) heads.addIfNotAlreadyThere (keyName (x.getKeySignatureNumberOfSharpsOrFlats(), ! x.isKeySignatureMajorKey()) + " from beat " + beat);
                if (x.isTextMetaEvent() && ! x.isTrackNameEvent() && heads.size() < 60) heads.addIfNotAlreadyThere ("\"" + x.getTextFromTextMetaEvent().substring (0, 120) + "\"");
                if (x.isProgramChange() && program < 0) program = x.getProgramChangeNumber();
                if (x.isNoteOn())
                {
                    ++notes; low = juce::jmin (low, x.getNoteNumber()); high = juce::jmax (high, x.getNoteNumber());
                    if (++shown <= 1500) line << noteName (x.getNoteNumber(), true) << " (" << beat << ") ";
                }
            }
            if (notes == 0) continue;
            if (name.isEmpty()) name = "Track " + juce::String (t + 1);
            about << name << ": " << notes << " notes, from " << noteName (low, true) << " to " << noteName (high, true) << (program >= 0 ? juce::String (", ") + juce::MidiMessage::getGMInstrumentName (program) : juce::String()) << ".\n";
            addPieces (b, "Its notes, each with the beat it starts on: " + line, 0, name);
        }
        if (! heads.isEmpty()) about << heads.joinIntoString ("; ") << ".\n";
        Book first;
        addPieces (first, about, 0, "The file");
        b.pieces.insert (b.pieces.begin(), first.pieces.begin(), first.pieces.end());
        return b;
    }

    static juce::String scoreInside (const juce::MemoryBlock& mxl)
    {
        juce::MemoryInputStream in (mxl, false);
        juce::ZipFile z (in);
        const auto inside = zipText (z, "META-INF/container.xml").fromFirstOccurrenceOf ("full-path=\"", false, true).upToFirstOccurrenceOf ("\"", false, false);
        if (inside.isNotEmpty()) return zipText (z, inside, 200 * 1024 * 1024);
        for (int i = 0; i < z.getNumEntries(); ++i) if (const auto n = z.getEntry (i)->filename; n.endsWithIgnoreCase (".xml") || n.endsWithIgnoreCase (".musicxml")) if (! n.startsWith ("META-INF")) return zipText (z, n, 200 * 1024 * 1024);
        return {};
    }

    Book readZip (const juce::File& f, const ReadingOptions& o)
    {
        Book b;
        b.title = f.getFileNameWithoutExtension();
        juce::ZipFile z (f);
        juce::StringArray pages;
        for (int i = 0; i < z.getNumEntries(); ++i)
        {
            const auto name = z.getEntry (i)->filename;
            if (name.endsWithIgnoreCase (".epub"))
            {
                juce::TemporaryFile t (".epub");
                {
                    std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i));
                    juce::FileOutputStream out (t.getFile());
                    if (in == nullptr || out.failedToOpen() || out.writeFromInputStream (*in, -1) != z.getEntry (i)->uncompressedSize) { b.problem = "It could not be unpacked: it is damaged, or there is no room."; return b; }
                }
                return readEpub (t.getFile(), o);
            }
            if (name.endsWithIgnoreCase (".html") || name.endsWithIgnoreCase (".htm")) pages.add (name);
        }
        pages.sortNatural();
        for (int i = 0; i < pages.size(); ++i)
        {
            if (stopped (o)) { b.problem = "cancelled"; return b; }
            if (o.step) o.step (i + 1, pages.size());
            const auto one = readWebPage (zipText (z, pages[i]), pages[i].fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false));
            // a page's own title stands over each of its parts: "Noise Reduction: Settings"
            for (auto p : one.pieces) { p.heading = p.heading.isEmpty() || p.heading == one.title ? one.title : one.title + ": " + p.heading; b.pieces.push_back (std::move (p)); }
        }
        if (b.pieces.empty()) b.problem = pages.isEmpty() ? "There is no EPUB and no web page in it." : "There is no text in it.";
        return b;
    }

    Book readBook (const juce::File& f, const ReadingOptions& o)
    {
        Book b;
        const auto name = f.getFileNameWithoutExtension();
        if (! f.existsAsFile()) { b.problem = "It is not there any more."; return b; }
        if (f.hasFileExtension ("pdf")) b = readPdf (f, o);
        else if (f.hasFileExtension ("epub")) b = readEpub (f, o);
        else if (f.hasFileExtension ("zip")) b = readZip (f, o);
        else if (f.hasFileExtension ("mid;midi")) b = readMidi (f);
        else
        {
            juce::MemoryBlock data;
            if (f.getSize() > 200 * 1024 * 1024) { b.problem = "It is too large to be a text."; return b; }
            f.loadFileAsData (data);
            if (f.hasFileExtension ("mxl")) b = readScore (scoreInside (data), name);
            else if (f.hasFileExtension ("musicxml;xml")) b = readScore (lettersOf (data), name);
            else if (f.hasFileExtension ("html;htm;xhtml")) b = readWebPage (lettersOf (data), name);
            else if (f.hasFileExtension ("txt;md")) b = readPlain (lettersOf (data), name);
            else b.problem = "Tonkori cannot read this kind of file.";
        }
        if (b.title.trim().isEmpty()) b.title = name;
        return b;
    }

    //==============================================================================
    juce::String readBookExport (const juce::File& f, const Put& put, const ReadingOptions& o)
    {
        const auto root = juce::parseXML (f);
        auto* channel = root != nullptr ? root->getChildByName ("channel") : nullptr;
        if (channel == nullptr) return "It is damaged, or not the book's export.";
        struct Chapter { juce::String id, title, html, link; int order = 0, part = 0; };
        std::map<juce::String, std::pair<int, juce::String>> parts;  // by id: its place, its title
        std::vector<Chapter> chapters;
        for (auto* i : channel->getChildWithTagNameIterator ("item"))
        {
            auto of = [i] (const char* tag) { return i->getChildElementAllSubText (tag, {}); };
            const auto kind = of ("wp:post_type");
            if (of ("wp:status") != "publish" && of ("wp:status") != "web-only") continue;          // a chapter its authors have not published
            if (kind == "part") parts[of ("wp:post_id")] = { of ("wp:menu_order").getIntValue(), of ("title").trim() };
            if (kind == "chapter" || kind == "front-matter" || kind == "back-matter")
                chapters.push_back ({ of ("wp:post_id"), of ("title").trim(), of ("content:encoded"), of ("link"), of ("wp:menu_order").getIntValue() + (kind == "chapter" ? 0 : kind == "front-matter" ? -1000 : 1000000), of ("wp:post_parent").getIntValue() });
        }
        std::sort (chapters.begin(), chapters.end(), [&] (const Chapter& a, const Chapter& b)
        {
            const int pa = parts[juce::String (a.part)].first, pb = parts[juce::String (b.part)].first;
            return std::make_tuple (pa, a.order, a.id) < std::make_tuple (pb, b.order, b.id);
        });
        int n = 0;
        for (auto& c : chapters)
        {
            if (stopped (o)) return "cancelled";
            ++n;
            if (o.step) o.step (n, (int) chapters.size());
            Book b;
            addPieces (b, plainOf (c.html), 0, c.title);
            if (b.pieces.empty()) continue;
            const auto part = parts[juce::String (c.part)].second;
            if (! put ({ c.id, plainOf ("<p>" + c.title + "</p>") + (part.isNotEmpty() ? " (" + part + ")" : juce::String()), c.link, b.pieces })) return "cancelled";
        }
        return n > 0 ? juce::String() : "There are no chapters in it.";
    }

    juce::String readScoreSet (const juce::File& f, const Put& put, const ReadingOptions& o)
    {
        juce::ZipFile z (f);
        std::vector<int> scores;
        for (int i = 0; i < z.getNumEntries(); ++i) if (z.getEntry (i)->filename.endsWithIgnoreCase (".mxl")) scores.push_back (i);
        if (scores.empty()) return "There are no scores in it.";
        int n = 0;
        for (int i : scores)
        {
            if (stopped (o)) return "cancelled";
            ++n;
            if (o.step) o.step (n, (int) scores.size());
            // .../scores/Beethoven,_Ludwig_van/6_Lieder,_Op.48/2_Die_Liebe_des_Nächsten/lc4946378.mxl
            const auto path = z.getEntry (i)->filename.fromFirstOccurrenceOf ("/scores/", false, false);
            auto parts = juce::StringArray::fromTokens (path, "/", {});
            parts.remove (parts.size() - 1);
            parts.removeString ("_");
            for (auto& p : parts) p = p.replaceCharacter ('_', ' ');
            std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i));
            juce::MemoryBlock data;
            if (in == nullptr || in->readIntoMemoryBlock (data) == 0) continue;
            const auto b = readScore (scoreInside (data), parts.joinIntoString (", "));
            if (! b.ok()) continue;                                  // one that cannot be read does not hold up the rest
            if (! put ({ path, parts.joinIntoString (", "), b.licence, b.pieces })) return "cancelled";
        }
        return {};
    }

    juce::String readAnalyses (const juce::File& f, const Put& put, const ReadingOptions& o, int* leftOut)
    {
        juce::ZipFile z (f);
        std::vector<int> files;
        for (int i = 0; i < z.getNumEntries(); ++i) if (const auto n = z.getEntry (i)->filename; n.contains ("/Corpus/") && n.fromLastOccurrenceOf ("/", false, false).startsWith ("analysis") && n.endsWith (".txt")) files.push_back (i);
        if (files.empty()) return "There are no analyses in it.";
        int n = 0, out = 0;
        for (int i : files)
        {
            if (stopped (o)) return "cancelled";
            ++n;
            if (o.step) o.step (n, (int) files.size());
            const auto name = z.getEntry (i)->filename;
            const auto t = zipText (z, name);
            // a third of them carry another licence than the collection's (docs/AUDIT-LLM-LIBRARY-FILES.md, 4): left out
            if (t.contains ("NC-SA") || t.contains ("NC ")) { ++out; continue; }
            auto parts = juce::StringArray::fromTokens (name.fromFirstOccurrenceOf ("/Corpus/", false, false).upToLastOccurrenceOf ("/", false, false), "/", {});
            const auto set = parts[0].replaceCharacter ('_', ' ');
            parts.remove (0);
            for (auto& p : parts) p = p.replaceCharacter ('_', ' ');
            Book b;
            addPieces (b, "A harmonic analysis in Roman numerals, bar by bar: m is the bar, b the beat; a key stands before what is in it; capitals are major chords, small letters minor ones.\n" + keysInWords (t), 0, set);
            if (! put ({ name.fromFirstOccurrenceOf ("/Corpus/", false, false), parts.joinIntoString (", ") + ", harmonic analysis", "CC BY-SA 4.0", b.pieces })) return "cancelled";
        }
        if (leftOut != nullptr) *leftOut = out;
        return {};
    }

    juce::String readSolos (const juce::File& f, const Put& put, const ReadingOptions& o)
    {
       #if TONKORI_SQLITE
        sqlite3* db = nullptr;
        const juce::ScopeGuard closing { [&db] { sqlite3_close (db); } };
        if (sqlite3_open_v2 (f.getFullPathName().toRawUTF8(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) return "It is damaged, or not the solos' database.";
        struct Rows
        {
            sqlite3_stmt* s = nullptr;
            Rows (sqlite3* d, const char* q) { sqlite3_prepare_v2 (d, q, -1, &s, nullptr); }
            ~Rows() { sqlite3_finalize (s); }
            bool next() { return s != nullptr && sqlite3_step (s) == SQLITE_ROW; }
            juce::String text (int i) { const auto* t = sqlite3_column_text (s, i); return t != nullptr ? juce::String::fromUTF8 (reinterpret_cast<const char*> (t)) : juce::String(); }
            int number (int i) { return sqlite3_column_int (s, i); }
        };
        Rows solos (db, "SELECT s.melid, s.performer, s.title, s.instrument, s.style, s.avgtempo, s.rhythmfeel, s.key, s.signature, s.chord_changes, s.chorus_count, c.composer, c.form, c.template, t.lineup, t.recordingdate, r.recordtitle, s.solopart "
                        "FROM solo_info s LEFT JOIN composition_info c ON c.compid = s.compid LEFT JOIN track_info t ON t.trackid = s.trackid LEFT JOIN record_info r ON r.recordid = s.recordid ORDER BY s.melid");
        if (solos.s == nullptr) return "It is not the solos' database.";
        static const std::map<juce::String, const char*> instruments { { "as", "alto saxophone" }, { "ts", "tenor saxophone" }, { "bs", "baritone saxophone" }, { "ss", "soprano saxophone" }, { "ts-c", "C melody saxophone" }, { "tp", "trumpet" }, { "cor", "cornet" }, { "tb", "trombone" },
                                                                       { "cl", "clarinet" }, { "bcl", "bass clarinet" }, { "g", "guitar" }, { "p", "piano" }, { "vib", "vibraphone" } };
        int n = 0;
        while (solos.next())
        {
            if (stopped (o)) return "cancelled";
            ++n;
            if (o.step) o.step (n, 456);
            const int id = solos.number (0);
            const auto in = instruments.find (solos.text (3));
            const auto what = in != instruments.end() ? juce::String (in->second) : solos.text (3);
            const auto title = solos.text (1) + ", " + solos.text (2) + (solos.number (17) > 1 ? " (solo " + solos.text (17) + ")" : juce::String());
            const bool flats = solos.text (7).containsChar ('b') || solos.text (7).startsWith ("F") || solos.text (7).startsWith ("C-min") || solos.text (7).startsWith ("G-min") || solos.text (7).startsWith ("D-min");
            juce::String about;
            about << "A transcribed jazz solo: " << solos.text (1) << " on " << what << " in " << solos.text (2) << (solos.text (11).isNotEmpty() ? ", composed by " + solos.text (11) : juce::String()) << ".\n"
                  << "Style: " << solos.text (4).toLowerCase() << ". Tempo: " << tonkori::numbers::whole (solos.text (5).getDoubleValue()) << " beats a minute, " << solos.text (6).toLowerCase() << ". Key: " << solos.text (7) << ". Metre: " << solos.text (8) << ". Choruses: " << solos.text (10) << ".\n";
            if (solos.text (12).isNotEmpty()) about << "Form: " << solos.text (12) << (solos.text (13).isNotEmpty() ? ", on " + solos.text (13) : juce::String()) << ".\n";
            about << "Players: " << solos.text (14) << ". Recorded: " << solos.text (15) << ". Record: " << solos.text (16) << ".\n";
            Document d { "solo-" + juce::String (id), title, "ODbL 1.0", {} };
            Book b;
            addPieces (b, about, 0, "The solo");
            addPieces (b, "Chord changes:\n" + solos.text (9), 0, "The changes");
            // its notes, bar by bar, with the chord over each bar
            std::map<int, juce::String> chords;
            {
                Rows beats (db, ("SELECT bar, chord FROM beats WHERE melid = " + juce::String (id) + " AND chord <> '' ORDER BY beatid").toRawUTF8());
                while (beats.next()) { auto& c = chords[beats.number (0)]; const auto x = beats.text (1); if (x != "NC" && ! c.endsWith (x)) c << (c.isEmpty() ? "" : " ") << x; }
            }
            Rows notes (db, ("SELECT bar, pitch FROM melody WHERE melid = " + juce::String (id) + " ORDER BY eventid").toRawUTF8());
            juce::String line, chord;
            int bar = -10000, from = 1;
            auto putBars = [&] (int to) { if (line.isNotEmpty()) b.pieces.push_back ({ 0, "Bars " + juce::String (from) + " to " + juce::String (to), line }); line = {}; from = to + 1; };
            while (notes.next())
            {
                if (const int at = notes.number (0); at != bar)
                {
                    if (bar != -10000 && (at - 1) / 8 != (bar - 1) / 8) putBars (at - 1);
                    if (line.isEmpty()) from = at;
                    bar = at;
                    if (chords.count (at) > 0) chord = chords[at];
                    line << (line.isEmpty() ? "" : " | ") << at << (chord.isNotEmpty() ? " (" + chord + ")" : juce::String()) << ":";
                }
                line << " " << noteName (juce::roundToInt (notes.text (1).getDoubleValue()), flats);
            }
            putBars (bar);
            d.pieces = std::move (b.pieces);
            if (! put (d)) return "cancelled";
        }
        return n > 0 ? juce::String() : "There are no solos in it.";
       #else
        juce::ignoreUnused (f, put, o);
        return "This copy of Tonkori was built without the reader for that file.";
       #endif
    }

   #if JUCE_MAC
    Book readPdf (const juce::File& f, const ReadingOptions& o)
    {
        Book b;
        const auto t = pdfText (f.getFullPathName().toStdString(), [&o] (int page, int of) { if (o.step) o.step (page, of); return ! stopped (o); });
        b.title = juce::String::fromUTF8 (t.title.c_str()).trim();
        b.author = realAuthor (juce::String::fromUTF8 (t.author.c_str()));
        b.problem = juce::String::fromUTF8 (t.problem.c_str());
        // what a page-making program puts there when nobody wrote a title
        if (b.title.length() < 4 || b.title.endsWithIgnoreCase (".indd") || b.title.endsWithIgnoreCase (".doc") || b.title.endsWithIgnoreCase (".docx") || b.title.startsWithIgnoreCase ("untitled") || b.title.startsWithIgnoreCase ("microsoft word")) b.title = f.getFileNameWithoutExtension();
        if (! b.ok()) return b;
        b.pages = (int) t.pages.size();
        for (int i = 0; i < b.pages; ++i)
        {
            const auto& p = t.pages[(size_t) i];
            const auto words = juce::String::fromUTF8 (p.text.data(), (int) p.text.size());
            if (p.picture) { ++b.pictures; b.pictureWords += (int) text::words (p.text).size(); }
            if (words.trim().isNotEmpty()) addPieces (b, words, i + 1);
        }
        if (b.pieces.empty()) b.problem = "There is no text in it, and none could be read from its pictures.";
        return b;
    }
   #else
    // Tonkori is a Mac program; elsewhere (the tests' other machine) a PDF is read by the system's own tool when it is there
    Book readPdf (const juce::File& f, const ReadingOptions& o)
    {
        Book b;
        b.title = f.getFileNameWithoutExtension();
        juce::ChildProcess p;
        if (! p.start (juce::StringArray { "pdftotext", "-enc", "UTF-8", f.getFullPathName(), "-" }, juce::ChildProcess::wantStdOut)) { b.problem = "There is no PDF reader on this system."; return b; }
        const auto pages = juce::StringArray::fromTokens (p.readAllProcessOutput(), "\f", {});
        for (int i = 0; i < pages.size(); ++i)
        {
            if (stopped (o)) { b.problem = "cancelled"; return b; }
            if (o.step) o.step (i + 1, pages.size());
            if (pages[i].trim().isNotEmpty()) addPieces (b, pages[i], i + 1);
        }
        b.pages = juce::jmax (0, pages.size() - 1);
        if (b.pieces.empty()) b.problem = "There is no text in it.";
        return b;
    }
   #endif
}
