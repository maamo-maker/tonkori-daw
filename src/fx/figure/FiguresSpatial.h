#pragma once

#include "Figure.h"

/*  The machines of space. */

namespace tonkori::fx::figure
{
    /** MS Encoder. A differential: two wheels drive it, left and right. The cage between them turns with what they have in common,
        and the small gears in the cage turn with what they have not. That is mid and side, in brass. */
    class Differential : public Figure
    {
    public:
        enum Part { none, cage, spider, wheelL, wheelR };
        Differential()
        {
            says = "A differential: the cage turns with what left and right have in common, the small gears with their difference"; scene.view = front (0.40f, 0.20f, 1.24f, { 0.0f, 1.10f, 0 }); scene.pool = 4.8f; handles = { { cage, "mid", "Mid level" }, { spider, "side", "Side level (width)" }, { wheelL, "l.level", "Left level" }, { wheelR, "r.level", "Right level" } };
            { auto m = scene.still (of::ink()); m.block ({ 0, 0.07f, 0 }, { 3.15f, 0.07f, 0.52f }, 0.03f); for (float x : { -1.42f, 1.42f }) { m.block ({ x, 0.52f, 0 }, { 0.10f, 0.42f, 0.16f }, 0.025f); m.at (Maker::along ({ x - 0.13f, y0, 0 }, { 1, 0, 0 })); m.ringed (0.085f, 0.22f, 0, 0.26f, 56, 0.02f); m.x = {}; } } { auto m = scene.still (of::brass (0.2f)); for (float x : { -1.42f, 1.42f }) for (float s : { -0.145f, 0.125f }) { m.at (Maker::along ({ x + s, y0, 0 }, { 1, 0, 0 })); m.ringed (0.08f, 0.14f, 0, 0.02f, 48, 0.006f); } }
            const float A = 0.90f, g1 = std::atan2 (24.0f, 14.0f), g2 = 0.5f * pi - g1;
            for (int s = 0; s < 2; ++s) { const float d = s ? 1.0f : -1.0f; auto st = of::brass (0.20f); if (s) st.base = { 0.72f, 0.70f, 0.67f }; side[s] = scene.add (st, s ? wheelR : wheelL, true); auto m = scene.make (side[s]); m.x = Maker::along ({}, { d, 0, 0 }); bevel (m, A, g1, 24, 0.30f, 0.0f); shaft[s] = scene.add (of::polished (of::steel()), s ? wheelR : wheelL, true); auto q = scene.make (shaft[s]); q.rod ({ d * 0.5f, 0, 0 }, { d * 2.92f, 0, 0 }, 0.075f, 40, 0.008f); wheel[s] = scene.add (s ? of::green() : of::oxblood(), s ? wheelR : wheelL, true); auto w = scene.make (wheel[s]); w.x = Maker::along ({ d * 2.42f - 0.09f, 0, 0 }, { 1, 0, 0 }); w.ringed (0.60f, 0.78f, 0, 0.18f, 110, 0.03f); w.disc (0.17f, -0.02f, 0.20f, 50, 0.02f); for (int k = 0; k < 5; ++k) { const float a = (float) k * 0.4f * pi; w.x = {}; w.taper ({ d * 2.42f, 0.14f * std::cos (a), 0.14f * std::sin (a) }, { d * 2.42f, 0.63f * std::cos (a), 0.63f * std::sin (a) }, 0.055f, 0.038f, 20); } rim[s] = scene.add (of::polished (s ? of::steel() : of::brass()), s ? wheelR : wheelL, true); auto r = scene.make (rim[s]); r.x = Maker::along ({ d * 2.42f - 0.055f, 0, 0 }, { 1, 0, 0 }); r.ringed (0.775f, 0.795f, 0, 0.11f, 110, 0.006f); }
            for (int s = 0; s < 2; ++s) { const float d = s ? 1.0f : -1.0f; small[s] = scene.add (of::copper (0.20f), spider, true); auto m = scene.make (small[s]); m.x = Maker::along ({}, { 0, d, 0 }); bevel (m, A, g2, 14, 0.30f, 0.5f); }
            frame_ = scene.add (of::polished (of::brass()), cage, true); { auto m = scene.make (frame_); m.x = Maker::along ({ -0.055f, 0, 0 }, { 1, 0, 0 }); m.ringed (0.98f, 1.06f, 0, 0.11f, 130, 0.012f); m.x = {}; m.rod ({ 0, -1.04f, 0 }, { 0, 1.04f, 0 }, 0.055f, 32, 0.006f); for (float s : { -1.0f, 1.0f }) m.rod ({ 0, s * 0.86f, 0 }, { 0, s * 1.12f, 0 }, 0.12f, 40, 0.015f); m.ball ({ 0, 0, 0 }, 0.12f, 36); } teeth = scene.add (of::steel (0.2f), cage, true); { auto m = scene.make (teeth); m.x = Maker::along ({ -0.045f, 0, 0 }, { 1, 0, 0 }); m.gear (1.095f, 72, 1.055f, 0, 0.09f, 0.006f); }
        }
        void move (const Live& l) override
        {
            float m = 0, s = 0, lr = 0; if (l.waveL != nullptr && l.waveR != nullptr) for (int i = std::max (0, l.waves - 1400); i < l.waves; ++i) { const float a = 0.5f * (l.waveL[i] + l.waveR[i]), b = 0.5f * (l.waveL[i] - l.waveR[i]); m += a * a; s += b * b; lr += l.waveL[i] * l.waveL[i] - l.waveR[i] * l.waveR[i]; } auto loud = [] (float e) { return Live::loud (10.0f * std::log10 (std::max (1.0e-9f, 2.0f * e / 1400.0f))); }; mid = follow (mid, loud (m), l.dt, 0.10f, 0.45f); sid = follow (sid, loud (s) * (lr < 0 ? -1.0f : 1.0f), l.dt, 0.15f, 0.45f); if (mid < 0.003f) mid = 0; if (std::abs (sid) < 0.003f) sid = 0;
            const float whole = 2 * pi * 84; M = std::fmod (M + l.dt * 2.6f * mid * mid, whole); S = std::fmod (S + l.dt * 3.2f * sid * std::abs (sid) + whole, whole); const Xf c = put ({ 0, y0, 0 }); scene[frame_].x = scene[teeth].x = c * turnX (M); const float turns[2] { M + S, M - S }; for (int k = 0; k < 2; ++k) { scene[side[k]].x = scene[shaft[k]].x = scene[wheel[k]].x = scene[rim[k]].x = c * turnX (turns[k]); scene[small[k]].x = c * turnX (M) * turnY ((k ? 1.0f : -1.0f) * (k ? S : S) * 24.0f / 14.0f * (k ? 1.0f : -1.0f) * (k ? 1.0f : -1.0f)); } say ({ M, S });
        }
    private:
        static constexpr float y0 = 1.16f; int side[2], shaft[2], wheel[2], rim[2], small[2], frame_, teeth; float mid = 0, sid = 0, M = 0.35f, S = 0;
        /** A bevel gear round y, its teeth towards the middle of the world: the distance of its rim from there, the half angle of its cone, its teeth. */
        static void bevel (Maker& m, float far, float half, int n, float wide, float phase)
        {
            const float mod = 2 * far * std::sin (half) / (float) n, sg = std::sin (half), cg = std::cos (half); const V3 dummy; (void) dummy; auto high = [=] (float a) { float t = a * (float) n / (2 * pi) + phase + 0.5f; t -= std::floor (t); return mod * (-1.15f + 2.05f * smooth (0.72f, 0.26f, std::abs (t - 0.5f) * 2)); };
            auto at = [=] (float a, float d, float h) { const float r = sg * d + cg * h, y = cg * d - sg * h; return V3 { r * std::cos (a), y, r * std::sin (a) }; }; const int round = n * 12; const float lo = far - wide;
            m.sheet (round, 1, [&] (float u, float v, Vtx& q) { const float a = 2 * pi * u, d = mix (lo, far, v), k = d / far, e = 0.004f; q.p = at (a, d, high (a) * k); const V3 da = at (a + e, d, high (a + e) * k) - at (a - e, d, high (a - e) * k), dd = at (a, d + e, high (a) * (d + e) / far) - at (a, d - e, high (a) * (d - e) / far); q.n = unit (cross (da, dd)); const V3 out { cg * std::cos (a), -sg, cg * std::sin (a) }; if (dot (q.n, out) < 0) q.n = -q.n; }, true);
            for (float end : { lo, far }) m.sheet (round, 1, [&] (float u, float v, Vtx& q) { const float a = 2 * pi * u, k = end / far; q.p = at (a, end, mix (-1.9f * mod, high (a), v) * k); q.n = V3 { sg * std::cos (a), cg, sg * std::sin (a) } * (end > lo ? 1.0f : -1.0f); }, true);
            const V3 a = at (0, far, -1.8f * mod), b = at (0, lo, -1.8f * mod * lo / far); m.turned ({ { 0, b.y + 0.02f }, { b.x * 0.55f, b.y + 0.02f }, { b.x, b.y }, { a.x, a.y }, { a.x * 0.80f, a.y + 0.06f }, { a.x * 0.42f, a.y + 0.08f }, { a.x * 0.36f, a.y + 0.20f }, { 0, a.y + 0.20f } }, 84, 0.012f);
        }
    };

    /** Spot Aligner. A bell is struck: the wave comes to the near microphone first and to the main pair later. The difference is
        what is set right. */
    class Wavefronts : public Figure
    {
    public:
        enum Part { none, spot, pair, bell, rule };
        Wavefronts()
        {
            says = "The wave reaches the near microphone first and the main pair later: what lies between them is the delay"; scene.view = front (0.10f, 0.50f, 1.24f, { 0.0f, 0.46f, 0.02f }, 9.5f); scene.pool = 5.4f; handles = { { spot, "y", "Spot distance in front", 1, "x" }, { pair, "spacing", "Pair spacing" }, { bell, "src", "Spot to source" }, { rule, "level", "Spot level" } };
            { auto s = of::stone ({ 0.034f, 0.038f, 0.045f }); s.rough = 0.42f; s.depth = 0.12f; auto m = scene.still (s); m.block ({ 0, -0.03f, -0.15f }, { 3.75f, 0.03f, 1.85f }, 0.01f); } scene.floor = -0.06f;
            auto stand = [&] (int b, float tall, float leg) { auto m = scene.make (b); m.rod ({ 0, 0.05f, 0 }, { 0, tall, 0 }, 0.022f, 18, 0.003f); for (int k = 0; k < 3; ++k) { const float a = 0.5f + 2.0944f * (float) k; m.rod ({ 0, 0.14f, 0 }, { leg * std::cos (a), 0.012f, leg * std::sin (a) }, 0.012f, 12, 0.003f); } m.disc (0.032f, 0.10f, 0.18f, 24, 0.008f); };
            legs[0] = scene.add (of::gun(), pair, true); stand (legs[0], 0.86f, 0.30f); legs[1] = scene.add (of::gun(), spot, true); stand (legs[1], 0.56f, 0.22f); bar = scene.add (of::brushed (0.2f), pair, true); scene.make (bar).block ({ 0, 0.875f, 0 }, { 1, 0.014f, 0.030f }, 0.006f);
            for (int k = 0; k < 3; ++k) { mic[k] = scene.add (of::polished (of::steel (0.12f)), k < 2 ? pair : spot, true); { auto m = scene.make (mic[k]); m.at (Maker::along ({ 0, 0, 0.17f }, { 0, 0, -1 })); m.turned ({ { 0, -0.08f }, { 0.055f, -0.07f }, { 0.078f, -0.02f }, { 0.078f, 0.30f }, { 0, 0.30f } }, 36, 0.006f); } grille[k] = scene.add (of::brass (0.22f), k < 2 ? pair : spot, true); { auto m = scene.make (grille[k]); m.at (Maker::along ({ 0, 0, -0.13f }, { 0, 0, -1 })); for (int j = 0; j < 4; ++j) m.ringed (0.04f, 0.081f, 0.004f + 0.022f * (float) j, 0.018f + 0.022f * (float) j, 36, 0.003f); m.disc (0.074f, 0.088f, 0.096f, 36, 0.003f); } ear[k] = light_(); { auto m = scene.make (ear[k]); m.at (Maker::along ({ 0, 0, -0.232f }, { 0, 0, -1 })); m.ringed (0.084f, 0.108f, 0, 0.012f, 40, 0.003f); } }
            base_ = scene.add (of::walnut(), bell, true); scene.make (base_).block ({ 0, 0.045f, 0 }, { 0.24f, 0.045f, 0.24f }, 0.02f); cup = scene.add (of::polished (of::brass()), bell, true); scene[cup].thin = true; { auto m = scene.make (cup); m.turned ({ { 0.325f, 0.17f }, { 0.27f, 0.25f }, { 0.22f, 0.40f }, { 0.205f, 0.53f }, { 0.14f, 0.63f }, { 0.045f, 0.665f }, { 0.045f, 0.715f }, { 0, 0.73f } }, 64, 0.012f); m.disc (0.026f, 0.08f, 0.24f, 16, 0.004f); }
            tape = scene.add (of::scale (of::brass (0.26f), { 0.02f, 0.015f, 0.01f }, 40), rule, true); for (int k = 0; k < waves_; ++k) ring[k] = light_(); near_ = light_(); scene.lamps = { { { 0, 0.4f, 0 }, amber(), 0.8f, 0 } };
        }
        void move (const Live& l) override
        {
            // (near things take more of the floor than far ones, as on a map of a hall one would draw for this)
            const float sx = 2 * l.at ("x") - 1, X = 2.6f * (sx < 0 ? -1.0f : 1.0f) * std::sqrt (std::abs (sx)), Z = 0.52f - 1.55f * std::pow (l.at ("y"), 0.45f), gap = 0.42f + 0.32f * l.at ("src"), half = 0.10f + 0.85f * l.at ("spacing"), a = 0.2f + 0.75f * l.at ("angle"); const V3 P { 0, 0, 1.18f }, S { X, 0, Z }, B = S + V3 { 0.0f, 0, -gap }; scene[legs[0]].x = put (P); scene[bar].x = [&] { Xf q = put (P); q.cx = { half + 0.05f, 0, 0 }; return q; }(); const V3 to = unit (P - B); (void) to; scene[legs[1]].x = put (S + V3 { 0, 0, 0.17f });
            const Xf at_[3] { put (P + V3 { -half, 0.945f, 0 }) * turnY (a), put (P + V3 { half, 0.945f, 0 }) * turnY (-a), put (S + V3 { 0, 0.60f, 0.10f }) }; for (int k = 0; k < 3; ++k) scene[mic[k]].x = scene[grille[k]].x = scene[ear[k]].x = at_[k];
            const float e = Live::loud (l.in); time += l.dt * (e > 0.02f ? 1.0f : 0.0f); hold = follow (hold, e, l.dt, 0.02f, 0.4f); if (time > 3.2f) time -= 3.2f; const float speed = 1.55f; scene[base_].x = put (B); scene[cup].x = put (B) * turnZ (0.05f * hold * std::sin (time * 23)); const V3 warm = amber(); const float ds = length (S + V3 { 0, 0, 0.0f } - B), dp = length (P + V3 { 0, 0, -0.1f } - B); float hitS = 0, hitP = 0;
            for (int k = 0; k < waves_; ++k) { const float r = std::fmod (time * speed + (float) k * 3.2f * speed / waves_, 3.2f * speed) + 0.10f; auto& b = scene[ring[k]]; b.shape.clear(); const float g = hold * std::exp (-0.40f * r); b.shown = g > 0.01f; hitS = std::max (hitS, std::exp (-30 * (r - ds) * (r - ds))); hitP = std::max (hitP, std::exp (-30 * (r - dp) * (r - dp))); if (! b.shown) continue; Maker (b.shape).sheet (110, 1, [&] (float u, float v, Vtx& q) { const float w = 2 * pi * u, rr = r + 0.014f * (2 * v - 1); V3 p { B.x + rr * std::cos (w), 0.004f, B.z + rr * std::sin (w) }; p.x = std::max (-3.74f, std::min (3.74f, p.x)); p.z = std::max (-1.99f, std::min (1.69f, p.z)); q.p = p; q.n = { 0, 1, 0 }; }, true); b.glow = warm * (0.25f + 1.5f * g) * std::min (1.0f, 6 * g); }
            scene[ear[2]].glow = warm * (0.05f + 3.0f * hitS * hold); scene[ear[0]].glow = scene[ear[1]].glow = warm * (0.05f + 2.4f * hitP * hold); { auto& b = scene[tape]; b.shape.clear(); const V3 p0 = S + V3 { 0, 0.0015f, 0.42f }, p1 = P + V3 { 0, 0.0015f, -0.34f }, d = unit (p1 - p0), n = cross (d, { 0, 1, 0 }); Maker (b.shape).sheet (1, 1, [&] (float u, float v, Vtx& q) { q.p = p0 + (p1 - p0) * u + n * (0.050f * (2 * v - 1)) + V3 { 0, 0.004f, 0 }; q.n = { 0, 1, 0 }; }); } { auto& b = scene[near_]; b.shape.clear(); const V3 p0 = S + V3 { 0, 0.004f, 0.42f }, p1 = P + V3 { 0, 0.004f, -0.34f }; const float t = clamp01 ((std::fmod (time * speed, 3.2f * speed) + 0.1f - ds) / std::max (0.1f, dp - ds)); Maker (b.shape).ball (p0 + (p1 - p0) * t + V3 { 0, 0.02f, 0 }, 0.026f, 16); b.glow = warm * (3 * hold); b.shown = hold > 0.01f; }
            scene.lamps[0].at = B + V3 { 0, 0.35f, 0.2f }; scene.lamps[0].bright = 0.4f * hold; say ({ X, Z, gap, half, a, hold > 0.004f ? time : 0, hold });
        }
    private:
        static constexpr int waves_ = 6; int legs[2], bar, mic[3], grille[3], ear[3], base_, cup, tape, ring[waves_], near_; float time = 0.8f, hold = 0;
    };

    /** Binaural. A listener carved in stone in a ring of loudspeakers; from each of them a thread to both ears. */
    class Listener : public Figure
    {
    public:
        enum Part { none, room_, sub, high_ };
        Listener()
        {
            says = "Loudspeakers all round and above, and a thread from each to both ears: the whole room, in a pair of headphones"; scene.view = front (0.34f, 0.27f, 1.46f, { 0, 1.02f, 0 }, 9.5f); scene.pool = 5; handles = { { room_, "room", "Room" }, { high_, "roomDecay", "Room decay" }, { sub, "lfe", "LFE in the ears" } };
            { Stuff s = of::stone ({ 0.34f, 0.335f, 0.32f }); s.depth = 0.12f; s.rough = 0.42f; auto m = scene.still (s); m.egg ({ 0, 1.16f, 0.0f }, { 0.215f, 0.295f, 0.265f }, 72); m.egg ({ 0, 1.03f, 0.075f }, { 0.150f, 0.185f, 0.190f }, 56); m.taper ({ 0, 1.10f, 0.262f }, { 0, 1.215f, 0.245f }, 0.034f, 0.012f, 18); m.turned ({ { 0, 0.50f }, { 0.34f, 0.50f }, { 0.36f, 0.56f }, { 0.24f, 0.66f }, { 0.135f, 0.74f }, { 0.118f, 0.86f }, { 0.13f, 0.97f }, { 0, 1.0f } }, 60, 0.04f); for (float q : { -1.0f, 1.0f }) { const Xf f = put ({ q * 0.212f, 1.125f, -0.015f }) * turnY (q * 0.30f); m.sheet (40, 12, [=] (float u, float v, Vtx& w) { const float a = 2 * pi * u, b = 2 * pi * v; const V3 o { 0, std::cos (a), std::sin (a) }; w.p = f.point (V3 { 0, 0.072f * std::cos (a), 0.042f * std::sin (a) } + o * (0.015f * std::cos (b)) + V3 { 0.015f * std::sin (b), 0, 0 }); w.n = f.dir (unit (o * std::cos (b) + V3 { std::sin (b), 0, 0 })); }, true); m.x = {}; } }
            { auto m = scene.still (of::ink()); m.turned ({ { 0, 0 }, { 0.42f, 0 }, { 0.42f, 0.10f }, { 0.20f, 0.16f }, { 0.13f, 0.30f }, { 0.13f, 0.42f }, { 0.30f, 0.48f }, { 0, 0.50f } }, 60, 0.02f); }
            { auto m = scene.still (of::brushed (0.22f), room_); m.bent (160, 12, [] (float t) { const float a = 2 * pi * t; return V3 { rx * std::sin (a), 0.80f, rz * std::cos (a) }; }, [] (float) { return 0.020f; }, false); for (int k = 0; k < 8; ++k) { const float a = ((float) k + 0.5f) * pi / 4; m.rod ({ rx * std::sin (a), 0.0f, rz * std::cos (a) }, { rx * std::sin (a), 1.98f, rz * std::cos (a) }, 0.014f, 12, 0.003f); } } { auto m = scene.still (of::brushed (0.22f), high_); m.bent (160, 12, [] (float t) { const float a = 2 * pi * t; return V3 { rx * std::sin (a), 1.98f, rz * std::cos (a) }; }, [] (float) { return 0.018f; }, false); }
            for (int k = 0; k < n_; ++k)
            {
                const bool up = k >= 8; const float a = up ? ((float) (k - 8) + 0.5f) * 0.5f * pi : (float) k * pi / 4; const V3 p { rx * std::sin (a), up ? 1.98f : 1.02f, rz * std::cos (a) }; const V3 d = unit (V3 { 0, 1.12f, 0 } - p); const Xf f = Maker::along (p, d); pos[k] = p + d * 0.13f; { auto m = scene.still (of::walnut(), up ? high_ : room_); const float yaw_ = std::atan2 (d.x, d.z), pit = std::asin (d.y); m.x = put (p) * turnY (yaw_) * turnX (-pit); m.block ({}, { 0.115f, 0.165f, 0.105f }, 0.018f); } { auto m = scene.still (of::ebonite(), up ? high_ : room_); m.x = f; m.turned ({ { 0.012f, 0.090f }, { 0.055f, 0.100f }, { 0.080f, 0.112f }, { 0.094f, 0.112f }, { 0.094f, 0.100f } }, 40, 0.004f); } cone[k] = light_(); { auto m = scene.make (cone[k]); m.x = f; m.disc (0.026f, 0.108f, 0.118f, 24, 0.004f); } for (int s = 0; s < 2; ++s) thread_[k][s] = light_();
            }
            { auto m = scene.still (of::walnut(), sub); m.block ({ 1.32f, 0.24f, 0.42f }, { 0.26f, 0.24f, 0.22f }, 0.03f); } { auto m = scene.still (of::ebonite(), sub); m.at (Maker::along ({ 1.32f, 0.25f, 0.635f }, { 0, 0, 1 })); m.turned ({ { 0, -0.03f }, { 0.06f, -0.02f }, { 0.15f, 0.005f }, { 0.185f, 0.012f }, { 0.185f, -0.01f } }, 56, 0.006f); } scene.lamps = { { { -0.5f, 1.2f, 0.2f }, amber(), 0.7f, 0 }, { { 0.5f, 1.2f, 0.2f }, hue (0x7dc8ff), 0.7f, 0 } };
        }
        void move (const Live& l) override
        {
            left = follow (left, Live::loud (l.inL), l.dt, 0.012f, 0.12f); right = follow (right, Live::loud (l.inR), l.dt, 0.012f, 0.12f); time = std::fmod (time + l.dt * (left + right > 0.01f ? 1.0f : 0.0f), 100.0f); const V3 cl = amber(), cr = hue (0x7dc8ff);
            for (int k = 0; k < n_; ++k) { const float side = clamp01 (0.5f + 0.5f * pos[k].x / rx), v = mix (left, right, side) * (k < 8 ? 1.0f : 0.7f); const V3 c = mix (cl, cr, side); scene[cone[k]].glow = c * (0.10f + 2.4f * v); for (int s = 0; s < 2; ++s) { auto& b = scene[thread_[k][s]]; const V3 e { s ? 0.235f : -0.235f, 1.125f, 0.0f }; const float near_ = (s ? 1.0f : -1.0f) * pos[k].x / rx, g = v * (0.55f + 0.45f * near_); b.shape.clear(); b.shown = g > 0.02f; if (! b.shown) continue; const V3 p = pos[k], d = unit (e - p); V3 n = cross (d, { 0, 1, 0 }); n = unit (n); Maker (b.shape).bent (40, 5, [&] (float t) { const V3 round_ = V3 { (s ? 1.0f : -1.0f) * 0.33f, 1.13f, p.z > 0 ? 0.12f : -0.12f }; const float w = std::max (0.0f, -near_); const V3 q = mix (mix (p, round_, t), mix (round_, e, t), t), s_ = mix (p, e, t); return mix (s_, q, w) + n * (0.020f * v * std::sin (pi * t) * std::sin (t * 34 - time * 17)); }, [] (float) { return 0.0048f; }, false); b.glow = c * (0.10f + 1.2f * g); } }
            scene.lamps[0].bright = 0.45f * left; scene.lamps[1].bright = 0.45f * right; say ({ left, right, time });
        }
    private:
        static constexpr float rx = 2.15f, rz = 1.25f; static constexpr int n_ = 12; V3 pos[n_]; int cone[n_], thread_[n_][2]; float left = 0, right = 0, time = 0;
    };
}
