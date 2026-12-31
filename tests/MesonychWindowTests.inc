// Included by MesonychTests.inc. Group 278, second half: Mesonych's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every pose: each place finite, each normal one long; eight arms with hooks and suckers, two
//                     clubs with hooks, its organs inside its skin
//     the picture     the same to the byte each time; its skin seen through; every part of it under the pointer
//     the hands       each part, dragged up a quarter of a knob's travel, moves its control by a quarter in one gesture; a
//                     double click puts it back; the water turns it
//     the sound       its pupils are as wide as the filter is open; it reaches out while a key is down; each strike is a jet
//                     and a ring
//     the cost        once it has gone a few rounds, more of them draw nothing anew, and playing never draws it anew
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/MesonychPanel.h"
#include "../src/ui/Theme.h"

namespace mesonychwindowtest
{
    using namespace mesonychtest;
    namespace m3 = tonkori::fx::mesonych3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline m3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<m3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("inst.mesonych");
        std::unique_ptr<juce::AudioProcessorEditor> ed; m3::Stage* stage = nullptr;
        Window() { ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays these messages into it, prepared once: the sound runs on from call to call, and the window's clock with it. */
        void hear (double seconds, const Notes& notes, bool first = false, bool watched = true)
        {
            if (first) { p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (48000.0, 256); p->prepareToPlay (48000.0, 256); }
            juce::AudioBuffer<double> io (2, 256); int k = 0;
            for (int s = 0; s + 256 <= (int) (seconds * 48000.0); s += 256) { io.clear(); juce::MidiBuffer midi; for (auto& [t, m] : notes) if (const int at = juce::roundToInt (t * 48000.0); at >= s && at < s + 256) midi.addEvent (m, at - s); p->processBlock (io, midi); if (watched && ++k % 8 == 0) stage->step (2048.0 / 48000.0); }
        }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad; int hooks = 0; float out = 0.0f, reach = 0.0f, rest = 0.0f;
            for (int k = 0; k < 12; ++k)
            {
                m3::Pose p; p.open = (float) (k % 4) / 3.0f; p.round = (float) k / 12.0f; p.shut = k == 7 ? 1.0f : 0.0f; p.gazeX = k % 3 - 1.0f; const juce::String who = "pose " + juce::String (k) + ": "; m3::Face face; const auto m = m3::build (p, face, 1.0f); int odd = 0, bent = 0;
                for (auto& v : m.v) { if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z))) ++odd; if (std::abs (m3::length (v.n) - 1.0f) > 0.001f) ++bent; }
                std::set<int> partsThere; std::map<int, std::set<int>> hooked; for (auto& t : m.t) { partsThere.insert (t.part); if (t.mat == (int) m3::Mat::hook) hooked[t.part].insert (t.index); }
                // its organs lie inside its skin
                for (auto& t : m.t) if (t.mat == (int) m3::Mat::gland || t.mat == (int) m3::Mat::gill || t.mat == (int) m3::Mat::gut || t.mat == (int) m3::Mat::pen) { const auto q = m.v[t.a].p; const float at = m3::clamp01 ((q.x - m3::tail) / (m3::collar - m3::tail)); out = std::max (out, std::sqrt ((q.y / 0.96f) * (q.y / 0.96f) + q.z * q.z) - m3::girth (at) - 0.05f); }
                if (hooked[(int) m3::Part::arms].size() != 8 || hooked[(int) m3::Part::clubs].size() != 2) bad.add (who + "hooks on " + juce::String ((int) hooked[(int) m3::Part::arms].size()) + " arms and " + juce::String ((int) hooked[(int) m3::Part::clubs].size()) + " clubs");
                if (k == 0) for (auto& t : m.t) hooks += t.mat == (int) m3::Mat::hook; if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long"); if (partsThere.size() != 8) bad.add (who + juce::String ((int) partsThere.size()) + " parts");
                float wide = 0.0f; for (auto& t : face.tips) wide = std::max (wide, m3::length (t - face.beak)); if (k == 0) rest = m3::length (face.tips[2] - face.tips[5]); if (k == 3) reach = m3::length (face.tips[2] - face.tips[5]);
            }
            check (bad.isEmpty() && out < 0.02f && hooks > 5000 && reach > rest * 1.4f, "Mesonych's animal: the model is sound in 12 poses: every place finite, every normal one long, hooks on all eight arms and both clubs, and its organs inside its skin; reaching, its arms are " + juce::String (juce::roundToInt (100.0f * (reach / rest - 1.0f))) + " % farther apart" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");
        using P = m3::Part;
        Window open;                                        // (kept open: what all windows share is made once)

        // ===== the picture
        {
            Window w; if (w.stage == nullptr) { check (false, "Mesonych's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes(); const bool there = w.stage->waitForPicture (30000); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::StringArray small;
            for (auto [part, n] : { std::pair<P, int> { P::mantle, 14000 }, { P::fins, 2000 }, { P::eyes, 7000 }, { P::lamps, 500 }, { P::arms, 8000 }, { P::clubs, 4000 }, { P::beak, 25 }, { P::funnel, 700 } })
                if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot(); Window again; again.stage->waitForPicture (30000); const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Mesonych's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one" + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            std::atomic<bool> go { false }; m3::Renderer r; r.skin = m3::sharedByAll<m3::Skin> (go); m3::View v; v.yaw = -0.95f; v.pitch = 0.0f; v.zoom = 4.3f; v.target = { 0.6f, -0.6f, 0.0f };
            m3::Painting a, b; a.size (640, 380); b.size (640, 380);
            r.setPose (v, 640, 380, {}, false); r.paint (a, r.extent()); r.setPose (v, 640, 380, {}, false); r.paint (b, r.extent());
            int solid = 0, edge = 0, clear = 0; std::array<int, 9> falls {}; for (size_t i = 0; i < a.argb.size(); ++i) { for (size_t k = 0; k < 9; ++k) falls[k] += a.lit[i][k] > 40; if (a.part[i] == 0) continue; if (a.argb[i] >> 24 == 255) ++solid; else if (a.part[i] == (int) P::mantle && a.argb[i] >> 24 < 190) ++clear; else ++edge; }
            const int least = *std::min_element (falls.begin(), falls.begin() + 8);
            check (a.argb == b.argb && a.part == b.part && a.lit == b.lit && solid > 15000 && edge > 250 && clear > 4000 && least > 40, "Mesonych's picture: the same to the byte each time, its edges smooth, and its skin seen through: the water shows in " + juce::String (clear) + " points of its mantle (" + juce::String (solid) + " are covered); each of the eight things laid on it has its place (" + juce::String (least) + " points or more)");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (30000); const bool wasFine = w.stage->pictureReady(); const int poses = w.stage->posesDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes();
            w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->posesDrawn() == poses && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; const bool rough = ! w.stage->pictureReady();
            w.steps (12, 0.033); const bool fineAgain = w.stage->waitForPicture (30000);
            check (wasFine && rough && fineAgain && took < 2500.0, "Mesonych's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w; w.stage->waitForPicture (30000); juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::mantle, "sub" }, { P::fins, "detune" }, { P::eyes, "cutoff" }, { P::lamps, "resonance" }, { P::arms, "reach" }, { P::clubs, "hooks" }, { P::beak, "drive" }, { P::funnel, "release" } })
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
            check (wrong.isEmpty(), "Mesonych's window: the mantle is the sub, the fins how far apart the voices are, the eyes the cutoff, the lights under them the resonance, the arms Reach, the clubs the hooks, the beak the bite, the funnel the release: each dragged up a quarter of a knob's travel moves by a quarter in one gesture, and a double click puts it back" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            w.steps (60); const juce::Point<float> water (960.0f, 330.0f); w.stage->waitForPicture (30000); const auto before = w.shot();
            w.stage->mouseDown (mouse (*w.stage, water, water)); w.stage->mouseDrag (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true)); w.stage->mouseUp (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow(); w.steps (12, 0.033); w.stage->waitForPicture (30000); const auto after = w.shot();
            w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2)); w.steps (60, 0.033);
            check (turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Mesonych's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the sound in the picture
        {
            Window w; w.stage->waitForPicture (30000); setP (*w.p, "reach", 80.0f); setP (*w.p, "fall", 800.0f); setP (*w.p, "cutoff", 100.0f); w.hear (0.4, {}, true); const float narrow = w.stage->pupilNow(), shutArms = w.stage->poseNow().open;
            float wide = 0.0f; for (int k = 0; k < 4; ++k) { w.hear (0.0428, k == 0 ? Notes { { 0.0, on (40) } } : Notes {}); wide = juce::jmax (wide, w.stage->pupilNow()); } const float openArms = w.stage->poseNow().open; const int jet = w.stage->bubblesNow(), rings = w.stage->ringsNow(); w.hear (1.2, {}); const float back = w.stage->pupilNow(), held = w.stage->poseNow().open; w.hear (0.8, { { 0.0, off (40) } }); w.steps (60); const float after = w.stage->poseNow().open; const int left = w.stage->bubblesNow();
            check (wide > narrow + 0.12f && std::abs (back - narrow) < 0.03f && openArms > 0.8f && held > 0.8f && shutArms == 0.0f && after == 0.0f && jet >= 8 && rings >= 1 && left == 0, "Mesonych's window: with each note its pupils widen as the filter opens (from " + juce::String (juce::roundToInt (narrow * 100.0f)) + " to " + juce::String (juce::roundToInt (wide * 100.0f)) + " % of its eye) and go back with it; it reaches out while the key is down; each strike is a jet of " + juce::String (jet) + " bubbles and a ring through the water");

            // the eyes in the picture: more dark in them when the filter is open
            auto dark = [&] { w.steps (30); w.stage->waitForPicture (30000); const auto im = w.shot(); int n = 0; for (int y = 150; y < 420; ++y) for (int x = 350; x < 650; ++x) if (w.stage->partAt ({ (float) x, (float) y }) == P::eyes && im.getPixelAt (x, y).getPerceivedBrightness() < 0.10f) ++n; return n; };
            setP (*w.p, "cutoff", 30.0f); const int little = dark(); setP (*w.p, "cutoff", 16000.0f); const int much = dark(); check (little > 400 && much > little * 2, "Mesonych's window: with nothing playing its pupils show the cutoff: " + juce::String (little) + " points dark at 30 Hz, " + juce::String (much) + " at 16 kHz");

            // Reduced motion: it hangs still
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced; w.hear (0.5, { { 0.0, on (40) } }); const auto a = w.stage->poseNow(); w.hear (0.5, {}); w.steps (60); const auto b = w.stage->poseNow(); w.hear (0.3, { { 0.0, on (45) } }); const int bubbles = w.stage->bubblesNow(); tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (a.round == b.round && b.shut == 0.0f && bubbles == 0, "Mesonych's window: with Motion on Reduced it hangs still, and shows only its eyes, its lights and its arms");
        }

        // ===== what it costs
        {
            Window w; w.stage->waitForPicture (30000); w.hear (0.5, { { 0.0, on (40) } }, true); w.steps (6, 0.03);
            auto round = [&] { for (int k = 0; k < 20; ++k) { w.hear (3.4 / 20.0, k % 5 == 0 ? Notes { { 0.0, on (36 + k) }, { 0.05, off (35 + k) } } : Notes {}, false, false); w.stage->step (3.4 / 20.0); w.stage->waitForPicture (30000); } };
            for (int k = 0; k < 5; ++k) round();
            const int poses = w.stage->posesDrawn(); for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() - poses <= 4 && w.stage->watersDrawn() <= 2 && poses <= 90, "Mesonych's window: a few rounds of its fins draw every pose in them (" + juce::String (poses) + "); six more rounds, played all the while, draw " + juce::String (w.stage->posesDrawn() - poses));
            juce::Image to (juce::Image::ARGB, w.stage->getWidth(), w.stage->getHeight(), true); double best = 1.0e9; for (int k = 0; k < 8; ++k) { w.hear (0.05, {}, false, false); w.stage->step (0.05); juce::Graphics g (to); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (best < 40.0, "Mesonych's window: laid down with its lights in " + juce::String (best, 1) + " ms");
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
            check (faint.isEmpty(), "Mesonych's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + juce::String (worst, 1) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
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
            check (longest < 400.0, "Mesonych's window: it shuts at once, whatever it is drawing (the longest of eight: " + juce::String (longest, 1) + " ms)");
        }
    }
}
