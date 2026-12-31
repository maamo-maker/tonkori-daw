#pragma once

#include "SquillaRender.h"

/*  The tardigrade itself, in three dimensions: Milnesium's window is this animal. Standard C++ only, no JUCE.

    A small, plump, friendly one: a big round head with two shining eyes, a button of a mouth, four soft segments and eight
    stubby legs with their claws. The proportions are a toy's; the plan is the animal's (a head and four segments, each with
    a pair of legs, the last pair turned back). Every surface is made here from formulas; no model, scan or picture of
    anyone's is used.

    Space: x forward, y up, z to its right; the ground is y = 0. Unlike Squilla's animal it is soft: everything moves, so
    the mesh is made anew for each pose (about a millisecond). Drying, it pulls in its legs and its head and shrinks to a
    barrel, the tun, by the 40 % the animal does. The series' tools (places, turns, noise, the camera) are Squilla's. */

namespace tonkori::fx::milnesium3d
{
    using squilla3d::V3; using squilla3d::dot; using squilla3d::cross; using squilla3d::length; using squilla3d::unit; using squilla3d::clamp01; using squilla3d::mix; using squilla3d::smooth;
    using squilla3d::hue; using squilla3d::noise; using squilla3d::cloud; using squilla3d::hash; using squilla3d::View; using squilla3d::Camera; using squilla3d::Box; using squilla3d::pi; using squilla3d::Xf;

    enum class Mat : std::uint8_t { skin, head, leg, claw, eye, snout, mouth };
    enum class Part : std::uint8_t { none, body, head, eyes, snout, legs, feet };

    /** How it stands. */
    struct Pose
    {
        float dry = 0.0f;                   // 0 plump, 1 a tun
        float legsOut = 1.0f;               // 0 pulled in, 1 out
        float shut = 0.0f;                  // the eyes: 0 open, 1 shut
        float headYaw = 0.0f, headPitch = 0.0f;     // radians
        float round = 0.0f, stride = 0.0f;  // where in the round of its walk, and how far it steps (0 stands)
        float breath = 0.0f;                // -1 to 1
    };

    struct Vert { V3 p, n, rest; float u = 0, v = 0, ao = 1; };
    struct Tri { std::uint32_t a, b, c; Mat mat; Part part; };
    struct Mesh { std::vector<Vert> v; std::vector<Tri> t; };

    /** Where the head is and how it is turned: the painter needs its own directions. */
    struct Face
    {
        Xf head; V3 radii;
        static V3 eye (float side) noexcept     { return unit ({ 0.80f, 0.02f, side * 0.60f }); }
        static V3 blush (float side) noexcept   { return unit ({ 0.70f, -0.36f, side * 0.74f }); }
        static V3 snout() noexcept              { return unit ({ 0.97f, -0.20f, 0.0f }); }
    };

    class Builder
    {
    public:
        explicit Builder (Mesh& m) : mesh (m) {}

        /** A closed-round surface: fn (u, v, rest, ao) gives the place; u once round, v along, both 0 to 1. */
        template <typename Fn>
        void surface (int nu, int nv, Mat mat, Part part, Fn&& fn)
        {
            const auto base = (std::uint32_t) mesh.v.size();
            const auto firstT = mesh.t.size();
            for (int j = 0; j <= nv; ++j)
                for (int i = 0; i <= nu; ++i)
                {
                    Vert q; q.u = (float) i / (float) nu; q.v = (float) j / (float) nv;
                    q.p = fn (q.u, q.v, q.rest, q.ao);
                    mesh.v.push_back (q);
                }
            auto id = [&] (int i, int j) { return base + (std::uint32_t) (j * (nu + 1) + i); };
            sum.assign ((size_t) ((nu + 1) * (nv + 1)), {});
            auto face = [&] (std::uint32_t a, std::uint32_t b, std::uint32_t c)
            {
                const V3 k = cross (mesh.v[b].p - mesh.v[a].p, mesh.v[c].p - mesh.v[a].p);
                if (dot (k, k) < 1.0e-16f) return;
                for (auto q : { a, b, c }) sum[q - base] = sum[q - base] + k;
                mesh.t.push_back ({ a, b, c, mat, part });
            };
            for (int j = 0; j < nv; ++j)
                for (int i = 0; i < nu; ++i) { face (id (i, j), id (i, j + 1), id (i + 1, j + 1)); face (id (i, j), id (i + 1, j + 1), id (i + 1, j)); }
            for (int j = 0; j <= nv; ++j) { auto& a = sum[(size_t) (j * (nu + 1))]; auto& b = sum[(size_t) (j * (nu + 1) + nu)]; a = b = a + b; }
            for (int j : { 0, nv })
                if (length (mesh.v[id (0, j)].p - mesh.v[id (nu / 2, j)].p) < 1.0e-4f)
                {
                    V3 all; for (int i = 0; i <= nu; ++i) all = all + sum[(size_t) (j * (nu + 1) + i)];
                    for (int i = 0; i <= nu; ++i) sum[(size_t) (j * (nu + 1) + i)] = all;
                }
            V3 middle; for (size_t k = 0; k < sum.size(); ++k) middle = middle + mesh.v[base + k].p * (1.0f / (float) sum.size());
            float volume = 0.0f;
            for (size_t k = firstT; k < mesh.t.size(); ++k) { const auto& f = mesh.t[k]; volume += dot (mesh.v[f.a].p - middle, cross (mesh.v[f.b].p - middle, mesh.v[f.c].p - middle)); }
            const bool inside = volume < 0.0f;
            if (inside) for (size_t k = firstT; k < mesh.t.size(); ++k) std::swap (mesh.t[k].b, mesh.t[k].c);
            for (size_t k = 0; k < sum.size(); ++k) mesh.v[base + k].n = unit (inside ? -sum[k] : sum[k]);
        }

        /** A ball turned and stretched by three half sizes. */
        void ball (int nu, int nv, Mat mat, Part part, const Xf& x, V3 radii)
        {
            surface (nu, nv, mat, part, [&] (float u, float v, V3& rest, float&)
            {
                const float th = u * 2.0f * pi, ph = v * pi;
                rest = { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) };
                return x.point (rest * radii);
            });
        }

    private:
        Mesh& mesh;
        std::vector<V3> sum;
    };

    //==============================================================================
    /** The legs' order in the round, as the sound's (landsAt in MilnesiumDsp.h): side 0 left, pair 0 the front. */
    inline float landsAt (int side, int pair) noexcept { const float t = (float) ((3 - pair) % 3) / 3.0f + (side == 1 ? 0.5f : 0.0f); return t - std::floor (t); }

    /** Where a foot is in its step: forward (1) to back (-1), and how high (0 to 1). The swing is a third of the round here. */
    inline void step (float round, int side, int pair, float& along, float& up) noexcept
    {
        float q = round - landsAt (side, pair); q -= std::floor (q);
        static constexpr float air = 0.30f;
        if (q < 1.0f - air) { along = 1.0f - 2.0f * q / (1.0f - air); up = 0.0f; }
        else { const float k = (q - (1.0f - air)) / air; along = -1.0f + 2.0f * smooth (0.0f, 1.0f, k); up = std::sin (pi * k); }
    }

    inline Mesh build (const Pose& p, Face& face)
    {
        Mesh m; m.v.reserve (12000); m.t.reserve (24000);
        Builder b (m);
        const float d = clamp01 (p.dry), e = smooth (0.0f, 1.0f, d), out = clamp01 (p.legsOut);

        // ---- the trunk: four segments, plump, their folds deeper as it dries
        const float len = mix (3.95f, 2.75f, e), fat = mix (1.46f, 1.24f, e) * (1.0f + 0.012f * p.breath), high = mix (1.60f, 1.16f, e);
        const float x0 = -0.5f * len - 0.55f + 0.22f * e;
        const float sway = p.stride * 0.05f * std::sin (2.0f * pi * p.round), bob = p.stride * 0.05f * std::cos (4.0f * pi * p.round);
        auto line = [&] (float t) { return V3 { x0 + len * t, high + bob + mix (0.10f, 0.0f, e) * std::sin (pi * t), sway * (t - 0.4f) * 2.0f }; };
        static constexpr float fold[4] { 0.13f, 0.36f, 0.59f, 0.82f };
        auto girth = [&] (float t)
        {
            const float k = std::abs (2.0f * t - 1.0f), cap = std::pow (std::max (0.0f, 1.0f - std::pow (k, mix (2.7f, 3.4f, e))), mix (0.44f, 0.36f, e));
            float r = cap * (1.0f - 0.10f * smooth (0.55f, 0.0f, t));
            for (float f : fold) { const float q = std::abs (t - f) / 0.115f; if (q < 1.0f) r *= 1.0f - mix (0.115f, 0.135f, e) * (1.0f - std::sqrt (std::max (0.0f, 1.0f - (1.0f - q) * (1.0f - q)))); }       // round cushions, a crease between
            return r;
        };
        b.surface (72, 84, Mat::skin, Part::body, [&] (float u, float v, V3& rest, float& ao)
        {
            const float t = 0.5f - 0.5f * std::cos (pi * v), th = u * 2.0f * pi, c = std::cos (th), s = std::sin (th);        // u 0: its right; 0.25 the back
            float r = fat * girth (t);
            // as it dries the skin wrinkles along its length too
            r *= 1.0f - 0.030f * e * std::pow (0.5f + 0.5f * std::cos (th * 11.0f + 3.0f * std::sin (t * 9.0f)), 3.0f) - 0.018f * e * std::pow (0.5f + 0.5f * std::cos (t * 74.0f + 1.4f * std::sin (th * 3.0f)), 2.0f);
            rest = { t, s, c };
            float crease = 0.0f;
            for (float f : fold) crease = std::max (crease, std::exp (-std::pow ((t - f) / 0.030f, 2.0f)));
            ao = (1.0f - mix (0.30f, 0.46f, e) * crease) * mix (0.62f, 1.0f, smooth (-1.0f, 0.15f, s));
            return line (t) + V3 { 0, s * r * (s > 0 ? 1.0f : 0.93f), c * r * 1.04f };
        });

        // ---- the head: nearly as big as the rest of it, on a short neck; it draws in as it dries
        const V3 at = line (1.0f) + V3 { mix (0.20f, -0.46f, e), mix (0.10f, -0.02f, e) + 0.5f * bob, 0.0f };
        face.radii = V3 { 1.20f, 1.20f, 1.38f } * mix (1.0f, 0.86f, e);
        face.head = Xf::about ({}, { 0, 1, 0 }, -p.headYaw) * Xf::about ({}, { 0, 0, 1 }, p.headPitch + 0.06f - 0.10f * e);
        face.head.t = at;
        const auto& head = face.head;
        b.surface (72, 54, Mat::head, Part::head, [&] (float u, float v, V3& rest, float& ao)
        {
            const float th = u * 2.0f * pi, ph = v * pi;
            rest = { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) };
            // full cheeks, and a dent where each eye sits
            const float cheek = 0.055f * (std::exp (-6.0f * (1.0f - dot (rest, Face::blush (1.0f)))) + std::exp (-6.0f * (1.0f - dot (rest, Face::blush (-1.0f)))));
            float r = 1.0f + cheek;
            r *= 1.0f - 0.026f * e * std::pow (0.5f + 0.5f * std::cos (th * 9.0f), 3.0f) * smooth (0.6f, 0.2f, rest.x);
            ao = mix (0.66f, 1.0f, smooth (-1.0f, 0.0f, rest.y)) * mix (0.62f, 1.0f, smooth (-0.80f, -0.20f, rest.x));
            return head.point (rest * face.radii * r);
        });
        const float open = 1.0f - clamp01 (p.shut);
        for (float side : { -1.0f, 1.0f })
        {
            const V3 dir = Face::eye (side), on = head.point (dir * face.radii), n = unit (head.dir (dir * V3 { 1.0f, 1.0f, 0.82f }));
            Xf x; x.cx = n; x.cz = unit (cross (n, V3 { 0, 1, 0 })); x.cy = cross (x.cz, x.cx);
            const float r = mix (0.36f, 0.30f, e);
            x.t = on - n * mix (0.36f, 0.075f, smooth (0.0f, 0.5f, open));
            b.ball (34, 22, Mat::eye, Part::eyes, x, { r * 0.60f, r * 1.10f * mix (0.12f, 1.0f, open), r * 0.96f });
        }
        // the mouth: a soft ring on a short tube
        {
            const V3 dir = Face::snout(), root = head.point (dir * face.radii * 0.96f), n = unit (head.dir (dir)), side = unit (cross (n, V3 { 0, 1, 0 })), up = cross (side, n);
            const float l = mix (0.20f, 0.03f, e), r = mix (0.225f, 0.16f, e);
            b.surface (36, 20, Mat::snout, Part::snout, [&] (float u, float v, V3& rest, float& ao)
            {
                const float th = u * 2.0f * pi, k = v < 0.6f ? v / 0.6f : 1.0f, turn = v < 0.6f ? 0.0f : (v - 0.6f) / 0.4f;           // the tube, then over the lip and in
                const float a = turn * pi, lip = 0.062f;
                const float rr = v < 0.6f ? r * mix (1.22f, 0.98f, smooth (0.0f, 1.0f, k)) : r * 0.98f - lip * (1.0f - std::cos (a)), z = l * k + lip * std::sin (a);
                rest = { v, std::cos (th), std::sin (th) }; ao = turn > 0.5f ? 0.55f : 1.0f;
                return root + n * z + (side * std::cos (th) + up * std::sin (th)) * rr;
            });
            Xf x; x.cx = n; x.cy = up; x.cz = side; x.t = root + n * (l * 0.45f);
            b.ball (20, 10, Mat::mouth, Part::snout, x, { 0.02f, r * 0.80f, r * 0.80f });
        }

        // ---- the legs: stubby, each on its segment; the last pair turned back
        static constexpr float seat[4] { 0.735f, 0.485f, 0.245f, 0.055f };
        for (int side = 0; side < 2; ++side)
            for (int pair = 0; pair < 4; ++pair)
            {
                const float z = side == 0 ? -1.0f : 1.0f;
                float along = 0.0f, up = 0.0f;
                if (p.stride > 0.0f) step (p.round, side, pair, along, up);
                along *= p.stride; up *= p.stride;
                const V3 mid = line (seat[pair]);
                const float r = fat * girth (seat[pair]);
                const bool rear = pair == 3;
                const V3 hip = mid + (rear ? V3 { 0.06f, -0.42f * r, z * 0.46f * r } : V3 { 0.0f, -0.50f * r, z * 0.66f * r });
                V3 foot = rear ? V3 { hip.x - 0.42f + 0.20f * along, 0.23f + 0.26f * up, z * 0.70f } : V3 { hip.x + (pair == 0 ? 0.16f : (pair == 2 ? -0.10f : 0.03f)) + 0.30f * along, 0.23f + 0.30f * up, z * 1.42f };
                foot = mix (hip + (foot - hip) * 0.16f, foot, out);
                const V3 to = foot - hip, dir = unit (to), across = unit (cross (dir, V3 { 0.1f, 0.1f, z })), other = cross (across, dir);
                const float l = length (to), fatAt = mix (0.62f, 0.50f, e), thin = mix (0.24f, 0.345f, out);
                b.surface (30, 26, Mat::leg, Part::legs, [&] (float u, float v, V3& rest, float& ao)
                {
                    const float th = u * 2.0f * pi, k = v < 0.72f ? v / 0.72f : 1.0f, over = v < 0.72f ? 0.0f : (v - 0.72f) / 0.28f;
                    const float ring = 1.0f - 0.05f * std::exp (-std::pow ((k - 0.55f) / 0.09f, 2.0f)) * (over > 0.0f ? 0.0f : 1.0f);
                    const float rr = (over > 0.0f ? thin * std::cos (0.5f * pi * over) : mix (fatAt, thin, smooth (0.0f, 1.0f, k)) * ring), zz = l * k + thin * 0.78f * std::sin (0.5f * pi * over);
                    rest = { v, std::cos (th), std::sin (th) };
                    ao = mix (0.55f, 1.0f, smooth (0.12f, 0.50f, v)) * mix (0.80f, 1.0f, smooth (1.0f, 0.7f, v));
                    return hip - dir * 0.12f + dir * zz + (across * std::cos (th) + other * std::sin (th)) * rr;
                });
                // four small claws, blunt as a kitten's
                if (out > 0.25f)
                    for (int k = 0; k < 4; ++k)
                    {
                        const float a = ((float) k - 1.5f) * 0.42f, s = smooth (0.25f, 0.7f, out);
                        const V3 fwd = unit (V3 { rear ? -0.6f : 0.85f, -0.10f, z * (rear ? 0.30f : 0.45f) }), sideways = unit (cross (fwd, V3 { 0, 1, 0 }));
                        const V3 go = unit (fwd * std::cos (a) + sideways * std::sin (a) + V3 { 0, -0.22f, 0 }), root = foot + dir * 0.06f + go * 0.24f + V3 { 0, -0.03f, 0 };
                        b.surface (10, 8, Mat::claw, Part::feet, [&] (float u, float v, V3& rest, float&)
                        {
                            const float th = u * 2.0f * pi, rr = 0.066f * std::sqrt (std::max (0.0f, 1.0f - v * v)) * (1.0f - 0.35f * v);
                            const V3 q = cross (go, V3 { 0, 1, 0 }), w = cross (q, go);
                            rest = { v, 0, 0 };
                            return root + go * (0.20f * s * v) + V3 { 0, -0.07f * v * v * s, 0 } + (unit (q) * std::cos (th) + unit (w) * std::sin (th)) * rr * s;
                        });
                    }
            }
        return m;
    }
}
