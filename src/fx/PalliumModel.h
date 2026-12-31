#pragma once

#include "CreaturePainter.h"

/*  The vampire squid itself, in three dimensions: Pallium's window is this animal. Standard C++ only, no JUCE.

    A small, friendly one: large eyes, two round fins like ears, a wide skirt. The plan and the details are the animal's,
    from its published descriptions (Vampyroteuthis infernalis): a soft body, dark red; eight arms joined by a web nearly to
    their tips; along the inside of each arm two rows of soft fingers, the cirri, with small suckers between them farther
    out; a light at the tip of every arm, and two large lights with lids behind the fins; two long threads that catch what
    drifts down. In danger it draws arms and web back over its body and is inside out: `turn` is that. Every surface is made
    here from formulas; no model, scan or picture of anyone's is used.

    Space: x forward, y up, z to its left hand as you look from behind; it hangs in the water, its middle near y = 0. */

namespace tonkori::fx::pallium3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { skin, fin, web, arm, cirrus, sucker, eye, lid, lamp, eyespot, funnel, thread, snow };
    enum class Part : std::uint8_t { none, mantle, fins, eyes, web, tips, lamps, thread };

    struct Pose
    {
        float turn = 0.0f;                          // 0 the skirt hangs, 1 it is drawn up over the body
        float swim = 0.0f;                          // where in its slow beat, 0 to 1
        float shut = 0.0f;                          // the eyes
        float gazeX = 0.0f, gazeY = 0.0f;           // where it looks, -1 to 1
        float gathered = 0.0f;                      // the ball at the end of its thread
    };

    inline V3 around (float a) noexcept { return { std::cos (a), 0.0f, std::sin (a) }; }
    inline V3 beside (float a) noexcept { return { -std::sin (a), 0.0f, std::cos (a) }; }
    inline float armAt (int k) noexcept { return ((float) k + 0.5f) * pi * 0.25f; }

    /** One arm's line from the crown to the tip, the same all round: out from the axis, and up. */
    struct Rib
    {
        static constexpr int n = 64; float r[n + 1], y[n + 1], lean[n + 1];         // lean: 0 straight down, pi straight up
        Rib (float turn, float swim)
        {
            float rr = 0.60f, yy = -0.66f; const float step = (2.75f + 0.62f * smooth (0.2f, 1.0f, turn)) / (float) n, beat = 2.0f * pi * swim;
            for (int k = 0; k <= n; ++k)
            {
                const float s = (float) k / (float) n, t = smooth (0.0f, 1.0f, clamp01 (turn * 1.45f - 0.45f * s));       // (it turns from the root out, as a sleeve does)
                const float hangs = 0.92f * std::pow (1.0f - s, 1.35f) + 0.14f + 0.50f * s * s * s * s + 0.10f * std::sin (beat - 2.6f * s) * (0.3f + s), cloaks = 1.36f + 1.66f * smooth (0.0f, 0.36f, s) + 0.95f * smooth (0.50f, 1.0f, s) + 0.03f * std::sin (beat - 3.0f * s);
                const float a = mix (hangs, cloaks, t); r[k] = rr; y[k] = yy; lean[k] = a; rr = std::max (0.10f, rr + std::sin (a) * step); yy -= std::cos (a) * step;
            }
        }
        struct Place { float r, y, lean; };
        Place at (float s) const noexcept { const float f = clamp01 (s) * (float) n; const int k = std::min (n - 1, (int) f); const float a = f - (float) k; return { mix (r[k], r[k + 1], a), mix (y[k], y[k + 1], a), mix (lean[k], lean[k + 1], a) }; }
    };

    /** Where things of it are, for whoever draws lines to them or lights them. */
    struct Face { Xf whole; V3 tips[8], lamps[2], eyes[2], mantle, crown[6], finTip[2], webs[16], threadEnd; float ball = 0.1f; V3 eyeOut[2]; };

    inline V3 bodyAt (float a, float th) noexcept
    {
        // th from its underside (0) to the top of the mantle (pi)
        const float y = 0.64f - 1.34f * std::cos (th), crease = (0.055f * std::exp (-std::pow ((y - 0.70f) / 0.085f, 2.0f)) - 0.018f * std::exp (-std::pow ((y - 0.86f) / 0.10f, 2.0f))) * (0.45f + 0.55f * smooth (0.5f, 1.5f, std::abs (std::remainder (a, 2.0f * pi)))), r = 1.10f * std::pow (std::max (0.0f, std::sin (th)), 0.74f) * (1.0f - crease) * (1.0f + 0.05f * smooth (0.6f, -0.2f, y));
        return around (a) * r + V3 { 0, y, 0 };
    }

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f)
    {
        Mesh m; Builder b (m, fineness);
        const float beat = 2.0f * pi * p.swim, turned = smooth (0.0f, 1.0f, p.turn); const Rib rib (p.turn, p.swim);
        Xf whole = Xf::about ({}, { 0, 0, 1 }, 0.19f - 0.05f * turned) * Xf::about ({}, { 1, 0, 0 }, 0.05f * std::sin (beat));
        whole.t = whole.t + V3 { 0, -0.95f * turned + 0.06f * std::sin (beat + 0.8f), 0 }; face.whole = whole;       // (cloaked it hangs lower, so it stays in the middle of the window)
        auto as = [&b] (Mat q, Part w) { b.mat = (std::uint8_t) q; b.part = (std::uint8_t) w; };

        // ---- the body: a head and a mantle, soft, with a crease between
        as (Mat::skin, Part::mantle);
        b.surface (112, 88, true, [&] (float u, float v, Vertex& q)
        {
            const float a = pi + 2.0f * pi * u; V3 at = bodyAt (a, v * pi); q.rest = at;
            const V3 dir = unit (at - V3 { 0, 0.6f, 0 }); at = at + dir * (0.030f * (fbm (at * 1.5f + V3 { 3, 1, 2 }, 2) - 0.5f) + 0.012f * std::sin (beat) * smooth (0.7f, 1.4f, at.y));
            // the sockets, with a soft rim
            for (float side : { -1.0f, 1.0f }) { const V3 e = bodyAt (side * 0.74f, 1.17f); const float d = length (q.rest - e); at = at + dir * ((0.105f * std::exp (-std::pow ((d - 0.475f) / 0.095f, 2.0f)) - 0.05f * smooth (0.42f, 0.2f, d))); }
            return whole.point (at);
        });
        face.mantle = whole.point ({ 0, 1.2f, 0 }); for (int k = 0; k < 6; ++k) face.crown[k] = whole.point (bodyAt ((float) k * pi / 3.0f, 2.55f));

        // ---- the eyes: large and round; and their lids, which are part of the skin
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; const V3 on = bodyAt (side * 0.74f, 1.17f), out = unit (around (side * 0.72f) * 0.97f + V3 { 0, 0.02f, 0 }), look = unit (out + beside (side * 0.72f) * (0.30f * p.gazeX) + V3 { 0, 0.24f * p.gazeY, 0 });
            Xf x; x.cx = whole.dir (look); x.cz = unit (cross (x.cx, whole.dir ({ 0, 1, 0 }))); x.cy = cross (x.cz, x.cx); x.t = whole.point (on - out * 0.150f);
            b.index = (std::uint8_t) k; as (Mat::eye, Part::eyes); b.ball (64, 44, x, { 0.400f, 0.445f, 0.430f }, [] (V3) { return 1.0f; });
            face.eyes[k] = x.t; face.eyeOut[k] = x.cx;
            // a lid comes down over it from above; a little of it always shows
            Xf y; y.cx = whole.dir (out); y.cz = unit (cross (y.cx, whole.dir ({ 0, 1, 0 }))); y.cy = cross (y.cz, y.cx); y.t = x.t;
            as (Mat::lid, Part::eyes);
            for (int half = 0; half < 2; ++half)
                b.surface (40, 16, false, [&] (float u, float v, Vertex& q)
                {
                    // (u from corner to corner across the front, v from the lid's root to its edge)
                    const float a = (u - 0.5f) * pi * 1.10f, bow = std::cos (a * 0.72f), el = half == 0 ? 0.5f * pi - v * mix (0.62f * bow, 1.86f, p.shut) : -0.5f * pi + v * mix (0.22f * bow, 1.32f, p.shut);
                    const V3 d { std::cos (el) * std::cos (a), std::sin (el), std::cos (el) * std::sin (a) }; q.rest = { v, a, (float) half };
                    return y.point (d * V3 { 0.425f, 0.470f, 0.455f } * (1.0f + 0.03f * smooth (0.80f, 1.0f, v)));
                });
        }
        b.index = 0;

        // ---- the funnel it swims with, low in front: a small round mouth
        {
            const V3 on = bodyAt (0.0f, 0.70f), out = unit (V3 { 0.86f, -0.34f, 0 }); Xf x; x.cx = whole.dir (out); x.cz = unit (cross (x.cx, whole.dir ({ 0, 1, 0 }))); x.cy = cross (x.cz, x.cx); x.t = whole.point (on - out * 0.06f);
            as (Mat::funnel, Part::mantle);
            b.surface (40, 26, true, [&] (float u, float v, Vertex& q)
            {
                const float th = 2.0f * pi * u, h = v < 0.55f ? v / 0.55f : 1.0f, t = v < 0.55f ? 0.0f : (v - 0.55f) / 0.45f, lip = 0.040f, r = v < 0.55f ? mix (0.185f, 0.115f, smooth (0.0f, 1.0f, h)) : 0.115f - lip * (1.0f - std::cos (t * pi)) * 0.9f, z = 0.23f * h + lip * std::sin (t * pi);
                q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ z, std::cos (th) * r, std::sin (th) * r });
            });
        }

        // ---- the fins: two round ones, like ears, beating slowly
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f, a0 = side * 1.52f; const V3 out = around (a0), front = around (0.0f); const V3 root = bodyAt (a0, 1.98f) - out * 0.10f;
            b.index = (std::uint8_t) k; as (Mat::fin, Part::fins);
            b.surface (60, 40, true, [&] (float u, float along01, Vertex& q)
            {
                const float v = std::sin (0.5f * pi * along01);               // (closer together towards the round end)
                const float th = 2.0f * pi * u, c = std::cos (th), s = std::sin (th), t = (v - 0.58f) / 0.42f, w = v < 0.58f ? mix (0.235f, 0.500f, smooth (0.0f, 1.0f, v / 0.58f)) : 0.500f * std::sqrt (std::max (0.0f, 1.0f - std::pow (t, 2.3f)));
                // it beats from the root, and the edge comes after
                const float up = 0.42f + 0.34f * std::sin (beat - 1.3f * v) + 0.22f * v; const V3 along = unit (out * std::cos (up) + V3 { 0, std::sin (up), 0 }), across = unit (front * 0.96f + V3 { 0, 0.20f, 0 }), face_ = unit (cross (across, along)) * side;
                q.rest = { v, c, s }; const float thick = 0.060f * (1.0f - 0.75f * v) * std::sqrt (std::max (0.0f, 1.0f - c * c * 0.985f)) + 0.004f;
                return whole.point (root + along * (1.13f * v) + across * (c * w) + face_ * (s * thick + 0.05f * std::pow (c * w * 2.0f, 2.0f) * v * std::sin (beat - 2.0f)));
            });
            const float up = 0.42f + 0.34f * std::sin (beat - 1.0f) + 0.16f; face.finTip[k] = whole.point (root + (out * std::cos (up) + V3 { 0, std::sin (up), 0 }) * 0.85f);

            // ---- the two large lights, by the fins, each with its rim
            const V3 at = bodyAt (side * 0.86f, 2.02f), n = unit (at - V3 { 0, 0.72f, 0 }); Xf x; x.cx = whole.dir (n); x.cz = unit (cross (x.cx, whole.dir ({ 0, 1, 0 }))); x.cy = cross (x.cz, x.cx); x.t = whole.point (at - n * 0.030f);
            as (Mat::eyespot, Part::lamps); b.ball (32, 22, x, { 0.070f, 0.125f, 0.125f }, [] (V3) { return 1.0f; });
            as (Mat::skin, Part::lamps);
            b.surface (40, 12, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, ph = 2.0f * pi * v, r = 0.142f + 0.030f * std::cos (ph); q.rest = at; return x.point ({ 0.028f + 0.030f * std::sin (ph), r * std::cos (th), r * std::sin (th) }); });
            face.lamps[k] = whole.point (at + n * 0.09f);
        }
        b.index = 0;

        // ---- the web between the arms: from the crown out, its edge drawn in between them
        auto side = [] (float a) { const float q = a / (pi * 0.25f) - 0.5f, d = q - std::round (q); return std::abs (d) * 2.0f; };        // 0 on an arm, 1 half way to the next
        auto normal = [] (const Rib::Place& q, float a) { return around (a) * std::cos (q.lean) + V3 { 0, std::sin (q.lean), 0 }; };        // its outer face
        as (Mat::web, Part::web);
        b.surface (208, 46, false, [&] (float u, float v, Vertex& q)
        {
            const float a = pi + 2.0f * pi * u, d = side (a), rnd = noise ({ a * 3.0f + 20.0f, 2.0f, 5.0f });
            // (where the cloak goes over the eyes it parts, so it can look out)
            const float peep = turned * std::exp (-std::pow ((std::abs (std::remainder (a, 2.0f * pi)) - 0.74f) / 0.30f, 4.0f));
            const float edge = mix (mix (0.86f, 0.60f + 0.05f * rnd, smooth (0.0f, 1.0f, std::pow (d, 0.85f))), mix (0.80f, 0.14f, smooth (0.10f, 0.55f, d)), peep), s = v * edge;
            const auto at = rib.at (s); const V3 n = normal (at, a);
            const float sag = -0.115f * std::sin (pi * std::min (1.0f, s * 1.25f)) * std::sin (0.5f * pi * d) * (1.0f - 0.55f * turned) + 0.030f * std::sin (a * 16.0f + 3.0f * s) * v * v * d + 0.022f * std::sin (s * 17.0f + beat + a * 2.0f) * v;
            q.rest = whole.dir (n); q.u = u; q.ao = d;
            return whole.point (around (a) * at.r + V3 { 0, at.y, 0 } + n * sag);
        });
        for (int k = 0; k < 16; ++k) { const auto e = rib.at (k < 8 ? 0.40f : 0.28f); face.webs[k] = whole.point (around ((float) k * pi * 0.25f + (k < 8 ? 0.18f : -0.18f)) * e.r + V3 { 0, e.y, 0 }); }

        // ---- the arms, with their cirri, suckers and lights
        for (int k = 0; k < 8; ++k)
        {
            const float a = armAt (k), sway = 0.05f * std::sin (beat + 1.7f * (float) k); b.index = (std::uint8_t) k;
            auto line = [&, a, sway] (float s) { const auto q = rib.at (s); return whole.point (around (a) * q.r + V3 { 0, q.y, 0 } + beside (a) * (sway * s * s) - normal (q, a) * 0.015f); };
            auto wide = [] (float s) { return 0.150f * std::pow (1.0f - s, 0.80f) + 0.020f; };
            as (Mat::arm, Part::web);
            b.tube (22, 60, whole.dir (beside (a)), line, [&] (float s) { return wide (s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 24.0f))); });
            for (int j = 0; j < 14; ++j)
            {
                const float s = 0.10f + 0.80f * (float) j / 13.0f; const auto q = rib.at (s); const V3 in = whole.dir (-normal (q, a)), tan = whole.dir (beside (a)), on = line (s), down = unit (line (s + 0.02f) - on);
                as (Mat::cirrus, Part::web);
                for (float w : { -1.0f, 1.0f })
                {
                    const V3 go = unit (in + tan * (0.55f * w) + down * (0.20f + 0.25f * std::sin (beat + (float) j))), from = on + in * (wide (s) * 0.72f) + tan * (w * wide (s) * 0.55f); const float l = mix (0.215f, 0.100f, s), thick = mix (0.034f, 0.018f, s);
                    b.tube (8, 8, down, [=] (float v) { return from + go * (l * v) + down * (0.05f * v * v); }, [=] (float v) { return thick * (1.0f - 0.55f * v) * std::sqrt (std::max (0.0f, 1.0f - std::pow (v, 6.0f))); });
                }
                if (s > 0.42f) { as (Mat::sucker, Part::web); Xf x; x.cx = in; x.cz = tan; x.cy = cross (tan, in); x.t = on + in * (wide (s) * 0.93f); const float r = wide (s) * 0.42f; b.ball (12, 8, x, { r * 0.45f, r, r }, [] (V3) { return 1.0f; }); }
            }
            as (Mat::lamp, Part::tips); Xf x; x.t = line (1.0f); face.tips[k] = x.t; b.ball (18, 12, x, { 0.062f, 0.062f, 0.062f }, [] (V3) { return 1.0f; });
        }
        b.index = 0;

        // ---- its two threads: one let out, with what it has gathered at its end; the other kept short
        const Rib hang (0.0f, p.swim);
        for (int k = 0; k < 2; ++k)
        {
            const float a = k == 0 ? -0.02f : 3.13f, l = (k == 0 ? 1.0f : 0.42f) * (1.0f - 0.42f * turned);       // (cloaked, it draws them in)
            auto line = [&, a, l] (float s) { const float t = s * l; const auto q = hang.at (0.02f + 0.93f * t); return whole.point (around (a + (0.10f * std::sin (6.0f * t + beat)) * t) * (q.r + 0.05f + 0.20f * t + 0.10f * t * std::sin (8.0f * t + beat)) + V3 { 0, q.y - 0.10f * t, 0 } + beside (a) * (0.16f * t * std::sin (5.0f * t + 1.0f))); };
            as (Mat::thread, Part::thread); b.tube (7, 90, { 0, 0, 1 }, line, [] (float s) { return mix (0.026f, 0.014f, s); });
            if (k == 0)
            {
                face.threadEnd = line (1.0f); face.ball = mix (0.055f, 0.30f, std::sqrt (clamp01 (p.gathered))); as (Mat::snow, Part::thread); Xf x; x.t = face.threadEnd - V3 { 0, face.ball * 0.4f, 0 }; const float r = face.ball;
                b.ball (54, 40, x, { r, r, r }, [] (V3 q) { return 0.72f + 0.55f * fbm (q * 2.3f + V3 { 4, 7, 2 }, 4) - 0.16f * smooth (0.35f, 0.10f, cell (q * 4.0f).first); });
            }
        }
        return m;
    }
}
