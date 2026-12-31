#pragma once

#include "CreatureStage.h"
#include "PompiliusRender.h"

/*  Pompilius' window: the nautilus itself, in three dimensions (PompiliusModel.h, PompiliusRender.h), in blue water off a reef, its
    shell cut open. What a person can do with it: CreatureStage.h.

    What it shows is the room itself. Each chamber lights up as loud as it sounds, so the light goes round the spiral as the sound
    does; the liquid stands in each as high as it does in the room; there are as many as are asked for, and the shell widens by
    the ratio asked. It hangs deeper, and the water is darker, the deeper it is. Its hood comes down over it while the sound goes
    on. When it gives way the shell is crushed and goes dark, and then lights up again from its middle, chamber by chamber. */

namespace tonkori::fx::pompilius3d
{
    /** What the sound is doing, written by the audio thread. The chambers are counted from the smallest. */
    struct Live
    {
        std::array<std::atomic<float>, 32> level {}, full {}, there {};
        std::atomic<float> squeezed { 1.0f }, hood { 0.0f }, collapse { 0.0f }, grown { 1.0f }, peak { 0.0f };
        std::atomic<int> chambers { 0 }, implosions { 0 };
    };

    struct Kind
    {
        using Pose = pompilius3d::Pose; using Part = pompilius3d::Part; using Face = pompilius3d::Face; using Look = pompilius3d::Look; using Skin = pompilius3d::Skin; using Renderer = pompilius3d::Renderer;
        static constexpr const char* name = "Pompilius";
        static constexpr int beats = 24;                                        // how many pictures the wave of its arms is
        static float to (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; }
        static Pose rounded (const Pose& p) { Pose q; q.ratio = 1.24f + to (p.ratio - 1.24f, 100.0f); q.rooms = p.rooms; q.shut = to (p.shut, 4.0f); q.round = (float) (juce::roundToInt (p.round * (float) beats) % beats) / (float) beats; q.hole = to (p.hole, 4.0f); return q; }
        static std::uint64_t key (const Pose& p)
        {
            const auto q = rounded (p); std::uint64_t k = 0; auto add = [&] (float v, float steps, int most) { k = k * (std::uint64_t) (most + 1) + (std::uint64_t) juce::jlimit (0, most, juce::roundToInt (v * steps)); };
            add (q.ratio - 1.24f, 100.0f, 20); add ((float) q.rooms, 1.0f, 32); add (q.shut, 4.0f, 4); add (q.round, (float) beats, beats); add (q.hole, 4.0f, 4); return k + 1;
        }
        static constexpr bool numbered = true;                 // (the first of its nine numbers says which chamber)
        static bool rounds (const Pose& p) { return p.round > 0.001f; }
        static void water (Painting& out, const View& v, int w, int h, const Look& l) { drawBlue (out, v, w, h, l); }
    };

    class Stage : public creature::Stage<Kind>
    {
    public:
        enum Tie { hood, rooms, tube, eye, arms, shell, funnel };

        Stage (Processor& p, pompilius3d::Live& l) : creature::Stage<Kind> (p), sound (l)
        {
            gaveWay = sound.implosions.load(); standing.fill (1.0f); for (int k = 0; k < 36; ++k) flakes.push_back ({ somewhere(), hash (k, 1, 5) }); pose.ratio = plain ("ratio"); pose.rooms = roomsNow();
        }

        const char* controlFor (Part p) const override
        {
            switch (p)
            {
                case Part::shell: return "depth"; case Part::chambers: return "liquid"; case Part::tube: return "tube"; case Part::hood: return "hood"; case Part::eye: return "tilt"; case Part::arms: return "room"; case Part::funnel: return "crush"; case Part::none: default: return nullptr;
            }
        }
        float sense (Part p) const override { return p == Part::shell || p == Part::hood ? -1.0f : 1.0f; }      // (pulled down it goes deeper; the hood is drawn down)
        float lightIn (int k) const { return glows[(size_t) k]; }
        float liquidIn (int k) const { return liquid[(size_t) k]; }
        float standsNow (int k) const { return standing[(size_t) k]; }
        float sinksNow() const { return sunk; }

    protected:
        View viewNow() const override { View v; v.yaw = -0.24f + turnYaw; v.pitch = 0.09f + turnPitch; v.distance = 15.5f; v.zoom = 4.60f; v.target = { 0.28f, -0.24f, 0.0f }; return v; }
        Look lookNow() const override
        {
            Look l; l.light = col::lightTheme; auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colour (0xffdff0f8), 0.70f)); l.low = asLight (col::bg.interpolatedWith (juce::Colour (0xff8fbdd4), 0.60f)); }
            return l;
        }

        bool live (double dt) override
        {
            const bool still = tonkori::ui::motion::reduced(); auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.06), slow = 1.0f - (float) std::exp (-dt / 0.28), peak = sound.peak.exchange (0.0f); bool changed = false; quiet = peak > 0.0002f ? 0.0 : quiet + dt; const bool plays = quiet < 1.2;
            auto go = [&] (float& v, float target, float k, float least = 0.004f) { const float before = v; v = near (v, target, k); changed = changed || std::abs (v - before) > least; };

            // the shell, as it is asked for
            pose.ratio = plain ("ratio"); pose.rooms = roomsNow(); const float hoodNow = plays ? sound.hood.load() : plain ("hood") * 0.01f; pose.shut = near (pose.shut, hoodNow, hoodNow > pose.shut ? 0.6f : quick);
            if (! still && plays) wave += dt / 3.0;
            pose.round = (float) (wave - std::floor (wave)); go (startled, 0.0f, slow); pose.hole = near (pose.hole, juce::jlimit (0.0f, 1.0f, 0.55f + 0.45f * startled), startled > 0.5f ? 0.8f : slow);

            // its chambers: how each sounds, how full each is, and whether it stands
            bool skin = false; auto lay = [&] (float& v, float target, float k) { const float before = v; v = near (v, target, k); skin = skin || std::abs (v - before) > 0.004f; };
            // (the loudest chamber is the brightest, and thirty decibels below it is dark: so one sees the sound go round, soft or loud)
            std::array<float, 32> heard {}; float most = -100.0f; for (size_t k = 0; k < 32; ++k) { heard[k] = plays ? juce::Decibels::gainToDecibels (sound.level[k].load(), -100.0f) : -100.0f; most = juce::jmax (most, heard[k]); }
            loudest = juce::jmax (most, loudest - 9.0f * (float) dt, -100.0f); const float soft = clamp01 ((loudest + 72.0f) / 30.0f); lay (awake, plays ? soft : 0.0f, 0.4f);
            for (size_t k = 0; k < 32; ++k)
            {
                const float to = soft * std::pow (clamp01 ((heard[k] - loudest + 30.0f) / 30.0f), 1.5f); lay (glows[k], to, to > glows[k] ? 0.75f : 0.30f);
                lay (liquid[k], plays ? sound.full[k].load() : clamp01 (plain ("liquid") * 0.01f * (float) pose.rooms - (float) (pose.rooms - 1 - (int) k)), quick); lay (standing[k], plays ? sound.there[k].load() : 1.0f, 0.5f);
            }
            if (skin || worn != col::lightTheme) { ++laidSerial; changed = true; worn = col::lightTheme; }

            // where it hangs; and how it is crushed when it gives way
            const float depth = plain ("depth"), fell = plays ? sound.collapse.load() : 0.0f, back = plays ? sound.grown.load() : 1.0f; go (sunk, 44.0f * depth / 800.0f - 12.0f, slow, 0.05f); go (dark, depth / 800.0f, slow); go (size, (plays ? 1.0f - 0.16f * (1.0f - sound.squeezed.load()) * 2.0f : 1.0f - 0.16f * depth / 800.0f), slow, 0.001f);
            if (const int n = sound.implosions.load(); n != gaveWay) { gaveWay = n; startled = 1.0f; }
            const float held = 1.0f - 0.30f * fell * fell * fell, grow = back < 1.0f ? 0.78f + 0.22f * smooth (0.0f, 1.0f, back) : 1.0f; go (crushed, still ? 1.0f : held * grow, 0.7f, 0.002f);
            const float bob = still || (! plays && ! watching) ? bobbed * 0.9f : (3.0f + 5.0f * plain ("drift") * 0.01f) * (float) std::sin (clock * 0.85), roll_ = still || ! plays ? roll * 0.9f : (0.010f + 0.030f * plain ("drift") * 0.01f) * (float) std::sin (clock * 0.55 + 1.0); go (bobbed, bob, 1.0f, 0.05f); go (roll, roll_, 1.0f, 0.0004f);
            const float shake = fell > 0.0f && ! still ? 5.0f * fell * (float) std::sin (clock * 61.0) : 0.0f; changed = changed || shake != 0.0f; const float s = size * crushed, cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f; carried = juce::AffineTransform::rotation (roll, cx, cy).scaled (s, s, cx, cy).translated (shake, sunk + bobbed);

            // the last air leaves it when it is crushed
            if (fell > 0.05f && ! still && bubbles.size() < 70 && random.nextFloat() < (float) dt * 90.0f * fell) if (auto f = frameShown(); f != nullptr) { const auto at = f->at (f->face.rooms[juce::jlimit (0, 31, pose.rooms - 1 - random.nextInt (juce::jmax (1, pose.rooms)))]); bubbles.push_back ({ at, { 90.0f * (random.nextFloat() - 0.5f), -30.0f - 80.0f * random.nextFloat() }, 0.0f, 1.5f + 4.0f * random.nextFloat() }); }
            for (auto& b : bubbles) { b.age += (float) dt / 1.8f; b.at += b.go * (float) dt; b.go = b.go * (float) std::exp (-1.4 * dt) + juce::Point<float> (0.0f, -90.0f * (float) dt); }
            changed = changed || ! bubbles.empty(); bubbles.erase (std::remove_if (bubbles.begin(), bubbles.end(), [] (const Bubble& b) { return b.age > 1.0f; }), bubbles.end());
            if (! still && (plays || watching)) { changed = true; for (auto& q : flakes) { q.at.y -= (float) dt * (0.05f + 0.09f * q.own); q.at.x += (float) dt * 0.07f; if (q.at.y < -5.0f || q.at.x > 7.0f) { q.at = somewhere(); q.at.x -= 2.0f; } } }
            return changed;
        }

        // ---- laid over the picture: the light in its chambers, and their liquid
        Laid laid() const override { Laid l {}; l[0] = laidSerial; return l; }
        static juce::Colour toneOf (int k) { const float t = (float) k / 31.0f; return col::lightTheme ? juce::Colour (0xff2f9fe0).interpolatedWith (juce::Colour (0xfff08a1c), t) : juce::Colour (0xff9fe4ff).interpolatedWith (juce::Colour (0xffffb45a), t); }        // small ones cool, large ones warm
        void layOn (const Frame& f, const Laid&, juce::Image::BitmapData& d) const override
        {
            const bool light = col::lightTheme; struct Tone { float r, g, b; }; std::array<Tone, 33> tone; for (int k = 0; k < 33; ++k) { const auto c = toneOf (juce::jmin (31, k)); tone[(size_t) k] = { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() }; }
            std::array<float, 256> shine; for (int i = 0; i < 256; ++i) shine[(size_t) i] = 1.0f - std::exp (-2.6f * (float) i / 255.0f); constexpr float u = 1.0f / 255.0f;
            const Tone water = light ? Tone { 0.36f, 0.62f, 0.72f } : Tone { 0.05f, 0.30f, 0.42f }, night = light ? Tone { 0.55f, 0.60f, 0.62f } : Tone { 0.02f, 0.05f, 0.09f };
            // (from a lit chamber to a dark one the light falls off across their wall, not from one point to the next)
            const auto room = [&f] (int x, int y) { const auto n = f.lit[(size_t) (y * f.halfW + x)][0]; return n == 0 ? -1 : juce::jlimit (0, 31, juce::roundToInt ((float) n / 255.0f * 33.0f) - 1); };
            const auto soft = [&] (const std::array<float, 32>& v, int x, int y, int own) { float sum = 2.0f * v[(size_t) own], all = 2.0f; for (int j = juce::jmax (0, y - 1); j <= juce::jmin (f.halfH - 1, y + 1); ++j) for (int i = juce::jmax (0, x - 1); i <= juce::jmin (f.halfW - 1, x + 1); ++i) if (const int n = room (i, j); n >= 0) { sum += v[(size_t) n]; all += 1.0f; } return sum / all; };
            for (int y = 0; y < f.halfH; ++y)
                for (int x = 0; x < f.halfW; ++x)
                {
                    auto* px = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y)); const auto& l = f.lit[(size_t) (y * f.halfW + x)]; if (l[0] == 0) { px->setARGB (0, 0, 0, 0); continue; }
                    const int k = room (x, y); const auto i = (size_t) k; const float glow = soft (glows, x, y, k), stands = soft (standing, x, y, k); const float inside = (float) l[4] * u, height = (float) l[2] * u; float a = 0, r = 0, g = 0, b = 0;
                    auto over = [&] (Tone t, float s) { r = r * (1.0f - s) + t.r * s; g = g * (1.0f - s) + t.g * s; b = b * (1.0f - s) + t.b * s; a = a * (1.0f - s) + s; };
                    // the liquid, with a bright line where it ends
                    const float edge = liquid[i] * 1.04f - 0.02f - height; if (liquid[i] > 0.004f && inside > 0.3f) { over (water, 0.62f * inside * smooth (-0.012f, 0.012f, edge)); over ({ 0.85f, 0.97f, 1.0f }, 0.65f * inside * smooth (0.030f, 0.004f, std::abs (edge)) * (liquid[i] < 0.995f ? 1.0f : 0.0f)); }
                    // a chamber that is not there is dark
                    if (stands < 0.995f) over (night, (1.0f - stands) * (light ? 0.62f : 0.84f) * juce::jmax (inside, 0.6f));
                    // and its light: the ones that are silent stand back while others sound
                    if (awake > 0.004f) over (night, awake * inside * (light ? 0.10f : 0.46f) * (1.0f - glow));
                    const float s = shine[(size_t) juce::jlimit (0, 255, (int) (glow * (float) l[1] * 1.7f))], white = s * s * 0.55f; const Tone t { mix (tone[i].r, 1.0f, white), mix (tone[i].g, 1.0f, white), mix (tone[i].b, 1.0f, white) };
                    if (light) over (t, s * 0.86f); else { r = juce::jmin (1.0f, r + t.r * s); g = juce::jmin (1.0f, g + t.g * s); b = juce::jmin (1.0f, b + t.b * s); a = juce::jmin (1.0f, juce::jmax (a + 0.55f * s * (1.0f - a), r, g, b)); }
                    auto byte = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v * 255.0f + 0.5f)); }; const auto top = byte (a); px->setARGB (top, juce::jmin (top, byte (r)), juce::jmin (top, byte (g)), juce::jmin (top, byte (b)));
                }
        }

        void drawBehind (juce::Graphics& g, const Frame& f) override
        {
            // the deeper, the darker
            const auto deep = col::lightTheme ? juce::Colour (0xff3d6c86) : juce::Colour (0xff010713); juce::ColourGradient v (deep.withAlpha ((col::lightTheme ? 0.34f : 0.66f) * dark), 0, 0, deep.withAlpha ((col::lightTheme ? 0.52f : 0.86f) * dark), 0, (float) getHeight(), false); g.setGradientFill (v); g.fillAll();
            // what glows in it lights the water round it
            float all = 0.0f; for (float q : glows) all += q; const auto heart = f.at (V3 { 0, 0.55f, 0 }); if (! col::lightTheme) halo (g, heart, f.sizeAt (f.face.heart) * 4.2f, juce::Colour (0xff8fd8ff), 0.30f * juce::jmin (1.0f, all / 9.0f));
            const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw < middle) flake (g, f, q.at, q.own);
        }
        void drawOver (juce::Graphics& g, const Frame& f) override
        {
            const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw >= middle) flake (g, f, q.at, q.own);
            for (auto& b : bubbles) { const float a = juce::jmin (1.0f, 8.0f * b.age) * (1.0f - b.age), r = b.size * (0.8f + 0.5f * b.age); const auto e = juce::Rectangle<float> (r * 2, r * 2).withCentre (b.at); g.setColour (bright().withAlpha (0.16f * a)); g.fillEllipse (e); g.setColour (bright().withAlpha (0.75f * a)); g.drawEllipse (e, 0.9f); }
        }

        void anchors (const Frame& f, int t, std::vector<juce::Point<float>>& out) const override
        {
            auto showing = [&] (const V3* at, int n, Part part) { for (int k = 0; k < n; ++k) if (const auto q = f.at (at[k]); f.partAt (q) == part) out.push_back (q); if (out.empty()) for (int k = 0; k < n; ++k) out.push_back (f.at (at[k])); };
            const int n = juce::jmax (1, pose.rooms);
            switch (t)
            {
                case hood: out.push_back (f.at (f.face.hood)); break;
                case rooms: { V3 at[6]; for (int k = 0; k < 6; ++k) at[k] = f.face.rooms[juce::jlimit (0, 31, n - 1 - (3 + k) % n)] + V3 { 0, 0.10f, -0.02f }; showing (at, 6, Part::chambers); break; }
                case tube: { V3 at[4]; for (int k = 0; k < 4; ++k) { const float in = living + each * ((float) (1 + k) + 0.02f); at[k] = whorl (in, 0.0f, 0.10f, pose.ratio); } showing (at, 4, Part::tube); break; }
                case eye: { V3 rim[5]; const V3 r = f.camera.right, u = f.camera.upward; int i = 0; for (auto [x, y] : { std::pair<float, float> { -0.24f, -0.26f }, { 0.0f, -0.34f }, { 0.24f, -0.26f }, { -0.33f, 0.0f }, { 0.33f, 0.0f } }) rim[i++] = f.face.eye + f.face.eyeOut * 0.12f + r * x + u * y; showing (rim, 5, Part::eye); break; }
                case arms: showing (f.face.tips, 6, Part::arms); break;
                case funnel: out.push_back (f.at (f.face.funnel)); break;
                default: { V3 at[4]; for (int k = 0; k < 4; ++k) at[k] = whorl (0.75f + 0.35f * (float) k, 0.30f * pi, 1.0f, pose.ratio); showing (at, 4, Part::shell); break; }
            }
        }
        float crossing (int, Part part) const override { return part == Part::eye ? 24.0f : 6.0f; }
        bool isLit (int t) const override
        {
            switch (t) { case hood: return hovered == Part::hood; case rooms: return hovered == Part::chambers; case tube: return hovered == Part::tube || hovered == Part::chambers; case eye: return hovered == Part::eye; case arms: return hovered == Part::arms; case shell: return hovered == Part::shell; case funnel: return hovered == Part::funnel; default: return false; }
        }

    private:
        pompilius3d::Live& sound; std::array<float, 32> glows {}, liquid {}, standing {}; float loudest = -100.0f, awake = 0.0f;
        double wave = 0.0, quiet = 10.0; int gaveWay = 0, laidSerial = 1; bool worn = false; float startled = 0.0f, sunk = 0.0f, dark = 0.0f, size = 1.0f, crushed = 1.0f, bobbed = 0.0f, roll = 0.0f;
        struct Bubble { juce::Point<float> at, go; float age, size; }; struct Flake { V3 at; float own; }; std::vector<Bubble> bubbles; std::vector<Flake> flakes;

        /** As many chambers as there can be: none is longer than two seconds. */
        int roomsNow() const { const double first = 1.0 / (440.0 * std::exp2 ((plain ("first") - 69.0) / 12.0)); int n = 0; double d = first; while (n < juce::roundToInt (plain ("chambers")) && d <= 2.0) { ++n; d *= plain ("ratio"); } return juce::jmax (1, n); }
        V3 somewhere() { return { -7.0f + 13.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat() }; }
        static juce::Colour bright() { return col::lightTheme ? juce::Colour (0xff3b83a6) : juce::Colour (0xffc9efff); }
        static void flake (juce::Graphics& g, const Frame& f, V3 p, float own) { const auto s = f.camera.toScreen (p); const juce::Point<float> at (s.x / f.scale, s.y / f.scale); const float k = f.sizeAt (p), soft = std::abs (s.iw - 1.0f / 15.5f) * 60.0f, r = k * (0.006f + 0.011f * own) * (1.0f + soft); g.setColour (bright().withAlpha (0.38f / (1.0f + soft * 1.6f))); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at)); }
    };

    //==============================================================================
    class Panel : public creature::Panel<Stage>
    {
    public:
        static constexpr int width = 1120, height = 640;
        Panel (Processor& p, Live& l) : creature::Panel<Stage> (p, l)
        {
            rows[0] = { { Stage::hood, "Hood", { knob ("hood", "Hood") } },
                        { Stage::rooms, "The chambers", { knob ("ratio", "Ratio"), knob ("chambers", "Chambers"), knob ("first", "Smallest"), knob ("ring", "Ring"), knob ("pearl", "Pearl") } },
                        { Stage::tube, "The tube: its liquid", { knob ("liquid", "Liquid"), knob ("tube", "Tube") } } };
            rows[1] = { { Stage::arms, "Arms", { knob ("room", "Room"), knob ("body", "Body") } },
                        { Stage::eye, "Eye", { knob ("tilt", "Small or Large") } },
                        { Stage::funnel, "When it gives way", { pair (menu ("when", "When the shell gives way by itself: at 800 metres always; before a bar, so that all of it falls on the bar; or at a loud hit"), press ("now", "Give way now", "Crush it now. Each press does it once")), knob ("crush", "Crush"), knob ("grow", "Grow") } },
                        { Stage::shell, "Shell: how deep", { knob ("depth", "Depth"), knob ("drift", "Drift"), knob ("wind", "Winding") } } };
            hint (Part::none); resized();
        }
    };
}
