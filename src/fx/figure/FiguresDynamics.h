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
            handles = { { nut, "thr", "Threshold" }, { fulcrum, "ratio", "Ratio" }, { dashpot, "attack", "Attack" }, { weights, "knee", "Knee" }, { valve, "mix", "Mix" } };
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
        static constexpr float wx = -2.35f, wy = 1.17f, gx = -0.62f, py = 0.40f, top = 2.02f, fy = 1.13f, dx = 0.92f, vx = 2.00f, vy = 0.70f, pr = 0.355f, p0 = 1.18f, p1 = 3.12f;
        int wheel, rim, pulley, belt, spindle, ball[2], upper[2], lower[2], sleeve, coil, nutB, post, pin, lever, fork, piston, disc, crank, link; std::vector<int> stream[2];
        float spin = 0.6f, speed = 0, fly = 0, angle = 0.1f, glowIn = 0, glowOut = 0;
    };

    /** Dynamics. The guide vanes of a water turbine: a ring of blades that all turn at once, and let through as much as they
        should. The gate shuts them, the compressors lean them in; the runner turns with what gets by. */
    class Wicket : public Figure
    {
    public:
        enum Part { none, vanes, ring, runner, servo, inlet };
        Wicket()
        {
            says = "Twenty guide vanes turn together and let through what the gain allows; the runner turns with the rest"; scene.view = front (0.16f, 0.70f, 1.52f, { -0.15f, 0.36f, 0.22f }); scene.pool = 5.6f;
            handles = { { vanes, "c1.thr", "Compressor 1 threshold" }, { ring, "g.thr", "Gate threshold" }, { runner, "l.thr", "Limiter threshold" }, { servo, "att", "Attack" }, { inlet, "c1.ratio", "Compressor 1 ratio" } };
            // the snail: it narrows as it goes round
            { auto m = scene.still (of::ink(), inlet); auto wide = [] (float t) { return 0.46f - 0.34f * std::max (0.0f, (t - 0.28f) / 0.72f); }; auto line = [=] (float t) { const float q = 0.28f; if (t < q) return V3 { -3.75f + (3.75f) * (t / q), 0.42f, 1.52f }; const float a = 0.5f * pi - (t - q) / (1 - q) * 1.86f * pi, r = 1.06f + wide (t); return V3 { r * std::cos (a), 0.42f, r * std::sin (a) }; }; m.bent (150, 44, line, wide); }
            { auto m = scene.still (of::brass (0.2f), inlet); for (float x : { -3.70f, -2.55f }) { m.at (Maker::along ({ x, 0.42f, 1.52f }, { 1, 0, 0 })); m.ringed (0.44f, 0.56f, 0, 0.08f, 72, 0.012f); } }
            { auto m = scene.still (of::steel()); for (float x : { -3.62f, -2.47f }) for (int k = 0; k < 10; ++k) { const float a = ((float) k + 0.5f) * pi / 5; screw (m, { x, 0.42f + 0.505f * std::sin (a), 1.52f + 0.505f * std::cos (a) }, { 1, 0, 0 }, 0.026f); } }
            { auto m = scene.still (of::brushed (0.24f)); m.ringed (0.60f, 1.22f, 0.12f, 0.20f, 120, 0.015f); m.ringed (1.10f, 1.24f, 0.60f, 0.68f, 120, 0.012f); }
            { auto m = scene.still (of::steel()); for (int k = 0; k < 20; ++k) { const float a = (float) k * pi / 10; screw (m, { 1.175f * std::cos (a), 0.68f, 1.175f * std::sin (a) }, { 0, 1, 0 }, 0.024f); } }
            for (int k = 0; k < 20; ++k) { const int b = vane[k] = scene.add (of::brass (0.26f), vanes, true); auto m = scene.make (b); std::vector<P2> o; for (int i = 0; i <= 14; ++i) { const float t = (float) i / 14; o.push_back ({ -0.20f + 0.40f * t, 0.052f * std::sqrt (t) * (1 - t) * 2.6f + 0.004f }); } for (int i = 13; i > 0; --i) { const float t = (float) i / 14; o.push_back ({ -0.20f + 0.40f * t, -0.052f * std::sqrt (t) * (1 - t) * 2.6f - 0.004f }); } m.at (Maker::along ({}, { 0, 1, 0 })); m.x = Xf::about ({}, { 1, 0, 0 }, -0.5f * pi); m.plate (o, 0.21f, 0.60f, 0.006f); m.x = {}; m.disc (0.030f, 0.60f, 0.79f, 20, 0.006f); }
            for (int k = 0; k < 20; ++k) { const int b = arm[k] = scene.add (of::steel (0.2f), ring, true); auto m = scene.make (b); m.block ({ 0.075f, 0.765f, 0 }, { 0.095f, 0.014f, 0.022f }, 0.006f); m.to (0.145f, 0.755f, 0); m.disc (0.020f, 0, 0.06f, 14, 0.004f); }
            hoop = scene.add (of::copper (0.2f), ring, true); { auto m = scene.make (hoop); m.ringed (0.735f, 0.805f, 0.79f, 0.835f, 110, 0.01f); m.block ({ 0.0f, 0.812f, -0.95f }, { 0.03f, 0.018f, 0.17f }, 0.008f); }
            wheel = scene.add (of::copper (0.30f), runner, true); { auto m = scene.make (wheel); m.turned ({ { 0, 0.20f }, { 0.52f, 0.20f }, { 0.52f, 0.235f }, { 0.20f, 0.30f }, { 0.13f, 0.62f }, { 0.12f, 0.74f }, { 0, 0.74f } }, 72, 0.02f); for (int k = 0; k < 13; ++k) { const float a = (float) k * 2 * pi / 13; m.sheet (6, 8, [=] (float u, float v, Vtx& q) { const float r = 0.135f + 0.385f * u, w = a + 1.05f * (1 - u) * (1 - u) + 0.25f * v, y = 0.235f + (0.34f - 0.12f * u) * v; q.p = { r * std::cos (w), y, r * std::sin (w) }; q.n = unit (V3 { -std::sin (w), 0.15f, std::cos (w) }); }); } } scene[wheel].thin = true;
            shaft = scene.add (of::steel (0.14f), none, true); { auto m = scene.make (shaft); m.disc (0.075f, 0.74f, 1.34f, 40, 0.012f); m.ringed (0.074f, 0.17f, 0.98f, 1.04f, 48, 0.012f); m.ringed (0.074f, 0.17f, 1.05f, 1.11f, 48, 0.012f); for (int k = 0; k < 6; ++k) { const float a = (float) k * pi / 3; screw (m, { 0.125f * std::cos (a), 1.11f, 0.125f * std::sin (a) }, { 0, 1, 0 }, 0.018f); } }
            // the servo that turns the ring
            { auto m = scene.still (of::brass (0.18f), servo); m.at (Maker::along ({ 1.75f, 0.80f, -1.12f }, { 1, 0, 0 })); m.turned ({ { 0, 0 }, { 0.17f, 0 }, { 0.17f, 0.06f }, { 0.135f, 0.07f }, { 0.135f, 0.86f }, { 0.17f, 0.87f }, { 0.17f, 0.93f }, { 0, 0.93f } }, 56, 0.01f); } { auto m = scene.still (of::ink()); m.block ({ 2.2f, 0.32f, -1.12f }, { 0.30f, 0.32f, 0.12f }, 0.03f); }
            rod = scene.add (of::steel (0.1f), servo, true); { auto m = scene.make (rod); m.disc (0.035f, 0, 1, 24, 0); }
            for (int k = 0; k < 20; ++k) { const int b = scene.add (of::matt ({ 0.01f, 0.01f, 0.01f }), none, true); scene[b].casts = false; jet.push_back (b); }
            scene.lamps = { { { 0, 0.45f, 0 }, hue (0x58c8ff), 0.75f, 0 } };
        }
        void move (const Live& l) override
        {
            const float open = follow (opened, clamp01 (1 + l.turn / 24.0f), l.dt, 0.03f, 0.03f); opened = open; const float o = Live::loud (l.out); speed = follow (speed, o, l.dt, 0.15f, 0.6f); spin = std::fmod (spin + l.dt * speed * 9.0f, 2 * pi * 13); flow = follow (flow, std::pow (Live::loud (l.in), 1.4f) * open, l.dt, 0.02f, 0.1f);
            const float lean = 0.10f + 1.12f * open, turn = -0.30f * (1 - open);
            for (int k = 0; k < 20; ++k) { const float a = (float) k * pi / 10; const Xf at = put ({ 0.92f * std::cos (a), 0, 0.92f * std::sin (a) }) * turnY (-a - 0.5f * pi - lean); scene[vane[k]].x = at; scene[arm[k]].x = put ({ 0.92f * std::cos (a), 0, 0.92f * std::sin (a) }) * turnY (-a + pi - (lean - 0.66f) * 0.9f);
                auto& b = scene[jet[(size_t) k]]; b.shape.clear(); const float g = 0.004f + 0.030f * open; Maker (b.shape).bent (14, 7, [&] (float t) { const float r = 1.05f - 0.44f * t, w = a + 0.14f + 0.62f * t * t; return V3 { r * std::cos (w), 0.40f, r * std::sin (w) }; }, [&] (float t) { return g * (1 - 0.6f * t); }); b.glow = hue (0x58c8ff) * (0.1f + 2.2f * flow); }
            scene[hoop].x = turnY (turn); scene[wheel].x = scene[shaft].x = turnY (spin); const V3 e { -1.10f * std::sin (-turn), 0.81f, -1.10f * std::cos (turn) }; scene[rod].x = reachTo ({ e.x, e.y, e.z }, { 2.1f, 0.80f, -1.12f }); scene.lamps[0].bright = 1.3f * flow;
            say ({ open, spin, flow });
        }
    private:
        int vane[20], arm[20], hoop, wheel, shaft, rod; std::vector<int> jet; float opened = 1, speed = 0, spin = 0, flow = 0;
    };

    /** Limiter. A dam: what comes may rise as it likes, and nothing passes above the crest. The gates open when it must be let down. */
    class Dam : public Figure
    {
    public:
        enum Part { none, crest, lake, gates, face };
        Dam()
        {
            says = "However high the water comes, nothing goes over the crest: the ceiling holds, the gates let the rest down"; scene.view = front (0.20f, 0.36f, 1.62f, { 0.0f, 0.98f, 0.0f }, 10.0f); scene.hasFloor = false; scene.pool = 8;
            handles = { { crest, "ceiling", "Ceiling" }, { lake, "gain", "Gain" }, { gates, "release", "Release" }, { face, "look", "Look-ahead" } };
            { auto m = scene.still (of::stone ({ 0.050f, 0.047f, 0.044f })); m.sheet (230, 140, [] (float u, float v, Vtx& q) { auto h = [] (float x, float z) { const float back = std::max (0.0f, -z - 1.3f), gorge = 1.42f + 0.18f * std::sin (z * 1.7f) - 0.10f * std::max (0.0f, z), a = std::abs (x - 0.42f * back * back) - gorge; const float wall = 2.15f * smooth (-0.35f, 0.75f, a) + 0.45f * smooth (0.6f, 2.8f, a); const float r = creature::cloud ({ x * 1.9f + 7, z * 1.9f, 2 }) - 0.5f, r2 = creature::cloud ({ x * 6.1f, z * 6.1f, 9 }) - 0.5f; return wall * (1 + 0.30f * r) + 0.26f * r * smooth (-0.4f, 0.4f, a) + 0.09f * r2 * smooth (-0.5f, 0.2f, a) - 0.04f; }; const float x = -7.0f + 14.0f * u, cut = clamp01 (v / 0.16f), z = v < 0.16f ? 2.5f : 2.5f - 7.9f * (v - 0.16f) / 0.84f, e = 0.02f; q.p = { x, h (x, z), z }; q.n = unit (V3 { h (x - e, z) - h (x + e, z), 2 * e, h (x, z - e) - h (x, z + e) }); if (v < 0.159f) { q.p.y = mix (-1.6f, q.p.y, cut); q.n = unit (V3 { 0.05f * std::sin (q.p.y * 23 + 2 * std::sin (x * 1.3f)), 0.16f * std::sin (q.p.y * 31 + 3 * std::sin (x * 0.9f)), 1 }); } }); }
            { auto s = of::stone ({ 0.30f, 0.295f, 0.28f }); s.depth = 0.22f; auto m = scene.still (s, face); const float R = 3.0f; for (int side = 0; side < 2; ++side) m.sheet (90, 24, [=] (float u, float v, Vtx& q) { const float a = (u - 0.5f) * 1.36f, y = 1.80f * v, lean = side ? 0.0f : 0.34f * (1 - v) * (1 - v), r = R + (side ? 0.10f : -0.10f) - lean * (side ? 0 : 1); (void) r; const float rr = R - (side ? -0.12f : 0.12f + lean) + 0.0f; q.p = { rr * std::sin (a), y, -3.45f + rr * std::cos (a) + (side ? -0.34f : 0.34f) * 0.0f }; q.p.z = -3.0f + (side ? R - 0.16f : R + 0.10f + lean) * std::cos (a) - 0.35f; q.p.x = (side ? R - 0.16f : R + 0.10f + lean) * std::sin (a); q.n = unit (V3 { std::sin (a), side ? 0.0f : 0.38f * (1 - v), std::cos (a) }) * (side ? -1.0f : 1.0f); }, side == 1); }
            { auto s = of::stone ({ 0.36f, 0.355f, 0.34f }); s.depth = 0.15f; auto m = scene.still (s, crest); const float R = 2.97f; auto arc = [&] (float r0, float r1, float y0, float y1, float a0, float a1, int n) { auto pt = [=] (float r, float a, float y) { return V3 { r * std::sin (a), y, -3.35f + r * std::cos (a) }; }; m.sheet (n, 1, [&] (float u, float v, Vtx& q) { const float a = a0 + (a1 - a0) * u; q.p = pt (r1, a, y0 + (y1 - y0) * v); q.n = { std::sin (a), 0, std::cos (a) }; }); m.sheet (n, 1, [&] (float u, float v, Vtx& q) { const float a = a0 + (a1 - a0) * u; q.p = pt (r1 + (r0 - r1) * v, a, y1); q.n = { 0, 1, 0 }; }); m.sheet (n, 1, [&] (float u, float v, Vtx& q) { const float a = a0 + (a1 - a0) * u; q.p = pt (r0, a, y1 + (y0 - y1) * v); q.n = { -std::sin (a), 0, -std::cos (a) }; }); for (int e = 0; e < 2; ++e) m.sheet (1, 1, [&] (float u, float v, Vtx& q) { const float a = e ? a1 : a0; q.p = pt (e ? r1 + (r0 - r1) * u : r0 + (r1 - r0) * u, a, y0 + (y1 - y0) * v); q.n = V3 { std::cos (a), 0, -std::sin (a) } * (e ? 1.0f : -1.0f); }); }; arc (R - 0.20f, R + 0.20f, 1.80f, 1.87f, -0.60f, 0.60f, 90); for (int k = 0; k <= 8; ++k) { const float a = -0.42f + 0.105f * (float) k; arc (R - 0.17f, R + 0.24f, 1.44f, 2.02f, a - 0.011f, a + 0.011f, 2); } arc (R - 0.10f, R + 0.12f, 2.02f, 2.06f, -0.44f, 0.44f, 60); }
            for (int k = 0; k < 8; ++k) { const int b = gate[k] = scene.add (of::enamel ({ 0.16f, 0.028f, 0.018f }), gates, true); auto m = scene.make (b); const float a = -0.3675f + 0.105f * (float) k; m.x = put ({ 3.165f * std::sin (a), 0, -3.35f + 3.165f * std::cos (a) }) * turnY (a); m.block ({ 0, 0, 0 }, { 0.118f, 0.13f, 0.016f }, 0.008f); for (float y : { -0.06f, 0.06f }) m.block ({ 0, y, 0.022f }, { 0.112f, 0.012f, 0.014f }, 0.005f); }
            for (int k = 0; k < 8; ++k) { auto s = of::matt ({ 0.30f, 0.36f, 0.39f }, 0.40f); s.coat = 0.5f; fall[k] = scene.add (s, gates, true); scene[fall[k]].casts = false; scene[fall[k]].thin = true; }
            { Stuff w = of::enamel ({ 0.006f, 0.040f, 0.050f }); w.rough = 0.10f; w.coat = 1; w.grain = Grain::none; water = scene.add (w, lake, true); river = scene.add (w, none, true); }
            { auto m = scene.still (of::steel()); (void) m; }
            scene.lamps = { { { 0, 0.5f, 0.3f }, hue (0x9fdcff), 0.9f, 0 } };
        }
        void move (const Live& l) override
        {
            const float in = clamp01 (1 + (l.in + 0.0f) / 40.0f), down = clamp01 (-l.turn / 12.0f); level = follow (level, in, l.dt, 0.06f, 0.5f); let = follow (let, down, l.dt, 0.02f, 0.12f); time = std::fmod (time + l.dt, 1000.0f);
            const float y = 0.45f + 1.32f * level; auto waves = [&] (Body& b, float y0, float x0, float x1, float z0, float z1, float tall, int nx, int nz) { b.shape.clear(); Maker (b.shape).sheet (nx, nz, [&] (float u, float v, Vtx& q) { const float x = x0 + (x1 - x0) * u, z = z0 + (z1 - z0) * v; auto h = [&] (float a, float c) { return tall * (std::sin (a * 5.1f + time * 1.7f + 2 * std::sin (c * 2.1f)) * 0.5f + std::sin (c * 9.0f - time * 2.3f + a * 2) * 0.35f + std::sin (a * 13 + c * 11 + time * 3.1f) * 0.18f); }; const float e = 0.01f; q.p = { x, y0 + h (x, z), z }; q.n = unit (V3 { h (x - e, z) - h (x + e, z), 2 * e, h (x, z - e) - h (x, z + e) }); }); };
            waves (scene[water], y, -1.95f, 4.6f, -0.62f, -4.6f, 0.010f + 0.012f * level, 90, 40); waves (scene[river], 0.10f + 0.05f * let, -1.55f, 1.55f, 2.49f, 0.2f, 0.010f + 0.022f * let, 54, 30);
            for (int k = 0; k < 8; ++k)
            {
                const float mid = std::abs ((float) k - 3.5f) / 3.5f, o = clamp01 (let * 2.2f - 1.2f * mid) , a = -0.3675f + 0.105f * (float) k; scene[gate[k]].x = put ({ 0, 1.615f + 0.17f * o, 0 }); auto& b = scene[fall[k]]; b.shape.clear(); b.shown = o > 0.01f; if (! b.shown) continue; const V3 from { 3.20f * std::sin (a), 1.53f, -3.35f + 3.20f * std::cos (a) }, out { std::sin (a), 0, std::cos (a) }, side { std::cos (a), 0, -std::sin (a) };
                Maker (b.shape).sheet (10, 26, [&] (float u, float v, Vtx& q) { const float t = v, w = (u - 0.5f) * (0.21f + 0.10f * t), r = 0.030f * std::sin (u * 31 + 9 * (float) k + t * 14 - time * 17) * (0.3f + t); const V3 p = from + out * (0.10f + 0.62f * t * (0.5f + 0.5f * o) + r) + V3 { 0, 0.02f * o - 1.42f * t * t * 1.0f, 0 }; q.p = p + side * w; q.n = unit (out + V3 { 0, 0.45f, 0 } + side * (0.7f * std::cos (u * 31 + 9 * (float) k + t * 14 - time * 17))); }); b.glow = V3 { 0.10f, 0.135f, 0.155f } * (0.3f + 0.7f * o);
            }
            scene.lamps[0].bright = 0.35f * let; say ({ level, let, l.in > -60 || let > 0.01f ? time : 0 });
        }
    private:
        int gate[8], fall[8], water, river; float level = 0, let = 0, time = 0;
    };

    /** Bridge Compressor. Four diodes in a square: the more current is sent through them, the more of the sound they lead away. */
    class DiodeBridge : public Figure
    {
    public:
        enum Part { none, diodes, coilA, coilB, lampP };
        DiodeBridge()
        {
            says = "Four diodes in a square: the current that lights them leads the sound away, softly at first"; scene.view = front (0.0f, 0.52f, 1.30f, { 0, 0.42f, 0.05f }); scene.pool = 4.8f; handles = { { diodes, "thr", "Threshold" }, { coilA, "ratio", "Ratio" }, { coilB, "makeup", "Make-up" }, { lampP, "color", "Color" } };
            { auto m = scene.still (of::walnut()); m.block ({ 0, 0.07f, 0 }, { 3.2f, 0.07f, 1.16f }, 0.035f); } { auto m = scene.still (of::ebonite()); m.block ({ 0, 0.165f, 0 }, { 3.02f, 0.03f, 1.00f }, 0.015f); }
            { auto m = scene.still (of::steel()); for (float x : { -2.86f, 2.86f }) for (float z : { -0.84f, 0.84f }) screw (m, { x, 0.195f, z }, { 0, 1, 0 }, 0.045f); }
            const V3 p[4] { { -1.12f, 0, 0 }, { 0, 0, -0.80f }, { 1.12f, 0, 0 }, { 0, 0, 0.80f } }; const float y = 0.50f;
            { auto m = scene.still (of::polished (of::brass())); for (auto& q : p) { m.to (q.x, 0, q.z); m.turned ({ { 0, 0.19f }, { 0.13f, 0.19f }, { 0.13f, 0.23f }, { 0.055f, 0.26f }, { 0.055f, 0.42f }, { 0.095f, 0.44f }, { 0.095f, 0.49f }, { 0.06f, 0.52f }, { 0.085f, 0.55f }, { 0.085f, 0.61f }, { 0.05f, 0.65f }, { 0, 0.66f } }, 48, 0.010f); } }
            { auto m = scene.still (of::brass (0.2f)); for (float x : { -2.35f, 2.35f }) for (float z : { -0.52f, 0.52f }) { m.to (x, 0, z * 0.0f + (z > 0 ? 0.78f : -0.78f)); m.turned ({ { 0, 0.19f }, { 0.09f, 0.19f }, { 0.09f, 0.22f }, { 0.04f, 0.24f }, { 0.04f, 0.36f }, { 0.075f, 0.38f }, { 0.075f, 0.44f }, { 0, 0.45f } }, 36, 0.008f); } }
            for (int k = 0; k < 4; ++k)
            {
                const V3 a = p[k] + V3 { 0, y, 0 }, b = p[(k + 1) % 4] + V3 { 0, y, 0 }, d = unit (b - a), mid = (a + b) * 0.5f; { auto m = scene.still (of::steel (0.16f), diodes); m.rod (a, mid - d * 0.17f, 0.014f, 14, 0.002f); m.rod (mid + d * 0.17f, b, 0.014f, 14, 0.002f); m.rod (mid - d * 0.21f, mid - d * 0.05f, 0.052f, 24, 0.01f); m.rod (mid + d * 0.05f, mid + d * 0.21f, 0.052f, 24, 0.01f); }
                const int c = scene.add (of::matt ({ 0.02f, 0.02f, 0.02f }), none, true); scene[c].casts = false; spark[k] = c; scene.make (c).ball (mid, 0.040f, 20); { auto m = scene.still (of::enamel ({ 0.02f, 0.02f, 0.02f }), diodes); const Xf f = Maker::along (mid + d * 0.15f, d); m.at (f); m.ringed (0.112f, 0.121f, 0, 0.055f, 48, 0.003f); }
                { auto m = scene.still (of::glass ({ 0.97f, 0.90f, 0.80f }, 0.92f), diodes); m.at (Maker::along (mid - d * 0.25f, d)); m.turned ({ { 0.02f, 0 }, { 0.07f, 0.015f }, { 0.108f, 0.06f }, { 0.112f, 0.12f }, { 0.112f, 0.38f }, { 0.108f, 0.44f }, { 0.07f, 0.485f }, { 0.02f, 0.50f } }, 48, 0.02f); }
            }
            for (int s = 0; s < 2; ++s)
            {
                const float x = s ? 2.05f : -2.05f; { auto m = scene.still (of::wire (s ? V3 { 0.70f, 0.24f, 0.12f } : V3 { 0.86f, 0.43f, 0.20f }), s ? coilB : coilA); const Xf keep = put ({ x, 0.50f, 0 }); m.sheet (150, 24, [&] (float u, float v, Vtx& q) { const float a = u * 2 * pi, b = v * 2 * pi; const V3 o { std::cos (a), 0, std::sin (a) }; q.p = keep.point (o * (0.34f + 0.155f * std::cos (b)) + V3 { 0, 0.20f * std::sin (b), 0 }); q.n = unit (o * std::cos (b) + V3 { 0, std::sin (b), 0 }); const float uu = q.u; q.u = q.v; q.v = uu * 2.3f; }, true); }
                { auto m = scene.still (of::ebonite()); m.to (x, 0, 0); m.disc (0.12f, 0.19f, 0.74f, 40, 0.02f); m.disc (0.20f, 0.70f, 0.745f, 48, 0.012f); } { auto m = scene.still (of::polished (of::brass())); screw (m, { x, 0.745f, 0 }, { 0, 1, 0 }, 0.06f); }
                auto m = scene.still (of::wire ({ 0.86f, 0.43f, 0.20f })); m.x = {}; const float q = s ? 1.0f : -1.0f; for (float z : { -1.0f, 1.0f }) m.wire ({ { x + q * 0.30f, 0.40f, z * 0.36f }, { x + q * 0.34f, 0.44f, z * 0.60f }, { q * 2.35f, 0.42f, z * 0.78f } }, 0.013f); m.wire ({ { x - q * 0.36f, 0.62f, 0.06f }, { x - q * 0.60f, 0.70f, 0.05f }, { q * 1.12f, 0.50f, 0 } }, 0.013f);
            }
            // the lamp in the middle: how much is sent through
            { auto m = scene.still (of::polished (of::brass()), lampP); m.turned ({ { 0, 0.19f }, { 0.16f, 0.19f }, { 0.16f, 0.24f }, { 0.10f, 0.27f }, { 0.10f, 0.36f }, { 0, 0.37f } }, 48, 0.01f); } glowB = scene.add (of::matt ({ 0.02f, 0.02f, 0.02f }), none, true); scene[glowB].casts = false; scene.make (glowB).spring ({ -0.045f, 0.52f, 0 }, { 0.045f, 0.52f, 0 }, 0.016f, 0.004f, 7, 12, 6); { auto m = scene.still (of::steel()); m.wire ({ { -0.03f, 0.36f, 0 }, { -0.05f, 0.46f, 0 }, { -0.045f, 0.52f, 0 } }, 0.005f); m.wire ({ { 0.03f, 0.36f, 0 }, { 0.05f, 0.46f, 0 }, { 0.045f, 0.52f, 0 } }, 0.005f); }
            { auto m = scene.still (of::glass(), lampP); m.turned ({ { 0.095f, 0.37f }, { 0.10f, 0.40f }, { 0.155f, 0.48f }, { 0.165f, 0.56f }, { 0.13f, 0.65f }, { 0.07f, 0.70f }, { 0.0f, 0.715f } }, 48, 0.03f); }
            scene.lamps = { { { 0, 0.52f, 0 }, amber(), 0.55f, 0 }, { { -0.56f, 0.5f, 0.4f }, hue (0xff7a4a), 0.4f, 0 }, { { 0.56f, 0.5f, -0.4f }, hue (0xff7a4a), 0.4f, 0 } };
        }
        void move (const Live& l) override
        {
            const float g = clamp01 (-l.turn / 14.0f); now = follow (now, g, l.dt, 0.015f, 0.05f); in = follow (in, std::pow (Live::loud (l.in), 2.0f), l.dt, 0.01f, 0.09f); for (int k = 0; k < 4; ++k) scene[spark[k]].glow = hue (0xff7a4a) * (0.05f + 3.6f * now + 0.5f * in * (k & 1 ? 1.0f : 0.7f)); scene[glowB].glow = amber() * (0.10f + 5.0f * now); scene.lamps[0].bright = 1.6f * now; scene.lamps[1].bright = scene.lamps[2].bright = 0.9f * now + 0.15f * in; say ({ now, in });
        }
    private:
        int spark[4], glowB; float now = 0, in = 0;
    };

    /** Valve Limiter. Two valves whose grids thin out what passes: the harder they are driven, the less they let by. */
    class Valves : public Figure
    {
    public:
        enum Part { none, iron_, first, second, small_, knob };
        Valves()
        {
            says = "The louder it is, the more the grids hold back: the light in the valves is what still gets through"; scene.view = front (0.17f, 0.16f, 1.33f, { 0.0f, 1.12f, 0 }); scene.pool = 5; handles = { { iron_, "output", "Output" }, { first, "input", "Input" }, { second, "thr", "Threshold" }, { small_, "color", "Color" }, { knob, "time", "Time constant" } };
            { auto m = scene.still (of::ink()); m.block ({ 0, 0.24f, 0 }, { 3.0f, 0.24f, 0.72f }, 0.045f); } { auto m = scene.still (of::brushed (0.26f)); m.block ({ 0, 0.487f, 0 }, { 2.93f, 0.012f, 0.65f }, 0.006f); } { auto m = scene.still (of::steel()); for (float x : { -2.78f, 2.78f }) for (float z : { -0.52f, 0.52f }) screw (m, { x, 0.50f, z }, { 0, 1, 0 }, 0.035f); }
            // the transformer
            { auto s = of::gun (0.42f); s.grain = Grain::wound; s.count = 34; s.depth = 0.5f; auto m = scene.still (s, iron_); m.block ({ -2.05f, 0.98f, 0 }, { 0.56f, 0.46f, 0.26f }, 0.012f); } { auto m = scene.still (of::wire ({ 0.80f, 0.36f, 0.17f }), iron_); m.x = put ({ -2.05f, 0.98f, 0 }) * turnZ (0.5f * pi); m.turned ({ { 0, -0.34f }, { 0.36f, -0.34f }, { 0.40f, -0.30f }, { 0.40f, 0.30f }, { 0.36f, 0.34f }, { 0, 0.34f } }, 60, 0.03f); } { auto m = scene.still (of::polished (of::brass()), iron_); for (float x : { -2.52f, -1.58f }) for (float y : { 0.62f, 1.34f }) screw (m, { x, y, 0.27f }, { 0, 0, 1 }, 0.045f); } { auto m = scene.still (of::ink(), iron_); m.block ({ -2.05f, 1.46f, 0 }, { 0.60f, 0.035f, 0.30f }, 0.015f); m.block ({ -2.05f, 0.525f, 0 }, { 0.60f, 0.03f, 0.30f }, 0.015f); }
            tube (-0.72f, 1.0f, first, 0); tube (0.42f, 1.0f, second, 1); tube (1.42f, 0.70f, small_, 2);
            { auto m = scene.still (of::brushed (0.22f), knob); m.at (Maker::along ({ 2.35f, 0.5f, 0.0f }, { 0, 1, 0 })); m.ringed (0.16f, 0.36f, 0, 0.012f, 72, 0.004f); } dial = scene.add (of::ebonite(), knob, true); { auto m = scene.make (dial); m.cut ([] (float a) { return 0.205f + 0.012f * std::cos (a * 18); }, 0, 0.02f, 0.20f, 180, 0.02f); m.disc (0.15f, 0.20f, 0.225f, 48, 0.01f); } mark = scene.add (of::ivory(), knob, true); scene.make (mark).block ({ 0, 0.224f, -0.10f }, { 0.012f, 0.006f, 0.075f }, 0.003f); { auto m = scene.still (of::ivory()); for (int k = 0; k < 6; ++k) { const float a = -2.1f + 0.84f * (float) k; m.x = put ({ 2.35f + 0.31f * std::sin (a), 0.512f, -0.31f * std::cos (a) }) * turnY (-a); m.block ({}, { 0.010f, 0.004f, 0.030f }, 0.002f); } }
            scene.lamps = { { { -0.72f, 1.15f, 0 }, hue (0xff9440), 0.75f, 0 }, { { 0.42f, 1.15f, 0 }, hue (0xff9440), 0.75f, 0 }, { { 1.42f, 0.95f, 0 }, hue (0xff9440), 0.5f, 0 } };
        }
        void move (const Live& l) override
        {
            const float in = Live::loud (l.in), hold = clamp01 (-l.turn / 16.0f); warm = follow (warm, 0.55f + 0.45f * in, l.dt, 0.3f, 0.8f); pass = follow (pass, std::pow (in, 1.3f) * (1 - 0.85f * hold), l.dt, 0.02f, 0.12f); held_ = follow (held_, hold, l.dt, 0.02f, 0.05f);
            for (int k = 0; k < 3; ++k) { const float p = k == 2 ? 0.5f * in : pass; scene[heat[k]].glow = hue (0xff8a3a) * (2.2f * warm); scene[cloud_[k]].glow = hue (0x8a6cff) * (0.02f + 0.55f * p) + hue (0xff9440) * (0.05f * warm); scene[grid[k]].glow = hue (0x58a8ff) * (k == 2 ? 0.0f : 0.9f * held_); scene.lamps[(size_t) k].bright = 0.45f * warm + 0.6f * p; }
            const float a = -2.1f + 4.2f * l.at ("time"); scene[dial].x = scene[mark].x = put ({ 2.35f, 0.5f, 0 }) * turnY (-a); say ({ warm, pass, held_, a });
        }
    private:
        int heat[3], cloud_[3], grid[3], dial, mark; float warm = 0.5f, pass = 0, held_ = 0;
        void tube (float x, float s, int part, int k)
        {
            const Xf f = [&] { Xf q; q.cx = { s, 0, 0 }; q.cy = { 0, s, 0 }; q.cz = { 0, 0, s }; q.t = { x, 0.49f, 0 }; return q; }(); auto on = [&] (Stuff st, bool mv = false) { const int b = scene.add (st, part, mv); return b; };
            { auto m = scene.make (on (of::ebonite())); m.x = f; m.turned ({ { 0, 0 }, { 0.33f, 0 }, { 0.33f, 0.05f }, { 0.27f, 0.07f }, { 0.265f, 0.25f }, { 0.24f, 0.27f }, { 0, 0.27f } }, 60, 0.012f); } { auto m = scene.make (on (of::polished (of::brass()))); m.x = f; m.ringed (0.268f, 0.279f, 0.19f, 0.245f, 60, 0.004f); }
            { auto m = scene.make (on ([] { auto s = of::steel (0.42f); s.base = { 0.42f, 0.385f, 0.34f }; s.rough = 0.5f; s.grain = Grain::none; return s; }())); m.x = f; for (float q : { -1.0f, 1.0f }) m.sheet (22, 1, [&] (float u, float v, Vtx& w) { const float a = -0.95f + 1.90f * u; w.p = { q * (0.045f + 0.155f * std::cos (a)), 0.44f + 0.66f * v, 0.165f * std::sin (a) }; w.n = unit (V3 { q * std::cos (a), 0, std::sin (a) }); }, q > 0); } scene.bodies.back().thin = true;
            { auto m = scene.make (on (of::matt ({ 0.55f, 0.52f, 0.46f }, 0.5f))); m.x = f; for (float y : { 0.40f, 1.12f }) m.disc (0.235f, y, y + 0.014f, 48, 0.004f); } { auto m = scene.make (on (of::steel (0.2f))); m.x = f; for (float a : { 0.55f, 2.6f, 3.7f, 5.75f }) m.rod ({ 0.20f * std::cos (a), 0.27f, 0.20f * std::sin (a) }, { 0.20f * std::cos (a), 1.17f, 0.20f * std::sin (a) }, 0.009f, 10, 0.002f); }
            grid[k] = on (of::steel (0.2f), true); { auto m = scene.make (grid[k]); m.x = f; m.spring ({ 0, 0.44f, 0 }, { 0, 1.10f, 0 }, 0.088f, 0.0042f, 24, 16, 6); m.rod ({ 0.088f, 0.40f, 0 }, { 0.088f, 1.14f, 0 }, 0.007f, 8, 0.001f); m.rod ({ -0.088f, 0.40f, 0 }, { -0.088f, 1.14f, 0 }, 0.007f, 8, 0.001f); } heat[k] = on (of::matt ({ 0.10f, 0.05f, 0.03f }), true); { auto m = scene.make (heat[k]); m.x = f; m.rod ({ 0, 0.40f, 0 }, { 0, 1.13f, 0 }, 0.028f, 18, 0.006f); } scene[heat[k]].casts = false; cloud_[k] = on (of::matt ({ 0.02f, 0.02f, 0.03f }), true); { auto m = scene.make (cloud_[k]); m.x = f; for (int i = 0; i < 9; ++i) { const float y = 0.48f + 0.072f * (float) i; m.ringed (0.052f, 0.060f, y, y + 0.014f, 28, 0.003f); } } scene[cloud_[k]].casts = false;
            { auto m = scene.make (on (of::chrome())); m.x = f; m.turned ({ { 0.17f, 1.285f }, { 0.12f, 1.335f }, { 0.05f, 1.362f }, { 0, 1.366f } }, 48, 0.02f); } { auto m = scene.make (on (of::glass ({ 0.95f, 0.965f, 0.97f }, 0.95f))); m.x = f; m.turned ({ { 0.235f, 0.27f }, { 0.262f, 0.32f }, { 0.272f, 0.42f }, { 0.272f, 1.12f }, { 0.255f, 1.22f }, { 0.20f, 1.31f }, { 0.12f, 1.36f }, { 0.045f, 1.385f }, { 0.022f, 1.43f }, { 0, 1.45f } }, 60, 0.04f); }
        }
    };

    /** Opto Leveler. A lamp and a cell that sees it: the louder, the brighter, and the cell turns the sound down by what it sees. */
    class LightCell : public Figure
    {
    public:
        enum Part { none, bulb, lens, cell, dialP };
        LightCell()
        {
            says = "A lamp glows with the sound, a cell looks at it: what the cell sees is what is turned down, slowly, as eyes do"; scene.view = front (0.22f, 0.20f, 1.30f, { 0.05f, 1.02f, 0 }); scene.pool = 4.6f; handles = { { bulb, "reduction", "Peak reduction" }, { lens, "emph", "HF emphasis" }, { cell, "gain", "Gain" }, { dialP, "color", "Color" } };
            base (of::green(), 3.1f, 0.62f); { auto m = scene.still (of::polished (of::steel (0.1f))); for (float z : { -0.26f, 0.26f }) { m.rod ({ -2.7f, 0.40f, z }, { 1.45f, 0.40f, z }, 0.042f, 28, 0.01f); } } { auto m = scene.still (of::green()); for (float x : { -2.72f, 1.45f }) m.block ({ x, 0.33f, 0 }, { 0.055f, 0.14f, 0.38f }, 0.015f); }
            auto rider = [&] (float x, int part) { auto m = scene.still (of::brass (0.2f), part); m.block ({ x, 0.42f, 0 }, { 0.17f, 0.075f, 0.36f }, 0.018f); m.to (x, 0, 0); m.turned ({ { 0, 0.49f }, { 0.10f, 0.49f }, { 0.055f, 0.56f }, { 0.055f, 0.70f }, { 0, 0.70f } }, 36, 0.01f); m.at (Maker::along ({ x, 0.42f, 0.36f }, { 0, 0, 1 })); m.disc (0.06f, 0, 0.07f, 30, 0.012f); };
            rider (-1.95f, bulb); rider (-0.62f, lens); rider (0.72f, cell); const float y = 1.10f;
            // the lamp
            { auto m = scene.still (of::polished (of::brass()), bulb); m.to (-1.95f, 0, 0); m.turned ({ { 0, 0.70f }, { 0.12f, 0.70f }, { 0.14f, 0.73f }, { 0.14f, 0.86f }, { 0.125f, 0.88f }, { 0, 0.88f } }, 44, 0.01f); for (int k = 0; k < 5; ++k) m.ringed (0.13f, 0.15f, 0.735f + 0.025f * (float) k, 0.748f + 0.025f * (float) k, 44, 0.004f); } wire_ = scene.add (of::matt ({ 0.03f, 0.03f, 0.03f }), none, true); scene[wire_].casts = false; scene.make (wire_).spring ({ -1.95f, y - 0.0f, -0.13f }, { -1.95f, y, 0.13f }, 0.028f, 0.0055f, 11, 14, 6); { auto m = scene.still (of::steel()); for (float z : { -0.13f, 0.13f }) m.wire ({ { -1.95f, 0.87f, z * 0.35f }, { -1.95f, 0.98f, z * 0.8f }, { -1.95f, y, z } }, 0.006f); } { auto m = scene.still (of::glass(), bulb); m.to (-1.95f, 0, 0); m.turned ({ { 0.115f, 0.88f }, { 0.13f, 0.93f }, { 0.25f, 1.06f }, { 0.285f, 1.20f }, { 0.25f, 1.36f }, { 0.15f, 1.46f }, { 0.0f, 1.495f } }, 60, 0.06f); } { auto m = scene.still (of::chrome(), bulb); m.at (Maker::along ({ -2.42f, y + 0.02f, 0 }, { 1, 0, 0 })); m.turned ({ { 0.40f, 0.17f }, { 0.33f, 0.07f }, { 0.20f, 0.015f }, { 0, 0 } }, 72, 0.02f); } scene.bodies.back().thin = true;
            // the lens
            { auto m = scene.still (of::brass (0.16f), lens); m.at (Maker::along ({ -0.70f, y, 0 }, { 1, 0, 0 })); m.ringed (0.385f, 0.455f, 0, 0.16f, 90, 0.012f); } { auto m = scene.still (of::glass ({ 0.90f, 0.96f, 0.955f }, 0.93f), lens); m.at (Maker::along ({ -0.62f, y, 0 }, { 1, 0, 0 })); m.turned ({ { 0, -0.12f }, { 0.13f, -0.107f }, { 0.26f, -0.068f }, { 0.385f, 0 }, { 0.26f, 0.068f }, { 0.13f, 0.107f }, { 0, 0.12f } }, 80, 0.05f); }
            // the cell: a winding track of dark metal under glass
            { auto m = scene.still (of::ebonite(), cell); m.at (Maker::along ({ 0.70f, y, 0 }, { -1, 0, 0 })); m.turned ({ { 0, -0.20f }, { 0.30f, -0.20f }, { 0.34f, -0.16f }, { 0.34f, 0.03f }, { 0, 0.03f } }, 72, 0.015f); m.x = {}; m.block ({ 0.78f, 0.76f, 0 }, { 0.05f, 0.09f, 0.08f }, 0.01f); } { auto m = scene.still (of::polished (of::brass()), cell); m.at (Maker::along ({ 0.67f, y, 0 }, { -1, 0, 0 })); m.ringed (0.29f, 0.345f, 0, 0.03f, 72, 0.008f); } track = scene.add (of::matt ({ 0.20f, 0.055f, 0.02f }, 0.4f), cell, true); { auto m = scene.make (track); std::vector<V3> p; for (int k = 0; k < 9; ++k) { const float h = -0.20f + 0.05f * (float) k, w = std::sqrt (std::max (0.0f, 0.068f - h * h)); p.push_back ({ 0.665f, y + h, (k & 1 ? 1 : -1) * w }); p.push_back ({ 0.665f, y + h, (k & 1 ? -1 : 1) * w }); } for (size_t k = 0; k + 1 < p.size(); ++k) m.rod (p[k], p[k + 1], 0.013f, 8, 0.002f); }
            // the light between them
            for (int k = 0; k < 13; ++k) { const int b = scene.add (of::matt ({ 0.01f, 0.01f, 0.01f }), none, true); scene[b].casts = false; ray_[k] = b; const float a = (float) k * 2 * pi / 12, r = k == 12 ? 0.0f : 0.30f; auto m = scene.make (b); m.rod ({ -1.93f, y, 0 }, { -0.66f, y + r * std::sin (a), r * std::cos (a) }, 0.0042f, 6, 0.001f); m.rod ({ -0.58f, y + r * std::sin (a), r * std::cos (a) }, { 0.655f, y + 0.55f * r * std::sin (a), 0.55f * r * std::cos (a) }, 0.0042f, 6, 0.001f); }
            // how much: a needle
            { auto m = scene.still (of::green(), dialP); m.at (Maker::along ({ 2.18f, 1.04f, -0.12f }, { 0, 0, 1 })); m.turned ({ { 0, 0 }, { 0.62f, 0 }, { 0.62f, 0.20f }, { 0.57f, 0.24f }, { 0.55f, 0.24f }, { 0.55f, 0.19f }, { 0, 0.19f } }, 96, 0.015f); m.x = {}; m.block ({ 2.18f, 0.31f, -0.02f }, { 0.30f, 0.12f, 0.16f }, 0.02f); } { auto m = scene.still (of::ivory(), dialP); m.at (Maker::along ({ 2.18f, 1.04f, 0.07f }, { 0, 0, 1 })); m.disc (0.55f, 0, 0.006f, 96, 0.001f); } { auto m = scene.still (of::matt ({ 0.02f, 0.02f, 0.02f }), dialP); for (int k = 0; k <= 20; ++k) { const float a = 0.95f - 1.9f * (float) k / 20; const float r0 = k % 5 == 0 ? 0.385f : 0.42f; m.rod ({ 2.18f - r0 * std::sin (a), 0.92f + r0 * std::cos (a), 0.079f }, { 2.18f - 0.46f * std::sin (a), 0.92f + 0.46f * std::cos (a), 0.079f }, k % 5 == 0 ? 0.007f : 0.004f, 6, 0.001f); } } needle = scene.add (of::matt ({ 0.02f, 0.02f, 0.02f }, 0.4f), dialP, true); scene.make (needle).taper ({ 0, -0.10f, 0 }, { 0, 0.45f, 0 }, 0.011f, 0.003f, 10); { auto m = scene.still (of::polished (of::brass())); m.at (Maker::along ({ 2.18f, 0.92f, 0.07f }, { 0, 0, 1 })); m.disc (0.045f, 0, 0.05f, 30, 0.01f); } { auto m = scene.still (of::glass(), dialP); m.at (Maker::along ({ 2.18f, 1.04f, 0.12f }, { 0, 0, 1 })); m.turned ({ { 0.548f, 0 }, { 0.40f, 0.035f }, { 0.2f, 0.055f }, { 0, 0.06f } }, 80, 0.05f); }
            { auto m = scene.still (of::matt ({ 0.22f, 0.02f, 0.015f }, 0.5f)); m.wire ({ { 0.95f, 1.10f, 0 }, { 1.25f, 1.05f, -0.05f }, { 1.40f, 0.60f, -0.15f }, { 1.75f, 0.30f, -0.15f }, { 1.95f, 0.45f, -0.18f } }, 0.018f, 12); }
            scene.lamps = { { { -1.90f, y, 0 }, amber(), 0.85f, 0 }, { { 0.62f, y, 0 }, amber(), 0.5f, 0 } };
        }
        void move (const Live& l) override
        {
            const float drive = Live::loud (l.in) * l.at ("reduction"), g = clamp01 (-l.turn / 20.0f); glow = follow (glow, clamp01 (0.06f + 0.55f * std::pow (drive, 1.3f) + 0.75f * g), l.dt, 0.03f, 0.10f); now = follow (now, g, l.dt, 0.03f, 0.06f); const V3 c = mix (hue (0xff8a3a), hue (0xffd9a0), glow);
            scene[wire_].glow = c * (0.3f + 6.5f * glow); for (int b : ray_) scene[b].glow = c * (1.1f * glow * glow); scene[track].glow = c * (0.35f * now); scene.lamps[0].bright = 2.2f * glow; scene.lamps[1].bright = 0.8f * glow; scene.lamps[0].colour = scene.lamps[1].colour = c; scene[needle].x = put ({ 2.18f, 0.92f, 0.095f }) * turnZ (-0.95f + 1.9f * now); say ({ glow, now });
        }
    private:
        int wire_, track, needle, ray_[13]; float glow = 0.1f, now = 0;
    };

    /** Transient Shaper. A drop falls into milk: the crown is the attack, the rings are what goes on after it. */
    class Coronet : public Figure
    {
    public:
        enum Part { none, crown, rings, dropper, dish };
        Coronet()
        {
            says = "Every hit is a drop: its crown is the attack, its rings the sustain"; scene.view = front (0.0f, 0.30f, 1.30f, { 0, 0.86f, 0 }); scene.pool = 4.4f; handles = { { crown, "attack", "Attack" }, { rings, "sustain", "Sustain" }, { dropper, "focus", "Attack length" }, { dish, "length", "Sustain length" } };
            { auto m = scene.still (of::polished (of::gun (0.1f)), dish); m.turned ({ { 0, 0 }, { 1.35f, 0 }, { 1.66f, 0.10f }, { 1.74f, 0.22f }, { 1.69f, 0.23f }, { 1.60f, 0.15f }, { 1.3f, 0.07f }, { 0, 0.07f } }, 160, 0.02f); }
            milk = scene.add (of::enamel ({ 0.52f, 0.495f, 0.44f }), rings, true); scene[milk].stuff.grain = Grain::none; scene[milk].stuff.rough = 0.25f; wall = scene.add (scene[milk].stuff, crown, true); scene[wall].thin = true; beads = scene.add (scene[milk].stuff, crown, true); drop = scene.add (scene[milk].stuff, dropper, true);
            { auto m = scene.still (of::brushed (0.22f), dropper); m.rod ({ -2.55f, 0, -0.55f }, { -2.55f, 2.35f, -0.55f }, 0.036f, 24, 0.01f); m.rod ({ -2.62f, 2.00f, -0.55f }, { 0.02f, 2.00f, -0.02f }, 0.026f, 20, 0.008f); m.to (-2.55f, 0, -0.55f); m.disc (0.34f, 0, 0.06f, 60, 0.02f); m.x = {}; } { auto m = scene.still (of::polished (of::brass()), dropper); m.block ({ -2.55f, 2.00f, -0.55f }, { 0.075f, 0.075f, 0.075f }, 0.02f); m.to (0, 0, 0); m.turned ({ { 0, 1.80f }, { 0.012f, 1.80f }, { 0.018f, 1.88f }, { 0.06f, 1.94f }, { 0.06f, 2.08f }, { 0.04f, 2.11f }, { 0, 2.11f } }, 36, 0.006f); }
            // the flash that stops it
            { auto m = scene.still (of::brushed (0.22f)); m.rod ({ 2.62f, 0, -0.50f }, { 2.62f, 1.55f, -0.50f }, 0.036f, 24, 0.01f); m.to (2.62f, 0, -0.50f); m.disc (0.34f, 0, 0.06f, 60, 0.02f); } { auto m = scene.still (of::ebonite(), crown); m.at (Maker::along ({ 2.80f, 1.52f, -0.55f }, { -1, -0.32f, 0.22f })); m.turned ({ { 0, -0.18f }, { 0.13f, -0.18f }, { 0.15f, -0.12f }, { 0.15f, 0.08f }, { 0, 0.08f } }, 44, 0.02f); } { auto m = scene.still (of::chrome(), crown); m.at (Maker::along ({ 2.72f, 1.495f, -0.53f }, { -1, -0.32f, 0.22f })); m.turned ({ { 0.33f, 0.21f }, { 0.27f, 0.10f }, { 0.15f, 0.03f }, { 0, 0 } }, 60, 0.02f); } scene.bodies.back().thin = true; flash = scene.add (of::matt ({ 0.4f, 0.4f, 0.4f }), none, true); scene[flash].casts = false; scene.make (flash).ball ({ 2.62f, 1.465f, -0.51f }, 0.05f, 24);
            scene.lamps = { { { 2.3f, 1.4f, -0.4f }, hue (0xdfeaff), 2.6f, 0 } };
        }
        void move (const Live& l) override
        {
            const float e = Live::loud (l.in); fast = follow (fast, e, l.dt, 0.004f, 0.09f); slow = follow (slow, e, l.dt, 0.10f, 0.25f); const float on = std::max (0.0f, fast - slow - 0.03f); since += l.dt; if (on > 0.05f && since > 0.16f) { since = 0; hit = clamp01 (0.45f + 2.2f * on) * (0.55f + 0.9f * l.at ("attack")); } const float ring = 0.35f + 1.5f * l.at ("sustain"), life = 0.30f + 0.5f * l.at ("sustain");
            const float up = since < 0.05f ? since / 0.05f : std::exp (-(since - 0.05f) / 0.17f), tall = 0.62f * hit * up, wide_ = 0.24f + 0.34f * (1 - std::exp (-since / 0.09f)); const float amp = 0.055f * hit * ring * std::exp (-since / life) + 0.004f * slow; const float front_ = 2.6f * since; auto surf = [&] (float r) { const float in = smooth (front_ + 0.15f, front_ - 0.10f, r); return 0.115f + amp * in * std::sin ((r - front_) * 21.0f) * std::exp (-0.7f * r) - 0.10f * hit * std::exp (-since / 0.13f) * std::exp (-r * r * 14); };
            { auto& b = scene[milk]; b.shape.clear(); Maker (b.shape).sheet (88, 60, [&] (float u, float v, Vtx& q) { const float a = u * 2 * pi, r = 1.56f * v; q.p = { r * std::cos (a), surf (r), r * std::sin (a) }; const float s = (surf (r + 0.01f) - surf (std::max (0.0f, r - 0.01f))) / 0.02f; q.n = unit (V3 { -s * std::cos (a), 1, -s * std::sin (a) }); }, true); }
            { auto& b = scene[wall]; b.shape.clear(); b.shown = tall > 0.075f; auto tip = [&] (float a) { return 0.72f + 0.28f * std::pow (0.5f + 0.5f * std::cos (a * 16 + 0.7f * std::sin (a * 3)), 2.0f); }; if (b.shown) Maker (b.shape).sheet (144, 12, [&] (float u, float v, Vtx& q) { const float a = u * 2 * pi, h = tall * tip (a) * v, r = wide_ * (1 + 0.42f * v * v * (0.5f + tall)) + 0.03f * (1 - v) * (1 - v); q.p = { r * std::cos (a), surf (wide_) - 0.01f + h, r * std::sin (a) }; q.n = unit (V3 { std::cos (a), -0.7f * v, std::sin (a) }); }); auto& d = scene[beads]; d.shape.clear(); d.shown = b.shown; if (d.shown) { Maker m (d.shape); for (int k = 0; k < 16; ++k) { const float a = ((float) k + 0.02f) * 2 * pi / 16, f = 1 + 0.25f * std::sin ((float) k * 2.7f), r = wide_ * (1.42f + 0.42f * tall) + 0.10f * f * tall, h = tall * (1.02f + 0.20f * f * (since < 0.25f ? since / 0.25f : 1)); m.ball ({ r * std::cos (a), surf (wide_) + h, r * std::sin (a) }, 0.022f + 0.010f * f, 12); } } }
            { auto& b = scene[drop]; if (b.shape.v.empty()) scene.make (drop).turned ({ { 0, -0.055f }, { 0.035f, -0.045f }, { 0.052f, -0.012f }, { 0.045f, 0.025f }, { 0.022f, 0.065f }, { 0, 0.095f } }, 30, 0.02f); const float t = std::min (1.0f, since / 0.5f); b.x = put ({ 0, 1.74f - 0.02f * t, 0 }); b.x.cx.x = b.x.cy.y = b.x.cz.z = 0.35f + 0.65f * t; }
            const float f = std::exp (-since / 0.05f) * hit; scene[flash].glow = V3 { 1, 1, 1.05f } * (0.15f + 9 * f); scene.lamps[0].bright = 1.6f * f; say ({ since < 1.6f ? since : 1.6f, tall, amp });
        }
    private:
        int milk, wall, beads, drop, flash; float fast = 0, slow = 0, since = 0.09f, hit = 0.5f;
    };

    /** De-esser. A screen of fine blades before a window, a blade for each pitch from low to high: those above the frequency close
        when an s goes by, and only then. */
    class Louvre : public Figure
    {
    public:
        enum Part { none, blades, slider, frameP };
        static constexpr int n = 44;
        Louvre()
        {
            says = "A blade for every pitch, low at the left, high at the right: the high ones close when an s goes by"; scene.view = front (0.24f, 0.12f, 1.26f, { 0, 1.10f, 0 }); scene.pool = 5; handles = { { blades, "thr", "Threshold" }, { slider, "freq", "Frequency", 1, "freq" }, { frameP, "range", "Range" } };
            { auto m = scene.still (of::brushed (0.24f), frameP); m.block ({ 0, 0.16f, 0 }, { 3.05f, 0.085f, 0.20f }, 0.02f); m.block ({ 0, 2.10f, 0 }, { 3.05f, 0.065f, 0.20f }, 0.02f); for (float x : { -2.98f, 2.98f }) m.block ({ x, 1.13f, 0 }, { 0.07f, 0.98f, 0.20f }, 0.02f); m.block ({ 0, 0.04f, 0 }, { 3.15f, 0.04f, 0.42f }, 0.015f); } { auto m = scene.still (of::steel()); for (float x : { -2.98f, 2.98f }) for (float y : { 0.18f, 2.09f }) screw (m, { x, y, 0.20f }, { 0, 0, 1 }, 0.035f); }
            for (int k = 0; k < n; ++k) { const float x = -2.84f + 5.68f * ((float) k + 0.5f) / n; { const int b = scene.add (of::matt ({ 0.01f, 0.01f, 0.01f }), none, true); pane[k] = b; scene[b].casts = false; scene.make (b).block ({ x, 1.13f, -0.195f }, { 2.84f / n + 0.001f, 0.90f, 0.01f }, 0.0005f); } auto s = of::polished (of::steel (0.12f)); blade[k] = scene.add (s, blades, true); auto m = scene.make (blade[k]); m.block ({ 0, 1.135f, 0 }, { 0.0075f, 0.875f, 0.070f }, 0.003f); m.rod ({ 0, 0.23f, 0 }, { 0, 0.262f, 0 }, 0.012f, 10, 0.002f); m.rod ({ 0, 2.008f, 0 }, { 0, 2.05f, 0 }, 0.012f, 10, 0.002f); }
            { auto m = scene.still (of::scale (of::ivory(), { 0.02f, 0.02f, 0.02f }, 60)); m.sheet (1, 1, [] (float u, float v, Vtx& q) { q.p = { -2.84f + 5.68f * u, 0.105f + 0.09f * v, 0.203f }; q.n = { 0, 0, 1 }; }); }
            rider = scene.add (of::polished (of::brass()), slider, true); { auto m = scene.make (rider); m.block ({ 0, 2.12f, 0 }, { 0.075f, 0.11f, 0.245f }, 0.02f); m.plate ({ { -0.05f, 2.02f }, { 0.05f, 2.02f }, { 0.0f, 1.93f } }, 0.205f, 0.235f, 0.006f); m.to (0, 2.23f, 0.05f); m.turned ({ { 0, 0 }, { 0.05f, 0 }, { 0.035f, 0.03f }, { 0.055f, 0.08f }, { 0.055f, 0.11f }, { 0, 0.11f } }, 30, 0.008f); }
            scene.lamps = { { { -1.6f, 1.1f, 0.25f }, tone (0.3f), 1.2f, 0 }, { { 1.7f, 1.1f, 0.25f }, tone (0.9f), 1.2f, 0 } };
        }
        void move (const Live& l) override
        {
            const float f = l.raw ("freq") > 1 ? Live::placeOfHz (l.raw ("freq")) : 0.3f + 0.6f * l.at ("freq"); const bool all = l.raw ("mode") > 0.5f && l.raw ("mode") < 1.5f; shut = follow (shut, clamp01 (-l.turn / 10.0f), l.dt, 0.008f, 0.05f); state.clear(); float a = 0, b = 0;
            for (int k = 0; k < n; ++k)
            {
                const float p = ((float) k + 0.5f) / n, over = all ? 1.0f : smooth (f - 0.025f, f + 0.03f, p), x = p * 9.999f; const int i = std::min (8, (int) x); const float loud = mix (l.band[(size_t) i], l.band[(size_t) i + 1], x - (float) i); glow[k] = follow (glow[k], std::pow (loud, 1.5f), l.dt, 0.012f, 0.10f); const float t = 1.40f * shut * over; angle[k] = t; scene[pane[k]].glow = tone (p) * (0.05f + 1.5f * glow[k]); scene[blade[k]].x = put ({ -2.84f + 5.68f * p, 0, 0 }) * turnY (0.12f + t); (p < 0.5f ? a : b) += glow[k] * (1 - 0.9f * shut * over); state.push_back (glow[k]); state.push_back (t);
            }
            scene[rider].x = put ({ -2.84f + 5.68f * f, 0, 0 }); scene.lamps[0].bright = a / n * 1.6f; scene.lamps[1].bright = b / n * 1.6f; state.push_back (f);
        }
    private:
        int pane[n], blade[n], rider; float shut = 0, glow[n] {}, angle[n] {};
    };
}
