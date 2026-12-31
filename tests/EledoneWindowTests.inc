// Included by EledoneTests.inc. Group 281, second half: Eledone's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every shape: each place finite, each normal one long, eight arms with one row of suckers each; they
//                     point where they are placed, in order, and never lie on each other
//     the picture     the same to the byte each time; every part of it under the pointer
//     the hands       an arm is moved two ways at once, each in one gesture, and touched by a click; the other parts as in every
//                     animal; a double click puts them back; the water turns it
//     the sound       each light is as bright as its share sounds, and hangs where it sounds; a touch runs over the skin of the arms
//                     it reaches and no others
//     the cost        once it has gone a few rounds, more of them draw nothing anew, and playing never draws it anew
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/EledonePanel.h"
#include "../src/ui/Theme.h"

namespace eledonewindowtest
{
    using namespace eledonetest;
    namespace n3 = tonkori::fx::eledone3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline n3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<n3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.eledone"); std::unique_ptr<juce::AudioProcessorEditor> ed; n3::Stage* stage = nullptr; int at = 0;
        Window (With with = {}) { for (auto& [k, v] : with) setP (*p, k, v); ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays into it, prepared once: the sound runs on from call to call, and the window's clock with it. */
        void hear (double seconds, const Sound& in, bool first = false, bool watched = true)
        {
            if (first) { at = 0; p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); }
            Sound io (2, 256); juce::MidiBuffer midi; int k = 0; for (int s = 0; s + 256 <= (int) (seconds * rate); s += 256, at += 256) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) io.setSample (c, i, in.getSample (c, (at + i) % in.getNumSamples())); p->processBlock (io, midi); if (watched && ++k % 4 == 0) stage->step (1024.0 / rate); }
        }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad; double nearest = 9.0; juce::Random r (5); for (int k = 0; k < 12; ++k)
            {
                n3::Pose p; for (size_t i = 0; i < 8; ++i) { p.place[i] = k == 0 ? 0.0f : (k == 1 ? 1.0f : 2.0f * r.nextFloat() - 1.0f); p.lift[i] = k == 2 ? 0.0f : r.nextFloat(); } p.round = (float) k / 12.0f; p.open = k % 3 == 0 ? 0.35f : 0.95f; const juce::String who = "shape " + juce::String (k) + ": "; n3::Face face; const auto m = n3::build (p, face, 1.0f); int odd = 0, bent = 0, under = 0;
                for (auto& v : m.v) { if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z))) ++odd; if (std::abs (n3::length (v.n) - 1.0f) > 0.001f) ++bent; }
                std::set<int> partsThere; std::array<int, 8> suckers {}; for (auto& t : m.t) { partsThere.insert (t.part); if (t.mat == (int) n3::Mat::sucker) ++suckers[t.index]; if (t.mat == (int) n3::Mat::arm && m.v[t.a].p.y < n3::floorAt - 0.12f) ++under; }
                for (int q : suckers) if (q < 25 * 18 * 12) bad.addIfNotAlreadyThere (who + "too few suckers"); if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long"); if (partsThere.size() != 14) bad.add (who + juce::String ((int) partsThere.size()) + " parts"); if (under > 0) bad.add (who + "an arm goes into the ground");
                for (int i = 0; i < 8; ++i) for (int j = 0; j < 8; ++j) { if (i != j) nearest = juce::jmin (nearest, (double) std::abs (face.angle[i] - face.angle[j])); if (p.place[(size_t) i] < p.place[(size_t) j] && face.angle[i] >= face.angle[j]) bad.addIfNotAlreadyThere (who + "arms out of order"); }
            }
            check (bad.isEmpty() && nearest > 0.15, "Eledone's animal: the model is sound in 12 shapes: every place finite, every normal one long, eight arms with a row of suckers each, in the order they are placed and never on each other (the nearest two " + one (juce::radiansToDegrees (nearest)) + " degrees apart)" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");
        using P = n3::Part;
        Window open;                                        // (kept open: what all windows share is made once)

        // ===== the picture
        {
            Window w; if (w.stage == nullptr) { check (false, "Eledone's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes(); const bool there = w.stage->waitForPicture (60000); const double took = juce::Time::getMillisecondCounterHiRes() - t0; juce::StringArray small;
            std::vector<std::pair<P, int>> least { { P::body, 14000 }, { P::eyes, 1500 }, { P::web, 1200 }, { P::funnel, 60 }, { P::shell, 900 } }; for (int k = 0; k < 8; ++k) least.push_back ({ n3::armPart (k), 1400 });
            for (auto [part, n] : least) if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot(); Window again; again.stage->waitForPicture (60000); const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Eledone's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one" + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            std::atomic<bool> go { false }; n3::Renderer r; r.skin = n3::sharedByAll<n3::Skin> (go); n3::View v; v.yaw = 0.0f; v.pitch = 0.40f; v.zoom = 3.7f; v.target = { 0.0f, -0.80f, -0.5f }; n3::Pose q; for (size_t k = 0; k < 8; ++k) { q.place[k] = -0.9f + 0.257f * (float) k; q.lift[k] = 0.7f; } n3::Painting a, b; a.size (640, 380); b.size (640, 380);
            r.setPose (v, 640, 380, q, false); r.paint (a, r.extent()); r.setPose (v, 640, 380, q, false); r.paint (b, r.extent()); int solid = 0, edge = 0, shade = 0; std::set<int> whose; for (size_t i = 0; i < a.argb.size(); ++i) { const auto c = a.argb[i]; if (a.part[i] == 0) { shade += (c >> 24) > 40 && (c & 0xffffffu) == 0; continue; } if (c >> 24 == 255) ++solid; else ++edge; if (a.lit[i][4] == 255) whose.insert (juce::roundToInt (a.lit[i][0] / 255.0f * 9.0f)); }
            check (a.argb == b.argb && a.part == b.part && a.lit == b.lit && solid > 15000 && edge > 400 && shade > 1500 && whose.size() == 8, "Eledone's picture: the same to the byte each time, its edges smooth (" + juce::String (solid) + " points covered, " + juce::String (edge) + " in part), its shadow on the ground (" + juce::String (shade) + " points), and all eight arms can be told apart");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (60000); const bool wasFine = w.stage->pictureReady(); const int poses = w.stage->posesDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->posesDrawn() == poses && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; const bool rough = ! w.stage->pictureReady(); w.steps (12, 0.033); const bool fineAgain = w.stage->waitForPicture (60000);
            check (wasFine && rough && fineAgain && took < 3000.0, "Eledone's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w; w.stage->waitForPicture (60000); juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::body, "reach" }, { P::eyes, "will" }, { P::web, "touch" }, { P::funnel, "run" }, { P::shell, "grip" } })
            {
                auto* prm = w.p->apvts.getParameter (id); prm->setValueNotifyingHost (0.5f); const float was = prm->getValue(); w.steps (4); w.stage->waitForPicture (60000); const auto at = w.stage->placeOf (part); if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                Gestures g; prm->addListener (&g); w.stage->mouseDown (mouse (*w.stage, at, at)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -30.0f), at, 1, true)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true)); w.stage->mouseUp (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                if (std::abs (prm->getValue() - was - 0.25f) > 0.004f) wrong.add (juce::String (id) + ": moved by " + juce::String (prm->getValue() - was, 3) + " for a quarter"); if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g); w.stage->mouseDoubleClick (mouse (*w.stage, at, at, 2)); if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back");
            }
            check (wrong.isEmpty(), "Eledone's window: the body is how far the arms reach, the eyes their will, the web the touch, the funnel how fast it runs, the shell their grip: each a quarter of a knob's travel for a quarter, in one gesture, and a double click puts it back" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            // an arm: two ways at once
            wrong.clear(); int chosen = -1; for (int k : { 0, 3, 6 })
            {
                w.steps (4); w.stage->waitForPicture (60000); auto *lev = w.p->apvts.getParameter (arm (k, "lev")), *pan = w.p->apvts.getParameter (arm (k, "pan")); lev->setValueNotifyingHost (0.5f); pan->setValueNotifyingHost (0.5f); w.steps (4); w.stage->waitForPicture (60000); const auto at = w.stage->placeOf (n3::armPart (k)); if (at.x < 0) { wrong.add ("arm " + juce::String (k + 1) + " is not there"); continue; } const float wasL = lev->getValue(), wasP = pan->getValue();
                Gestures g, h; lev->addListener (&g); pan->addListener (&h); w.stage->mouseDown (mouse (*w.stage, at, at)); chosen = w.stage->chosen; w.stage->mouseDrag (mouse (*w.stage, at.translated (70.0f, -30.0f), at, 1, true)); w.stage->mouseDrag (mouse (*w.stage, at.translated (109.0f, -60.0f), at, 1, true)); w.stage->mouseUp (mouse (*w.stage, at.translated (109.0f, -60.0f), at, 1, true));
                if (std::abs (lev->getValue() - wasL - 0.25f) > 0.004f || std::abs (pan->getValue() - wasP - 0.20f) > 0.004f) wrong.add ("arm " + juce::String (k + 1) + ": level by " + juce::String (lev->getValue() - wasL, 3) + ", place by " + juce::String (pan->getValue() - wasP, 3)); if (g.begun != 1 || g.ended != 1 || h.begun != 1 || h.ended != 1) wrong.add ("arm " + juce::String (k + 1) + ": its gestures"); if (chosen != k) wrong.add ("arm " + juce::String (k + 1) + " is not the one chosen");
                // a hand that goes straight across leaves the level alone
                const float level = lev->getValue(); w.steps (4); w.stage->waitForPicture (60000); const auto now = w.stage->placeOf (n3::armPart (k)); w.stage->mouseDown (mouse (*w.stage, now, now)); w.stage->mouseDrag (mouse (*w.stage, now.translated (-60.0f, 4.0f), now, 1, true)); w.stage->mouseUp (mouse (*w.stage, now.translated (-60.0f, 4.0f), now, 1, true)); if (lev->getValue() != level) wrong.add ("arm " + juce::String (k + 1) + ": moved across, its level went too");
                lev->removeListener (&g); pan->removeListener (&h); w.steps (4); w.stage->waitForPicture (60000); const auto there = w.stage->placeOf (n3::armPart (k)); w.stage->mouseDoubleClick (mouse (*w.stage, there, there, 2)); if (std::abs (lev->getValue() - lev->getDefaultValue()) > 0.0001f || std::abs (pan->getValue() - pan->getDefaultValue()) > 0.0001f) wrong.add ("arm " + juce::String (k + 1) + ": a double click does not put it back");
            }
            check (wrong.isEmpty(), "Eledone's window: an arm is moved two ways at once, across for its place and up or down for its level, each in one gesture; its knobs come up below; and a hand that goes straight across leaves its level alone" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            w.steps (30); const juce::Point<float> water (985.0f, 190.0f); w.stage->waitForPicture (60000); const auto before = w.shot(); w.stage->mouseDown (mouse (*w.stage, water, water)); w.stage->mouseDrag (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true)); w.stage->mouseUp (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow(); w.steps (12, 0.033); w.stage->waitForPicture (60000); const auto after = w.shot(); w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2)); w.steps (60, 0.033);
            check (turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Eledone's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the sound in the picture
        {
            Window w ({ { "will", 0.0f }, { "touch", 0.0f } }); w.stage->waitForPicture (60000); const auto low = tones (4.0, { { middle (1), 0.3 } }), high = tones (4.0, { { middle (6), 0.1 } }); w.hear (0.8, low, true); const float one_ = w.stage->lightIn (1), other = w.stage->lightIn (6); w.hear (1.6, high); const float one2 = w.stage->lightIn (1), other2 = w.stage->lightIn (6);
            check (one_ > 0.6f && other < 0.05f && other2 > 0.6f && one2 < 0.05f, "Eledone's window: each arm's light is as bright as its share sounds (a low tone: arm 2 at " + juce::String (juce::roundToInt (100.0f * one_)) + " %, arm 7 at " + juce::String (juce::roundToInt (100.0f * other)) + "; a high one: " + juce::String (juce::roundToInt (100.0f * one2)) + " and " + juce::String (juce::roundToInt (100.0f * other2)) + ")");
            // the lights hang from left to right as the arms are placed, and swing away when an arm stirs by itself
            std::vector<std::pair<float, float>> row; for (int k = 0; k < 8; ++k) row.push_back ({ w.p->apvts.getParameter (arm (k, "pan"))->getValue(), w.stage->lightAt (k).x }); std::sort (row.begin(), row.end()); bool ordered = true; for (size_t k = 1; k < row.size(); ++k) ordered = ordered && row[k].second > row[k - 1].second;
            setP (*w.p, "will", 100.0f); setP (*w.p, "stirs", 6.0f); setP (*w.p, "moves", 0.0f); std::array<float, 8> lo, hi; lo.fill (1.0e9f); hi.fill (-1.0e9f); for (int k = 0; k < 60; ++k) { w.hear (0.05, high); for (int i = 0; i < 8; ++i) { const float x = w.stage->lightAt (i).x; lo[(size_t) i] = juce::jmin (lo[(size_t) i], x); hi[(size_t) i] = juce::jmax (hi[(size_t) i], x); } } int swung = 0; for (size_t i = 0; i < 8; ++i) swung += hi[i] - lo[i] > 25.0f;
            check (ordered && swung >= 6, "Eledone's window: the lights hang from left to right as the arms are placed, and swing away when the arms stir by themselves (" + juce::String (swung) + " of 8 in three seconds)");
        }
        {
            // one hit in an arm, and the touch: the wave runs over the arms it reaches, and only over those
            Window w ({ { "share", 1.0f }, { "will", 0.0f }, { "touch", 0.0f } }); w.stage->waitForPicture (60000); Sound hit (2, (int) (1.0 * rate)); hit.clear(); for (int i = 0; i < 2000; ++i) for (int c = 0; c < 2; ++c) hit.setSample (c, 4800 + i, 0.6 * std::exp (-i / 300.0) * std::sin (0.1 * i)); w.hear (0.16, hit, true); std::set<int> first; for (int k = 0; k < 8; ++k) if (w.stage->waveIn (k) >= 0.0f) first.insert (k); const int struck = state (*w.p).touched;
            setP (*w.p, "touch", 100.0f); setP (*w.p, "run", 20.0f); w.hear (0.84, hit); w.hear (0.24, hit); std::set<int> all; for (int k = 0; k < 8; ++k) if (w.stage->waveIn (k) >= 0.0f) all.insert (k);
            check (first.size() == 1 && *first.begin() == struck && all.size() == 8, "Eledone's window: a hit runs over the skin of the arm it comes to, and with all of the touch over the other seven");
            // a click on an arm is a touch
            Window q ({ { "will", 0.0f }, { "touch", 100.0f }, { "run", 20.0f } }); q.stage->waitForPicture (60000); Sound none (2, 48000); none.clear(); q.hear (0.3, none, true); const auto at = q.stage->placeOf (P::arm5); const float level = q.p->apvts.getParameter ("a5lev")->getValue(); q.stage->mouseDown (mouse (*q.stage, at, at)); q.stage->mouseUp (mouse (*q.stage, at, at)); q.hear (0.2, none); int ran = 0; for (int k = 0; k < 8; ++k) ran += q.stage->waveIn (k) >= 0.0f;
            check (ran == 8 && q.p->apvts.getParameter ("a5lev")->getValue() == level && q.stage->chosen == 4, "Eledone's window: an arm clicked is touched, and the touch runs on, even in silence; nothing is set by it");
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced; const auto drumsIn = drums (4.0, 250.0, 0.5); w.hear (0.4, drumsIn); const float a = w.stage->poseNow().round; w.hear (0.8, drumsIn); const float b = w.stage->poseNow().round; int waving = 0; for (int k = 0; k < 8; ++k) waving += w.stage->waveIn (k) >= 0.0f && w.stage->waveIn (k) < 0.35f; tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (a == b && waving == 0, "Eledone's window: with Motion on Reduced it sits still and no wave runs over it");
        }

        // ===== what it costs
        {
            const auto all = noise (4.0, 0.1, 40.0, 16000.0, -3.0, 62); Window w; w.stage->waitForPicture (60000); w.hear (1.5, all, true); w.steps (6, 0.03);
            auto round = [&] { for (int k = 0; k < 24; ++k) { w.hear (5.0 / 24.0, all, false, false); w.stage->step (5.0 / 24.0); w.stage->waitForPicture (60000); } }; for (int k = 0; k < 4; ++k) round();
            const int poses = w.stage->posesDrawn(); for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() - poses <= 4 && w.stage->watersDrawn() <= 2 && poses <= 90, "Eledone's window: a few rounds of its arms draw every pose in them (" + juce::String (poses) + "); six more rounds, played all the while, draw " + juce::String (w.stage->posesDrawn() - poses));
            juce::Image to (juce::Image::ARGB, w.stage->getWidth(), w.stage->getHeight(), true); double best = 1.0e9; for (int k = 0; k < 8; ++k) { w.hear (0.05, all, false, false); w.stage->step (0.05); juce::Graphics g (to); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (best < 60.0, "Eledone's window: laid down with the lights on it in " + one (best) + " ms");
        }

        // ===== the words over the picture, in every scheme
        {
            juce::StringArray faint; double worst = 99.0; juce::String where;
            for (auto& pal : tonkori::ui::palettes())
            {
                scheme (pal.name); Window w; w.stage->waitForPicture (60000); const auto im = w.shot();
                auto look = [&] (juce::Rectangle<int> r, juce::Colour ink, const juce::String& what)
                {
                    std::vector<double> c; for (int y = r.getY(); y < r.getBottom(); y += 2) for (int x = r.getX(); x < r.getRight(); x += 3) if (im.getBounds().contains (x, y)) c.push_back (tonkori::ui::contrastRatio (ink, im.getPixelAt (x, y)));
                    std::nth_element (c.begin(), c.begin() + (int) c.size() / 2, c.end()); const double k = c[c.size() / 2]; if (k < worst) { worst = k; where = juce::String (pal.name) + ", " + what; } if (k < 4.5) faint.add (juce::String (pal.name) + " " + what + " " + one (k));
                };
                for (auto& l : w.stage->links) for (int row : { 0, 15, 84 }) look ({ l.box.getX(), l.box.getY() + row, l.box.getWidth(), 13 }, row == 84 ? tonkori::ui::colours::text : tonkori::ui::colours::textDim, l.title);
            }
            scheme (schemeWas);
            check (faint.isEmpty(), "Eledone's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + one (worst) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws
        {
            double longest = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                if (k == 6) open.close();                   // (from here on the last window takes with it what they share)
                Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); w.stage->turnTo (0.2f * (float) k, 0.1f); juce::Thread::sleep (k < 6 ? 15 * k : 40 * (k - 5)); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (longest < 400.0, "Eledone's window: it shuts at once, whatever it is drawing (the longest of eight: " + one (longest) + " ms)");
            // and later, while the fine sea bed is on its way: that is seconds of work
            double late = 0.0; for (int ms : { 250, 500, 900, 1400 }) { Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); const double from = juce::Time::getMillisecondCounterHiRes(); while (juce::Time::getMillisecondCounterHiRes() - from < ms) { w.stage->step (0.033); juce::MessageManager::getInstance()->runDispatchLoopUntil (15); } const double t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); late = juce::jmax (late, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (late < 400.0, "Eledone's window: it shuts at once in its first second and a half too, while the ground is drawn finely (the longest of four: " + one (late) + " ms)");
        }
    }
}
