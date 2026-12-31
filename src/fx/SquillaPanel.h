#pragma once

#include "FxUI.h"
#include "SquillaRender.h"
#include <map>
#include <mutex>

/*  Squilla's window: the animal itself, in three dimensions (SquillaModel.h, SquillaRender.h), with its controls round it,
    each tied by a line to the part of the body it belongs to.

    What a person can do with it:
      - take hold of a part and drag up or down: the club is Strike, its spring is Load, the antennal scales Fluoresce,
        the carapace Rumble, the abdomen's segments the Helicoid's layers, the tail the Ceiling, the bubble its own size;
      - drag the water to turn the animal; double-click the water to turn it back;
      - and turn every control with a knob or a menu, as in any other window.

    What it shows of the sound: the spring glows and the arm draws tight as it loads; each hit throws the club, as far as
    the spring was full; the bubble swells and collapses where the club lands; the carapace glows with the low voice; one
    band of the abdomen is lit for each layer; the tail lights as the ceiling takes the peaks down. The eyes, each on its
    own as in life, watch the pointer.

    The drawing is done on a thread of its own, twice over: a quick picture at once, so it follows the hand and the sound,
    and a fine one as soon as there is time. The sea floor gets finer pass by pass. A picture of the still body is kept, and
    each place the moving parts have been in, so while music plays almost nothing is drawn anew; while the window cannot be
    seen, nothing is. */

namespace tonkori::fx::squilla3d
{
    /** What the sound is doing, written by the audio thread. */
    struct Live
    {
        std::atomic<int> hits { 0 };
        std::atomic<float> spring { 1.0f }, energy { 0.0f }, voice { 0.0f }, takenDb { 0.0f };
    };

    /** Waits for a door, or until told to stop. */
    inline bool enter (std::mutex& door, const std::atomic<bool>* stop)
    {
        while (! door.try_lock()) { if (stop != nullptr && stop->load()) return false; juce::Thread::sleep (2); }
        return true;
    }
    /** The animal, made once for each way it strikes, by whoever asks first. (`stop`: a window that closes meanwhile gets
        nothing, and waits for nothing.) */
    inline const Mesh* meshFor (bool spearer, const std::atomic<bool>* stop = nullptr)
    {
        static std::mutex door; static std::unique_ptr<const Mesh> made[2];
        if (! enter (door, stop)) return nullptr;
        const std::lock_guard<std::mutex> g (door, std::adopt_lock);
        auto& k = made[spearer ? 1 : 0];
        if (k == nullptr)
        {
            auto m = std::make_unique<Mesh> (build (spearer));
            Renderer::hideFromSky (*m, build (spearer, 0.7f), stop);
            if (stop != nullptr && stop->load()) return nullptr;
            k = std::move (m);
        }
        return k.get();
    }
    /** The sea floor's things, made once for all of Squilla's windows and let go with the last. */
    inline std::shared_ptr<const Sea> seaForAll (const std::atomic<bool>* stop = nullptr)
    {
        static std::mutex door; static std::weak_ptr<const Sea> there;
        if (! enter (door, stop)) return nullptr;
        const std::lock_guard<std::mutex> g (door, std::adopt_lock);
        auto k = there.lock();
        if (k == nullptr)
        {
            auto made = std::make_shared<Sea>(); made->make (stop);
            if (stop != nullptr && stop->load()) return nullptr;
            k = made; there = k;
        }
        return k;
    }
    /** How many passes the sea floor gets. (A test may ask for less.) */
    inline std::atomic<int>& floorPasses() { static std::atomic<int> n { 24 }; return n; }

    //==============================================================================
    class Stage : public juce::Component, private juce::Thread, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        enum Group { armLeftG, armRightG, eyeLeftG, eyeRightG, feelersG, groups };

        Stage (Processor& p, Live& l) : juce::Thread ("Squilla's picture"), proc (p), live (l)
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
        struct Link { Part part; const char* id; juce::Rectangle<int> box; bool above; juce::String title; };
        std::vector<Link> links;

        /** Whether what is asked for has been drawn, the still body and everything that moves (at any fineness). */
        bool pictureReady() const
        {
            auto s = scene();
            if (s == nullptr || s->serial != serial) return false;
            const std::lock_guard<std::mutex> g (lock);
            for (int k = 0; k < groups; ++k) if (s->sprites[k].count (keyFor ((Group) k, pose)) == 0) return false;
            return true;
        }
        /** Whether what is shown is the finished picture: the fine kind of everything. */
        bool finished() const
        {
            auto s = scene();
            if (s == nullptr || ! s->fine || ! pictureReady()) return false;
            const std::lock_guard<std::mutex> g (lock);
            if (floor == nullptr || floor->serial != serial || floor->passes < floorPasses().load()) return false;
            for (int k = 0; k < groups; ++k) if (auto it = s->sprites[k].find (keyFor ((Group) k, pose)); it == s->sprites[k].end() || ! it->second->fine) return false;
            return true;
        }
        /** The picture as it should be now, waited for (a test's, or a picture for the manual). */
        bool waitForPicture (int ms)
        {
            ask();
            const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
            while (juce::Time::getMillisecondCounter() < until)
            {
                if (finished()) { repaint(); return true; }
                if (! moving) patient = true;
                notify();
                juce::Thread::sleep (5);
            }
            return false;
        }

        /** Turned by hand (radians); 0 and 0 is how the window opens. */
        void turnTo (float yaw, float pitch) { turnYaw = yaw; turnPitch = juce::jlimit (-0.22f, 1.15f, pitch); moving = true; settle = 6; ask(); }
        float yawNow() const { return turnYaw; }

        /** The part of the body at a place in the window. */
        Part partAt (juce::Point<float> at) const
        {
            auto s = scene();
            if (s == nullptr) return Part::none;
            if (bubbleShown() && bubblePlace (*s).getDistanceFrom (at) < juce::jmax (9.0f, bubbleRadius() + 3.0f)) return bubblePart;
            const int x = juce::roundToInt (at.x * s->scale), y = juce::roundToInt (at.y * s->scale);
            for (int k = (int) s->order.size(); --k >= 0;)
                if (auto sp = shown (*s, s->order[(size_t) k]))
                {
                    const int i = x - sp->x, j = y - sp->y;
                    if (i >= 0 && j >= 0 && i < sp->w && j < sp->h)
                        if (const auto q = sp->part[(size_t) (j * sp->w + i)]; q != 0) return (Part) q;
                }
            return x >= 0 && y >= 0 && x < s->w && y < s->h ? (Part) s->part[(size_t) (y * s->w + x)] : Part::none;
        }
        static constexpr Part bubblePart = (Part) 100;

        /** The parameter a part is, or nullptr for one that is none (the eyes; the thorax). */
        static const char* controlFor (Part p)
        {
            switch (p)
            {
                case Part::club:                        return "strike";
                case Part::merus: case Part::saddle:    return "load";
                case Part::scales:                      return "fluoresce";
                case Part::carapace:                    return "rumble";
                case Part::abdomen:                     return "layers";
                case Part::telson: case Part::uropods:  return "ceiling";
                case bubblePart:                        return "bubble";
                default:                                return nullptr;
            }
        }
        /** For the self-test: a place in the window where this part shows, or (-1, -1). */
        juce::Point<float> placeOf (Part p) const
        {
            if (p == bubblePart) { auto s = scene(); return s != nullptr && bubbleShown() ? bubblePlace (*s) : juce::Point<float> (-1, -1); }
            juce::Point<double> sum; int n = 0;
            for (int y = 2; y < getHeight(); y += 4) for (int x = 2; x < getWidth(); x += 4) if (partAt ({ (float) x, (float) y }) == p) { sum += juce::Point<double> (x, y); ++n; }
            if (n == 0) return { -1, -1 };
            const auto mid = (sum / (double) n).toFloat();
            juce::Point<float> best { -1, -1 };
            for (int y = 2; y < getHeight(); y += 4) for (int x = 2; x < getWidth(); x += 4)
                if (const juce::Point<float> q ((float) x, (float) y); partAt (q) == p && (best.x < 0 || q.getDistanceFrom (mid) < best.getDistanceFrom (mid))) best = q;
            return best;
        }
        int pixelsOf (Part p) const { auto s = scene(); return s == nullptr ? 0 : (int) std::count (s->part.begin(), s->part.end(), (std::uint8_t) p); }
        float strikeShown() const { return pose.strikeLeft + pose.strikeRight; }
        float cockShown() const { return pose.cock; }
        /** One step of the picture's clock (the timer's; a test's too). */
        void step (double seconds) { advance (seconds); }
        /** How many pictures of the body, and of an arm, have been drawn since the window opened. */
        int bodiesDrawn() const { return bodies.load(); }
        int armsDrawn() const { return arms.load(); }

        std::function<void (Part)> onHover;

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const auto px = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
            if (std::abs (px - pixelScale) > 0.01f) { pixelScale = px; askLater(); }
            auto s = scene();
            if (s == nullptr)
            {
                const auto l = lookNow();
                auto c = [] (V3 v) { return juce::Colour (Renderer::pack (v, 1.0f, 0, 0)); };
                g.setGradientFill (juce::ColourGradient (c (l.waterHigh * 0.7f), 0, 0, c (l.waterLow), 0, (float) getHeight(), false));
                g.fillAll();
                return;
            }
            const float k = 1.0f / s->scale;
            const auto fit = juce::AffineTransform::scale (k);
            {
                std::shared_ptr<const Floor> f;
                { const std::lock_guard<std::mutex> l (lock); f = floor; }
                if (f != nullptr) { g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImageTransformed (f->image, juce::AffineTransform::scale (1.0f / f->scale)); }
            }
            g.setImageResamplingQuality (std::abs (px * k - 1.0f) < 0.01f ? juce::Graphics::lowResamplingQuality : juce::Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImageTransformed (s->colour, fit);

            // the parts that are lit
            auto glow = [&] (const Mask& m, juce::Colour c, float level, int ox = 0, int oy = 0)
            {
                if (level < 0.01f || ! m.image.isValid()) return;
                g.setColour (c.withAlpha (juce::jmin (0.85f, level)));
                g.drawImageTransformed (m.image, juce::AffineTransform::translation ((float) (m.x + ox), (float) (m.y + oy)).followedBy (fit), true);
            };
            const auto hot = [&] (Part p) { return hovered == p ? 0.30f : 0.0f; };
            const auto ink = juce::Colours::white;
            glow (s->masks[glowScales], juce::Colour (0xffa8ff5c), 0.80f * value ("fluoresce"));
            glow (s->masks[glowScales], ink, hot (Part::scales));
            glow (s->masks[glowCarapace], juce::Colour (0xffff7a4a), 0.75f * voiceShown);
            glow (s->masks[glowCarapace], ink, hot (Part::carapace) * 0.7f);
            for (int b = 0; b < 12; ++b)
            {
                glow (s->masks[(size_t) (glowBand0 + b)], juce::Colour (0xff7fe6ff), 0.62f * juce::jlimit (0.0f, 1.0f, layersShown - (float) b));
                glow (s->masks[(size_t) (glowBand0 + b)], ink, hot (Part::abdomen) * 0.6f);
            }
            glow (s->masks[glowTelson], juce::Colour (0xffff5a3c), juce::jlimit (0.0f, 0.8f, takenShown / 6.0f));
            glow (s->masks[glowTelson], ink, juce::jmax (hot (Part::telson), hot (Part::uropods)));

            const float strike = juce::jmax (pose.strikeLeft, pose.strikeRight);
            for (auto which : s->order)
                if (auto sp = shown (*s, which))
                {
                    const auto at = juce::AffineTransform::translation ((float) sp->x, (float) sp->y).followedBy (fit);
                    g.setOpacity (1.0f);
                    g.drawImageTransformed (sp->colour, at);
                    if (which == armLeftG || which == armRightG)
                    {
                        glow (sp->saddle, juce::Colour (0xffffb43c), 0.80f * pose.cock * pose.cock * (1.0f - strike), sp->x, sp->y);
                        glow (sp->saddle, ink, juce::jmax (hot (Part::saddle), hot (Part::merus)) * 1.4f, sp->x, sp->y);
                        if (which == nearArm (*s)) glow (sp->club, juce::Colour (0xfffff0d0), 0.75f * flash, sp->x, sp->y);
                        glow (sp->club, ink, hot (Part::club), sp->x, sp->y);
                    }
                }

            drawBubble (g, *s);
            drawVeils (g);
            drawLinks (g, *s);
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
            if (auto* id = controlFor (held))
                if (auto* p = proc.apvts.getParameter (id)) { heldParam = p; from = p->getValue(); dragged = 0.0f; p->beginChangeGesture(); }
            lastY = e.position.y;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (heldParam != nullptr)
            {
                dragged += (lastY - e.position.y) / (e.mods.isCommandDown() || e.mods.isCtrlDown() ? 1500.0f : 220.0f);
                lastY = e.position.y;
                heldParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from + dragged));
                repaint();
                return;
            }
            turnTo (turnFrom.x + (float) e.getDistanceFromDragStartX() * 0.0095f, turnFrom.y + (float) e.getDistanceFromDragStartY() * 0.0075f);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (heldParam != nullptr) heldParam->endChangeGesture();
            heldParam = nullptr; held = Part::none;
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (auto* id = controlFor (partAt (e.position)))
            {
                if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
            }
            else goHome = true;
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.originalComponent != this) return;
            if (auto* id = controlFor (partAt (e.position)))
                if (auto* p = proc.apvts.getParameter (id))
                {
                    const float stepped = p->isDiscrete() || juce::String (id) == "layers" ? (w.deltaY > 0 ? 1.0f / 12.0f : -1.0f / 12.0f) : w.deltaY * 0.25f;
                    p->beginChangeGesture(); p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->getValue() + stepped)); p->endChangeGesture();
                }
        }

    private:
        //==============================================================================
        struct Mask { juce::Image image; int x = 0, y = 0; };
        /** One group of moving parts in one place. */
        struct Sprite
        {
            juce::Image colour;
            Mask saddle, club;
            int x = 0, y = 0, w = 0, h = 0;
            std::vector<std::uint8_t> part;
            Pose pose;                                              // what was drawn, so a line to it ends on it
            bool fine = false;
        };
        /** Everything drawn for one way of looking at the animal. */
        struct Scene
        {
            int serial = 0, w = 0, h = 0;
            float scale = 1.0f;                                     // pixels here to a point of the window
            bool fine = false, spearer = false;
            View view;
            juce::Image colour;
            std::vector<std::uint8_t> part;
            std::array<Mask, glows> masks;
            Picture picture;                                        // kept for its distances
            std::vector<Group> order;                               // the moving groups, the furthest first
            std::map<int, std::shared_ptr<const Sprite>> sprites[groups];   // guarded by lock
            Camera camera;
            juce::Point<float> at (V3 p) const { const auto q = camera.toScreen (p); return { q.x / scale, q.y / scale }; }     // in points of the window
            float side() const { return camera.eye.z < 0 ? -1.0f : 1.0f; }                                                      // the side of the animal that is nearer
        };

        /** The sea floor, seen from here. */
        struct Floor { juce::Image image; float scale = 1.0f; int serial = 0, passes = 0; };
        struct Ask { int serial = 0, w = 0, h = 0; float scale = 1.0f; bool fine = true, spearer = false; View view; Look look; Pose pose; };

        Processor& proc;
        Live& live;
        mutable std::mutex lock;
        std::shared_ptr<Scene> now;             // guarded by lock
        std::shared_ptr<const Floor> floor;     // guarded by lock
        Ask wanted;                             // guarded by lock
        std::atomic<int> bodies { 0 }, arms { 0 };
        std::atomic<bool> stop { false };       // the picture being drawn is no longer wanted at all (the window is closing)
        std::atomic<bool> putDown { false }, patient { false };         // leave the fine work, something is needed at once; nothing has moved for a moment
        double movedAt = 0.0;
        int serial = 0;
        float pixelScale = 2.0f;
        Look lookAsked; bool spearerAsked = false, fineAsked = false; View viewAsked; juce::Point<int> sizeAsked;

        // the picture's clock
        Pose pose;
        double clock = 0.0, last = 0.0;
        int hitsShown = 0;
        double sinceStrike = 10.0, strikeSize = 0.0;
        float flash = 0.0f, voiceShown = 0.0f, takenShown = 0.0f, layersShown = 0.0f;
        double nextGlance[2] { 1.0, 2.2 };
        juce::Point<float> glance[2], lookAt[2]; float roll[2] { 0, 0 }, rollTo[2] { 0, 0 };
        bool watching = false; juce::Point<float> pointer;
        std::array<int, groups> keyShown {}, keyAsked {};
        const void* sceneShown = nullptr;

        // the hand
        Part hovered = Part::none, held = Part::none;
        juce::RangedAudioParameter* heldParam = nullptr;
        float from = 0.0f, dragged = 0.0f, lastY = 0.0f, turnYaw = 0.0f, turnPitch = 0.0f;
        juce::Point<float> turnFrom;
        bool moving = false, goHome = false;
        int settle = 0;
        juce::Random random { 81 };

        std::shared_ptr<Scene> scene() const { const std::lock_guard<std::mutex> g (lock); return now; }
        float value (const char* id) const { auto* p = proc.apvts.getParameter (id); return p != nullptr ? p->getValue() : 0.0f; }
        float plain (const char* id) const { return proc.raw (id); }
        bool bubbleShown() const { return plain ("mode") < 0.5f && plain ("blowAt") > 0.5f && plain ("strike") > 0.0f; }
        float bubbleRadius() const { return 5.0f + 25.0f * value ("bubble"); }

        //==============================================================================
        View viewNow() const
        {
            View v;
            v.yaw += turnYaw; v.pitch += turnPitch;
            v.zoom = 3.36f; v.target = { -0.55f, 1.80f, 0.0f }; v.shiftX = 0.14f; v.shiftY = -0.01f;
            return v;
        }
        /** The water in the colours of the scheme the person has chosen. */
        Look lookNow() const
        {
            Look l;
            l.light = col::lightTheme;
            auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.waterHigh = asLight (col::bg.interpolatedWith (juce::Colours::white, 0.45f)); l.waterLow = asLight (col::bg); l.sand = asLight (col::bg.interpolatedWith (juce::Colour (0xffd9cba8), 0.30f)); }
            else         { const auto tint = asLight (col::bg); l.waterHigh = mix (l.waterHigh, tint, 0.22f); l.waterLow = mix (l.waterLow, tint, 0.35f); }
            l.depth = plain ("depth") / 100.0f;
            return l;
        }

        void askLater() { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Stage> (this)] { if (safe != nullptr) safe->ask(); }); }

        /** Tells the thread what is wanted now: a new picture when the way of looking has changed, else only the parts
            that have moved. */
        void ask()
        {
            if (getWidth() < 8 || getHeight() < 8) return;
            const auto look = lookNow();
            const auto view = viewNow();
            const bool spearer = plain ("mode") > 0.5f, fine = ! moving;
            const float most = 2400.0f / (float) getWidth();                    // no wider than this, however large the window is drawn
            const float scale = juce::jmin (most, fine ? pixelScale : juce::jmax (0.75f, pixelScale * 0.5f));
            const juce::Point<int> size (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale));
            auto same = [] (V3 a, V3 b) { return length (a - b) < 1.0e-5f; };
            const bool fresh = serial == 0 || size != sizeAsked || fine != fineAsked || spearer != spearerAsked || look.light != lookAsked.light || std::abs (look.depth - lookAsked.depth) > 1.0e-4f
                            || ! same (look.waterHigh, lookAsked.waterHigh) || ! same (look.waterLow, lookAsked.waterLow) || ! same (look.sand, lookAsked.sand)
                            || view.yaw != viewAsked.yaw || view.pitch != viewAsked.pitch;
            if (fresh) { ++serial; sizeAsked = size; fineAsked = fine; spearerAsked = spearer; lookAsked = look; viewAsked = view; }
            bool moved = fresh;
            for (int k = 0; k < groups; ++k) { const int key = keyFor ((Group) k, pose); moved = moved || key != keyAsked[(size_t) k]; keyAsked[(size_t) k] = key; }
            const double now_ = juce::Time::getMillisecondCounterHiRes();
            if (moved) { movedAt = now_; patient = false; }
            else if (! patient.load() && now_ - movedAt > 140.0) { patient = true; notify(); }          // (time for the fine pictures)
            if (! moved) return;
            putDown = true;
            {
                const std::lock_guard<std::mutex> g (lock);
                wanted = { serial, size.x, size.y, scale, fine, spearer, view, look, pose };
            }
            notify();
        }

        //==============================================================================
        // the thread
        static int keyFor (Group g, const Pose& p)
        {
            auto arm = [&] (float strike) { return strike > 0.001f ? 100 + juce::roundToInt (strike * 10.0f) : juce::roundToInt (p.cock * 10.0f); };
            auto eye = [] (float y, float t, float r) { return (juce::roundToInt (y * 28.0f) + 60) * 40000 + (juce::roundToInt (t * 28.0f) + 60) * 200 + juce::roundToInt (r * 14.0f) + 60; };
            switch (g)
            {
                case armLeftG:  return arm (p.strikeLeft);
                case armRightG: return arm (p.strikeRight);
                case eyeLeftG:  return eye (p.eyeYawLeft, p.eyePitchLeft, p.eyeRollLeft);
                case eyeRightG: return eye (p.eyeYawRight, p.eyePitchRight, p.eyeRollRight);
                case feelersG:  return (juce::roundToInt (p.feelLeft * 60.0f) + 30) * 100 + juce::roundToInt (p.feelRight * 60.0f) + 30;
                case groups: break;
            }
            return 0;
        }
        /** The pose a key stands for, so the same key is always the same picture. */
        static Pose poseFor (Group g, const Pose& p)
        {
            Pose q = p;
            auto round = [] (float v, float k) { return (float) juce::roundToInt (v * k) / k; };
            juce::ignoreUnused (g);
            q.cock = round (p.cock, 10.0f); q.strikeLeft = round (p.strikeLeft, 10.0f); q.strikeRight = round (p.strikeRight, 10.0f);
            if (g == armLeftG && p.strikeLeft > 0.001f) q.cock = 0.0f;
            if (g == armRightG && p.strikeRight > 0.001f) q.cock = 0.0f;
            q.eyeYawLeft = round (p.eyeYawLeft, 28.0f); q.eyePitchLeft = round (p.eyePitchLeft, 28.0f); q.eyeRollLeft = round (p.eyeRollLeft, 14.0f);
            q.eyeYawRight = round (p.eyeYawRight, 28.0f); q.eyePitchRight = round (p.eyePitchRight, 28.0f); q.eyeRollRight = round (p.eyeRollRight, 14.0f);
            q.feelLeft = round (p.feelLeft, 60.0f); q.feelRight = round (p.feelRight, 60.0f);
            return q;
        }
        static unsigned piecesOf (Group g)
        {
            switch (g)
            {
                case armLeftG:  return bit (merusLeft) | bit (armLeft);
                case armRightG: return bit (merusRight) | bit (armRight);
                case eyeLeftG:  return bit (eyeLeft);
                case eyeRightG: return bit (eyeRight);
                case feelersG:  return bit (feelersLeft) | bit (feelersRight);
                case groups: break;
            }
            return 0;
        }

        void run() override
        {
            std::unique_ptr<Renderer> draw;
            Renderer::ShadowMap whole, bodyOnly;            // on the body, everything's shadow; on what moves, only the body's
            std::vector<float> sand;
            const Mesh* mesh = nullptr;
            const auto sea = seaForAll (&stop);
            if (sea == nullptr) return;
            SeaFloor bed; bed.sea = sea; Canvas canvas; bool begun = false;
            int drawnSerial = 0;
            while (! threadShouldExit())
            {
                putDown = stop.load();
                Ask a;
                { const std::lock_guard<std::mutex> g (lock); a = wanted; }
                if (a.serial == 0) { wait (-1); continue; }
                const float bedScale = juce::jmin (a.scale, 1.5f);
                auto bedSize = [&] (float k) { return juce::Point<int> (juce::roundToInt ((float) a.w / a.scale * k), juce::roundToInt ((float) a.h / a.scale * k)); };
                // ---- 1. a new view: all of it at once, roughly
                if (a.serial != drawnSerial)
                {
                    const auto* m = meshFor (a.spearer, &stop);
                    if (m == nullptr || threadShouldExit()) return;
                    if (mesh != m)
                    {
                        mesh = m;
                        draw = std::make_unique<Renderer> (*m); draw->sea = sea;
                        draw->setPose ({}, everything);
                        draw->drawShadow (whole, everything, Renderer::toLight);
                        draw->drawShadow (bodyOnly, bit (body), Renderer::toLight);
                        sand = draw->shadeOnSand (everything);
                    }
                    draw->stop = bed.stop = &stop;
                    const auto half = bedSize (0.5f);
                    bed.begin (a.view, half.x, half.y, a.look, true); bed.pass();
                    if (threadShouldExit()) return;
                    bed.settle (canvas);
                    auto f = floorImage (canvas, 0.5f, a.serial, 0);
                    auto s = makeScene (*draw, a, whole, sand, 1);
                    for (int k = 0; k < groups; ++k) makeSprite (*s, *draw, (Group) k, a, bodyOnly, false);
                    if (threadShouldExit()) return;
                    { const std::lock_guard<std::mutex> g (lock); now = s; floor = f; }
                    drawnSerial = a.serial; begun = false;
                    ++bodies;
                    triggerAsyncUpdate();
                    continue;
                }
                auto s = scene();
                // ---- 2. a place a moving part has not been in: quickly
                bool did = false;
                draw->stop = &stop;
                for (int k = 0; k < groups; ++k) did = makeSprite (*s, *draw, (Group) k, a, bodyOnly, false) || did;
                if (threadShouldExit()) return;
                if (did) { triggerAsyncUpdate(); continue; }
                if (! a.fine) { wait (-1); continue; }

                // ---- 3. and when there is time, finely: the body, what moves, and the sea floor pass by pass
                draw->stop = bed.stop = &putDown;
                if (! s->fine)
                {
                    auto n = makeScene (*draw, a, whole, sand, 2);
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    n->fine = true;
                    { const std::lock_guard<std::mutex> g (lock); for (int k = 0; k < groups; ++k) n->sprites[k] = s->sprites[k]; now = n; }
                    ++bodies; triggerAsyncUpdate(); continue;
                }
                if (patient.load())
                {
                    for (int k = 0; k < groups && ! did && ! putDown.load(); ++k) did = makeSprite (*s, *draw, (Group) k, a, bodyOnly, true);
                    if (threadShouldExit()) return;
                    if (did) { triggerAsyncUpdate(); continue; }
                    if (putDown.load()) continue;
                }
                const int passes = juce::jmax (1, floorPasses().load());
                if (! begun) { const auto full = bedSize (bedScale); bed.begin (a.view, full.x, full.y, a.look, false); begun = true; }
                if (bed.passes() < passes)
                {
                    bed.pass();
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    if (const int n = bed.passes(); n == 2 || n == 6 || n == 12 || n >= passes)
                    {
                        bed.settle (canvas);
                        auto f = floorImage (canvas, bedScale, a.serial, n);
                        { const std::lock_guard<std::mutex> g (lock); floor = f; }
                        floorNew = true; triggerAsyncUpdate();
                    }
                    continue;
                }
                wait (-1);
            }
        }
        std::atomic<bool> floorNew { false };

        static std::shared_ptr<const Floor> floorImage (const Canvas& c, float scale, int serial_, int passes)
        {
            auto f = std::make_shared<Floor>(); f->scale = scale; f->serial = serial_; f->passes = passes;
            f->image = juce::Image (juce::Image::ARGB, juce::jmax (1, c.w), juce::jmax (1, c.h), false, juce::SoftwareImageType());
            juce::Image::BitmapData d (f->image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < c.h; ++y)
                for (int x = 0; x < c.w; ++x)
                {
                    const auto q = Renderer::pack (c.c[(size_t) (y * c.w + x)], 1.0f, x, y);
                    reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y))->setARGB (255, (juce::uint8) (q >> 16), (juce::uint8) (q >> 8), (juce::uint8) q);
                }
            return f;
        }
        std::shared_ptr<Scene> makeScene (Renderer& draw, const Ask& a, const Renderer::ShadowMap& whole, const std::vector<float>& sand, int over)
        {
            auto s = std::make_shared<Scene>();
            s->serial = a.serial; s->w = a.w; s->h = a.h; s->scale = a.scale; s->spearer = a.spearer; s->view = a.view;
            draw.setView (a.view, a.w, a.h, over);
            draw.project (bit (body));
            s->picture.size (a.w, a.h);
            draw.draw (s->picture, { 0, 0, a.w, a.h }, bit (body), a.look, whole, &sand, nullptr);
            if (draw.stopped()) return s;
            s->colour = asImage (s->picture, { 0, 0, a.w, a.h });
            s->part = s->picture.part;
            for (int k = glowScales; k < glows; ++k) if (k != glowEyes) s->masks[(size_t) k] = maskOf (s->picture, { 0, 0, a.w, a.h }, (std::uint8_t) k);
            s->camera = Camera (a.view, a.w, a.h);
            place (*s);
            return s;
        }

        /** Draws a moving group where it is now, if it has not been there (or, `fine_`, not finely). */
        bool makeSprite (Scene& s, Renderer& draw, Group g, const Ask& a, const Renderer::ShadowMap& shadow, bool fine_)
        {
            const int key = keyFor (g, a.pose);
            {
                const std::lock_guard<std::mutex> l (lock);
                if (auto it = s.sprites[g].find (key); it != s.sprites[g].end() && (it->second->fine || ! fine_)) return false;
            }
            const auto wants = piecesOf (g);
            draw.setView (a.view, s.w, s.h, fine_ ? 2 : 1);
            draw.setPose (poseFor (g, a.pose), wants);
            draw.project (wants);
            const auto box = draw.extent (wants);
            auto sp = std::make_shared<Sprite>();
            sp->pose = poseFor (g, a.pose); sp->fine = fine_;
            if (! box.empty())
            {
                if (moverPicture.w != s.w || moverPicture.h != s.h) moverPicture.size (s.w, s.h);
                draw.draw (moverPicture, box, wants, a.look, shadow, nullptr, &s.picture);
                sp->x = box.x0; sp->y = box.y0; sp->w = box.x1 - box.x0; sp->h = box.y1 - box.y0;
                sp->colour = asImage (moverPicture, box);
                sp->part.resize ((size_t) (sp->w * sp->h));
                for (int y = 0; y < sp->h; ++y) for (int x = 0; x < sp->w; ++x) sp->part[(size_t) (y * sp->w + x)] = moverPicture.part[(size_t) ((y + box.y0) * s.w + x + box.x0)];
                if (g == armLeftG || g == armRightG)
                {
                    sp->saddle = maskOf (moverPicture, box, glowSaddle); sp->saddle.x -= box.x0; sp->saddle.y -= box.y0;
                    sp->club = maskOf (moverPicture, box, glowClub); sp->club.x -= box.x0; sp->club.y -= box.y0;
                }
            }
            if (draw.stopped()) return false;
            const std::lock_guard<std::mutex> l (lock);
            if (s.sprites[g].size() > 48) s.sprites[g].clear();             // the eyes can be anywhere: only so many places are kept
            s.sprites[g][key] = sp;
            if (g == armLeftG || g == armRightG) ++arms;
            return true;
        }
        Picture moverPicture;           // the thread's

        static juce::Image asImage (const Picture& p, Box b)
        {
            juce::Image im (juce::Image::ARGB, juce::jmax (1, b.x1 - b.x0), juce::jmax (1, b.y1 - b.y0), false, juce::SoftwareImageType());
            juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            for (int y = b.y0; y < b.y1; ++y)
                for (int x = b.x0; x < b.x1; ++x)
                {
                    const auto c = p.argb[(size_t) (y * p.w + x)];
                    reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x - b.x0, y - b.y0))->setARGB ((juce::uint8) (c >> 24), (juce::uint8) (c >> 16), (juce::uint8) (c >> 8), (juce::uint8) c);
                }
            return im;
        }
        static Mask maskOf (const Picture& p, Box b, std::uint8_t which)
        {
            int x0 = b.x1, y0 = b.y1, x1 = b.x0, y1 = b.y0;
            for (int y = b.y0; y < b.y1; ++y)
                for (int x = b.x0; x < b.x1; ++x)
                    if (p.glow[(size_t) (y * p.w + x)] == which) { x0 = std::min (x0, x); x1 = std::max (x1, x + 1); y0 = std::min (y0, y); y1 = std::max (y1, y + 1); }
            if (x1 <= x0 || y1 <= y0) return {};
            Mask m { juce::Image (juce::Image::SingleChannel, x1 - x0, y1 - y0, true, juce::SoftwareImageType()), x0, y0 };
            juce::Image::BitmapData d (m.image, juce::Image::BitmapData::writeOnly);
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    if (const auto i = (size_t) (y * p.w + x); p.glow[i] == which) *d.getPixelPointer (x - x0, y - y0) = p.glowAmount[i];
            return m;
        }

        /** Which moving group is behind which. */
        static void place (Scene& s)
        {
            const V3 eye = s.camera.eye;
            const V3 at[groups] { { 2.9f, 1.6f, -1.1f }, { 2.9f, 1.6f, 1.1f }, { 4.2f, 3.8f, -0.55f }, { 4.2f, 3.8f, 0.55f }, { 5.0f, 3.2f, 0 } };
            s.order = { armLeftG, armRightG, eyeLeftG, eyeRightG, feelersG };
            std::sort (s.order.begin(), s.order.end(), [&] (Group a, Group b) { return length (at[a] - eye) > length (at[b] - eye); });
        }

        /** Where the line to a part ends, on the side that is nearer, with the arm as it is now. */
        juce::Point<float> anchor (const Scene& s, Part p) const
        {
            const float n = s.side();
            const bool left = n < 0;
            const V3 heel { Joints::heel.x, Joints::heel.y, n * -Joints::heel.z }, elbow { Joints::elbow.x, Joints::elbow.y, n * -Joints::elbow.z };
            auto arm = [&] (const Pose& q, Piece l, Piece r, V3 at) { return s.at (squilla3d::pose (q)[(size_t) (left ? l : r)].point (at)); };
            const auto drawn = shown (s, left ? armLeftG : armRightG);
            const Pose q = drawn != nullptr ? drawn->pose : pose;
            switch (p)
            {
                case Part::scales:      return s.at ({ 4.35f, 2.90f, n * 1.16f });
                case Part::carapace:    return s.at (Spine::at (0.20f) + V3 { 0, 0.70f, n * 0.10f });
                case Part::abdomen:     return s.at (Spine::at (0.79f) + V3 { 0, 0.66f, n * 0.10f });
                case Part::telson:      return s.at (Spine::at (1.0f) + V3 { -0.80f, 0.42f, 0 });
                case Part::saddle:      return arm (q, merusLeft, merusRight, { 3.16f, 2.38f, n * 1.00f });
                case Part::club:        return arm (q, armLeft, armRight, heel + V3 { 0, 0, n * 0.24f });
                default: break;
            }
            Pose struck; struck.cock = 0.0f; struck.strikeLeft = struck.strikeRight = 1.0f;         // where the club lands: the bubble
            return arm (struck, armLeft, armRight, heel + unit (heel - elbow) * 0.62f);
        }

        //==============================================================================
        std::shared_ptr<const Sprite> shown (const Scene& s, Group g) const
        {
            const std::lock_guard<std::mutex> l (lock);
            const auto& all = s.sprites[g];
            if (auto it = all.find (keyFor (g, pose)); it != all.end()) return it->second;
            if (auto it = all.find (keyShown[g]); it != all.end()) return it->second;
            return all.empty() ? nullptr : all.begin()->second;
        }
        static Group nearArm (const Scene& s) { return s.side() < 0 ? armLeftG : armRightG; }

        juce::Rectangle<int> area (const Scene& s, int x, int y, int w, int h) const
        {
            return juce::Rectangle<float> ((float) x / s.scale, (float) y / s.scale, (float) w / s.scale, (float) h / s.scale).getSmallestIntegerContainer().expanded (2);
        }
        void repaintGroup (const Scene& s, Group g) { if (auto sp = shown (s, g)) repaint (area (s, sp->x, sp->y, sp->w, sp->h)); }
        void repaintMask (const Scene& s, int which) { const auto& m = s.masks[(size_t) which]; if (m.image.isValid()) repaint (area (s, m.x, m.y, m.image.getWidth(), m.image.getHeight())); }

        /** The thread has drawn something: a new picture, or a place a moving part had not been in. */
        void handleAsyncUpdate() override
        {
            auto s = scene();
            if (s == nullptr) return;
            if (s.get() != sceneShown || floorNew.exchange (false)) { sceneShown = s.get(); repaint(); }
            for (int k = 0; k < groups; ++k) { repaintGroup (*s, (Group) k); keyShown[(size_t) k] = keyFor ((Group) k, pose); repaintGroup (*s, (Group) k); }
        }

        void timerCallback() override
        {
            if (! isShowing()) { last = 0.0; return; }
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            advance (last > 0.0 ? juce::jlimit (0.0, 0.2, t - last) : 1.0 / 30.0);
            last = t;
        }

        void advance (double dt)
        {
            clock += dt;
            const Pose before = pose;
            const float wasFlash = flash, wasVoice = voiceShown, wasTaken = takenShown, wasLayers = layersShown;
            auto near = [] (float a, float b, float k) { return std::abs (b - a) < 0.004f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.045), slow = 1.0f - (float) std::exp (-dt / 0.18);

            // the strike: thrown at once, held a moment, folded again
            if (const int n = live.hits.load(); n != hitsShown)
            {
                hitsShown = n;
                const double size = live.energy.load() * value ("strike");
                if (size > 0.004) { sinceStrike = 0.0; strikeSize = size; }
            }
            sinceStrike += dt;
            float strike = 0.0f;
            {
                const double t = sinceStrike;
                const double reach = 0.55 + 0.45 * juce::jmin (1.0, strikeSize * 1.4);
                strike = (float) (t < 0.10 ? reach : (t < 0.34 ? reach * (0.5 + 0.5 * std::cos ((t - 0.10) / 0.24 * juce::MathConstants<double>::pi)) : 0.0));
                flash = (float) (t < 0.30 ? strikeSize * std::exp (-t / 0.09) : 0.0);
            }
            auto s = scene();
            const bool left = s == nullptr || s->side() < 0;
            pose.strikeLeft = left ? strike : 0.0f; pose.strikeRight = left ? 0.0f : strike;
            pose.cock = near (pose.cock, live.spring.load(), quick);

            voiceShown = near (voiceShown, live.voice.load() * juce::jmin (1.0f, 0.35f + value ("rumble")), quick);
            takenShown = near (takenShown, -live.takenDb.exchange (0.0f), quick);
            layersShown = near (layersShown, plain ("layers"), slow);

            // the eyes: each looks about on its own; while the pointer is here both watch it
            for (int k = 0; k < 2; ++k)
            {
                if (clock > nextGlance[k])
                {
                    nextGlance[k] = clock + 1.6 + 3.4 * random.nextDouble();
                    glance[k] = { 0.45f * (random.nextFloat() - 0.5f), 0.34f * (random.nextFloat() - 0.5f) };
                    rollTo[k] = 0.9f * (random.nextFloat() - 0.5f);
                }
                auto to = glance[k];
                if (watching && s != nullptr)
                {
                    const auto d = pointer - juce::Point<float> ((float) getWidth() * 0.20f, (float) getHeight() * 0.33f);
                    to = { juce::jlimit (-0.45f, 0.45f, d.x / (float) getWidth() * 0.9f), juce::jlimit (-0.35f, 0.35f, d.y / (float) getHeight() * 0.9f) };
                }
                lookAt[k] = { near (lookAt[k].x, to.x, quick), near (lookAt[k].y, to.y, quick) };
                roll[k] = near (roll[k], rollTo[k], slow);
            }
            pose.eyeYawLeft = lookAt[0].x; pose.eyePitchLeft = lookAt[0].y; pose.eyeRollLeft = roll[0];
            pose.eyeYawRight = lookAt[1].x; pose.eyePitchRight = lookAt[1].y; pose.eyeRollRight = roll[1];
            pose.feelLeft = 0.07f * (float) std::sin (clock * 0.83) + 0.05f * flash; pose.feelRight = 0.07f * (float) std::sin (clock * 0.71 + 1.3) - 0.05f * flash;

            if (goHome)
            {
                turnYaw = near (turnYaw, 0.0f, 0.30f); turnPitch = near (turnPitch, 0.0f, 0.30f);
                goHome = turnYaw != 0.0f || turnPitch != 0.0f;
                moving = true; settle = 4;
            }
            if (moving && ! goHome && --settle <= 0) { moving = false; }

            ask();
            if (s == nullptr) return;
            // drawn again: what changed, and nothing else
            const Pose after = pose;
            for (int k = 0; k < groups; ++k)
                if (keyFor ((Group) k, after) != keyFor ((Group) k, before))
                {
                    pose = before; repaintGroup (*s, (Group) k);
                    pose = after;  repaintGroup (*s, (Group) k);
                }
            if (flash != wasFlash || pose.cock != before.cock || strike > 0.0f) { repaintGroup (*s, armLeftG); repaintGroup (*s, armRightG); }
            if (voiceShown != wasVoice) repaintMask (*s, glowCarapace);
            if (takenShown != wasTaken) { repaintMask (*s, glowTelson); repaint (takenPlace (*s)); }
            if (layersShown != wasLayers) for (int b = 0; b < 12; ++b) repaintMask (*s, glowBand0 + b);
            const float size = value ("bubble"), fluor = value ("fluoresce"), there = bubbleShown() ? 1.0f : 0.0f;
            if (sinceStrike < 1.0 || size != sizeShown || there != ballShown)
                repaint (juce::Rectangle<float> (250.0f, 250.0f).withCentre (bubblePlace (*s)).getSmallestIntegerContainer());
            if (fluor != fluorShown) repaintMask (*s, glowScales);
            sizeShown = size; fluorShown = fluor; ballShown = there;
        }
        float sizeShown = -1.0f, fluorShown = -1.0f, ballShown = -1.0f;

    public:
        static constexpr int rowHeight = 112;

    private:
        void watch (const juce::MouseEvent& e) { watching = true; pointer = e.getEventRelativeTo (this).position; }
        void hover (Part p)
        {
            if (heldParam != nullptr) p = held;
            if (p == hovered) return;
            hovered = p;
            setMouseCursor (controlFor (p) != nullptr ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor);
            if (onHover != nullptr) onHover (p);
            repaint();
        }

        //==============================================================================
        juce::Point<float> bubblePlace (const Scene& s) const { return anchor (s, bubblePart); }

        juce::Rectangle<int> takenPlace (const Scene& s) const { return juce::Rectangle<int> (64, 16).withPosition (anchor (s, Part::telson).toInt().translated (12, -26)); }

        /** The bubble: a ball of glass where the club lands. After a hit it swells, falls in and throws a ring. */
        void drawBubble (juce::Graphics& g, const Scene& s)
        {
            if (! bubbleShown()) return;
            const auto c = bubblePlace (s);
            const double after = sinceStrike - 0.03;
            const float rest = bubbleRadius();
            float r = rest, solid = hovered == bubblePart ? 0.95f : 0.62f;
            if (after > 0.0 && after < 0.85 && strikeSize > 0.0)
            {
                const float e = (float) strikeSize;
                if (after < 0.07) r = rest * (1.0f + 0.7f * e * (float) (after / 0.07));                                 // the water boils
                else if (after < 0.12) r = rest * (1.0f + 0.7f * e) * (float) (1.0 - (after - 0.07) / 0.05);              // and falls in
                else r = rest * (float) juce::jlimit (0.0, 1.0, (after - 0.45) / 0.35);                                  // and is there again
                if (after > 0.11)
                {
                    const float t = (float) juce::jlimit (0.0, 1.0, (after - 0.11) / 0.42);
                    for (int k = 0; k < 2; ++k)
                    {
                        const float q = juce::jlimit (0.0f, 1.0f, t * 1.15f - 0.15f * (float) k), rr = rest * 0.6f + (48.0f + 60.0f * e) * std::sqrt (q);
                        g.setColour (juce::Colour (0xffdff6ff).withAlpha (0.55f * e * (1.0f - q) * (1.0f - q)));
                        g.drawEllipse (juce::Rectangle<float> (rr * 2, rr * 2).withCentre (c), 2.4f * (1.0f - q) + 0.4f);
                    }
                    if (after < 0.26)
                    {
                        const float w = (float) (1.0 - (after - 0.11) / 0.15), size = 10.0f + 46.0f * e * w;
                        juce::ColourGradient spark (juce::Colour (0xfffffbe8).withAlpha (0.95f * w), c.x, c.y, juce::Colour (0x00ffd890), c.x + size, c.y, true);
                        spark.addColour (0.25, juce::Colour (0xffffe2a0).withAlpha (0.55f * w));
                        g.setGradientFill (spark);
                        g.fillEllipse (juce::Rectangle<float> (size * 2, size * 2).withCentre (c));
                    }
                }
            }
            if (r < 0.8f) return;
            const auto ball = juce::Rectangle<float> (r * 2, r * 2).withCentre (c);
            const bool pale = col::lightTheme;
            juce::ColourGradient glass (juce::Colour (pale ? 0xffffffff : 0xffbfeaff).withAlpha (0.05f * solid), c.x - r * 0.2f, c.y - r * 0.25f,
                                        juce::Colour (pale ? 0xff4f8ea6 : 0xffa8e4ff).withAlpha (0.80f * solid), c.x - r * 0.2f + r * 1.16f, c.y - r * 0.25f, true);
            glass.addColour (0.72, juce::Colour (pale ? 0xff7fb4c8 : 0xff8fd4f4).withAlpha (0.16f * solid));
            g.setGradientFill (glass);
            g.fillEllipse (ball);
            g.setColour (juce::Colours::white.withAlpha (0.85f * solid));
            g.fillEllipse (juce::Rectangle<float> (r * 0.46f, r * 0.30f).withCentre ({ c.x - r * 0.36f, c.y - r * 0.46f }));
            g.setColour (juce::Colours::white.withAlpha (0.32f * solid));
            g.fillEllipse (juce::Rectangle<float> (r * 0.22f, r * 0.14f).withCentre ({ c.x + r * 0.42f, c.y + r * 0.50f }));
        }

        /** The water darkens (or pales) behind the two rows of controls, so their words can be read over any picture. */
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
            veil (0.0f, h, 0.55f, 0.76f, { 0, 0, w, h });
            veil (bottom, bottom - h - 26.0f, 0.68f, col::lightTheme ? 0.78f : 0.84f, { 0, bottom - h - 26.0f, w, h + 26.0f });        // (the sand under the titles there is bright)
        }

        void drawLinks (juce::Graphics& g, const Scene& s) const
        {
            for (auto& l : links)
            {
                if (l.part == Part::none) { g.setColour (col::textDim); g.setFont (font (11.0f, true)); g.drawText (l.title.toUpperCase(), l.box.withHeight (14).reduced (4, 0), juce::Justification::centredLeft); continue; }
                const bool ball = l.part == bubblePart;
                const auto end = ball ? anchor (s, l.part).translated (0, bubbleRadius()) : anchor (s, l.part);
                const bool lit = hovered == l.part || (l.part == Part::telson && hovered == Part::uropods) || (l.part == Part::saddle && hovered == Part::merus);
                const float x = juce::jlimit ((float) l.box.getX() + 10.0f, (float) l.box.getRight() - 10.0f, end.x), y = l.above ? (float) l.box.getBottom() + 2.0f : (float) l.box.getY() - 2.0f;
                juce::Path p;
                p.startNewSubPath (x, y);
                const float turn = l.above ? juce::jmax (y + 6.0f, end.y - std::abs (end.x - x)) : juce::jmin (y - 6.0f, end.y + std::abs (end.x - x));
                p.lineTo (x, turn);
                p.lineTo (end);
                g.setColour ((col::lightTheme ? col::text : juce::Colours::white).withAlpha (lit ? 0.95f : 0.50f));
                if (! ball || bubbleShown()) g.strokePath (p, juce::PathStrokeType (lit ? 1.6f : 1.0f));
                if (! ball)
                {
                    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (end));
                    g.drawEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (end), 1.0f);
                }
                g.setColour (lit ? col::text : col::textDim);
                g.setFont (font (11.0f, true));
                g.drawText (l.title.toUpperCase(), l.box.withHeight (14).reduced (4, 0), juce::Justification::centredLeft);
                if (l.part == Part::telson && takenShown > 0.05f)               // what the ceiling is taking, beside the tail
                {
                    g.setColour (col::text);
                    g.setFont (mono (11.0f));
                    g.drawText ("-" + juce::String (takenShown, 1) + " dB", takenPlace (s), juce::Justification::centredLeft);
                }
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
            rows[0] = {
                { Part::scales, "fluoresce", "Scales", { knob ("fluoresce", "Fluoresce") } },
                { Part::carapace, "rumble", "Carapace", { knob ("rumble", "Rumble"), knob ("rumbleHz", "Pitch"), menu ("rumbleKey", "The low voice's pitch: as its knob is set, or a key's own note"), knob ("group", "Group") } },
                { Part::abdomen, "layers", "Abdomen", { knob ("layers", "Layers"), knob ("turn", "Turn") } },
                { Part::telson, "ceiling", "Telson", { knob ("ceiling", "Ceiling") } } };
            rows[1] = {
                { Stage::bubblePart, "bubble", "Bubble", { knob ("bubble", "Size"), knob ("depth", "Depth") } },
                { Part::saddle, "load", "Saddle", { knob ("load", "Load") } },
                { Part::club, "strike", "Dactyl", { knob ("strike", "Strike"), menu ("mode", "Smasher: blunt, with a second blow. Spearer: thin, and up before the hit") } },
                { Part::none, "blowAt", "Second blow", { menu ("blowAt", "When the second blow comes after the hit"), knob ("blowMs", "After") } } };
            stage.onHover = [this] (Part part) { hint (part); };
            help.setFont (font (11.0f)); help.setColour (juce::Label::textColourId, col::textDim); help.setJustificationType (juce::Justification::centredRight);
            help.setInterceptsMouseClicks (false, false); help.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (help);
            hint (Part::none);
            addMouseListener (&stage, true);            // the eyes follow the pointer over the controls too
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
                // the lower row keeps to the left, under the head and the arms; the lower right holds the line of help
                const int gap = r == 1 ? 14 : juce::jmax (4, (getWidth() - 24 - need) / juce::jmax (1, (int) rows[r].size() - 1));
                int x = 12;
                const int y = r == 0 ? 8 : getHeight() - Stage::rowHeight + 4;
                for (auto& grp : rows[r])
                {
                    int w = 2 * inside;
                    for (auto* c : grp.items) w += wide (c);
                    const juce::Rectangle<int> box (x, y, w, Stage::rowHeight - 12);
                    int at = x + inside;
                    for (auto* c : grp.items)
                    {
                        const int cw = wide (c);
                        if (cw == menuW) c->setBounds (at + 3, y + 46, cw - 8, 22);
                        else c->setBounds (at + 1, y + 15, cw - 2, 84);
                        at += cw;
                    }
                    stage.links.push_back ({ grp.part, grp.id, box, r == 0, grp.title });
                    x += w + gap;
                }
            }
            help.setBounds (getWidth() - 262, getHeight() - 26, 250, 16);
        }

        Stage stage;

    private:
        struct Grp { Part part; const char* id; juce::String title; std::vector<juce::Component*> items; };
        Processor& proc;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<Choice> menus;
        std::vector<Grp> rows[2];
        juce::Label help;

        void hint (Part part)
        {
            juce::String t = "Drag a part to set it, the water to turn it";
            if (auto* id = Stage::controlFor (part))
                if (auto* p = proc.apvts.getParameter (id)) t = "Drag up or down: " + p->getName (40);
            help.setText (t, juce::dontSendNotification);
        }
    };
}
