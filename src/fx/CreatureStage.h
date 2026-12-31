#pragma once

#include "FxUI.h"
#include "CreaturePainter.h"
#include "../ui/Motion.h"
#include <map>
#include <mutex>

/*  The window of an animal of the series, from Pallium on: what each of them needs alike.

      Stage   The picture and the hand. The drawing is done on a thread of its own, twice over: a quick picture at once, so it
              follows the hand and the sound, and a fine one as soon as there is time, at the screen's full resolution. Each
              pose is kept while the window looks the same way, so a round of its slow beat costs almost nothing after the
              first ones; while the window cannot be seen, nothing is drawn. Drag a part of the body to set the control it is,
              drag the water to turn the animal, double-click either to put it back. The animal's own lights (CreaturePainter.h)
              are laid over it as bright as the sound makes them, and nothing is drawn again for that.
      Panel   The stage with the controls round it, in rows at the top and the bottom, each group tied by a line to its part.

    An animal is a Kind: its Pose, Part, Face, Look, Skin and Renderer; key() and rounded(), which say what poses are alike;
    rounds(), whether it is in a movement that comes round again; and water(), what is behind it. */

namespace tonkori::fx::creature
{
    /** A thing worked out once for all windows, and let go with the last of them. Whoever comes first makes it; the others
        wait, but no longer than their own window is open. */
    template <typename Thing>
    std::shared_ptr<const Thing> sharedByAll (const std::atomic<bool>& stop)
    {
        static std::mutex door; static std::weak_ptr<const Thing> there;
        while (! door.try_lock()) { if (stop.load()) return nullptr; juce::Thread::sleep (3); }
        const std::lock_guard<std::mutex> g (door, std::adopt_lock);
        if (auto k = there.lock()) return k;
        auto made = std::make_shared<Thing>(); made->make (&stop);
        if (stop.load()) return nullptr;
        there = made; return made;
    }

    template <typename Kind>
    class Stage : public juce::Component, private juce::Thread, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        using Pose = typename Kind::Pose; using Part = typename Kind::Part; using Face = typename Kind::Face; using Look = typename Kind::Look;
        static constexpr int rowHeight = 112;

        explicit Stage (Processor& p) : juce::Thread (juce::String (Kind::name) + "'s picture"), proc (p)
        {
            setOpaque (true);
            startThread (juce::Thread::Priority::normal);
            startTimerHz (30);
        }
        ~Stage() override
        {
            stopTimer(); stop = true; putDown = true; turnedAway = true;
            signalThreadShouldExit(); notify(); stopThread (4000); cancelPendingUpdate();
        }

        /** A group of controls and the place on the animal it is tied to. */
        struct Link { int tie; juce::Rectangle<int> box; bool above; juce::String title; };
        std::vector<Link> links;
        std::function<void (Part)> onHover;

        /** The parameter a part is, or nullptr for one that is none. */
        virtual const char* controlFor (Part) const = 0;
        /** 1: dragged up, its control goes up; -1 where down is more (an animal pulled down to go deeper). */
        virtual float sense (Part) const { return 1.0f; }
        /** For a part that is moved two ways at once: the parameter that goes across, or nullptr. */
        virtual const char* acrossFor (Part) const { return nullptr; }

        //==============================================================================
        /** Whether what is shown is the finished picture: the fine kind of everything. */
        bool pictureReady() const
        {
            const std::lock_guard<std::mutex> g (lock);
            if (water == nullptr || water->serial != serial || ! water->fine) return false;
            const auto f = frames.find (Kind::key (pose)); return f != frames.end() && f->second->fine;
        }
        /** The picture as it should be now, waited for (a test's, or a picture for the manual). */
        bool waitForPicture (int ms)
        {
            ask();
            const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
            while (juce::Time::getMillisecondCounter() < until)
            {
                if (pictureReady()) { shownKey = Kind::key (pose); repaint(); return true; }
                if (! moving) patient = true;
                notify(); juce::Thread::sleep (4);
            }
            return false;
        }
        /** Turned by hand (radians); 0 and 0 is how the window opens. */
        void turnTo (float yaw, float pitch) { turnYaw = yaw; turnPitch = juce::jlimit (-0.95f, 1.15f, pitch); moving = true; settle = 6; ask(); }
        float yawNow() const { return turnYaw; }

        Part partAt (juce::Point<float> at) const
        {
            auto f = frameShown(); if (f == nullptr) return Part::none;
            const auto top = onTop (*f, at); return top != Part::none ? top : f->partAt (at);
        }
        /** For the self-test: a place in the window where this part shows, or (-1, -1). */
        juce::Point<float> placeOf (Part p) const
        {
            juce::Point<double> sum; int n = 0;
            for (int y = 1; y < getHeight(); y += 2) for (int x = 1; x < getWidth(); x += 2) if (partAt ({ (float) x, (float) y }) == p) { sum += juce::Point<double> (x, y); ++n; }
            if (n == 0) return { -1, -1 };
            const auto mid = (sum / (double) n).toFloat(); juce::Point<float> best { -1, -1 };
            for (int y = 1; y < getHeight(); y += 2) for (int x = 1; x < getWidth(); x += 2)
                if (const juce::Point<float> q ((float) x, (float) y); partAt (q) == p && (best.x < 0 || q.getDistanceFrom (mid) < best.getDistanceFrom (mid))) best = q;
            return best;
        }
        int pixelsOf (Part p) const { auto f = frameShown(); return f == nullptr ? 0 : 4 * (int) std::count (f->part.begin(), f->part.end(), (std::uint8_t) p); }
        const Pose& poseNow() const { return pose; }
        float lightNow (int k) const { return lamp[(size_t) k]; }
        /** One step of the picture's clock (the timer's; a test's too). */
        void step (double seconds) { tick (seconds); }
        /** How many poses (each quick or fine), and how many waters, have been drawn since the window opened. */
        int posesDrawn() const { return posesMade.load(); }
        int watersDrawn() const { return watersMade.load(); }

        //==============================================================================
        void paint (juce::Graphics& g) override
        {
            const auto px = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
            if (std::abs (px - pixelScale) > 0.01f) { pixelScale = px; juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Stage> (this)] { if (safe != nullptr) safe->ask(); }); }
            std::shared_ptr<const Water> under; { const std::lock_guard<std::mutex> l (lock); under = water; }
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            if (under != nullptr) g.drawImageTransformed (under->image, juce::AffineTransform::scale (1.0f / under->scale)); else g.fillAll (col::bg.darker (0.3f));
            auto f = frameShown();
            if (f != nullptr)
            {
                const auto at = juce::AffineTransform::translation ((float) f->x, (float) f->y).scaled (1.0f / f->scale).followedBy (f->moved), half = juce::AffineTransform::scale (2.0f).translated ((float) f->x, (float) f->y).scaled (1.0f / f->scale).followedBy (f->moved);
                drawBehind (g, *f);
                g.setOpacity (1.0f); g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
                g.drawImageTransformed (f->colour, at);
                lightUp (*f); g.drawImageTransformed (glow, half);
                if (hovered != Part::none)
                {
                    if (f->shownLit != hovered) { f->shownLit = hovered; f->litImage = maskOf (*f, hovered); }
                    g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawImageTransformed (f->litImage, half, true);
                }
                drawOver (g, *f);
            }
            drawVeils (g);
            drawLinks (g);
        }
        void resized() override { ask(); }
        void lookAndFeelChanged() override { ask(); }
        void visibilityChanged() override { ask(); }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override { watching = true; pointer = e.getEventRelativeTo (this).position; hover (partAt (pointer)); }
        void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
        void mouseExit (const juce::MouseEvent&) override { hover (Part::none); watching = false; }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            held = partAt (e.position); hover (held); turnFrom = { turnYaw, turnPitch }; heldParam = nullptr; touched (held);
            if (auto* id = controlFor (held)) if (auto* p = proc.apvts.getParameter (id)) { heldParam = p; from = p->getValue(); dragged = 0.0f; p->beginChangeGesture(); }
            heldAcross = nullptr; if (auto* id = acrossFor (held)) if (auto* p = proc.apvts.getParameter (id)) { heldAcross = p; fromAcross = p->getValue(); acrossed = 0.0f; p->beginChangeGesture(); }
            lastY = e.position.y; lastX = e.position.x; gone = {}; still = true;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (e.getDistanceFromDragStart() > 3) still = false;
            if (heldParam != nullptr)
            {
                const bool fine = e.mods.isCommandDown() || e.mods.isCtrlDown(); float dy = lastY - e.position.y;
                if (heldAcross != nullptr)
                {
                    // (moved two ways at once, neither goes by a hand that only shakes: the first few points of each are not counted)
                    auto past = [] (float v) { return v > 5.0f ? v - 5.0f : (v < -5.0f ? v + 5.0f : 0.0f); }; const float dx = e.position.x - lastX, x = past (gone.x), y = past (gone.y); gone += juce::Point<float> (dx, dy); dy = past (gone.y) - y;
                    acrossed += (past (gone.x) - x) / (fine ? 3200.0f : 520.0f); lastX = e.position.x; heldAcross->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, fromAcross + acrossed));
                }
                dragged += sense (held) * dy / (fine ? 1500.0f : 220.0f); lastY = e.position.y;
                heldParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from + dragged));
                return;
            }
            turnTo (turnFrom.x + (float) e.getDistanceFromDragStartX() * 0.0095f, turnFrom.y + (float) e.getDistanceFromDragStartY() * 0.0075f);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            if (heldParam != nullptr) heldParam->endChangeGesture();
            if (heldAcross != nullptr) heldAcross->endChangeGesture();
            const auto let = held; heldParam = heldAcross = nullptr; held = Part::none; if (still && let != Part::none) tapped (let);
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.originalComponent != this) return;
            const auto part = partAt (e.position); auto back = [] (juce::RangedAudioParameter& p) { return p.getDefaultValue(); };
            if (auto* id = controlFor (part)) { set (id, back); if (auto* other = acrossFor (part)) set (other, back); } else goHome = true;
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (e.originalComponent != this) return;
            if (auto* id = controlFor (partAt (e.position))) set (id, [&] (juce::RangedAudioParameter& p) { return juce::jlimit (0.0f, 1.0f, p.getValue() + w.deltaY * 0.25f); });
        }

    protected:
        /** The animal in one pose. Its parts, and where its own lights fall, are kept at half its size. */
        struct Frame
        {
            juce::Image colour; std::vector<std::uint8_t> part; std::vector<Lit> lit;
            mutable juce::Image litImage; mutable Part shownLit = Part::none;
            int x = 0, y = 0, w = 0, h = 0, halfW = 0, halfH = 0, id = nextId(); bool fine = false; float scale = 1.0f;
            Face face; Camera camera; mutable juce::AffineTransform moved;         // moved: where it has been carried since, in the window's points
            juce::Point<float> at (V3 p) const { const auto q = camera.toScreen (p); return juce::Point<float> (q.x / scale, q.y / scale).transformedBy (moved); }
            /** How many of the window's points one of space's is, there. */
            float sizeAt (V3 p) const { return camera.toScreen (p).iw * camera.scale / scale; }
            Part partAt (juce::Point<float> p) const
            {
                if (! moved.isIdentity()) p = p.transformedBy (moved.inverted());
                const int i = juce::roundToInt (std::floor ((p.x * scale - (float) x) * 0.5f)), j = juce::roundToInt (std::floor ((p.y * scale - (float) y) * 0.5f));
                return i >= 0 && j >= 0 && i < halfW && j < halfH ? (Part) part[(size_t) (j * halfW + i)] : Part::none;
            }
            size_t bytes() const { return (size_t) (w * h) * 4 + (size_t) (halfW * halfH) * (1 + sizeof (Lit)); }
        };

        // ---- what each animal says for itself
        virtual View viewNow() const = 0;
        virtual Look lookNow() const = 0;
        /** Moves the pose and the lights on by so many seconds; true if something laid over the picture has changed. */
        virtual bool live (double dt) = 0;
        virtual void drawBehind (juce::Graphics&, const Frame&) {}
        virtual void drawOver (juce::Graphics&, const Frame&) {}
        /** The places on the animal a group of controls can be tied to: the stage takes the one it can reach with the clearest way. */
        virtual void anchors (const Frame&, int tie, std::vector<juce::Point<float>>& out) const = 0;
        virtual bool isLit (int tie) const = 0;
        /** How much worse it makes a line of this group to go over this part, for each few points of it. */
        virtual float crossing (int /*tie*/, Part) const { return 6.0f; }
        virtual bool alike (Part a, Part b) const { return a == b; }
        virtual void touched (Part) {}
        /** A part that was pressed and let go of without being moved. */
        virtual void tapped (Part) {}
        /** A part that is laid over the picture and not in it, if it is there. */
        virtual Part onTop (const Frame&, juce::Point<float>) const { return Part::none; }
        virtual juce::Colour lampColour() const { return juce::Colour (0xff78d7ff); }
        using Laid = std::array<int, 12>;
        /** What is laid over the picture is made anew when any of these numbers changes. Of itself: its own lights. */
        virtual Laid laid() const { Laid to {}; for (size_t k = 0; k < 9; ++k) to[k] = juce::jlimit (0, 511, juce::roundToInt (lamp[k] * 255.0f)); return to; }
        /** Fills it, at half the picture's size, from each point's nine numbers. */
        virtual void layOn (const Frame& f, const Laid& to, juce::Image::BitmapData& d) const
        {
            std::array<juce::PixelARGB, 256> tone; const auto c = lampColour();
            for (int i = 0; i < 256; ++i)
            {
                // (it goes from the light's colour to white as it gets brighter)
                const float s = 1.0f - std::exp (-2.6f * (float) i / 255.0f), white = s * s * 0.75f; auto one = [&] (juce::uint8 v) { return s * mix ((float) v / 255.0f, 1.0f, white); };
                const float r = one (c.getRed()), g = one (c.getGreen()), b = one (c.getBlue()), a = juce::jmax (r, g, b) * (col::lightTheme ? 1.0f : 0.92f), top = juce::jmax (a, r, g, b);
                tone[(size_t) i].setARGB ((juce::uint8) (top * 255.0f), (juce::uint8) (r * 255.0f), (juce::uint8) (g * 255.0f), (juce::uint8) (b * 255.0f));
            }
            for (int y = 0; y < f.halfH; ++y)
                for (int x = 0; x < f.halfW; ++x) { const auto& l = f.lit[(size_t) (y * f.halfW + x)]; int sum = 0; for (size_t k = 0; k < 9; ++k) sum += l[k] * to[k]; *reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y)) = tone[(size_t) juce::jmin (255, sum >> 8)]; }
        }

        Processor& proc;
        Pose pose; std::array<float, 9> lamp {};
        double clock = 0.0; juce::Random random { 277 };
        juce::AffineTransform carried;                  // where the animal has been carried to: it bobs, it is thrown back
        Part hovered = Part::none, held = Part::none;
        bool watching = false; juce::Point<float> pointer;
        float turnYaw = 0.0f, turnPitch = 0.0f;

        float plain (const char* id) const { return proc.raw (id); }
        template <typename Fn> void set (const char* id, Fn&& to) { if (auto* p = proc.apvts.getParameter (id)) { const float v = to (*p); p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); } }
        std::shared_ptr<Frame> frameShown() const
        {
            const std::lock_guard<std::mutex> l (lock);
            if (auto it = frames.find (shownKey); it != frames.end()) last = it->second; else if (last == nullptr && ! frames.empty()) last = frames.begin()->second;
            if (last != nullptr) last->moved = carried;
            return last;
        }
        juce::Rectangle<int> animalArea() const { return { 60, 40, juce::jmax (10, getWidth() - 120), juce::jmax (10, getHeight() - 80) }; }
        /** A light's halo in the water. */
        static void halo (juce::Graphics& g, juce::Point<float> at, float r, juce::Colour c, float bright)
        {
            if (bright <= 0.004f || r < 1.0f) return;
            const float a = juce::jmin (1.0f, bright); juce::ColourGradient q (c.withAlpha (a), at.x, at.y, c.withAlpha (0.0f), at.x + r, at.y, true);
            q.addColour (0.10, c.withAlpha (0.62f * a)); q.addColour (0.28, c.withAlpha (0.27f * a)); q.addColour (0.55, c.withAlpha (0.08f * a));
            g.setGradientFill (q); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at));
        }
        static juce::Image asImage (const Painting& p, Box b)
        {
            juce::Image im (juce::Image::ARGB, juce::jmax (1, b.x1 - b.x0), juce::jmax (1, b.y1 - b.y0), true, juce::SoftwareImageType()); juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            for (int y = b.y0; y < b.y1; ++y)
                for (int x = b.x0; x < b.x1; ++x) { const auto c = p.argb[(size_t) (y * p.w + x)]; reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x - b.x0, y - b.y0))->setARGB ((juce::uint8) (c >> 24), (juce::uint8) (c >> 16), (juce::uint8) (c >> 8), (juce::uint8) c); }
            return im;
        }

    private:
        static int nextId() { static std::atomic<int> n { 0 }; return ++n; }
        struct Water { juce::Image image; float scale = 1.0f; int serial = 0, id = nextId(); bool fine = false; };
        struct Ask { int serial = 0; bool turning = false; float scale = 1.0f; int width = 0, height = 0; View view; Look look; Pose pose; };

        mutable std::mutex lock;
        std::shared_ptr<const Water> water;                                     // guarded by lock, as the next three are
        std::map<std::uint64_t, std::shared_ptr<Frame>> frames; std::vector<std::uint64_t> madeInOrder;
        Ask wanted;
        mutable std::shared_ptr<Frame> last;                                    // the message thread's: what is shown while the next is drawn
        std::atomic<int> posesMade { 0 }, watersMade { 0 };
        std::atomic<bool> stop { false }, putDown { false }, turnedAway { false }, patient { false };  // putDown: leave the fine work, something is needed at once; turnedAway: the water too, it is another one now; patient: nothing has moved for a moment
        int serial = 0, waterShown = 0, frameShownId = 0; std::uint64_t shownKey = 0, keyAsked = 0; float pixelScale = 2.0f;
        Look lookAsked; View viewAsked; juce::Point<int> sizeAsked; bool turningAsked = false; float scaleAsked = 0.0f; double poseSince = 0.0, lastTick = 0.0;
        juce::Image glow; std::array<int, 12> glowFor {}; int glowOf = 0; bool glowLight = false;
        bool moving = false, goHome = false; int settle = 0;
        juce::RangedAudioParameter *heldParam = nullptr, *heldAcross = nullptr; juce::Point<float> turnFrom, gone; float from = 0.0f, dragged = 0.0f, lastY = 0.0f, fromAcross = 0.0f, acrossed = 0.0f, lastX = 0.0f; bool still = true;

        //==============================================================================
        /** Tells the thread what is wanted now. */
        void ask()
        {
            if (getWidth() < 8 || getHeight() < 8) return;
            const auto look = lookNow(); const auto view = viewNow(); const float scale = juce::jlimit (1.0f, 2.0f, pixelScale); const juce::Point<int> size (getWidth(), getHeight());
            const bool fresh = serial == 0 || size != sizeAsked || moving != turningAsked || scale != scaleAsked || ! (look == lookAsked) || view.yaw != viewAsked.yaw || view.pitch != viewAsked.pitch;
            if (fresh) { ++serial; sizeAsked = size; turningAsked = moving; scaleAsked = scale; lookAsked = look; viewAsked = view; }
            const auto key = Kind::key (pose); const double now = juce::Time::getMillisecondCounterHiRes();
            if (fresh || key != keyAsked) { poseSince = now; patient = false; }
            const bool rested = ! patient.load() && now - poseSince > 140.0; if (rested) patient = true;       // (nothing has moved for a moment: time for the fine pictures)
            if (! fresh && key == keyAsked) { if (rested) notify(); return; }
            keyAsked = key; bool missing = fresh;
            { const std::lock_guard<std::mutex> g (lock); wanted = { serial, moving, scale, size.x, size.y, view, look, Kind::rounded (pose) }; missing = missing || frames.count (key) == 0; }
            if (missing) putDown = true;
            if (fresh) turnedAway = true;
            notify();
        }

        void run() override
        {
            const auto skin = sharedByAll<typename Kind::Skin> (stop); if (skin == nullptr) return;
            typename Kind::Renderer quick, careful; quick.stop = &stop; careful.stop = &putDown; quick.skin = careful.skin = skin;
            Painting a, s; int drawn = 0;
            while (! threadShouldExit())
            {
                putDown = stop.load(); turnedAway = stop.load();
                Ask k; std::shared_ptr<Frame> f; std::shared_ptr<const Water> under;
                { const std::lock_guard<std::mutex> g (lock); k = wanted; under = water; }
                if (k.serial == 0) { wait (-1); continue; }
                const auto key = Kind::key (k.pose); const float quickScale = k.turning ? 0.75f : juce::jmin (1.5f, k.scale);
                auto behind = [&] (float scale, bool fine)
                {
                    auto o = std::make_shared<Water>(); s.stop = fine ? &turnedAway : &stop; Kind::water (s, k.view, juce::roundToInt ((float) k.width * scale), juce::roundToInt ((float) k.height * scale), k.look);
                    if (s.stopped()) return std::shared_ptr<Water>();         // (left half drawn: the window shuts, or it is seen from elsewhere now)
                    o->image = asImage (s, { 0, 0, s.w, s.h }); o->scale = scale; o->serial = k.serial; o->fine = fine; ++watersMade; return o;
                };
                // ---- 1. a new view: all of it at once, roughly
                if (k.serial != drawn)
                {
                    auto o = behind (0.5f, false); if (o == nullptr) return; f = drawFrame (quick, a, k, quickScale, false); if (threadShouldExit()) return;
                    { const std::lock_guard<std::mutex> l (lock); water = o; frames.clear(); madeInOrder.clear(); keep (key, f); }
                    drawn = k.serial; ++posesMade; triggerAsyncUpdate(); continue;
                }
                { const std::lock_guard<std::mutex> l (lock); if (auto it = frames.find (key); it != frames.end()) f = it->second; }
                // ---- 2. a pose that is not there yet: quickly
                if (f == nullptr)
                {
                    f = drawFrame (quick, a, k, quickScale, false); if (threadShouldExit()) return;
                    { const std::lock_guard<std::mutex> l (lock); keep (key, f); }
                    ++posesMade; triggerAsyncUpdate(); continue;
                }
                // ---- 3. and when there is time, finely
                if (! k.turning && ! under->fine) { auto o = behind (k.scale, true); if (o == nullptr) continue; { const std::lock_guard<std::mutex> l (lock); water = o; } triggerAsyncUpdate(); continue; }
                const bool again = seen (key);
                if (! k.turning && ! f->fine && (patient.load() || again))
                {
                    auto n = drawFrame (careful, a, k, Kind::rounds (k.pose) ? juce::jmin (1.6f, k.scale) : k.scale, true);       // (a round is many pictures: a little smaller)
                    if (threadShouldExit()) return;
                    if (putDown.load()) continue;
                    { const std::lock_guard<std::mutex> l (lock); keep (key, n); }
                    ++posesMade; triggerAsyncUpdate(); continue;
                }
                wait (-1);
            }
        }
        std::map<std::uint64_t, int> asked; std::uint64_t askedLast = 0;        // the drawing thread's: how often a pose has come round
        bool seen (std::uint64_t key) { if (key != askedLast) { askedLast = key; if (asked.size() > 600) asked.clear(); ++asked[key]; } return asked[key] >= 2; }
        /** (with the lock) At most so many bytes of poses are kept, the newest. */
        void keep (std::uint64_t key, std::shared_ptr<Frame> f)
        {
            if (frames.count (key) == 0) madeInOrder.push_back (key);
            frames[key] = std::move (f); size_t all = 0; for (auto& q : frames) all += q.second->bytes();
            while (all > (size_t) 170 * 1024 * 1024 && madeInOrder.size() > 40)
            {
                const auto old = madeInOrder.front(); madeInOrder.erase (madeInOrder.begin());
                if (old == key) { madeInOrder.push_back (old); continue; }
                all -= frames[old]->bytes(); frames.erase (old);
            }
        }
        static std::shared_ptr<Frame> drawFrame (typename Kind::Renderer& r, Painting& p, const Ask& k, float scale, bool fine)
        {
            const int w = juce::roundToInt ((float) k.width * scale), h = juce::roundToInt ((float) k.height * scale); auto f = std::make_shared<Frame>();
            r.scheme = k.look; r.setPose (k.view, w, h, k.pose, fine); if (p.w != w || p.h != h) p.size (w, h);
            const auto box = r.extent(); if (r.stopped()) return f;
            r.paint (p, box); if (r.stopped()) return f;
            f->x = box.x0; f->y = box.y0; f->w = juce::jmax (0, box.x1 - box.x0); f->h = juce::jmax (0, box.y1 - box.y0); f->scale = scale; f->fine = fine; f->halfW = (f->w + 1) / 2; f->halfH = (f->h + 1) / 2;
            f->colour = asImage (p, box); f->part.resize ((size_t) (f->halfW * f->halfH)); f->lit.resize (f->part.size());
            for (int y = 0; y < f->halfH; ++y)
                for (int x = 0; x < f->halfW; ++x)
                {
                    const auto o = (size_t) (y * f->halfW + x); const int x0 = box.x0 + x * 2, x1 = juce::jmin (box.x1 - 1, x0 + 1), y0 = (box.y0 + y * 2) * p.w, y1 = juce::jmin (box.y1 - 1, box.y0 + y * 2 + 1) * p.w;
                    const auto &a = p.lit[(size_t) (y0 + x0)], &b = p.lit[(size_t) (y0 + x1)], &c = p.lit[(size_t) (y1 + x0)], &d = p.lit[(size_t) (y1 + x1)];
                    f->part[o] = p.part[(size_t) (y1 + x1)]; for (size_t q = 0; q < 9; ++q) f->lit[o][q] = (std::uint8_t) ((a[q] + b[q] + c[q] + d[q] + 2) / 4);
                    if constexpr (requires { Kind::numbered; }) { const Lit* most = &a; for (auto* l : { &b, &c, &d }) if ((*l)[1] + (*l)[4] > (*most)[1] + (*most)[4]) most = l; f->lit[o][0] = (*most)[0]; }     // (a number is not averaged)
                }
            f->face = r.faceNow(); f->camera = Camera (k.view, w, h); return f;
        }
        juce::Image maskOf (const Frame& f, Part which) const
        {
            juce::Image im (juce::Image::SingleChannel, juce::jmax (1, f.halfW), juce::jmax (1, f.halfH), true, juce::SoftwareImageType()); juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < f.halfH; ++y) for (int x = 0; x < f.halfW; ++x) if (alike ((Part) f.part[(size_t) (y * f.halfW + x)], which)) *d.getPixelPointer (x, y) = 255;
            return im;
        }
        /** What is laid over it, as it is now: one picture, made anew only when that or the pose changes. */
        void lightUp (const Frame& f)
        {
            const auto to = laid(); if (glowOf == f.id && to == glowFor && glowLight == col::lightTheme && glow.isValid()) return;
            glowOf = f.id; glowFor = to; glowLight = col::lightTheme;
            if (! glow.isValid() || glow.getWidth() != juce::jmax (1, f.halfW) || glow.getHeight() != juce::jmax (1, f.halfH)) glow = juce::Image (juce::Image::ARGB, juce::jmax (1, f.halfW), juce::jmax (1, f.halfH), true, juce::SoftwareImageType());
            juce::Image::BitmapData d (glow, juce::Image::BitmapData::writeOnly); layOn (f, to, d);
        }

        //==============================================================================
        void handleAsyncUpdate() override { showNewest(); }
        void showNewest()
        {
            bool changed = false, moved = false;
            {
                const std::lock_guard<std::mutex> l (lock);
                // (while poses are asked for faster than they are drawn, the one drawn last is shown)
                const auto key = Kind::key (pose), to = frames.count (key) != 0 ? key : (madeInOrder.empty() ? shownKey : madeInOrder.back()); shownKey = to;
                const int w = water != nullptr ? water->id : 0, f = frames.count (to) != 0 ? frames[to]->id : 0; changed = w != waterShown; moved = f != frameShownId; waterShown = w; frameShownId = f;
            }
            if (changed) repaint(); else if (moved) repaint (animalArea());
        }
        void timerCallback() override
        {
            if (! isShowing()) { lastTick = 0.0; return; }
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001; tick (lastTick > 0.0 ? juce::jlimit (0.0, 0.2, t - lastTick) : 1.0 / 30.0); lastTick = t;
        }
        void tick (double dt)
        {
            clock += dt; const bool over = live (dt);
            if (goHome)
            {
                auto near = [] (float a) { return tonkori::ui::motion::reduced() || std::abs (a) < 0.003f ? 0.0f : a * 0.70f; };
                turnYaw = near (std::remainder (turnYaw, 2.0f * pi)); turnPitch = near (turnPitch); goHome = turnYaw != 0.0f || turnPitch != 0.0f; moving = true; settle = 4;
            }
            if (moving && ! goHome && --settle <= 0) moving = false;
            ask(); showNewest(); if (over) repaint (animalArea());
        }
        void hover (Part p)
        {
            if (heldParam != nullptr) p = held;
            if (p == hovered) return;
            hovered = p; setMouseCursor (controlFor (p) != nullptr ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor);
            if (onHover != nullptr) onHover (p);
            repaint();
        }

        //==============================================================================
        void drawVeils (juce::Graphics& g) const
        {
            const auto c = col::lightTheme ? col::bg : col::bg.darker (0.5f); const float h = (float) rowHeight + 22.0f, w = (float) getWidth(), bottom = (float) getHeight();
            auto veil = [&] (float from0, float to, juce::Rectangle<float> r) { juce::ColourGradient v (c.withAlpha (0.90f), 0, from0, c.withAlpha (0.0f), 0, to, false); v.addColour (0.62, c.withAlpha (0.76f)); g.setGradientFill (v); g.fillRect (r); };
            veil (0.0f, h, { 0, 0, w, h }); veil (bottom, bottom - h, { 0, bottom - h, w, h });
        }
        struct Way { juce::Point<float> from, knee, end; int choice = -1; };
        /** From the group's edge up or down, then across to the place: with as little of the animal under it as there can be. It
            keeps to the way it has unless another is clearly better, so it does not jump about as the animal moves. */
        Way wayFor (const Frame& f, const Link& l, int had, const std::vector<Way>& others) const
        {
            std::vector<juce::Point<float>> ends; anchors (f, l.tie, ends); Way best; float least = 1.0e9f;
            const float left = (float) l.box.getX() + 10.0f, right = (float) l.box.getRight() - 10.0f, y = l.above ? (float) l.box.getBottom() + 2.0f : (float) l.box.getY() - 2.0f;
            for (int e = 0; e < (int) ends.size(); ++e)
                for (int k = 0; k < 3; ++k)
                {
                    const auto end = ends[(size_t) e]; const float x = k == 0 ? juce::jlimit (left, right, end.x) : (k == 1 ? left : right); if (k > 0 && x == juce::jlimit (left, right, end.x)) continue;
                    Way w; w.from = { x, y }; w.knee = { x, l.above ? juce::jmax (y + 6.0f, end.y - std::abs (end.x - x)) : juce::jmin (y - 6.0f, end.y + std::abs (end.x - x)) }; w.end = end; w.choice = e * 3 + k;
                    const float one = w.from.getDistanceFrom (w.knee), two = w.knee.getDistanceFrom (w.end); float cost = 0.12f * (one + two) + 200.0f * (l.above ? juce::jmax (0.0f, w.knee.y > end.y + 40.0f ? 1.0f : 0.0f) : (w.knee.y < end.y - 40.0f ? 1.0f : 0.0f));
                    for (float d = 0.0f; d < one + two - 9.0f; d += 6.0f) { const auto q = d < one ? w.from + (w.knee - w.from) * (d / juce::jmax (1.0f, one)) : w.knee + (w.end - w.knee) * ((d - one) / juce::jmax (1.0f, two)); const auto part = f.partAt (q); if (part != Part::none) cost += crossing (l.tie, part); }
                    for (auto& o : others) if (o.choice >= 0) for (auto [a, b] : { std::pair { w.from, w.knee }, { w.knee, w.end } }) for (auto [c, d] : { std::pair { o.from, o.knee }, { o.knee, o.end } }) if (juce::Line<float> (a, b).intersects (juce::Line<float> (c, d))) cost += 90.0f;
                    if (w.choice == had) cost -= 45.0f;
                    if (cost < least) { least = cost; best = w; }
                }
            return best;
        }
        std::vector<int> ways; int waysOf = 0; juce::AffineTransform waysAt; std::vector<Way> waysNow;
        void drawLinks (juce::Graphics& g)
        {
            auto f = frameShown();
            if (f != nullptr && (waysOf != f->id || waysNow.size() != links.size() || ! (waysAt == f->moved)))
            {
                if (ways.size() != links.size()) ways.assign (links.size(), -1);
                waysOf = f->id; waysAt = f->moved; waysNow.assign (links.size(), {}); for (size_t k = 0; k < links.size(); ++k) if (links[k].tie >= 0) { waysNow[k] = wayFor (*f, links[k], ways[k], waysNow); ways[k] = waysNow[k].choice; }
            }
            for (size_t k = 0; k < links.size(); ++k)
            {
                const auto& l = links[k]; const bool lit = isLit (l.tie);
                if (f != nullptr && waysNow[k].choice >= 0)
                {
                    const auto& w = waysNow[k]; juce::Path p; p.startNewSubPath (w.from); p.lineTo (w.knee); p.lineTo (w.end);
                    g.setColour ((col::lightTheme ? col::text : juce::Colours::white).withAlpha (lit ? 0.95f : 0.45f)); g.strokePath (p, juce::PathStrokeType (lit ? 1.6f : 1.0f));
                    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (w.end)); g.drawEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (w.end), 1.0f);
                }
                g.setColour (lit ? col::text : col::textDim); g.setFont (font (11.0f, true));
                g.drawText (l.title.toUpperCase(), l.box.withHeight (14).reduced (4, 0), juce::Justification::centredLeft);
            }
        }
    };

    //==============================================================================
    /** The window's contents: the animal, and the controls round it. */
    template <typename TheStage>
    class Panel : public juce::Component
    {
    public:
        static constexpr int width = 980, height = 590;
        template <typename... More>
        explicit Panel (Processor& p, More&... more) : stage (p, more...), proc (p)
        {
            addAndMakeVisible (stage); stage.onHover = [this] (typename TheStage::Part part) { hint (part); };
            help.setFont (font (11.0f)); help.setColour (juce::Label::textColourId, col::textDim); help.setJustificationType (juce::Justification::centredRight); help.setInterceptsMouseClicks (false, false); help.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (help); addMouseListener (&stage, true);            // it watches the pointer over the controls too
        }
        ~Panel() override { removeMouseListener (&stage); }

        void resized() override
        {
            stage.setBounds (getLocalBounds()); stage.links.clear();
            for (int r = 0; r < 2; ++r)
            {
                static constexpr int knobW = 72, menuW = 148, inside = 6; auto wide = [] (juce::Component* c) { return dynamic_cast<juce::ComboBox*> (c) != nullptr || dynamic_cast<Pair*> (c) != nullptr ? menuW : knobW; };
                int need = 0; for (auto& grp : rows[r]) { for (auto* c : grp.items) need += wide (c); need += 2 * inside; }
                const int gap = r == 1 ? 14 : juce::jmax (4, (getWidth() - 24 - need) / juce::jmax (1, (int) rows[r].size() - 1)); int x = 12; const int y = r == 0 ? 8 : getHeight() - TheStage::rowHeight + 4;
                for (auto& grp : rows[r])
                {
                    int w = 2 * inside; for (auto* c : grp.items) w += wide (c);
                    int at = x + inside;
                    for (auto* c : grp.items) { const int cw = wide (c); if (dynamic_cast<Pair*> (c) != nullptr) c->setBounds (at + 3, y + 28, cw - 8, 58); else if (cw == menuW) c->setBounds (at + 3, y + 46, cw - 8, 22); else c->setBounds (at + 1, y + 15, cw - 2, 84); at += cw; }
                    stage.links.push_back ({ grp.tie, { x, y, w, TheStage::rowHeight - 12 }, r == 0, grp.title }); x += w + gap;
                }
            }
            help.setBounds (helpAt());
        }

        TheStage stage;

    protected:
        /** Two menus, one over the other, in the place of one. */
        struct Pair : juce::Component { juce::Component *one = nullptr, *two = nullptr; void resized() override { if (one != nullptr) one->setBounds (0, 0, getWidth(), 22); if (two != nullptr) two->setBounds (0, 34, getWidth(), 22); } };
        juce::Component* pair (juce::Component* one, juce::Component* two) { auto* p = pairs.add (new Pair()); p->one = one; p->two = two; p->addAndMakeVisible (one); p->addAndMakeVisible (two); addAndMakeVisible (p); return p; }
        virtual juce::Rectangle<int> helpAt() const { return { getWidth() - 372, getHeight() - 26, 360, 16 }; }
        struct Grp { int tie; juce::String title; std::vector<juce::Component*> items; };
        std::vector<Grp> rows[2]; juce::String resting = "Drag a part to set it, the water to turn it";
        juce::Component* knob (const char* id, const char* label) { auto* k = knobs.add (new Knob (proc, id, label)); addAndMakeVisible (k); return k; }
        juce::Component* menu (const char* id, const char* tip) { auto* c = menus.add (new Choice (proc, id)); c->setTooltip (tip); addAndMakeVisible (c); return c; }
        juce::Component* press (const char* id, const char* text, const char* tip) { auto* b = switches.add (new Toggle (proc, id, text)); b->setTooltip (tip); addAndMakeVisible (b); return b; }
        void hint (typename TheStage::Part part)
        {
            juce::String t = resting; if (auto* id = stage.controlFor (part)) if (auto* p = proc.apvts.getParameter (id)) { t = (stage.sense (part) < 0.0f ? "Drag down for more: " : "Drag up or down: ") + p->getName (40); if (auto* other = stage.acrossFor (part)) if (auto* q = proc.apvts.getParameter (other)) t << ", or across: " << q->getName (40).fromLastOccurrenceOf (" ", false, false); }
            help.setText (t, juce::dontSendNotification);
        }

    private:
        Processor& proc; juce::OwnedArray<Pair> pairs; juce::OwnedArray<Knob> knobs; juce::OwnedArray<Choice> menus; juce::OwnedArray<Toggle> switches; juce::Label help;
    };
}
