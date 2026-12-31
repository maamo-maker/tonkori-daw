#pragma once

#include "CreaturePainter.h"

/*  The cuttlefish itself, in three dimensions: Sepia's window is this animal. Standard C++ only, no JUCE.

    A young one, large-headed and large-eyed. The plan and the details are the animal's, from its published descriptions (Sepia
    officinalis): a broad flat mantle, an oval with a small peak over the head; a fin like a skirt all the way round it, in which
    waves run; a head almost as broad, with an eye on each side whose pupil is a W; eight short arms held together before it like
    a snout, the upper pair raised when it wants to be seen; a funnel under the head; and skin that it can raise into points
    where it wants to look like stone or weed. Every surface is made here from formulas; no model, scan or picture of anyone's
    is used.

    Space: x forward, to the arms; y up; z to its left hand. Its middle is near x = 0. */

namespace tonkori::fx::sepia3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { mantle, fin, head, eye, lid, arm, sucker, point, funnel };
    enum class Part : std::uint8_t { none, mantle, fins, eyes, head, arms, funnel, grass };

    struct Pose
    {
        float show = 0.0f;                          // -1 lying low, its skin raised in points; 1 its arms and fins spread
        float round = 0.0f;                         // where in the slow wave of its fins, 0 to 1
        float shut = 0.0f;                          // the eyes
        float gazeX = 0.0f, gazeY = 0.0f;           // where it looks, -1 to 1
        float awe = 0.4f;                           // how wide its pupils are, 0 to 1
    };

    struct Face { V3 tips[8], eyes[2], eyeOut[2], fins[10], flank[8], crest[3], funnel, funnelOut, heart; };

    inline constexpr float tail = -2.75f, collar = 1.02f, floorAt = -1.95f;
    /** The mantle's half width and half height at a place along it (0 its tail, 1 its open end). */
    inline float broad (float t) noexcept { return 1.42f * std::pow (std::sin (0.5f * pi * std::min (1.0f, 0.03f + t / 0.66f)), 0.66f) * (1.0f - 0.20f * smooth (0.62f, 1.0f, t)); }
    inline float high (float t) noexcept { return 0.74f * std::pow (std::sin (0.5f * pi * std::min (1.0f, 0.03f + t / 0.60f)), 0.80f) * (1.0f - 0.10f * smooth (0.60f, 1.0f, t)); }
    inline V3 mantleAt (float t, float th) noexcept
    {
        // (rounder above than below, and full at the sides)
        const float c = std::cos (th), s = std::sin (th), w = broad (t), h = high (t), side = (s < 0 ? -1.0f : 1.0f) * std::pow (std::abs (s), 0.86f), up = c > 0 ? std::pow (c, 1.06f) : -0.66f * std::pow (-c, 0.80f);
        return { mix (tail, collar, t) + 0.30f * smooth (0.86f, 1.0f, t) * smooth (0.72f, 1.0f, c), h * up + 0.10f * std::sin (pi * t), w * side };
    }

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f)
    {
        Mesh m; Builder b (m, fineness); const float beat = 2.0f * pi * p.round, spread = std::max (0.0f, p.show), low = std::max (0.0f, -p.show);
        auto as = [&b] (Mat q, Part w, int index = 0) { b.mat = (std::uint8_t) q; b.part = (std::uint8_t) w; b.index = (std::uint8_t) index; };
        auto frame = [] (V3 d, V3 at) { Xf x; x.cx = d; x.cz = unit (cross (d, { 0, 1, 0 })); x.cy = cross (x.cz, d); x.t = at; return x; };
        const float rough = 0.25f + 0.75f * low - 0.25f * spread;

        // ---- the mantle: its rim turned in, a small peak over the head
        as (Mat::mantle, Part::mantle);
        b.surface (132, 104, true, [&] (float u, float v, Vertex& q)
        {
            const float th = 2.0f * pi * u, t = std::min (1.0f, v / 0.93f), lip = std::max (0.0f, (v - 0.93f) / 0.07f); V3 at = mantleAt (t, th); q.rest = at;
            const float c = std::cos (th); const V3 out = unit (V3 { 0, std::cos (th) * 1.4f, std::sin (th) }); at = at + out * ((0.020f + 0.030f * rough) * (fbm (at * 2.1f + V3 { 5, 2, 8 }, 3) - 0.5f) + 0.016f * std::sin (beat) * std::sin (pi * t));
            // a low ridge down each side of its back, where the points stand
            at = at + out * (0.035f * std::exp (-std::pow ((std::abs (at.z) - 0.62f * broad (t)) / 0.16f, 2.0f)) * (c > 0 ? 1.0f : 0.0f) * smooth (0.05f, 0.25f, t));
            if (lip > 0) { const float a = lip * pi; at = at + V3 { 0.050f * std::sin (a), 0, 0 } - out * (0.060f * (1.0f - std::cos (a))); }
            return at;
        });
        for (int k = 0; k < 8; ++k) face.flank[k] = mantleAt (0.46f + 0.09f * (float) (k / 2), (k & 1 ? -0.36f : 0.36f) * pi);
        face.heart = { -0.6f, 0.0f, 0.0f };

        // ---- the fin, round it like a skirt; waves run in it from front to back
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; as (Mat::fin, Part::fins, k);
            auto fin = [&, side] (float s, float v)             // s: along, tail 0 to front 1; v: out
            {
                const float t = 0.005f + 0.975f * s, wide = (0.74f + 0.14f * spread - 0.10f * low) * std::pow (std::max (0.0f, std::sin (pi * std::min (1.0f, 0.045f + 0.955f * s))), 0.42f) * (1.0f - 0.30f * smooth (0.70f, 0.90f, s)) * smooth (1.0f, 0.88f, s); const V3 root = mantleAt (t, side * 0.505f * pi), in = mantleAt (t, side * 0.40f * pi);
                V3 way { -0.62f * smooth (0.22f, 0.0f, s) + 0.10f * smooth (0.7f, 1.0f, s), 0, side }; way = unit (way); const float wave = std::sin (beat + 13.5f * s + (side > 0 ? 0.0f : 0.9f)); const V3 at = root + (in - root) * (0.10f * (1.0f - v));
                return at + way * (wide * v * (1.0f - 0.05f * wave * v)) + V3 { 0, (0.21f + 0.08f * spread) * v * std::sqrt (v) * wave - 0.06f * v * v * (0.3f + low), 0 };
            };
            b.surface (18, 150, true, [&] (float u, float n, Vertex& q)
            {
                const float th = 2.0f * pi * u, v = 0.5f - 0.5f * std::cos (th), over_ = std::sin (th); const V3 at = fin (n, v), aside = fin (std::min (1.0f, n + 0.01f), v) - fin (std::max (0.0f, n - 0.01f), v), out = fin (n, std::min (1.0f, v + 0.02f)) - fin (n, std::max (0.0f, v - 0.02f)); V3 up = unit (cross (aside, out)); if (up.y < 0) up = -up;
                q.rest = { v, n, over_ }; return at + up * (over_ * (0.052f * (1.0f - 0.80f * v) + 0.004f));
            });
            for (int j = 0; j < 5; ++j) face.fins[k * 5 + j] = fin (0.14f + 0.18f * (float) j, 0.70f);
        }

        // ---- the head, and in it the eyes, with their lids
        const V3 middle { 1.62f, 0.10f, 0.0f }, eyeWay { 0.56f, 0.30f, 0.78f }; constexpr float eyeSize = 0.50f;
        auto eyeAt = [&] (float side) { return middle + V3 { 0.24f, 0.18f, side * 0.62f }; }; auto outOf = [&] (float side) { return unit (V3 { eyeWay.x, eyeWay.y, side * eyeWay.z }); };
        as (Mat::head, Part::head);
        b.surface (96, 72, true, [&] (float u, float v, Vertex& q)
        {
            const float th = 2.0f * pi * u, ph = pi * v; const V3 d { -std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) }; q.rest = d; V3 at = middle + d * V3 { 0.98f, d.y > 0 ? 0.66f : 0.60f, 1.08f };
            for (float side : { -1.0f, 1.0f }) { const float e = length (at - (eyeAt (side) + outOf (side) * (0.72f * eyeSize))); at = at + d * (0.13f * std::exp (-std::pow ((e - 0.60f) / 0.15f, 2.0f)) - 0.16f * smooth (0.50f, 0.18f, e)); }
            return at + d * (0.030f * rough * (fbm (d * 3.4f + V3 { 1, 6, 2 }, 3) - 0.5f));
        });
        b.ball (64, 40, [] { Xf x; x.t = { 0.86f, 0.03f, 0.0f }; return x; }(), { 0.92f, 0.60f, 1.02f }, [] (V3) { return 1.0f; });       // (its neck: the mantle lies loose over it)
        face.crest[0] = middle + V3 { -0.05f, 0.67f, 0.0f }; face.crest[1] = middle + V3 { 0.25f, 0.62f, 0.12f }; face.crest[2] = middle + V3 { 0.25f, 0.62f, -0.12f };
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; const V3 out = outOf (side), look = unit (out + V3 { 0, 0.20f * p.gazeY, 0 } + unit (cross (out, { 0, 1, 0 })) * (-0.24f * p.gazeX));
            const Xf x = frame (look, eyeAt (side)), y = frame (out, eyeAt (side)); as (Mat::eye, Part::eyes, k); b.ball (76, 54, x, V3 { 0.98f, 1.0f, 1.0f } * eyeSize, [] (V3) { return 1.0f; }); face.eyes[k] = x.t; face.eyeOut[k] = x.cx;
            as (Mat::lid, Part::eyes, k);
            for (int half = 0; half < 2; ++half)
                b.surface (44, 18, false, [&] (float u, float v, Vertex& q)
                {
                    // (the upper lid lies over the eye like a brow, and lower when it hides)
                    const float a = (u - 0.5f) * pi * 1.12f, bow = std::cos (a * 0.74f), el = half == 0 ? 0.5f * pi - v * mix ((0.86f + 0.16f * low - 0.14f * spread) * bow, 1.80f, p.shut) : -0.5f * pi + v * mix ((0.40f + 0.12f * low) * bow, 1.36f, p.shut); const V3 d { std::cos (el) * std::cos (a), std::sin (el), std::cos (el) * std::sin (a) };
                    q.rest = { v, a, (float) half }; return y.point (d * (eyeSize * (1.055f + 0.035f * smooth (0.78f, 1.0f, v))));
                });
        }

        // ---- points of raised skin: over the eyes, and down both ridges of its back
        as (Mat::point, Part::mantle);
        auto raise = [&] (V3 at, V3 up, V3 lean, float size)
        {
            const float tall = size * (0.30f + 1.2f * rough); const V3 way = unit (up + lean * 0.35f), aside = unit (cross (way, V3 { 0.3f, 0.1f, 1.0f })), a = cross (aside, way);
            b.surface (14, 12, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, r = size * 0.64f * std::pow (1.0f - v, 1.25f) * (1.0f + 0.25f * std::sin (3.0f * th + at.x * 9.0f)) + 0.003f * (1.0f - v); q.rest = { v, std::cos (th), std::sin (th) }; return at - way * (size * 0.12f) + way * (tall * v) + lean * (tall * 0.25f * v * v) + (a * std::cos (th) + aside * std::sin (th)) * r; });
        };
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f;
            for (int j = 0; j < 9; ++j) { const float t = 0.14f + 0.093f * (float) j, th = side * (0.215f + 0.015f * (float) (j & 1)) * pi; const V3 at = mantleAt (t, th); raise (at, unit (V3 { 0, 0.85f, side * 0.5f }), V3 { -1, 0, 0 }, 0.085f + 0.045f * hash (j, k, 3)); }
            b.part = (std::uint8_t) Part::head; for (int j = 0; j < 3; ++j) { const V3 out = outOf (side), at = eyeAt (side) + unit (V3 { -0.55f + 0.42f * (float) j, 0.95f, side * 0.42f }) * (eyeSize * 1.10f); raise (at, unit (V3 { -0.15f, 1.0f, side * 0.35f }), V3 { -0.6f, 0, 0 } + out * 0.2f, 0.075f + 0.025f * (float) (j == 1)); }
            b.part = (std::uint8_t) Part::mantle;
        }

        // ---- the funnel: under the head
        {
            const V3 on { 1.34f, -0.50f, 0.0f }, out = unit (V3 { 0.90f, -0.44f, 0.0f }); const Xf x = frame (out, on); as (Mat::funnel, Part::funnel);
            b.surface (40, 30, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, h = std::min (1.0f, v / 0.62f), t = std::max (0.0f, (v - 0.62f) / 0.38f), lip = 0.040f, r = mix (0.36f, 0.165f, smooth (0.0f, 1.0f, h)) - lip * (1.0f - std::cos (t * pi)), z = -0.14f + 0.66f * h + lip * std::sin (t * pi); q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ z, std::cos (th) * r * 0.86f, std::sin (th) * r * 1.16f }); });
            face.funnel = x.point ({ 0.54f, 0, 0 }); face.funnelOut = out;
        }

        // ---- the arms: eight, close together before its face; the upper pair raised when it shows itself
        const V3 crown { 2.32f, -0.06f, 0.0f };
        for (int k = 0; k < 8; ++k)
        {
            const float a = ((float) k + 0.5f) * pi * 0.25f; const V3 radial { 0, std::cos (a) * 0.86f, std::sin (a) }, around = unit (V3 { 0, -std::sin (a), std::cos (a) }); const float upper = std::cos (a), length_ = (upper > 0.8f ? 1.45f : (upper < -0.8f ? 1.75f : 1.60f)) * (1.0f + 0.10f * spread); const bool first = upper > 0.8f;
            static constexpr int steps = 44; V3 path[steps + 1]; path[0] = crown + radial * 0.36f - V3 { 0.16f, 0, 0 };
            for (int i = 0; i < steps; ++i)
            {
                // resting they droop and lie together; showing they spread, and the first pair stands up and curls back
                const float s = ((float) i + 0.5f) / (float) steps, together = 0.12f - 0.34f * s, apart = 0.34f + 0.55f * s, w = mix (together, apart, 0.10f + 0.80f * spread), sway = 0.10f * s * std::sin (beat + 0.8f * (float) k);
                float pitch = mix (-0.10f - 0.62f * s + 0.25f * s * s - 0.10f * low, 0.10f - 0.75f * s + 0.85f * s * s, spread); if (first) pitch = mix (pitch + 0.28f - 0.30f * low, 0.55f + 1.35f * s, spread);
                V3 go = V3 { std::cos (pitch), std::sin (pitch), 0 } * std::cos (w) + radial * std::sin (w) + around * sway; path[i + 1] = path[i] + unit (go) * (length_ / (float) steps);
            }
            auto line = [&] (float s) { const float f = clamp01 (s) * (float) steps; const int i = std::min (steps - 1, (int) f); return mix (path[i], path[i + 1], f - (float) i); };
            auto wide = [] (float s) { return 0.205f * std::pow (1.0f - s, 0.70f) + 0.014f; };
            as (Mat::arm, Part::arms, k); b.tube (26, 60, around, line, [&] (float s) { return wide (s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 26.0f))); }); face.tips[k] = line (0.62f);
            for (int j = 0; j < 14; ++j)
            {
                const float s = 0.16f + 0.056f * (float) j; const V3 on = line (s), along = unit (line (s + 0.02f) - line (s - 0.02f)), side = unit (cross (along, radial)), in = unit (cross (side, along)) * (dot (cross (side, along), radial) > 0 ? -1.0f : 1.0f);
                for (float w : { -1.0f, 1.0f }) { const V3 up = unit (in + side * (0.52f * w)); const float r = wide (s) * 0.30f; as (Mat::sucker, Part::arms, k); Xf x; x.cx = up; x.cz = unit (cross (up, along)); x.cy = cross (x.cz, up); x.t = on + up * (wide (s) * 0.93f); b.ball (10, 8, x, { r * 0.62f, r, r }, [] (V3) { return 1.0f; }); }
            }
        }
        return m;
    }
}
