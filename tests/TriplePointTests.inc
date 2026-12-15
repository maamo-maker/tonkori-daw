// Included by EngineSelfTest.cpp, after KelvinTests.inc (it uses that file's source, make, set and run). Group 141:
// Triple Point of specially prepared ocean water, which is Kelvin renamed (src/fx/FxKelvin.cpp, src/fx/KelvinDsp.h).
// The short name everywhere and the full title in its own window; the emblem, in the window's header; the triple
// point marked at 273.16 K on the scale and in the phase line; and what must not move: the id fx.kelvin, the input
// bit for bit at 273.16 K, the old name found by search and replaced in a plug-in list kept from an earlier build.
// The session half (a session saved with Kelvin; the insert slot's emblem; search) is TriplePointSessionTests.inc.

#include "fx/FxUI.h"
#include "fx/KelvinDsp.h"

namespace triplepointtest
{
    namespace fx = tonkori::fx;
    namespace kv = tonkori::fx::kelvin;
    using kelvintest::rate;
    using kelvintest::block;

    inline const juce::String shortName { "Triple Point" }, tail { "of specially prepared ocean water" };

    template <typename Fn>
    inline void forEachDescendant (juce::Component& c, Fn&& fn)
    {
        for (auto* ch : c.getChildren()) { fn (*ch); forEachDescendant (*ch, fn); }
    }

    inline juce::Label* labelStarting (juce::Component& root, const juce::String& start)
    {
        juce::Label* found = nullptr;
        forEachDescendant (root, [&] (juce::Component& c) { if (auto* l = dynamic_cast<juce::Label*> (&c); l != nullptr && found == nullptr && l->getText().startsWith (start)) found = l; });
        return found;
    }

    inline juce::TextButton* buttonNamed (juce::Component& root, const juce::String& text)
    {
        juce::TextButton* found = nullptr;
        forEachDescendant (root, [&] (juce::Component& c) { if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && found == nullptr && b->getButtonText() == text) found = b; });
        return found;
    }

    inline juce::Component* titled (juce::Component& root, const juce::String& title)
    {
        juce::Component* found = nullptr;
        forEachDescendant (root, [&] (juce::Component& c) { if (found == nullptr && c.getTitle() == title) found = &c; });
        return found;
    }

    inline void settle() { for (int i = 0; i < 4; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (60); }

    /** Distance between two colours, 0 (the same) to 765. */
    inline int distance (juce::Colour a, juce::Colour b)
    {
        return std::abs ((int) a.getRed() - (int) b.getRed()) + std::abs ((int) a.getGreen() - (int) b.getGreen()) + std::abs ((int) a.getBlue() - (int) b.getBlue());
    }

    inline void tests()
    {
        const auto info = fx::kelvinInfo();

        // ===== the names: short everywhere, the full title only in its window; the id is unchanged
        {
            auto p = fx::create ("fx.kelvin");
            auto q = fx::create (fx::idPrefix + "fx.kelvin");
            check (info.name == shortName && info.id == "fx.kelvin" && info.titleTail == tail && info.fullName() == shortName + " " + tail
                       && info.category == "Creative & Multi-FX" && info.formerly.contains ("Kelvin") && info.emblem != nullptr
                       && p != nullptr && q != nullptr && p->getName() == shortName,
                   "Triple Point: the catalogue name is \"Triple Point\", the full title \"Triple Point of specially prepared ocean water\", the id still fx.kelvin (was Kelvin)");
        }

        // ===== the plug-in description: the same id and unique id as before (sessions find it by these), the new name,
        // the full and former names in its descriptive name (search reads it)
        {
            auto p = fx::create ("fx.kelvin");
            juce::PluginDescription d;
            if (p != nullptr) p->fillInPluginDescription (d);
            const int expectedUid = (int) (juce::DefaultHashFunctions::generateHash (juce::String ("fx.kelvin"), 0x7fffffff) | 0x10000000);
            check (d.name == shortName && d.fileOrIdentifier == "tonkori:fx.kelvin" && d.uniqueId == expectedUid && d.deprecatedUid == expectedUid
                       && d.descriptiveName.contains ("ocean water") && d.descriptiveName.contains ("Kelvin"),
                   "Triple Point: its description keeps the identifier and unique id Kelvin had, with the new name; the descriptive name carries the full title and \"formerly Kelvin\" ("
                       + d.descriptiveName + ")");
        }

        // ===== a plug-in list kept from an earlier build still says Kelvin: registering replaces it, once
        {
            auto p = fx::create ("fx.kelvin");
            juce::PluginDescription stale;
            if (p != nullptr) p->fillInPluginDescription (stale);
            stale.name = "Kelvin";
            stale.descriptiveName = "Kelvin (Tonkori)";
            juce::KnownPluginList list;
            list.addType (stale);
            fx::registerAll (list);
            fx::registerAll (list);
            int count = 0;
            for (auto& t : list.getTypes()) if (t.fileOrIdentifier == "tonkori:fx.kelvin") ++count;
            auto now = list.getTypeForFile ("tonkori:fx.kelvin");
            check (count == 1 && now != nullptr && now->name == shortName && now->descriptiveName.contains ("Kelvin"),
                   "Triple Point: a plug-in list kept from a build where it was Kelvin is updated to the new name on start, one entry (" + juce::String (count) + ")");
        }

        // ===== the emblem: three hairlines meeting at a dot, drawn in the colour given, inside the area given;
        // legible at 12 px
        {
            juce::Image big (juce::Image::ARGB, 40, 40, true), small (juce::Image::ARGB, 12, 12, true);
            { juce::Graphics g (big);   info.emblem (g, { 0.0f, 0.0f, 40.0f, 40.0f }, juce::Colours::white); }
            { juce::Graphics g (small); info.emblem (g, { 0.0f, 0.0f, 12.0f, 12.0f }, juce::Colours::white); }
            auto lit = [] (const juce::Image& im, int x, int y) { return im.getPixelAt (x, y).getAlpha() > 96; };
            int litSmall = 0, litBig = 0;
            for (int y = 0; y < 12; ++y) for (int x = 0; x < 12; ++x) litSmall += lit (small, x, y) ? 1 : 0;
            for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) litBig += lit (big, x, y) ? 1 : 0;
            const bool junction = lit (big, 18, 24) && lit (small, 5, 7);                          // the dot at (0.45, 0.60)
            const bool melting = lit (big, 16, 5);                                                   // the melting line near its top, leaning left
            const bool boiling = lit (big, 36, 8);                                                   // the boiling curve's far end, up right
            const bool sublimation = lit (big, 3, 34);                                               // the sublimation curve's far end, down left
            const bool empty = ! lit (big, 1, 1) && ! lit (big, 38, 38) && ! lit (big, 30, 30) && ! lit (big, 8, 8);
            check (junction && melting && boiling && sublimation && empty && litBig > 60 && litBig < 400 && litSmall >= 14,
                   "Triple Point: the emblem is three lines meeting at a dot (melting, boiling, sublimation), in the area given, legible at 12 px ("
                       + juce::String (litSmall) + " of 144 pixels lit)");
        }

        // ===== the landmark: "Triple point" at exactly 273.16 K, where "Ice melts" was; 273.16 K is inside the transparent band
        {
            int found = 0, iceMelts = 0;
            double at = -1.0;
            for (auto& lm : kv::landmarks())
            {
                if (juce::String (lm.name) == "Triple point") { ++found; at = lm.kelvin; }
                if (juce::String (lm.name) == "Ice melts") ++iceMelts;
            }
            check (found == 1 && iceMelts == 0 && at == 273.16 && kv::triple == 273.16 && kv::melt < kv::triple && kv::triple < kv::room
                       && kv::atTriplePoint (273.16) && kv::atTriplePoint ((double) 273.16f) && ! kv::atTriplePoint (kv::melt) && ! kv::atTriplePoint (273.17),
                   "Triple Point: the landmark \"Triple point\" sits at exactly 273.16 K (replacing \"Ice melts\"), inside the transparent band");
        }

        // ===== at 273.16 K the input passes bit for bit, 32 samples later: set exactly, and set through the parameter (a float)
        {
            const int n = (int) rate * 2;
            const auto xl = kelvintest::source (n, 41), xr = kelvintest::source (n, 42);
            juce::StringArray bad;
            for (int how = 0; how < 2; ++how)
            {
                auto p = kelvintest::make();
                if (p == nullptr) { bad.add ("not created"); continue; }
                if (how == 0) fx::kelvinSetForTest (*p, 273.16);
                else kelvintest::set (*p, "temp", 273.16f);
                auto l = xl, r = xr;
                kelvintest::run (*p, l, r);
                bool same = true;
                for (int i = 0; i < n && same; ++i)
                {
                    const double wl = i < kv::latency ? 0.0 : xl[(size_t) (i - kv::latency)], wr = i < kv::latency ? 0.0 : xr[(size_t) (i - kv::latency)];
                    same = std::memcmp (&l[(size_t) i], &wl, sizeof (double)) == 0 && std::memcmp (&r[(size_t) i], &wr, sizeof (double)) == 0;
                }
                const double set = fx::kelvinExactForTest (*p);
                if (! same) bad.add (how == 0 ? "set exactly" : "through the parameter");
                if (how == 0 && set != 273.16) bad.add ("kept as " + juce::String (set, 17));
                if (how == 1 && ! kv::atTriplePoint (set)) bad.add ("the parameter's float is not taken as the triple point");
            }
            check (bad.isEmpty(), "Triple Point: at 273.16 K the input passes bit for bit, 32 samples later, set exactly or through the parameter"
                                      + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString (", ") + ")"));
        }

        // ===== the window: name and tail, emblem, the landmark button, the phase line, the dot on the scale
        {
            tonkori::ui::LookAndFeel lnf;
            juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
            auto p = kelvintest::make();
            std::unique_ptr<juce::AudioProcessorEditor> ed (p != nullptr ? p->createEditorAndMakeActive() : nullptr);
            auto* editor = dynamic_cast<fx::ui::Editor*> (ed.get());
            if (editor == nullptr)
            {
                check (false, "Triple Point: its window opens");
            }
            else
            {
                settle();

                // the header: "Triple Point" on the first line, the tail beneath it, aligned with it, one size down; the emblem before the name
                auto* name = labelStarting (*editor, shortName);
                auto* under = labelStarting (*editor, tail);
                const auto emblem = editor->emblemArea();
                const bool aligned = name != nullptr && under != nullptr && name->getX() == under->getX() && under->getY() > name->getBottom() - 4
                                         && name->getFont().getHeight() > under->getFont().getHeight() && under->getTooltip() == p->info.blurb;
                const bool before = name != nullptr && ! emblem.isEmpty() && emblem.getRight() <= (float) name->getX() + 5.0f
                                        && emblem.getCentreY() > (float) name->getY() && emblem.getCentreY() < (float) name->getBottom();
                auto snap = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
                const auto header = snap.getPixelAt (editor->getWidth() / 2, 3);
                const auto dotPx = snap.getPixelAt (juce::roundToInt (emblem.getX() + 0.45f * emblem.getWidth()), juce::roundToInt (emblem.getY() + 0.60f * emblem.getHeight()));
                const bool drawn = distance (dotPx, header) > 120;
                check (aligned && before && drawn,
                       "Triple Point: its window's header shows the emblem, then \"Triple Point\", with \"of specially prepared ocean water\" beneath it, aligned, one size down"
                           + juce::String (aligned ? "" : " (name and tail not as described)") + (before ? "" : " (emblem not before the name)") + (drawn ? "" : " (emblem not drawn)"));

                // the landmark button lands on 273.16 exactly; there is no "Ice melts" any more
                auto* tp = buttonNamed (*editor, "Triple point");
                if (tp != nullptr) tp->triggerClick();
                settle();
                check (tp != nullptr && buttonNamed (*editor, "Ice melts") == nullptr && fx::kelvinExactForTest (*p) == 273.16,
                       "Triple Point: the landmark button \"Triple point\" sets exactly 273.16 K");

                // the phase line: at the triple point, ice, water and vapor; a hundredth of a kelvin either side, not
                auto* atTriple = labelStarting (*editor, "Ice, water and vapor, all at once");
                const bool says = atTriple != nullptr && atTriple->getText().contains ("0.01");
                auto scale = titled (*editor, "Temperature");
                auto dotCentre = [&]
                {
                    if (scale == nullptr) return juce::Point<int>();
                    auto bar = scale->getLocalBounds().toFloat().reduced (10.0f, 0).withTrimmedTop (10.0f).withTrimmedBottom (26.0f);
                    const juce::Point<float> c (bar.getX() + (float) kv::positionOf (kv::triple) * bar.getWidth(), bar.getBottom() + 11.0f);
                    return editor->getLocalPoint (scale, c).roundToInt();
                };
                const auto textColour = tonkori::ui::colours::text;
                const auto filled = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f).getPixelAt (dotCentre().x, dotCentre().y);

                fx::kelvinSetForTest (*p, 273.17);
                settle();
                const bool notAbove = labelStarting (*editor, "Ice, water and vapor") == nullptr;
                fx::kelvinSetForTest (*p, kv::melt);
                settle();
                const bool notAtMelt = labelStarting (*editor, "Ice, water and vapor") == nullptr;
                fx::kelvinSetForTest (*p, kv::room);
                settle();
                const auto hollow = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f).getPixelAt (dotCentre().x, dotCentre().y);
                check (says && notAbove && notAtMelt, "Triple Point: at exactly 273.16 K the phase line reads \"Ice, water and vapor, all at once\" (0.01 degrees C); at 273.15 and 273.17 K it does not");
                check (scale != nullptr && distance (filled, textColour) < 60 && distance (hollow, textColour) > 150,
                       "Triple Point: on the scale, the triple point's dot is filled at exactly 273.16 K and hollow elsewhere");

                // the picture, for the record
                auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
                fx::kelvinSetForTest (*p, 273.16);
                settle();
                auto atPoint = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
                const auto out = juce::File::getSpecialLocation (juce::File::tempDirectory);
                for (auto [im, file] : { std::pair { img, "triple-point-window-room.png" }, std::pair { atPoint, "triple-point-window-273.16.png" } })
                {
                    juce::File f = out.getChildFile (file);
                    f.deleteFile();
                    juce::FileOutputStream os (f);
                    if (os.openedOk()) juce::PNGImageFormat().writeImageToStream (im, os);
                }
            }
            ed = nullptr;
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }
    }
}
