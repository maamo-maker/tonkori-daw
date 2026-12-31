// Included by MilnesiumTests.inc. Group 275, second half: Milnesium's window is the animal, in three dimensions.
//
//   What is held:
//     the model       sound in every pose: each place finite, each normal one long, nothing under the moss, left like right,
//                     eight legs with four claws each; dried, it is nearly 40 % shorter, as the animal is
//     the picture     the same to the byte each time; every part of it under the pointer; its eyes open awake, shut asleep
//     the hands       each part, dragged up a quarter of a knob's travel, moves its control by a quarter in one gesture; a
//                     double click puts it back; the drop wakes it and the sun dries it, by a click or carried over it
//     the sound       it dries and wakes with the sound, walks at the pace of time and asleep in step with what is heard; a
//                     hit of the radiation is a spark on it
//     the cost        once it has walked one round, more rounds draw nothing anew, and the moss is drawn once
//     the words       every title, name and value can be read over the picture, in all the colour schemes
//     closing         the window shuts at once, whatever it is drawing

#include "../src/fx/MilnesiumPanel.h"
#include "../src/ui/Theme.h"
#include <map>

namespace milnesiumwindowtest
{
    using namespace milnesiumtest;
    namespace m3 = tonkori::fx::milnesium3d;
    using squillawindowtest::mouse; using squillawindowtest::different; using squillawindowtest::Gestures;

    inline m3::Stage* stageIn (juce::Component& c)
    {
        if (auto* s = dynamic_cast<m3::Stage*> (&c)) return s;
        for (auto* k : c.getChildren()) if (auto* s = stageIn (*k)) return s;
        return nullptr;
    }
    struct Window
    {
        std::unique_ptr<fx::Processor> p = fx::create ("fx.milnesium");
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        m3::Stage* stage = nullptr;
        Window() { ed.reset (p->createEditorAndMakeActive()); stage = ed != nullptr ? stageIn (*ed) : nullptr; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        juce::Image shot() { return stage->createComponentSnapshot (stage->getLocalBounds(), true, 1.0f); }
        void steps (int n, double each = 0.05) { for (int k = 0; k < n; ++k) stage->step (each); }
        /** Plays into it, prepared once: the sound runs on from call to call. */
        void hear (const juce::AudioBuffer<double>& in, bool first = false)
        {
            if (first) { p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (48000.0, 256); p->prepareToPlay (48000.0, 256); }
            juce::AudioBuffer<double> io (2, 256); juce::MidiBuffer midi;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, 256); p->processBlock (io, midi); }
        }
    };

    inline void tests()
    {
        // ===== the model
        {
            juce::StringArray bad;
            float longAwake = 0.0f, longDry = 0.0f; int claws = 0;
            for (int k = 0; k < 14; ++k)
            {
                m3::Pose p; const juce::String who = "pose " + juce::String (k) + ": ";
                if (k == 1) { p.dry = 1.0f; p.legsOut = 0.0f; p.shut = 1.0f; }
                if (k >= 2) { p.stride = 1.0f; p.round = (float) (k - 2) / 12.0f; p.dry = k % 3 == 0 ? 0.42f : 0.0f; p.headYaw = -0.3f; }
                m3::Face face;
                std::vector<m3::Organ> inside;
                const auto m = m3::build (p, face, 1.0f, &inside);
                int odd = 0, bent = 0; float low = 9.0f, left = 0.0f, right = 0.0f, back = 9.0f, front = -9.0f;
                for (auto& v : m.v)
                {
                    if (! (std::isfinite (v.p.x) && std::isfinite (v.p.y) && std::isfinite (v.p.z) && std::isfinite (v.ao))) ++odd;
                    if (std::abs (m3::length (v.n) - 1.0f) > 0.001f) ++bent;
                    low = std::min (low, v.p.y); left = std::min (left, v.p.z); right = std::max (right, v.p.z);
                }
                std::set<int> partsThere; std::map<int, int> clawsOf;
                for (auto& t : m.t)
                {
                    partsThere.insert ((int) t.part);
                    if (t.mat == m3::Mat::claw) ++clawsOf[t.index];
                    if (t.part != m3::Part::feet && t.part != m3::Part::legs && t.part != m3::Part::snout) for (auto q : { t.a, t.b, t.c }) { back = std::min (back, m.v[q].p.x); front = std::max (front, m.v[q].p.x); }
                }
                if (k == 0) { longAwake = front - back; claws = (int) clawsOf.size(); for (auto& c : clawsOf) if (c.second != clawsOf[0] || c.second < 400) bad.add (who + "leg " + juce::String (c.first) + " has other claws"); }
                if (k == 1) longDry = front - back;
                if (odd + bent > 0) bad.add (who + juce::String (odd) + " places not finite, " + juce::String (bent) + " normals not one long");
                if (low < -0.08f) bad.add (who + "something is under the moss (" + juce::String (low, 3) + ")");
                if (k == 0 && std::abs (left + right) > 0.001f) bad.add (who + "left and right differ");
                if (partsThere.size() != (k == 1 ? 5u : 6u)) bad.add (who + juce::String ((int) partsThere.size()) + " parts");       // (a tun shows no claws)
            }
            const float shrunk = 100.0f * (1.0f - longDry / longAwake);
            if (claws != 8) bad.add (juce::String (claws) + " legs with claws");
            check (bad.isEmpty() && shrunk > 33.0f && shrunk < 41.0f, "Milnesium's animal: the model is sound in 14 poses: every place finite, every normal one long, left like right, eight legs with four claws each, none of it under the moss; dried it is "
                       + juce::String (juce::roundToInt (shrunk)) + " % shorter (the animal: nearly 40)" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        tonkori::ui::LookAndFeel laf;
        juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        struct Back { ~Back() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); } } back;
        const auto schemeWas = [] { juce::String n; for (auto& p : tonkori::ui::palettes()) if (p.bg == tonkori::ui::colours::bg.getARGB()) n = p.name; return n.isEmpty() ? juce::String ("Ink") : n; }();
        auto scheme = [&] (const juce::String& name) { if (auto* p = tonkori::ui::findPalette (name)) tonkori::ui::applyPalette (*p); laf.refreshColours(); };
        scheme ("Ink");
        using P = m3::Part;

        // (the pictures here are made with a small skin and two passes of the moss: what is tested is the same)
        struct Small { float d = m3::Kept::detail().exchange (0.15f); int n = m3::Kept::passes().exchange (2); ~Small() { m3::Kept::detail() = d; m3::Kept::passes() = n; } } small_;
        auto keptOpen = m3::Kept::get();

        // ===== the picture
        {
            Window w;
            if (w.stage == nullptr) { check (false, "Milnesium's window: it opens with the animal in it"); return; }
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const bool there = w.stage->waitForPicture (30000);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::StringArray small;
            for (auto [part, n] : { std::pair<P, int> { P::body, 9000 }, { P::head, 15000 }, { P::eyes, 1200 }, { P::snout, 500 }, { P::legs, 4000 }, { P::feet, 250 } })
                if (w.stage->pixelsOf (part) < n || w.stage->placeOf (part).x < 0) small.add ("part " + juce::String ((int) part) + ": " + juce::String (w.stage->pixelsOf (part)));
            const auto home = w.shot();
            Window again; again.stage->waitForPicture (30000);
            const double twin = different (home, again.shot());
            check (there && small.isEmpty() && twin == 0.0, "Milnesium's window: it opens on the animal, every part of it in the picture and under the pointer (drawn in " + juce::String (juce::roundToInt (took)) + " ms), and two windows draw the same one"
                       + (small.isEmpty() ? juce::String() : " (not: " + small.joinIntoString ("; ") + ")"));

            m3::Renderer r; m3::View v; v.yaw = -0.95f; v.pitch = 0.27f; v.zoom = 3.6f; v.target = { -0.35f, 1.24f, 0.0f };
            r.setView (v, 640, 380);
            m3::Picture a, b; a.size (640, 380); b.size (640, 380);
            r.setPose ({}); r.draw (a, r.extent(), {}); r.setPose ({}); r.draw (b, r.extent(), {});
            int solid = 0, edge = 0; for (size_t i = 0; i < a.argb.size(); ++i) { if (a.part[i] == 0) continue; const auto cover = a.argb[i] >> 24; if (cover == 255) ++solid; else ++edge; }
            check (a.argb == b.argb && a.part == b.part && a.glow == b.glow && solid > 15000 && edge > 250, "Milnesium's picture: the same to the byte each time, and its edges are smooth (" + juce::String (edge) + " points partly covered beside " + juce::String (solid) + " covered)");
        }

        // ===== quick first, then fine
        {
            Window w; w.stage->waitForPicture (30000);
            const bool wasFine = w.stage->pictureReady();
            const int grounds = w.stage->groundsDrawn();
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            w.stage->turnTo (0.3f, 0.05f);
            while (w.stage->groundsDrawn() == grounds && juce::Time::getMillisecondCounterHiRes() - t0 < 20000.0) juce::Thread::sleep (2);
            const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            const bool rough = ! w.stage->pictureReady();
            w.steps (12, 0.033);                              // the hand rests
            const bool fineAgain = w.stage->waitForPicture (30000);
            check (wasFine && rough && fineAgain && took < 2500.0, "Milnesium's window: turned, it follows the hand with a quick picture (" + juce::String (juce::roundToInt (took)) + " ms), and draws the fine one when the hand rests");
        }

        // ===== the hands
        {
            Window w;
            w.stage->waitForPicture (30000);
            juce::StringArray wrong;
            for (auto [part, id] : { std::pair<P, const char*> { P::body, "water" }, { P::head, "present" }, { P::snout, "partials" }, { P::legs, "pace" }, { P::feet, "ground" } })
            {
                auto* prm = w.p->apvts.getParameter (id);
                prm->setValueNotifyingHost (0.5f);
                w.stage->waitForPicture (30000);
                const auto at = w.stage->placeOf (part);
                if (at.x < 0) { wrong.add (juce::String (id) + ": the part is not there"); continue; }
                Gestures g; prm->addListener (&g);
                w.stage->mouseDown (mouse (*w.stage, at, at));
                w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -30.0f), at, 1, true));
                w.stage->mouseDrag (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                w.stage->mouseUp (mouse (*w.stage, at.translated (0, -55.0f), at, 1, true));
                if (std::abs (prm->getValue() - 0.75f) > 0.004f) wrong.add (juce::String (id) + ": moved by " + juce::String (prm->getValue() - 0.5f, 3) + " for a quarter");
                if (g.begun != 1 || g.ended != 1) wrong.add (juce::String (id) + ": " + juce::String (g.begun) + " gestures begun, " + juce::String (g.ended) + " ended");
                prm->removeListener (&g);
                const auto now = w.stage->placeOf (part);
                w.stage->mouseDoubleClick (mouse (*w.stage, now, now, 2));
                if (std::abs (prm->getValue() - prm->getDefaultValue()) > 0.0001f) wrong.add (juce::String (id) + ": a double click does not put it back");
            }
            check (wrong.isEmpty(), "Milnesium's window: the body is Water, the head Present, the mouth the partials, the legs the pace, the claws the ground: each dragged up a quarter of a knob's travel moves by a quarter in one gesture, and a double click puts it back"
                                        + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            // the drop and the sun
            juce::StringArray tools;
            auto* water = w.p->apvts.getParameter ("water");
            auto press = [&] (P tool, juce::Point<float> to)
            {
                Gestures g; water->addListener (&g);
                const auto at = w.stage->placeOf (tool);
                w.stage->mouseDown (mouse (*w.stage, at, at));
                if (to != at) for (int k = 1; k <= 10; ++k) w.stage->mouseDrag (mouse (*w.stage, at + (to - at) * (0.1f * (float) k), at, 1, true));
                w.stage->mouseUp (mouse (*w.stage, to, at, 1, to != at));
                water->removeListener (&g);
                return g.begun == g.ended ? g.begun : -1;
            };
            const auto drop = w.stage->placeOf (m3::Stage::dropPart), sun = w.stage->placeOf (m3::Stage::sunPart), animal = w.stage->placeOf (P::body);
            auto is = [&] (float percent) { return std::abs (water->convertFrom0to1 (water->getValue()) - percent) < 0.01f; };
            if (press (m3::Stage::sunPart, sun) != 1 || ! is (5.0f)) tools.add ("a click on the sun");
            if (press (m3::Stage::dropPart, drop) != 1 || ! is (100.0f)) tools.add ("a click on the drop");
            if (press (m3::Stage::sunPart, animal) != 1 || ! is (5.0f)) tools.add ("the sun held over it");
            if (press (m3::Stage::dropPart, drop.translated (40.0f, -60.0f)) != 0 || ! is (5.0f)) tools.add ("the drop carried elsewhere should do nothing");
            if (press (m3::Stage::dropPart, animal) != 1 || ! is (100.0f)) tools.add ("the drop poured on it");
            check (tools.isEmpty() && w.stage->placeOf (m3::Stage::dropPart) == drop, "Milnesium's window: the sun dries it and the drop wakes it, by a click or carried over it, each in one gesture; let go elsewhere they do nothing, and they go back to their places"
                                                                                         + (tools.isEmpty() ? juce::String() : " (not: " + tools.joinIntoString ("; ") + ")"));

            // the moss turns it
            const juce::Point<float> moss (700.0f, 420.0f);
            w.stage->waitForPicture (30000);
            const auto before = w.shot();
            w.stage->mouseDown (mouse (*w.stage, moss, moss));
            w.stage->mouseDrag (mouse (*w.stage, moss.translated (120.0f, 20.0f), moss, 1, true));
            w.stage->mouseUp (mouse (*w.stage, moss.translated (120.0f, 20.0f), moss, 1, true));
            const float turned = w.stage->yawNow();
            w.steps (12, 0.033); w.stage->waitForPicture (30000);
            const auto after = w.shot();
            w.stage->mouseDoubleClick (mouse (*w.stage, moss, moss, 2));
            w.steps (60, 0.033); w.stage->waitForPicture (30000);
            check (turned > 0.9f && different (before, after) > 0.05 && w.stage->yawNow() == 0.0f, "Milnesium's window: dragging the moss turns the animal (" + juce::String (juce::radiansToDegrees (turned), 1) + " degrees for 120 points), and a double click on it turns it back");
        }

        // ===== the sound in the picture
        {
            Window w;
            setP (*w.p, "dry", 100.0f); setP (*w.p, "revive", 100.0f); setP (*w.p, "wake", 2.0f);
            auto dark = [] (const juce::Image& im) { int n = 0; for (int y = 200; y < 440; ++y) for (int x = 200; x < 560; ++x) if (im.getPixelAt (x, y).getPerceivedBrightness() < 0.13f) ++n; return n; };
            w.hear (notes (0.5), true); w.steps (4);
            const float going = w.stage->poseNow().stride;
            w.steps (40); w.stage->waitForPicture (30000);
            const int openEyes = dark (w.shot());
            setP (*w.p, "water", 5.0f); w.hear (notes (0.6)); w.steps (60); w.stage->waitForPicture (30000);
            const auto asleep = w.stage->poseNow(); const float puddle = w.stage->waterNow();
            const int shutEyes = w.stage->pixelsOf (P::eyes);
            setP (*w.p, "water", 100.0f); w.hear (notes (0.6)); w.steps (60);
            const auto awake = w.stage->poseNow(); const float full = w.stage->waterNow();
            check (going > 0.4f && openEyes > 800 && asleep.dry > 0.99f && asleep.shut > 0.99f && asleep.legsOut < 0.01f && puddle < 0.06f && shutEyes == 0 && awake.dry < 0.01f && awake.legsOut > 0.99f && full > 0.99f,
                   "Milnesium's window: it ambles while there is something to hear; when time stops it has drawn in its legs, shut its eyes and lies by a puddle; awake again it is as it was");

            // its water out and nothing heard yet: it is awake and heavy-eyed by its puddle, and falls asleep with the first sound
            {
                Window q; juce::AudioBuffer<double> silence (2, 9600); silence.clear();
                setP (*q.p, "dry", 100.0f); setP (*q.p, "water", 5.0f);
                q.steps (30); const auto before = q.stage->poseNow(); const float by = q.stage->waterNow();           // (no sound card running at all)
                q.hear (silence, true); q.steps (30); const auto waiting = q.stage->poseNow();
                q.hear (notes (0.6)); q.steps (60); const auto after = q.stage->poseNow();
                check (before.shut > 0.3f && by < 0.06f && waiting.shut > 0.3f && waiting.legsOut > 0.99f && after.shut > 0.99f && after.dry > 0.99f,
                       "Milnesium's window: with its water out and nothing playing it waits, heavy-eyed, by its puddle, and falls asleep with the first sound");
            }

            // walking in its sleep, its feet are where the sound's are
            setP (*w.p, "steps", 1.0f); setP (*w.p, "pace", 3.0f); setP (*w.p, "water", 5.0f);
            w.hear (notes (1.5)); w.steps (60);
            double worst = 0.0; bool walking = true;
            for (int k = 0; k < 20; ++k)
            {
                w.hear (notes (0.137)); w.stage->step (0.033);
                const auto s = state (*w.p); const auto pose = w.stage->poseNow();
                double d = std::abs (s.round - (double) pose.round); d = juce::jmin (d, 1.0 - d);
                worst = juce::jmax (worst, d); walking = walking && s.walk > 0.0 && pose.shut > 0.9f && pose.stride > 0.9f && pose.legsOut > 0.9f;
            }
            bool order = true;
            for (int side = 0; side < 2; ++side) for (int pair = 0; pair < 4; ++pair) order = order && std::abs ((double) m3::landsAt (side, pair) - mn::landsAt (side, pair)) < 1.0e-6;
            check (walking && worst < 1.0e-5 && order, "Milnesium's window: walking in its sleep, eyes shut, each foot falls when the sound's does");

            // a hit of the radiation is a spark on it, and is gone in a moment
            w.hear (notes (0.1), true); setP (*w.p, "water", 100.0f); setP (*w.p, "radiation", 100.0f); setP (*w.p, "shield", 0.0f);
            w.hear (notes (0.1)); w.steps (30); w.stage->waitForPicture (30000);
            int seen = 0;
            for (int k = 0; k < 20; ++k) { w.hear (notes (0.1)); w.stage->step (0.033); seen = juce::jmax (seen, w.stage->sparksNow()); }
            setP (*w.p, "radiation", 0.0f); w.hear (notes (0.3)); w.steps (12);
            check (seen >= 1 && w.stage->sparksNow() == 0, "Milnesium's window: radiation throws sparks on its skin (" + juce::String (seen) + " at once), gone in a third of a second");

            // Reduced motion: it stands
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::reduced;
            w.hear (notes (0.2)); w.steps (6);
            const float still = w.stage->poseNow().stride;
            const auto a = w.stage->poseNow(); w.hear (notes (0.2)); w.steps (20); const auto b = w.stage->poseNow();
            tonkori::ui::motion::mode() = tonkori::ui::motion::Mode::smooth;
            check (still == 0.0f && a.headYaw == b.headYaw && a.breath == b.breath && a.shut == b.shut, "Milnesium's window: with Motion on Reduced it stands still and shows only how it is");
        }

        // ===== what it costs
        {
            Window w;
            setP (*w.p, "dry", 50.0f); setP (*w.p, "steps", 1.0f); setP (*w.p, "pace", 6.0f); setP (*w.p, "water", 5.0f);
            w.hear (notes (1.0), true); w.steps (80); w.stage->waitForPicture (30000);
            auto round = [&] { for (int k = 0; k < 40; ++k) { w.hear (notes (0.0325)); w.stage->step (0.033); w.stage->waitForPicture (30000); } };
            round();
            for (int k = 0; k < 3; ++k) round();
            const int poses = w.stage->posesDrawn();
            for (int k = 0; k < 6; ++k) round();
            check (w.stage->posesDrawn() == poses && w.stage->groundsDrawn() == 1 && poses <= 70, "Milnesium's window: a few rounds of its walk draw every pose in them (" + juce::String (poses) + "); six more rounds draw none, and the moss is drawn once");
        }

        // ===== the words over the picture, in every scheme
        {
            juce::StringArray faint; double worst = 99.0; juce::String where;
            for (auto& pal : tonkori::ui::palettes())
            {
                scheme (pal.name);
                Window w;
                w.stage->waitForPicture (30000);
                const auto im = w.shot();
                auto look = [&] (juce::Rectangle<int> r, juce::Colour ink, const juce::String& what)
                {
                    std::vector<double> c;
                    for (int y = r.getY(); y < r.getBottom(); y += 2) for (int x = r.getX(); x < r.getRight(); x += 3) if (im.getBounds().contains (x, y)) c.push_back (tonkori::ui::contrastRatio (ink, im.getPixelAt (x, y)));
                    std::nth_element (c.begin(), c.begin() + (int) c.size() / 2, c.end());
                    const double k = c[c.size() / 2];
                    if (k < worst) { worst = k; where = juce::String (pal.name) + ", " + what; }
                    if (k < 4.5) faint.add (juce::String (pal.name) + " " + what + " " + juce::String (k, 1));
                };
                for (auto& l : w.stage->links)
                    for (int row : { 0, 15, 84 }) look ({ l.box.getX(), l.box.getY() + row, l.box.getWidth(), 13 }, row == 84 ? tonkori::ui::colours::text : tonkori::ui::colours::textDim, l.title);
                const auto d = w.stage->dropHome().toInt(), s = w.stage->sunHome().toInt();
                const auto ink = tonkori::ui::colours::lightTheme ? tonkori::ui::colours::text : juce::Colours::white;
                look (juce::Rectangle<int> (70, 12).withCentre ({ d.x, d.y + 38 }), ink, "the drop's words"); look (juce::Rectangle<int> (70, 12).withCentre ({ s.x, s.y + 38 }), ink, "the sun's words"); look (juce::Rectangle<int> (90, 12).withCentre ({ s.x, 402 }), ink, "how it is");
            }
            scheme (schemeWas);
            check (faint.isEmpty(), "Milnesium's window: the words over the picture can be read in all " + juce::String ((int) tonkori::ui::palettes().size()) + " colour schemes (the least contrast: " + juce::String (worst, 1) + " to 1, " + where + "; 4.5 asked)"
                                        + (faint.isEmpty() ? juce::String() : " (not: " + faint.joinIntoString ("; ").substring (0, 300) + ")"));
        }

        // ===== closing while it draws
        {
            double longest = 0.0;
            for (int k = 0; k < 6; ++k)
            {
                Window w;
                w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f);
                w.stage->turnTo (0.2f * (float) k, 0.1f);
                juce::Thread::sleep (15 * k);
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                w.close();
                longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            // and while the skin is being worked out in full, for the last window takes that with it
            keptOpen = nullptr; m3::Kept::detail() = 1.0f;
            for (int k = 0; k < 2; ++k)
            {
                Window w;
                w.stage->createComponentSnapshot (w.stage->getLocalBounds(), true, 2.0f);
                juce::Thread::sleep (250 + 500 * k);
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                w.close();
                longest = juce::jmax (longest, juce::Time::getMillisecondCounterHiRes() - t0);
            }
            m3::Kept::detail() = 0.15f;
            check (longest < 400.0, "Milnesium's window: it shuts at once, whatever it is drawing, its skin too (the longest of eight: " + juce::String (longest, 1) + " ms)");
        }
    }
}
