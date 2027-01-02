// Included by SepiaTests.inc. Group 279, second half: Sepia's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every pose: each place finite, each normal one long; eight arms with suckers, a fin on both sides,
//                     its skin raised in points as it hides
//     the picture     the same to the byte each time; every part of it under the pointer
//     the hands       each part, dragged up a quarter of a knob's travel, moves its control by a quarter in one gesture; a
//                     double click puts it back; the water turns it
//     the skin        its colour cells are the sound: dark where a pitch is turned down, pale where it is let grow, left and
//                     right for themselves; hidden, it has the sand's colour, and can hardly be told from it
//     the weed        a blade for each band of the others, as tall as they are loud there
//     the ink         each hit leaves its shape where it was, that goes in the time asked, and it darts aside
//     the cost        once it has gone a few rounds, more of them draw nothing anew, and playing never draws it anew
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/SepiaPanel.h"
#include "../src/ui/Theme.h"

namespace sepiawindowtest
{
    using namespace sepiatest;
    namespace s3 = tonkori::fx::sepia3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline s3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<s3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.sepia"); std::unique_ptr<juce::AudioProcessorEditor> ed; s3::Stage* stage = nullptr; int at = 0;
        Window() { ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays into it, with others beside it, prepared once: the sound runs on from call to call, and the window's clock with it. */
        void hear (double seconds, const Sound& in, const Sound& others, bool first = false, bool watched = true)
        {
            if (first) { at = 0; auto layout = p->getBusesLayout(); layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); p->setBusesLayout (layout); p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); }
            Sound io (4, 256); juce::MidiBuffer midi; int k = 0;
            for (int s = 0; s + 256 <= (int) (seconds * rate); s += 256, at += 256) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) { io.setSample (c, i, in.getSample (c, (at + i) % in.getNumSamples())); io.setSample (c + 2, i, others.getSample (c, (at + i) % others.getNumSamples())); } p->processBlock (io, midi); if (watched && ++k % 8 == 0) stage->step (2048.0 / rate); }
        }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad; int suckers = 0; float raised = 0.0f, flat = 0.0f, up = 0.0f, low = 0.0f;
            for (int k = 0; k < 12; ++k)
            {
                s3::Pose p; p.show = (float) (k % 5) * 0.5f - 1.0f; p.round = (float) k / 12.0f; p.shut = k == 7 ? 1.0f : 0.0f; p.gazeX = k % 3 - 1.0f; const juce::String who = "pose " + juce::String (k) + ": "; s3::Face face; const auto m = s3::build (p, face, 1.0f); int odd = 0, bent = 0;
                for (auto& v : m.v) { if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z))) ++odd; if (std::abs (s3::length (v.n) - 1.0f) > 0.001f) ++bent; }
                std::set<int> partsThere, armsWith, sides; for (auto& t : m.t) { partsThere.insert (t.part); if (t.mat == (int) s3::Mat::sucker) { armsWith.insert (t.index); suckers += k == 0; } if (t.mat == (int) s3::Mat::fin) sides.insert (t.index); }
                float point = 0.0f; for (auto& t : m.t) if (t.mat == (int) s3::Mat::point && t.part == (int) s3::Part::mantle) point = std::max (point, m.v[t.a].p.y); if (k == 0) { raised = point; low = face.tips[0].y; } if (k == 4) { flat = point; up = face.tips[0].y; }
                if (armsWith.size() != 8) bad.add (who + "suckers on " + juce::String ((int) armsWith.size()) + " arms"); if (sides.size() != 2) bad.add (who + "a fin on " + juce::String ((int) sides.size()) + " sides"); if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long"); if (partsThere.size() != 6) bad.add (who + juce::String ((int) partsThere.size()) + " parts");
            }
            check (bad.isEmpty() && suckers > 5000 && raised > flat + 0.04f && up > low + 0.5f, "Sepia's animal: the model is sound in 12 poses: every place finite, every normal one long, suckers on all eight arms, a fin on both sides; hiding, its skin stands in points, and showing itself it raises its upper arms" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");
        using P = s3::Part;
        Window open;                                        // (kept open: what all windows share is made once)

        // ===== the picture
        {
            Window w; if (w.stage == nullptr) { check (false, "Sepia's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes(); const bool there = w.stage->waitForPicture (60000); const double took = juce::Time::getMillisecondCounterHiRes() - t0; juce::StringArray small;
            for (auto [part, n] : { std::pair<P, int> { P::mantle, 20000 }, { P::fins, 5000 }, { P::eyes, 5000 }, { P::head, 8000 }, { P::arms, 8000 }, { P::funnel, 150 } }) if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot(); Window again; again.stage->waitForPicture (60000); const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Sepia's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one" + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            std::atomic<bool> go { false }; s3::Renderer r; r.skin = s3::sharedByAll<s3::Skin> (go); s3::View v; v.yaw = -0.8f; v.pitch = 0.36f; v.zoom = 5.15f; v.target = { 0.45f, -0.12f, 0.0f }; s3::Painting a, b; a.size (640, 380); b.size (640, 380);
            r.setPose (v, 640, 380, {}, false); r.paint (a, r.extent()); r.setPose (v, 640, 380, {}, false); r.paint (b, r.extent()); int solid = 0, edge = 0; std::array<int, 9> least {}, most {}; least.fill (255); for (size_t i = 0; i < a.argb.size(); ++i) { if (a.part[i] == 0) continue; if (a.argb[i] >> 24 == 255) ++solid; else ++edge; if (a.lit[i][8] > 200) for (size_t k = 0; k < 9; ++k) { least[k] = std::min (least[k], (int) a.lit[i][k]); most[k] = std::max (most[k], (int) a.lit[i][k]); } }
            bool wide = true; for (size_t k : { (size_t) 0, (size_t) 1, (size_t) 2, (size_t) 3, (size_t) 4, (size_t) 6, (size_t) 7 }) wide = wide && most[k] - least[k] > 120; s3::Painting bed, bed2; s3::drawBed (bed, v, 320, 190, {}); s3::drawBed (bed2, v, 320, 190, {});
            check (a.argb == b.argb && a.part == b.part && a.lit == b.lit && bed.argb == bed2.argb && solid > 30000 && edge > 400 && wide, "Sepia's picture: animal and sand are the same to the byte each time, its edges smooth (" + juce::String (solid) + " points covered, " + juce::String (edge) + " in part), and each point of its skin knows its place along the body and across it, its cells, its light and its patterns");
        }

        // ===== a new picture is taken up between two paintings, never during
        {
            Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); w.steps (1); const auto one_ = w.shot(); const int before = w.stage->posesDrawn() + w.stage->watersDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes(); while (w.stage->posesDrawn() + w.stage->watersDrawn() < before + 2 && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (5);
            const bool made = w.stage->posesDrawn() + w.stage->watersDrawn() >= before + 2; const double same = different (one_, w.shot()); w.steps (1); const double then = different (one_, w.shot());
            check (made && same == 0.0 && then > 0.0, "Sepia's window: two paintings of one moment are the same, though a new picture was drawn between them; the next step takes it up");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (60000); const bool wasFine = w.stage->pictureReady(); const int poses = w.stage->posesDrawn(); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->posesDrawn() == poses && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0; const bool rough = ! w.stage->pictureReady(); w.steps (12, 0.033); const bool fineAgain = w.stage->waitForPicture (60000);
            check (wasFine && rough && fineAgain && took < 3000.0, "Sepia's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w; w.stage->waitForPicture (60000); juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::mantle, "show" }, { P::fins, "wave" }, { P::eyes, "quick" }, { P::head, "cell" }, { P::arms, "range" }, { P::funnel, "ink" }, { P::grass, "under" } })
            {
                auto* prm = w.p->apvts.getParameter (id); prm->setValueNotifyingHost (0.5f); w.steps (30); w.stage->waitForPicture (60000); const auto at = w.stage->placeOf (part); if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                Gestures g; prm->addListener (&g); w.stage->mouseDown (mouse (*w.stage, at, at)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -30.0f), at, 1, true)); w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true)); w.stage->mouseUp (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                if (std::abs (prm->getValue() - 0.75f) > 0.004f) wrong.add (juce::String (id) + ": moved by " + juce::String (prm->getValue() - 0.5f, 3) + " for a quarter"); if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g); w.steps (30); w.stage->waitForPicture (60000); const auto now = w.stage->placeOf (part); w.stage->mouseDoubleClick (mouse (*w.stage, now, now, 2)); if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back"); w.steps (30);
            }
            check (wrong.isEmpty(), "Sepia's window: the body is Hide or Show, the fins the wave, the eyes Quickness, the head Cell size, the arms Range, the funnel the ink, the weed how far under the others: each dragged up a quarter of a knob's travel moves by a quarter in one gesture, and a double click puts it back" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            w.steps (60); const juce::Point<float> water (1040.0f, 250.0f); w.stage->waitForPicture (60000); const auto before = w.shot(); w.stage->mouseDown (mouse (*w.stage, water, water)); w.stage->mouseDrag (mouse (*w.stage, water.translated (-120.0f, 20.0f), water, 1, true)); w.stage->mouseUp (mouse (*w.stage, water.translated (-120.0f, 20.0f), water, 1, true));
            const float turned = w.stage->yawNow(); w.steps (12, 0.033); w.stage->waitForPicture (60000); const auto after = w.shot(); w.stage->mouseDoubleClick (mouse (*w.stage, water, water, 2)); w.steps (60, 0.033);
            check (turned < -0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Sepia's window: dragging the water turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the skin
        {
            // others in the low half only: hidden, it holds back what is above; the weed stands low and lies high
            const auto low = noise (4.0, 0.10, 60.0, 500.0, 0.0, 31), all = noise (4.0, 0.10, 40.0, 16000.0, -3.0, 32); Window w; w.stage->waitForPicture (60000); setP (*w.p, "show", -100.0f); setP (*w.p, "range", 30.0f); w.hear (1.6, all, low, true);
            const float tailOpen = w.stage->openAt (0, 0.18f), armsOpen = w.stage->openAt (0, 0.80f), weedLow = w.stage->weedAt (8), weedHigh = w.stage->weedAt (32), away = w.stage->wears().hide; const bool same = std::abs (w.stage->openAt (1, 0.80f) - armsOpen) < 0.03f;
            check (armsOpen > 0.85f && tailOpen < armsOpen - 0.2f && same && weedLow > 0.6f && weedHigh < 0.1f && away > 0.9f, "Sepia's window: hiding behind low sounds, its cells stand open at its arms, where the high pitches are held back (" + juce::String (juce::roundToInt (100.0f * armsOpen)) + " %), and less at its tail (" + juce::String (juce::roundToInt (100.0f * tailOpen)) + " %); the weed is tall at the left (" + juce::String (juce::roundToInt (100.0f * weedLow)) + " %) and bare at the right (" + juce::String (juce::roundToInt (100.0f * weedHigh)) + " %)");
            // left against right: the wave is on one side where it is not on the other
            Window v; v.stage->waitForPicture (60000); setP (*v.p, "wave", 100.0f); setP (*v.p, "way", 2.0f); setP (*v.p, "waveRate", 0.5f); double apart_ = 0.0, moves = 0.0; float was = -1.0f; v.hear (0.3, all, low, true); for (int k = 0; k < 20; ++k) { v.hear (0.1, all, low); apart_ = juce::jmax (apart_, (double) std::abs (v.stage->openAt (0, 0.5f) - v.stage->openAt (1, 0.5f))); if (was >= 0.0f) moves += std::abs (v.stage->openAt (0, 0.5f) - was); was = v.stage->openAt (0, 0.5f); }
            check (apart_ > 0.25 && moves > 0.6, "Sepia's window: the wave passes over its skin as it passes through the sound, one way on its left side and the other way on its right (up to " + juce::String (juce::roundToInt (100.0 * apart_)) + " % apart)");
        }
        {
            // how far its colours are from the sand beside it: shown, as it is, and hidden
            const auto all = noise (4.0, 0.05, 40.0, 16000.0, -3.0, 33); std::vector<double> stands; for (float show : { 100.0f, 0.0f, -100.0f })
            {
                Window w; setP (*w.p, "show", show); w.stage->waitForPicture (60000); w.hear (1.5, all, all, true); w.steps (3); w.stage->waitForPicture (60000); const auto im = w.shot(); double r = 0, g = 0, b = 0, br = 0, bg = 0, bb = 0, r2 = 0; int n = 0, m = 0;
                for (int y = 180; y < 470; y += 2) for (int x = 200; x < 960; x += 2) { const auto q = im.getPixelAt (x, y); const auto part = w.stage->partAt ({ (float) x, (float) y }); if (part == P::mantle || part == P::fins || part == P::head) { r += q.getRed(); g += q.getGreen(); b += q.getBlue(); r2 += std::pow (q.getPerceivedBrightness(), 2.0); ++n; } else if (part == P::none && y > 380) { br += q.getRed(); bg += q.getGreen(); bb += q.getBlue(); ++m; } }
                const double mean = (0.299 * r + 0.587 * g + 0.114 * b) / n / 255.0, spread = std::sqrt (juce::jmax (0.0, r2 / n - mean * mean)) * 255.0; stands.push_back (std::sqrt ((std::pow (r / n - br / m, 2.0) + std::pow (g / n - bg / m, 2.0) + std::pow (b / n - bb / m, 2.0)) / 3.0) + spread);
            }
            check (stands[2] < 0.7 * stands[1] && stands[2] < 0.7 * stands[0], "Sepia's window: hidden, its colours are nearer the sand's, and more even, than when it is as it is or shows itself (" + one (stands[2]) + " of 255 from it; " + one (stands[1]) + " and " + one (stands[0]) + ")");
        }

        // ===== the ink
        {
            const auto hits = drums (4.0, 2000.0, 0.7, 2, 200.0), low = noise (2.0, 0.05, 60.0, 500.0, 0.0, 34); Window w; w.stage->waitForPicture (60000); setP (*w.p, "ink", 90.0f); setP (*w.p, "inkTime", 1000.0f); setP (*w.p, "jet", 100.0f); w.hear (0.15, hits, low, true); const int before = w.stage->ghostsNow(); w.hear (0.2, hits, low); const int after = w.stage->ghostsNow(); float far_ = 0.0f; for (int k = 0; k < 6; ++k) { far_ = juce::jmax (far_, std::abs (w.stage->asideNow())); w.hear (0.04, hits, low); } w.hear (1.2, hits, low); w.steps (10); const int left = w.stage->ghostsNow(); const float back_ = std::abs (w.stage->asideNow());
            check (before == 0 && after == 1 && left == 0 && far_ > 0.35f && back_ < 0.05f, "Sepia's window: a hit leaves its shape in ink where it was, gone in the time asked, while it darts aside (" + juce::String (juce::roundToInt (100.0f * far_)) + " % of the way) and comes back");
            // Reduced motion: it hangs still, and its skin still tells
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced; w.hear (0.4, hits, low); const auto a = w.stage->poseNow(); w.hear (2.2, hits, low); const auto b = w.stage->poseNow(); const float still = w.stage->asideNow(); tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (a.round == b.round && b.shut == 0.0f && still == 0.0f, "Sepia's window: with Motion on Reduced it hangs still");
        }

        // ===== what it costs
        {
            const auto all = noise (4.0, 0.05, 40.0, 16000.0, -3.0, 35); Window w; setP (*w.p, "show", -60.0f); w.stage->waitForPicture (60000); w.hear (1.5, all, all, true); w.steps (6, 0.03); const double turn_ = 1.0 / 0.36;
            auto round = [&] { for (int k = 0; k < 24; ++k) { w.hear (turn_ / 24.0, all, all, false, false); w.stage->step (turn_ / 24.0); w.stage->waitForPicture (60000); } }; for (int k = 0; k < 4; ++k) round();
            const int poses = w.stage->posesDrawn(); for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() - poses <= 6 && w.stage->watersDrawn() <= 2 && poses <= 130, "Sepia's window: a few rounds of its fins draw every pose in them (" + juce::String (poses) + "); six more rounds, played all the while, draw " + juce::String (w.stage->posesDrawn() - poses));
            juce::Image to (juce::Image::ARGB, w.stage->getWidth(), w.stage->getHeight(), true); double best = 1.0e9; for (int k = 0; k < 8 || (k < 60 && best >= 60.0); ++k) { if (k >= 8) juce::Thread::sleep (1000);       /* (the quickest counts: over the limit after eight it is looked at again for a minute, since a build Mac that was busy laid it down in 72.9 ms and the same commit in 28.6, 2 Jan) */ w.hear (0.05, all, all, false, false); w.stage->step (0.05); juce::Graphics g (to); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.stage->paint (g); best = juce::jmin (best, juce::Time::getMillisecondCounterHiRes() - t0); }
            check (best < 60.0, "Sepia's window: laid down with its living skin and the weed in " + one (best) + " ms");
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
            check (faint.isEmpty(), "Sepia's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + one (worst) + " to 1, " + where + "; 4.5 asked)" + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws
        {
            double longest = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                if (k == 6) open.close();                   // (from here on the last window takes with it what they share)
                Window w; w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f); w.stage->turnTo (0.2f * (float) k, 0.1f); juce::Thread::sleep (k < 6 ? 15 * k : 40 * (k - 5)); const double t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            check (longest < 400.0, "Sepia's window: it shuts at once, whatever it is drawing (the longest of eight: " + one (longest) + " ms)");
        }
    }
}
