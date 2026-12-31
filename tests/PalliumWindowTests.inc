// Included by PalliumTests.inc. Group 277, second half: Pallium's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every pose: each place finite, each normal one long; eight arms with cirri in pairs and a light
//                     each; the web hangs under it with its red side out, and cloaked it is over the head, inside out
//     the picture     the same to the byte each time; every part of it under the pointer
//     the hands       each part, dragged up a quarter of a knob's travel, moves its control by a quarter in one gesture; a
//                     double click puts it back; the water turns it
//     the sound       the lights are as bright as the sound's of their pitch, and go on after it has ended; a hit lets sparks go;
//                     the ball grows and falls; the cloak goes where Turn is
//     the cost        once it has beaten a few rounds, more of them draw nothing anew, and the lights never draw it anew
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/PalliumPanel.h"
#include "../src/ui/Theme.h"

namespace palliumwindowtest
{
    using namespace palliumtest;
    namespace p3 = tonkori::fx::pallium3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline p3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<p3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.pallium");
        std::unique_ptr<juce::AudioProcessorEditor> ed; p3::Stage* stage = nullptr;
        Window() { ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays into it, prepared once: the sound runs on from call to call. The window's clock goes with it. */
        void hear (const juce::AudioBuffer<double>& in, bool first = false, bool watched = true)
        {
            if (first) { p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (48000.0, 256); p->prepareToPlay (48000.0, 256); }
            juce::AudioBuffer<double> io (2, 256); juce::MidiBuffer midi; int k = 0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, 256); p->processBlock (io, midi); if (watched && ++k % 8 == 0) stage->step (2048.0 / 48000.0); }
        }
    };
    inline juce::AudioBuffer<double> silence (double seconds) { juce::AudioBuffer<double> b (2, (int) (seconds * 48000.0)); b.clear(); return b; }

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad; float above = 0.0f, below = 0.0f, outside = 0.0f, inside = 0.0f; int cirri = 0;
            for (int k = 0; k < 15; ++k)
            {
                p3::Pose p; p.turn = (float) (k % 5) / 4.0f; p.swim = (float) k / 15.0f; p.shut = k == 7 ? 1.0f : 0.0f; p.gazeX = k % 3 - 1.0f; const juce::String who = "pose " + juce::String (k) + ": ";
                p3::Face face; const auto m = p3::build (p, face, 1.0f); int odd = 0, bent = 0, out = 0, webs = 0;
                for (auto& v : m.v) { if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z))) ++odd; if (std::abs (p3::length (v.n) - 1.0f) > 0.001f) ++bent; }
                std::set<int> partsThere; std::array<std::set<int>, 8> arms;
                const auto axis = [&] (p3::V3 q) { const p3::V3 d = q - face.whole.t, up = face.whole.cy; return d - up * p3::dot (d, up); };      // from the animal's own axis out
                for (auto& t : m.t)
                {
                    partsThere.insert (t.part); if (t.mat == (int) p3::Mat::cirrus) arms[t.index].insert ((int) t.a / 1000000);
                    if (t.mat == (int) p3::Mat::web && m.v[t.a].v > 0.5f) { ++webs; if (p3::dot (m.v[t.a].rest, axis (m.v[t.a].p)) > 0) ++out; }
                }
                for (auto& a : arms) if (a.empty()) bad.add (who + "an arm has no cirri");
                if (k == 0) for (auto& t : m.t) if (t.mat == (int) p3::Mat::cirrus) ++cirri;
                if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long");
                if (partsThere.size() != 7) bad.add (who + juce::String ((int) partsThere.size()) + " parts");
                float tips = 0.0f; for (auto& t : face.tips) tips += (face.whole.cy.y > 0 ? p3::dot (t - face.whole.t, face.whole.cy) : 0.0f) / 8.0f;
                if (k == 0) { below = tips; outside = (float) out / (float) webs; } if (k == 4) { above = tips; inside = 1.0f - (float) out / (float) webs; }
            }
            check (bad.isEmpty() && below < -2.0f && above > 1.6f && outside > 0.97f && inside > 0.97f && cirri > 8 * 28 * 60, "Pallium's animal: the model is sound in 15 poses: every place finite, every normal one long, eight arms with their cirri; hanging, the web's red side is out ("
                       + juce::String (juce::roundToInt (100.0f * outside)) + " %) and the tips are under it; cloaked, the web is inside out (" + juce::String (juce::roundToInt (100.0f * inside)) + " %) and the tips are over its head" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");
        using P = p3::Part;
        Window open;                                        // (kept open: what all windows share is made once)

        // ===== the picture
        {
            Window w; if (w.stage == nullptr) { check (false, "Pallium's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes(); const bool there = w.stage->waitForPicture (30000); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::StringArray small;
            for (auto [part, n] : { std::pair<P, int> { P::mantle, 12000 }, { P::web, 14000 }, { P::fins, 1500 }, { P::eyes, 2500 }, { P::tips, 200 }, { P::lamps, 150 }, { P::thread, 250 } })
                if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot(); Window again; again.stage->waitForPicture (30000); const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Pallium's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one" + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            std::atomic<bool> go { false }; p3::Renderer r; r.skin = p3::sharedByAll<p3::Skin> (go); p3::View v; v.yaw = -0.95f; v.pitch = 0.1f; v.zoom = 3.7f; v.target = { 0.2f, -0.6f, 0.0f };
            p3::Painting a, b; a.size (640, 380); b.size (640, 380);
            r.setPose (v, 640, 380, {}, false); r.paint (a, r.extent()); r.setPose (v, 640, 380, {}, false); r.paint (b, r.extent());
            int solid = 0, edge = 0; std::array<int, 9> falls {}; for (size_t i = 0; i < a.argb.size(); ++i) { for (size_t k = 0; k < 9; ++k) falls[k] += a.lit[i][k] > 40; if (a.part[i] == 0) continue; if (a.argb[i] >> 24 == 255) ++solid; else ++edge; }
            const int least = *std::min_element (falls.begin(), falls.end());
            check (a.argb == b.argb && a.part == b.part && a.lit == b.lit && solid > 15000 && edge > 250 && least > 40, "Pallium's picture: the same to the byte each time, its edges smooth (" + juce::String (edge) + " points partly covered beside " + juce::String (solid) + " covered), and each of its nine lights falls on it somewhere (" + juce::String (least) + " points or more)");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (30000); const bool wasFine = w.stage->pictureReady(); const int poses = w.stage->posesDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes();
            w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->posesDrawn() == poses && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; const bool rough = ! w.stage->pictureReady();
            w.steps (12, 0.033); const bool fineAgain = w.stage->waitForPicture (30000);
            check (wasFine && rough && fineAgain && took < 2500.0, "Pallium's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w; w.stage->waitForPicture (30000); juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::web, "turn" }, { P::tips, "glow" }, { P::lamps, "glowTime" }, { P::mantle, "cloud" }, { P::fins, "quick" }, { P::eyes, "air" }, { P::thread, "snow" } })
            {
                auto* prm = w.p->apvts.getParameter (id); prm->setValueNotifyingHost (0.5f); w.steps (30); w.stage->waitForPicture (30000);
                const auto at = w.stage->placeOf (part); if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                Gestures g; prm->addListener (&g);
                w.stage->mouseDown (mouse (*w.stage, at, at)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -30.0f), at, 1, true)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true)); w.stage->mouseUp (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                if (std::abs (prm->getValue() - 0.75f) > 0.004f) wrong.add (juce::String (id) + ": moved by " + juce::String (prm->getValue() - 0.5f, 3) + " for a quarter");
                if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g); w.steps (30); w.stage->waitForPicture (30000); const auto now = w.stage->placeOf (part); w.stage->mouseDoubleClick (mouse (*w.stage, now, now, 2));
                if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back");
            }
            check (wrong.isEmpty(), "Pallium's window: the web is Turn, the lights at the tips Glow, the two large ones its time, the mantle the cloud, the fins its quickness, the eyes the air, the thread its snow: each dragged up a quarter of a knob's travel moves by a quarter in one gesture, and a double click puts it back" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            w.steps (60); const juce::Point<float> water (840.0f, 260.0f); w.stage->waitForPicture (30000); const auto before = w.shot();
            w.stage->mouseDown (mouse (*w.stage, water, water)); w.stage->mouseDrag (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true)); w.stage->mouseUp (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow(); w.steps (12, 0.033); w.stage->waitForPicture (30000); const auto after = w.shot();
            w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2)); w.steps (60, 0.033);
            check (turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Pallium's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the sound in the picture
        {
            // each arm's light is the sound's of its pitch, and goes on when the sound has ended
            Window w; w.stage->waitForPicture (30000); setP (*w.p, "glow", 100.0f); setP (*w.p, "glowTime", 9000.0f);
            auto brightest = [&] { int b = 0; for (int k = 1; k < 8; ++k) if (w.stage->lightNow (k) > w.stage->lightNow (b)) b = k; return b; };
            juce::StringArray lit; bool rising = true; int last = -1; float during = 0.0f, dark = 0.0f; w.hear (silence (0.4), true); for (int k = 0; k < 8; ++k) dark = juce::jmax (dark, w.stage->lightNow (k));
            for (double hz : { 110.0, 440.0, 1500.0, 5000.0 }) { w.hear (tones (0.5, { { hz, 0.4 } }), true); w.hear (silence (0.35)); const int b = brightest(); during = w.stage->lightNow (b); lit.add (juce::String (b + 1)); rising = rising && b > last && during > 2.5f * dark; last = b; }
            w.hear (silence (1.6)); const float later = w.stage->lightNow (brightest());
            check (rising && later > 1.5f * dark && later < during, "Pallium's window: notes of 110, 440, 1500 and 5000 Hz light the arms " + lit.joinIntoString (", ") + "; the light goes on when the note has ended (" + juce::String (during, 2) + "), and has faded a second and a half later (" + juce::String (later, 2) + "; unlit " + juce::String (dark, 2) + ")");

            // a hit lets a cloud of sparks go
            setP (*w.p, "cloud", 100.0f); setP (*w.p, "cloudTime", 500.0f); w.hear (hit (0.6, 0.2, 400.0), true); const int flew = w.stage->sparksNow(); w.hear (silence (2.0)); w.steps (30);
            check (flew >= 20 && w.stage->sparksNow() == 0, "Pallium's window: a hit lets " + juce::String (flew) + " sparks go from its arms, and they are gone when the cloud is");

            // the ball: gathered, and let fall on the bar
            setP (*w.p, "cloud", 0.0f); setP (*w.p, "snow", 80.0f); setP (*w.p, "falls", 0.0f); float most = 0.0f, fell = 0.0f; auto in = drums (4.6, 170.0, 0.6); w.hear (silence (0.1), true);
            for (int s = 0; s + 4800 <= in.getNumSamples(); s += 4800) { juce::AudioBuffer<double> part (2, 4800); for (int c = 0; c < 2; ++c) part.copyFrom (c, 0, in, c, s, 4800); w.hear (part); most = juce::jmax (most, w.stage->ballNow()); fell = juce::jmax (fell, w.stage->fallingNow()); }
            check (most > 0.3f && fell > 0.5f, "Pallium's window: the ball on its thread grows with what is gathered (to " + juce::String (juce::roundToInt (most * 100.0f)) + " %) and sinks away when it falls");

            // the cloak goes where Turn is, with or without a sound
            setP (*w.p, "snow", 0.0f); setP (*w.p, "turn", 100.0f); w.steps (30); w.stage->waitForPicture (30000); const float up = w.stage->poseNow().turn; const int web = w.stage->pixelsOf (P::web), mantle = w.stage->pixelsOf (P::mantle);
            setP (*w.p, "turn", 0.0f); w.steps (30); w.stage->waitForPicture (30000); const float down = w.stage->poseNow().turn; const int bare = w.stage->pixelsOf (P::mantle);
            check (up == 1.0f && down == 0.0f && web > 10000 && mantle < bare * 3 / 4, "Pallium's window: at Turn 100 the cloak is up over it (" + juce::String (100 - juce::roundToInt (100.0 * mantle / juce::jmax (1, bare))) + " % of its body hidden), at 0 it hangs");

            // Reduced motion: it hangs still
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced; auto song = tones (0.5, { { 300.0, 0.3 } });
            w.hear (song); const auto a = w.stage->poseNow(); w.hear (song); w.steps (60); const auto b = w.stage->poseNow(); setP (*w.p, "cloud", 100.0f); w.hear (hit (0.6, 0.2, 400.0)); const int sparks = w.stage->sparksNow();
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (a.swim == b.swim && a.gazeX == b.gazeX && b.shut == 0.0f && sparks == 0, "Pallium's window: with Motion on Reduced it hangs still, and shows only its lights and its cloak");
        }

        // ===== what it costs
        {
            Window w; setP (*w.p, "glow", 100.0f); w.stage->waitForPicture (30000); auto notes = tones (4.2 / 36.0, { { 300.0, 0.3 } }); w.hear (notes, true, false);
            auto round = [&] { for (int k = 0; k < 36; ++k) { w.hear (notes, false, false); w.stage->step (4.2 / 36.0); w.stage->waitForPicture (30000); } };
            for (int k = 0; k < 5; ++k) round();
            const int poses = w.stage->posesDrawn(); for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() - poses <= 4 && w.stage->watersDrawn() <= 2 && poses <= 110, "Pallium's window: a few rounds of its beat draw every pose in them (" + juce::String (poses) + "); six more rounds draw " + juce::String (w.stage->posesDrawn() - poses) + ", though its lights have changed all the while");
            juce::Image to (juce::Image::ARGB, w.stage->getWidth(), w.stage->getHeight(), true); double best = 1.0e9; for (int k = 0; k < 8; ++k) { w.hear (notes, false, false); w.stage->step (0.05); juce::Graphics g (to); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (best < 40.0, "Pallium's window: laid down with its lights in " + juce::String (best, 1) + " ms");
        }

        // ===== the words over the picture, in every scheme
        {
            juce::StringArray faint; double worst = 99.0; juce::String where;
            for (auto& pal : tonkori::ui::palettes())
            {
                scheme (pal.name); Window w; w.stage->waitForPicture (30000); const auto im = w.shot();
                auto look = [&] (juce::Rectangle<int> r, juce::Colour ink, const juce::String& what)
                {
                    std::vector<double> c; for (int y = r.getY(); y < r.getBottom(); y += 2) for (int x = r.getX(); x < r.getRight(); x += 3) if (im.getBounds().contains (x, y)) c.push_back (tonkori::ui::contrastRatio (ink, im.getPixelAt (x, y)));
                    std::nth_element (c.begin(), c.begin() + (int) c.size() / 2, c.end()); const double k = c[c.size() / 2]; if (k < worst) { worst = k; where = juce::String (pal.name) + ", " + what; } if (k < 4.5) faint.add (juce::String (pal.name) + " " + what + " " + juce::String (k, 1));
                };
                for (auto& l : w.stage->links) for (int row : { 0, 15, 84 }) look ({ l.box.getX(), l.box.getY() + row, l.box.getWidth(), 13 }, row == 84 ? tonkori::ui::colours::text : tonkori::ui::colours::textDim, l.title);
            }
            scheme (schemeWas);
            check (faint.isEmpty(), "Pallium's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + juce::String (worst, 1) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws
        {
            double longest = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                if (k == 6) open.close();                   // (from here on the last window takes with it what they share)
                Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); w.stage->turnTo (0.2f * (float) k, 0.1f); juce::Thread::sleep (k < 6 ? 15 * k : 40 * (k - 5));
                const double t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (longest < 400.0, "Pallium's window: it shuts at once, whatever it is drawing (the longest of eight: " + juce::String (longest, 1) + " ms)");
        }
    }
}
