#pragma once

#include "FxUI.h"
#include "MilnesiumRender.h"
#include "../ui/Motion.h"
#include <map>
#include <mutex>

/*  Milnesium's window: the tardigrade itself, in three dimensions (MilnesiumModel.h, MilnesiumRender.h), in its drop of
    water on the moss, with its controls round it, each tied by a line to the part of the body it belongs to.

    What a person can do with it:
      - pour the drop on it, and it wakes; hold the sun over it, and it dries and sleeps. A click on either does the same;
      - take hold of a part and drag up or down: the body is Water, the head how much of the present it hears, the mouth how
        many partials it keeps, the legs its pace, the claws the ground;
      - drag the moss to turn it; double-click the moss to turn it back;
      - and turn every control with a knob or a menu, as in any other window.

    What it shows of the sound: it walks at the pace of time, slower as time slows and quicker when it hurries. Dried, it
    draws in to a barrel and shuts its eyes; the drop round it shrinks to a puddle. Walking in its sleep, its feet fall when
    the sound's do. Its belly glows with what is heard; each hit of the radiation is a spark on its skin. Awake, it looks at
    the pointer.

    The drawing is done on a thread of its own. Each pose is drawn once and kept while the window looks the same way, so a
    steady walk costs almost nothing after its first round; while the window cannot be seen, nothing is drawn. */

namespace tonkori::fx::milnesium3d
{
    /** What the sound is doing, written by the audio thread. */
    struct Live
    {
        std::atomic<bool> asleep { false }, walks { false };
        std::atomic<float> dryness { 0.0f }, pace { 1.0f }, lag { 0.0f }, round { 0.0f }, peak { 0.0f };
        std::atomic<int> hits { 0 };
    };

    class Stage : public juce::Component, private juce::Thread, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        Stage (Processor& p, Live& l) : juce::Thread ("Milnesium's picture"), proc (p), live (l)
        {
            setOpaque (true);
            hitsShown = live.hits.load();
            startThread (juce::Thread::Priority::normal);
            startTimerHz (30);
        }
        ~Stage() override
        {
            stopTimer();
            stop = true;
            signalThreadShouldExit();
            notify();
            stopThread (4000);
            cancelPendingUpdate();
        }

        /** Which control each part of the body is, and a line to a place beside the picture. */
        enum class Tie { body, back, sun, mouth, leg, claws };
        struct Link { Tie tie; juce::Rectangle<int> box; bool above; juce::String title; };
        std::vector<Link> links;

        // the two things on the right that are not the animal
        static constexpr Part dropPart = (Part) 100, sunPart = (Part) 101;
        juce::Point<float> dropHome() const { return { (float) getWidth() - 116.0f, 196.0f }; }
        juce::Point<float> sunHome() const  { return { (float) getWidth() - 116.0f, 318.0f }; }

        //==============================================================================
        bool pictureReady() const
        {
            const std::lock_guard<std::mutex> g (lock);
            return ground != nullptr && ground->serial == serial && ground->fine && frames.count (keyFor (pose)) != 0 && (dropStep (waterShown) == 0 || drops.count (dropStep (waterShown)) != 0);
        }
        /** The picture as it should be now, waited for (a test's, or a picture for the manual). */
        bool waitForPicture (int ms)
        {
            ask();
            const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
            while (juce::Time::getMillisecondCounter() < until)
            {
                if (pictureReady()) { shownKey = keyFor (pose); shownDrop = dropStep (waterShown); repaint(); return true; }
                juce::Thread::sleep (4);
            }
            return false;
        }

        /** Turned by hand (radians); 0 and 0 is how the window opens. */
        void turnTo (float yaw, float pitch) { turnYaw = yaw; turnPitch = juce::jlimit (-0.20f, 1.0f, pitch); moving = true; settle = 6; ask(); }
        float yawNow() const { return turnYaw; }

        Part partAt (juce::Point<float> at) const
        {
            if (at.getDistanceFrom (dropAt()) < 34.0f) return dropPart;
            if (at.getDistanceFrom (sunAt()) < 34.0f) return sunPart;
            auto f = frameShown();
            if (f == nullptr) return Part::none;
            const int x = juce::roundToInt (at.x * f->scale) - f->x, y = juce::roundToInt (at.y * f->scale) - f->y;
            return x >= 0 && y >= 0 && x < f->w && y < f->h ? (Part) f->part[(size_t) (y * f->w + x)] : Part::none;
        }

        /** The parameter a part is, or nullptr for one that is none. */
        static const char* controlFor (Part p)
        {
            switch (p)
            {
                case Part::body:    return "water";
                case Part::head: case Part::eyes: return "present";
                case Part::snout:   return "partials";
                case Part::legs:    return "pace";
                case Part::feet:    return "ground";
                default:            return nullptr;
            }
        }
        /** For the self-test: a place in the window where this part shows, or (-1, -1). */
        juce::Point<float> placeOf (Part p) const
        {
            if (p == dropPart) return dropAt();
            if (p == sunPart) return sunAt();
            juce::Point<double> sum; int n = 0;
            for (int y = 1; y < getHeight(); y += 2) for (int x = 1; x < getWidth(); x += 2) if (partAt ({ (float) x, (float) y }) == p) { sum += juce::Point<double> (x, y); ++n; }
            if (n == 0) return { -1, -1 };
            const auto mid = (sum / (double) n).toFloat();
            juce::Point<float> best { -1, -1 };
            for (int y = 1; y < getHeight(); y += 2) for (int x = 1; x < getWidth(); x += 2)
                if (const juce::Point<float> q ((float) x, (float) y); partAt (q) == p && (best.x < 0 || q.getDistanceFrom (mid) < best.getDistanceFrom (mid))) best = q;
            return best;
        }
        int pixelsOf (Part p) const { auto f = frameShown(); return f == nullptr ? 0 : (int) std::count (f->part.begin(), f->part.end(), (std::uint8_t) p); }
        const Pose& poseNow() const { return pose; }
        float waterNow() const { return waterShown; }
        int sparksNow() const { return (int) sparks.size(); }
        /** One step of the picture's clock (the timer's; a test's too). */
        void step (double seconds) { advance (seconds); }
        /** How many poses, and how many grounds, have been drawn since the window opened. */
        int posesDrawn() const { return posesMade.load(); }
        int groundsDrawn() const { return groundsMade.load(); }

        std::function<void (Part)> onHover;

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const auto px = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
            if (std::abs (px - pixelScale) > 0.01f) { pixelScale = px; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Stage> (this)] { if (safe != nullptr) safe->ask(); }); }
            std::shared_ptr<const Ground> under; std::shared_ptr<const Overlay> water;
            {
                const std::lock_guard<std::mutex> l (lock);
                under = ground;
                if (auto it = drops.find (shownDrop); it != drops.end()) water = it->second;
            }
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            if (under != nullptr) g.drawImageTransformed (under->image, juce::AffineTransform::scale (1.0f / under->scale));
            else g.fillAll (col::bg.darker (0.3f));

            auto f = frameShown();
            if (f != nullptr)
            {
                const auto at = juce::AffineTransform::translation ((float) f->x, (float) f->y).scaled (1.0f / f->scale);
                g.setOpacity (1.0f);
                g.drawImageTransformed (f->colour, at);
                // what is heard, in its belly
                if (glowShown > 0.01f)
                {
                    g.setColour ((live.asleep.load() ? juce::Colour (0xffffb14a) : juce::Colour (0xffc6ff6a)).withAlpha (juce::jmin (0.72f, glowShown)));
                    g.drawImageTransformed (f->glow, at, true);
                }
                if (hovered != Part::none && hovered < Part (50))
                {
                    if (f->lit != hovered) { f->lit = hovered; f->litImage = maskOf (*f, hovered); }
                    g.setColour (juce::Colours::white.withAlpha (0.20f));
                    g.drawImageTransformed (f->litImage, at, true);
                }
            }
            drawSparks (g);
            if (water != nullptr) { g.setOpacity (1.0f); g.drawImageTransformed (water->image, juce::AffineTransform::scale (1.0f / water->scale)); }
            drawSplash (g);
            drawSleep (g);
            drawVeils (g);
            drawTools (g);
            drawLinks (g);
        }

        void resized() override { ask(); }
        void lookAndFeelChanged() override { ask(); }
        void visibilityChanged() override { ask(); }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override { watch (e); hover (partAt (e.getEventRelativeTo (this).position)); }
        void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
        void mouseExit (const juce::MouseEvent&) override { hover (Part::none); watching = false; }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            held = partAt (e.position);
            hover (held);
            turnFrom = { turnYaw, turnPitch };
            heldParam = nullptr;
            if (held == Part::eyes) blinkIn = 0.0;                       // poked in the eye, it blinks
            if (held == dropPart || held == sunPart) { tool = held; toolAt = held == dropPart ? dropAt() : sunAt(); return; }
            if (auto* id = controlFor (held))
                if (auto* p = proc.apvts.getParameter (id)) { heldParam = p; from = p->getValue(); dragged = 0.0f; p->beginChangeGesture(); }
            lastY = e.position.y;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (tool != Part::none)
            {
                toolAt = (tool == dropPart ? dropHome() : sunHome()) + e.getOffsetFromDragStart().toFloat();
                // over the animal it does its work, once a drag
                if (! toolDone && overAnimal (toolAt)) { toolDone = true; useTool (tool); }
                repaint();
                return;
            }
            if (heldParam != nullptr)
            {
                dragged += (lastY - e.position.y) / (e.mods.isCommandDown() || e.mods.isCtrlDown() ? 1500.0f : 220.0f);
                lastY = e.position.y;
                heldParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from + dragged));
                return;
            }
            turnTo (turnFrom.x + (float) e.getDistanceFromDragStartX() * 0.0095f, turnFrom.y + (float) e.getDistanceFromDragStartY() * 0.0075f);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (tool != Part::none)
            {
                if (! toolDone && e.getDistanceFromDragStart() < 5) useTool (tool);       // a click is enough
                tool = Part::none; toolDone = false;
                repaint();
            }
            if (heldParam != nullptr) heldParam->endChangeGesture();
            heldParam = nullptr; held = Part::none;
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            const auto part = partAt (e.position);
            if (part == dropPart || part == sunPart) return;
            if (auto* id = controlFor (part)) set (id, [] (juce::RangedAudioParameter& p) { return p.getDefaultValue(); });
            else goHome = true;
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.originalComponent != this) return;
            if (auto* id = controlFor (partAt (e.position))) set (id, [&] (juce::RangedAudioParameter& p) { return juce::jlimit (0.0f, 1.0f, p.getValue() + w.deltaY * 0.25f); });
        }

        static constexpr int rowHeight = 112;

    private:
        //==============================================================================
        /** The animal in one pose. */
        struct Frame
        {
            juce::Image colour, glow;
            mutable juce::Image litImage; mutable Part lit = Part::none;
            std::vector<std::uint8_t> part;
            int x = 0, y = 0, w = 0, h = 0;
            float scale = 1.0f;
            Face face; Camera camera; V3 back, leg, claws;                      // where lines to it end
            juce::Point<float> at (V3 p) const { const auto q = camera.toScreen (p); return { q.x / scale, q.y / scale }; }
        };
        struct Ground { juce::Image image; float scale = 1.0f; int serial = 0; bool fine = true; };
        struct Overlay { juce::Image image; float scale = 1.0f; };
        struct Ask { int serial = 0; bool fine = true; float scale = 1.0f; int width = 0, height = 0; View view; Look look; Pose pose; int drop = 0; };

        Processor& proc;
        Live& live;
        mutable std::mutex lock;
        std::shared_ptr<const Ground> ground;                                   // guarded by lock, as the next four are
        std::map<std::uint64_t, std::shared_ptr<Frame>> frames;
        std::vector<std::uint64_t> madeInOrder;
        std::map<int, std::shared_ptr<const Overlay>> drops;
        Ask wanted;
        mutable std::shared_ptr<Frame> last;                                    // the message thread's: what is shown while the next is drawn
        std::atomic<int> posesMade { 0 }, groundsMade { 0 };
        std::atomic<bool> stop { false };
        int serial = 0, serialShown = 0, shownDrop = 0;
        std::uint64_t shownKey = 0, keyAsked = 0; int dropAsked = -1;
        float pixelScale = 2.0f;
        Look lookAsked; View viewAsked; juce::Point<int> sizeAsked; bool fineAsked = false; float scaleAsked = 0.0f;

        // the picture's clock
        Pose pose;
        double clock = 0.0, lastTick = 0.0, blinkIn = 2.4, glanceIn = 1.5, since = 10.0, sleepClock = 0.0;
        float waterShown = 1.0f, glowShown = 0.0f, amble = 0.0f, headYaw = homeYaw, headPitch = 0.0f, glance = 0.0f, strideNow = 0.0f;
        int hitsShown = 0; bool splashing = false;
        struct Spark { juce::Point<float> at; float age = 0.0f; bool hole = false; };
        std::vector<Spark> sparks;
        juce::Random random { 275 };
        static constexpr float homeYaw = -0.30f;

        // the hand
        Part hovered = Part::none, held = Part::none, tool = Part::none;
        bool toolDone = false, watching = false, moving = false, goHome = false;
        juce::Point<float> toolAt, pointer, turnFrom;
        juce::RangedAudioParameter* heldParam = nullptr;
        float from = 0.0f, dragged = 0.0f, lastY = 0.0f, turnYaw = 0.0f, turnPitch = 0.0f;
        int settle = 0;

        float plain (const char* id) const { return proc.raw (id); }
        template <typename Fn> void set (const char* id, Fn&& to)
        {
            if (auto* p = proc.apvts.getParameter (id)) { const float v = to (*p); p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); }
        }
        void useTool (Part which)
        {
            if (which == dropPart) { set ("water", [] (juce::RangedAudioParameter& p) { return p.convertTo0to1 (100.0f); }); since = 0.0; splashing = true; }
            else set ("water", [] (juce::RangedAudioParameter& p) { return p.convertTo0to1 (5.0f); });
        }
        juce::Point<float> dropAt() const { return tool == dropPart ? toolAt : dropHome(); }
        juce::Point<float> sunAt() const { return tool == sunPart ? toolAt : sunHome(); }
        bool overAnimal (juce::Point<float> at) const
        {
            auto f = frameShown();
            return f != nullptr && juce::Rectangle<float> ((float) f->x / f->scale, (float) f->y / f->scale, (float) f->w / f->scale, (float) f->h / f->scale).reduced (60.0f, 20.0f).contains (at);
        }

        //==============================================================================
        View viewNow() const
        {
            View v;
            v.yaw = -0.95f + turnYaw; v.pitch = 0.27f + turnPitch; v.distance = 15.5f; v.zoom = 3.62f; v.target = { -0.35f, 1.24f, 0.0f };
            return v;
        }
        /** The water and the moss in the colours of the scheme the person has chosen. */
        Look lookNow() const
        {
            Look l;
            l.light = col::lightTheme;
            auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colours::white, 0.55f)); l.low = asLight (col::bg); l.ground = asLight (juce::Colour (0xff8fae62).interpolatedWith (col::bg, 0.18f)); }
            else         { const auto tint = asLight (col::bg); l.high = mix (l.high, tint * 2.0f, 0.20f); l.low = mix (l.low, tint, 0.40f); }
            return l;
        }

        static bool steps (const Pose& p) { return juce::roundToInt (p.stride * 2.0f) > 0; }
        /** A pose as a number: near enough alike is the same picture. */
        static std::uint64_t keyFor (const Pose& p)
        {
            std::uint64_t k = 0;
            auto add = [&] (float v, float steps, int most) { k = k * (std::uint64_t) (most + 1) + (std::uint64_t) juce::jlimit (0, most, juce::roundToInt (v * steps)); };
            add (p.dry, 14.0f, 14); add (p.legsOut, 6.0f, 6); add (p.shut, 3.0f, 3);
            add (p.headYaw + 0.8f, 16.0f, 26); add (p.headPitch + 0.4f, 14.0f, 12);
            add (p.stride, 2.0f, 2); add (steps (p) ? p.round : 0.0f, 32.0f, 32); add (p.breath + 1.0f, 2.0f, 4);
            return k + 1;
        }
        static Pose rounded (const Pose& p)
        {
            Pose q = p;
            auto r = [] (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; };
            q.dry = r (p.dry, 14.0f); q.legsOut = r (p.legsOut, 6.0f); q.shut = r (p.shut, 3.0f); q.headYaw = r (p.headYaw + 0.8f, 16.0f) - 0.8f; q.headPitch = r (p.headPitch + 0.4f, 14.0f) - 0.4f;
            q.stride = r (p.stride, 2.0f); q.round = steps (p) ? r (p.round, 32.0f) : 0.0f; q.breath = r (p.breath + 1.0f, 2.0f) - 1.0f;
            return q;
        }
        static int dropStep (float water) { return juce::roundToInt (juce::jlimit (0.0f, 1.0f, water) * 28.0f); }

        /** Tells the thread what is wanted now. */
        void ask()
        {
            if (getWidth() < 8 || getHeight() < 8) return;
            const auto look = lookNow(); const auto view = viewNow();
            const bool fine = ! moving;
            const float scale = fine ? juce::jlimit (1.0f, 1.6f, pixelScale) : 0.75f;       // soft as it is, it needs no more
            auto same = [] (V3 a, V3 b) { return length (a - b) < 1.0e-5f; };
            const juce::Point<int> size (getWidth(), getHeight());
            const bool fresh = serial == 0 || size != sizeAsked || fine != fineAsked || scale != scaleAsked || look.light != lookAsked.light || ! same (look.high, lookAsked.high) || ! same (look.low, lookAsked.low) || ! same (look.ground, lookAsked.ground)
                            || view.yaw != viewAsked.yaw || view.pitch != viewAsked.pitch;
            if (fresh) { ++serial; sizeAsked = size; fineAsked = fine; scaleAsked = scale; lookAsked = look; viewAsked = view; }
            const auto key = keyFor (pose); const int drop = dropStep (waterShown);
            if (! fresh && key == keyAsked && drop == dropAsked) return;
            keyAsked = key; dropAsked = drop;
            {
                const std::lock_guard<std::mutex> g (lock);
                wanted = { serial, fine, scale, size.x, size.y, view, look, rounded (pose), drop };
            }
            notify();
        }

        //==============================================================================
        void run() override
        {
            Renderer body, scenery;
            body.stop = scenery.stop = &stop;
            Picture a, s;
            int drawn = 0;
            while (! threadShouldExit())
            {
                Ask k;
                { const std::lock_guard<std::mutex> g (lock); k = wanted; }
                if (k.serial == 0) { wait (-1); continue; }
                bool did = false;
                const auto w = [&] (float scale) { return juce::roundToInt ((float) k.width * scale); }; const auto h = [&] (float scale) { return juce::roundToInt ((float) k.height * scale); };
                const auto key = keyFor (k.pose);
                const float still = k.fine ? 1.0f : 0.5f;
                if (k.serial != drawn)
                {
                    auto g = std::make_shared<Ground>();
                    g->scale = still; g->serial = k.serial; g->fine = k.fine;
                    scenery.setView (k.view, w (still), h (still));
                    scenery.drawGround (s, k.look);
                    if (threadShouldExit()) return;
                    g->image = asImage (s, { 0, 0, s.w, s.h });
                    auto f = drawFrame (body, a, k, w (k.scale), h (k.scale));
                    auto d = k.drop > 0 ? drawDrop (scenery, s, k) : nullptr;
                    if (threadShouldExit()) return;
                    const std::lock_guard<std::mutex> l (lock);
                    ground = g; frames.clear(); madeInOrder.clear(); drops.clear();
                    keep (key, f);
                    if (d != nullptr) drops[k.drop] = d;
                    drawn = k.serial; ++groundsMade; ++posesMade;
                    did = true;
                }
                else
                {
                    bool needsFrame = false, needsDrop = false;
                    { const std::lock_guard<std::mutex> l (lock); needsFrame = frames.count (key) == 0; needsDrop = k.drop > 0 && drops.count (k.drop) == 0; }
                    if (needsFrame)
                    {
                        auto f = drawFrame (body, a, k, w (k.scale), h (k.scale));
                        if (threadShouldExit()) return;
                        const std::lock_guard<std::mutex> l (lock);
                        keep (key, f); ++posesMade; did = true;
                    }
                    if (needsDrop)
                    {
                        scenery.setView (k.view, w (still), h (still));
                        auto d = drawDrop (scenery, s, k);
                        if (threadShouldExit()) return;
                        const std::lock_guard<std::mutex> l (lock);
                        drops[k.drop] = d; did = true;
                    }
                }
                if (did) triggerAsyncUpdate(); else wait (-1);
            }
        }
        /** (with the lock) */
        void keep (std::uint64_t key, std::shared_ptr<Frame> f)
        {
            if (madeInOrder.size() >= 44) { frames.erase (madeInOrder.front()); madeInOrder.erase (madeInOrder.begin()); }
            frames[key] = std::move (f); madeInOrder.push_back (key);
        }
        static std::shared_ptr<Frame> drawFrame (Renderer& r, Picture& p, const Ask& k, int w, int h)
        {
            r.setView (k.view, w, h);
            r.setPose (k.pose);
            if (p.w != w || p.h != h) p.size (w, h);
            const auto box = r.extent();
            r.draw (p, box, k.look);
            auto f = std::make_shared<Frame>();
            f->x = box.x0; f->y = box.y0; f->w = juce::jmax (0, box.x1 - box.x0); f->h = juce::jmax (0, box.y1 - box.y0); f->scale = k.scale;
            f->colour = asImage (p, box);
            f->glow = juce::Image (juce::Image::SingleChannel, juce::jmax (1, f->w), juce::jmax (1, f->h), true, juce::SoftwareImageType());
            f->part.resize ((size_t) (f->w * f->h));
            juce::Image::BitmapData d (f->glow, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < f->h; ++y)
                for (int x = 0; x < f->w; ++x)
                {
                    const auto i = (size_t) ((y + box.y0) * p.w + x + box.x0);
                    f->part[(size_t) (y * f->w + x)] = p.part[i];
                    *d.getPixelPointer (x, y) = p.glow[i];
                }
            f->face = r.faceNow(); f->camera = r;
            f->camera.view = k.view;
            // where the lines to it end: on the side that is nearer
            const float near = f->camera.eye.z < 0 ? -1.0f : 1.0f, e = smooth (0.0f, 1.0f, k.pose.dry), len = mix (3.95f, 2.75f, e), x0 = -0.5f * len - 0.55f + 0.22f * e, high = mix (1.60f, 1.16f, e), fat = mix (1.46f, 1.24f, e);
            f->back = { x0 + len * 0.70f, high + 0.94f * fat, 0.0f };
            f->leg = mix (V3 { x0 + len * 0.735f, high - 0.6f * fat, near * 1.05f }, V3 { x0 + len * 0.735f + 0.10f, 0.62f, near * 1.40f }, k.pose.legsOut);
            f->claws = mix (V3 { x0 + len * 0.245f, 0.10f, near * 1.0f }, V3 { x0 + len * 0.245f + 0.12f, 0.12f, near * 1.72f }, k.pose.legsOut);
            return f;
        }
        static std::shared_ptr<const Overlay> drawDrop (Renderer& r, Picture& p, const Ask& k)
        {
            r.drawDrop (p, (float) k.drop / 28.0f, k.look);
            auto o = std::make_shared<Overlay>();
            o->scale = (float) p.w / (float) juce::jmax (1, k.width);
            o->image = asImage (p, { 0, 0, p.w, p.h });
            return o;
        }
        static juce::Image asImage (const Picture& p, Box b)
        {
            juce::Image im (juce::Image::ARGB, juce::jmax (1, b.x1 - b.x0), juce::jmax (1, b.y1 - b.y0), true, juce::SoftwareImageType());
            juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            for (int y = b.y0; y < b.y1; ++y)
                for (int x = b.x0; x < b.x1; ++x)
                {
                    const auto c = p.argb[(size_t) (y * p.w + x)];
                    reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x - b.x0, y - b.y0))->setARGB ((juce::uint8) (c >> 24), (juce::uint8) (c >> 16), (juce::uint8) (c >> 8), (juce::uint8) c);
                }
            return im;
        }
        static juce::Image maskOf (const Frame& f, Part which)
        {
            juce::Image im (juce::Image::SingleChannel, juce::jmax (1, f.w), juce::jmax (1, f.h), true, juce::SoftwareImageType());
            juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            auto alike = [which] (Part p) { return p == which || (which == Part::eyes && p == Part::head) || (which == Part::head && p == Part::eyes); };
            for (int y = 0; y < f.h; ++y) for (int x = 0; x < f.w; ++x) if (alike ((Part) f.part[(size_t) (y * f.w + x)])) *d.getPixelPointer (x, y) = 255;
            return im;
        }

        //==============================================================================
        /** The pose asked for if it has been drawn, else the one shown last. */
        std::shared_ptr<Frame> frameShown() const
        {
            const std::lock_guard<std::mutex> l (lock);
            if (auto it = frames.find (shownKey); it != frames.end()) last = it->second;
            else if (last == nullptr && ! frames.empty()) last = frames.begin()->second;
            return last;
        }
        void handleAsyncUpdate() override { showNewest(); }
        void showNewest()
        {
            const auto key = keyFor (pose); const int drop = dropStep (waterShown);
            bool turned = false, moved = false, wetter = false;
            {
                const std::lock_guard<std::mutex> l (lock);
                turned = ground != nullptr && ground->serial != serialShown;
                if (turned) serialShown = ground->serial;
                // (while poses are asked for faster than they are drawn, the one drawn last is shown)
                const auto to = frames.count (key) != 0 ? key : (madeInOrder.empty() ? shownKey : madeInOrder.back());
                moved = to != shownKey; shownKey = to;
                const int d = drop == 0 ? 0 : (drops.count (drop) != 0 ? drop : shownDrop);
                wetter = d != shownDrop; shownDrop = d;
            }
            if (turned || wetter) repaint();
            else if (moved) repaint (animalArea());
        }
        juce::Rectangle<int> animalArea() const { return { 90, 60, juce::jmax (10, getWidth() - 280), juce::jmax (10, getHeight() - 120) }; }

        void timerCallback() override
        {
            if (! isShowing()) { lastTick = 0.0; return; }
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            advance (lastTick > 0.0 ? juce::jlimit (0.0, 0.2, t - lastTick) : 1.0 / 30.0);
            lastTick = t;
        }

        void advance (double dt)
        {
            clock += dt; since += dt;
            const bool still = tonkori::ui::motion::reduced();
            auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.05), slow = 1.0f - (float) std::exp (-dt / 0.20);
            const bool asleep = live.asleep.load(), walks = live.walks.load() && asleep;
            // its water is out and there is nothing to hold yet: heavy-eyed, by its puddle, it waits for a sound
            const bool drowsy = ! asleep && plain ("water") <= 10.0f;
            const float dry = live.dryness.load(), peak = live.peak.exchange (0.0f);
            const float wasGlow = glowShown, wasLag = lagShown; const bool wasAsleep = asleepShown;

            // the shape: dry it draws in; walking in its sleep it keeps its legs out
            const float shape = walks ? dry * 0.42f : (asleep ? dry : dry * 0.45f);
            pose.dry = near (pose.dry, shape, quick);
            pose.legsOut = near (pose.legsOut, walks ? 1.0f : (asleep ? 1.0f - smooth (0.15f, 0.95f, dry) : 1.0f - 0.25f * dry), quick);
            waterShown = near (waterShown, drowsy ? 0.05f : juce::jmax (0.05f, 1.0f - 0.95f * dry), quick);

            // awake it ambles at the pace of time while there is something to hear; asleep its feet fall with the sound's
            const bool sounding = peak > 0.001f; quiet = sounding ? 0.0 : quiet + dt;
            const float paceNow = live.pace.load();
            if (! walks && ! still) amble += (float) (dt * (double) paceNow / 2.6);
            const bool goes = ! still && (walks || (! asleep && quiet < 0.6 && paceNow > 0.02f && hovered == Part::none));
            strideNow = near (strideNow, goes ? 1.0f : 0.0f, slow);
            pose.stride = strideNow;
            pose.round = walks ? live.round.load() : amble - std::floor (amble);
            pose.breath = still || strideNow > 0.2f ? 0.0f : (float) std::sin (clock * (asleep ? 1.1 : 2.0));

            // the eyes: shut in its sleep; awake it blinks now and then
            blinkIn -= dt;
            if (blinkIn < -0.16) blinkIn = 1.6 + 3.6 * random.nextDouble();
            pose.shut = asleep ? near (pose.shut, dry > 0.35f ? 1.0f : 0.34f, slow) : (blinkIn < 0.0 && ! still ? 1.0f : near (pose.shut, drowsy ? 0.36f : 0.0f, 0.75f));

            // the head: it looks at the pointer, or about
            glanceIn -= dt;
            if (glanceIn < 0.0) { glanceIn = 2.0 + 3.5 * random.nextDouble(); glance = 0.30f * (random.nextFloat() - 0.5f); }
            float toYaw = still ? homeYaw : homeYaw + glance, toPitch = 0.0f;
            if (watching && ! asleep)
            {
                const auto d = pointer - juce::Point<float> ((float) getWidth() * 0.40f, (float) getHeight() * 0.52f);
                toYaw = juce::jlimit (-0.62f, 0.18f, homeYaw - d.x / (float) getWidth() * 0.85f); toPitch = juce::jlimit (-0.22f, 0.26f, -d.y / (float) getHeight() * 0.7f);
            }
            if (asleep) { toYaw = -0.20f; toPitch = -0.02f; }
            headYaw = near (headYaw, toYaw, slow); headPitch = near (headPitch, toPitch, slow);
            pose.headYaw = headYaw; pose.headPitch = headPitch;

            glowShown = near (glowShown, juce::jlimit (0.0f, 0.72f, 0.95f * std::sqrt (juce::jmin (1.0f, peak))), peak > glowShown ? 0.7f : slow);
            lagShown = live.lag.load(); asleepShown = asleep; const bool wasDrowsy = drowsyShown; drowsyShown = drowsy;
            sleepClock = asleep ? sleepClock + dt : 0.0;

            // the radiation: a spark where it strikes
            if (const int n = live.hits.load(); n != hitsShown)
            {
                hitsShown = n;
                if (auto f = frameShown(); f != nullptr && f->w > 0 && sparks.size() < 12)
                    for (int k = 0; k < 40; ++k)
                    {
                        const int x = random.nextInt (f->w), y = random.nextInt (f->h);
                        const auto q = (Part) f->part[(size_t) (y * f->w + x)];
                        if (q == Part::body || q == Part::legs) { sparks.push_back ({ { (float) (x + f->x) / f->scale, (float) (y + f->y) / f->scale }, 0.0f, random.nextBool() }); break; }
                    }
            }
            const bool sparked = ! sparks.empty();
            for (auto& q : sparks) q.age += (float) dt;
            sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& q) { return q.age > 0.35f; }), sparks.end());

            if (goHome)
            {
                turnYaw = near (turnYaw, 0.0f, 0.30f); turnPitch = near (turnPitch, 0.0f, 0.30f);
                goHome = turnYaw != 0.0f || turnPitch != 0.0f;
                moving = true; settle = 4;
            }
            if (moving && ! goHome && --settle <= 0) moving = false;

            ask();
            showNewest();
            if (sparked || std::abs (glowShown - wasGlow) > 0.004f || since < 1.0 || (asleep && ! still)) repaint (animalArea());
            if (asleep != wasAsleep || drowsy != wasDrowsy || std::abs (lagShown - wasLag) > 0.04f || (asleep && (int) sleepClock != (int) (sleepClock - dt))) repaint (getWidth() - 236, 370, 236, 60);
        }
        double quiet = 10.0; float lagShown = 0.0f; bool asleepShown = false, drowsyShown = false;

        void watch (const juce::MouseEvent& e) { watching = true; pointer = e.getEventRelativeTo (this).position; }
        void hover (Part p)
        {
            if (heldParam != nullptr || tool != Part::none) p = held;
            if (p == hovered) return;
            hovered = p;
            setMouseCursor (p == dropPart || p == sunPart ? juce::MouseCursor::PointingHandCursor : (controlFor (p) != nullptr ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor));
            if (onHover != nullptr) onHover (p);
            repaint();
        }

        //==============================================================================
        void drawSparks (juce::Graphics& g) const
        {
            for (auto& s : sparks)
            {
                const float t = s.age / 0.35f, a = (1.0f - t) * (1.0f - t), r = 5.0f + 15.0f * std::sqrt (t);
                juce::ColourGradient glow (juce::Colour (s.hole ? 0xffb58cff : 0xfffff2c0).withAlpha (0.85f * a), s.at.x, s.at.y, juce::Colour (0x00b58cff), s.at.x + r, s.at.y, true);
                g.setGradientFill (glow);
                g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (s.at));
                juce::Path star; star.addStar (s.at, 4, 1.4f, r * 0.8f, t * 0.6f);
                g.setColour (juce::Colours::white.withAlpha (0.9f * a));
                g.fillPath (star);
            }
        }
        /** The drop falling on it: a ring on the moss and beads thrown up. */
        void drawSplash (juce::Graphics& g)
        {
            if (since > 0.9) { splashing = false; return; }
            if (! splashing) return;
            auto f = frameShown();
            if (f == nullptr) return;
            const float t = (float) since / 0.9f, a = (1.0f - t) * (1.0f - t);
            const auto top = f->at (f->back), foot = f->at ({ -0.35f, 0.0f, 0.0f });
            for (int k = 0; k < 2; ++k)
            {
                const float q = juce::jlimit (0.0f, 1.0f, t * 1.2f - 0.2f * (float) k), rx = 60.0f + 210.0f * std::sqrt (q);
                g.setColour (juce::Colour (0xffd8f6ff).withAlpha (0.55f * (1.0f - q) * (1.0f - q)));
                g.drawEllipse (juce::Rectangle<float> (rx * 2.0f, rx * 0.72f).withCentre (foot), 3.0f * (1.0f - q) + 0.5f);
            }
            for (int k = 0; k < 11; ++k)
            {
                const float dir = -1.0f + 0.2f * (float) k, x = top.x + dir * 150.0f * t, y = top.y - 90.0f * t * (1.4f - std::abs (dir)) + 260.0f * t * t, r = 3.0f + 2.5f * hash (k, 3, 9);
                g.setColour (juce::Colour (0xffc9f1ff).withAlpha (0.85f * a)); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2.3f).withCentre ({ x, y }));
                g.setColour (juce::Colours::white.withAlpha (a)); g.fillEllipse (juce::Rectangle<float> (r * 0.7f, r * 0.7f).withCentre ({ x - r * 0.35f, y - r * 0.5f }));
            }
        }
        /** Asleep, its breath rises in small bubbles, each with a z in it. */
        void drawSleep (juce::Graphics& g) const
        {
            if (! asleepShown || pose.shut < 0.7f) return;
            auto f = frameShown();
            if (f == nullptr) return;
            const auto mouth = f->at (f->face.head.point (Face::snout() * f->face.radii * 1.08f));
            const bool still = tonkori::ui::motion::reduced();
            for (int k = 0; k < 3; ++k)
            {
                double q = (still ? 0.55 : sleepClock / 4.2) - k / 3.0; if (q < 0.0 && ! still) continue;
                q -= std::floor (q);
                const float t = (float) q, r = 5.0f + 10.0f * t, a = juce::jmin (1.0f, 4.0f * t) * juce::jmin (1.0f, 3.0f * (1.0f - t));
                const juce::Point<float> at (mouth.x - 18.0f - 46.0f * t + 7.0f * std::sin (6.0f * t + (float) k), mouth.y - 14.0f - 128.0f * t);
                g.setColour (juce::Colour (0xffc9f1ff).withAlpha (0.20f * a)); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at));
                g.setColour ((col::lightTheme ? juce::Colour (0xff4c7686) : juce::Colour (0xffdff8ff)).withAlpha (0.75f * a)); g.drawEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at), 1.1f);
                g.setFont (font (r * 1.25f, true)); g.drawText ("z", juce::Rectangle<float> (r * 2, r * 2).withCentre (at), juce::Justification::centred);
            }
        }

        void drawVeils (juce::Graphics& g) const
        {
            const auto c = col::lightTheme ? col::bg : col::bg.darker (0.5f);
            const float h = (float) rowHeight + 26.0f, w = (float) getWidth(), bottom = (float) getHeight();
            auto veil = [&] (float from0, float to, juce::Rectangle<float> r)
            {
                juce::ColourGradient v (c.withAlpha (0.92f), 0, from0, c.withAlpha (0.0f), 0, to, false);
                v.addColour (0.55, c.withAlpha (0.78f));
                g.setGradientFill (v);
                g.fillRect (r);
            };
            veil (0.0f, h, { 0, 0, w, h });
            veil (bottom, bottom - h, { 0, bottom - h, w, h });
        }

        /** The drop and the sun, and how it is. */
        void drawTools (juce::Graphics& g) const
        {
            const auto ink = col::lightTheme ? col::text : juce::Colours::white;
            // the drop
            {
                const auto c = dropAt(); const float s = hovered == dropPart ? 1.10f : 1.0f, r = 19.0f * s;
                juce::Path p;
                p.startNewSubPath (c.x, c.y - r * 1.55f);
                p.cubicTo (c.x + r * 0.35f, c.y - r * 0.75f, c.x + r, c.y - r * 0.30f, c.x + r, c.y + r * 0.25f);
                p.cubicTo (c.x + r, c.y + r * 0.85f, c.x + r * 0.55f, c.y + r * 1.20f, c.x, c.y + r * 1.20f);
                p.cubicTo (c.x - r * 0.55f, c.y + r * 1.20f, c.x - r, c.y + r * 0.85f, c.x - r, c.y + r * 0.25f);
                p.cubicTo (c.x - r, c.y - r * 0.30f, c.x - r * 0.35f, c.y - r * 0.75f, c.x, c.y - r * 1.55f);
                juce::ColourGradient water (juce::Colour (0xffc4f2ff), c.x - r * 0.4f, c.y - r * 0.2f, juce::Colour (0xff2b93b8), c.x + r * 0.6f, c.y + r * 1.4f, true);
                water.addColour (0.55, juce::Colour (0xff63c3e0));
                g.setGradientFill (water); g.fillPath (p);
                g.setColour (juce::Colours::white.withAlpha (0.9f)); g.fillEllipse (juce::Rectangle<float> (r * 0.42f, r * 0.62f).withCentre ({ c.x - r * 0.45f, c.y + r * 0.05f }));
                g.setColour (juce::Colours::white.withAlpha (0.45f)); g.fillEllipse (juce::Rectangle<float> (r * 0.5f, r * 0.2f).withCentre ({ c.x + r * 0.25f, c.y + r * 0.85f }));
            }
            // the sun
            {
                const auto c = sunAt(); const float s = hovered == sunPart ? 1.10f : 1.0f, r = 15.0f * s, turn = tonkori::ui::motion::reduced() ? 0.0f : (float) clock * 0.10f;
                juce::ColourGradient halo (juce::Colour (0xffffcf5a).withAlpha (asleepShown ? 0.55f : 0.28f), c.x, c.y, juce::Colour (0x00ffcf5a), c.x + r * 3.1f, c.y, true);
                g.setGradientFill (halo); g.fillEllipse (juce::Rectangle<float> (r * 6.2f, r * 6.2f).withCentre (c));
                juce::Path rays;
                for (int k = 0; k < 9; ++k)
                {
                    const float a = turn + (float) k * juce::MathConstants<float>::twoPi / 9.0f;
                    rays.addLineSegment ({ c.getPointOnCircumference (r * 1.38f, a), c.getPointOnCircumference (r * 1.86f, a) }, 4.0f * s);
                }
                g.setColour (juce::Colour (0xffffb93e)); g.fillPath (rays);
                juce::ColourGradient disc (juce::Colour (0xfffff0b0), c.x - r * 0.4f, c.y - r * 0.5f, juce::Colour (0xffffa62e), c.x + r * 0.8f, c.y + r, true);
                g.setGradientFill (disc); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (c));
            }
            g.setFont (font (11.0f, true));
            auto under = [&] (juce::Point<float> home, const juce::String& t, bool lit) { words (g, t, juce::Rectangle<float> (150.0f, 14.0f).withCentre ({ home.x, home.y + 38.0f }), lit ? ink : ink.withAlpha (0.80f)); };
            under (dropHome(), "A drop: wakes it", hovered == dropPart);
            under (sunHome(), "The sun: dries it", hovered == sunPart);
            // how it is
            const juce::String how = asleepShown ? "Asleep, " + juce::String ((int) sleepClock) + " s" : drowsyShown ? juce::String ("Drowsy, waits for a sound") : (lagShown > 0.02f ? "Awake, " + juce::String (lagShown, 1) + " s behind" : "Awake, in the present");
            words (g, how, juce::Rectangle<float> (200.0f, 16.0f).withCentre ({ sunHome().x, 402.0f }), ink);
        }
        /** Words over the picture, on a soft ground of their own, so they read over the moss. */
        static void words (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Colour c)
        {
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 16.0f;
            g.setColour ((col::lightTheme ? col::bg : col::bg.darker (0.5f)).withAlpha (0.78f));
            g.fillRoundedRectangle (r.withSizeKeepingCentre (w, r.getHeight() + 4.0f), 9.0f);
            g.setColour (c); g.drawText (t, r, juce::Justification::centred);
        }

        juce::Point<float> anchor (const Frame& f, Tie t) const
        {
            switch (t)
            {
                case Tie::body:  return f.at (f.back);
                case Tie::back:  return f.at (f.back + V3 { -1.55f * mix (1.0f, 0.62f, pose.dry), -0.10f, 0.0f });
                case Tie::sun:   return sunHome().translated (0.0f, -28.0f);
                case Tie::mouth: return f.at (f.face.head.point (Face::snout() * f.face.radii)).translated (0.0f, 12.0f);
                case Tie::leg:   return f.at (f.leg);
                case Tie::claws: return f.at (f.claws);
            }
            return {};
        }
        bool isLit (Tie t) const
        {
            switch (t)
            {
                case Tie::body: case Tie::back: return hovered == Part::body;
                case Tie::sun:   return hovered == sunPart;
                case Tie::mouth: return hovered == Part::snout || hovered == Part::head || hovered == Part::eyes;
                case Tie::leg:   return hovered == Part::legs;
                case Tie::claws: return hovered == Part::feet;
            }
            return false;
        }
        void drawLinks (juce::Graphics& g) const
        {
            auto f = frameShown();
            for (auto& l : links)
            {
                const bool lit = isLit (l.tie);
                if (f != nullptr)
                {
                    auto end = anchor (*f, l.tie);
                    if (l.tie == Tie::sun) { const auto d = dropHome(); end = { d.x - 40.0f, sunHome().y - 6.0f }; }          // round the drop, to the sun's side
                    const float x = juce::jlimit ((float) l.box.getX() + 10.0f, (float) l.box.getRight() - 10.0f, l.tie == Tie::sun ? end.x - 26.0f : end.x), y = l.above ? (float) l.box.getBottom() + 2.0f : (float) l.box.getY() - 2.0f;
                    juce::Path p;
                    p.startNewSubPath (x, y);
                    p.lineTo (x, l.above ? juce::jmax (y + 6.0f, end.y - std::abs (end.x - x)) : juce::jmin (y - 6.0f, end.y + std::abs (end.x - x)));
                    p.lineTo (end);
                    g.setColour ((col::lightTheme ? col::text : juce::Colours::white).withAlpha (lit ? 0.95f : 0.50f));
                    g.strokePath (p, juce::PathStrokeType (lit ? 1.6f : 1.0f));
                    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (end));
                    g.drawEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (end), 1.0f);
                }
                g.setColour (lit ? col::text : col::textDim);
                g.setFont (font (11.0f, true));
                g.drawText (l.title.toUpperCase(), l.box.withHeight (14).reduced (4, 0), juce::Justification::centredLeft);
            }
        }
    };

    //==============================================================================
    /** The window's contents: the animal, and the controls round it. */
    class Panel : public juce::Component
    {
    public:
        static constexpr int width = 980, height = 590;

        Panel (Processor& p, Live& l) : stage (p, l), proc (p)
        {
            addAndMakeVisible (stage);
            auto knob = [&] (const char* id, const char* label) { auto* k = knobs.add (new Knob (p, id, label)); addAndMakeVisible (k); return (juce::Component*) k; };
            auto menu = [&] (const char* id, const char* tip) { auto* c = menus.add (new Choice (p, id)); c->setTooltip (tip); addAndMakeVisible (c); return (juce::Component*) c; };
            using T = Stage::Tie;
            rows[0] = {
                { T::body, "Water", { knob ("water", "Water"), knob ("dry", "Drying"), knob ("revive", "Reviving"), menu ("wake", "How it goes on when it wakes: where it stopped and late from there, where it stopped and hurrying after the present, or in the present") } },
                { T::back, "Skin", { knob ("radiation", "Radiation"), knob ("shield", "Shield") } },
                { T::sun, "Dry spells", { menu ("spell", "When it dries by itself: the last part of every beat, bar or bars"), knob ("spellPart", "Dry part") } } };
            rows[1] = {
                { T::mouth, "What it holds", { knob ("partials", "Partials"), knob ("present", "Present") } },
                { T::leg, "Its walk, asleep", { menu ("steps", "Its eight legs step over what it holds: at its own pace, or a footfall to each note"), knob ("pace", "Pace"), knob ("stride", "Stride") } },
                { T::claws, "Ground", { knob ("ground", "Softness") } } };
            stage.onHover = [this] (Part part) { hint (part); };
            help.setFont (font (11.0f)); help.setColour (juce::Label::textColourId, col::textDim); help.setJustificationType (juce::Justification::centredRight);
            help.setInterceptsMouseClicks (false, false); help.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (help);
            hint (Part::none);
            addMouseListener (&stage, true);            // it watches the pointer over the controls too
        }
        ~Panel() override { removeMouseListener (&stage); }

        void resized() override
        {
            stage.setBounds (getLocalBounds());
            stage.links.clear();
            for (int r = 0; r < 2; ++r)
            {
                static constexpr int knobW = 72, menuW = 148, inside = 6;
                auto wide = [] (juce::Component* c) { return dynamic_cast<juce::ComboBox*> (c) != nullptr ? menuW : knobW; };
                int need = 0;
                for (auto& grp : rows[r]) { for (auto* c : grp.items) need += wide (c); need += 2 * inside; }
                const int gap = r == 1 ? 14 : juce::jmax (4, (getWidth() - 24 - need) / juce::jmax (1, (int) rows[r].size() - 1));
                int x = 12;
                const int y = r == 0 ? 8 : getHeight() - Stage::rowHeight + 4;
                for (auto& grp : rows[r])
                {
                    int w = 2 * inside;
                    for (auto* c : grp.items) w += wide (c);
                    int at = x + inside;
                    for (auto* c : grp.items)
                    {
                        const int cw = wide (c);
                        if (cw == menuW) c->setBounds (at + 3, y + 46, cw - 8, 22); else c->setBounds (at + 1, y + 15, cw - 2, 84);
                        at += cw;
                    }
                    stage.links.push_back ({ grp.tie, { x, y, w, Stage::rowHeight - 12 }, r == 0, grp.title });
                    x += w + gap;
                }
            }
            help.setBounds (getWidth() - 372, getHeight() - 26, 360, 16);
        }

        Stage stage;

    private:
        struct Grp { Stage::Tie tie; juce::String title; std::vector<juce::Component*> items; };
        Processor& proc;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<Choice> menus;
        std::vector<Grp> rows[2];
        juce::Label help;

        void hint (Part part)
        {
            juce::String t = "Drag a part to set it, the moss to turn it";
            if (part == Stage::dropPart) t = "Pour it on: it goes on from where it was";
            else if (part == Stage::sunPart) t = "Hold it over: it dries, and time stops";
            else if (auto* id = Stage::controlFor (part))
                if (auto* p = proc.apvts.getParameter (id)) t = "Drag up or down: " + p->getName (40);
            help.setText (t, juce::dontSendNotification);
        }
    };
}
