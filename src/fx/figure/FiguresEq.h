#pragma once

#include "Figure.h"

/*  The machines of the equalizers. */

namespace tonkori::fx::figure
{
    /** Parametric EQ. How ship-builders and draughtsmen drew a fair curve: a thin strip of steel, bent, and held where it should
        be by lead weights. Each weight is a band: along the strip is its frequency, across it its gain. */
    class Spline : public Figure
    {
    public:
        explicit Spline (int bands = 4) : count (bands)
        {
            says = "A draughtsman's spline: lead weights bend a strip of steel into one fair curve"; scene.view = front (0.10f, 0.86f, 1.36f, { 0.0f, 0.08f, 0.02f }, 10.0f); scene.pool = 5.2f;
            static const char* g[5] { "b1.gain", "b2.gain", "b3.gain", "b4.gain", "b5.gain" }; static const char* f[5] { "b1.freq", "b2.freq", "b3.freq", "b4.freq", "b5.freq" }; static const char* w[5] { "b1.on", "b2.on", "b3.on", "b4.on", "b5.on" }; static const char* n[5] { "Band 1", "Band 2", "Band 3", "Band 4", "Band 5" };
            for (int k = 0; k < count; ++k) { gain[k] = g[k]; freq[k] = f[k]; on[k] = w[k]; handles.push_back ({ k + 1, g[k], n[k], 1, f[k] }); }
            { auto m = scene.still (of::walnut()); m.block ({ 0, 0.05f, 0 }, { 3.72f, 0.05f, 1.50f }, 0.03f); } { auto s = of::ivory(); s.coat = 0.1f; s.rough = 0.7f; auto m = scene.still (s); m.block ({ 0, 0.105f, 0 }, { 3.50f, 0.006f, 1.34f }, 0.002f); }
            { auto m = scene.still (of::matt ({ 0.30f, 0.42f, 0.50f }, 0.8f)); for (int k = -3; k <= 3; ++k) m.block ({ 0, 0.1115f, -z0 * (float) k / 3 }, { 3.2f, 0.0008f, k == 0 ? 0.0065f : 0.0028f }, 0.0004f); static const float hz[] { 20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000 }; for (float h : hz) { const bool ten = h == 100 || h == 1000 || h == 10000; m.block ({ across (Live::placeOfHz (h)), 0.1115f, 0 }, { ten ? 0.0055f : 0.0024f, 0.0008f, z0 + 0.03f }, 0.0004f); } }
            { auto m = scene.still (of::scale (of::brass (0.24f), { 0.02f, 0.015f, 0.01f }, 90)); m.sheet (1, 1, [] (float u, float v, Vtx& q) { q.p = { -3.2f + 6.4f * u, 0.136f, 1.32f - 0.17f * v }; q.n = { 0, 1, 0 }; }); } { auto m = scene.still (of::brass (0.24f)); m.block ({ 0, 0.122f, 1.235f }, { 3.24f, 0.013f, 0.09f }, 0.004f); }
            for (int k = 0; k < n_; ++k) { auto s = of::matt (tone (((float) k + 0.5f) / n_) * 0.55f, 0.6f); ink[k] = scene.add (s, 0, true); scene[ink[k]].casts = false; scene.make (ink[k]).block ({ 0, 0, -0.5f }, { 0.036f, 0.0012f, 0.5f }, 0.0008f); }
            steel_ = scene.add (of::polished (of::steel (0.12f)), 0, true);
            for (int k = 0; k < count; ++k)
            {
                Stuff lead; lead.base = { 0.20f, 0.205f, 0.22f }; lead.metal = 0.45f; lead.rough = 0.48f; lead.grain = Grain::cast; lead.depth = 0.5f; body[k] = scene.add (lead, k + 1, true);
                { auto m = scene.make (body[k]); m.sheet (44, 30, [] (float u, float v, Vtx& q) { auto p = [] (float a, float t) { const float b = (t - 0.5f) * pi, fat = 0.150f * std::cos (b) * (1 - 0.30f * std::sin (b)), y = std::max (-0.035f, fat * 0.95f * std::sin (a)); return V3 { fat * std::cos (a), 0.052f + y, -0.36f - 0.27f * std::sin (b) }; }; const float a = u * 2 * pi, e = 0.004f; q.p = p (a, v); q.n = unit (cross (p (a + e, v) - p (a - e, v), p (a, std::min (0.999f, v + e)) - p (a, std::max (0.001f, v - e)))); if (dot (q.n, V3 { std::cos (a), std::sin (a) + 0.001f, 0 }) < 0) q.n = q.n * -1.0f; }, true); }
                belt[k] = scene.add (of::enamel ({ 0.5f, 0.1f, 0.1f }), k + 1, true); { auto m = scene.make (belt[k]); m.at (Maker::along ({ 0, 0.052f, -0.395f }, { 0, 0, 1 })); m.ringed (0.135f, 0.1625f, 0, 0.055f, 48, 0.008f); }
                hook[k] = scene.add (of::polished (of::brass()), k + 1, true); { auto m = scene.make (hook[k]); m.wire ({ { 0, 0.10f, -0.17f }, { 0, 0.155f, -0.07f }, { 0, 0.150f, -0.015f }, { 0, 0.090f, 0.010f } }, 0.013f, 14); m.ball ({ 0, 0.155f, -0.30f }, 0.032f, 20); }
            }
        }
        void move (const Live& l) override
        {
            state.clear(); std::array<float, 97> c {}; for (int i = 0; i <= 96; ++i) c[(size_t) i] = std::max (-19.0f, std::min (19.0f, l.curve ((float) i / 96))); auto high = [&] (float p) { const float x = clamp01 (p) * 95.999f; const int i = (int) x; return mix (c[(size_t) i], c[(size_t) i + 1], x - (float) i); };
            auto line = [&] (float u) { const float p = -0.012f + 1.024f * u; return V3 { across (p), 0.158f, -z0 * high (p) / 18.0f }; }; { auto& b = scene[steel_]; b.shape.clear(); Maker m (b.shape); strip (m, 200, line, { 0, 1, 0 }, 0.0085f, 0.040f); }
            for (int k = 0; k < count; ++k)
            {
                const float p = l.raw (freq[k]) > 1 ? Live::placeOfHz (l.raw (freq[k])) : 0.15f + 0.2f * (float) k; const bool in = l.raw (on[k]) > 0.49f; up[k] = follow (up[k], in ? 0.0f : 1.0f, l.dt, 0.10f, 0.07f); const V3 at { across (p), 0.110f + 0.16f * up[k], -z0 * high (p) / 18.0f - 0.18f * up[k] }; scene[body[k]].x = scene[belt[k]].x = scene[hook[k]].x = put (at); scene[belt[k]].stuff.base = tone (p) * 0.8f; state.push_back (at.x); state.push_back (at.y); state.push_back (at.z);
            }
            for (int k = 0; k < n_; ++k) { const float p = ((float) k + 0.5f) / n_; lit[k] = follow (lit[k], bandAt (l.bandOut, p), l.dt, 0.012f, 0.13f); auto& b = scene[ink[k]]; b.shown = lit[k] > 0.02f; b.x = put ({ across (p), 0.1128f, z0 }); b.x.cz = { 0, 0, 1.75f * lit[k] }; b.glow = tone (p) * (0.10f + 0.10f * lit[k]); state.push_back (lit[k]); }
            for (float q : c) state.push_back (q);
        }
    private:
        static constexpr float z0 = 1.02f; static constexpr int n_ = 60; static float across (float p) { return -3.2f + 6.4f * p; }
        int count, ink[n_], steel_, body[5], belt[5], hook[5]; const char *gain[5], *freq[5], *on[5]; float up[5] {}, lit[n_] {};
    };

    /** Graphic EQ. A comb of steel reeds, each tuned to one pitch, that shiver when it sounds. A brass weight on each is its gain. */
    class Reeds : public Figure
    {
    public:
        Reeds()
        {
            says = "Ten reeds, each answering to its own pitch; the weight on each is how much of it is let through"; scene.view = front (0.20f, 0.14f, 1.30f, { 0, 1.09f, 0 }); scene.pool = 5; static const char* g[10] { "g1.gain", "g2.gain", "g3.gain", "g4.gain", "g5.gain", "g6.gain", "g7.gain", "g8.gain", "g9.gain", "g10.gain" }; static const char* o[10] { "g1.on", "g2.on", "g3.on", "g4.on", "g5.on", "g6.on", "g7.on", "g8.on", "g9.on", "g10.on" }; static const char* n[10] { "Band 1", "Band 2", "Band 3", "Band 4", "Band 5", "Band 6", "Band 7", "Band 8", "Band 9", "Band 10" };
            for (int k = 0; k < 10; ++k) { gain[k] = g[k]; on[k] = o[k]; handles.push_back ({ k + 1, g[k], n[k] }); }
            { auto m = scene.still (of::iron()); m.block ({ 0, 0.09f, 0 }, { 3.15f, 0.09f, 0.42f }, 0.03f); m.block ({ 0, 0.25f, -0.10f }, { 3.05f, 0.09f, 0.14f }, 0.02f); } { auto m = scene.still (of::brass (0.2f)); m.block ({ 0, 0.27f, 0.075f }, { 3.02f, 0.065f, 0.030f }, 0.012f); } { auto m = scene.still (of::steel()); for (int k = 0; k < 11; ++k) screw (m, { -2.92f + 0.584f * (float) k, 0.27f, 0.105f }, { 0, 0, 1 }, 0.034f); }
            { auto m = scene.still (of::scale (of::ivory(), { 0.03f, 0.03f, 0.03f }, 24)); for (int k = 0; k < 10; ++k) { const float x = place (k) + 0.185f; m.sheet (1, 1, [=] (float u, float v, Vtx& q) { q.p = { x - 0.055f + 0.11f * v, 0.42f + 0.86f * u, -0.118f }; q.n = { 0, 0, 1 }; }); } } { auto m = scene.still (of::iron()); for (int k = 0; k < 10; ++k) m.block ({ place (k) + 0.185f, 0.83f, -0.135f }, { 0.068f, 0.48f, 0.014f }, 0.006f); }
            for (int k = 0; k < 10; ++k)
            {
                reed[k] = scene.add (of::polished (of::steel (0.14f)), k + 1, true); scene[reed[k]].thin = true; flag[k] = scene.add (of::ivory(), k + 1, true); scene.make (flag[k]).block ({ 0, 0, 0.0f }, { 0.100f, 0.062f, 0.024f }, 0.012f); { auto s = of::polished (of::brass()); weight[k] = scene.add (s, k + 1, true); auto m = scene.make (weight[k]); m.block ({ 0, 0, 0.0f }, { 0.125f, 0.066f, 0.075f }, 0.016f); m.at (Maker::along ({ 0, 0, 0.075f }, { 0, 0, 1 })); m.cut ([] (float a) { return 0.048f + 0.0025f * std::cos (a * 22); }, 0, 0, 0.055f, 130, 0.008f); }
            }
            scene.lamps = { { { -2, 1.9f, 0.4f }, tone (0.15f), 1.2f, 0 }, { { 0, 1.7f, 0.4f }, tone (0.5f), 1.2f, 0 }, { { 2, 1.5f, 0.4f }, tone (0.85f), 1.2f, 0 } };
        }
        void move (const Live& l) override
        {
            state.clear(); float sum[3] {};
            for (int k = 0; k < 10; ++k)
            {
                const float p = ((float) k + 0.5f) / 10; swing[k] = follow (swing[k], std::pow (l.bandOut[(size_t) k], 1.6f), l.dt, 0.03f, 0.22f); phase[k] = std::fmod (phase[k] + l.dt * (17.0f + 2.9f * (float) k), 2 * pi); const float tall = 1.98f - 0.062f * (float) k, a = 0.19f * swing[k] * std::sin (phase[k]); const bool in = l.raw (on[k]) > 0.49f; auto lean = [=] (float t) { return a * t * t * (3 - t) * 0.5f; };
                auto& b = scene[reed[k]]; b.shape.clear(); const float x = place (k), y0 = 0.28f; Maker (b.shape).sheet (2, 16, [&] (float u, float v, Vtx& q) { q.p = { x + lean (v), y0 + (tall - y0) * v, 0.03f + 0.066f * (2 * u - 1) }; const float s = (lean (std::min (1.0f, v + 0.02f)) - lean (std::max (0.0f, v - 0.02f))) / (0.04f * (tall - y0)); q.n = unit (V3 { 1, -s, 0 }); }); Maker (b.shape).sheet (2, 16, [&] (float u, float v, Vtx& q) { q.p = { x + lean (v) + 0.014f * (2 * u - 1), y0 + (tall - y0) * v, 0.096f }; q.n = { 0, 0, 1 }; });
                const float g = 0.45f + 0.80f * l.at (gain[k]), t = (g - y0) / (tall - y0); scene[weight[k]].x = put ({ x + lean (t), g, 0.03f }) * turnZ (-1.5f * a * t); scene[weight[k]].stuff.base = in ? V3 { 0.86f, 0.60f, 0.26f } : V3 { 0.30f, 0.30f, 0.30f }; scene[flag[k]].x = put ({ x + lean (1), tall + 0.04f, 0.03f }) * turnZ (-1.5f * a); scene[flag[k]].glow = tone (p) * (0.05f + 0.85f * swing[k]); scene[flag[k]].stuff.base = mix (hue (0xe9dfc6), tone (p), 0.85f) * 0.6f; sum[std::min (2, k * 3 / 10)] += swing[k]; for (float q : { a, g, swing[k], in ? 1.0f : 0.0f }) state.push_back (q);
            }
            for (size_t j = 0; j < 3; ++j) scene.lamps[j].bright = 0.25f * sum[j];
        }
    private:
        static float place (int k) { return -2.68f + 0.584f * (float) k; } const char *gain[10], *on[10]; int reed[10], flag[10], weight[10]; float swing[10] {}, phase[10] {};
    };

    /** Precision EQ. How flatness is judged in a tool room: a strip over a straight edge of stone, and the light that comes through
        between them. Five micrometers press or lift the strip by hundredths. */
    class Micrometers : public Figure
    {
    public:
        Micrometers()
        {
            says = "Light through a gap, set to the hundredth by five micrometers: what gets through is the sound"; scene.view = front (0.16f, 0.13f, 1.30f, { 0, 1.10f, 0 }); scene.pool = 5; static const char* g[5] { "b1.gain", "b2.gain", "b3.gain", "b4.gain", "b5.gain" }; static const char* f[5] { "b1.freq", "b2.freq", "b3.freq", "b4.freq", "b5.freq" }; static const char* w[5] { "b1.on", "b2.on", "b3.on", "b4.on", "b5.on" }; static const char* n[5] { "Band 1", "Band 2", "Band 3", "Band 4", "Band 5" };
            for (int k = 0; k < 5; ++k) { gain[k] = g[k]; freq[k] = f[k]; on[k] = w[k]; handles.push_back ({ k + 1, g[k], n[k], 1, f[k] }); }
            { auto s = of::stone ({ 0.030f, 0.031f, 0.034f }); s.rough = 0.22f; s.coat = 0.7f; s.depth = 0.10f; auto m = scene.still (s); m.block ({ 0, 0.27f, 0.02f }, { 3.25f, 0.27f, 0.36f }, 0.018f); } { auto m = scene.still (of::brushed (0.22f)); m.rod ({ -3.25f, 1.98f, -0.06f }, { 3.25f, 1.98f, -0.06f }, 0.055f, 32, 0.012f); } { auto m = scene.still (of::brass (0.2f)); for (float x : { -3.18f, 3.18f }) { m.block ({ x, 1.30f, -0.06f }, { 0.055f, 0.80f, 0.10f }, 0.015f); m.block ({ x, 0.545f, -0.02f }, { 0.12f, 0.03f, 0.24f }, 0.01f); } }
            for (int k = 0; k < n_; ++k) pane[k] = light_(); steel_ = scene.add (of::polished (of::steel (0.1f)), 0, true);
            for (int k = 0; k < 5; ++k)
            {
                rider[k] = scene.add (of::ink(), k + 1, true); { auto m = scene.make (rider[k]); m.block ({ 0, 1.98f, -0.06f }, { 0.115f, 0.105f, 0.115f }, 0.02f); m.block ({ 0, 1.80f, -0.01f }, { 0.07f, 0.11f, 0.065f }, 0.02f); } barrel[k] = scene.add (of::scale (of::brushed (0.2f), { 0.03f, 0.03f, 0.03f }, 10), k + 1, true); { auto m = scene.make (barrel[k]); m.sheet (40, 1, [] (float u, float v, Vtx& q) { const float a = 2 * pi * v; q.p = { 0.058f * std::sin (a), 1.71f - 0.42f * u, -0.01f + 0.058f * std::cos (a) }; q.n = { std::sin (a), 0, std::cos (a) }; }); auto& s = scene[barrel[k]].shape; s.clear(); Maker (s).sheet (1, 40, [] (float u, float v, Vtx& q) { const float a = 2 * pi * v; q.p = { 0.058f * std::sin (a), 1.71f - 0.52f * u, -0.01f + 0.058f * std::cos (a) }; q.n = { std::sin (a), 0, std::cos (a) }; q.v = std::abs (v - 0.5f) * 2; }); }
                thimble[k] = scene.add (of::brushed (0.18f), k + 1, true); { auto m = scene.make (thimble[k]); m.turned ({ { 0.060f, 0.0f }, { 0.088f, 0.05f }, { 0.095f, 0.07f }, { 0.095f, 0.23f } }, 60, 0.006f); m.cut ([] (float a) { return 0.103f + 0.003f * std::cos (a * 44); }, 0.05f, 0.23f, 0.40f, 264, 0.01f); m.disc (0.07f, 0.40f, 0.42f, 40, 0.008f); } mark[k] = scene.add (of::matt ({ 0.02f, 0.02f, 0.02f }), k + 1, true); { auto m = scene.make (mark[k]); for (int j = 0; j < 25; ++j) { const float a = (float) j * 2 * pi / 25; m.x = turnY (a); m.block ({ 0, j % 5 == 0 ? 0.120f : 0.108f, 0.0955f }, { 0.0024f, j % 5 == 0 ? 0.035f : 0.022f, 0.0015f }, 0.0006f); } }
                spindle[k] = scene.add (of::polished (of::steel()), k + 1, true); { auto m = scene.make (spindle[k]); m.disc (0.032f, 0.0f, 0.78f, 28, 0.006f); } tip[k] = scene.add (of::enamel ({ 0.5f, 0.1f, 0.1f }), k + 1, true); scene.make (tip[k]).ringed (0.031f, 0.056f, 0.004f, 0.050f, 32, 0.008f);
            }
            scene.lamps = { { { -1.7f, 0.75f, 0.30f }, tone (0.25f), 0.9f, 0 }, { { 0, 0.75f, 0.30f }, tone (0.5f), 0.9f, 0 }, { { 1.7f, 0.75f, 0.30f }, tone (0.8f), 0.9f, 0 } };
        }
        void move (const Live& l) override
        {
            state.clear(); std::array<float, 97> c {}; for (int i = 0; i <= 96; ++i) { c[(size_t) i] = std::max (-19.0f, std::min (19.0f, l.curve ((float) i / 96))); state.push_back (c[(size_t) i]); } auto high = [&] (float p) { const float x = clamp01 (p) * 95.999f; const int i = (int) x; return 0.84f + 0.24f * mix (c[(size_t) i], c[(size_t) i + 1], x - (float) i) / 18.0f; }; auto across = [] (float p) { return -2.95f + 5.9f * p; };
            { auto& b = scene[steel_]; b.shape.clear(); Maker m (b.shape); strip (m, 180, [&] (float u) { return V3 { -3.13f + 6.26f * u, high ((-3.13f + 6.26f * u + 2.95f) / 5.9f), 0.0f }; }, { 0, 0, 1 }, 0.011f, 0.17f); }
            float sum[3] {}; for (int k = 0; k < n_; ++k) { const float p = ((float) k + 0.5f) / n_; lit[k] = follow (lit[k], std::pow (bandAt (l.bandOut, p), 1.5f), l.dt, 0.012f, 0.12f); auto& b = scene[pane[k]]; b.shape.clear(); Maker (b.shape).sheet (1, 1, [&] (float u, float v, Vtx& q) { const float pp = ((float) k + u) / n_; q.p = { across (pp), 0.53f + (high (pp) - 0.54f) * v, -0.17f }; q.n = { 0, 0, 1 }; }); b.glow = tone (p) * (0.10f + 2.1f * lit[k]); sum[std::min (2, k * 3 / n_)] += lit[k]; state.push_back (lit[k]); } for (size_t j = 0; j < 3; ++j) scene.lamps[j].bright = sum[j] / (n_ / 3) * 1.4f;
            for (int k = 0; k < 5; ++k)
            {
                const float p = l.raw (freq[k]) > 1 ? Live::placeOfHz (l.raw (freq[k])) : 0.12f + 0.19f * (float) k, x = across (p), y = high (p) + 0.012f; const bool in = l.raw (on[k]) > 0.49f; up[k] = follow (up[k], in ? 0.0f : 0.22f, l.dt, 0.1f, 0.1f); const float turn = (y + up[k]) * 42.0f; scene[rider[k]].x = scene[barrel[k]].x = put ({ x, 0, 0 }); scene[spindle[k]].x = scene[tip[k]].x = put ({ x, y + up[k], -0.01f }); scene[tip[k]].stuff.base = tone (p) * 0.8f; scene[thimble[k]].x = scene[mark[k]].x = put ({ x, y + up[k] + 0.36f, -0.01f }) * turnY (turn); state.push_back (x); state.push_back (up[k]);
            }
        }
    private:
        static constexpr int n_ = 40; int pane[n_], steel_, rider[5], barrel[5], thimble[5], mark[5], spindle[5], tip[5]; const char *gain[5], *freq[5], *on[5]; float up[5] {}, lit[n_] {};
    };

    /** Passive EQ. Nothing here makes the sound louder: only coils of copper and plates in air, that let some pitches by more easily. */
    class CoilsAndPlates : public Figure
    {
    public:
        enum Part { none, coreL, coilL, coreH, coilH, plateL, plateH, core3 };
        CoilsAndPlates()
        {
            says = "Coils and air: iron slid into copper lets a pitch through, plates turned together hold it back"; scene.view = front (0.18f, 0.24f, 1.28f, { 0, 1.0f, 0 }); scene.pool = 5; handles = { { coreL, "lowBoost", "Low boost" }, { coilL, "lowFreq", "Low frequency" }, { coreH, "highBoost", "High boost" }, { coilH, "highFreq", "High frequency" }, { plateL, "lowAtten", "Low atten" }, { plateH, "highAtten", "High atten" }, { core3, "bandwidth", "Bandwidth" } };
            { auto m = scene.still (of::walnut()); m.block ({ 0, 0.10f, 0 }, { 3.25f, 0.10f, 0.82f }, 0.04f); } { auto m = scene.still (of::ebonite()); m.block ({ 0, 0.215f, 0 }, { 3.08f, 0.022f, 0.68f }, 0.012f); }
            coil (-2.25f, 0.44f, 0.66f, 21, 0.0135f, coilL); coil (2.30f, 0.30f, 0.44f, 15, 0.0125f, coilH); core[0] = iron_ (0.17f, 0.95f, coreL); core[1] = iron_ (0.115f, 0.78f, coreH);
            // the choke lying between them
            { auto m = scene.still (of::wire ({ 0.72f, 0.26f, 0.12f }), core3); m.x = put ({ 0.02f, 0.62f, -0.02f }) * turnZ (0.5f * pi); m.turned ({ { 0, -0.33f }, { 0.26f, -0.33f }, { 0.285f, -0.30f }, { 0.285f, 0.30f }, { 0.26f, 0.33f }, { 0, 0.33f } }, 60, 0.02f); } { auto m = scene.still (of::ebonite(), core3); m.x = put ({ 0.02f, 0.62f, -0.02f }) * turnZ (0.5f * pi); for (float y : { -0.37f, 0.33f }) m.disc (0.34f, y, y + 0.04f, 60, 0.012f); m.x = {}; for (float x : { -0.33f, 0.37f }) m.block ({ x, 0.36f, -0.02f }, { 0.03f, 0.13f, 0.20f }, 0.01f); } core[2] = scene.add (of::gun (0.3f), core3, true); { auto m = scene.make (core[2]); m.x = turnZ (0.5f * pi); m.disc (0.10f, -0.42f, 0.42f, 40, 0.012f); m.x = put ({ -0.42f, 0, 0 }) * turnZ (0.5f * pi); m.disc (0.05f, 0, 0.12f, 30, 0.01f); }
            plates (-1.08f, plateL, 0); plates (1.14f, plateH, 1);
            { auto m = scene.still (of::wire ({ 0.86f, 0.43f, 0.20f })); m.wire ({ { -2.25f, 0.30f, 0.46f }, { -1.90f, 0.27f, 0.56f }, { -1.45f, 0.27f, 0.50f }, { -1.35f, 0.36f, 0.36f } }, 0.014f); m.wire ({ { -0.78f, 0.36f, 0.36f }, { -0.60f, 0.27f, 0.42f }, { -0.34f, 0.28f, 0.34f }, { -0.30f, 0.44f, 0.22f } }, 0.014f); m.wire ({ { 0.36f, 0.44f, 0.22f }, { 0.44f, 0.28f, 0.34f }, { 0.70f, 0.27f, 0.42f }, { 0.86f, 0.36f, 0.36f } }, 0.014f); m.wire ({ { 1.44f, 0.36f, 0.36f }, { 1.60f, 0.27f, 0.48f }, { 1.95f, 0.27f, 0.46f }, { 2.14f, 0.30f, 0.32f } }, 0.014f); }
            for (int k = 0; k < 2; ++k) for (int j = 0; j < 14; ++j) { const int b = field[k][j] = light_(); auto m = scene.make (b); const float a = (float) (j % 7) * 2 * pi / 7 + (j > 6 ? 0.45f : 0.0f), R = (k ? 0.52f : 0.74f) * (j > 6 ? 1.42f : 1.0f), y = k ? 0.80f : 0.92f; m.bent (52, 5, [=] (float t) { const float q = 0.34f + (pi - 0.68f) * t, s = std::sin (q), r = R * s * s; return V3 { (k ? 2.30f : -2.25f) + r * s * std::cos (a), y + r * std::cos (q) * 1.45f, r * s * std::sin (a) }; }, [] (float) { return 0.0040f; }, false); }
            scene.lamps = { { { -2.25f, 1.45f, 0.2f }, tone (0.15f), 0.9f, 0 }, { { 2.30f, 1.25f, 0.2f }, tone (0.8f), 0.8f, 0 } };
        }
        void move (const Live& l) override
        {
            // (these two controls are lists, not numbers)
            static constexpr float lows[4] { 20, 30, 60, 100 }, highs[7] { 3000, 4000, 5000, 8000, 10000, 12000, 16000 }; const float pl = Live::placeOfHz (lows[std::max (0, std::min (3, (int) (l.raw ("lowFreq") + 0.5f)))]), ph = Live::placeOfHz (highs[std::max (0, std::min (6, (int) (l.raw ("highFreq") + 0.5f)))]);
            const float a = std::pow (bandAt (l.bandOut, pl), 1.5f), b = std::pow (bandAt (l.bandOut, ph), 1.5f); low = follow (low, a, l.dt, 0.02f, 0.16f); high = follow (high, b, l.dt, 0.02f, 0.12f);
            const float in0 = l.at ("lowBoost"), in1 = l.at ("highBoost"), wide_ = l.at ("bandwidth"), t0 = l.at ("lowAtten"), t1 = l.at ("highAtten"); scene[core[0]].x = put ({ -2.25f, 1.36f - 0.80f * in0, 0 }); scene[core[1]].x = put ({ 2.30f, 1.06f - 0.62f * in1, 0 }); scene[core[2]].x = put ({ 0.02f - 0.36f * (1 - wide_), 0.62f, -0.02f }); scene[rotor[0]].x = put ({ -1.08f, 0.78f, 0 }) * turnZ (pi * (1 - t0)); scene[rotor[1]].x = put ({ 1.14f, 0.78f, 0 }) * turnZ (pi * (1 - t1));
            for (int j = 0; j < 14; ++j) { const float s = j > 6 ? 0.55f : 1.0f; scene[field[0][j]].glow = tone (pl) * (0.04f + (0.5f + in0) * 1.5f * low * s); scene[field[1][j]].glow = tone (ph) * (0.04f + (0.5f + in1) * 1.5f * high * s); } scene.lamps[0].bright = 0.9f * low; scene.lamps[1].bright = 0.9f * high; scene.lamps[0].colour = tone (pl); scene.lamps[1].colour = tone (ph); say ({ low, high, in0, in1, wide_, t0, t1, pl, ph });
        }
    private:
        int core[3], rotor[2], field[2][14]; float low = 0, high = 0;
        void coil (float x, float r, float tall, int turns, float wire, int part) { { auto m = scene.still (of::ebonite(), part); m.to (x, 0, 0); m.ringed (r - 0.12f, r + 0.12f, 0.235f, 0.285f, 80, 0.012f); m.ringed (r - 0.12f, r + 0.12f, 0.285f + tall, 0.335f + tall, 80, 0.012f); m.ringed (r - 0.07f, r - 0.045f, 0.28f, 0.29f + tall, 72, 0.004f); } auto m = scene.still (of::polished (of::copper()), part); for (int j = 0; j < 2; ++j) { const float R = r - 0.018f + 0.036f * (float) j * 1.4f; m.bent (turns * 40, 9, [=] (float t) { const float a = t * (float) turns * 2 * pi; return V3 { x + R * std::cos (a), 0.30f + (tall - 0.03f) * t, R * std::sin (a) }; }, [=] (float) { return wire; }); } }
        int iron_ (float r, float tall, int part) { const int b = scene.add (of::gun (0.28f), part, true); auto m = scene.make (b); m.disc (r, -0.10f, tall - 0.10f, 48, 0.014f); return cap (b, r, tall - 0.10f, part); }
        int cap (int b, float r, float y, int) { auto m = scene.make (b); m.turned ({ { 0, y }, { r * 0.36f, y }, { r * 0.36f, y + 0.05f }, { r * 0.62f, y + 0.08f }, { r * 0.62f, y + 0.17f }, { r * 0.4f, y + 0.19f }, { 0, y + 0.19f } }, 40, 0.01f); return b; }
        void plates (float x, int part, int k)
        {
            { auto m = scene.still (of::ebonite(), part); m.block ({ x, 0.70f, -0.40f }, { 0.44f, 0.46f, 0.022f }, 0.012f); m.block ({ x, 0.265f, 0.0f }, { 0.44f, 0.03f, 0.43f }, 0.012f); } { auto m = scene.still (of::glass ({ 0.93f, 0.97f, 0.96f }, 0.95f), part); m.block ({ x, 0.72f, 0.40f }, { 0.44f, 0.44f, 0.018f }, 0.008f); } { auto m = scene.still (of::brass (0.18f), part); for (float a : { -0.36f, 0.36f }) m.rod ({ x + a, 0.31f, -0.44f }, { x + a, 0.31f, 0.44f }, 0.022f, 18, 0.005f); m.rod ({ x, 1.09f, -0.44f }, { x, 1.09f, 0.44f }, 0.022f, 18, 0.005f); }
            auto half = [] (float r, float gap) { std::vector<P2> p; for (int i = 0; i <= 30; ++i) { const float a = pi * (float) i / 30; p.push_back ({ r * std::cos (a), -gap - r * std::sin (a) }); } return p; }; { auto m = scene.still (of::brushed (0.2f), part); m.x = put ({ x, 0.78f, 0 }); for (int j = 0; j < 9; ++j) { const float z = -0.32f + 0.08f * (float) j; m.plate (half (0.385f, 0.03f), z - 0.007f, z + 0.007f, 0.003f); } }
            rotor[k] = scene.add (of::polished (of::brass()), part, true); { auto m = scene.make (rotor[k]); for (int j = 0; j < 8; ++j) { const float z = -0.28f + 0.08f * (float) j; m.plate (half (0.355f, -0.02f), z - 0.007f, z + 0.007f, 0.003f); } m.at (Maker::along ({ 0, 0, -0.46f }, { 0, 0, 1 })); m.disc (0.035f, 0, 0.98f, 28, 0.006f); m.at (Maker::along ({ 0, 0, 0.45f }, { 0, 0, 1 })); m.cut ([] (float a) { return 0.115f + 0.005f * std::cos (a * 24); }, 0, 0, 0.10f, 192, 0.014f); }
        }
    };

    /** Dynamic EQ. Four hollow spheres of brass, each deaf to all but one pitch; when it sounds, the flame beside it leaps. */
    class Flames : public Figure
    {
    public:
        Flames()
        {
            says = "Each sphere hears one pitch and moves one flame: it burns taller as that pitch grows"; scene.view = front (0.16f, 0.16f, 1.30f, { 0, 1.08f, 0 }); scene.pool = 5; static const char* t[4] { "t1", "t2", "t3", "t4" }; static const char* f[4] { "f1", "f2", "f3", "f4" }; static const char* g[4] { "d1", "d2", "d3", "d4" }; static const char* o[4] { "on1", "on2", "on3", "on4" }; static const char* q[4] { "g1", "g2", "g3", "g4" }; static const char* a[4] { "Band 1 threshold", "Band 2 threshold", "Band 3 threshold", "Band 4 threshold" }; static const char* b[4] { "Band 1 dynamic", "Band 2 dynamic", "Band 3 dynamic", "Band 4 dynamic" };
            for (int k = 0; k < 4; ++k) { freq[k] = f[k]; on[k] = o[k]; dyn[k] = g[k]; gain[k] = q[k]; handles.push_back ({ 1 + 2 * k, t[k], a[k], 1, f[k] }); handles.push_back ({ 2 + 2 * k, g[k], b[k] }); }
            { auto m = scene.still (of::oxblood()); m.block ({ 0, 0.09f, 0 }, { 3.25f, 0.09f, 0.52f }, 0.035f); m.block ({ 0, 0.20f, 0 }, { 3.12f, 0.03f, 0.42f }, 0.018f); }
            for (int k = 0; k < 4; ++k)
            {
                const float r = 0.44f - 0.065f * (float) k, x = place (k), y = 1.20f + 0.03f * (float) k; { auto m = scene.still (of::polished (of::brass()), 1 + 2 * k); const V3 d = unit (V3 { -0.55f, 0.10f, 0.83f }); m.at (Maker::along ({ x, y, -0.06f }, d)); std::vector<P2> p; for (int i = 0; i <= 36; ++i) { const float a = -0.5f * pi + (0.5f * pi + 1.12f) * (float) i / 36; p.push_back ({ r * std::cos (a), r * std::sin (a) }); } p[0].x = 0; p.push_back ({ r * 0.36f, r * 1.02f }); p.push_back ({ r * 0.34f, r * 1.20f }); p.push_back ({ r * 0.40f, r * 1.24f }); p.push_back ({ r * 0.37f, r * 1.27f }); p.push_back ({ r * 0.28f, r * 1.22f }); p.push_back ({ r * 0.28f, r * 0.6f }); m.turned (p, 84, 0.004f); m.ringed (r * 0.998f, r * 1.022f, -0.022f, 0.022f, 84, 0.006f); }
                { auto m = scene.still (of::brass (0.2f), 1 + 2 * k); m.to (x, 0, -0.06f); m.turned ({ { 0, 0.23f }, { 0.17f, 0.23f }, { 0.17f, 0.26f }, { 0.06f, 0.31f }, { 0.036f, 0.36f }, { 0.036f, y - r - 0.07f }, { 0.07f, y - r - 0.04f }, { 0.09f, y - r + 0.03f }, { 0, y - r + 0.03f } }, 44, 0.012f); }
                const float bx = x + 0.70f; { auto m = scene.still (of::matt ({ 0.045f, 0.022f, 0.016f }, 0.5f)); m.wire ({ { x + r * 0.96f, y - 0.04f, -0.10f }, { x + r + 0.10f, y - 0.12f, -0.10f }, { bx - 0.13f, 0.72f, -0.04f }, { bx - 0.06f, 0.70f, 0.0f } }, 0.020f, 12); } { auto m = scene.still (of::polished (of::brass()), 2 + 2 * k); m.to (bx, 0, 0); m.turned ({ { 0, 0.23f }, { 0.13f, 0.23f }, { 0.13f, 0.255f }, { 0.045f, 0.29f }, { 0.030f, 0.34f }, { 0.030f, 0.60f }, { 0.095f, 0.62f }, { 0.095f, 0.78f }, { 0.030f, 0.80f }, { 0.024f, 0.98f }, { 0.034f, 1.00f }, { 0.012f, 1.01f }, { 0, 0.99f } }, 44, 0.008f); } valve[k] = scene.add (of::ebonite(), 2 + 2 * k, true); { auto m = scene.make (valve[k]); m.at (Maker::along ({}, { 0, 0, 1 })); m.cut ([] (float a) { return 0.070f + 0.010f * std::cos (a * 5); }, 0, 0.0f, 0.055f, 100, 0.012f); m.disc (0.018f, -0.06f, 0.075f, 18, 0.004f); } fire[k] = light_(); core[k] = light_();
            }
        }
        void move (const Live& l) override
        {
            state.clear(); time = std::fmod (time + l.dt, 600.0f); scene.lamps.resize (3);
            for (int k = 0; k < 4; ++k)
            {
                const float p = l.raw (freq[k]) > 1 ? Live::placeOfHz (l.raw (freq[k])) : 0.15f + 0.23f * (float) k; const bool in = l.raw (on[k]) > 0.49f; const float e = std::pow (bandAt (l.band, p), 1.3f); lit[k] = follow (lit[k], e, l.dt, 0.015f, 0.10f); const float quiet = lit[k] < 0.004f ? 0.0f : 1.0f, x = place (k) + 0.70f, h = in ? 0.16f + 0.62f * lit[k] : 0.05f, w = 0.036f + 0.036f * lit[k], sway = quiet * (0.030f * std::sin (time * 9.1f + (float) k * 2) + 0.020f * std::sin (time * 15.7f + (float) k)) * (0.3f + lit[k]);
                for (int j = 0; j < 2; ++j) { auto& b = scene[j ? core[k] : fire[k]]; b.shape.clear(); const float H = j ? h * 0.42f : h, W = j ? w * 0.55f : w, z = j ? 0.03f : 0.0f; Maker (b.shape).sheet (18, 16, [&] (float u, float v, Vtx& q) { const float a = 2 * pi * u, r = W * std::pow (std::sin (pi * std::pow (std::min (0.999f, v), 0.62f)), 0.9f) * (1 - 0.35f * v) + 0.0015f, y = 1.012f + H * v, dx = sway * v * v; q.p = { x + dx + r * std::cos (a), y, z + r * std::sin (a) }; q.n = unit (V3 { std::cos (a), 0.2f, std::sin (a) }); }, true); }
                const V3 warm = mix (hue (0xff9a3c), tone (p), 0.55f); scene[fire[k]].glow = warm * (0.8f + 1.3f * lit[k]); scene[core[k]].glow = in ? mix (warm, V3 { 1, 1, 0.92f }, 0.7f) * (1.5f + 1.5f * lit[k]) : hue (0x4a78ff) * 0.8f; scene[valve[k]].x = put ({ x, 0.70f, 0.115f }) * turnZ (-4.0f * l.at (dyn[k])); for (float s : { lit[k], sway, h, p, l.at (dyn[k]) }) state.push_back (s); if (k > 0) scene.lamps[(size_t) k - 1] = { { x, 1.25f, 0.12f }, warm, 0.9f, in ? 0.25f + 1.1f * lit[k] : 0.05f };
            }
        }
    private:
        static float place (int k) { return -2.62f + 1.53f * (float) k; } const char *freq[4], *on[4], *dyn[4], *gain[4]; int valve[4], fire[4], core[4]; float lit[4] {}, time = 0;
    };

    /** Match EQ. A copying machine: a wheel feels its way along a brass pattern, and a point cuts the same line into slate. */
    class Copier : public Figure
    {
    public:
        enum Part { none, wheel, carriage, pattern, slate };
        Copier()
        {
            says = "A wheel follows the pattern, a point cuts the same line below: the shape of one sound, given to another"; scene.view = front (0.17f, 0.17f, 1.30f, { 0, 1.09f, 0 }); scene.pool = 5; handles = { { wheel, "amount", "Amount" }, { carriage, "smooth", "Smoothing" }, { pattern, "range", "Range" }, { slate, "high", "To", 1, "low" } };
            { auto m = scene.still (of::green()); m.block ({ 0, 0.08f, 0 }, { 3.35f, 0.08f, 0.62f }, 0.03f); for (float x : { -3.18f, 3.18f }) m.block ({ x, 1.13f, -0.30f }, { 0.075f, 1.0f, 0.13f }, 0.025f); } { auto m = scene.still (of::polished (of::steel())); for (float y : { 1.98f, 2.12f }) m.rod ({ -3.18f, y, -0.30f }, { 3.18f, y, -0.30f }, 0.026f, 24, 0.004f); } screw_ = scene.add (of::brass (0.2f), 0, true); { auto m = scene.make (screw_); m.bent (2600, 7, [] (float t) { const float a = t * 180 * 2 * pi; return V3 { -3.10f + 6.2f * t, 0.028f * std::sin (a), 0.028f * std::cos (a) }; }, [] (float) { return 0.010f; }); m.rod ({ -3.18f, 0, 0 }, { 3.18f, 0, 0 }, 0.024f, 12, 0.002f); }
            { auto m = scene.still (of::stone ({ 0.030f, 0.034f, 0.038f }), slate); m.x = put ({ 0, 0.50f, 0.36f }) * turnX (-0.16f); m.block ({}, { 3.02f, 0.34f, 0.030f }, 0.010f); } { auto m = scene.still (of::brass (0.22f)); m.block ({ 0, 0.185f, 0.40f }, { 3.08f, 0.03f, 0.07f }, 0.01f); }
            { auto s = of::brass (0.30f); s.grain = Grain::brushed; s.count = 90; s.depth = 0.4f; plate_ = scene.add (s, pattern, true); } cutLine = light_(); { auto m = scene.make (box = scene.add (of::ink(), carriage, true)); m.block ({ 0, 2.05f, -0.30f }, { 0.19f, 0.15f, 0.075f }, 0.025f); m.block ({ 0, 2.05f, -0.21f }, { 0.055f, 0.15f, 0.030f }, 0.01f); } slide = scene.add (of::brushed (0.2f), wheel, true); { auto m = scene.make (slide); m.block ({ 0, 0.455f, -0.17f }, { 0.035f, 0.485f, 0.016f }, 0.006f); m.block ({ 0, 0.06f, -0.205f }, { 0.020f, 0.09f, 0.03f }, 0.006f); } roller = scene.add (of::polished (of::steel()), wheel, true); { auto m = scene.make (roller); m.at (Maker::along ({ 0, 0, -0.035f }, { 0, 0, 1 })); m.ringed (0.03f, 0.075f, 0, 0.07f, 48, 0.01f); for (int k = 0; k < 4; ++k) { m.x = turnZ (0.5f * pi * (float) k); m.block ({ 0.045f, 0, 0 }, { 0.03f, 0.008f, 0.02f }, 0.003f); } }
            arm = scene.add (of::brass (0.18f), wheel, true); { auto m = scene.make (arm); m.rod ({ 0, 0, 0 }, { 0, 1, 0 }, 0.020f, 20, 0.0f); } head = scene.add (of::polished (of::brass()), wheel, true); { auto m = scene.make (head); m.ball ({ 0, 0, 0 }, 0.045f, 28); m.at (Maker::along ({ 0, 0, 0 }, { 0, -0.35f, -0.9f })); m.turned ({ { 0, 0.02f }, { 0.03f, 0.02f }, { 0.026f, 0.10f }, { 0.004f, 0.16f }, { 0, 0.165f } }, 24, 0.004f); } scene.lamps = { { { 0, 0.5f, 0.55f }, amber(), 0.5f, 0 } };
        }
        void move (const Live& l) override
        {
            const float e = Live::loud (l.in); go = follow (go, e > 0.02f ? 1.0f : 0.0f, l.dt, 0.3f, 0.6f); if (go < 0.004f) go = 0; walk = std::fmod (walk + l.dt * go * 0.13f, 2.0f); const float t = walk < 1 ? walk : 2 - walk, u = t * t * (3 - 2 * t), amount = std::max (0.02f, l.at ("amount")); std::array<float, 97> c {}; bool new_ = false; for (int i = 0; i <= 96; ++i) { c[(size_t) i] = std::max (-15.0f, std::min (15.0f, l.curve ((float) i / 96))); if (std::abs (c[(size_t) i] - was[(size_t) i]) > 0.02f) new_ = true; } if (new_ || scene[plate_].shape.v.empty()) { was = c; amt = amount; } auto high = [&] (float p) { const float x = clamp01 (p) * 95.999f; const int i = (int) x; return mix (was[(size_t) i], was[(size_t) i + 1], x - (float) i); };
            const float grow = std::min (3.0f, 1.0f / std::max (0.30f, amount)); auto top = [&] (float p) { return 1.26f + std::max (-0.30f, std::min (0.30f, high (p) * grow / 15.0f * 0.30f)); }; auto across = [] (float p) { return -2.85f + 5.7f * p; }; auto low = [&] (float p) { const float y = 0.27f * high (p) / 15.0f; return V3 { across (p), 0.50f + y * std::cos (0.16f), 0.36f + 0.034f + y * std::sin (-0.16f) * 1.0f }; };
            if (new_ || scene[plate_].shape.v.empty()) { auto& b = scene[plate_]; b.shape.clear(); Maker m (b.shape); m.sheet (190, 1, [&] (float s, float v, Vtx& q) { q.p = { across (s), mix (0.16f, top (s), v), -0.02f }; q.n = { 0, 0, 1 }; }); m.sheet (190, 1, [&] (float s, float v, Vtx& q) { q.p = { across (s), top (s), -0.02f - 0.05f * v }; q.n = unit (V3 { -(top (s + 0.01f) - top (s - 0.01f)) / 0.114f, 1, 0 }); }); for (float s : { 0.0f, 1.0f }) m.sheet (1, 1, [&] (float a, float v, Vtx& q) { q.p = { across (s), mix (0.16f, top (s), v), -0.02f - 0.05f * a }; q.n = { s > 0.5f ? 1.0f : -1.0f, 0, 0 }; }); auto& k = scene[cutLine]; k.shape.clear(); Maker (k.shape).bent (190, 6, [&] (float s) { return low (s); }, [] (float) { return 0.0060f; }); }
            const float x = across (u), slope = (top (u + 0.004f) - top (u - 0.004f)) / 0.0456f; const V3 n = unit (V3 { -slope, 1, 0 }), w = V3 { x, top (u), -0.045f } + n * 0.075f, p = low (u) + V3 { 0, 0.045f, 0.15f }; scene[box].x = put ({ w.x, 0, 0 }); scene[slide].x = put ({ w.x, w.y, 0.09f }); scene[roller].x = put (w) * turnZ (-x / 0.075f); scene[arm].x = reachTo ({ w.x, w.y + 0.10f, -0.08f }, p); scene[head].x = put (p); scene[screw_].x = put ({ 0, 2.05f, -0.36f }) * turnX (x * 20); scene[cutLine].glow = amber() * (0.55f + 1.4f * e * go); scene.lamps[0].at = p + V3 { 0, 0, 0.05f }; scene.lamps[0].bright = 0.6f * e * go; const float sum = [&] { float q = 0; for (int i = 0; i <= 96; ++i) q += was[(size_t) i] * (float) (i + 3); return q; }(); say ({ x, sum, go > 0 ? e : 0 });
        }
    private:
        int screw_, plate_, cutLine, box, slide, roller, arm, head; float go = 0, walk = 0.35f, amt = 1; std::array<float, 97> was {};
    };
}
