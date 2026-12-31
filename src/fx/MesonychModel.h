#pragma once

#include "CreaturePainter.h"

/*  The colossal squid itself, in three dimensions: Mesonych's window is this animal. Standard C++ only, no JUCE.

    A young one, and a friendly one: clear as glass, with pearly eyes. The plan and the details are the animal's, from its
    published descriptions (Mesonychoteuthis hamiltoni): a wide mantle like a barrel drawn to a point; at its end two broad
    fins that make a heart; eyes larger than any other animal's, with two light organs under each, a crescent with a small
    one in its hollow; eight arms with suckers at their roots and tips and hooks in hoods between; two tentacles whose clubs
    carry hooks that swivel; a black beak where the arms meet; a funnel under the head. Through the skin: the long gland of
    its gut, coppery; two feathered gills; the pen along its back. Every surface is made here from formulas; no model, scan or
    picture of anyone's is used.

    Space: x forward, to the arms; y up; z to its left hand. Its middle is near x = 0. */

namespace tonkori::fx::mesonych3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { mantle, fin, head, eye, lid, lamp, arm, sucker, hood, hook, tentacle, beak, funnel, gland, gill, pen, gut };
    enum class Part : std::uint8_t { none, mantle, fins, eyes, lamps, arms, clubs, beak, funnel };

    struct Pose
    {
        float open = 0.0f;                          // 0 its arms trail together, 1 they reach out
        float round = 0.0f;                         // where in the slow wave of its fins, 0 to 1
        float shut = 0.0f;                          // the eyes
        float gazeX = 0.0f, gazeY = 0.0f;           // where it looks, -1 to 1
    };

    struct Face { V3 tips[8], clubs[2], eyes[2], eyeOut[2], lamps[2], finTip[2], back[5], beak, funnel, funnelOut, gland, heart; };

    /** The mantle's half width at a place along it (0 its tip, 1 its open end). */
    inline float girth (float t) noexcept { return t < 0.70f ? 1.06f * std::pow (std::sin (0.5f * pi * std::min (1.0f, t / 0.70f)), 0.80f) : 1.06f - 0.17f * smooth (0.70f, 1.0f, t); }
    inline constexpr float tail = -2.35f, collar = 0.92f, large = 1.30f;        // large: its head's size, beside a grown one's
    inline V3 mantleAt (float t, float th) noexcept { const float r = girth (t); return { mix (tail, collar, t), r * std::cos (th) * 0.96f + 0.05f * std::sin (pi * t), r * std::sin (th) }; }

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f)
    {
        Mesh m; Builder b (m, fineness); const float beat = 2.0f * pi * p.round;
        auto as = [&b] (Mat q, Part w, int index = 0) { b.mat = (std::uint8_t) q; b.part = (std::uint8_t) w; b.index = (std::uint8_t) index; };

        // ---- the mantle: a barrel drawn to a point, its rim turned in
        as (Mat::mantle, Part::mantle);
        b.surface (104, 96, true, [&] (float u, float v, Vertex& q)
        {
            const float th = 2.0f * pi * u, t = std::min (1.0f, v / 0.94f), lip = std::max (0.0f, (v - 0.94f) / 0.06f); V3 at = mantleAt (t, th); q.rest = at;
            const float swell = 0.018f * std::sin (beat) * std::sin (pi * t) + 0.020f * (fbm (at * 1.3f + V3 { 5, 2, 8 }, 2) - 0.5f); const V3 out { 0, std::cos (th), std::sin (th) };
            at = at + out * swell; if (lip > 0) { const float a = lip * pi; at = at + V3 { 0.055f * std::sin (a), 0, 0 } - out * (0.055f * (1.0f - std::cos (a))); }
            return at;
        });
        for (int k = 0; k < 5; ++k) face.back[k] = mantleAt (0.42f + 0.11f * (float) k, 0.0f);
        face.heart = { -0.6f, 0.0f, 0.0f };

        // ---- the fins: broad, round, and together a heart; a wave runs along them
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; as (Mat::fin, Part::fins, k);
            auto fin = [&, side] (float v, float c, float s)
            {
                const float t = (v - 0.45f) / 0.55f, wide = v < 0.45f ? mix (0.80f, 1.06f, smooth (0.0f, 1.0f, v / 0.45f)) : 1.06f * std::sqrt (std::max (0.0f, 1.0f - std::pow (t, 2.2f))), along = c * wide;
                const float x = -1.66f - 0.42f * v + along * (1.0f + 0.10f * v) - 0.10f * c * c, root = girth (clamp01 ((x - tail) / (collar - tail)));
                const float wave = (0.16f + 0.34f * v) * v * std::sin (beat - 2.4f * along) + 0.10f * v, lift = 0.22f + 0.30f * v + wave, thick = 0.075f * (1.0f - 0.8f * v) * std::sqrt (std::max (0.0f, 1.0f - c * c * 0.985f)) + 0.004f;
                return V3 { x, root * 0.36f * (1.0f - v) + lift + s * thick, side * (root * 0.86f * (1.0f - 0.5f * v) + 1.62f * v) };
            };
            b.surface (60, 40, true, [&] (float u, float n, Vertex& q) { const float th = 2.0f * pi * u, v = std::sin (0.5f * pi * n); q.rest = { v, std::cos (th), std::sin (th) }; return fin (v, std::cos (th), std::sin (th)); });
            face.finTip[k] = fin (0.72f, 0.0f, 0.0f);
        }

        // ---- the head, and in it the eyes, with their lids and light organs
        const V3 middle { 1.46f, 0.04f, 0.0f }, eyeWay { 0.72f, 0.30f, 0.64f };
        auto eyeAt = [&] (float side) { return middle + unit (V3 { eyeWay.x, eyeWay.y, side * eyeWay.z }) * (0.42f * large); };
        as (Mat::head, Part::mantle);
        b.surface (92, 64, true, [&] (float u, float v, Vertex& q)
        {
            const float th = 2.0f * pi * u, ph = pi * v; const V3 d { -std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) }; q.rest = d; V3 at = middle + d * V3 { 0.80f, 0.74f, 0.80f } * large;
            for (float side : { -1.0f, 1.0f }) { const float e = length (at - (eyeAt (side) + unit (V3 { eyeWay.x, eyeWay.y, side * eyeWay.z }) * (0.36f * large))) / large; at = at + d * (large * (0.075f * std::exp (-std::pow ((e - 0.50f) / 0.10f, 2.0f)) - 0.12f * smooth (0.42f, 0.15f, e))); }
            return at;
        });
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; const V3 out = unit (V3 { eyeWay.x, eyeWay.y, side * eyeWay.z }), look = unit (out + V3 { 0, 0.22f * p.gazeY, 0 } + unit (cross (out, { 0, 1, 0 })) * (-0.26f * p.gazeX));
            auto frame = [] (V3 d, V3 at) { Xf x; x.cx = d; x.cz = unit (cross (d, { 0, 1, 0 })); x.cy = cross (x.cz, d); x.t = at; return x; };
            const Xf x = frame (look, eyeAt (side)), y = frame (out, eyeAt (side)); as (Mat::eye, Part::eyes, k); b.ball (68, 48, x, V3 { 0.475f, 0.520f, 0.505f } * large, [] (V3) { return 1.0f; });
            face.eyes[k] = x.t; face.eyeOut[k] = x.cx;
            as (Mat::lid, Part::eyes, k);
            for (int half = 0; half < 2; ++half)
                b.surface (40, 16, false, [&] (float u, float v, Vertex& q)
                {
                    const float a = (u - 0.5f) * pi * 1.10f, bow = std::cos (a * 0.72f), el = half == 0 ? 0.5f * pi - v * mix (0.60f * bow, 1.86f, p.shut) : -0.5f * pi + v * mix (0.20f * bow, 1.32f, p.shut); const V3 d { std::cos (el) * std::cos (a), std::sin (el), std::cos (el) * std::sin (a) };
                    q.rest = { v, a, (float) half }; return y.point (d * V3 { 0.500f, 0.545f, 0.530f } * large * (1.0f + 0.03f * smooth (0.80f, 1.0f, v)));
                });
            // under it a crescent of light, and a small one in its hollow
            as (Mat::lamp, Part::lamps, k);
            b.tube (18, 40, y.cx, [&] (float s) { const float a = mix (-2.62f, -0.52f, s); return y.point (V3 { 0.20f, 0.555f * std::sin (a), 0.555f * std::cos (a) } * large); }, [] (float s) { return 0.012f + 0.066f * std::sqrt (std::max (0.0f, std::sin (pi * clamp01 (s)))) * (1.0f - std::pow (std::abs (2.0f * s - 1.0f), 8.0f)); });
            { Xf z = y; z.t = y.point (V3 { 0.31f, -0.475f, 0.0f } * large); b.ball (18, 12, z, { 0.035f, 0.035f, 0.080f }, [] (V3) { return 1.0f; }); }
            face.lamps[k] = y.point (V3 { 0.26f, -0.56f, 0.0f } * large);
        }

        // ---- the funnel: under the head, a short soft pipe
        {
            const V3 on { 0.90f, -0.80f, 0.0f }, out = unit (V3 { 0.80f, -0.60f, 0.0f }); Xf x; x.cx = out; x.cz = unit (cross (out, { 0, 1, 0 })); x.cy = cross (x.cz, out); x.t = on; as (Mat::funnel, Part::funnel);
            b.surface (40, 30, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, h = std::min (1.0f, v / 0.62f), t = std::max (0.0f, (v - 0.62f) / 0.38f), lip = 0.042f, r = mix (0.34f, 0.165f, smooth (0.0f, 1.0f, h)) - lip * (1.0f - std::cos (t * pi)), z = -0.16f + 0.60f * h + lip * std::sin (t * pi); q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ z, std::cos (th) * r, std::sin (th) * r * 1.12f }); });
            face.funnel = x.point ({ 0.46f, 0, 0 }); face.funnelOut = out;
        }

        // ---- the arms: eight round the beak, suckers at root and tip, hooks in hoods between
        const V3 crown { 2.16f, -0.46f, 0.0f };
        auto claw = [&] (V3 at, V3 up, V3 lean, float size, Mat mat)
        {
            // a curved claw standing on `at`, bent toward `lean`
            as (mat, (Part) b.part, b.index); b.tube (10, 12, unit (cross (up, lean)), [=] (float s) { const float a = 1.9f * s; return at + (up * std::sin (a) + lean * (1.0f - std::cos (a))) * (size * 0.62f); }, [=] (float s) { return size * 0.17f * (1.0f - 0.94f * s) + 0.001f; });
        };
        for (int k = 0; k < 8; ++k)
        {
            const float a = ((float) k + 0.5f) * pi * 0.25f; const V3 radial { 0, std::cos (a), std::sin (a) }, around { 0, -std::sin (a), std::cos (a) }; const float upper = std::cos (a), length_ = 1.60f + 0.25f * (1.0f - upper);
            static constexpr int steps = 40; V3 path[steps + 1]; path[0] = crown + radial * 0.34f - V3 { 0.10f, 0, 0 };
            for (int i = 0; i < steps; ++i)
            {
                const float s = ((float) i + 0.5f) / (float) steps, rest = 0.34f + 0.35f * s - 1.05f * s * s + 1.9f * s * s * s * s, wide = 0.95f + 0.75f * s - 0.3f * s * s + 0.9f * s * s * s * s, w = mix (rest, wide, p.open * (1.0f - 0.60f * std::max (0.0f, upper))) + 0.10f * s * std::sin (beat + 0.9f * (float) k);
                V3 go = V3 { 0.88f, -0.47f, 0 } * std::cos (w) + radial * std::sin (w) + around * (0.16f * s * std::sin (beat + 1.7f * (float) k + 2.0f * s)); go.y -= 0.34f * s * (1.0f - s); path[i + 1] = path[i] + unit (go) * (length_ / (float) steps);
            }
            auto line = [&] (float s) { const float f = clamp01 (s) * (float) steps; const int i = std::min (steps - 1, (int) f); return mix (path[i], path[i + 1], f - (float) i); };
            auto wide = [] (float s) { return 0.150f * std::pow (1.0f - s, 0.72f) + 0.016f; };
            as (Mat::arm, Part::arms, k); b.tube (22, 56, around, line, [&] (float s) { return wide (s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 24.0f))); });
            face.tips[k] = line (0.96f);
            for (int j = 0; j < 17; ++j)
            {
                const float s = 0.10f + 0.052f * (float) j; const V3 on = line (s), down = unit (line (s + 0.02f) - line (s - 0.02f)), side = unit (cross (down, radial)), in = unit (cross (side, down)) * (dot (cross (side, down), radial) > 0 ? -1.0f : 1.0f); const bool hooked = j >= 5 && j <= 11;
                for (float w : { -1.0f, 1.0f })
                {
                    const V3 up = unit (in + side * (0.55f * w)), at = on + up * (wide (s) * 0.94f); const float r = wide (s) * 0.36f;
                    if (! hooked) { as (Mat::sucker, Part::arms, k); Xf x; x.cx = up; x.cz = unit (cross (up, down)); x.cy = cross (x.cz, up); x.t = at; b.ball (12, 8, x, { r * 0.55f, r, r }, [] (V3) { return 1.0f; }); }
                    else { as (Mat::hood, Part::arms, k); Xf x; x.cx = up; x.cz = unit (cross (up, down)); x.cy = cross (x.cz, up); x.t = at; b.ball (12, 8, x, { r * 0.85f, r * 1.15f, r }, [] (V3) { return 1.0f; }); claw (at + up * (r * 0.35f), up, -down, 0.150f, Mat::hook); }
                }
            }
        }

        // ---- the two tentacles: long, and at their ends the clubs, whose hooks swivel
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; const V3 from = crown + V3 { -0.05f, -0.16f, side * 0.30f };
            auto line = [&, side, from] (float s) { const float o = p.open, w = std::sin (beat + 1.3f * (float) k - 3.0f * s); const V3 small { 0, 0.09f * w * s, 0.07f * w * s };
                // (one is held up before it, the other hangs under it: so neither is ever before its face)
                if (side < 0) return from + V3 { 1.90f * s - 0.95f * s * s + 0.10f * o * s, -2.60f * s + 0.95f * s * s + 0.25f * s * s * s - 0.10f * o * s, -(0.35f * s + 1.55f * s * s + 0.20f * o * s) } + small;
                return from + V3 { 3.05f * s - 0.70f * s * s + 0.25f * o * s, -1.35f * s * (1.0f - 0.55f * s) + 1.85f * s * s * s + 0.18f * o * s, 0.55f * s + 0.75f * s * s + 0.30f * o * s } + small; };
            auto wide = [] (float s) { return 0.062f + 0.115f * std::exp (-std::pow ((s - 0.885f) / 0.075f, 2.0f)) + 0.05f * (1.0f - smooth (0.0f, 0.12f, s)); };
            as (Mat::tentacle, Part::clubs, k); b.tube (20, 110, { 0, 0.3f, side }, line, [&] (float s) { return wide (s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 60.0f))); });
            face.clubs[k] = line (0.885f);
            for (int j = 0; j < 7; ++j)
            {
                const float s = 0.795f + 0.028f * (float) j; const V3 on = line (s), down = unit (line (s + 0.01f) - line (s - 0.01f)), in = unit (cross (down, { 0, -0.35f, side })), across = unit (cross (in, down));
                for (float w : { -1.0f, 1.0f })
                {
                    const V3 up = unit (in * -side + across * (0.62f * w)), at = on + up * (wide (s) * 0.95f); const float turn = beat * w + 0.7f * (float) j; const V3 a1 = unit (cross (up, down)), a2 = cross (a1, up);
                    as (Mat::hood, Part::clubs, k); Xf x; x.cx = up; x.cz = a1; x.cy = a2; x.t = at; b.ball (12, 8, x, { 0.045f, 0.058f, 0.058f }, [] (V3) { return 1.0f; }); claw (at + up * 0.02f, up, a1 * std::cos (turn) + a2 * std::sin (turn), 0.185f, Mat::hook);
                }
            }
        }

        // ---- the beak, where the arms meet
        as (Mat::beak, Part::beak);
        for (float up : { 1.0f, -1.0f }) b.surface (28, 20, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, r = 0.17f * std::pow (1.0f - v, 0.7f); q.rest = { v, std::cos (th), std::sin (th) }; return crown + V3 { 0.02f + 0.30f * v, up * (0.055f + 0.055f * (1.0f - v)) + r * 0.62f * std::cos (th) - up * 0.10f * v * v, r * std::sin (th) }; });
        face.beak = crown + V3 { 0.26f, 0, 0 };

        // ---- what shows through: the long gland, the gut, the gills, the pen
        as (Mat::gland, Part::mantle);
        b.surface (44, 48, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, r = 0.300f * std::pow (std::sin (pi * std::min (0.999f, 0.02f + 0.98f * v)), 0.60f) * (1.0f - 0.30f * v); q.rest = { v, std::cos (th), std::sin (th) }; return V3 { mix (0.66f, -0.86f, v), 0.10f - 0.10f * v + r * std::cos (th), r * std::sin (th) }; });
        face.gland = { -0.1f, 0.05f, 0.0f };
        as (Mat::gut, Part::mantle);
        b.ball (32, 24, [] { Xf x; x.t = { -1.02f, -0.14f, 0.06f }; return x; }(), { 0.32f, 0.21f, 0.24f }, [] (V3 q) { return 0.9f + 0.25f * fbm (q * 2.2f + V3 { 3, 3, 1 }, 3); });
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; as (Mat::gill, Part::mantle, k);
            b.surface (30, 40, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, w = 0.27f * std::pow (std::sin (pi * std::min (0.998f, 0.03f + 0.97f * v)), 0.7f); q.rest = { v, std::cos (th), std::sin (th) }; return V3 { mix (0.40f, -0.86f, v), -0.30f + 0.18f * v + w * std::cos (th) * 0.95f, side * (0.60f - 0.10f * v + 0.05f * std::sin (th)) }; });
        }
        as (Mat::pen, Part::mantle);
        b.tube (12, 70, { 0, 0, 1 }, [] (float s) { const float t = mix (0.03f, 0.985f, s); return mantleAt (t, 0.0f) - V3 { 0, 0.075f + 0.02f * t, 0 }; }, [] (float s) { return 0.020f + 0.030f * std::sin (pi * clamp01 (s)); });
        return m;
    }
}
