#pragma once

#include "CreatureStage.h"
#include "PalliumRender.h"

/*  Pallium's window: the vampire squid itself, in three dimensions (PalliumModel.h, PalliumRender.h), in the deep, seen by a
    faint lamp and by its own lights.

    What a person can do with it (CreatureStage.h): take hold of a part and drag up or down. The web is Turn: it is drawn up
    over the body, inside out. The lights at the arms' tips are Glow, the two large ones by the fins how long it lasts, the
    mantle the cloud, the fins how quick it is, the eyes what counts as silence, the thread its snow.

    What it shows of the sound: each arm's light is as bright as the lights of its pitch are, low to high round the skirt, and
    lights the animal and the water. Each hit lets go a cloud of sparks from the tips. The ball at the end of its thread grows
    with what is gathered, and sinks away when it falls. It beats slowly while there is something to hear, looks at the
    pointer, and blinks. */

namespace tonkori::fx::pallium3d
{
    /** What the sound is doing, written by the audio thread. */
    struct Live
    {
        std::array<std::atomic<float>, 8> lights {};
        std::atomic<float> glow { 0.0f }, turn { 0.0f }, gathered { 0.0f }, falling { 0.0f }, peak { 0.0f };
        std::atomic<int> hits { 0 };
    };

    struct Kind
    {
        using Pose = pallium3d::Pose; using Part = pallium3d::Part; using Face = pallium3d::Face; using Look = pallium3d::Look; using Skin = pallium3d::Skin; using Renderer = pallium3d::Renderer;
        static constexpr const char* name = "Pallium";
        static constexpr int beats = 36;                                        // how many pictures its slow beat is

        static float to (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; }
        static Pose rounded (const Pose& p)
        {
            Pose q; q.turn = to (p.turn, 24.0f); q.swim = (float) (juce::roundToInt (p.swim * (float) beats) % beats) / (float) beats; q.shut = to (p.shut, 3.0f);
            q.gazeX = to (p.gazeX, 2.0f); q.gazeY = to (p.gazeY, 2.0f); return q;
        }
        static std::uint64_t key (const Pose& p)
        {
            const auto q = rounded (p); std::uint64_t k = 0;
            auto add = [&] (float v, float steps, int most) { k = k * (std::uint64_t) (most + 1) + (std::uint64_t) juce::jlimit (0, most, juce::roundToInt (v * steps)); };
            add (q.turn, 24.0f, 24); add (q.swim, (float) beats, beats); add (q.shut, 3.0f, 3); add (q.gazeX + 1.0f, 2.0f, 4); add (q.gazeY + 1.0f, 2.0f, 4); return k + 1;
        }
        static bool rounds (const Pose& p) { return p.swim > 0.001f; }
        static void water (Painting& out, const View& v, int w, int h, const Look& l) { drawDeep (out, v, w, h, l); }
    };

    class Stage : public creature::Stage<Kind>
    {
    public:
        enum Tie { eyes, mantle, fins, thread, tips, web };

        Stage (Processor& p, pallium3d::Live& l) : creature::Stage<Kind> (p), sound (l) { hitsShown = sound.hits.load(); for (int k = 0; k < 44; ++k) flakes.push_back ({ somewhere(), hash (k, 1, 5) }); }

        const char* controlFor (Part p) const override
        {
            switch (p)
            {
                case Part::web: return "turn"; case Part::tips: return "glow"; case Part::lamps: return "glowTime"; case Part::mantle: return "cloud";
                case Part::fins: return "quick"; case Part::eyes: return "air"; case Part::thread: return "snow"; case Part::none: default: return nullptr;
            }
        }
        int sparksNow() const { return (int) sparks.size(); }
        float ballNow() const { return ball; }
        float fallingNow() const { return falling; }

    protected:
        View viewNow() const override { View v; v.yaw = -0.95f + turnYaw; v.pitch = 0.10f + turnPitch; v.distance = 15.5f; v.zoom = 3.72f; v.target = { 0.18f, -0.66f, 0.0f }; return v; }
        Look lookNow() const override
        {
            Look l; l.light = col::lightTheme; auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colours::white, 0.60f)); l.low = asLight (col::bg.interpolatedWith (juce::Colour (0xff9fb8c4), 0.35f)); }
            return l;
        }
        bool alike (Part a, Part b) const override { return a == b; }
        void touched (Part p) override { if (p == Part::eyes) blinkFor = 0.17; }        // poked in the eye, it blinks

        bool live (double dt) override
        {
            const bool still = tonkori::ui::motion::reduced(); auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.07), slow = 1.0f - (float) std::exp (-dt / 0.22), peak = sound.peak.exchange (0.0f); bool changed = false;
            quiet = peak > 0.0005f ? 0.0 : quiet + dt;

            // the cloak goes where the control is, even while no sound comes
            pose.turn = near (pose.turn, plain ("turn") * 0.01f, quick);
            const bool swims = ! still && quiet < 1.5; if (swims) swim += dt / 4.2;
            pose.swim = (float) (swim - std::floor (swim));

            // (swimming, it blinks at two places of its beat and looks ahead, so each round of it is the same pictures)
            blinkIn -= dt; blinkFor -= dt;
            if (blinkIn < 0.0 && (! swims || juce::roundToInt (pose.swim * (float) Kind::beats) % (Kind::beats / 2) == 6)) { blinkIn = 2.0 + 4.0 * random.nextDouble(); blinkFor = 0.17; }
            pose.shut = blinkFor > 0.0 && ! still ? 1.0f : near (pose.shut, 0.0f, 0.75f);
            glanceIn -= dt; if (glanceIn < 0.0) { glanceIn = 3.0 + 4.0 * random.nextDouble(); glance = random.nextInt (3) * 0.5f - 0.5f; }
            float gx = still || swims ? 0.0f : glance, gy = 0.0f;
            if (watching) { gx = juce::jlimit (-1.0f, 1.0f, -(pointer.x - (float) getWidth() * 0.5f) / 260.0f); gy = juce::jlimit (-1.0f, 1.0f, -(pointer.y - (float) getHeight() * 0.42f) / 200.0f); }
            pose.gazeX = near (pose.gazeX, gx, slow); pose.gazeY = near (pose.gazeY, gy, slow);

            // its lights: as bright as the sound's (by its loudness in dB, so a fading one is seen to the end), and a glimmer of its own so it is never quite dark
            const float own = 0.10f + 0.10f * plain ("glow") * 0.01f;
            float top = 0.0f;
            for (int k = 0; k < 8; ++k)
            {
                const float to = own * (still ? 1.0f : 0.80f + 0.20f * (float) std::sin (clock * 0.9 + k * 1.9)) + 1.25f * std::pow (clamp01 ((juce::Decibels::gainToDecibels (sound.lights[(size_t) k].load(), -100.0f) + 62.0f) / 54.0f), 1.7f); top = juce::jmax (top, to);
                auto& l = lamp[(size_t) k]; const float was = l; l = near (l, to, to > l ? 0.75f : 0.40f); changed = changed || std::abs (l - was) > 0.004f;
            }
            { auto& l = lamp[8]; const float was = l; l = near (l, 0.22f + 0.85f * juce::jmin (1.0f, top), slow); changed = changed || std::abs (l - was) > 0.004f; }

            // the thread: the ball grows, and the old one sinks away
            const float fell = sound.falling.load(), has = sound.gathered.load() * juce::jmin (1.0f, plain ("snow") * 0.05f);
            if (fell > 0.0f && falling <= 0.0f) { ballFell = juce::jmax (0.15f, ball); ball = 0.0f; }
            changed = changed || fell != falling || std::abs (ball - has) > 0.004f; falling = fell; ball = near (ball, has, slow);

            auto f = frameShown();
            if (const int n = sound.hits.load(); n != hitsShown)
            {
                hitsShown = n; const float cloud = plain ("cloud") * 0.01f;
                if (f != nullptr && cloud > 0.01f && ! still)
                    for (int k = juce::roundToInt (10.0f + 50.0f * cloud); --k >= 0 && sparks.size() < 260;)
                    {
                        const V3 at = f->face.tips[random.nextInt (8)], out = unit (V3 { random.nextFloat() - 0.5f, random.nextFloat() - 0.35f, random.nextFloat() - 0.5f });
                        sparks.push_back ({ at, out * (0.5f + 1.9f * random.nextFloat()), 0.0f, 0.5f + 0.4f * plain ("cloudTime") * 0.001f * (0.4f + 1.2f * random.nextFloat()), random.nextFloat() });
                    }
            }
            for (auto& s : sparks) { s.age += (float) dt; s.at = s.at + s.go * (float) dt; s.go = s.go * (float) std::exp (-1.5 * dt) + V3 { 0, 0.05f * (float) dt, 0 }; }
            changed = changed || ! sparks.empty(); sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.age > s.life; }), sparks.end());

            // what drifts down, and what the thread catches
            if (! still && (quiet < 1.5 || watching))
            {
                changed = true;
                for (auto& q : flakes) { q.at.y -= (float) dt * (0.10f + 0.16f * q.own); q.at.x += (float) dt * 0.05f * (float) std::sin (clock * 0.4 + q.own * 20.0); if (q.at.y < -5.0f) { q.at = somewhere(); q.at.y = 5.0f; } }
                if (plain ("snow") > 1.0f && f != nullptr && quiet < 0.3 && crumbs.size() < 14 && random.nextFloat() < (float) dt * 9.0f) crumbs.push_back ({ f->face.threadEnd + V3 { 2.4f * (random.nextFloat() - 0.5f), 0.8f + 1.6f * random.nextFloat(), 2.4f * (random.nextFloat() - 0.5f) }, 0.0f });
            }
            for (auto& q : crumbs) q.age += (float) dt / 2.2f;
            changed = changed || ! crumbs.empty(); crumbs.erase (std::remove_if (crumbs.begin(), crumbs.end(), [] (const Crumb& q) { return q.age > 1.0f; }), crumbs.end());
            return changed;
        }

        void drawBehind (juce::Graphics& g, const Frame& f) override
        {
            if (! ballShows (f)) drawBalls (g, f);
            // (a light the animal hides shines round it)
            for (int k = 0; k < 8; ++k) halo (g, f.at (f.face.tips[k]), f.sizeAt (f.face.tips[k]) * (0.60f + 1.05f * lamp[(size_t) k]), tone(), strength() * lamp[(size_t) k] * 0.72f);
            const float middle = f.camera.toScreen (f.face.mantle).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw < middle) flake (g, f, q.at, q.own);
        }
        void drawOver (juce::Graphics& g, const Frame& f) override
        {
            for (int k = 0; k < 8; ++k) if (partAt (f.at (f.face.tips[k])) == Part::tips) { halo (g, f.at (f.face.tips[k]), f.sizeAt (f.face.tips[k]) * (0.22f + 0.30f * lamp[(size_t) k]), tone(), strength() * lamp[(size_t) k] * 0.75f); core (g, f, f.face.tips[k], lamp[(size_t) k], 0.05f); }
            for (auto l : f.face.lamps) if (partAt (f.at (l)) == Part::lamps) halo (g, f.at (l), f.sizeAt (l) * (0.26f + 0.40f * lamp[8]), tone(), strength() * lamp[8] * 0.55f);
            const float middle = f.camera.toScreen (f.face.mantle).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw >= middle) flake (g, f, q.at, q.own);
            for (auto& q : crumbs) { const float t = smooth (0.0f, 1.0f, q.age); const auto at = f.at (mix (q.from, f.face.threadEnd, t * t)); const float r = 1.5f; g.setColour (snowColour().withAlpha (0.85f * juce::jmin (1.0f, 5.0f * q.age))); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at)); }
            if (ballShows (f)) drawBalls (g, f);
            for (auto& s : sparks)
            {
                const float t = s.age / s.life, a = juce::jmin (1.0f, 12.0f * t) * (1.0f - t) * (0.55f + 0.45f * (float) std::sin (s.age * 9.0 + s.own * 40.0)); if (a <= 0.02f) continue;
                if (! dot.isValid() || dotLight != col::lightTheme) makeDot();
                const auto at = f.at (s.at); const float r = f.sizeAt (s.at) * (0.05f + 0.09f * s.own); g.setOpacity (a); g.drawImage (dot, juce::Rectangle<float> (r * 2, r * 2).withCentre (at)); g.setOpacity (1.0f);
            }
        }

        void anchors (const Frame& f, int t, std::vector<juce::Point<float>>& out) const override
        {
            // (those that show; if none does, where they would be)
            auto showing = [&] (const V3* at, int n, Part part) { for (int k = 0; k < n; ++k) if (const auto q = f.at (at[k]); f.partAt (q) == part) out.push_back (q); if (out.empty()) for (int k = 0; k < n; ++k) out.push_back (f.at (at[k])); };
            switch (t)
            {
                case eyes:
                {
                    V3 rim[10]; int n = 0; const V3 r = f.camera.right, u = f.camera.upward, near = -f.camera.forward;
                    for (int k = 0; k < 2; ++k) for (auto [x, y] : { std::pair<float, float> { -0.33f, 0.12f }, { -0.22f, 0.28f }, { 0.0f, 0.36f }, { 0.22f, 0.28f }, { 0.33f, 0.12f } }) rim[n++] = f.face.eyes[k] + r * x + u * y + near * 0.12f;
                    showing (rim, n, Part::eyes); break;
                }
                case mantle: showing (f.face.crown, 6, Part::mantle); break;
                case fins:   showing (f.face.finTip, 2, Part::fins); break;
                case thread: out.push_back (f.at (f.face.threadEnd)); break;
                case tips:   showing (f.face.tips, 8, Part::tips); break;
                default:     showing (f.face.webs, 16, Part::web); break;
            }
        }
        float crossing (int, Part part) const override { return part == Part::eyes ? 22.0f : 6.0f; }
        bool isLit (int t) const override
        {
            switch (t) { case eyes: return hovered == Part::eyes; case mantle: return hovered == Part::mantle; case fins: return hovered == Part::fins; case thread: return hovered == Part::thread; case tips: return hovered == Part::tips || hovered == Part::lamps; default: return hovered == Part::web; }
        }

    private:
        pallium3d::Live& sound;
        double swim = 0.0, quiet = 10.0, blinkIn = 2.4, blinkFor = 0.0, glanceIn = 1.5; float glance = 0.0f, falling = 0.0f, ball = 0.0f, ballFell = 0.3f; int hitsShown = 0;
        struct Spark { V3 at, go; float age, life, own; }; struct Flake { V3 at; float own; }; struct Crumb { V3 from; float age; };
        std::vector<Spark> sparks; std::vector<Flake> flakes; std::vector<Crumb> crumbs; juce::Image ballPicture, dot; bool ballLight = false, dotLight = false;

        // ---- the ball at the end of its thread, and the one that has been let go
        static float ballSize (float of) { return mix (0.05f, 0.34f, std::sqrt (clamp01 (of))); }
        V3 ballAt (const Frame& f) const { return f.face.threadEnd - V3 { 0, ballSize (ball) * 0.6f, 0 }; }
        static bool ballShows (const Frame& f) { return f.partAt (f.at (f.face.threadEnd)) == Part::thread; }
        Part onTop (const Frame& f, juce::Point<float> p) const override { return ball > 0.02f && ballShows (f) && p.getDistanceFrom (f.at (ballAt (f))) < f.sizeAt (ballAt (f)) * ballSize (ball) ? Part::thread : Part::none; }
        void drawBalls (juce::Graphics& g, const Frame& f)
        {
            if (! ballPicture.isValid() || ballLight != col::lightTheme) { ballLight = col::lightTheme; Painting p; drawBall (p, 96, lookNow()); ballPicture = asImage (p, { 0, 0, 96, 96 }); }
            auto put = [&] (V3 at, float size, float solid) { const float r = f.sizeAt (at) * size * 1.15f; g.setOpacity (solid); g.drawImage (ballPicture, juce::Rectangle<float> (r * 2, r * 2).withCentre (f.at (at))); g.setOpacity (1.0f); };
            if (falling > 0.0f) put (f.face.threadEnd - V3 { 0.25f * falling, 0.3f + 3.4f * falling, 0.0f }, ballSize (ballFell), juce::jmin (1.0f, 2.5f * (1.0f - falling)));
            if (ball > 0.02f) put (ballAt (f), ballSize (ball), juce::jmin (1.0f, ball * 12.0f));
        }

        /** A spark: a white point in a soft light of its own colour. */
        void makeDot()
        {
            dotLight = col::lightTheme; dot = juce::Image (juce::Image::ARGB, 48, 48, true, juce::SoftwareImageType()); const auto c = tone(), w = bright();
            for (int y = 0; y < 48; ++y) for (int x = 0; x < 48; ++x) { const float d = std::hypot ((float) x - 23.5f, (float) y - 23.5f) / 24.0f, core_ = std::exp (-d * d * 60.0f), soft = 0.42f * std::pow (juce::jmax (0.0f, 1.0f - d), 2.4f); dot.setPixelAt (x, y, c.interpolatedWith (w, core_).withAlpha (juce::jmin (1.0f, core_ + soft))); }
        }
        V3 somewhere() { return { -6.0f + 12.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat() }; }
        static juce::Colour tone() { return col::lightTheme ? juce::Colour (0xff1c9fe0) : juce::Colour (0xff6fd2ff); }
        static juce::Colour bright() { return col::lightTheme ? juce::Colour (0xff0f86c8) : juce::Colour (0xffe6f8ff); }
        static juce::Colour snowColour() { return col::lightTheme ? juce::Colour (0xff7b8a86) : juce::Colour (0xffe4ebdf); }
        static float strength() { return col::lightTheme ? 0.75f : 1.0f; }
        juce::Colour lampColour() const override { return col::lightTheme ? juce::Colour (0xff49bdf2) : juce::Colour (0xff78d7ff); }
        static void core (juce::Graphics& g, const Frame& f, V3 at, float b, float size) { const float r = f.sizeAt (at) * size; g.setColour (juce::Colours::white.withAlpha (juce::jmin (0.95f, b))); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (f.at (at))); }
        static void flake (juce::Graphics& g, const Frame& f, V3 p, float own)
        {
            const auto at = f.at (p); const float s = f.sizeAt (p), soft = std::abs (f.camera.toScreen (p).iw - 1.0f / 15.5f) * 60.0f, r = s * (0.010f + 0.016f * own) * (1.0f + soft), a = 0.55f / (1.0f + soft * 1.6f); g.setColour (snowColour().withAlpha (a)); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at));
        }
    };

    //==============================================================================
    class Panel : public creature::Panel<Stage>
    {
    public:
        Panel (Processor& p, Live& l) : creature::Panel<Stage> (p, l)
        {
            rows[0] = { { Stage::eyes, "Eyes", { knob ("air", "Air") } },
                        { Stage::mantle, "Bright cloud", { knob ("cloud", "Cloud"), knob ("cloudTime", "Cloud time"), menu ("sparks", "Where the sparks of each hit lie: at its own pitch, an octave up, in octaves, in fifths and octaves, or anywhere") } },
                        { Stage::fins, "Fins", { knob ("quick", "Quickness") } } };
            rows[1] = { { Stage::thread, "Marine snow", { knob ("snow", "Snow"), menu ("falls", "How long it gathers what is left over, before the ball falls") } },
                        { Stage::tips, "Its lights", { knob ("glow", "Glow"), knob ("glowTime", "Glow time"), menu ("flash", "What has ended glows on: steadily, flashing one to three times a second, or with the song") } },
                        { Stage::web, "Cloak", { knob ("turn", "Turn"), knob ("body", "Body") } } };
            hint (Part::none); resized();
        }
    };
}
