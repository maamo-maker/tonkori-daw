#pragma once

#include "CreatureStage.h"
#include "MesonychRender.h"

/*  Mesonych's window: the colossal squid itself, in three dimensions (MesonychModel.h, MesonychRender.h), in the cold water under
    the ice. What a person can do with it: CreatureStage.h.

    What it shows of the sound: its pupils are as wide as the filter is open, and widen with each note as the arms reach out.
    The light under its eyes is the resonance. It blushes with the bite. Bands of light run along its body with the sub, and
    rings go out from it through the water; its gland glows with what is heard. Each strike throws it back with a jet from
    its funnel, and the small fish by it start. It hangs deeper the deeper the note. */

namespace tonkori::fx::mesonych3d
{
    /** What the sound is doing, written by the audio thread. */
    struct Live
    {
        std::atomic<float> level { 0.0f }, cutoff { 0.0f }, note { 36.0f }, subHz { 32.0f }, peak { 0.0f };
        std::atomic<int> strikes { 0 }; std::atomic<bool> held { false };
    };

    struct Kind
    {
        using Pose = mesonych3d::Pose; using Part = mesonych3d::Part; using Face = mesonych3d::Face; using Look = mesonych3d::Look; using Skin = mesonych3d::Skin; using Renderer = mesonych3d::Renderer;
        static constexpr const char* name = "Mesonych";
        static constexpr int beats = 20;                                        // how many pictures the wave of its fins is
        static float to (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; }
        static Pose rounded (const Pose& p) { Pose q; q.open = to (p.open, 3.0f); q.round = (float) (juce::roundToInt (p.round * (float) beats) % beats) / (float) beats; q.shut = to (p.shut, 3.0f); q.gazeX = to (p.gazeX, 2.0f); q.gazeY = to (p.gazeY, 2.0f); return q; }
        static std::uint64_t key (const Pose& p)
        {
            const auto q = rounded (p); std::uint64_t k = 0; auto add = [&] (float v, float steps, int most) { k = k * (std::uint64_t) (most + 1) + (std::uint64_t) juce::jlimit (0, most, juce::roundToInt (v * steps)); };
            add (q.open, 3.0f, 3); add (q.round, (float) beats, beats); add (q.shut, 3.0f, 3); add (q.gazeX + 1.0f, 2.0f, 4); add (q.gazeY + 1.0f, 2.0f, 4); return k + 1;
        }
        static bool rounds (const Pose& p) { return p.round > 0.001f; }
        static void water (Painting& out, const View& v, int w, int h, const Look& l) { drawIce (out, v, w, h, l); }
    };

    class Stage : public creature::Stage<Kind>
    {
    public:
        enum Tie { arms, beak, eyes, fins, clubs, funnel, mantle };

        Stage (Processor& p, mesonych3d::Live& l) : creature::Stage<Kind> (p), sound (l)
        {
            struckShown = sound.strikes.load(); for (int k = 0; k < 40; ++k) flakes.push_back ({ somewhere(), hash (k, 1, 5) });
            for (int k = 0; k < 11; ++k) fish.push_back ({ hash (k, 2, 9), hash (k, 3, 9), hash (k, 4, 9) });
        }

        const char* controlFor (Part p) const override
        {
            switch (p)
            {
                case Part::mantle: return "sub"; case Part::fins: return "detune"; case Part::eyes: return "cutoff"; case Part::lamps: return "resonance"; case Part::arms: return "reach";
                case Part::clubs: return "hooks"; case Part::beak: return "drive"; case Part::funnel: return "release"; case Part::none: default: return nullptr;
            }
        }
        float pupilNow() const { return pupil; }
        int bubblesNow() const { return (int) bubbles.size(); }
        int ringsNow() const { return (int) rings.size(); }

    protected:
        View viewNow() const override { View v; v.yaw = -0.95f + turnYaw; v.pitch = -0.02f + turnPitch; v.distance = 15.5f; v.zoom = 4.30f; v.target = { 0.60f, -0.66f, 0.0f }; return v; }
        Look lookNow() const override
        {
            Look l; l.light = col::lightTheme; auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colours::white, 0.55f)); l.low = asLight (col::bg.interpolatedWith (juce::Colour (0xff86b3ba), 0.40f)); l.ice = hue (0xffffff); }
            return l;
        }
        void touched (Part p) override { if (p == Part::eyes) blinkFor = 0.17; }        // poked in the eye, it blinks

        bool live (double dt) override
        {
            const bool still = tonkori::ui::motion::reduced(); auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.06), slow = 1.0f - (float) std::exp (-dt / 0.25), peak = sound.peak.exchange (0.0f); bool changed = false; quiet = peak > 0.0004f ? 0.0 : quiet + dt; const bool plays = quiet < 1.2;
            const float level = plays ? sound.level.load() : 0.0f; const bool holds = plays && sound.held.load();

            // the arms reach out while a key is down, and the fins go on slowly while there is something to hear
            pose.open = near (pose.open, holds ? 0.34f + 0.66f * plain ("reach") * 0.01f : 0.0f, holds ? 0.6f : slow);
            if (! still && plays) wave += dt / 3.4;
            pose.round = (float) (wave - std::floor (wave));
            blinkIn -= dt; blinkFor -= dt; if (blinkIn < 0.0 && (! plays || juce::roundToInt (pose.round * (float) Kind::beats) % Kind::beats == 4)) { blinkIn = 2.5 + 4.0 * random.nextDouble(); blinkFor = 0.17; }
            pose.shut = blinkFor > 0.0 && ! still ? 1.0f : near (pose.shut, 0.0f, 0.75f);
            glanceIn -= dt; if (glanceIn < 0.0) { glanceIn = 3.0 + 4.0 * random.nextDouble(); glance = random.nextInt (3) * 0.5f - 0.5f; }
            float gx = still || plays ? 0.0f : glance, gy = 0.0f; if (watching && ! plays) { gx = juce::jlimit (-1.0f, 1.0f, -(pointer.x - (float) getWidth() * 0.42f) / 300.0f); gy = juce::jlimit (-1.0f, 1.0f, -(pointer.y - (float) getHeight() * 0.42f) / 200.0f); }
            pose.gazeX = near (pose.gazeX, gx, slow); pose.gazeY = near (pose.gazeY, gy, slow);

            // the pupils: as wide as the filter is open
            const float open = plays ? sound.cutoff.load() : plain ("cutoff"); const float to = 0.34f + 0.46f * clamp01 (std::log2 (juce::jmax (16.0f, open) / 16.0f) / 10.1f), was = pupil; pupil = near (pupil, to, to > pupil ? 0.8f : quick); changed = changed || std::abs (pupil - was) > 0.002f;
            auto go = [&] (float& v, float target, float k) { const float before = v; v = near (v, target, k); changed = changed || std::abs (v - before) > 0.003f; };
            go (lampNow, 0.16f + 0.84f * plain ("resonance") * 0.01f * (0.45f + 0.55f * level), quick); go (blush, (0.12f + 0.88f * level) * plain ("drive") * 0.01f, slow); go (heard, level, level > heard ? 0.8f : quick); go (bands, level * plain ("sub") * 0.01f, quick);
            if (bands > 0.01f && ! still) { band += dt * (0.35 + 0.012 * juce::jlimit (15.0f, 120.0f, sound.subHz.load())); band -= std::floor (band); changed = true; }

            // each strike throws it back, with a jet of bubbles; the small fish start
            auto f = frameShown(); const int n = sound.strikes.load();
            if (n != struckShown)
            {
                struckShown = n; if (! still) { thrown += 95.0f; startled = 1.0f; rings.push_back ({ 0.0f, 0.55f + 0.45f * plain ("sub") * 0.01f }); }
                if (f != nullptr && ! still) for (int k = 0; k < 9 && bubbles.size() < 60; ++k) { const auto at = f->at (f->face.funnel), to_ = f->at (f->face.funnel + f->face.funnelOut); const auto d = to_ - at; bubbles.push_back ({ at, { d.x * (1.6f + 2.4f * random.nextFloat()) + 40.0f * (random.nextFloat() - 0.5f), d.y * (1.6f + 2.4f * random.nextFloat()) + 40.0f * (random.nextFloat() - 0.5f) }, 0.0f, 1.5f + 3.6f * random.nextFloat() }); }
            }
            ringIn -= dt; if (bands > 0.2f && ringIn < 0.0 && ! still) { ringIn = 0.62; if (rings.empty() || rings.back().age > 0.3f) rings.push_back ({ 0.0f, 0.40f * bands }); }
            for (auto& r : rings) r.age += (float) dt / 1.5f;
            rings.erase (std::remove_if (rings.begin(), rings.end(), [] (const Ring& r) { return r.age > 1.0f; }), rings.end());
            for (auto& b : bubbles) { b.age += (float) dt / 1.7f; b.at += b.go * (float) dt; b.go = b.go * (float) std::exp (-2.6 * dt) + juce::Point<float> (0.0f, -70.0f * (float) dt); }
            bubbles.erase (std::remove_if (bubbles.begin(), bubbles.end(), [] (const Bubble& b) { return b.age > 1.0f; }), bubbles.end());
            startled *= (float) std::exp (-dt / 0.5); changed = changed || ! rings.empty() || ! bubbles.empty() || startled > 0.01f;

            // where it hangs: deeper with the note, and back after each strike
            const double h = juce::jmin (dt, 0.05); for (int k = 0; k < 4; ++k) { thrown += (float) (h * 0.25 * (-60.0 * back - 9.0 * thrown)); back += (float) (h * 0.25) * thrown; }
            depth = near (depth, plays ? juce::jlimit (-14.0f, 14.0f, (40.0f - sound.note.load()) * 0.7f) : 0.0f, slow); if (still) back = thrown = 0.0f;
            const float bob = still || (! plays && ! watching) ? bobbed * 0.9f : 3.0f * (float) std::sin (clock * 0.9); changed = changed || std::abs (bob - bobbed) > 0.05f || std::abs (thrown) > 0.2f; bobbed = bob;
            const float squash = 1.0f - 0.0022f * back; carried = juce::AffineTransform::scale (squash, 2.0f - squash, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f).translated (back, depth + bob - 0.25f * back);

            if (! still && (plays || watching)) { changed = true; swimBy += dt; for (auto& q : flakes) { q.at.y -= (float) dt * (0.06f + 0.10f * q.own); q.at.x += (float) dt * 0.10f; if (q.at.y < -5.0f || q.at.x > 7.0f) { q.at = somewhere(); q.at.x -= 2.0f; } } }
            return changed;
        }

        // ---- laid over the picture: the dark of its eyes, its blush, its lights
        Laid laid() const override { auto n = [] (float v) { return juce::jlimit (0, 255, juce::roundToInt (v * 255.0f)); }; Laid l {}; l[0] = n (lampNow); l[1] = n (pupil); l[2] = n (blush); l[3] = n (heard); l[4] = n (bands); l[5] = bands > 0.01f ? n ((float) band) : 0; return l; }
        void layOn (const Frame& f, const Laid& to, juce::Image::BitmapData& d) const override
        {
            struct Tone { int a = 0, r = 0, g = 0, b = 0; }; std::array<Tone, 256> dark {}, lampT {}, blushT {}, gold {}; std::array<int, 256> along {}; const bool light = col::lightTheme; const float edge = (float) to[1] / 255.0f;
            for (int i = 0; i < 256; ++i)
            {
                const float v = (float) i / 255.0f; dark[(size_t) i].a = i == 0 ? 0 : (int) (250.0f * smooth (1.0f - edge - 0.028f, 1.0f - edge + 0.028f, v));
                const float s = 1.0f - std::exp (-2.4f * v * (float) to[0] / 110.0f), w = s * s * 0.7f; auto add = [&] (Tone& t, float r, float g, float b, float k, float white) { t.r = (int) (255.0f * k * mix (r, 1.0f, white)); t.g = (int) (255.0f * k * mix (g, 1.0f, white)); t.b = (int) (255.0f * k * mix (b, 1.0f, white)); t.a = (int) ((light ? 1.0f : 0.90f) * (float) juce::jmax (t.r, t.g, t.b)); };
                add (lampT[(size_t) i], 0.52f, 0.95f, 1.0f, s, w); const float bl = v * (float) to[2] / 255.0f * 0.80f; blushT[(size_t) i] = { (int) (255.0f * bl), (int) (238.0f * bl), (int) (62.0f * bl), (int) (40.0f * bl) }; add (gold[(size_t) i], 1.0f, 0.70f, 0.32f, 0.62f * v * (float) to[3] / 255.0f, 0.15f);
                const float c = 0.5f + 0.5f * std::cos (6.2832f * (v * 2.6f + (float) to[5] / 255.0f)); along[(size_t) i] = (int) (255.0f * std::pow (c, 5.0f) * (float) to[4] / 255.0f * 0.62f);
            }
            for (int y = 0; y < f.halfH; ++y)
                for (int x = 0; x < f.halfW; ++x)
                {
                    const auto& l = f.lit[(size_t) (y * f.halfW + x)]; auto* px = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y));
                    const auto &t = lampT[(size_t) juce::jmin (255, l[0] + l[1])], &u = blushT[l[2]], &v = gold[l[5]]; const int run = along[l[6]] * l[7] / 255, left = 255 - u.a, night = dark[l[3]].a * (255 - l[4]) / 255, day = 255 - night; const int r = u.r + (t.r + v.r + run * 130 / 255) * left / 255, g = u.g + (t.g + v.g + run * 235 / 255) * left / 255, b = u.b + (t.b + v.b + run) * left / 255, most = juce::jmax (r, g, b), a = juce::jmax (u.a + (t.a + v.a + run * 9 / 10) * left / 255, most);
                    px->setARGB ((juce::uint8) juce::jmin (255, night + juce::jmin (255, a) * day / 255), (juce::uint8) (juce::jmin (255, r) * day / 255), (juce::uint8) (juce::jmin (255, g) * day / 255), (juce::uint8) (juce::jmin (255, b) * day / 255));
                }
        }

        void drawBehind (juce::Graphics& g, const Frame& f) override
        {
            const auto heart = f.at (f.face.heart);
            for (auto& r : rings) { const float t = r.age, w = 90.0f + 430.0f * std::sqrt (t), a = r.strength * (1.0f - t) * (1.0f - t); const auto e = juce::Rectangle<float> (w * 2.0f, w * 1.25f).withCentre (heart); for (auto [wide, k] : { std::pair<float, float> { 44.0f, 0.035f }, { 26.0f, 0.05f }, { 11.0f, 0.07f } }) { g.setColour (bright().withAlpha (a * k)); g.drawEllipse (e, wide * (0.6f + 0.6f * t)); } }
            drawFish (g); const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw < middle) flake (g, f, q.at, q.own);
        }
        void drawOver (juce::Graphics& g, const Frame& f) override
        {
            for (auto l : f.face.lamps) if (f.partAt (f.at (l)) == Part::lamps) halo (g, f.at (l), f.sizeAt (l) * (0.45f + 0.75f * lampNow), tone(), (col::lightTheme ? 0.30f : 0.42f) * lampNow);
            const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw >= middle) flake (g, f, q.at, q.own);
            for (auto& b : bubbles)
            {
                const float a = juce::jmin (1.0f, 8.0f * b.age) * (1.0f - b.age), r = b.size * (0.8f + 0.5f * b.age); const auto e = juce::Rectangle<float> (r * 2, r * 2).withCentre (b.at);
                g.setColour (bright().withAlpha (0.16f * a)); g.fillEllipse (e); g.setColour (bright().withAlpha (0.75f * a)); g.drawEllipse (e, 0.9f); g.setColour (juce::Colours::white.withAlpha (0.9f * a)); g.fillEllipse (juce::Rectangle<float> (r * 0.55f, r * 0.55f).withCentre (b.at.translated (-r * 0.35f, -r * 0.4f)));
            }
        }

        void anchors (const Frame& f, int t, std::vector<juce::Point<float>>& out) const override
        {
            auto showing = [&] (const V3* at, int n, Part part) { for (int k = 0; k < n; ++k) if (const auto q = f.at (at[k]); f.partAt (q) == part) out.push_back (q); if (out.empty()) for (int k = 0; k < n; ++k) out.push_back (f.at (at[k])); };
            switch (t)
            {
                case arms: showing (f.face.tips, 8, Part::arms); break;
                case beak: out.push_back (f.at (f.face.beak)); break;
                case eyes: { V3 rim[10]; int n = 0; const V3 r = f.camera.right, u = f.camera.upward, near = -f.camera.forward; for (int k = 0; k < 2; ++k) for (auto [x, y] : { std::pair<float, float> { -0.36f, 0.36f }, { -0.12f, 0.50f }, { 0.12f, 0.50f }, { 0.36f, 0.36f }, { 0.48f, 0.15f } }) rim[n++] = f.face.eyes[k] + r * x + u * y + near * 0.2f; showing (rim, n, Part::eyes); break; }
                case fins: showing (f.face.finTip, 2, Part::fins); break;
                case clubs: showing (f.face.clubs, 2, Part::clubs); break;
                case funnel: out.push_back (f.at (f.face.funnel)); break;
                default: { V3 low[4]; for (int k = 0; k < 4; ++k) { const auto q = mantleAt (0.42f + 0.11f * (float) k, pi); low[k] = q + V3 { 0, 0.12f, 0 }; } showing (low, 4, Part::mantle); break; }
            }
        }
        float crossing (int, Part part) const override { return part == Part::eyes ? 24.0f : 6.0f; }
        bool isLit (int t) const override
        {
            switch (t) { case arms: return hovered == Part::arms; case beak: return hovered == Part::beak; case eyes: return hovered == Part::eyes || hovered == Part::lamps; case fins: return hovered == Part::fins; case clubs: return hovered == Part::clubs; case funnel: return hovered == Part::funnel; case mantle: return hovered == Part::mantle; default: return false; }
        }

    private:
        mesonych3d::Live& sound;
        double wave = 0.0, quiet = 10.0, blinkIn = 2.4, blinkFor = 0.0, glanceIn = 1.5, band = 0.0, ringIn = 0.0, swimBy = 0.0; int struckShown = 0;
        float glance = 0.0f, pupil = 0.6f, lampNow = 0.2f, blush = 0.0f, heard = 0.0f, bands = 0.0f, thrown = 0.0f, back = 0.0f, depth = 0.0f, bobbed = 0.0f, startled = 0.0f;
        struct Ring { float age, strength; }; struct Bubble { juce::Point<float> at, go; float age, size; }; struct Flake { V3 at; float own; }; struct Fish { float x, y, own; };
        std::vector<Ring> rings; std::vector<Bubble> bubbles; std::vector<Flake> flakes; std::vector<Fish> fish;

        V3 somewhere() { return { -7.0f + 13.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat() }; }
        static juce::Colour tone() { return col::lightTheme ? juce::Colour (0xff18a7c4) : juce::Colour (0xff7fefff); }
        static juce::Colour bright() { return col::lightTheme ? juce::Colour (0xff2f8ea6) : juce::Colour (0xffc4f6ff); }
        static void flake (juce::Graphics& g, const Frame& f, V3 p, float own) { const auto s = f.camera.toScreen (p); const juce::Point<float> at (s.x / f.scale, s.y / f.scale); const float k = f.sizeAt (p), soft = std::abs (s.iw - 1.0f / 15.5f) * 60.0f, r = k * (0.007f + 0.012f * own) * (1.0f + soft); g.setColour (bright().withAlpha (0.42f / (1.0f + soft * 1.6f))); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at)); }
        /** A shoal of small fish far off, for how large it is. */
        void drawFish (juce::Graphics& g) const
        {
            const float w = (float) getWidth(), h = (float) getHeight(), run = (float) std::fmod (0.62 + swimBy * 0.012, 1.25) - 0.12f; const juce::Point<float> middle (w * run, h * (0.36f + 0.03f * (float) std::sin (swimBy * 0.23)));
            for (auto& q : fish)
            {
                const float swing = (float) std::sin (swimBy * (1.1 + q.own) + q.own * 20.0), away = 1.0f + 1.1f * startled, x = middle.x + (q.x - 0.5f) * 120.0f * away + 5.0f * swing, y = middle.y + (q.y - 0.5f) * 46.0f * away + 3.0f * swing, s = 4.2f + 2.6f * q.own, flick = 0.35f * (float) std::sin (swimBy * 9.0 + q.own * 30.0);
                juce::Path p; p.startNewSubPath (x + s, y); p.quadraticTo (x + s * 0.2f, y - s * 0.42f, x - s * 0.8f, y); p.lineTo (x - s * 1.35f, y - s * (0.36f + flick)); p.lineTo (x - s * 1.35f, y + s * (0.36f - flick)); p.lineTo (x - s * 0.8f, y); p.quadraticTo (x + s * 0.2f, y + s * 0.42f, x + s, y); p.closeSubPath();
                g.setColour (bright().withAlpha (0.36f + 0.20f * q.own)); g.fillPath (p);
            }
        }
    };

    //==============================================================================
    class Panel : public creature::Panel<Stage>
    {
    public:
        static constexpr int width = 1120, height = 640;
        Panel (Processor& p, Live& l) : creature::Panel<Stage> (p, l)
        {
            rows[0] = { { Stage::arms, "Arms", { knob ("reach", "Reach"), knob ("fall", "Draw back") } },
                        { Stage::eyes, "Eyes: the filter", { knob ("cutoff", "Cutoff"), knob ("resonance", "Resonance"), knob ("track", "Track") } },
                        { Stage::fins, "Fins: two voices", { knob ("voices", "Voices"), knob ("wave", "Wave"), knob ("second", "Second"), knob ("detune", "Apart"), knob ("drift", "Drift"), menu ("interval", "Where the second voice lies beside the first") } } };
            rows[1] = { { Stage::clubs, "Hooks", { knob ("hooks", "Hooks") } },
                        { Stage::beak, "Beak", { knob ("drive", "Bite") } },
                        { Stage::funnel, "Funnel: its breath", { knob ("attack", "Attack"), knob ("decay", "Decay"), knob ("sustain", "Sustain"), knob ("release", "Release") } },
                        { Stage::mantle, "Mantle: the sub", { knob ("sub", "Sub"), pair (menu ("under", "Where the sub lies: at the note, or an octave or two under it"), menu ("octave", "How far under the keys all of it sounds")) } },
                        { -1, "How it is played", { knob ("glide", "Glide"), knob ("touch", "Touch"), menu ("strikes", "Whether a key pressed while another is held strikes anew, or only moves the note") } } };
            hint (Part::none); resized();
        }
    protected:
        juce::Rectangle<int> helpAt() const override { return { getWidth() - 372, getHeight() - Stage::rowHeight - 20, 360, 16 }; }
    };
}
