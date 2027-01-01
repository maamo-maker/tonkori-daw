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

    The drawing is done on a thread of its own, twice over: a quick picture at once, so it follows the hand and the sound,
    and a fine one as soon as there is time, at the screen's full resolution. The moss gets finer pass by pass, the skin's
    detail is worked out once for all windows on a second thread. Each pose is kept while the window looks the same way, so
    a steady walk costs almost nothing after its first rounds; while the window cannot be seen, nothing is drawn. */

namespace tonkori::fx::milnesium3d
{
    /** What the sound is doing, written by the audio thread. */
    struct Live
    {
        std::atomic<bool> asleep { false }, walks { false };
        std::atomic<float> dryness { 0.0f }, pace { 1.0f }, lag { 0.0f }, round { 0.0f }, peak { 0.0f };
        std::atomic<int> hits { 0 };
    };

    /** What all of Milnesium's windows share, and is let go with the last of them: the moss, and the skin's detail, which is
        there roughly at once and in full a few seconds later. */
    class Kept : private juce::Thread
    {
    public:
        static std::shared_ptr<Kept> get()
        {
            static std::mutex door; static std::weak_ptr<Kept> there;
            const std::lock_guard<std::mutex> g (door);
            auto k = there.lock();
            if (k == nullptr) { k = std::make_shared<Kept>(); there = k; }
            return k;
        }
        Kept() : juce::Thread ("Milnesium's skin") { startThread (juce::Thread::Priority::low); }
        ~Kept() override { stop = true; signalThreadShouldExit(); stopThread (4000); }

        /** 0: nothing yet; 1: enough to draw; 2: the plump skin in full; 3: the dried one too. */
        int stage() const noexcept { return done.load(); }
        static constexpr int last = 3;
        std::shared_ptr<const Skins> skins() const { const std::lock_guard<std::mutex> g (lock); return worn; }
        std::shared_ptr<const Moss> moss() const { const std::lock_guard<std::mutex> g (lock); return grown; }

        /** How large the full maps are and how many passes the moss gets. (A test may ask for less.) */
        static std::atomic<float>& detail() { static std::atomic<float> d { 1.0f }; return d; }
        static std::atomic<int>& passes() { static std::atomic<int> n { 24 }; return n; }

    private:
        mutable std::mutex lock;
        std::shared_ptr<const Skins> worn; std::shared_ptr<const Moss> grown;
        std::atomic<int> done { 0 };
        std::atomic<bool> stop { false };

        void run() override
        {
            auto m = std::make_shared<Moss>(); m->grow();
            Skins s; s.bake (0.125f, &stop);
            for (int k = 1; k <= last && ! threadShouldExit(); ++k)
            {
                if (k > 1) s.bake (k - 2, detail().load(), &stop);
                if (threadShouldExit()) return;
                { const std::lock_guard<std::mutex> g (lock); worn = std::make_shared<Skins> (s); if (k == 1) grown = m; }
                done = k;
            }
        }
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
            stop = true; putDown = true;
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
        /** Whether what is shown is the finished picture: the fine kind of everything. */
        bool pictureReady() const
        {
            if (kept->stage() < Kept::last) return false;
            const std::lock_guard<std::mutex> g (lock);
            if (ground == nullptr || ground->serial != serial || ground->passes < Kept::passes().load()) return false;
            const auto f = frames.find (keyFor (pose)); if (f == frames.end() || ! f->second->fine || f->second->skin < Kept::last) return false;
            const int d = dropStep (waterShown); if (d == 0) return true;
            const auto w = drops.find (d);
            return w != drops.end() && w->second->fine && w->second->of == ground->id && (d >= wholeDrop || f->second->water == w->second->id);
        }
        /** The picture as it should be now, waited for (a test's, or a picture for the manual). */
        bool waitForPicture (int ms)
        {
            ask();
            const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
            while (juce::Time::getMillisecondCounter() < until)
            {
                if (pictureReady()) { shownKey = keyFor (pose); shownDrop = dropStep (waterShown); repaint(); return true; }
                if (! moving) patient = true;
                notify();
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
            const int x = (juce::roundToInt (at.x * f->scale) - f->x) / 2, y = (juce::roundToInt (at.y * f->scale) - f->y) / 2;
            return x >= 0 && y >= 0 && x < f->halfW && y < f->halfH ? (Part) f->part[(size_t) (y * f->halfW + x)] : Part::none;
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
        int pixelsOf (Part p) const { auto f = frameShown(); return f == nullptr ? 0 : 4 * (int) std::count (f->part.begin(), f->part.end(), (std::uint8_t) p); }
        const Pose& poseNow() const { return pose; }
        float waterNow() const { return waterShown; }
        int sparksNow() const { return (int) sparks.size(); }
        /** One step of the picture's clock (the timer's; a test's too). */
        void step (double seconds) { advance (seconds); }
        /** How many poses (each quick or fine), and how many grounds, have been drawn since the window opened. */
        int posesDrawn() const { return posesMade.load(); }
        int groundsDrawn() const { return groundsMade.load(); }

        std::function<void (Part)> onHover;

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const auto px = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
            if (std::abs (px - pixelScale) > 0.01f) { pixelScale = px; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Stage> (this)] { if (safe != nullptr) safe->ask(); }); }
            std::shared_ptr<const Ground> under; std::shared_ptr<const Water> water;
            {
                const std::lock_guard<std::mutex> l (lock);
                under = ground;
                if (auto it = drops.find (shownDrop); it != drops.end()) water = it->second;
            }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            if (under != nullptr) g.drawImageTransformed (under->image, juce::AffineTransform::scale (1.0f / under->scale));
            else g.fillAll (col::bg.darker (0.3f));
            auto lay = [&g] (const Water& w, const juce::Image& im) { g.setOpacity (1.0f); g.drawImageTransformed (im, juce::AffineTransform::translation ((float) w.x, (float) w.y).scaled (1.0f / w.scale)); };
            if (water != nullptr) lay (*water, water->behind);

            auto f = frameShown();
            if (f != nullptr)
            {
                const auto at = juce::AffineTransform::translation ((float) f->x, (float) f->y).scaled (1.0f / f->scale), half = juce::AffineTransform::scale (2.0f).translated ((float) f->x, (float) f->y).scaled (1.0f / f->scale);
                g.setOpacity (1.0f);
                g.drawImageTransformed (f->colour, at);
                // what is heard, in its belly
                if (glowShown > 0.01f)
                {
                    g.setColour ((live.asleep.load() ? juce::Colour (0xffffb14a) : juce::Colour (0xffc6ff6a)).withAlpha (juce::jmin (0.62f, glowShown)));
                    g.drawImageTransformed (f->glow, half, true);
                }
                if (hovered != Part::none && hovered < Part (50))
                {
                    if (f->lit != hovered) { f->lit = hovered; f->litImage = maskOf (*f, hovered); }
                    g.setColour (juce::Colours::white.withAlpha (0.20f));
                    g.drawImageTransformed (f->litImage, half, true);
                }
            }
            drawSparks (g);
            // (of an animal taller than its water, only what is under it is behind it)
            if (water != nullptr) lay (*water, f != nullptr && f->water == water->id ? f->front : water->front);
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
        static int nextId() { static std::atomic<int> n { 0 }; return ++n; }
        struct Ground { juce::Image image; float scale = 1.0f; int serial = 0, passes = 0, id = nextId(); };
        /** The water: the moss as it bends it, and what its near side mirrors. */
        struct Water { juce::Image behind, front; std::vector<float> near; int x = 0, y = 0, w = 0, h = 0; float scale = 1.0f; bool fine = false; int of = 0, id = nextId(); };        // of: the ground it was made from
        /** The animal in one pose. The part, the glow and how near it is are kept at half its size. */
        struct Frame
        {
            juce::Image colour, glow, front;
            mutable juce::Image litImage; mutable Part lit = Part::none;
            std::vector<std::uint8_t> part; std::vector<float> near;
            int x = 0, y = 0, w = 0, h = 0, halfW = 0, halfH = 0, skin = 0;
            bool fine = false; int water = 0, id = nextId();                         // water: the one that `front` was cut from
            float scale = 1.0f;
            Face face; Camera camera; V3 back, leg, claws;                      // where lines to it end
            juce::Point<float> at (V3 p) const { const auto q = camera.toScreen (p); return { q.x / scale, q.y / scale }; }
            size_t bytes() const { return (size_t) (w * h) * 4 + (size_t) (halfW * halfH) * 6 + (front.isValid() ? (size_t) (front.getWidth() * front.getHeight()) * 4 : 0); }
        };
        struct Ask { int serial = 0; bool turning = false; float scale = 1.0f; int width = 0, height = 0; View view; Look look; Pose pose; int drop = 0; };
        static constexpr int wholeDrop = 27;                                    // from this much of it on, the drop holds all of the animal

        Processor& proc;
        Live& live;
        mutable std::mutex lock;
        std::shared_ptr<const Ground> ground;                                   // guarded by lock, as the next four are
        std::map<std::uint64_t, std::shared_ptr<Frame>> frames;
        std::vector<std::uint64_t> madeInOrder;
        std::map<int, std::shared_ptr<const Water>> drops; std::vector<int> dropsInOrder;
        juce::Image dropTool, sunTool;
        Ask wanted;
        std::shared_ptr<Kept> kept = Kept::get();
        mutable std::shared_ptr<Frame> last;                                    // the message thread's: what is shown while the next is drawn
        std::atomic<int> posesMade { 0 }, groundsMade { 0 };
        std::atomic<bool> stop { false }, putDown { false }, patient { false };  // putDown: leave the fine work, something is needed at once; patient: nothing has moved for a moment
        int serial = 0, shownDrop = 0;
        std::uint64_t shownKey = 0, keyAsked = 0; int dropAsked = -1;
        float pixelScale = 2.0f;
        Look lookAsked; View viewAsked; juce::Point<int> sizeAsked; bool turningAsked = false; float scaleAsked = 0.0f; int skinAsked = 0; double poseSince = 0.0;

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
            add (p.stride, 2.0f, 2); add (steps (p) ? p.round : 0.0f, 32.0f, 32); add (p.breath + 1.0f, 3.0f, 6);
            return k + 1;
        }
        static Pose rounded (const Pose& p)
        {
            Pose q = p;
            auto r = [] (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; };
            q.dry = r (p.dry, 14.0f); q.legsOut = r (p.legsOut, 6.0f); q.shut = r (p.shut, 3.0f); q.headYaw = r (p.headYaw + 0.8f, 16.0f) - 0.8f; q.headPitch = r (p.headPitch + 0.4f, 14.0f) - 0.4f;
            q.stride = r (p.stride, 2.0f); q.round = steps (p) ? r (p.round, 32.0f) : 0.0f; q.breath = r (p.breath + 1.0f, 3.0f) - 1.0f;
            return q;
        }
        static int dropStep (float water) { return juce::roundToInt (juce::jlimit (0.0f, 1.0f, water) * 28.0f); }

        /** Tells the thread what is wanted now. */
        void ask()
        {
            if (getWidth() < 8 || getHeight() < 8) return;
            const auto look = lookNow(); const auto view = viewNow();
            const bool turning = moving;
            const float scale = juce::jlimit (1.0f, 2.0f, pixelScale);
            auto same = [] (V3 a, V3 b) { return length (a - b) < 1.0e-5f; };
            const juce::Point<int> size (getWidth(), getHeight());
            const bool fresh = serial == 0 || size != sizeAsked || turning != turningAsked || scale != scaleAsked || look.light != lookAsked.light || ! same (look.high, lookAsked.high) || ! same (look.low, lookAsked.low) || ! same (look.ground, lookAsked.ground)
                            || view.yaw != viewAsked.yaw || view.pitch != viewAsked.pitch;
            if (fresh) { ++serial; sizeAsked = size; turningAsked = turning; scaleAsked = scale; lookAsked = look; viewAsked = view; }
            const auto key = keyFor (pose); const int drop = dropStep (waterShown);
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (fresh || key != keyAsked || drop != dropAsked) { poseSince = now; patient = false; }
            // (nothing has moved for a moment: time for the fine pictures)
            const bool rested = ! patient.load() && now - poseSince > 140.0;
            if (rested) patient = true;
            if (! fresh && key == keyAsked && drop == dropAsked)
            {
                if (rested || kept->stage() != skinAsked) { skinAsked = kept->stage(); notify(); }
                return;
            }
            keyAsked = key; dropAsked = drop;
            bool missing = fresh;
            {
                const std::lock_guard<std::mutex> g (lock);
                wanted = { serial, turning, scale, size.x, size.y, view, look, rounded (pose), drop };
                missing = missing || frames.count (key) == 0 || (drop > 0 && drops.count (drop) == 0);
            }
            if (missing) putDown = true;
            notify();
        }

        //==============================================================================
        void run() override
        {
            while (kept->stage() == 0) { if (threadShouldExit()) return; wait (5); }
            Renderer body, careful; Scenery moss;
            body.stop = &stop; careful.stop = &putDown; moss.moss = kept->moss();
            Picture a, s, t; Canvas full, half;
            int drawn = 0;
            bool begun = false;                                 // the fine moss of this view
            while (! threadShouldExit())
            {
                putDown = stop.load();
                Ask k; std::shared_ptr<Frame> f; std::shared_ptr<const Water> water; std::shared_ptr<const Ground> under;
                { const std::lock_guard<std::mutex> g (lock); k = wanted; }
                if (k.serial == 0) { wait (-1); continue; }
                const auto key = keyFor (k.pose); const int skin = kept->stage();
                const auto w = [&] (float scale) { return juce::roundToInt ((float) k.width * scale); }; const auto h = [&] (float scale) { return juce::roundToInt ((float) k.height * scale); };
                const float mossScale = juce::jmin (1.5f, k.scale), quickScale = k.turning ? 0.75f : juce::jmin (1.5f, k.scale);
                body.skins = careful.skins = kept->skins();

                // ---- 1. a new view: all of it at once, roughly
                if (k.serial != drawn)
                {
                    moss.stop = &stop;
                    moss.begin (k.view, w (0.5f), h (0.5f), k.look, true); moss.pass(); moss.settle (full);
                    auto g = std::make_shared<Ground>();
                    Scenery::show (full, s);
                    g->scale = 0.5f; g->serial = k.serial; g->image = asImage (s, { 0, 0, s.w, s.h });
                    f = drawFrame (body, a, k, quickScale, quick, skin);
                    if (threadShouldExit()) return;
                    auto d = k.drop > 0 ? drawWater (s, t, k, full, 0.5f, false, *g) : nullptr;
                    if (d != nullptr) wet (*f, *d, k.drop);
                    juce::Image one, two;
                    if (! sunTool.isValid() || k.look.light != toolsLight) { toolsLight = k.look.light; Tools::drop (s, 140, k.look); one = asImage (s, { 0, 0, s.w, s.h }); Tools::sun (s, 220); two = asImage (s, { 0, 0, s.w, s.h }); }
                    if (threadShouldExit()) return;
                    {
                        const std::lock_guard<std::mutex> l (lock);
                        ground = g; frames.clear(); madeInOrder.clear(); drops.clear(); dropsInOrder.clear();
                        keep (key, f); if (d != nullptr) keep (k.drop, d);
                        if (one.isValid()) { dropTool = one; sunTool = two; }
                    }
                    drawn = k.serial; begun = false; half.passes = -1; ++groundsMade; ++posesMade;
                    triggerAsyncUpdate();
                    continue;
                }
                {
                    const std::lock_guard<std::mutex> l (lock);
                    under = ground;
                    if (auto it = frames.find (key); it != frames.end()) f = it->second;
                    if (auto it = drops.find (k.drop); it != drops.end()) water = it->second;
                }
                // ---- 2. a pose or a drop that is not there yet: quickly
                if (f == nullptr)
                {
                    f = drawFrame (body, a, k, quickScale, quick, skin);
                    if (threadShouldExit()) return;
                    if (water != nullptr) wet (*f, *water, k.drop);
                    { const std::lock_guard<std::mutex> l (lock); keep (key, f); }
                    ++posesMade; triggerAsyncUpdate(); continue;
                }
                if (water == nullptr && k.drop > 0)
                {
                    if (half.w != w (0.5f) || full.passes != half.passes) shrink (full, half, w (0.5f), h (0.5f));
                    auto d = drawWater (s, t, k, half, 0.5f, false, *under);
                    if (threadShouldExit()) return;
                    { const std::lock_guard<std::mutex> l (lock); keep (k.drop, d); }
                    triggerAsyncUpdate(); continue;
                }
                // (a frame whose water has changed is cut anew: a copy, for the window may be painting the old one)
                if (water != nullptr && k.drop < wholeDrop && f->water != water->id)
                {
                    auto n = std::make_shared<Frame> (*f); n->id = nextId(); wet (*n, *water, k.drop);
                    { const std::lock_guard<std::mutex> l (lock); keep (key, n); }
                    triggerAsyncUpdate(); continue;
                }
                if (k.turning) { wait (-1); continue; }

                // ---- 3. and when there is time, finely: the animal, then the moss pass by pass, and the water with it
                const bool again = seen (key), time = patient.load() || again;
                if (time && (! f->fine || f->skin < skin))
                {
                    auto n = drawFrame (careful, a, k, steps (k.pose) ? juce::jmin (1.6f, k.scale) : k.scale, fine, skin);       // (a walk is many pictures: a little smaller)
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    if (water != nullptr) wet (*n, *water, k.drop);
                    { const std::lock_guard<std::mutex> l (lock); keep (key, n); }
                    ++posesMade; triggerAsyncUpdate(); continue;
                }
                const int passes = juce::jmax (1, Kept::passes().load());
                if (! begun) { moss.stop = &putDown; moss.begin (k.view, w (mossScale), h (mossScale), k.look, false); begun = true; }
                if (moss.passes() < passes)
                {
                    moss.pass();
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    if (const int n = moss.passes(); n == 1 || n == 4 || n == 10 || n >= passes)
                    {
                        moss.settle (full); Scenery::show (full, s);
                        auto g = std::make_shared<Ground>();
                        g->scale = mossScale; g->serial = k.serial; g->passes = n; g->image = asImage (s, { 0, 0, s.w, s.h });
                        { const std::lock_guard<std::mutex> l (lock); ground = g; }
                        triggerAsyncUpdate();
                    }
                    continue;
                }
                if (patient.load() && water != nullptr && (! water->fine || water->of != under->id))
                {
                    auto d = drawWater (s, t, k, full, mossScale, true, *under);
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    { const std::lock_guard<std::mutex> l (lock); keep (k.drop, d); }
                    triggerAsyncUpdate(); continue;
                }
                wait (-1);
            }
        }
        bool toolsLight = false;
        std::map<std::uint64_t, int> asked;                     // the drawing thread's: how often a pose has come round
        std::uint64_t askedLast = 0;
        /** Whether this pose has come round before (a walk's do): then its fine picture is worth the time. */
        bool seen (std::uint64_t key)
        {
            if (key != askedLast) { askedLast = key; if (asked.size() > 600) asked.clear(); ++asked[key]; }
            return asked[key] >= 2;
        }
        /** (with the lock) At most so many bytes of poses are kept, the newest. */
        void keep (std::uint64_t key, std::shared_ptr<Frame> f)
        {
            if (frames.count (key) == 0) madeInOrder.push_back (key);
            frames[key] = std::move (f);
            size_t all = 0; for (auto& q : frames) all += q.second->bytes();
            while (all > (size_t) 170 * 1024 * 1024 && madeInOrder.size() > 40)
            {
                const auto old = madeInOrder.front(); madeInOrder.erase (madeInOrder.begin());
                if (old == key) { madeInOrder.push_back (old); continue; }
                all -= frames[old]->bytes(); frames.erase (old);
            }
        }
        /** (with the lock) */
        void keep (int step, std::shared_ptr<const Water> d)
        {
            dropsInOrder.erase (std::remove (dropsInOrder.begin(), dropsInOrder.end(), step), dropsInOrder.end());
            dropsInOrder.push_back (step); drops[step] = std::move (d);
            if (dropsInOrder.size() > 7) { drops.erase (dropsInOrder.front()); dropsInOrder.erase (dropsInOrder.begin()); }
        }
        static void shrink (const Canvas& from, Canvas& to, int w, int h)
        {
            to.size (w, h); to.passes = from.passes;
            const float kx = (float) from.w / (float) w, ky = (float) from.h / (float) h;
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) to.c[(size_t) (y * w + x)] = (from.at (((float) x + 0.3f) * kx, ((float) y + 0.3f) * ky) + from.at (((float) x + 0.7f) * kx, ((float) y + 0.7f) * ky)) * 0.5f;
        }
        std::shared_ptr<Frame> drawFrame (Renderer& r, Picture& p, const Ask& k, float scale, const Quality& q, int skin) const
        {
            const int w = juce::roundToInt ((float) k.width * scale), h = juce::roundToInt ((float) k.height * scale);
            r.setView (k.view, w, h);
            r.setPose (k.pose, q);
            if (p.w != w || p.h != h) p.size (w, h);
            const auto box = r.extent();
            auto f = std::make_shared<Frame>();
            if (r.stopped()) return f;
            r.draw (p, box, k.look);
            f->x = box.x0; f->y = box.y0; f->w = juce::jmax (0, box.x1 - box.x0); f->h = juce::jmax (0, box.y1 - box.y0); f->scale = scale; f->fine = q.over > 1; f->skin = skin;
            f->halfW = (f->w + 1) / 2; f->halfH = (f->h + 1) / 2;
            f->colour = asImage (p, box);
            f->glow = juce::Image (juce::Image::SingleChannel, juce::jmax (1, f->halfW), juce::jmax (1, f->halfH), true, juce::SoftwareImageType());
            f->part.resize ((size_t) (f->halfW * f->halfH)); f->near.resize (f->part.size());
            juce::Image::BitmapData d (f->glow, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < f->halfH; ++y)
                for (int x = 0; x < f->halfW; ++x)
                {
                    const auto i = (size_t) ((juce::jmin (f->h - 1, y * 2 + 1) + box.y0) * p.w + juce::jmin (f->w - 1, x * 2 + 1) + box.x0), o = (size_t) (y * f->halfW + x);
                    f->part[o] = p.part[i]; f->near[o] = p.near[i];
                    *d.getPixelPointer (x, y) = p.glow[i];
                }
            f->face = r.faceNow(); f->camera = Camera (k.view, w, h);
            // where the lines to it end: on the side that is nearer
            const Trunk body (k.pose);
            const float near = f->camera.eye.z < 0 ? -1.0f : 1.0f;
            f->back = body.line (0.70f) + V3 { 0.0f, 0.94f * body.fat, 0.0f };
            f->leg = mix (V3 { body.x0 + body.len * 0.735f, body.high - 0.6f * body.fat, near * 1.05f }, V3 { body.x0 + body.len * 0.735f + 0.10f, 0.62f, near * 1.40f }, k.pose.legsOut);
            f->claws = mix (V3 { body.x0 + body.len * 0.245f, 0.10f, near * 1.0f }, V3 { body.x0 + body.len * 0.245f + 0.12f, 0.12f, near * 1.72f }, k.pose.legsOut);
            return f;
        }
        std::shared_ptr<const Water> drawWater (Picture& behind, Picture& front, const Ask& k, const Canvas& from, float scale, bool fine_, const Ground& of) const
        {
            Scenery::drawDrop (behind, front, (float) k.drop / 28.0f, k.view, from, k.look, fine_ ? &putDown : &stop);
            auto o = std::make_shared<Water>();
            o->scale = scale; o->fine = fine_; o->of = of.id;
            // only as much of the picture as it covers
            Box b { front.w, front.h, 0, 0 };
            for (int y = 0; y < front.h; ++y) for (int x = 0; x < front.w; ++x) if (const auto i = (size_t) (y * front.w + x); (front.argb[i] | behind.argb[i]) != 0) { b.x0 = juce::jmin (b.x0, x); b.x1 = juce::jmax (b.x1, x + 1); b.y0 = juce::jmin (b.y0, y); b.y1 = juce::jmax (b.y1, y + 1); }
            if (b.empty()) b = { 0, 0, 1, 1 };
            o->x = b.x0; o->y = b.y0; o->w = b.x1 - b.x0; o->h = b.y1 - b.y0;
            o->behind = asImage (behind, b); o->front = asImage (front, b);
            o->near.resize ((size_t) (o->w * o->h));
            for (int y = 0; y < o->h; ++y) std::copy_n (front.near.begin() + (std::ptrdiff_t) ((y + b.y0) * front.w + b.x0), o->w, o->near.begin() + (std::ptrdiff_t) (y * o->w));
            return o;
        }
        /** The water in front of this pose: gone where the animal stands out of it. */
        static void wet (Frame& f, const Water& w, int step)
        {
            f.water = w.id;
            if (step >= wholeDrop || f.halfW < 1) { f.front = w.front; return; }
            f.front = w.front.createCopy();
            juce::Image::BitmapData d (f.front, juce::Image::BitmapData::readWrite);
            const float to = f.scale / w.scale * 0.5f;
            auto at = [&] (int x, int y) { return x < 0 || y < 0 || x >= f.halfW || y >= f.halfH ? 0.0f : f.near[(size_t) (y * f.halfW + x)]; };
            for (int y = 0; y < w.h; ++y)
                for (int x = 0; x < w.w; ++x)
                {
                    const float n = w.near[(size_t) (y * w.w + x)];
                    if (n <= 0.0f) continue;
                    const float fx = ((float) (x + w.x) + 0.5f) * to - (float) f.x * 0.5f - 0.5f, fy = ((float) (y + w.y) + 0.5f) * to - (float) f.y * 0.5f - 0.5f;
                    const int i = (int) std::floor (fx), j = (int) std::floor (fy); const float u = fx - (float) i, v = fy - (float) j;
                    auto out = [&] (int p, int q) { return at (p, q) > n ? 1.0f : 0.0f; };
                    const float share = mix (mix (out (i, j), out (i + 1, j), u), mix (out (i, j + 1), out (i + 1, j + 1), u), v);
                    if (share <= 0.0f) continue;
                    auto* px = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y));
                    px->multiplyAlpha (1.0f - share);
                }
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
            juce::Image im (juce::Image::SingleChannel, juce::jmax (1, f.halfW), juce::jmax (1, f.halfH), true, juce::SoftwareImageType());
            juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            auto alike = [which] (Part p) { return p == which || (which == Part::eyes && p == Part::head) || (which == Part::head && p == Part::eyes); };
            for (int y = 0; y < f.halfH; ++y) for (int x = 0; x < f.halfW; ++x) if (alike ((Part) f.part[(size_t) (y * f.halfW + x)])) *d.getPixelPointer (x, y) = 255;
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
            bool changed = false, moved = false;
            {
                const std::lock_guard<std::mutex> l (lock);
                // (while poses are asked for faster than they are drawn, the one drawn last is shown)
                const auto to = frames.count (key) != 0 ? key : (madeInOrder.empty() ? shownKey : madeInOrder.back());
                shownKey = to;
                shownDrop = drop == 0 ? 0 : (drops.count (drop) != 0 ? drop : (drops.count (shownDrop) != 0 || dropsInOrder.empty() ? shownDrop : dropsInOrder.back()));
                const int g = ground != nullptr ? ground->id : 0, w = drops.count (shownDrop) != 0 ? drops[shownDrop]->id : 0, f = frames.count (to) != 0 ? frames[to]->id : 0;
                changed = g != groundShown || w != waterPictureShown; moved = f != framePictureShown;
                groundShown = g; waterPictureShown = w; framePictureShown = f;
            }
            if (changed) repaint();
            else if (moved) repaint (animalArea());
        }
        int groundShown = 0, waterPictureShown = 0, framePictureShown = 0;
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
            float toYaw = still || strideNow > 0.3f ? homeYaw : homeYaw + glance, toPitch = 0.0f;       // (its head keeps still as it ambles, so each round of its walk is the same pictures)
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
                if (auto f = frameShown(); f != nullptr && f->halfW > 0 && sparks.size() < 12)
                    for (int k = 0; k < 40; ++k)
                    {
                        const int x = random.nextInt (f->halfW), y = random.nextInt (f->halfH);
                        const auto q = (Part) f->part[(size_t) (y * f->halfW + x)];
                        if (q == Part::body || q == Part::legs) { sparks.push_back ({ { (float) (x * 2 + 1 + f->x) / f->scale, (float) (y * 2 + 1 + f->y) / f->scale }, 0.0f, random.nextBool() }); break; }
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
                // (a z in strokes: part of the picture, which comes and goes with its bubble. A word has to be readable whenever it is there)
                const float z = 0.30f * r; juce::Path zed;
                zed.startNewSubPath (at.x - z, at.y - z); zed.lineTo (at.x + z, at.y - z); zed.lineTo (at.x - z, at.y + z); zed.lineTo (at.x + z, at.y + z);
                g.strokePath (zed, juce::PathStrokeType (0.17f * r, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
            }
        }

        void drawVeils (juce::Graphics& g) const
        {
            const auto c = col::lightTheme ? col::bg : col::bg.darker (0.5f);
            const float h = (float) rowHeight + 26.0f, w = (float) getWidth(), bottom = (float) getHeight();
            auto veil = [&] (float from0, float to, float middle, float there, juce::Rectangle<float> r)
            {
                juce::ColourGradient v (c.withAlpha (0.92f), 0, from0, c.withAlpha (0.0f), 0, to, false);
                v.addColour (middle, c.withAlpha (there));
                g.setGradientFill (v);
                g.fillRect (r);
            };
            veil (0.0f, h, 0.55f, 0.78f, { 0, 0, w, h });
            veil (bottom, bottom - h - 26.0f, 0.68f, col::lightTheme ? 0.80f : 0.86f, { 0, bottom - h - 26.0f, w, h + 26.0f });        // (the moss under the titles there is bright)
        }

        /** The drop and the sun, and how it is. */
        void drawTools (juce::Graphics& g) const
        {
            const auto ink = col::lightTheme ? col::text : juce::Colours::white;
            juce::Image one, two;
            { const std::lock_guard<std::mutex> l (lock); one = dropTool; two = sunTool; }
            auto put = [&g] (const juce::Image& im, juce::Point<float> at, float size, float turn)
            {
                if (! im.isValid()) return;
                const float k = size / (float) im.getWidth();
                g.setOpacity (1.0f);
                g.drawImageTransformed (im, juce::AffineTransform::translation (-0.5f * (float) im.getWidth(), -0.5f * (float) im.getHeight()).scaled (k).rotated (turn).translated (at));
            };
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            {
                const auto c = sunAt(); const float r = 46.0f;
                juce::ColourGradient halo (juce::Colour (0xffffc24a).withAlpha (asleepShown ? 0.42f : 0.16f), c.x, c.y, juce::Colour (0x00ffc24a), c.x + r, c.y, true);
                g.setGradientFill (halo); g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
                put (two, c, hovered == sunPart ? 98.0f : 88.0f, tonkori::ui::motion::reduced() ? 0.0f : (float) clock * 0.06f);
            }
            put (one, dropAt(), hovered == dropPart ? 62.0f : 56.0f, 0.0f);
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
