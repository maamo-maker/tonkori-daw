#pragma once

#include "CreaturePainter.h"

/*  The octopus itself, in three dimensions: Eledone's window is this animal. Standard C++ only, no JUCE.

    A curled octopus, sitting on the sea bed with its arms spread before it. The plan and the details are the animal's, from its
    published descriptions (Eledone cirrhosa): a round mantle behind and above the head; two raised eyes with a bar for a pupil,
    and over each a single pointed wart; eight arms with one row of suckers each, where the common octopus has two; a web
    between the arms for the first third of them; tips that it curls when it rests; a funnel at the side of its neck. Before it
    lies a shell. Every surface is made here from formulas; no model, scan or picture of anyone's is used.

    Where an arm points is where its share of the sound is placed: far left, straight ahead, far right. The louder it is held,
    the higher the arm lifts its tip. The arms are laid out in that order, so that none ever crosses another.

    Space: x to the left of the picture; y up; the animal looks along -z, at whoever looks at it. The ground is at floorAt. */

namespace tonkori::fx::eledone3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { body, eye, lid, horn, arm, sucker, web, funnel, shell, ground };
    enum class Part : std::uint8_t { none, arm1, arm2, arm3, arm4, arm5, arm6, arm7, arm8, body, eyes, web, funnel, shell };
    inline constexpr int armsAll = 8;
    inline Part armPart (int k) noexcept { return (Part) (1 + k); }
    inline int armOf (Part p) noexcept { return p >= Part::arm1 && p <= Part::arm8 ? (int) p - 1 : -1; }

    struct Pose
    {
        std::array<float, armsAll> place {}, lift {};       // -1 left to 1 right; 0 lying flat to 1 held high
        float round = 0.0f;                                 // where in the slow stirring of its arms, 0 to 1
        float open = 0.95f;                                 // the eyes
        float gazeX = 0.0f, gazeY = 0.0f;                   // where it looks, -1 to 1
    };

    struct Face { V3 tips[armsAll], mids[armsAll], eyes[2], eyeOut[2], heart, crown, funnel, shell; float angle[armsAll] {}; };

    inline constexpr float floorAt = -1.95f, wideFan = 1.40f;                    // wideFan: how far round to the side an arm at the far left points, radians

    /** Where the arms point, so that no two lie on each other: the places asked for, kept in order and a little apart. */
    inline void spread (const Pose& p, std::array<float, armsAll>& angle, std::array<int, armsAll>& order) noexcept
    {
        for (int k = 0; k < armsAll; ++k) order[(size_t) k] = k;
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return p.place[(size_t) a] < p.place[(size_t) b]; });
        static constexpr float least = 0.235f; std::array<float, armsAll> a; for (int i = 0; i < armsAll; ++i) a[(size_t) i] = p.place[(size_t) order[(size_t) i]] * wideFan;
        for (int turn = 0; turn < 60; ++turn)
        {
            for (int i = 0; i + 1 < armsAll; ++i) if (const float short_ = least - (a[(size_t) i + 1] - a[(size_t) i]); short_ > 0) { a[(size_t) i] -= 0.5f * short_; a[(size_t) i + 1] += 0.5f * short_; }
            a[0] = std::max (a[0], -wideFan - 0.06f); a[7] = std::min (a[7], wideFan + 0.06f);
        }
        for (int i = 0; i < armsAll; ++i) angle[(size_t) order[(size_t) i]] = a[(size_t) i];
    }

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f, bool ground = true)
    {
        Mesh m; Builder b (m, fineness); const float beat = 2.0f * pi * p.round;
        auto as = [&b] (Mat q, Part w, int index = 0) { b.mat = (std::uint8_t) q; b.part = (std::uint8_t) w; b.index = (std::uint8_t) index; };
        const float breath = 0.5f + 0.5f * std::sin (beat);

        // ---- head and mantle: one skin, along a line that rises from the ring of arms and leans back
        static constexpr float knots[8][5] { { 0.00f, -1.42f, 0.10f, 0.62f, 1.00f }, { 0.15f, -1.12f, 0.04f, 0.74f, 1.04f }, { 0.32f, -0.72f, 0.00f, 0.74f, 1.12f }, { 0.46f, -0.36f, 0.14f, 0.66f, 1.08f }, { 0.58f, 0.02f, 0.42f, 0.82f, 1.05f }, { 0.74f, 0.52f, 0.82f, 1.04f, 1.03f }, { 0.88f, 0.98f, 1.14f, 0.80f, 1.00f }, { 1.00f, 1.32f, 1.36f, 0.02f, 1.00f } };
        auto along = [] (float v, int which)
        {
            int i = 0; while (i < 6 && v > knots[i + 1][0]) ++i; const auto at = [&] (int q) { return knots[std::max (0, std::min (7, q))][which]; }; const float t = clamp01 ((v - knots[i][0]) / (knots[i + 1][0] - knots[i][0]));
            const float a = at (i - 1), c = at (i), d = at (i + 1), e = at (i + 2); return 0.5f * (2 * c + (d - a) * t + (2 * a - 5 * c + 4 * d - e) * t * t + (3 * c - a - 3 * d + e) * t * t * t);
        };
        auto thick = [&] (float v) { return v > 0.74f ? 1.04f * std::sqrt (std::max (0.0f, 1.0f - std::pow ((v - 0.74f) / 0.26f, 2.0f))) : along (v, 3); };
        const V3 eyeAt[2] { { -0.50f, -0.50f, -0.42f }, { 0.50f, -0.50f, -0.42f } }; const V3 eyeWay[2] { unit (V3 { -0.46f, 0.30f, -0.90f }), unit (V3 { 0.46f, 0.30f, -0.90f }) };
        as (Mat::body, Part::body);
        b.surface (120, 128, true, [&] (float u, float v, Vertex& q)
        {
            const float th = 2.0f * pi * u, e = 0.01f; const V3 at { 0, along (v, 1), along (v, 2) }, way = unit (V3 { 0, along (std::min (1.0f, v + e), 1) - along (std::max (0.0f, v - e), 1), along (std::min (1.0f, v + e), 2) - along (std::max (0.0f, v - e), 2) }), back = unit (cross (V3 { 1, 0, 0 }, way));
            const float r = thick (v) * (1.0f + 0.030f * breath * smooth (0.55f, 0.75f, v)), w = along (v, 4); V3 out = V3 { 1, 0, 0 } * (std::cos (th) * w) + back * std::sin (th); V3 place = at + out * r; q.rest = { v, std::cos (th), std::sin (th) };
            const V3 dir = unit (out); place = place + dir * (0.045f * (fbm (place * 1.6f + V3 { 4, 1, 2 }, 3) - 0.5f) * smooth (1.0f, 0.9f, v));
            for (int k = 0; k < 2; ++k) { const float d = length (place - (eyeAt[k] + eyeWay[k] * 0.12f)); place = place + unit (mix (dir, eyeWay[k] + V3 { 0, 0.35f, 0 }, 0.6f)) * (0.170f * smooth (0.56f, 0.30f, d) - 0.12f * smooth (0.26f, 0.12f, d)); }
            return place;
        });
        face.heart = { 0, 0.8f, 0.6f }; face.crown = { 0, -1.25f, -0.35f };

        // ---- the eyes, high on the head; their lids; and over each a pointed wart
        for (int k = 0; k < 2; ++k)
        {
            auto frame = [] (V3 d, V3 at) { Xf x; x.cx = d; x.cz = unit (cross (d, { 0, 1, 0 })); x.cy = cross (x.cz, d); x.t = at; return x; };
            const V3 look = unit (eyeWay[k] + unit (cross (eyeWay[k], { 0, 1, 0 })) * (-0.22f * p.gazeX) + V3 { 0, 0.20f * p.gazeY, 0 }), at = eyeAt[k] + eyeWay[k] * 0.075f; const Xf x = frame (look, at), y = frame (eyeWay[k], at);
            as (Mat::eye, Part::eyes, k); b.ball (60, 44, x, { 0.345f, 0.365f, 0.375f }, [] (V3) { return 1.0f; }); face.eyes[k] = at; face.eyeOut[k] = x.cx;
            as (Mat::lid, Part::eyes, k);
            for (int half = 0; half < 2; ++half)
                b.surface (40, 16, false, [&] (float u, float v, Vertex& q)
                {
                    const float a = (u - 0.5f) * pi * 1.16f, bow = std::cos (a * 0.75f), shut = 1.0f - p.open, el = half == 0 ? 0.5f * pi - v * mix (0.62f * bow, 1.75f, shut) : -0.5f * pi + v * mix (0.62f * bow, 1.44f, shut); const V3 d { std::cos (el) * std::cos (a), std::sin (el), std::cos (el) * std::sin (a) };
                    q.rest = { v, a, (float) half }; return y.point (d * V3 { 0.374f, 0.396f, 0.406f } * (1.0f + 0.045f * smooth (0.80f, 1.0f, v)));
                });
            as (Mat::horn, Part::eyes, k); const V3 root = at + V3 { (k == 0 ? -1.0f : 1.0f) * 0.04f, 0.355f, 0.03f }, tip = V3 { (k == 0 ? -1.0f : 1.0f) * 0.13f, 0.34f, 0.06f };
            b.tube (18, 18, { 0, 0, 1 }, [&] (float s) { return root + tip * s + V3 { (k == 0 ? -1.0f : 1.0f) * 0.05f * s * s, 0, 0 }; }, [] (float s) { return 0.070f * std::pow (1.0f - s, 0.75f) * (1.0f + 0.16f * std::sin (s * 26.0f)) + 0.002f; });
        }

        // ---- the funnel: at the side of its neck
        {
            const V3 on { 0.66f, -0.98f, -0.20f }, out = unit (V3 { 0.90f, 0.06f, -0.42f }); Xf x; x.cx = out; x.cz = unit (cross (out, { 0, 1, 0 })); x.cy = cross (x.cz, out); x.t = on; as (Mat::funnel, Part::funnel);
            b.surface (36, 28, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, h = std::min (1.0f, v / 0.62f), t = std::max (0.0f, (v - 0.62f) / 0.38f), lip = 0.034f, r = mix (0.235f, 0.120f, smooth (0.0f, 1.0f, h)) - lip * (1.0f - std::cos (t * pi)), z = -0.10f + (0.50f + 0.02f * breath) * h + lip * std::sin (t * pi); q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ z, std::cos (th) * r, std::sin (th) * r }); });
            face.funnel = x.point ({ 0.40f, 0, 0 });
        }

        // ---- the arms: each from its own place in the ring, turning to where it points, lying on the ground, its end lifted and curled
        std::array<float, armsAll> angle; std::array<int, armsAll> order; spread (p, angle, order);
        static constexpr int steps = 72; std::array<std::array<V3, steps + 1>, armsAll> path; std::array<std::array<V3, steps + 1>, armsAll> up;
        auto wide = [] (float s) { return (0.245f * std::pow (1.0f - s, 0.80f) + 0.020f); };
        for (int i = 0; i < armsAll; ++i)
        {
            const int k = order[(size_t) i]; const float slot = (-1.0f + 2.0f * (float) i / (armsAll - 1)) * 1.95f, to = angle[(size_t) k], high = p.lift[(size_t) k], far_ = 4.35f + 1.75f * std::pow (std::abs (std::sin (to)), 1.5f); face.angle[k] = to;
            auto& line = path[(size_t) i]; auto& top = up[(size_t) i]; V3 at { -0.50f * std::sin (slot), -1.18f, 0.04f - 0.50f * std::cos (slot) };
            for (int j = 0; j <= steps; ++j)
            {
                const float s = (float) j / steps, sway = std::sin (beat + 1.9f * (float) k - 3.2f * s), turn = mix (slot, to, smooth (0.04f, 0.72f, s)) + 0.075f * s * sway + 0.10f * std::sin (6.5f * s + 1.7f * (float) k) * s * (1.0f - s) * 2.0f;
                const float lift = 0.16f + 0.84f * high, rise = -0.92f * (1.0f - smooth (0.02f, 0.27f, s)) + lift * (0.95f * smooth (0.46f, 0.74f, s) + 0.05f * sway * s) + (0.55f + 0.45f * high) * 5.2f * std::pow (smooth (0.66f, 1.04f, s), 1.15f);
                const V3 ahead { -std::sin (turn), 0, -std::cos (turn) }, go = ahead * std::cos (rise) + V3 { 0, 1, 0 } * std::sin (rise), over = V3 { 0, 1, 0 } * std::cos (rise) - ahead * std::sin (rise);
                line[(size_t) j] = at; top[(size_t) j] = over; if (j < steps) { at = at + go * V3 { 1.0f, 1.0f, 0.84f } * (far_ / steps); at.y = std::max (at.y, floorAt + wide (s) * 0.80f); }
            }
            auto on = [&] (float s) { const float f = clamp01 (s) * steps; const int j = std::min (steps - 1, (int) f); return mix (line[(size_t) j], line[(size_t) j + 1], f - (float) j); };
            auto above = [&] (float s) { const float f = clamp01 (s) * steps; const int j = std::min (steps - 1, (int) f); return unit (mix (top[(size_t) j], top[(size_t) j + 1], f - (float) j)); };
            // rounder above than below, where the suckers are
            as (Mat::arm, armPart (k), k);
            b.surface (26, 110, true, [&] (float u, float v, Vertex& q)
            {
                const float s = 1.0f - std::pow (1.0f - v, 1.25f), e = 0.012f, th = 2.0f * pi * u; const V3 go = unit (on (std::min (1.0f, s + e)) - on (std::max (0.0f, s - e))), o = unit (above (s) - go * dot (above (s), go)), side = cross (go, o); const float c = std::cos (th), r = wide (s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 40.0f)));
                q.rest = { s, c, std::sin (th) }; return on (s) + o * (c * r * (c > 0 ? 1.0f : 0.80f)) + side * (std::sin (th) * r * 1.04f);
            });
            // one row of suckers
            as (Mat::sucker, armPart (k), k);
            for (int j = 0; j < 34; ++j)
            {
                const float s = 0.12f + 0.86f * (1.0f - std::pow (1.0f - (float) j / 34.0f, 1.45f)), e = 0.012f, r = wide (s) * 0.62f; if (r < 0.012f) continue; const V3 go = unit (on (std::min (1.0f, s + e)) - on (std::max (0.0f, s - e))), o = unit (above (s) - go * dot (above (s), go)), side = cross (go, o); Xf x; x.cx = -o; x.cy = go; x.cz = side; x.t = on (s) - o * (wide (s) * 0.72f);
                // a cup: its rim, and the hollow in it
                b.surface (18, 12, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, a = v * pi, rr = std::sin (a) * r * (v > 0.5f ? 0.92f : 1.0f), hh = -std::cos (a) * r * 0.55f - (v > 0.62f ? smooth (0.62f, 1.0f, v) * r * 0.75f : 0.0f); q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ hh, std::cos (th) * rr, std::sin (th) * rr }); });
            }
            V3 sum; for (int j = 60; j <= steps; ++j) sum = sum + line[(size_t) j] * (1.0f / (float) (steps - 59)); face.tips[k] = sum; face.mids[k] = on (0.46f) + above (0.46f) * wide (0.46f);
        }

        // ---- the web between each arm and the next
        for (int i = 0; i + 1 < armsAll; ++i)
        {
            const auto &l = path[(size_t) i], &r = path[(size_t) i + 1]; const auto &lu = up[(size_t) i], &ru = up[(size_t) i + 1]; as (Mat::web, Part::web, i);
            auto on = [] (const std::array<V3, steps + 1>& q, float s) { const float f = clamp01 (s) * steps; const int j = std::min (steps - 1, (int) f); return mix (q[(size_t) j], q[(size_t) j + 1], f - (float) j); };
            b.surface (28, 26, false, [&] (float u, float v, Vertex& q)
            {
                // (it hangs from arm to arm in a bow, so its edge comes back towards the mouth in the middle)
                const float bow = std::sqrt (std::max (0.0f, 4.0f * u * (1.0f - u))), s = 0.02f + v * 0.52f * (1.0f - 0.40f * bow), a = wide (s); const V3 from = on (l, s), to = on (r, s); V3 across = to - from; across.y = 0; across = unit (across); V3 at = mix (from + across * (a * 0.70f) + on (lu, s) * (a * 0.45f), to - across * (a * 0.70f) + on (ru, s) * (a * 0.45f), u); at.y += bow * (0.16f * std::sin (pi * std::min (1.0f, v * 1.1f)) * (1.0f - 0.4f * v) + 0.03f) + 0.024f * std::sin (u * 21.0f + (float) i * 2.0f) * v; at.y = std::max (at.y, floorAt + 0.02f); q.rest = { v, u, bow }; return at;
            });
        }

        // ---- the shell that lies before it
        {
            const V3 at { -2.55f, floorAt + 0.05f, -3.05f }; as (Mat::shell, Part::shell); Xf x = Xf::about ({ 0, 0, 0 }, unit (V3 { 1, 0, 0.35f }), -0.42f); x.t = at + V3 { 0, 0.10f, 0 };
            for (int side = 0; side < 2; ++side)
                b.surface (96, 30, false, [&] (float u, float v, Vertex& q)
                {
                    const float a = (u - 0.5f) * 2.55f, rib = std::cos (a * 23.0f), r = 0.62f * v * (1.0f + 0.025f * rib * v) * (1.0f - 0.10f * std::abs (a)), dome = 0.23f * std::sqrt (std::max (0.0f, 1.0f - std::pow (v * 0.98f, 2.4f))) * smooth (0.0f, 0.22f, v) + 0.016f * rib * smooth (0.05f, 0.5f, v);
                    q.rest = { v, a, (float) side }; return x.point ({ std::sin (a) * r, side == 0 ? dome : dome - 0.030f, 0.26f - std::cos (a) * r });
                });
            face.shell = at + V3 { 0, 0.22f, 0 };
        }

        // ---- the ground under it, which only its shadow and its lights are seen on
        if (ground) { as (Mat::ground, Part::none); b.surface (90, 76, false, [] (float u, float v, Vertex& q) { q.rest = { u, v, 0 }; return V3 { -5.2f + 10.4f * u, floorAt, -4.6f + 7.2f * v }; }); }
        return m;
    }
}
