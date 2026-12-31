#pragma once

#include "CreatureStage.h"
#include "SepiaDsp.h"
#include "SepiaRender.h"

/*  Sepia's window: the cuttlefish itself, in three dimensions (SepiaModel.h, SepiaRender.h), over sand under shallow water. What a
    person can do with it: CreatureStage.h.

    Everything on its skin is the sound. Its colour cells open and close as the plug-in turns each pitch down or up, low at the
    tail and high at the arms, its left side the left channel and its right side the right: dark where it is held back, pale
    where it is let grow. So the wave passes over it as it passes through the sound. It wears the pattern that is chosen, takes
    the sand's colour as it hides, and shows its stripes and raises its arms as it shows itself.

    The weed behind it is the other tracks: a blade for each band, as tall as they are loud there. As it hides, more of it stands
    before it. Each hit leaves the ink, in the shape of the animal, where it was; and it darts away as the sound does. */

namespace tonkori::fx::sepia3d
{
    /** What the sound is doing, written by the audio thread. Levels and gains in dB. */
    struct Live
    {
        std::array<std::atomic<float>, sepia::bands> others {}, own {}, left {}, right {};
        std::atomic<float> background { 0.0f }, hidden { 0.0f }, ink { 0.0f }, side { 0.0f }, peak { 0.0f };
        std::atomic<int> hits { 0 }; std::atomic<bool> key { false };
        Live() { for (auto& v : others) v.store (-200.0f); for (auto& v : own) v.store (-200.0f); }
    };

    struct Kind
    {
        using Pose = sepia3d::Pose; using Part = sepia3d::Part; using Face = sepia3d::Face; using Look = sepia3d::Look; using Skin = sepia3d::Skin; using Renderer = sepia3d::Renderer;
        static constexpr const char* name = "Sepia";
        static constexpr int beats = 24;                                        // how many pictures the wave of its fin is
        static float to (float v, float steps) { return (float) juce::roundToInt (v * steps) / steps; }
        static Pose rounded (const Pose& p) { Pose q; q.show = to (p.show, 6.0f); q.round = (float) (juce::roundToInt (p.round * (float) beats) % beats) / (float) beats; q.shut = to (p.shut, 3.0f); q.gazeX = to (p.gazeX, 2.0f); q.gazeY = to (p.gazeY, 2.0f); q.awe = to (p.awe, 5.0f); return q; }
        static std::uint64_t key (const Pose& p)
        {
            const auto q = rounded (p); std::uint64_t k = 0; auto add = [&] (float v, float steps, int most) { k = k * (std::uint64_t) (most + 1) + (std::uint64_t) juce::jlimit (0, most, juce::roundToInt (v * steps)); };
            add (q.show + 1.0f, 6.0f, 12); add (q.round, (float) beats, beats); add (q.shut, 3.0f, 3); add (q.gazeX + 1.0f, 2.0f, 4); add (q.gazeY + 1.0f, 2.0f, 4); add (q.awe, 5.0f, 5); return k + 1;
        }
        static bool rounds (const Pose& p) { return p.round > 0.001f; }
        static void water (Painting& out, const View& v, int w, int h, const Look& l) { drawBed (out, v, w, h, l); }
    };

    class Stage : public creature::Stage<Kind>
    {
    public:
        enum Tie { eyes, weed, skin, fins, body, ink };

        Stage (Processor& p, sepia3d::Live& l) : creature::Stage<Kind> (p), sound (l)
        {
            hitsShown = sound.hits.load(); for (int k = 0; k < 34; ++k) flakes.push_back ({ somewhere(), hash (k, 1, 5) });
            wear.mottle = 1.0f; for (auto& s : wear.open) s.fill (rest);
        }

        const char* controlFor (Part p) const override
        {
            switch (p)
            {
                case Part::mantle: return "show"; case Part::fins: return "wave"; case Part::eyes: return "quick"; case Part::head: return "cell"; case Part::arms: return "range"; case Part::funnel: return "ink"; case Part::grass: return "under"; case Part::none: default: return nullptr;
            }
        }
        std::function<void (bool)> onKey;               // whether there are others on its key input, when that changes

        /** How open its dark cells are at a place along one of its sides (0 its tail, 1 its arms), and how tall the weed stands. */
        float openAt (int side, float along) const { return wear.open[(size_t) side][(size_t) juce::jlimit (0, 63, juce::roundToInt (along * 63.0f))]; }
        float weedAt (int band) const { return tall[(size_t) band]; }
        const Colours& wears() const { return wear; }
        int ghostsNow() const { return (int) ghosts.size(); }
        float asideNow() const { return aside; }

    protected:
        View viewNow() const override { View v; v.yaw = -0.80f + turnYaw; v.pitch = 0.36f + turnPitch; v.distance = 15.5f; v.zoom = 5.15f; v.target = { 0.45f, -0.12f, 0.0f }; return v; }
        Look lookNow() const override
        {
            Look l; l.light = col::lightTheme; auto asLight = [] (juce::Colour c) { return hue (c.getARGB() & 0xffffffu); };
            if (l.light) { l.high = asLight (col::bg.interpolatedWith (juce::Colour (0xffd4ece8), 0.65f)); l.low = asLight (col::bg.interpolatedWith (juce::Colour (0xff93c4c1), 0.55f)); l.sand = asLight (col::bg.interpolatedWith (juce::Colour (0xffd0b888), 0.70f)); }
            return l;
        }
        void touched (Part p) override { if (p == Part::eyes) blinkFor = 0.17; }        // poked in the eye, it blinks

        bool live (double dt) override
        {
            const bool still = tonkori::ui::motion::reduced(); auto near = [still] (float a, float b, float k) { return still || std::abs (b - a) < 0.003f ? b : a + (b - a) * k; };
            const float quick = 1.0f - (float) std::exp (-dt / 0.05), slow = 1.0f - (float) std::exp (-dt / 0.28), peak = sound.peak.exchange (0.0f); bool changed = false; quiet = peak > 0.0003f ? 0.0 : quiet + dt; const bool plays = quiet < 1.0;
            auto go = [&] (float& v, float target, float k, float least = 0.004f) { const float before = v; v = near (v, target, k); changed = changed || std::abs (v - before) > least; };
            if (const bool k = sound.key.load(); k != keyShown && plays) { keyShown = k; if (onKey) onKey (k); }

            // how it holds itself: as the control is, but it does not go all the way while there is nobody to hide from
            const float x = plain ("show") * 0.01f, there = plays ? sound.background.load() : 1.0f, is = x * mix (0.35f, 1.0f, there); pose.show = near (pose.show, is, slow);
            const float rate = plain ("wave") > 0.5f ? juce::jlimit (0.25f, 1.6f, plain ("waveRate")) : 0.36f; if (! still && plays) fin += dt * rate;
            pose.round = (float) (fin - std::floor (fin));
            blinkIn -= dt; blinkFor -= dt; if (blinkIn < 0.0 && (! plays || juce::roundToInt (pose.round * (float) Kind::beats) % Kind::beats == 5)) { blinkIn = 2.5 + 4.0 * random.nextDouble(); blinkFor = 0.17; }
            pose.shut = blinkFor > 0.0 && ! still ? 1.0f : near (pose.shut, 0.0f, 0.75f);
            glanceIn -= dt; if (glanceIn < 0.0) { glanceIn = 3.0 + 4.0 * random.nextDouble(); glance = random.nextInt (3) * 0.5f - 0.5f; }
            float gx = still || plays ? 0.0f : glance, gy = 0.0f; if (watching && ! plays) { gx = juce::jlimit (-1.0f, 1.0f, -(pointer.x - (float) getWidth() * 0.42f) / 300.0f); gy = juce::jlimit (-1.0f, 1.0f, -(pointer.y - (float) getHeight() * 0.45f) / 200.0f); }
            pose.gazeX = near (pose.gazeX, gx, slow); pose.gazeY = near (pose.gazeY, gy, slow);

            // its skin: each band's gain, left and right, as open or shut cells
            for (size_t s = 0; s < 2; ++s)
                for (size_t k = 0; k < 64; ++k)
                {
                    const float at = (float) k / 63.0f * (float) (sepia::bands - 1); const auto b = (size_t) juce::jmin (sepia::bands - 2, (int) at); const auto& from = s == 0 ? sound.left : sound.right; const float g = plays ? mix (from[b].load(), from[b + 1].load(), at - (float) b) : 0.0f;
                    const float to = g < 0.0f ? rest + (0.97f - rest) * (1.0f - std::exp (g / 9.0f)) : rest * std::exp (-g / 7.0f); go (wear.open[s][k], to, 0.55f, 0.006f);
                }
            const int pattern = juce::roundToInt (plain ("pattern")); go (wear.mottle, pattern == 1 ? 1.0f : (pattern == 2 ? 0.45f : 0.12f), slow); go (wear.broken, pattern == 2 ? 0.45f + 0.55f * plain ("outline") * 0.01f : 0.0f, slow);
            go (wear.hide, juce::jmax (0.0f, -is), slow); go (wear.show, juce::jmax (0.0f, is), slow); wear.light = col::lightTheme; wear.sand = lookNow().sand; wear.cast = col::lightTheme ? V3 { 1, 1, 1 } : V3 { 0.62f, 0.78f, 0.60f };
            if (changed || worn != col::lightTheme) { ++skinSerial; worn = col::lightTheme; }

            // the weed: the others, a blade for each of their bands
            for (size_t b = 0; b < tall.size(); ++b) { const float to = plays ? clamp01 ((sound.others[b].load() + 74.0f) / 56.0f) : 0.0f; go (tall[b], to, to > tall[b] ? 0.6f : 0.18f); }

            // each hit: it is startled, and leaves its ink
            const int n = sound.hits.load(); const float inks = plain ("ink") * 0.01f; auto f = frameShown();
            if (n != hitsShown) { hitsShown = n; startled = 1.0f; if (inks > 0.01f && f != nullptr && f->w > 4) { if (ghosts.size() > 5) ghosts.erase (ghosts.begin()); ghosts.push_back (leave (*f, inks, juce::jlimit (0.25f, 12.0f, plain ("inkTime") * 0.0006f))); } }
            for (auto& g : ghosts) g.age += (float) dt / g.life;
            changed = changed || ! ghosts.empty(); ghosts.erase (std::remove_if (ghosts.begin(), ghosts.end(), [] (const Ghost& g) { return g.age > 1.0f; }), ghosts.end());
            startled *= (float) std::exp (-dt / 0.35); pose.awe = near (pose.awe, juce::jlimit (0.0f, 1.0f, 0.36f + 0.34f * startled + 0.36f * wear.show - 0.16f * wear.hide), startled > 0.6f ? 0.8f : slow);

            // where it is: low as it hides, aside as the sound is; it bobs
            const float jets = plays ? sound.side.load() * plain ("jet") * 0.01f * juce::jmin (1.0f, 4.0f * inks) : 0.0f; go (aside, still ? 0.0f : jets, quick, 0.002f); const float bob = still || (! plays && ! watching) ? bobbed * 0.9f : 3.0f * (float) std::sin (clock * 0.8); go (bobbed, bob, 1.0f, 0.05f); go (sunk, 16.0f * wear.hide - 10.0f * wear.show, slow, 0.05f);
            carried = juce::AffineTransform::scale (1.0f + 0.05f * std::abs (aside), 1.0f - 0.04f * std::abs (aside), (float) getWidth() * 0.5f, (float) getHeight() * 0.5f).translated (120.0f * aside, sunk + bobbed - 8.0f * std::abs (aside));

            if (! still && (plays || watching)) { changed = true; swing += dt; for (auto& q : flakes) { q.at.y -= (float) dt * (0.05f + 0.08f * q.own); q.at.x += (float) dt * 0.12f; if (q.at.y < floorAt || q.at.x > 7.0f) { q.at = somewhere(); q.at.x -= 2.0f; } } }
            return changed;
        }

        // ---- laid over the picture: its colour cells
        Laid laid() const override { Laid l {}; l[0] = skinSerial; return l; }
        void layOn (const Frame& f, const Laid&, juce::Image::BitmapData& d) const override
        {
            for (int y = 0; y < f.halfH; ++y)
                for (int x = 0; x < f.halfW; ++x)
                {
                    float a, r, g, b; wear.at (f.lit[(size_t) (y * f.halfW + x)], a, r, g, b); auto byte = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) (v * 255.0f + 0.5f)); }; const auto top = byte (a);
                    reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y))->setARGB (top, juce::jmin (top, byte (r)), juce::jmin (top, byte (g)), juce::jmin (top, byte (b)));
                }
        }

        void drawBehind (juce::Graphics& g, const Frame& f) override
        {
            drawWeed (g, f, false); drawShadow (g, f); for (auto& q : ghosts) drawGhost (g, q);
            const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw < middle) flake (g, f, q.at, q.own);
        }
        void drawOver (juce::Graphics& g, const Frame& f) override
        {
            if (wear.hide > 0.02f) drawWeed (g, f, true);
            const float middle = f.camera.toScreen (f.face.heart).iw; for (auto& q : flakes) if (f.camera.toScreen (q.at).iw >= middle) flake (g, f, q.at, q.own);
        }

        void anchors (const Frame& f, int t, std::vector<juce::Point<float>>& out) const override
        {
            auto showing = [&] (const V3* at, int n, Part part) { for (int k = 0; k < n; ++k) if (const auto q = f.at (at[k]); f.partAt (q) == part) out.push_back (q); if (out.empty()) for (int k = 0; k < n; ++k) out.push_back (f.at (at[k])); };
            switch (t)
            {
                case eyes: { V3 rim[10]; int n = 0; const V3 r = f.camera.right, u = f.camera.upward, near = -f.camera.forward; for (int k = 0; k < 2; ++k) for (auto [x, y] : { std::pair<float, float> { -0.30f, 0.24f }, { -0.12f, 0.34f }, { 0.10f, 0.34f }, { 0.28f, 0.24f }, { 0.38f, 0.05f } }) rim[n++] = f.face.eyes[k] + r * x + u * y + near * 0.3f; showing (rim, n, Part::eyes); break; }
                case weed: for (int k = 2; k < sepia::bands; k += 3) { const auto b = blade (f, k, false); if (f.partAt (b.middle) == Part::none) out.push_back (b.middle); } if (out.empty()) out.push_back (blade (f, 30, false).root); break;
                case skin: showing (f.face.crest, 3, Part::head); break;
                case fins: showing (f.face.fins, 10, Part::fins); break;
                case ink: out.push_back (f.at (f.face.funnel)); break;
                default: showing (f.face.flank, 8, Part::mantle); break;
            }
        }
        float crossing (int t, Part part) const override { return part == Part::eyes ? 24.0f : ((t == body && (part == Part::mantle || part == Part::fins)) || (t == fins && part == Part::fins) ? 1.0f : 6.0f); }
        bool isLit (int t) const override
        {
            switch (t) { case eyes: return hovered == Part::eyes; case weed: return hovered == Part::grass || hovered == Part::arms; case skin: return hovered == Part::head; case fins: return hovered == Part::fins; case body: return hovered == Part::mantle; case ink: return hovered == Part::funnel; default: return false; }
        }
        Part onTop (const Frame& f, juce::Point<float> p) const override
        {
            if (f.partAt (p) != Part::none) return Part::none;
            for (int k = 0; k < sepia::bands; ++k) { const auto b = blade (f, k, false); if (juce::Line<float> (b.root, b.tip).findNearestPointTo (p).getDistanceFrom (p) < juce::jmax (4.0f, b.wide)) return Part::grass; }
            return Part::none;
        }

    private:
        static constexpr float rest = 0.42f;                // how open its cells are where nothing is done
        sepia3d::Live& sound; Colours wear; std::array<float, sepia::bands> tall {};
        double fin = 0.0, quiet = 10.0, blinkIn = 2.4, blinkFor = 0.0, glanceIn = 1.5, swing = 0.0; int hitsShown = 0, skinSerial = 1; bool keyShown = false, worn = false;
        float glance = 0.0f, startled = 0.0f, aside = 0.0f, bobbed = 0.0f, sunk = 0.0f;
        struct Flake { V3 at; float own; }; std::vector<Flake> flakes;
        /** Its ink: the shape it had, where it was. */
        struct Ghost { juce::Image shape; juce::AffineTransform at; juce::Point<float> middle; float age = 0.0f, life = 1.0f, strong = 1.0f; }; std::vector<Ghost> ghosts;

        V3 somewhere() { return { -7.0f + 13.0f * random.nextFloat(), floorAt + 5.0f * random.nextFloat(), -5.0f + 10.0f * random.nextFloat() }; }
        static juce::Colour green (float t) { return col::lightTheme ? juce::Colour (0xff557f63).interpolatedWith (juce::Colour (0xffa3b57e), t) : juce::Colour (0xff123f33).interpolatedWith (juce::Colour (0xff6fb07a), t); }

        // ---- the weed
        struct Blade { juce::Point<float> root, middle, tip; float wide = 2.0f; };
        /** A place that does not move with the animal. */
        static juce::Point<float> ground (const Frame& f, V3 p) { const auto s = f.camera.toScreen (p); return { s.x / f.scale, s.y / f.scale }; }
        /** One band's blade: low pitches at the left, high ones at the right, behind the animal however it is turned; or before it. */
        Blade blade (const Frame& f, int k, bool before) const
        {
            const V3 across = f.camera.right, back = unit (V3 { f.camera.forward.x, 0, f.camera.forward.z }); const float own = hash (k, before ? 7 : 3, 11), at = ((float) k + 0.5f) / (float) sepia::bands, share = before ? 0.62f * wear.hide : 1.0f, high_ = (0.16f + 2.75f * tall[(size_t) k]) * share, lean = (0.10f + 0.12f * tall[(size_t) k]) * (float) std::sin (swing * 0.9 + k * 0.37 + own * 2.0) + 0.16f * (own - 0.5f);
            const V3 foot = V3 { f.camera.view.target.x, 0, 0 } + across * ((at - 0.5f) * (before ? 8.4f : 11.8f) + 0.10f * (own - 0.5f)) + back * (before ? -2.1f + 0.5f * own : 3.0f + 0.9f * own); const V3 root { foot.x, floorAt, foot.z };
            Blade b; b.root = ground (f, root); b.middle = ground (f, root + V3 { 0, high_ * 0.55f, 0 } + across * (lean * 0.35f)); b.tip = ground (f, root + V3 { 0, high_, 0 } + across * lean); b.wide = juce::jmax (1.6f, 0.075f * f.camera.toScreen (root).iw * f.camera.scale / f.scale); return b;
        }
        void drawWeed (juce::Graphics& g, const Frame& f, bool before) const
        {
            const float solid = before ? 0.92f * juce::jmin (1.0f, 3.0f * wear.hide) : 1.0f; const bool lit = ! before && hovered == Part::grass;
            for (int k = 0; k < sepia::bands; ++k)
            {
                const auto b = blade (f, k, before); const float t = tall[(size_t) k], own = hash (k, 5, 2);
                for (int leaf = 0; leaf < 2; ++leaf)
                {
                    // (a second, shorter leaf beside it)
                    const float s = leaf == 0 ? 1.0f : 0.62f, off = leaf == 0 ? 0.0f : b.wide * (own > 0.5f ? 1.5f : -1.5f), w = b.wide * (leaf == 0 ? 0.5f : 0.4f); const auto root = b.root.translated (off * 0.3f, 0), mid = root + (b.middle - b.root) * s + juce::Point<float> (off * 0.5f, 0), tip = root + (b.tip - b.root) * s + juce::Point<float> (off, 0);
                    juce::Path p; p.startNewSubPath (root.x - w, root.y); p.quadraticTo (mid.x - w * 0.9f, mid.y, tip.x, tip.y); p.quadraticTo (mid.x + w * 0.9f, mid.y, root.x + w, root.y); p.closeSubPath();
                    juce::ColourGradient c (green (lit ? 0.35f : 0.05f + 0.15f * own).withAlpha (solid), root.x, root.y, green (juce::jmin (1.0f, 0.45f + 0.55f * t + (lit ? 0.25f : 0.0f))).withAlpha (solid), tip.x, tip.y - 1.0f, false); g.setGradientFill (c); g.fillPath (p);
                }
            }
        }

        // ---- its shadow on the sand, and its ink
        void drawShadow (juce::Graphics& g, const Frame& f) const
        {
            const float push = 120.0f * aside / juce::jmax (1.0f, f.camera.scale / f.scale * f.camera.toScreen (f.face.heart).iw), low = 1.0f - 0.25f * wear.show + 0.15f * wear.hide; const V3 shift = f.camera.right * push + V3 { -0.30f, 0, 0.22f };
            for (int k = 0; k < 16; ++k)
            {
                const float grow = 0.58f + 0.046f * (float) k; juce::Path p;
                for (int i = 0; i < 40; ++i) { const float a = 2.0f * pi * (float) i / 40.0f, c = std::cos (a); const auto q = ground (f, V3 { 0.42f + 3.35f * c * grow, floorAt + 0.01f, (1.60f + 0.35f * (1.0f - c)) * 0.82f * std::sin (a) * grow } + shift); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
                p.closeSubPath(); g.setColour ((col::lightTheme ? juce::Colour (0xff4b4632) : juce::Colour (0xff02090a)).withAlpha ((col::lightTheme ? 0.021f : 0.041f) * low)); g.fillPath (p);
            }
        }
        /** The shape it has now, soft at its edge. */
        static Ghost leave (const Frame& f, float strong, float life)
        {
            constexpr int less = 3; const int w = f.halfW / less + 13, h = f.halfH / less + 13; std::vector<float> a ((size_t) (w * h), 0.0f), b (a.size());
            for (int y = 6; y < h - 6; ++y) for (int x = 6; x < w - 6; ++x) { const int i = juce::jmin (f.halfW - 1, (x - 6) * less), j = juce::jmin (f.halfH - 1, (y - 6) * less); a[(size_t) (y * w + x)] = f.part[(size_t) (j * f.halfW + i)] != 0 ? 1.0f : 0.0f; }
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float s = 0; for (int k = -2; k <= 2; ++k) s += a[(size_t) (y * w + juce::jlimit (0, w - 1, x + k))]; b[(size_t) (y * w + x)] = s * 0.2f; }
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float s = 0; for (int k = -2; k <= 2; ++k) s += b[(size_t) (juce::jlimit (0, h - 1, y + k) * w + x)]; a[(size_t) (y * w + x)] = s * 0.2f; }
            }
            Ghost q; q.shape = juce::Image (juce::Image::SingleChannel, w, h, true, juce::SoftwareImageType()); { juce::Image::BitmapData d (q.shape, juce::Image::BitmapData::writeOnly); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const float smoke = 0.55f + 0.75f * fbm ({ (float) x * 0.09f, (float) y * 0.09f, 4.0f }, 3); *d.getPixelPointer (x, y) = (juce::uint8) (255.0f * clamp01 (a[(size_t) (y * w + x)] * smoke)); } }
            q.at = juce::AffineTransform::translation (-6.0f, -6.0f).scaled (2.0f * less).translated ((float) f.x, (float) f.y).scaled (1.0f / f.scale).followedBy (f.moved); q.middle = f.at (f.face.heart); q.strong = strong; q.life = life; return q;
        }
        static void drawGhost (juce::Graphics& g, const Ghost& q)
        {
            // it swells and thins, and lifts a little
            const float t = q.age, wide = 1.0f + 0.42f * std::sqrt (t); g.setColour ((col::lightTheme ? juce::Colour (0xff2b1d14) : juce::Colour (0xff0b0605)).withAlpha (0.94f * std::sqrt (q.strong) * juce::jmin (1.0f, 14.0f * t) * std::pow (1.0f - t, 1.6f)));
            g.drawImageTransformed (q.shape, q.at.followedBy (juce::AffineTransform::scale (wide, wide, q.middle.x, q.middle.y).translated (0, -26.0f * t)), true);
        }
        static void flake (juce::Graphics& g, const Frame& f, V3 p, float own) { const auto s = f.camera.toScreen (p); const juce::Point<float> at (s.x / f.scale, s.y / f.scale); const float k = f.sizeAt (p), soft = std::abs (s.iw - 1.0f / 15.5f) * 60.0f, r = k * (0.006f + 0.010f * own) * (1.0f + soft); g.setColour ((col::lightTheme ? juce::Colour (0xff6d8f8c) : juce::Colour (0xffd9efe4)).withAlpha (0.38f / (1.0f + soft * 1.6f))); g.fillEllipse (juce::Rectangle<float> (r * 2, r * 2).withCentre (at)); }
    };

    //==============================================================================
    class Panel : public creature::Panel<Stage>
    {
    public:
        static constexpr int width = 1120, height = 640;
        Panel (Processor& p, Live& l) : creature::Panel<Stage> (p, l)
        {
            rows[0] = { { Stage::eyes, "Eyes", { knob ("quick", "Quickness") } },
                        { Stage::skin, "Skin", { menu ("pattern", "Its pattern: all of it by one level; in patches; or in patches with its outline broken, the beginning of a sound to one side and the rest to the other"), knob ("cell", "Cell size"), knob ("outline", "Outline") } },
                        { Stage::weed, "The others: the weed", { knob ("under", "Under"), knob ("range", "Range") } } };
            rows[1] = { { Stage::ink, "Funnel: its ink", { knob ("ink", "Ink"), knob ("inkTime", "Ink time"), knob ("jet", "Jet") } },
                        { Stage::fins, "Fins: the wave", { knob ("wave", "Wave"), knob ("waveRate", "Wave rate"), pair (menu ("waveSync", "The wave comes at its own rate, or with the song"), menu ("way", "Which way the wave goes through the pitches")) } },
                        { Stage::body, "Body", { knob ("show", "Hide or Show") } } };
            stage.onKey = [this] (bool there) { resting = there ? "Drag a part to set it, the water to turn it" : "Choose the other tracks in the key bar below the window"; hint (Part::none); };
            resting = "Choose the other tracks in the key bar below the window"; hint (Part::none); resized();
        }
    };
}
