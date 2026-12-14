// Included by EngineSelfTest.cpp. Group 143: the trademark notice (docs/TRADEMARKS.md).
//  - The owner is one constant (CMakeLists.txt, TONKORI_TRADEMARK_OWNER), shown in Tonkori DAW > About Tonkori DAW
//    with the tree, the word TONKORI and the line naming the marks; the macOS bundle's NSHumanReadableCopyright
//    carries the same owner.
//  - ™ appears only in the About window, the bundle and release notes: no built-in's name, full title, former name,
//    parameter (automation lane) or factory preset or chain name carries it.
//  - Outside the app Triple Point is "Tonkori Triple Point" (README, release-notes headings, the About line); inside
//    it stays "Triple Point".
//  - docs/TRADEMARKS.md lists the marks and the plain names, and every built-in's name is one of them (a new name is
//    cleared before it enters code).

namespace trademarktest
{
    namespace fx = tonkori::fx;
    namespace brand = tonkori::brand;

    inline juce::File source (const juce::String& rel) { return juce::File (TONKORI_SOURCE_DIR).getChildFile (rel); }

    inline bool hasMarkSign (const juce::String& s)
    {
        return s.contains (brand::tm()) || s.contains (juce::String::fromUTF8 ("\xc2\xae"));     // ™ or ®
    }

    /** The build folder: the one holding TonkoriDAW_artefacts, found upward from this test's own executable. */
    inline juce::File buildFolder()
    {
        auto d = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        for (int i = 0; i < 6 && d.exists(); ++i, d = d.getParentDirectory())
            if (d.getChildFile ("TonkoriDAW_artefacts").isDirectory()) return d;
        return {};
    }

    /** The value after <key>NSHumanReadableCopyright</key> in a plist file; empty if none. */
    inline juce::String plistCopyright (const juce::File& f)
    {
        auto xml = juce::parseXML (f);
        if (xml == nullptr) return {};
        if (auto* dict = xml->getChildByName ("dict"))
            for (int i = 0; i + 1 < dict->getNumChildElements(); ++i)
                if (dict->getChildElement (i)->hasTagName ("key") && dict->getChildElement (i)->getAllSubText() == "NSHumanReadableCopyright")
                    return dict->getChildElement (i + 1)->getAllSubText();
        return {};
    }

    inline void tests()
    {
        // ===== one constant for the owner, and the lines built from it
        {
            const auto cmake = source ("CMakeLists.txt").loadFileAsString();
            int literals = 0;
            for (auto& f : source ("src").findChildFiles (juce::File::findFiles, true, "*.h;*.cpp;*.inc;*.in"))
                if (f.loadFileAsString().contains ("Tonkori Recording Studio")) ++literals;
            const auto line = brand::trademarkLine();
            check (brand::owner() == "Tonkori Recording Studio" && cmake.contains ("set(TONKORI_TRADEMARK_OWNER \"" + brand::owner() + "\")")
                       && literals == 0
                       && line == juce::String::fromUTF8 ("TONKORI\xe2\x84\xa2, the Tonkori tree logo, Tonkori Triple Point\xe2\x84\xa2 and Parhelion\xe2\x84\xa2 are trademarks of ") + brand::owner() + "."
                       && brand::bundleCopyright() == juce::String::fromUTF8 ("\xc2\xa9 ") + juce::String (brand::copyrightYear()) + " " + brand::owner()
                                                          + ". TONKORI is a trademark of " + brand::owner() + "."
                       && brand::copyrightYear() >= 2026,
                   "Trademarks: the owner is one constant in CMakeLists.txt (\"" + brand::owner() + "\", in no source file), and the notice and the bundle's copyright are built from it");
        }

        // ===== the About window: the tree and TONKORI, the name, the copyright, and the trademark line in full
        {
            tonkori::ui::LookAndFeel lnf;
            juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
            tonkori::ui::about::Window w ("0.5.0 (build 64)", false);
            auto* p = w.panel();
            bool ok = p != nullptr;
            juce::String why;
            if (p != nullptr)
            {
                auto& n = p->noticeText();
                const auto img = p->createComponentSnapshot (p->getLocalBounds(), true, 1.0f);
                auto inkIn = [&img] (juce::Rectangle<int> r)
                {
                    int lit = 0;
                    const auto bg = tonkori::ui::colours::panel;
                    for (int y = r.getY(); y < r.getBottom(); ++y)
                        for (int x = r.getX(); x < r.getRight(); ++x)
                        {
                            const auto c = img.getPixelAt (x, y);
                            if (std::abs (c.getBrightness() - bg.getBrightness()) > 0.25f) ++lit;
                        }
                    return lit;
                };
                const auto tree = p->treeArea().toNearestInt();
                const int treeInk = inkIn (tree), lastLineInk = inkIn (n.getBounds().withTrimmedTop (juce::jmax (0, n.getHeight() - juce::roundToInt (n.getFont().getHeight()))));
                const bool inside = p->getLocalBounds().contains (n.getBounds()) && p->getLocalBounds().contains (p->wordmarkLabel().getBounds());
                ok = w.getName() == "About Tonkori DAW" && ! hasMarkSign (w.getName())
                     && n.getText() == brand::trademarkLine() && n.getText().contains (brand::owner()) && n.isVisible()
                     && n.lines() >= 2 && n.getHeight() >= n.heightFor (n.getWidth()) && inside
                     && p->wordmarkLabel().getText() == "TONKORI" && p->nameLabel().getText() == "Tonkori DAW"
                     && p->copyrightText().getText() == brand::copyrightLine()
                     && treeInk > tree.getWidth() * tree.getHeight() / 8 && lastLineInk > 20;
                // TONKORI_ABOUT_PNG=<file>: the window's content at 2x, to look at
                const auto png = juce::SystemStats::getEnvironmentVariable ("TONKORI_ABOUT_PNG", {});
                if (png.isNotEmpty())
                {
                    juce::File out (png);
                    out.deleteFile();
                    juce::FileOutputStream os (out);
                    juce::PNGImageFormat().writeImageToStream (p->createComponentSnapshot (p->getLocalBounds(), true, 2.0f), os);
                }
                why = juce::String (n.lines()) + " lines, tree ink " + juce::String (treeInk) + " px, last line ink " + juce::String (lastLineInk) + " px";
            }
            check (ok, "Trademarks: About Tonkori DAW shows the tree, TONKORI, and \"" + brand::trademarkLine() + "\" whole (" + why + ")");
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        // ===== the bundle: NSHumanReadableCopyright is the line with the owner (macOS: the generated Info.plist, and
        // the app's own when it is built; elsewhere, the settings JUCE writes the plist from)
        {
            const auto build = buildFolder();
            const auto juceDir = build.getChildFile ("TonkoriDAW_artefacts/JuceLibraryCode");
            juce::StringArray seen;
            bool ok = build.exists();
           #if JUCE_MAC
            const auto generated = juceDir.getChildFile ("TonkoriDAW/Info.plist");
            ok = ok && plistCopyright (generated) == brand::bundleCopyright();
            seen.add ("generated plist: \"" + plistCopyright (generated) + "\"");
            for (auto cfg : { "Release", "Debug", "RelWithDebInfo" })
            {
                const auto app = build.getChildFile ("TonkoriDAW_artefacts").getChildFile (cfg).getChildFile ("Tonkori DAW.app/Contents/Info.plist");
                if (! app.existsAsFile()) continue;
                ok = ok && plistCopyright (app) == brand::bundleCopyright();
                seen.add (juce::String (cfg) + " app: \"" + plistCopyright (app) + "\"");
            }
           #else
            const auto info = juceDir.getChildFile ("Info.txt").loadFileAsString();
            ok = ok && info.contains ("<key>NSHumanReadableCopyright</key><string>" + brand::bundleCopyright() + "</string>");
            seen.add (juceDir.getChildFile ("Info.txt").existsAsFile() ? "Info.txt read" : "Info.txt missing");
           #endif
            check (ok, "Trademarks: the macOS bundle's copyright reads \"" + brand::bundleCopyright() + "\" (" + seen.joinIntoString ("; ") + ")");
        }

        // ===== ™ nowhere else: what menus, insert slots, window headers and automation lanes show for the built-ins
        {
            juce::StringArray carrying;
            for (auto& e : fx::catalogue())
            {
                for (auto& s : { e.info.name, e.info.titleTail, e.info.fullName(), e.info.category })
                    if (hasMarkSign (s)) carrying.add (e.info.id + ": " + s);
                for (auto& s : e.info.formerly) if (hasMarkSign (s)) carrying.add (e.info.id + " formerly " + s);
                if (auto p = e.create())
                {
                    for (auto* param : p->getParameters())
                        if (auto* named = dynamic_cast<juce::AudioProcessorParameterWithID*> (param); named != nullptr && hasMarkSign (named->getName (100)))
                            carrying.add (e.info.id + " parameter " + named->getName (100));
                    for (auto& pr : p->factoryPresets()) if (hasMarkSign (pr.name)) carrying.add (e.info.id + " preset " + pr.name);
                }
            }
            for (auto& b : tonkori::ui::builtIns()) if (hasMarkSign (b.name)) carrying.add (b.name);
            for (auto& c : tonkori::chains::factoryChains()) if (hasMarkSign (c.name)) carrying.add ("chain " + c.name);
            check (carrying.isEmpty(), "Trademarks: no built-in's name, header, former name, automation parameter, preset or chain carries the trademark sign ("
                                           + carrying.joinIntoString (", ") + ")");
        }

        // ===== Triple Point: "Triple Point" in the app, "Tonkori Triple Point" for people outside it
        {
            const auto readme = source ("README.md").loadFileAsString();
            const auto notes = source ("docs/RELEASE-NOTES-TRIPLE-POINT.md").loadFileAsString();
            const auto heading = notes.upToFirstOccurrenceOf ("\n", false, false);
            const fx::Info* tp = nullptr;
            for (auto& e : fx::catalogue()) if (e.info.id == "fx.kelvin") tp = &e.info;
            check (readme.contains ("\n| Tonkori Triple Point |") && ! readme.contains ("\n| Triple Point |") && heading.startsWith ("# ")
                       && heading.contains ("Tonkori Triple Point") && brand::trademarkLine().contains ("Tonkori Triple Point")
                       && tp != nullptr && tp->name == "Triple Point",
                   "Trademarks: Tonkori Triple Point in the README's product list, the release notes' heading and the About line; Triple Point in the app");
        }

        // ===== docs/TRADEMARKS.md: the marks, the plain names, the rules; every built-in's name is cleared there
        {
            const auto doc = source ("docs/TRADEMARKS.md").loadFileAsString();
            const juce::StringArray marks { "TONKORI", "Tonkori tree", "TONKORI TRIPLE POINT", "PARHELION", "EARTHSHINE", "PERMEANCE", "SPRINGTIDE",
                                            "ESCAPEMENT", "NOCTILUCA", "PALIMPSEST", "QUINTILE", "NODALINE", "DRUMLIN", "LEVANTER", "CANTORIA",
                                            "VOLERY", "EPHEMERIS" };
            juce::StringArray missing;
            for (auto& m : marks) if (! doc.contains ("| " + m + " |")) missing.add (m);

            // the plain names: the cells of the table under "## Plain names", split at commas
            juce::StringArray plain;
            const auto section = doc.fromFirstOccurrenceOf ("## Plain names", false, false).upToFirstOccurrenceOf ("\n## ", false, false);
            for (auto& row : juce::StringArray::fromLines (section))
            {
                auto cells = juce::StringArray::fromTokens (row, "|", "");
                cells.trim();
                cells.removeEmptyStrings();
                if (cells.size() == 2 && ! cells[0].startsWith ("Family") && ! cells[0].startsWith ("---"))
                    for (auto n : juce::StringArray::fromTokens (cells[1], ",", "")) plain.add (n.trim());
            }
            // every built-in's name: a plain name, or the in-app name of a filed mark
            juce::StringArray uncleared;
            for (auto& e : fx::catalogue())
                if (! plain.contains (e.info.name) && ! doc.contains ("| " + e.info.name + " |")) uncleared.add (e.info.name);
            const juce::StringArray rules { "Canadian Trademarks Database", "must not describe", "another company's product or brand name",
                                            "never names an instrument that is, or imitates, a tonkori", "`formerly`" };
            juce::StringArray noRule;
            for (auto& r : rules) if (! doc.contains (r)) noRule.add (r);
            check (missing.isEmpty() && plain.size() == 48 && uncleared.isEmpty() && noRule.isEmpty(),
                   "Trademarks: docs/TRADEMARKS.md lists the 17 marks, the 48 plain names and the naming rules, and every built-in's name is cleared there ("
                       + juce::String (plain.size()) + " plain names" + (missing.isEmpty() ? juce::String() : "; marks missing: " + missing.joinIntoString (", "))
                       + (uncleared.isEmpty() ? juce::String() : "; not cleared: " + uncleared.joinIntoString (", "))
                       + (noRule.isEmpty() ? juce::String() : "; rules missing: " + noRule.joinIntoString (", ")) + ")");
        }

        // ===== the Build 64 Miniatures plan (once it is on this branch): the new names only, and the naming rule
        {
            const auto prompt = source ("docs/prompts/BUILD64-MINIATURES.md");
            if (! prompt.existsAsFile())
                std::cout << "    (the Build 64 Miniatures plan is not on this branch: its names are checked once it is)" << std::endl;
            else
            {
                juce::String all;
                for (auto rel : { "docs/prompts/BUILD64-MINIATURES.md", "docs/RESEARCH-MINIATURES.md", "docs/SPRINT-TO-65.md" })
                    all << source (rel).loadFileAsString() << "\n";
                const juce::StringArray oldIds { "fx.distance", "fx.reel", "fx.coil", "fx.pendulum", "fx.moment", "fx.rewind", "inst.fivestrings",
                                                 "inst.glass", "inst.skin", "inst.reed", "inst.chorale", "inst.swarm", "note.orrery" };
                const juce::StringArray newIds { "fx.earthshine", "fx.permeance", "fx.springtide", "fx.escapement", "fx.noctiluca", "fx.palimpsest",
                                                 "inst.quintile", "inst.nodaline", "inst.drumlin", "inst.levanter", "inst.cantoria", "inst.volery",
                                                 "note.ephemeris" };
                juce::StringArray wrong;
                for (auto& id : oldIds) if (all.contains (id)) wrong.add ("still " + id);
                for (auto& id : newIds) if (! prompt.loadFileAsString().contains (id)) wrong.add ("no " + id);
                // Quintile is never called a tonkori: the instrument's word (lower case; "Tonkori" is the house mark) appears
                // in no line that names Quintile, nor anywhere in its own description
                bool inQuintile = false;
                for (auto& line : juce::StringArray::fromLines (all))
                {
                    if (line.startsWith ("- **")) inQuintile = line.startsWith ("- **Quintile.**");
                    else if (line.trim().isEmpty()) inQuintile = false;
                    juce::StringArray words;
                    words.addTokens (line, " ,.;:()*`|", "");
                    if ((inQuintile || line.contains ("Quintile")) && words.contains ("tonkori"))
                        wrong.add ("Quintile is called a tonkori: " + line.trim().substring (0, 80));
                }
                if (! prompt.loadFileAsString().removeCharacters ("*").contains ("1. One idea. The name suggests it without describing it; a name that describes the product cannot be registered."))
                    wrong.add ("rule 1 not replaced");
                check (wrong.isEmpty(), "Trademarks: the Build 64 Miniatures plan uses the 13 filed names and ids, and its rule 1 is the registrable-name rule ("
                                            + wrong.joinIntoString ("; ") + ")");
            }
        }
    }
}
