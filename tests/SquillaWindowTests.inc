// Included by SquillaTests.inc. Group 254, second half: Squilla's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound: every place finite, every normal one long, nothing under the sand, left and right alike
//     the picture     the same to the byte each time; every part of the body in it; it changes when the animal is turned,
//                     when it is a Spearer, and with the depth; its edges and hairs are smooth
//     the hands       each part, dragged up a quarter of a knob's travel, moves its control by a quarter; a double click puts
//                     it back; every drag is one gesture; the water turns the animal and a double click turns it home
//     the sound       a hit throws the arm on the nearer side and it folds again; the spring draws it tight; Strike 0 throws
//                     nothing
//     the cost        once the arm has been everywhere, more hits draw no arm anew, and the body is never drawn again
//     the words       every title and name can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/SquillaPanel.h"
#include <set>
#include "../src/ui/Theme.h"
#include <thread>

namespace squillawindowtest
{
    using namespace fxt;
    namespace s3 = tonkori::fx::squilla3d;

    inline s3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<s3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }

    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.squilla");
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        s3::Stage* stage = nullptr;
        Window() { open(); }
        ~Window() { close(); }
        void open()
        {
            ed.reset (p->createEditorAndMakeActive());
            stage = ed != nullptr ? stageIn (*ed) : nullptr;
        }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot (float density = 1.0f) { return stage->createComponentSnapshot (stage->getLocalBounds(), true, density); }
        float at (const char* id) { return p->apvts.getParameter (id)->getValue(); }
    };

    inline juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> down, int clicks = 1, bool dragged = false)
    {
        const auto t = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure,
                                 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, down, t, clicks, dragged);
    }

    /** How far apart two pictures are: the share of points that differ by more than a little. */
    inline double different (const juce::Image& a, const juce::Image& b)
    {
        int n = 0, all = 0;
        for (int y = 0; y < a.getHeight(); y += 2)
            for (int x = 0; x < a.getWidth(); x += 2)
            {
                const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
                ++all;
                if (std::abs (p.getRed() - q.getRed()) + std::abs (p.getGreen() - q.getGreen()) + std::abs (p.getBlue() - q.getBlue()) > 24) ++n;
            }
        return (double) n / juce::jmax (1, all);
    }

    struct Gestures : juce::AudioProcessorParameter::Listener
    {
        int begun = 0, ended = 0;
        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int, bool starting) override { if (starting) ++begun; else ++ended; }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad;
            for (bool spearer : { false, true })
            {
                const auto& m = *s3::meshFor (spearer);
                const juce::String who = spearer ? "Spearer: " : "Smasher: ";
                int odd = 0, bent = 0; float low = 9.0f, left = 0.0f, right = 0.0f, dark = 1.0f;
                for (auto& v : m.v)
                {
                    if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z) && std::isfinite (v.ao))) ++odd;
                    if (std::abs (s3::length (v.n) - 1.0f) > 0.001f) ++bent;
                    low = std::min (low, v.p.y); left = std::min (left, v.p.z); right = std::max (right, v.p.z); dark = std::min (dark, v.ao);
                }
                std::set<int> partsThere;
                for (auto& t : m.t) partsThere.insert ((int) t.part);
                if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long");
                if (low < -0.05f) bad.add (who + "something is under the sand (" + juce::String (low, 3) + ")");
                if (std::abs (left + right) > 0.001f) bad.add (who + "left and right differ");
                if (partsThere.size() != 11) bad.add (who + juce::String ((int) partsThere.size()) + " parts of 11");
                if (dark > 0.3f) bad.add (who + "nothing is hidden from the sky (" + juce::String (dark, 2) + ")");
                if (m.t.size() < 200000 || m.t.size() > 400000) bad.add (who + juce::String ((int) m.t.size()) + " triangles");
            }
            check (bad.isEmpty(), "Squilla's animal: the model is sound, for a Smasher and a Spearer: every place finite, every normal one long, all 11 parts, left like right, none of it under the sand"
                                      + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ") + ")"));
        }

        tonkori::ui::LookAndFeel laf;
        juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");

        // (the sea floor in two passes here: what is tested is the same)
        struct Few { int n = s3::floorPasses().exchange (2); ~Few() { s3::floorPasses() = n; } } few;
        auto floorThere = s3::seaForAll();

        // ===== the picture
        {
            Window w;
            if (w.stage == nullptr) { check (false, "Squilla's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const bool there = w.stage->waitForPicture (30000);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::StringArray small;
            const std::pair<s3::Part, int> least[] { { s3::Part::carapace, 6000 }, { s3::Part::abdomen, 6000 }, { s3::Part::thorax, 1500 }, { s3::Part::telson, 700 }, { s3::Part::uropods, 1500 }, { s3::Part::scales, 2500 }, { s3::Part::limbs, 3000 } };
            for (auto& [part, n] : least) if (w.stage->pixelsOf (part) < n) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            for (auto part : { s3::Part::eyes, s3::Part::club, s3::Part::merus, s3::Part::saddle, s3::Stage::bubblePart }) if (w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + " cannot be found");
            check (there && small.isEmpty(), "Squilla's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms)"
                                                 + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            const auto home = w.shot();
            Window again;
            again.stage->waitForPicture (30000);
            const auto twin = again.shot();
            again.p->apvts.getParameter ("mode")->setValueNotifyingHost (1.0f);
            again.stage->waitForPicture (30000);
            const auto spearer = again.shot();
            const bool noBubble = again.stage->placeOf (s3::Stage::bubblePart).x < 0;
            again.p->apvts.getParameter ("mode")->setValueNotifyingHost (0.0f);
            again.p->apvts.getParameter ("depth")->setValueNotifyingHost (1.0f);
            again.stage->waitForPicture (30000);
            const auto deep = again.shot();
            auto red = [] (const juce::Image& im) { double s = 0; for (int y = 150; y < 420; y += 3) for (int x = 0; x < im.getWidth(); x += 3) s += im.getPixelAt (x, y).getFloatRed(); return s; };
            check (different (home, twin) < 0.0005 && different (home, spearer) > 0.004 && noBubble && red (deep) < red (home) * 0.6,
                   "Squilla's window: two windows draw the same animal (" + juce::String (100.0 * different (home, twin), 3) + " % of the points differ); a Spearer's arm is another ("
                       + juce::String (100.0 * different (home, spearer), 1) + " %) and it has no bubble; at 100 m the red has gone out of the picture ("
                       + juce::String (juce::roundToInt (100.0 * red (deep) / red (home))) + " % of it left)");

            // smooth: along the outline of the tail's fringe there are points between hair and water, not only the one or the other
            s3::Renderer r (*s3::meshFor (false)); r.sea = floorThere;
            s3::View v; v.zoom = 3.4f;
            r.setView (v, 640, 380);
            r.setPose ({}, s3::everything); r.project (s3::everything);
            s3::Renderer::ShadowMap sh; r.drawShadow (sh, s3::everything, s3::Renderer::toLight);
            s3::Picture none, a, b; none.size (640, 380); a.size (640, 380); b.size (640, 380);
            const s3::Box all { 0, 0, 640, 380 };
            r.draw (a, all, s3::everything, {}, sh, nullptr, &none);
            r.draw (b, all, s3::everything, {}, sh, nullptr, &none);
            int solid = 0, part = 0;
            for (auto c : a.argb) { const auto cover = c >> 24; if (cover == 255) ++solid; else if (cover > 0) ++part; }
            check (a.argb == b.argb && a.part == b.part && solid > 20000 && part > solid / 40,
                   "Squilla's picture: the same to the byte each time, and its edges and hairs are smooth (" + juce::String (part) + " points partly covered beside " + juce::String (solid) + " covered)");
        }

        // ===== the sea floor
        {
            s3::View v; v.zoom = 3.36f; s3::SeaFloor f; f.sea = floorThere;
            auto drawn = [&] (int passes) { f.begin (v, 480, 290, {}, false); for (int k = 0; k < passes; ++k) f.pass(); tonkori::fx::creature::Canvas c; f.settle (c); return c; };
            const auto a = drawn (2), b = drawn (2);
            // a pass put down half way and taken up again is the same pass
            std::atomic<bool> halt { false }; f.begin (v, 480, 290, {}, false); f.stop = &halt;
            std::thread hand ([&] { for (int k = 0; k < 40; ++k) { juce::Thread::sleep (3); halt = true; juce::Thread::sleep (1); halt = false; } });
            while (f.passes() < 2) f.pass();
            hand.join(); f.stop = nullptr;
            tonkori::fx::creature::Canvas c; f.settle (c);
            auto alike = [] (const auto& p, const auto& q) { for (size_t i = 0; i < p.c.size(); ++i) if (p.c[i].x != q.c[i].x || p.c[i].y != q.c[i].y || p.c[i].z != q.c[i].z) return false; return p.c.size() == q.c.size(); };
            int odd = 0; double sum = 0; for (auto& q : a.c) { if (! (std::isfinite (q.x) && std::isfinite (q.y) && std::isfinite (q.z)) || q.x < 0 || q.y < 0 || q.z < 0) ++odd; sum += q.x + q.y + q.z; }
            double even = 0; for (auto q : floorThere->net.t) even += q; even /= (double) floorThere->net.t.size();
            check (alike (a, b) && alike (a, c) && odd == 0 && sum > 1000.0 && std::abs (even - 1.0) < 0.06, "Squilla's sea floor: the same to the bit each time, also when a pass is put down half way and taken up again; the net of light gives back the light it gathers (" + juce::String (even, 3) + " of it)");
        }

        // ===== quick first, then fine
        {
            Window w; const bool wasFine = w.stage->waitForPicture (30000);
            const int bodies = w.stage->bodiesDrawn();
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->bodiesDrawn() == bodies && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            const bool rough = ! w.stage->finished();
            for (int k = 0; k < 12; ++k) w.stage->step (0.033);                              // the hand rests
            check (wasFine && rough && w.stage->waitForPicture (30000) && took < 2500.0, "Squilla's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w;
            w.stage->waitForPicture (30000);
            juce::StringArray wrong;
            const std::pair<s3::Part, const char*> holds[] { { s3::Part::club, "strike" }, { s3::Part::saddle, "load" }, { s3::Part::scales, "fluoresce" }, { s3::Part::carapace, "rumble" },
                                                             { s3::Part::abdomen, "layers" }, { s3::Part::telson, "ceiling" }, { s3::Part::uropods, "ceiling" }, { s3::Stage::bubblePart, "bubble" } };
            for (auto& [part, id] : holds)
            {
                auto* prm = w.p->apvts.getParameter (id);
                const float start = juce::String (id) == "ceiling" ? 0.5f : (juce::String (id) == "strike" ? 0.5f : prm->getDefaultValue());
                prm->setValueNotifyingHost (start);
                w.stage->waitForPicture (30000);
                const auto at = w.stage->placeOf (part);
                if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                Gestures g; prm->addListener (&g);
                w.stage->mouseDown (mouse (*w.stage, at, at));
                w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -30.0f), at, 1, true));
                w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                w.stage->mouseUp (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                const float moved = prm->getValue() - start;
                if (std::abs (moved - 0.25f) > 0.011f) wrong.add (juce::String (id) + ": moved by " + juce::String (moved, 3) + " for a quarter");
                if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g);
                w.stage->waitForPicture (30000);
                const auto now = w.stage->placeOf (part);
                w.stage->mouseDoubleClick (mouse (*w.stage, now, now, 2));
                if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back");
            }
            check (wrong.isEmpty(), "Squilla's window: the club is Strike, its spring Load, the scales Fluoresce, the carapace Rumble, the abdomen the layers, the tail the Ceiling, the bubble its size: each dragged up a quarter of a knob's travel moves by a quarter in one gesture, and a double click puts it back"
                                        + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            // the water: an empty place high on the right
            const juce::Point<float> water (700.0f, 150.0f);
            const auto before = w.shot();
            w.stage->mouseDown (mouse (*w.stage, water, water));
            w.stage->mouseDrag (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            w.stage->mouseUp (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow();
            for (int k = 0; k < 12; ++k) w.stage->step (0.033);
            w.stage->waitForPicture (30000);
            const auto after = w.shot();
            w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2));
            for (int k = 0; k < 60; ++k) w.stage->step (0.033);
            w.stage->waitForPicture (30000);
            check (w.stage->partAt (water) == s3::Part::none && turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f,
                   "Squilla's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back ("
                       + juce::String (juce::radiansToDegrees (w.stage->yawNow()), 1) + ")");
        }

        // ===== the sound in the picture
        {
            Window w;
            setP (*w.p, "strike", 100.0f); setP (*w.p, "load", 1000.0f);
            w.stage->waitForPicture (30000);
            for (int k = 0; k < 20; ++k) w.stage->step (0.033);
            w.stage->waitForPicture (30000);
            const auto before = w.shot();
            const float still = w.stage->strikeShown(), tight = w.stage->cockShown();
            run (*w.p, squillatest::drums (0.14, 500.0, 0.5f), 48000.0);                // one hit, 40 ms ago
            w.stage->step (0.020);
            const float thrown = w.stage->strikeShown();
            w.stage->waitForPicture (30000);
            const auto during = w.shot();
            // the blow's light stays on the arm: the water beside the animal is as it was (a first draft lit a ghost of the club there)
            const juce::Rectangle<int> corner (0, 60, 84, 150), arm (130, 330, 150, 130);
            const double stray = different (before.getClippedImage (corner), during.getClippedImage (corner)), there = different (before.getClippedImage (arm), during.getClippedImage (arm));
            for (int k = 0; k < 8; ++k) w.stage->step (0.033);
            const float loose = w.stage->cockShown();
            for (int k = 0; k < 20; ++k) w.stage->step (0.033);
            const float folded = w.stage->strikeShown();
            setP (*w.p, "strike", 0.0f);
            run (*w.p, squillatest::drums (0.14, 500.0, 0.5f), 48000.0);
            w.stage->step (0.020);
            const float none = w.stage->strikeShown();
            check (still == 0.0f && tight > 0.99f && thrown > 0.9f && loose < 0.3f && folded == 0.0f && none == 0.0f && stray == 0.0 && there > 0.10,
                   "Squilla's window: a hit throws the arm (" + juce::String (thrown, 2) + ") and it folds again; the full spring holds it tight (" + juce::String (tight, 2) + ") and a spent one lets it hang ("
                       + juce::String (loose, 2) + "); with Strike at 0 nothing is thrown (" + juce::String (none, 2) + "); the picture changes where the arm goes (" + juce::String (100.0 * there, 1) + " %) and nowhere beside it (" + juce::String (100.0 * stray, 1) + " %)");
        }

        // ===== what it costs: the arm's places are kept
        {
            Window w;
            setP (*w.p, "strike", 100.0f); setP (*w.p, "load", 60.0f);
            w.stage->waitForPicture (30000);
            auto beats = [&] (int n)
            {
                for (int k = 0; k < n; ++k)
                {
                    run (*w.p, squillatest::drums (0.14, 500.0, 0.5f), 48000.0);
                    for (int j = 0; j < 16; ++j) { w.stage->step (0.033); w.stage->waitForPicture (30000); }
                }
            };
            beats (3);
            const int arms = w.stage->armsDrawn(), bodies = w.stage->bodiesDrawn();
            beats (12);
            check (w.stage->armsDrawn() == arms && w.stage->bodiesDrawn() == bodies && bodies == 2 && arms <= 88,
                   "Squilla's window: three hits draw the arms in every place they go (" + juce::String (arms) + " small pictures); twelve more draw none, and the body is drawn twice, quickly and finely ("
                       + juce::String (w.stage->bodiesDrawn()) + ")");
        }

        // ===== the words over the picture, in every scheme
        {
            juce::StringArray faint;
            double worst = 99.0; juce::String where;
            for (auto& pal : tonkori::ui::palettes())
            {
                scheme (pal.name);
                Window w;
                w.stage->waitForPicture (30000);
                const auto im = w.shot();
                for (auto& l : w.stage->links)
                {
                    // the title's line, the knobs' names and their values: the ground there, at its least kind
                    for (int row : { 0, 15, 84 })
                    {
                        std::vector<double> c;
                        const auto ink = row == 84 ? tonkori::ui::colours::text : tonkori::ui::colours::textDim;
                        for (int y = l.box.getY() + row; y < l.box.getY() + row + 13; y += 2)
                            for (int x = l.box.getX(); x < l.box.getRight(); x += 3)
                                if (im.getBounds().contains (x, y)) c.push_back (tonkori::ui::contrastRatio (ink, im.getPixelAt (x, y)));
                        // (the title is on the ground its own letters stand on: the middle of the values is the ground's)
                        std::nth_element (c.begin(), c.begin() + (int) c.size() / 2, c.end());
                        const double k = c[c.size() / 2];
                        if (k < worst) { worst = k; where = juce::String (pal.name) + ", " + l.title; }
                        if (k < 4.5) faint.add (juce::String (pal.name) + " " + l.title + " " + juce::String (k, 1));
                    }
                }
            }
            scheme (schemeWas);
            check (faint.isEmpty(), "Squilla's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: "
                                        + juce::String (worst, 1) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws, or while the sea floor is being made
        {
            floorThere = nullptr;
            double longest = 0.0;
            for (int k = 0; k < 12; ++k)
            {
                Window w;
                w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f);
                w.stage->turnTo (0.2f * (float) k, 0.1f);
                juce::Thread::sleep (45 * k);
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                w.close();
                longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (longest < 400.0, "Squilla's window: it shuts at once, whatever it is drawing (the longest of twelve: " + juce::String (longest, 1) + " ms)");
        }
    }
}
