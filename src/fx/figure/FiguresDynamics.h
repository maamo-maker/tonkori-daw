#pragma once

#include "Figure.h"

/*  The machines of the plug-ins that hold a sound's loudness. */

namespace tonkori::fx::figure
{
    /** Compressor. A centrifugal governor, as it kept steam engines at one speed: the louder the sound the faster it turns, and
        what is over the threshold throws the weights out; they lift the sleeve, and the lever closes the valve. */
    class Governor : public Figure
    {
    public:
        enum Part { none, nut, fulcrum, dashpot, weights, valve };
        Governor()
        {
            says = "The louder it is, the faster it turns: the weights fly out, and the lever closes the valve"; scene.view = front (0.22f, 0.15f, 1.33f, { 0.05f, 1.12f, 0 }); scene.pool = 5.2f;
            handles = { { nut, "thr", "Threshold" }, { fulcrum, "ratio", "Ratio" }, { dashpot, "att", "Attack" }, { weights, "knee", "Knee" }, { valve, "mix", "Mix" } };
            // ---- what it stands on
            { auto m = scene.still (of::green()); m.block ({ 0, 0.07f, 0 }, { 3.45f, 0.07f, 0.66f }, 0.03f); m.block ({ 0, 0.17f, 0 }, { 3.30f, 0.035f, 0.54f }, 0.02f); }
            { auto m = scene.still (of::steel()); for (float x : { -3.15f, -1.55f, 0.9f, 3.15f }) for (float z : { -0.42f, 0.42f }) screw (m, { x, 0.205f, z }, { 0, 1, 0 }, 0.055f); }
            // ---- the wheel's bearings
            { auto m = scene.still (of::green()); for (float z : { -0.34f, 0.30f }) { m.to (wx, 0, z); m.plate ({ { -0.42f, 0.20f }, { 0.42f, 0.20f }, { 0.15f, 0.90f }, { 0.13f, wy + 0.13f }, { -0.13f, wy + 0.13f }, { -0.15f, 0.90f } }, -0.045f, 0.045f, 0.02f); } }
            { auto m = scene.still (of::brass()); for (float z : { -0.34f, 0.30f }) { m.at (Maker::along ({ wx, wy, z - 0.07f }, { 0, 0, 1 })); m.disc (0.105f, 0, 0.14f, 48, 0.015f); } }
            wheel = scene.add (of::green(), none, true); { auto m = scene.make (wheel); m.at (Maker::along ({ 0, 0, -0.10f }, { 0, 0, 1 })); m.ringed (0.71f, 0.86f, 0, 0.20f, 120, 0.02f); m.ringed (0.05f, 0.16f, -0.03f, 0.23f, 48, 0.015f); m.x = {}; for (int k = 0; k < 6; ++k) { const float a = (float) k * pi / 3; m.taper ({ 0.13f * std::cos (a), 0.13f * std::sin (a), 0 }, { 0.75f * std::cos (a), 0.75f * std::sin (a), 0 }, 0.060f, 0.042f, 20); } }
            rim = scene.add (of::steel (0.16f), none, true); { auto m = scene.make (rim); m.at (Maker::along ({ 0, 0, -0.085f }, { 0, 0, 1 })); m.ringed (0.845f, 0.875f, 0, 0.17f, 140, 0.008f); m.at (Maker::along ({ 0, 0, -0.42f }, { 0, 0, 1 })); m.disc (0.05f, 0, 0.93f, 36, 0.01f); m.at (Maker::along ({ 0, 0, 0.36f }, { 0, 0, 1 })); m.ringed (0.03f, 0.20f, 0, 0.13f, 64, 0.012f); }
            // ---- the governor
            { auto m = scene.still (of::green()); m.to (gx, 0, 0); m.turned ({ { 0, 0.20f }, { 0.36f, 0.20f }, { 0.36f, 0.27f }, { 0.22f, 0.33f }, { 0.17f, 0.42f }, { 0.17f, 0.50f }, { 0, 0.50f } }, 72, 0.02f); }
            { auto m = scene.still (of::brass (0.16f)); m.to (gx, 0, 0); m.ringed (0.05f, 0.13f, 0.50f, 0.565f, 60, 0.012f); }
            pulley = scene.add (of::steel(), none, true); { auto m = scene.make (pulley); m.at (Maker::along ({ 0, 0, 0.36f }, { 0, 0, 1 })); m.turned ({ { 0, 0 }, { 0.115f, 0 }, { 0.10f, 0.03f }, { 0.10f, 0.10f }, { 0.115f, 0.13f }, { 0, 0.13f } }, 56, 0.006f); m.at (Maker::along ({ 0, 0, 0.0f }, { 0, 0, 1 })); m.disc (0.028f, 0.0f, 0.40f, 24, 0.004f); }
            belt = scene.add (of::leather ({ 0.10f, 0.042f, 0.018f }), none, false); { auto m = scene.make (belt); const float r0 = 0.205f, r1 = 0.107f, dx = gx - wx, dy = py - wy, d = std::hypot (dx, dy), al = std::atan2 (dy, dx), be = std::acos ((r0 - r1) / d); 
                std::vector<V3> path; const int n = 28; for (int i = 0; i <= n; ++i) { const float a = al + be + (2 * pi - 2 * be) * (float) i / (float) n; path.push_back ({ wx + r0 * std::cos (a), wy + r0 * std::sin (a), 0 }); } for (int i = 0; i <= n; ++i) { const float a = al - be + 2 * be * (float) i / (float) n; path.push_back ({ gx + r1 * std::cos (a), py + r1 * std::sin (a), 0 }); } path.push_back (path.front());
                const int k = (int) path.size() - 1; m.sheet (k, 1, [&] (float u, float v, Vtx& q) { const int i = std::min (k, (int) std::lround (u * (float) k)); const V3 p = path[(size_t) i], a = path[(size_t) ((i + k - 1) % k)], b = path[(size_t) ((i + 1) % k)]; const V3 dd = unit (b - a); q.n = { dd.y, -dd.x, 0 }; q.p = p + q.n * 0.012f; q.p.z = 0.385f + 0.08f * v; }); m.sheet (k, 1, [&] (float u, float v, Vtx& q) { const int i = std::min (k, (int) std::lround (u * (float) k)); const V3 p = path[(size_t) i], a = path[(size_t) ((i + k - 1) % k)], b = path[(size_t) ((i + 1) % k)]; const V3 dd = unit (b - a); q.n = { 0, 0, 1 }; q.p = p + V3 { dd.y, -dd.x, 0 } * (0.012f * v); q.p.z = 0.465f; }); }
            spindle = scene.add (of::steel (0.14f), none, true); { auto m = scene.make (spindle); m.disc (0.045f, 0.50f, 2.30f, 36, 0.01f); m.turned ({ { 0, 2.30f }, { 0.05f, 2.30f }, { 0.062f, 2.345f }, { 0.035f, 2.39f }, { 0, 2.40f } }, 36, 0.006f); m.block ({ 0, top, 0 }, { 0.115f, 0.05f, 0.052f }, 0.014f); }
            for (int k = 0; k < 2; ++k)
            {
                ball[k] = scene.add (of::polished (of::brass()), weights, true); { auto m = scene.make (ball[k]); m.ball ({}, 0.190f, 64); m.at (Maker::along ({ 0, 0, -0.10f }, { 0, 0, 1 })); }
                upper[k] = scene.add (of::steel (0.18f), weights, true); { auto m = scene.make (upper[k]); m.turned ({ { 0, 0 }, { 0.024f, 0 }, { 0.030f, 0.5f }, { 0.024f, 1 }, { 0, 1 } }, 20, 0.004f); }
                lower[k] = scene.add (of::steel (0.18f), none, true); { auto m = scene.make (lower[k]); m.turned ({ { 0, 0 }, { 0.018f, 0 }, { 0.022f, 0.5f }, { 0.018f, 1 }, { 0, 1 } }, 20, 0.004f); }
            }
            sleeve = scene.add (of::brass (0.16f), none, true); { auto m = scene.make (sleeve); m.turned ({ { 0.046f, -0.13f }, { 0.15f, -0.13f }, { 0.15f, -0.075f }, { 0.085f, -0.065f }, { 0.085f, 0.0f }, { 0.15f, 0.01f }, { 0.15f, 0.06f }, { 0.075f, 0.085f }, { 0.075f, 0.13f }, { 0.046f, 0.13f } }, 64, 0.008f); m.block ({ 0, 0.09f, 0 }, { 0.10f, 0.035f, 0.04f }, 0.01f); }
            coil = scene.add (of::steel (0.20f), nut, true);
            nutB = scene.add (of::brass (0.18f), nut, true); { auto m = scene.make (nutB); m.cut ([] (float a) { return 0.135f + 0.008f * std::cos (a * 26); }, 0.046f, -0.045f, 0.045f, 260, 0.008f); m.turned ({ { 0.046f, -0.075f }, { 0.085f, -0.075f }, { 0.085f, 0.075f }, { 0.046f, 0.075f } }, 48, 0.008f); }
            // ---- the lever, and what it turns on
            post = scene.add (of::green(), fulcrum, true); { auto m = scene.make (post); m.block ({ 0, 0.25f, 0 }, { 0.17f, 0.045f, 0.15f }, 0.015f); for (float z : { -0.085f, 0.085f }) { m.plate ({ { -0.11f, 0.29f }, { 0.11f, 0.29f }, { 0.055f, fy + 0.07f }, { -0.055f, fy + 0.07f } }, z - 0.022f, z + 0.022f, 0.010f); } }
            pin = scene.add (of::brass(), fulcrum, true); { auto m = scene.make (pin); m.at (Maker::along ({ 0, fy, -0.13f }, { 0, 0, 1 })); m.disc (0.036f, 0, 0.26f, 30, 0.008f); }
            lever = scene.add (of::brushed (0.24f), fulcrum, true); { auto m = scene.make (lever); m.block ({ 0.5f, 0, 0 }, { 0.5f, 0.032f, 0.022f }, 0.010f); }
            fork = scene.add (of::steel(), none, true); { auto m = scene.make (fork); m.at (Maker::along ({ 0, -0.022f, 0 }, { 0, 1, 0 })); m.ringed (0.098f, 0.140f, 0, 0.044f, 50, 0.008f); }
            // ---- the dashpot that slows it
            { auto m = scene.still (of::brass (0.20f), dashpot); m.to (dx, 0, -0.02f); m.turned ({ { 0, 0.20f }, { 0.20f, 0.20f }, { 0.20f, 0.25f }, { 0.155f, 0.26f }, { 0.155f, 0.66f }, { 0.172f, 0.665f }, { 0.172f, 0.71f }, { 0.036f, 0.71f } }, 64, 0.010f); }
            piston = scene.add (of::steel (0.12f), dashpot, true); { auto m = scene.make (piston); m.turned ({ { 0, 0 }, { 0.026f, 0 }, { 0.026f, 1 }, { 0, 1 } }, 24, 0); }
            // ---- the valve in its pipe
            { auto m = scene.still (of::brass (0.20f), valve); for (float x : { p0, p1 }) { m.at (Maker::along ({ x - 0.035f, vy, 0 }, { 1, 0, 0 })); m.ringed (pr - 0.02f, pr + 0.095f, 0, 0.07f, 84, 0.012f); } m.at (Maker::along ({ vx, vy, pr - 0.02f }, { 0, 0, 1 })); m.disc (0.075f, 0, 0.13f, 40, 0.012f); m.at (Maker::along ({ vx, vy, -pr - 0.10f }, { 0, 0, 1 })); m.disc (0.075f, 0, 0.12f, 40, 0.012f); }
            { auto m = scene.still (of::steel(), valve); for (float x : { p0 - 0.035f, p1 + 0.035f }) for (int k = 0; k < 8; ++k) { const float a = ((float) k + 0.5f) * pi / 4; const float s = x < vx ? -1.0f : 1.0f; screw (m, { x, vy + (pr + 0.052f) * std::sin (a), (pr + 0.052f) * std::cos (a) }, { s, 0, 0 }, 0.026f); } }
            { auto m = scene.still (of::green()); for (float x : { p0, p1 }) m.block ({ x, 0.24f, 0 }, { 0.05f, 0.10f, 0.22f }, 0.015f); }
            disc = scene.add (of::copper (0.18f), valve, true); { auto m = scene.make (disc); m.at (Maker::along ({ -0.014f, 0, 0 }, { 1, 0, 0 })); m.disc (pr - 0.03f, 0, 0.028f, 84, 0.008f); m.at (Maker::along ({ 0, 0, -pr }, { 0, 0, 1 })); m.disc (0.026f, 0, 2 * pr + 0.24f, 24, 0.005f); }
            crank = scene.add (of::steel(), valve, true); { auto m = scene.make (crank); m.at (Maker::along ({ 0, 0, pr + 0.15f }, { 0, 0, 1 })); m.disc (0.055f, 0, 0.05f, 36, 0.01f); m.x = {}; m.block ({ -0.11f, 0, pr + 0.175f }, { 0.13f, 0.026f, 0.014f }, 0.008f); m.at (Maker::along ({ -0.21f, 0, pr + 0.14f }, { 0, 0, 1 })); m.disc (0.034f, 0, 0.08f, 30, 0.008f); }
            link = scene.add (of::steel (0.16f), none, true); { auto m = scene.make (link); m.turned ({ { 0, 0 }, { 0.017f, 0 }, { 0.017f, 1 }, { 0, 1 } }, 20, 0); }
            // ---- what flows in it
            for (int side = 0; side < 2; ++side) for (int k = 0; k < 9; ++k) { const float a = (float) k * 2 * pi / 8, r = k == 8 ? 0.0f : 0.62f * pr; const int b = scene.add (of::matt ({ 0.02f, 0.02f, 0.02f }), none, true); scene[b].casts = false; stream[side].push_back (b); auto m = scene.make (b); const float x0 = side ? vx + 0.02f : p0 + 0.02f, x1 = side ? p1 - 0.02f : vx - 0.02f; m.rod ({ x0, vy + r * std::sin (a), r * std::cos (a) }, { x1, vy + r * std::sin (a), r * std::cos (a) }, 0.0085f, 10, 0.002f); }
            { auto m = scene.still (of::glass(), none); m.at (Maker::along ({ p0 + 0.03f, vy, 0 }, { 1, 0, 0 })); m.turned ({ { pr, 0 }, { pr, p1 - p0 - 0.06f } }, 84, 0); }
            scene.lamps = { { { 0.5f * (p0 + vx), vy, 0.1f }, hue (0xffb35c), 0.55f, 0 }, { { 0.5f * (vx + p1), vy, 0.1f }, hue (0xffb35c), 0.55f, 0 } };
        }
        void move (const Live& l) override
        {
            const float in = Live::loud (l.in), hold = -l.turn; speed = follow (speed, in, l.dt, 0.10f, 0.35f); fly = follow (fly, clamp01 (hold / 18.0f), l.dt, 0.02f, 0.03f); spin += l.dt * speed * 17.0f; if (spin > 200 * pi) spin -= 200 * pi;
            const float thr = l.at ("thr"), ratio = l.at ("ratio"); const float th = 0.42f + 0.72f * std::pow (fly, 0.75f), L = 0.60f; const V3 c { gx, 0, 0 }; const Xf s = put (c) * turnY (-spin); scene[spindle].x = s;
            const float ys = top - 0.06f - 2 * L * std::cos (th); 
            for (int k = 0; k < 2; ++k) { const float q = k ? -1.0f : 1.0f; const V3 hinge { q * 0.10f, top, 0 }, at { q * (0.10f + L * std::sin (th)), top - L * std::cos (th), 0 }, low { q * 0.09f, ys + 0.09f, 0 }; scene[upper[k]].x = s * reachTo (hinge, at); scene[lower[k]].x = s * reachTo (at, low); const V3 out = unit (at - hinge); scene[ball[k]].x = s * put (at + out * 0.13f); }
            scene[sleeve].x = put ({ gx, ys, 0 }) * turnY (-spin); const float ny = ys + 0.25f + 0.22f + 0.24f * (thr); const float nutY = std::min (top - 0.14f, 0.98f + 0.36f * thr + 0.36f); scene[nutB].x = put ({ gx, nutY, 0 }) * turnY (-spin); (void) ny;
            { auto& b = scene[coil]; b.shape.clear(); Maker (b.shape).spring ({ 0, ys + 0.135f, 0 }, { 0, nutY - 0.075f, 0 }, 0.085f, 0.0125f, 6.5f, 18, 8); b.x = s; }
            scene[wheel].x = put ({ wx, wy, 0 }) * turnZ (-spin * 0.52f); scene[rim].x = scene[wheel].x; scene[pulley].x = put ({ gx, py, 0 }) * turnZ (-spin);
            // the lever turns on its fulcrum; a fulcrum nearer the sleeve (a higher ratio) turns it further
            const float fx = gx + 1.18f - 0.55f * ratio; scene[post].x = put ({ fx, 0, 0 }); scene[pin].x = put ({ fx, 0, 0 }); const float slope = std::atan2 (fy - (ys - 0.03f), fx - gx); const V3 a { gx + 0.11f, 0, 0 }; const float ly = fy - std::tan (slope) * (fx - a.x), ex = vx - 0.21f; const V3 e { ex, fy + std::tan (slope) * (ex - fx), 0 };
            scene[lever].x = [&] { Xf x; const V3 from { a.x, ly, 0 }; const V3 d = e - from; x.cx = d; x.cy = unit (cross ({ 0, 0, 1 }, d)); x.cz = { 0, 0, 1 }; x.t = from; return x; }(); scene[fork].x = put ({ gx, ys - 0.032f, 0 }) * turnZ (slope * 0.6f);
            const float shut = clamp01 (hold / 20.0f), an = 0.10f + 1.36f * std::pow (shut, 0.8f); angle = follow (angle, an, l.dt, 0.02f, 0.03f); const Xf vt = put ({ vx, vy, 0 }) * turnZ (angle); scene[disc].x = put ({ vx, vy, 0 }) * turnZ (angle + 0.5f * pi - 0.0f) * turnZ (-0.5f * pi) ; scene[disc].x = put ({ vx, vy, 0 }) * turnZ (angle - 0.5f * pi); scene[crank].x = put ({ vx, vy, 0 }) * turnZ (-0.25f - 0.0f + 0.5f * (angle)); (void) vt;
            const V3 cr = scene[crank].x.point ({ -0.21f, 0, pr + 0.185f }); scene[link].x = reachTo (cr, { e.x, e.y, 0.03f }); const float yd = fy + std::tan (slope) * (dx - fx); scene[piston].x = reachTo ({ dx, 0.42f, -0.02f }, { dx, yd, -0.02f });
            const V3 amber = hue (0xffb35c); const float before = std::pow (in, 1.6f), after = std::pow (Live::loud (l.out), 1.6f); glowIn = follow (glowIn, before, l.dt, 0.01f, 0.12f); glowOut = follow (glowOut, after, l.dt, 0.01f, 0.12f); for (int b : stream[0]) scene[b].glow = amber * (2.4f * glowIn); for (int b : stream[1]) scene[b].glow = amber * (2.4f * glowOut); scene.lamps[0].bright = 1.5f * glowIn; scene.lamps[1].bright = 1.5f * glowOut;
            say ({ spin, fly, thr, ratio, angle, glowIn, glowOut });
        }

    private:
        static constexpr float wx = -2.35f, wy = 1.17f, gx = -0.62f, py = 0.40f, top = 2.02f, fy = 1.13f, dx = 0.92f, vx = 2.12f, vy = 0.70f, pr = 0.355f, p0 = 1.18f, p1 = 3.12f;
        int wheel, rim, pulley, belt, spindle, ball[2], upper[2], lower[2], sleeve, coil, nutB, post, pin, lever, fork, piston, disc, crank, link; std::vector<int> stream[2];
        float spin = 0.6f, speed = 0, fly = 0, angle = 0.1f, glowIn = 0, glowOut = 0;
    };
}
