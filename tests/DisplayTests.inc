// Included by EngineSelfTest.cpp. What the user's manual found when it photographed every window of Build 79 in the
// light and the dark schemes (group 207). Each of these was seen in a picture first, and each is held here:
//   names      nine processors' windows cut their own names ("Opto L...", "...")
//   readable   the Immersive Monitor Section kept its dark ground in the light schemes, its words dark on dark;
//              its last speaker button lay over Clear Solo; the video windows and the shortcut list had colours of their own
//   buttons    a coloured button that is not available ("Export DDP...") could not be read
//   alerts     a message's icon lay over its words
//   tooltips   only the main window showed its tooltips
//   stages     Permeance's words ran under its reel; Triple Point's temperature was ice-white on paper
//   numbers    "83.3333 Hz": juce::String (x, 0) writes every digit it has
//   timecode   Markers as CSV and Session Info wrote the engine's own 24 fps, not the session's rate and start
//   lists      the Clip List and its options: markers are not clips; Settings > Appearance squeezed its last group flat
#include "../src/ui/ImmersiveMonitorSection.h"
#include "../src/ui/SettingsFit.h"
#include "../src/ui/GenericPluginEditor.h"
#include "../src/ui/TranscriptPanel.h"
#include "../src/plugins/PluginUI.h"
#include "../src/model/SessionFiles.h"
#include "../src/model/ClipList.h"
#include "../src/util/NumberText.h"
#include "../src/fx/FxProcessors.h"

namespace displaytest
{
    namespace fx = tonkori::fx;
    namespace ui = tonkori::ui;
    namespace col = tonkori::ui::colours;

    inline void collect (juce::Component& c, std::vector<juce::Component*>& out)
    {
        for (auto* k : c.getChildren()) if (k->isVisible()) { out.push_back (k); collect (*k, out); }
    }

    /** The colour most of an area has. */
    inline juce::Colour ground (const juce::Image& img, juce::Rectangle<int> area)
    {
        std::map<juce::uint32, int> n;
        area = area.getIntersection (img.getBounds());
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x) ++n[img.getPixelAt (x, y).getARGB()];
        juce::uint32 best = 0; int most = 0;
        for (auto& [c, k] : n) if (k > most) { most = k; best = c; }
        return juce::Colour (best);
    }
    /** The strongest contrast found in an area against its ground: what its words have, if it has any. */
    inline double inkContrast (const juce::Image& img, juce::Rectangle<int> area)
    {
        const auto bg = ground (img, area);
        area = area.getIntersection (img.getBounds());
        double best = 1.0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x) best = std::max (best, ui::contrastRatio (img.getPixelAt (x, y), bg));
        return best;
    }

    /** The part of a component that shows in its window: what its parents (a viewport, say) leave of it. */
    inline juce::Rectangle<int> shownPart (juce::Component& root, juce::Component& c)
    {
        auto r = root.getLocalArea (&c, c.getLocalBounds());
        for (auto* p = c.getParentComponent(); p != nullptr; p = p->getParentComponent())
        {
            r = r.getIntersection (root.getLocalArea (p, p->getLocalBounds()));
            if (p == &root) break;
        }
        return r;
    }

    /** The words of a window that cannot be read: every label's ink against the ground it is drawn on. */
    inline juce::StringArray unreadable (juce::Component& root, double least)
    {
        juce::StringArray bad;
        int read = 0;
        juce::Image img (juce::Image::ARGB, root.getWidth(), root.getHeight(), true);
        { juce::Graphics g (img); root.paintEntireComponent (g, true); }
        std::vector<juce::Component*> all; collect (root, all);
        for (auto* c : all)
            if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText().trim().isNotEmpty())
            {
                const auto area = shownPart (root, *l);
                if (area.getWidth() < l->getWidth() || area.getHeight() < l->getHeight()) continue;      // scrolled away, in part or whole
                const double r = inkContrast (img, area);
                ++read;
                if (r < least) bad.add ("\"" + l->getText().substring (0, 24) + "\" " + juce::String (r, 1));
            }
        if (read < 20) bad.add ("only " + juce::String (read) + " words found to read");
        return bad;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto was = col::schemeName;
        juce::StringArray schemes;
        for (auto& p : ui::palettes()) schemes.add (p.name);
        auto use = [] (const juce::String& s) { if (auto* p = ui::findPalette (s)) ui::applyPalette (*p); };

        // ---- names: every processor's window has room for its own name, at its own size
        {
            ui::LookAndFeel laf;
            juce::StringArray cut, short_;
            int windows = 0;
            for (auto& e : fx::catalogue())
            {
                auto p = fx::create (e.info.id);
                if (p == nullptr) continue;
                std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
                if (ed == nullptr) continue;
                ++windows;
                std::vector<juce::Component*> all; collect (*ed, all);
                bool found = false;
                for (auto* c : all)
                    if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText() == e.info.name)
                    {
                        found = true;
                        const float need = juce::GlyphArrangement::getStringWidth (l->getFont(), l->getText()) + (float) l->getBorderSize().getLeftAndRight();
                        if (need > (float) l->getWidth() + 0.5f) cut.add (e.info.name + " (" + tonkori::numbers::whole (l->getWidth()) + " of " + tonkori::numbers::whole (need) + ")");
                        break;
                    }
                if (! found) cut.add (e.info.name + " (no name)");
                // and every word on a button or a label, at 70 % of its width at the narrowest, where dots begin (one whose tooltip has
                // it all may end in dots)
                for (auto* c : all)
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText().length() > 1 && b->getComponentID() != "fx.presets")
                    {
                        const auto f = laf.getTextButtonFont (*b, b->getHeight());
                        const float need = juce::GlyphArrangement::getStringWidth (f, b->getButtonText()), room = (float) b->getWidth() - 2.0f * (float) juce::jmin (juce::roundToInt (f.getHeight() * 0.6f), 2 + juce::jmin (b->getHeight(), b->getWidth()) / 4);
                        const bool twoLines = b->getButtonText().containsChar (' ') && (float) b->getHeight() > f.getHeight() * 1.9f;
                        if (need * 0.7f > room * (twoLines ? 1.7f : 1.0f)) short_.add (e.info.name + ": \"" + b->getButtonText() + "\"");
                    }
                    else if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText().isNotEmpty() && ! l->getTooltip().isNotEmpty())
                    {
                        const auto inner = l->getBorderSize().subtractedFrom (l->getLocalBounds());
                        const int lines = juce::jmax (1, (int) ((float) inner.getHeight() / l->getFont().getHeight()));
                        float need = 0.0f;
                        for (auto& part : juce::StringArray::fromLines (l->getText())) need += juce::GlyphArrangement::getStringWidth (l->getFont(), part);
                        if (need * 0.7f > (float) inner.getWidth() * (lines > 1 ? (float) lines * 0.9f : 1.0f)) short_.add (e.info.name + ": \"" + l->getText().substring (0, 30) + "\"");
                    }
                }
                p->editorBeingDeleted (ed.get());
            }
            check (cut.isEmpty() && windows >= 58, juce::String (windows) + " processors' windows show their whole name" + (cut.isEmpty() ? juce::String() : " (cut: " + cut.joinIntoString (", ") + ")"));
            check (short_.isEmpty(), "and every word on their buttons and labels" + (short_.isEmpty() ? juce::String() : " (not: " + juce::String (short_.size()) + ": " + short_.joinIntoString ("; ").substring (0, 3000) + ")"));
        }

        // ---- readable: the Immersive Monitor Section in the eight schemes, and its buttons beside each other
        {
            juce::StringArray bad, over;
            tonkori::immersive::engine::registerTypes (engine);
            for (const char* layout : { "7.1.4", "22.2" })
            {
                auto edit = te::createEmptyEdit (engine, dir.getChildFile ("display-monitor.tki"));
                tonkori::immersive::scene::setOutputLayout (*edit, tonkori::immersive::preset (layout), nullptr);
                auto plugin = edit->getPluginCache().createNewPlugin (tonkori::immersive::engine::MonitorPlugin::xmlTypeName, {});
                auto* mon = dynamic_cast<tonkori::immersive::engine::MonitorPlugin*> (plugin.get());
                if (mon == nullptr) { bad.add ("no monitor"); break; }
                for (auto& s : schemes)
                {
                    use (s);
                    ui::LookAndFeel laf;
                    juce::LookAndFeel::setDefaultLookAndFeel (&laf);
                    {
                        ui::ImmersiveMonitorSection section (*mon);
                        section.setLookAndFeel (&laf);
                        for (auto& b : unreadable (section, 3.0)) bad.add (s + " " + layout + ": " + b);
                        if (s == schemes[0])
                        {
                            std::vector<juce::Component*> all; collect (section, all);
                            std::vector<juce::TextButton*> buttons;
                            for (auto* c : all) if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getParentComponent() == &section) buttons.push_back (b);
                            for (size_t i = 0; i < buttons.size(); ++i)
                            {
                                if (! section.getLocalBounds().contains (buttons[i]->getBounds())) over.add (layout + juce::String (": ") + buttons[i]->getButtonText() + " outside");
                                for (size_t k = i + 1; k < buttons.size(); ++k)
                                    if (buttons[i]->getBounds().intersects (buttons[k]->getBounds())) over.add (layout + juce::String (": ") + buttons[i]->getButtonText() + " over " + buttons[k]->getButtonText());
                            }
                        }
                        section.setLookAndFeel (nullptr);
                    }
                    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
                }
            }
            check (bad.isEmpty(), "The Immersive Monitor Section can be read in all eight schemes" + (bad.isEmpty() ? juce::String() : " (not: " + juce::String (bad.size()) + ", such as " + bad[0] + ")"));
            check (over.isEmpty(), "Its speaker buttons stand beside each other and beside Clear Solo, in 7.1.4 and 22.2" + (over.isEmpty() ? juce::String() : " (" + over.joinIntoString (", ").substring (0, 200) + ")"));
        }

        // ---- tooltips: in every window, not only the main one
        {
            ui::Tooltips tips;
            const juce::String main = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src/MainComponent.h").loadFileAsString();
            check (tips.getParentComponent() == nullptr && main.contains ("ui::Tooltips tooltips;") && ! main.contains ("juce::TooltipWindow"),
                   "Tooltips belong to the desktop, so the plug-in windows, the floating mixer and Settings show theirs");

            // and seen: the pointer rests on a button of a window that is not the main one (the app must be the front one, so
            // this part is left out where it cannot be)
            juce::DocumentWindow w ("A plug-in", col::panel, juce::DocumentWindow::closeButton, true);
            juce::TextButton b ("Reset");
            b.setTooltip ("Every control back to its default");
            b.setSize (200, 60);
            w.setContentNonOwned (&b, true);
            w.setTopLeftPosition (60, 60);
            w.setVisible (true);
            w.toFront (true);
            juce::Process::makeForegroundProcess();
            auto* mm = juce::MessageManager::getInstance();
            mm->runDispatchLoopUntil (300);
            const bool front = juce::Process::isForegroundProcess() && w.getPeer() != nullptr;
            auto rest = [&] (juce::TooltipWindow& t)
            {
                for (int i = 0; i < 12 && ! t.isVisible(); ++i)
                {
                    const auto at = w.getLocalPoint (&b, juce::Point<float> (100.0f, 30.0f));
                    w.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at, {}, 0.0f, 0.0f, juce::Time::currentTimeMillis());
                    mm->runDispatchLoopUntil (120);
                }
                return t.isVisible();
            };
            if (front)
            {
                juce::Component mainWindow;
                mainWindow.setSize (300, 200);
                mainWindow.addToDesktop (0);
                juce::TooltipWindow asItWas (&mainWindow, 600);
                const bool now = rest (tips), before = rest (asItWas);
                check (now && ! before, "A button's tooltip shows in a window that is not the main one (with the tooltip in the main window, as it was, it does not)");
            }
            else std::cout << "        (the app cannot come to the front here: not looked at on screen)" << std::endl;
        }

        // ---- the shortcut list, buttons that are not available, and alerts, in every scheme
        {
            juce::StringArray list, faint, icons, bars, progress;
            for (auto& s : schemes)
            {
                use (s);
                ui::LookAndFeel laf;
                const auto bg = laf.findColour (juce::KeyMappingEditorComponent::backgroundColourId), ink = laf.findColour (juce::KeyMappingEditorComponent::textColourId);
                if (ui::contrastRatio (ink, bg) < 4.5 || ui::contrastRatio (bg, col::bg) > 1.6) list.add (s);

                if (ui::contrastRatio (laf.findColour (juce::ListBox::textColourId), laf.findColour (juce::ListBox::backgroundColourId)) < 4.5) list.add (s + " (Settings > Audio)");

                // the title bar of a plug-in's window, and its close button
                {
                    juce::DocumentWindow w ("Compressor", col::panel, juce::DocumentWindow::closeButton, false);
                    w.setLookAndFeel (&laf);
                    juce::Image bar (juce::Image::ARGB, 300, 26, true);
                    { juce::Graphics g (bar); laf.drawDocumentWindowTitleBar (w, g, 300, 26, 10, 280, nullptr, false); }
                    std::unique_ptr<juce::Button> close (laf.createDocumentWindowButton (juce::DocumentWindow::closeButton));
                    close->setBounds (0, 0, 26, 26);
                    juce::Image cross (juce::Image::ARGB, 26, 26, true);
                    { juce::Graphics g (cross); g.fillAll (col::panel); close->paintEntireComponent (g, true); }
                    if (ground (bar, { 0, 0, 300, 26 }) != col::panel || inkContrast (bar, { 60, 3, 180, 20 }) < 4.5 || inkContrast (cross, { 0, 0, 26, 26 }) < 3.0) bars.add (s);
                    w.setLookAndFeel (nullptr);
                }

                // the words of a progress bar, over the part done and over the rest
                for (double p : { 0.0, 0.3, 1.0 })
                {
                    double v = p;
                    juce::ProgressBar pb (v);
                    pb.setLookAndFeel (&laf);
                    pb.setSize (400, 22);
                    juce::Image img (juce::Image::ARGB, 400, 22, true);
                    { juce::Graphics g (img); g.fillAll (col::panel); laf.drawProgressBar (g, pb, 400, 22, p, "42%"); }
                    if (inkContrast (img, { 184, 4, 32, 14 }) < 4.5) progress.add (s + " at " + tonkori::numbers::whole (p * 100.0) + " %");
                    pb.setLookAndFeel (nullptr);
                }

                juce::TextButton b ("Export DDP...");
                b.setLookAndFeel (&laf);
                b.setColour (juce::TextButton::buttonColourId, col::accent);
                b.setColour (juce::TextButton::textColourOffId, col::onFill (col::accent));
                b.setBounds (0, 0, 130, 27);
                b.setEnabled (false);
                juce::Image img (juce::Image::ARGB, 130, 27, true);
                { juce::Graphics g (img); g.fillAll (col::panel); b.paintEntireComponent (g, true); }
                if (const double r = inkContrast (img, { 20, 6, 90, 14 }); r < 2.0) faint.add (s + " " + juce::String (r, 1));
                b.setClickingTogglesState (true);
                b.setToggleState (true, juce::dontSendNotification);           // and one that is on ("A Mix")
                { juce::Graphics g (img); g.fillAll (col::panel); b.paintEntireComponent (g, true); }
                if (const double r = inkContrast (img, { 20, 6, 90, 14 }); r < 2.0) faint.add (s + ", on, " + juce::String (r, 1));
                b.setLookAndFeel (nullptr);

                juce::AlertWindow aw ("No room for another plug-in", "This chain holds 24 plug-ins, its most.", juce::MessageBoxIconType::InfoIcon);
                aw.setLookAndFeel (&laf);
                aw.addButton ("OK", 1);
                if (ui::LookAndFeel::alertIcon (aw).getRight() > ui::LookAndFeel::alertWordsLeft (aw)) icons.add (s);
                aw.setLookAndFeel (nullptr);
            }
            check (list.isEmpty(), "Settings > Shortcuts lists the keys in the scheme's own colours" + (list.isEmpty() ? juce::String() : " (not in " + list.joinIntoString (", ") + ")"));
            check (bars.isEmpty(), "A plug-in's window has a title bar in the scheme's colours" + (bars.isEmpty() ? juce::String() : " (not in " + bars.joinIntoString (", ") + ")"));
            check (progress.isEmpty(), "A progress bar's words can be read, over the part done and over the rest" + (progress.isEmpty() ? juce::String() : " (not: " + progress.joinIntoString (", ") + ")"));
            check (faint.isEmpty(), "A coloured button that is not available can still be read" + (faint.isEmpty() ? juce::String() : " (contrast: " + faint.joinIntoString (", ") + ")"));
            check (icons.isEmpty(), "An alert's icon stands beside its words");

            // a dialog of nine fields, as Timecode Sync is
            juce::AlertWindow tall ("Tall", "Nine fields and two buttons.", juce::MessageBoxIconType::NoIcon);
            for (int i = 0; i < 9; ++i) tall.addComboBox ("c" + juce::String (i), { "One", "Two" }, "Field " + juce::String (i + 1));
            tall.addButton ("Save", 1);
            tall.addButton ("Cancel", 0);
            ui::roomForButtons (tall);
            int fields = 0, buttons = 100000, under = 0;
            for (auto* c : tall.getChildren())
                if (dynamic_cast<juce::TextButton*> (c) != nullptr) { buttons = std::min (buttons, c->getY()); under = std::max (under, c->getBottom()); }
                else if (dynamic_cast<juce::ComboBox*> (c) != nullptr) fields = std::max (fields, c->getBottom());
            check (fields > 400 && buttons - fields >= 16 && under < tall.getHeight(), "A tall dialog's buttons stand below its last field (" + juce::String (buttons - fields) + " points)");

            double least = 99.0;
            for (auto& s : schemes)
            {
                use (s);
                for (int row : { 0, 1 }) for (bool on : { false, true })
                    least = std::min (least, ui::contrastRatio (tonkori::plugins::ui::SearchComponent::rowInk (on), tonkori::plugins::ui::SearchComponent::rowFill (row, on)));
            }
            check (least >= 4.5, "Search Plug-ins: the vendor and category can be read on the row chosen (" + juce::String (least, 1) + ")");
        }

        // ---- the Transcript window's lists are wide enough for what they say
        {
            ui::TranscriptPanel panel ({});
            juce::StringArray narrow;
            std::vector<juce::Component*> all; collect (panel, all);
            for (auto* c : all)
                if (auto* b = dynamic_cast<juce::ComboBox*> (c))
                    for (int i = 0; i < b->getNumItems(); ++i)
                        if (juce::GlyphArrangement::getStringWidth (ui::font (12.5f), b->getItemText (i)) + 34.0f > (float) b->getWidth()) narrow.add (b->getItemText (i));
            check (narrow.isEmpty(), "The Transcript window's lists show their whole names" + (narrow.isEmpty() ? juce::String() : " (not: " + narrow.joinIntoString (", ") + ")"));
        }

        // ---- timecode: the session's own, in the marker file and in Session Info
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("display-timecode.tki"));
            edit->ensureNumberOfAudioTracks (2);
            tonkori::tc::setRate (*edit, tonkori::tc::r25, nullptr);
            tonkori::tc::setStart (*edit, 3600.0, nullptr);
            edit->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (61.2), te::TimeDuration::fromSeconds (0.5), nullptr);
            const auto csv = dir.getChildFile ("display-markers.csv");
            check (tonkori::session::exportMarkersCsv (*edit, csv) && csv.loadFileAsString().contains (",01:01:01:05,"),
                   "Export Markers writes the session's timecode: 61.2 s from 01:00:00:00 at 25 fps is 01:01:01:05 (" + csv.loadFileAsString().fromLastOccurrenceOf ("\n1,", false, false).trim() + ")");
            const auto info = tonkori::session::info (*edit, 48000.0);
            check (info.contains ("Timecode: 25 fps, from 01:00:00:00"), "Session Info gives the session's rate and start");
            check (info.contains ("Tracks: 2   Plug-ins on tracks: 0"), "and counts the plug-ins you put there, not the fader and meter of each track");
        }

        // ---- the stages: Permeance's words clear of its reels, Triple Point's temperature on every ground
        {
            const juce::Rectangle<float> stage (20.0f, 80.0f, 700.0f, 240.0f);
            int under = 0;
            for (auto& w : fx::permeanceWords (stage)) for (auto& reel : fx::permeanceReels (stage))
            {
                const auto near = juce::Point<float> (juce::jlimit (w.getX(), w.getRight(), reel.getCentreX()), juce::jlimit (w.getY(), w.getBottom(), reel.getCentreY()));
                if (near.getDistanceFrom (reel.getCentre()) < reel.getWidth() * 0.5f) ++under;
            }
            check (under == 0, "Permeance's words stand clear of its reels");
            // Springtide (23 Dec, found by the manual's pictures): the longest spring's length ran over the tank's end and was cut
            juce::StringArray lost;
            const juce::Rectangle<float> springs (10.0f, 78.0f, 740.0f, 260.0f);      // its stage, as its window lays it out
            const auto tank = fx::springtideTank (springs);
            for (double longer : { 0.97, 1.0, 1.03 })
                for (int s = 0; s < 3; ++s)
                {
                    const auto words = fx::springtideWords (springs, s, fx::springtide::lengths[s] * longer);
                    const float needs = juce::GlyphArrangement::getStringWidth (tonkori::ui::mono (10.0f), "28.8 cm   57.7 ms");
                    for (auto& end : fx::springtideEnds (springs)) if (end.intersects (words)) lost.add ("spring " + juce::String (s + 1) + " over an end");
                    if (! tank.contains (words) || words.getWidth() < needs) lost.add ("spring " + juce::String (s + 1) + " out of the tank or cut");
                    for (int other = 0; other < 3; ++other)
                        if (std::abs (words.getCentreY() - fx::springtideLine (springs, other)) < 17.0f + words.getHeight() * 0.5f - 1.0f) lost.add ("spring " + juce::String (s + 1) + " over a coil");
                }
            check (lost.isEmpty(), "Springtide's lengths and times stand clear of its coils and of the tank's ends" + (lost.isEmpty() ? juce::String() : " (not: " + lost.joinIntoString (", ").substring (0, 300) + ")"));
            juce::StringArray pale;
            for (auto& s : schemes)
            {
                use (s);
                for (double k : { 0.0, 4.0, 77.0, 200.0, 273.16, 293.15, 700.0, 1000.0, 1900.0, 5772.0, 1.0e4, 1.0e5, 1.0e6 })
                    if (const double r = ui::contrastRatio (fx::kelvinWordColour (k), col::bg); r < 3.0) pale.add (s + " " + tonkori::numbers::whole (k) + " K " + juce::String (r, 1));
            }
            check (pale.isEmpty(), "Triple Point's temperature can be read in every scheme, from 0 K to a million" + (pale.isEmpty() ? juce::String() : " (not: " + juce::String (pale.size()) + ", such as " + pale[0] + ")"));
        }
        use (was);

        // ---- numbers
        {
            check (tonkori::numbers::whole (83.3333) == "83" && tonkori::numbers::whole (-14.4166) == "-14" && tonkori::numbers::upTo (33.3, 1) == "33.3"
                       && tonkori::numbers::upTo (40.0, 1) == "40" && tonkori::numbers::upTo (-0.04, 1) == "0"
                       && tonkori::numbers::fixed (440.123, 0) == "440" && tonkori::numbers::fixed (9.5, 1) == "9.5", "whole(), upTo() and fixed() write what they say");
            juce::StringArray runs;
            for (auto& e : fx::catalogue())
            {
                auto p = fx::create (e.info.id);
                if (p == nullptr) continue;
                for (auto* ap : p->getParameters())
                    for (int i = 0; i <= 40; ++i)
                    {
                        const auto t = ap->getText ((float) i / 40.0f, 40);
                        const int dot = t.indexOfChar ('.');
                        int digits = 0;
                        while (dot >= 0 && juce::CharacterFunctions::isDigit (t[dot + 1 + digits])) ++digits;
                        if (digits > 3) { runs.add (e.info.name + " " + ap->getName (40) + " \"" + t + "\""); break; }
                    }
            }
            check (runs.isEmpty(), "No control's number runs on past three decimals" + (runs.isEmpty() ? juce::String() : " (" + runs.joinIntoString (", ").substring (0, 300) + ")"));

            // the source: no juce::String (x, 0) where a whole number is meant, no window with a ground of its own
            const juce::File src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
            juce::StringArray old, own;
            for (auto& f : src.findChildFiles (juce::File::findFiles, true, "*.h;*.cpp;*.inc"))
            {
                const auto rel = f.getRelativePathFrom (src);
                if (rel.startsWith ("testing") || rel.startsWith ("vendor") || rel.startsWith ("util")) continue;
                juce::StringArray lines; f.readLines (lines);
                for (int i = 0; i < lines.size(); ++i)
                {
                    const auto line = lines[i].upToFirstOccurrenceOf ("//", false, false);
                    for (int at = line.indexOf ("String ("); at >= 0; at = line.indexOf (at + 1, "String ("))
                    {
                        int depth = 0, end = at + 7;
                        for (; end < line.length(); ++end) { if (line[end] == '(') ++depth; else if (line[end] == ')' && --depth == 0) break; }
                        // ", 0" in so many words, or worked out ("v < 100 ? 1 : 0")
                        const auto args = line.substring (at + 8, end);
                        const auto decimals = args.contains (", ") ? args.fromLastOccurrenceOf (", ", false, false) : juce::String();
                        if (decimals == "0" || (decimals.contains ("?") && (decimals.containsWholeWord ("0") && (decimals.contains ("? 0 :") || decimals.trimCharactersAtEnd (")").endsWith (": 0"))))) old.add (rel + ":" + juce::String (i + 1));
                    }
                    if ((rel.contains ("ImmersiveMonitorSection") || rel.contains ("ImmersiveHeadphonesRow") || rel.contains ("VideoTracksPanel")) && line.contains ("Colour (0xff")) own.add (rel + ":" + juce::String (i + 1));
                }
            }
            check (old.isEmpty(), "Nothing asks juce::String for zero decimals" + (old.isEmpty() ? juce::String() : " (" + juce::String (old.size()) + ", such as " + old[0] + ")"));
            check (own.isEmpty(), "The immersive and video windows take their colours from the scheme" + (own.isEmpty() ? juce::String() : " (" + juce::String (own.size()) + ", such as " + own[0] + ")"));
        }

        // ---- the classics: Chorus and Phaser can be set, the numbers are short, the Hardware Insert has its menu's name
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("display-classics.tki"));
            auto make = [&] (const char* type) { return edit->getPluginCache().createNewPlugin (type, {}); };
            for (auto [type, id, wanted] : { std::tuple (te::ChorusPlugin::xmlTypeName, te::IDs::depthMs, 4), std::tuple (te::PhaserPlugin::xmlTypeName, te::IDs::depth, 3) })
            {
                auto p = make (type);
                const auto controls = ui::stateControls (*p);
                ui::GenericPluginEditor ed (*p);
                std::vector<juce::Component*> all; collect (ed, all);
                std::vector<juce::Slider*> sliders;
                for (auto* c : all) if (auto* s = dynamic_cast<juce::Slider*> (c)) sliders.push_back (s);
                bool asPlayed = (int) controls.size() == wanted && (int) sliders.size() == wanted;
                // the window shows what the processor plays before anything is touched
                if (auto* ch = dynamic_cast<te::ChorusPlugin*> (p.get()))
                    asPlayed = asPlayed && ch->speedHz.get() == (float) controls[0].standard && ch->depthMs.get() == (float) controls[1].standard
                                   && ch->width.get() == (float) controls[2].standard && ch->mixProportion.get() == (float) controls[3].standard;
                if (auto* ph = dynamic_cast<te::PhaserPlugin*> (p.get()))
                    asPlayed = asPlayed && ph->rate.get() == (float) controls[0].standard && ph->depth.get() == (float) controls[1].standard && ph->feedbackGain.get() == (float) controls[2].standard;
                edit->getUndoManager().beginNewTransaction();
                if (sliders.size() > 1) sliders[1]->setValue (2.0, juce::sendNotificationSync);
                const double set = p->state[id];
                edit->getUndoManager().undo();
                check (asPlayed && std::abs (set - 2.0) < 1.0e-6 && ! p->state.hasProperty (id), p->getName() + ": " + juce::String (wanted) + " controls, showing what plays; Depth moves it and one Undo puts it back");
            }
            check (tonkori::numbers::tidy ("0.707107") == "0.707" && tonkori::numbers::tidy ("-12.34567 dB") == "-12.346 dB" && tonkori::numbers::tidy ("20000.0 Hz") == "20000.0 Hz"
                       && tonkori::numbers::tidy ("Off") == "Off", "tidy() rounds a number that runs on");
            auto insert = make (te::InsertPlugin::xmlTypeName);
            check (insert != nullptr && ui::windowTitleFor (*insert) == "Hardware Insert", "The Hardware Insert's window has the menu's name");
            const auto inspector = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src/ui/Inspector.cpp").loadFileAsString();
            check (! inspector.contains ("Processing  32-bit") && tonkori::EngineProfile::describe (engine).contains ("-bit engine"), "The Inspector and the status bar say what the engine does: 64-bit processing (docs/PRECISION.md)");
        }

        // ---- lists
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("display-list.tki"));
            edit->ensureNumberOfAudioTracks (1);
            if (auto m = te::getAudioTracks (*edit)[0]->insertMIDIClip ("Strings", { 0_tp, te::TimePosition::fromSeconds (4.0) }, nullptr)) {}
            edit->getMarkerManager().createMarker (-1, te::TimePosition::fromSeconds (1.0), te::TimeDuration::fromSeconds (0.5), nullptr);
            const auto list = tonkori::cliplist::entries (*edit);
            juce::StringArray names; for (auto& x : list) names.add (x.name + "/" + x.track);
            check (list.size() == 1 && list[0].name == "Strings", "The Clip List has the clips and not the markers (" + names.joinIntoString (", ") + ")");

            // Settings > Appearance: five groups of options, however low the window
            bool ok = true;
            for (int step = 0; step < 4; ++step)
            {
                const float t = ui::textScaleSteps()[(size_t) step];
                const std::vector<ui::fit::Group> groups { { 4, juce::roundToInt (31 * t) }, { 4, juce::roundToInt (27 * t) }, { 3, juce::roundToInt (33 * t) }, { 3, juce::roundToInt (31 * t) }, { 2, juce::roundToInt (27 * t) } };
                for (int height : { 620, 680, 760, 1000 })
                {
                    const auto f = ui::fit::rows (groups, height);
                    ok = ok && f.total <= height && f.least >= 18;
                }
            }
            check (ok, "Settings > Appearance gives each of its options a row it can be read and clicked in, from 620 points of height");
        }
    }
}
