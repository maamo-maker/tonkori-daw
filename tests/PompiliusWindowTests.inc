// Included by PompiliusTests.inc. Group 280, second half: Pompilius' window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every shape: each place finite, each normal one long; as many chambers as are asked for, each wider
//                     than the last by the shell's own widening; forty-four arms
//     the picture     the same to the byte each time; every part of it under the pointer
//     the hands       each part, dragged a quarter of a knob's travel, moves its control by a quarter in one gesture (the shell and
//                     the hood by being pulled down); a double click puts it back; the water turns it
//     the room        each chamber is as bright as it sounds and as full as it is; the shell has the room's chambers and its ratio;
//                     it sinks as it goes down, is crushed when it gives way, and lights up again from its middle
//     the cost        once it has gone a few rounds, more of them draw nothing anew, and playing never draws it anew
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/PompiliusPanel.h"
#include "../src/ui/Theme.h"

namespace pompiliuswindowtest
{
    using namespace pompiliustest;
    namespace n3 = tonkori::fx::pompilius3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline n3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<n3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.pompilius"); std::unique_ptr<juce::AudioProcessorEditor> ed; n3::Stage* stage = nullptr; int at = 0;
        Window() { ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays into it, prepared once: the sound runs on from call to call, and the window's clock with it. */
        void hear (double seconds, const Sound& in, bool first = false, bool watched = true)
        {
            if (first) { at = 0; p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); }
            Sound io (2, 256); juce::MidiBuffer midi; int k = 0; for (int s = 0; s + 256 <= (int) (seconds * rate); s += 256, at += 256) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) io.setSample (c, i, in.getSample (c, (at + i) % in.getNumSamples())); p->processBlock (io, midi); if (watched && ++k % 8 == 0) stage->step (2048.0 / rate); }
        }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad; float widest = 0.0f; for (int k = 0; k < 12; ++k)
            {
                n3::Pose p; p.ratio = 1.24f + 0.19f * (float) (k % 4) / 3.0f; p.rooms = 1 + (k * 7) % 32; p.shut = (float) (k % 3) * 0.5f; p.round = (float) k / 12.0f; const juce::String who = "shape " + juce::String (k) + ": "; n3::Face face; const auto m = n3::build (p, face, 1.0f); int odd = 0, bent = 0;
                for (auto& v : m.v) { if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z))) ++odd; if (std::abs (n3::length (v.n) - 1.0f) > 0.001f) ++bent; }
                std::set<int> partsThere, chambers, arms_; for (auto& t : m.t) { partsThere.insert (t.part); if (t.mat == (int) n3::Mat::nacre) chambers.insert (t.index); if (t.mat == (int) n3::Mat::arm) arms_.insert (t.index); }
                // the shell widens as asked: a quarter of a turn farther in, its edge is nearer the middle by the ratio
                const float r = n3::length (n3::whorl (1.0f, 0.0f, 1.0f, p.ratio)) / n3::length (n3::whorl (1.0f + 0.5f * n3::pi, 0.0f, 1.0f, p.ratio)); widest = std::max (widest, std::abs (r / p.ratio - 1.0f));
                if ((int) chambers.size() != p.rooms) bad.add (who + juce::String ((int) chambers.size()) + " chambers for " + juce::String (p.rooms)); if (arms_.size() != 44) bad.add (who + juce::String ((int) arms_.size()) + " arms"); if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long"); if (partsThere.size() != 7) bad.add (who + juce::String ((int) partsThere.size()) + " parts");
            }
            check (bad.isEmpty() && widest < 0.0001f, "Pompilius's animal: the model is sound in 12 shapes: every place finite, every normal one long, as many chambers as asked, forty-four arms, and a shell that widens by the ratio with each quarter turn" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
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
            Window w; if (w.stage == nullptr) { check (false, "Pompilius's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes(); const bool there = w.stage->waitForPicture (60000); const double took = juce::Time::getMillisecondCounterHiRes() - t0; juce::StringArray small;
            for (auto [part, n] : { std::pair<P, int> { P::shell, 20000 }, { P::chambers, 14000 }, { P::tube, 500 }, { P::hood, 7000 }, { P::eye, 4000 }, { P::arms, 6000 }, { P::funnel, 60 } }) if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot(); Window again; again.stage->waitForPicture (60000); const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Pompilius's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one" + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            std::atomic<bool> go { false }; n3::Renderer r; r.skin = n3::sharedByAll<n3::Skin> (go); n3::View v; v.yaw = -0.24f; v.pitch = 0.09f; v.zoom = 4.6f; v.target = { 0.28f, -0.24f, 0.0f }; n3::Painting a, b; a.size (640, 380); b.size (640, 380);
            r.setPose (v, 640, 380, {}, false); r.paint (a, r.extent()); r.setPose (v, 640, 380, {}, false); r.paint (b, r.extent()); int solid = 0, edge = 0; std::set<int> rooms; for (size_t i = 0; i < a.argb.size(); ++i) { if (a.part[i] == 0) continue; if (a.argb[i] >> 24 == 255) ++solid; else ++edge; if (a.lit[i][4] == 255) rooms.insert (juce::roundToInt (a.lit[i][0] / 255.0f * 33.0f)); } int seen = 0; for (int k = 1; k <= 24; ++k) seen += rooms.count (k) != 0;
            check (a.argb == b.argb && a.part == b.part && a.lit == b.lit && solid > 25000 && edge > 400 && seen >= 21, "Pompilius's picture: the same to the byte each time, its edges smooth (" + juce::String (solid) + " points covered, " + juce::String (edge) + " in part), and " + juce::String (seen) + " of its 24 chambers can be told apart");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (60000); const bool wasFine = w.stage->pictureReady(); const int poses = w.stage->posesDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->posesDrawn() == poses && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; const bool rough = ! w.stage->pictureReady(); w.steps (12, 0.033); const bool fineAgain = w.stage->waitForPicture (60000);
            check (wasFine && rough && fineAgain && took < 3000.0, "Pompilius's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w; w.stage->waitForPicture (60000); juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::shell, "depth" }, { P::chambers, "liquid" }, { P::tube, "tube" }, { P::hood, "hood" }, { P::eye, "tilt" }, { P::arms, "room" }, { P::funnel, "crush" } })
            {
                auto* prm = w.p->apvts.getParameter (id); if (part != P::hood) prm->setValueNotifyingHost (0.5f); else prm->setValueNotifyingHost (0.25f); const float was = prm->getValue(); w.steps (30); w.stage->waitForPicture (60000); const auto at = w.stage->placeOf (part); if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                const float way = part == P::shell || part == P::hood ? 1.0f : -1.0f;           // (these two are pulled down)
                Gestures g; prm->addListener (&g); w.stage->mouseDown (mouse (*w.stage, at, at)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, way * 30.0f), at, 1, true)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, way * 55.0f), at, 1, true)); w.stage->mouseUp (mouse (*w.stage, at.translated (0, way * 55.0f), at, 1, true));
                if (std::abs (prm->getValue() - was - 0.25f) > 0.004f) wrong.add (juce::String (id) + ": moved by " + juce::String (prm->getValue() - was, 3) + " for a quarter"); if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g); w.steps (30); w.stage->waitForPicture (60000); const auto now = w.stage->placeOf (part); w.stage->mouseDoubleClick (mouse (*w.stage, now, now, 2)); if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back"); w.steps (30);
            }
            check (wrong.isEmpty(), "Pompilius's window: the shell is how deep it is and is pulled down to go deeper, the hood is drawn down over it, the chambers are its liquid, the tube how fast that moves, the eye which chambers are heard, the arms the room, the funnel how fast it gives way: each a quarter of a knob's travel for a quarter, in one gesture, and a double click puts it back" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            w.steps (60); const juce::Point<float> water (960.0f, 330.0f); w.stage->waitForPicture (60000); const auto before = w.shot(); w.stage->mouseDown (mouse (*w.stage, water, water)); w.stage->mouseDrag (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true)); w.stage->mouseUp (mouse (*w.stage, water.translated (120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow(); w.steps (12, 0.033); w.stage->waitForPicture (60000); const auto after = w.shot(); w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2)); w.steps (60, 0.033);
            check (turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Pompilius's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the room in the picture
        {
            const auto all = noise (4.0, 0.2, 40.0, 16000.0, -3.0, 61); Window w; w.stage->waitForPicture (60000); setP (*w.p, "tilt", 100.0f); w.hear (1.5, all, true); const float large = w.stage->lightIn (22), little = w.stage->lightIn (2); setP (*w.p, "tilt", -100.0f); w.hear (1.0, all); const float little2 = w.stage->lightIn (2), large2 = w.stage->lightIn (22);
            setP (*w.p, "tilt", 0.0f); setP (*w.p, "tube", 0.2f); setP (*w.p, "liquid", 50.0f); w.hear (0.8, all); const float outer = w.stage->liquidIn (22), inner = w.stage->liquidIn (3);
            check (large > little + 0.25f && little2 > large2 + 0.25f && outer > 0.98f && inner < 0.02f, "Pompilius's window: each chamber is as bright as it sounds (turned to Large, a large one " + juce::String (juce::roundToInt (100.0f * large)) + " % and a small one " + juce::String (juce::roundToInt (100.0f * little)) + "; to Small, " + juce::String (juce::roundToInt (100.0f * large2)) + " and " + juce::String (juce::roundToInt (100.0f * little2)) + "), and the liquid stands in the outer ones");
            setP (*w.p, "ratio", 1.43f); setP (*w.p, "chambers", 32.0f); w.steps (4); const int most = w.stage->poseNow().rooms; setP (*w.p, "chambers", 7.0f); w.steps (4); const int few = w.stage->poseNow().rooms; check (few == 7 && most == 24 && std::abs (w.stage->poseNow().ratio - 1.43f) < 0.001f, "Pompilius's window: the shell has the room's own chambers and its ratio: 7 for 7, and " + juce::String (most) + " for 32 where the rest would be longer than two seconds");
        }
        {
            const auto hits = drums (4.0, 250.0, 0.5); Window w; w.stage->waitForPicture (60000); setP (*w.p, "crush", 0.4f); setP (*w.p, "grow", 1.0f); w.hear (0.5, hits, true); const float up = w.stage->sinksNow(); setP (*w.p, "depth", 700.0f); w.hear (1.2, hits); const float down = w.stage->sinksNow(); setP (*w.p, "now", 1.0f); w.hear (0.43, hits); w.hear (0.30, hits); const float first = w.stage->standsNow (1), last = w.stage->standsNow (22); w.hear (1.2, hits); const float again = w.stage->standsNow (22);
            check (down > up + 20.0f && first > 0.3f && last < 0.05f && again > 0.98f, "Pompilius's window: it sinks as it goes down (" + one (down - up) + " points), and when it has given way its chambers light up again from the middle (after 0.3 s the second stands to " + juce::String (juce::roundToInt (100.0f * first)) + " %, the outermost not at all)");
            setP (*w.p, "hood", 100.0f); w.hear (0.6, hits); const float shut = w.stage->poseNow().shut; tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced; w.hear (0.4, hits); const auto a = w.stage->poseNow(); w.hear (0.6, hits); const auto b = w.stage->poseNow(); tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (shut > 0.5f && a.round == b.round, "Pompilius's window: its hood comes down over it while the sound goes on (" + juce::String (juce::roundToInt (100.0f * shut)) + " %); with Motion on Reduced it hangs still");
        }

        // ===== what it costs
        {
            const auto all = noise (4.0, 0.1, 40.0, 16000.0, -3.0, 62); Window w; w.stage->waitForPicture (60000); w.hear (1.5, all, true); w.steps (6, 0.03);
            auto round = [&] { for (int k = 0; k < 24; ++k) { w.hear (3.0 / 24.0, all, false, false); w.stage->step (3.0 / 24.0); w.stage->waitForPicture (60000); } }; for (int k = 0; k < 4; ++k) round();
            const int poses = w.stage->posesDrawn(); for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() - poses <= 4 && w.stage->watersDrawn() <= 2 && poses <= 90, "Pompilius's window: a few rounds of its arms draw every pose in them (" + juce::String (poses) + "); six more rounds, played all the while, draw " + juce::String (w.stage->posesDrawn() - poses));
            juce::Image to (juce::Image::ARGB, w.stage->getWidth(), w.stage->getHeight(), true); double best = 1.0e9; for (int k = 0; k < 8; ++k) { w.hear (0.05, all, false, false); w.stage->step (0.05); juce::Graphics g (to); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (best < 60.0, "Pompilius's window: laid down with the light in its chambers in " + one (best) + " ms");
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
            check (faint.isEmpty(), "Pompilius's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + one (worst) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws
        {
            double longest = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                if (k == 6) open.close();                   // (from here on the last window takes with it what they share)
                Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); w.stage->turnTo (0.2f * (float) k, 0.1f); juce::Thread::sleep (k < 6 ? 15 * k : 40 * (k - 5)); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (longest < 400.0, "Pompilius's window: it shuts at once, whatever it is drawing (the longest of eight: " + one (longest) + " ms)");
        }
    }
}
