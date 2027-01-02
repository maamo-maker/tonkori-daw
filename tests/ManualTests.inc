// Included by EngineSelfTest.cpp. Group 208: Help > User's Manual.
// The owner, 23 Dec 2026: the user's manual in the Help menu. Written before the command and the packer.
// The owner, 1 Jan 2027: the plug-ins' booklet beside it. Written before the command.

#include "../src/help/UserManual.h"

namespace manualtest
{
    /** What the page would ask the web for: anything loaded by a script, a style sheet, a font or a picture. (A link to
        read, <a href>, is not one.) */
    inline juce::StringArray loadsFromWeb (const juce::String& page)
    {
        juce::StringArray found;
        for (const char* mark : { "<script src=", "<link ", "@import", "src=\"http", "url(http", "url(\"http", "url('http" })
            for (int at = page.indexOf (mark); at >= 0 && found.size() < 10; at = page.indexOf (at + 1, mark))
                found.add (page.substring (at, at + 80));
        return found;
    }

    /** A PDF from its first line to its last: the end says where the table of its parts starts, and it starts there. */
    inline bool isWholePdf (const juce::File& f)
    {
        juce::FileInputStream in (f);
        if (! in.openedOk() || in.getTotalLength() < 1024) return false;
        const auto read = [&] (juce::int64 at, int bytes) { juce::MemoryBlock m; in.setPosition (at); in.readIntoMemoryBlock (m, bytes);
                                                            return juce::String::createStringFromData (m.getData(), (int) m.getSize()); };
        if (! read (0, 5).startsWith ("%PDF-")) return false;
        const auto tail = read (in.getTotalLength() - 64, 64);
        const auto table = tail.fromLastOccurrenceOf ("startxref", false, false).trim().getLargeIntValue();
        return tail.trimEnd().endsWith ("%%EOF") && table > 0 && table < in.getTotalLength() && read (table, 4) == "xref";
    }

    inline void tests (const juce::File& dir)
    {
        // ---- the file the build made
        const juce::File made (TONKORI_MANUAL_FILE);
        const juce::File source = juce::File (TONKORI_SOURCE_DIR).getChildFile ("docs/manual");
        check (made.existsAsFile() && made.getFileName() == tonkori::help::manualFileName,
               "User's Manual: the build packs it into one file (" + made.getFileName() + ", " + juce::String ((double) made.getSize() / 1048576.0, 1) + " MB)");
        const auto page = made.loadFileAsString();

        const auto web = loadsFromWeb (page);
        check (page.isNotEmpty() && web.isEmpty(), "and it loads nothing from the web, so it opens with no connection" + (web.isEmpty() ? juce::String() : " (loads: " + web.joinIntoString (" | ") + ")"));

        // ---- everything the manual names is in it
        juce::StringArray missing;
        int chapters = 0, pictures = 0;
        const auto has = [&] (const juce::String& path) { if (! page.contains ("\"" + path + "\":")) missing.add (path); };
        const auto manual = juce::JSON::parse (source.getChildFile ("manual.json"));
        if (auto* parts = manual["parts"].getArray())
            for (auto& part : *parts)
                if (auto* list = part["chapters"].getArray())
                    for (auto& c : *list)
                    {
                        ++chapters;
                        has ("chapters/" + c["file"].toString());
                        if (c["art"].toString().isNotEmpty()) has (c["art"].toString());
                    }
        const auto shots = juce::JSON::parse (source.getChildFile ("ref/shots.json"));
        if (auto* o = shots.getDynamicObject())
            for (auto& p : o->getProperties()) { ++pictures; has ("shots/" + p.name.toString() + ".webp"); }
        check (chapters >= 55 && pictures >= 300 && missing.isEmpty(),
               "and holds every chapter (" + juce::String (chapters) + ") and every picture (" + juce::String (pictures) + ")"
                   + (missing.isEmpty() ? juce::String() : "; missing " + juce::String (missing.size()) + ": " + missing.joinIntoString (", ").substring (0, 400)));

        // ---- where the app finds it: in the Mac's bundle, or beside the program elsewhere; never something that is not there
        const auto place = dir.getChildFile ("manual-places");
        const auto app = place.getChildFile ("Tonkori DAW.app"), program = place.getChildFile ("linux/Tonkori DAW"), bare = place.getChildFile ("bare/Tonkori DAW");
        const auto inBundle = app.getChildFile ("Contents/Resources").getChildFile (tonkori::help::manualFileName), beside = program.getSiblingFile (tonkori::help::manualFileName);
        inBundle.create(); beside.create(); bare.create();
        check (tonkori::help::manualFor (app) == inBundle && tonkori::help::manualFor (program) == beside && tonkori::help::manualFor (bare) == juce::File(),
               "User's Manual: found in the Mac app's Resources, or beside the program; nothing when it is not there");

        // ---- the booklet of the plug-ins: a whole PDF, and found in the same two places
        const auto booklet = juce::File (TONKORI_SOURCE_DIR).getChildFile ("docs/booklet").getChildFile (tonkori::help::bookletFileName);
        check (isWholePdf (booklet), "Plug-ins Booklet: a whole PDF (" + booklet.getFileName() + ", " + juce::String ((double) booklet.getSize() / 1048576.0, 1) + " MB)");
        const auto cut = place.getChildFile ("cut.pdf");
        {
            juce::MemoryBlock start;
            if (juce::FileInputStream in { booklet }; in.openedOk()) in.readIntoMemoryBlock (start, 1 << 20);
            cut.replaceWithData (start.getData(), start.getSize());
        }
        check (! isWholePdf (cut), "and the check sees one that was cut short");
        check (tonkori::help::bookletFor (app) == juce::File() && tonkori::help::bookletFor (program) == juce::File(), "Plug-ins Booklet: nothing when it is not in the app");
        const auto bookletIn = inBundle.getSiblingFile (tonkori::help::bookletFileName), bookletBeside = beside.getSiblingFile (tonkori::help::bookletFileName);
        bookletIn.create(); bookletBeside.create();
        check (tonkori::help::bookletFor (app) == bookletIn && tonkori::help::bookletFor (program) == bookletBeside,
               "and found in the Mac app's Resources, or beside the program");
        place.deleteRecursively();
    }
}
