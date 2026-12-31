#pragma once

#include "CreatureStage.h"
#include "../ui/FrequencyColour.h"
#include "EledoneRender.h"

/*  Eledone's window: the octopus itself, in three dimensions (EledoneModel.h, EledoneRender.h), sitting on the sea bed with its arms
    spread before it. What a person can do with it: CreatureStage.h; and here an arm is moved two ways at once, across to place
    its share of the sound and up or down for how loud it is, and is touched by a click.

    What it shows is what the arms do. Each points to where its share is placed, and lifts its tip as high as it is loud. In the
    curl of the tip hangs a light: as bright as that share sounds, and where it sounds just now, so when an arm stirs by itself
    the light swings away and comes back. A touch runs over the skin: in along the arm that was hit, through the middle, and
    out along each arm it reaches. An arm that has caught something keeps its light turning in its grip. */

namespace tonkori::fx::eledone3d
{
    /** What the sound is doing, written by the audio thread; and the arms poked in the window, for it to take. */
    struct Live
    {
        std::array<std::atomic<float>, armsAll> level {}, place {}, gain {}, grip {};
        std::array<std::atomic<int>, armsAll> sparks {}, hits {};
        std::atomic<float> peak { 0.0f };
        std::atomic<int> touched { -1 }, pokes { 0 };
    };

    struct Kind
    {
        using Pose = eledone3d::Pose; using Part = eledone3d::Part; using Face = eledone3d::Face; using Look = eledone3d::Look; using Skin = eledone3d::Skin; using Renderer = eledone3d::Renderer;
        static constexpr const char* name = "Eledone";
        static constexpr int beats = 24;                                        // how many pictures the slow stirring of its arms is
        static float to (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; }
        static Pose rounded (const Pose& p) { Pose q; for (size_t k = 0; k < armsAll; ++k) { q.place[k] = to (p.place[k], 25.0f); q.lift[k] = to (p.lift[k], 8.0f); } q.round = (float) (juce::roundToInt (p.round * (float) beats) % beats) / (float) beats; q.open = to (p.open, 20.0f); return q; }
        static std::uint64_t key (const Pose& p)
        {
            // (more than fits in one number: all of it is stirred together)
            const auto q = rounded (p); std::uint64_t k = 0x9E3779B97F4A7C15ull; auto add = [&k] (float v, float steps) { k ^= (std::uint64_t) (std::int64_t) (juce::roundToInt (v * steps) + 1000); k *= 0xBF58476D1CE4E5B9ull; k ^= k >> 29; };
            for (size_t i = 0; i < armsAll; ++i) { add (q.place[i], 25.0f); add (q.lift[i], 8.0f); } add (q.round, (float) beats); add (q.open, 20.0f); return k == 0 ? 1 : k;
        }
        static constexpr bool numbered = true;                 // (the first of its nine numbers says whose light it is)
        static bool rounds (const Pose& p) { return p.round > 0.001f; }
        static void water (Painting& out, const View& v, int w, int h, const Look& l) { drawDusk (out, v, w, h, l); }
    };

    class Stage : public creature::Stage<Kind>
    {
    public:
        enum Tie { body, eyes, web, shell, arm };

        Stage (Processor& p, eledone3d::Live& l) : creature::Stage<Kind> (p), sound (l)
        {
            for (size_t k = 0; k < armsAll; ++k) { sparksSeen[k] = sound.sparks[k].load(); hitsSeen[k] = sound.hits[k].load(); at[k] = held_[k] = plain (levelId ((int) k, 1)) * 0.01f; up[k] = 1.0f; }
            pose = asked();
        }

        static const char* levelId (int k, int which)
        {
            static const char* const all[armsAll][2] { { "a1lev", "a1pan" }, { "a2lev", "a2pan" }, { "a3lev", "a3pan" }, { "a4lev", "a4pan" }, { "a5lev", "a5pan" }, { "a6lev", "a6pan" }, { "a7lev", "a7pan" }, { "a8lev", "a8pan" } }; return all[k][which];
        }
        const char* controlFor (Part p) const override
        {
            if (const int k = armOf (p); k >= 0) return levelId (k, 0);
            switch (p) { case Part::body: return "reach"; case Part::eyes: return "will"; case Part::web: return "touch"; case Part::funnel: return "run"; case Part::shell: return "grip"; default: return nullptr; }
        }
        const char* acrossFor (Part p) const override { const int k = armOf (p); return k >= 0 ? levelId (k, 1) : nullptr; }

        int chosen = 0; std::function<void (int)> onChosen;
        void choose (int k) { if (k != chosen) { chosen = k; if (onChosen) onChosen (k); repaint(); } }
        float lightIn (int k) const { return glows[(size_t) k]; }
        float waveIn (int k) const { return waves[(size_t) k].age < 0.0f ? -1.0f : waves[(size_t) k].age; }
        /** Where an arm's light hangs, in the window. */
        juce::Point<float> lightAt (int k) const { auto f = frameShown(); return f == nullptr ? juce::Point<float> (-1, -1) : f->at (hangs (*f, k)); }

    protected:
        View viewNow() const override { View v; v.yaw = turnYaw; v.pitch = 0.40f + turnPitch; v.distance = 15.5f; v.zoom = 3.70f; v.target = { 0.0f, -0.80f, -0.5f }; return v; }
        Look lookNow() const override
        {
            Look l; l.light = col::lightTheme; auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colour (0xffe6e8f4), 0.70f)); l.low = asLight (col::bg.interpolatedWith (juce::Colour (0xffb9bcd6), 0.60f)); l.sand = asLight (col::bg.interpolatedWith (juce::Colour (0xffd8c2b2), 0.75f)); }
            return l;
        }
        static float liftOf (float db) { return clamp01 ((db + 34.0f) / 46.0f); }
        Pose asked() const { Pose p = pose; for (int k = 0; k < armsAll; ++k) { p.place[(size_t) k] = plain (levelId (k, 1)) * 0.01f; p.lift[(size_t) k] = liftOf (plain (levelId (k, 0))); } return p; }

        void touched (Part p) override { if (const int k = armOf (p); k >= 0) choose (k); }
        void tapped (Part p) override { if (const int k = armOf (p); k >= 0) { sound.pokes.fetch_or (1 << k); blink = 0.22f; } }

        bool live (double dt) override
        {
            const bool still = tonkori::ui::motion::reduced(); auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.05), peak = sound.peak.exchange (0.0f); bool changed = false; quiet = peak > 0.0002f ? 0.0 : quiet + dt; const bool plays = quiet < 1.2;

            // the arms, as they are asked to be; and their slow stirring while the music plays
            const auto to = asked(); pose.place = to.place; pose.lift = to.lift; if (! still && plays) wave += dt / 5.0; pose.round = (float) (wave - std::floor (wave));
            blink = juce::jmax (0.0f, blink - (float) dt); pose.open = still || blink <= 0.0f ? 0.95f : 0.35f;

            // the lights: the loudest is the brightest, and thirty decibels below it is dark
            for (int k = 0; k < armsAll; ++k)
            {
                const double low = plain ("low"), high = juce::jmax (plain ("high"), 2.0f * plain ("low")), edge = std::pow (high / low, 1.0 / 6.0), region = plain ("share") > 0.5f ? (double) k : tonkori::ui::spectral::regionOfPitch (k == 0 ? low * 0.6 : low * std::pow (edge, k - 0.5));
                if (std::abs (region - regions[(size_t) k]) > 0.01) { regions[(size_t) k] = region; ++laidSerial; changed = true; }
            }
            bool skin = false; auto lay = [&] (float& v, float target, float k) { const float before = v; v = near (v, target, k); skin = skin || std::abs (v - before) > 0.004f; };
            std::array<float, armsAll> heard {}; float most = -100.0f; for (size_t k = 0; k < armsAll; ++k) { heard[k] = plays ? juce::Decibels::gainToDecibels (sound.level[k].load(), -100.0f) : -100.0f; most = juce::jmax (most, heard[k] + tilt (k)); }
            loudest = juce::jmax (most, loudest - 9.0f * (float) dt, -100.0f); const float soft = clamp01 ((loudest + 76.0f) / 30.0f);
            for (size_t k = 0; k < armsAll; ++k)
            {
                const float full = sound.grip[k].load(), g = juce::jmax (soft * std::pow (clamp01 ((heard[k] + tilt (k) - loudest + 32.0f) / 32.0f), 1.4f), plays ? 0.75f * full : 0.0f); lay (glows[k], g, g > glows[k] ? 0.8f : 0.32f); lay (grips[k], plays ? full : 0.0f, 0.4f); lay (held_[k], pose.place[k], 1.0f);
                const float was = at[k], high = up[k]; at[k] = near (at[k], plays ? sound.place[k].load() : pose.place[k], quick); up[k] = near (up[k], plays ? juce::jlimit (0.0f, 2.0f, sound.gain[k].load() / juce::jmax (0.001f, juce::Decibels::decibelsToGain (plain (levelId ((int) k, 0)), -60.0f))) : 1.0f, quick); changed = changed || std::abs (at[k] - was) > 0.002f || std::abs (up[k] - high) > 0.004f;
                // a touch: in along the arm that is hit, out along one it reaches
                if (const int n = sound.hits[k].load(); n != hitsSeen[k]) { hitsSeen[k] = n; if (! still) { waves[k] = { 0.0f, true }; middle = 1.0f; } }
                if (const int n = sound.sparks[k].load(); n != sparksSeen[k]) { sparksSeen[k] = n; if (! still && ! (waves[k].in && waves[k].age >= 0.0f && waves[k].age < 0.10f)) waves[k] = { 0.0f, false }; }
                if (waves[k].age >= 0.0f) { waves[k].age += (float) dt; if (waves[k].age > 0.55f) waves[k].age = -1.0f; skin = true; }
            }
            if (middle > 0.0f) { middle = juce::jmax (0.0f, middle - (float) dt / 0.40f); skin = true; }
            if (std::any_of (grips.begin(), grips.end(), [] (float g) { return g > 0.02f; }) && ! still) { spin += (float) dt * 5.0f; changed = true; }
            if (skin || worn != col::lightTheme) { ++laidSerial; changed = true; worn = col::lightTheme; }
            return changed;
        }

        // ---- laid over the picture: the light each arm holds, on it and on the sand, and the touch that runs over its skin
        Laid laid() const override { Laid l {}; l[0] = laidSerial; return l; }
        /** The app's own colours of pitch, one for each arm: by pitch, that of the middle of its band; by hit, all eight in their order. */
        juce::Colour toneOf (int k) const { const auto c = tonkori::ui::spectral::lerpPalette (tonkori::ui::spectral::regionColours(), regions[(size_t) k]); return col::lightTheme ? c.withMultipliedSaturation (1.25f).withMultipliedBrightness (0.76f) : c; }
        void layOn (const Frame& f, const Laid&, juce::Image::BitmapData& d) const override
        {
            const bool light = col::lightTheme; constexpr float u = 1.0f / 255.0f; struct Tone { float r, g, b; }; std::array<Tone, armsAll> tone; for (int k = 0; k < armsAll; ++k) { const auto c = toneOf (k); tone[(size_t) k] = { c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() }; }
            std::array<float, 256> shine; for (int i = 0; i < 256; ++i) shine[(size_t) i] = 1.0f - std::exp (-2.4f * (float) i / 255.0f);
            // how bright the wave is at each of 64 places along each arm
            std::array<std::array<float, 64>, armsAll> run {}; for (size_t k = 0; k < armsAll; ++k) if (const auto w = waves[k]; w.age >= 0.0f) { const float t = w.age / 0.26f, front = w.in ? 1.05f - 1.25f * t : -0.10f + 1.25f * t, fade = smooth (0.55f, 0.20f, w.age); for (int i = 0; i < 64; ++i) { const float x = (float) i / 63.0f - front, tail_ = w.in ? x : -x; run[k][(size_t) i] = fade * (tail_ < 0.0f ? std::exp (-x * x / 0.0030f) : std::exp (-tail_ / 0.20f)); } }
            for (int y = 0; y < f.halfH; ++y)
                for (int x = 0; x < f.halfW; ++x)
                {
                    auto* px = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y)); const auto& l = f.lit[(size_t) (y * f.halfW + x)]; if (l[0] == 0) { px->setARGB (0, 0, 0, 0); continue; }
                    const auto k = (size_t) juce::jlimit (0, 7, juce::roundToInt ((float) l[0] * u * 9.0f) - 1); const float on = (float) l[4] * u, cell = (float) l[3] * u; float a = 0, r = 0, g = 0, b = 0;
                    const float wave_ = on > 0.75f ? run[k][(size_t) juce::jmin (63, l[2] / 4)] : middle * middle * 0.55f * (on > 0.25f ? 1.0f : 0.0f);
                    if (wave_ > 0.004f) { const float s = clamp01 (wave_ * (0.45f + 0.75f * cell)); const Tone t { mix (tone[k].r, 1.0f, 0.45f), mix (tone[k].g, 1.0f, 0.45f), mix (tone[k].b, 1.0f, 0.45f) }, q = on > 0.75f ? t : Tone { 1.0f, 0.90f, 0.78f }; a = s * 0.86f; r = q.r * a; g = q.g * a; b = q.b * a; }
                    const float s = shine[(size_t) juce::jlimit (0, 255, (int) (glows[k] * (float) l[1] * 1.25f))], white = s * s * 0.35f; const Tone t { mix (tone[k].r, 1.0f, white), mix (tone[k].g, 1.0f, white), mix (tone[k].b, 1.0f, white) };
                    if (light) { const float c = s * 0.70f; r = r * (1.0f - c) + t.r * c; g = g * (1.0f - c) + t.g * c; b = b * (1.0f - c) + t.b * c; a = a * (1.0f - c) + c; }
                    else { r = juce::jmin (1.0f, r + t.r * s * 0.85f); g = juce::jmin (1.0f, g + t.g * s * 0.85f); b = juce::jmin (1.0f, b + t.b * s * 0.85f); a = juce::jmin (1.0f, juce::jmax (a + 0.35f * s * (1.0f - a), r, g, b)); }
                    auto byte = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v * 255.0f + 0.5f)); }; const auto top = byte (a); px->setARGB (top, juce::jmin (top, byte (r)), juce::jmin (top, byte (g)), juce::jmin (top, byte (b)));
                }
        }

        void drawOver (juce::Graphics& g, const Frame& f) override
        {
            const bool light = col::lightTheme;
            for (int k = 0; k < armsAll; ++k)
            {
                const auto i = (size_t) k; const V3 where = hangs (f, k); const auto p = f.at (where), home = f.at (f.face.tips[k]); const float size = f.sizeAt (where), s = glows[i], r = size * (0.060f + 0.060f * s); const auto c = toneOf (k);
                // when its share is elsewhere just now, a thread runs from the tip to it
                if (p.getDistanceFrom (home) > 3.0f) { juce::Path t; t.startNewSubPath (home); t.quadraticTo ((home + p) * 0.5f + juce::Point<float> (0, 0.12f * p.getDistanceFrom (home)), p); g.setColour (c.withAlpha (0.55f)); g.strokePath (t, juce::PathStrokeType (1.1f)); }
                if (! light) halo (g, p, size * (0.40f + 0.75f * s), c, 0.12f + 0.70f * s);
                const auto e = juce::Rectangle<float> (r * 2, r * 2).withCentre (p); juce::ColourGradient q (light ? c.brighter (0.9f) : juce::Colours::white, p.x - r * 0.3f, p.y - r * 0.4f, c.withMultipliedBrightness (light ? 0.95f : 0.80f), p.x + r, p.y + r, true); q.addColour (0.45, c.interpolatedWith (juce::Colours::white, 0.25f + 0.5f * s)); g.setGradientFill (q); g.setOpacity (0.55f + 0.45f * s); g.fillEllipse (e); g.setOpacity (1.0f);
                g.setColour ((light ? c.darker (0.5f) : c.brighter (0.5f)).withAlpha (k == chosen ? 1.0f : 0.55f)); g.drawEllipse (e, k == chosen ? 1.8f : 0.9f); if (k == chosen) { g.setColour ((light ? col::text : juce::Colours::white).withAlpha (0.8f)); g.drawEllipse (e.expanded (3.5f), 1.0f); }
                // held in its grip it goes round
                if (grips[i] > 0.02f) for (int j = 0; j < 3; ++j) { const float t = spin + (float) j * 2.0944f; const auto o = p + juce::Point<float> (std::cos (t), 0.55f * std::sin (t)) * (r + size * 0.10f); g.setColour ((light ? c.darker (0.2f) : c.brighter (0.8f)).withAlpha (0.9f * grips[i])); g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (o)); }
            }
        }

        void anchors (const Frame& f, int t, std::vector<juce::Point<float>>& out) const override
        {
            auto showing = [&] (const V3* p, int n, Part part) { for (int k = 0; k < n; ++k) if (const auto q = f.at (p[k]); f.partAt (q) == part) out.push_back (q); if (out.empty()) for (int k = 0; k < n; ++k) out.push_back (f.at (p[k])); };
            const V3 r = f.camera.right, u = f.camera.upward;
            switch (t)
            {
                case body: { V3 p[3]; int i = 0; for (auto [x, y] : { std::pair<float, float> { -0.45f, 0.25f }, { 0.0f, 0.45f }, { -0.60f, -0.10f } }) p[i++] = f.face.heart + r * x + u * y; showing (p, 3, Part::body); break; }
                case eyes: { V3 p[4]; int i = 0; for (int k = 0; k < 2; ++k) for (float x : { -0.30f, 0.30f }) p[i++] = f.face.eyes[k] + f.face.eyeOut[k] * 0.14f + r * x - u * 0.12f; showing (p, 4, Part::eyes); break; }
                case web: { V3 p[6]; int i = 0; for (float x : { -0.42f, -0.20f, 0.02f, 0.22f, 0.46f, -0.70f }) p[i++] = { x * -1.2f, -1.62f, -0.86f + 0.5f * std::abs (x) }; showing (p, 6, Part::web); break; }
                case shell: { V3 p[3]; int i = 0; for (float x : { 0.0f, -0.2f, 0.2f }) p[i++] = f.face.shell + r * x; showing (p, 3, Part::shell); break; }
                default: { const V3 p[1] { f.face.mids[chosen] }; showing (p, 1, armPart (chosen)); break; }
            }
        }
        float crossing (int, Part part) const override { return part == Part::eyes ? 24.0f : 5.0f; }
        bool isLit (int t) const override
        {
            switch (t) { case body: return hovered == Part::body; case eyes: return hovered == Part::eyes; case web: return hovered == Part::web || hovered == Part::funnel; case shell: return hovered == Part::shell; default: return armOf (hovered) == chosen; }
        }

    private:
        eledone3d::Live& sound; struct Wave { float age = -1.0f; bool in = false; };
        std::array<float, armsAll> glows {}, grips {}, at {}, up {}, held_ {}; std::array<int, armsAll> sparksSeen {}, hitsSeen {}; std::array<Wave, armsAll> waves {};
        double wave = 0.0, quiet = 10.0; float loudest = -100.0f, middle = 0.0f, blink = 0.0f, spin = 0.0f; int laidSerial = 1; bool worn = false; std::array<double, armsAll> regions { 0, 1, 2, 3, 4, 5, 6, 7 };

        /** (music is softer the higher it is: a light for each arm that is about as bright for all) */
        static float tilt (size_t k) { return 1.6f * (float) k; }
        /** Where its light is: in the curl of the tip, moved to where its share sounds just now, and up or down as it is louder or softer. */
        V3 hangs (const Frame& f, int k) const
        {
            const auto i = (size_t) k; auto spot = [] (float place) { const float a = place * wideFan; return V3 { -std::sin (a) * 3.9f, 0, -std::cos (a) * 3.2f }; }; return f.face.tips[k] + (spot (at[i]) - spot (pose.place[i])) + V3 { 0, 0.55f * (up[i] - 1.0f), 0 };
        }
    };

    //==============================================================================
    class Panel : public creature::Panel<Stage>
    {
    public:
        static constexpr int width = 1120, height = 640;
        Panel (Processor& p, Live& l) : creature::Panel<Stage> (p, l)
        {
            rows[0] = { { Stage::body, "Body: how the sound is shared", { menu ("share", "By pitch: each arm has a band. By hit: each hit goes to the next arm"), knob ("low", "Arm 1 up to"), knob ("high", "Arm 8 from"), knob ("reach", "Reach") } },
                        { Stage::eyes, "Eyes: its own will", { knob ("will", "Will"), knob ("stirs", "Stirs"), menu ("moves", "What an arm moves when it stirs by itself") } } };
            rows[1] = { { Stage::web, "Web: a touch runs on", { knob ("touch", "Touch"), knob ("run", "Arm to arm"), menu ("runs", "How long the touch takes from one arm to the next"), knob ("cords", "Cords") } },
                        { Stage::shell, "Shell: its grip", { knob ("grip", "Grip"), knob ("hold", "Hold"), knob ("morsel", "Morsel"), menu ("bite", "How much of a hit an arm catches, or says again") } },
                        { Stage::arm, "Arm 1", {} } };
            static const char* const ids[armsAll][4] { { "a1lev", "a1pan", "a1pit", "a1del" }, { "a2lev", "a2pan", "a2pit", "a2del" }, { "a3lev", "a3pan", "a3pit", "a3del" }, { "a4lev", "a4pan", "a4pit", "a4del" }, { "a5lev", "a5pan", "a5pit", "a5del" }, { "a6lev", "a6pan", "a6pit", "a6del" }, { "a7lev", "a7pan", "a7pit", "a7del" }, { "a8lev", "a8pan", "a8pit", "a8del" } };
            static const char* const names[4] { "Level", "Place", "Pitch", "Delay" };
            for (int k = 0; k < armsAll; ++k) for (int j = 0; j < 4; ++j) ofArm[(size_t) k].push_back (knob (ids[k][j], names[j]));
            stage.onChosen = [this] (int k) { show (k); }; resting = "Drag an arm to place it and set its level, click it to touch it"; show (0); hint (Part::none);
        }

    protected:
        juce::Rectangle<int> helpAt() const override { return { getWidth() - 412, Stage::rowHeight + 4, 400, 16 }; }

    private:
        std::array<std::vector<juce::Component*>, armsAll> ofArm;
        /** The knobs of the arm last taken hold of. */
        void show (int k)
        {
            for (int a = 0; a < armsAll; ++a) for (auto* c : ofArm[(size_t) a]) c->setVisible (a == k);
            rows[1].back().title = "Arm " + juce::String (k + 1); rows[1].back().items = ofArm[(size_t) k]; resized();
        }
    };
}
