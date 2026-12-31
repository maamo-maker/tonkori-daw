#pragma once

#include "CreatureStudio.h"

/*  The tardigrade itself, in three dimensions: Milnesium's window is this animal. Standard C++ only, no JUCE.

    A small, plump, friendly one: a big round head with two shining eyes, four soft segments and eight stubby legs. The
    proportions are a toy's; the plan and the details are the animal's, from its published descriptions (Milnesium
    tardigradum): a head and four segments, each with a pair of legs, the last pair turned back; a mouth at the very front
    with six soft flaps round it and six small feelers round those, and one more feeler on each cheek; on every foot two
    long thin claws and two short ones with hooks; skin finely grained, with false pores in it; and inside, seen through
    it, the throat's round bulb, a green gut, and golden cells of stored food that drift in the body. Every surface is made
    here from formulas; no model, scan or picture of anyone's is used.

    Space: x forward, y up, z to its right; the ground is y = 0. It is soft: everything moves, so the mesh is made anew for
    each pose. Drying, it pulls in its legs and its head and shrinks to a barrel, the tun, by nearly the 40 % the animal
    does, and its skin folds deep. */

namespace tonkori::fx::milnesium3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { skin, head, leg, claw, eye, snout, flap, mouth, feeler };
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
    struct Tri { std::uint32_t a, b, c; Mat mat; Part part; std::uint8_t index; };       // index: which of the alike (a leg; an eye)
    struct Mesh { std::vector<Vert> v; std::vector<Tri> t; };
    /** What is inside it: soft balls, seen through the skin. kind 0 stored food, 1 the gut's green, 2 the throat, 3 eggs. */
    struct Organ { V3 p; float r = 0.1f; int kind = 0; float shade = 0.5f; };

    /** Where the head is and how it is turned: the painter needs its own directions. */
    struct Face
    {
        Xf head, eyes[2]; V3 radii; float eyeSize[2] {};
        static V3 eye (float side) noexcept     { return unit ({ 0.82f, 0.03f, side * 0.58f }); }
        static V3 blush (float side) noexcept   { return unit ({ 0.70f, -0.36f, side * 0.74f }); }
        static V3 snout() noexcept              { return unit ({ 0.97f, -0.20f, 0.0f }); }
        static V3 cheekFeeler (float side) noexcept { return unit ({ 0.66f, -0.14f, side * 0.98f }); }
    };

    class Builder
    {
    public:
        Builder (Mesh& m, float fineness) : mesh (m), fine (fineness) {}
        std::uint8_t index = 0;

        /** A closed-round surface: fn (u, v, vertex) gives the place and may set what the vertex keeps; u once round, v along. */
        template <typename Fn>
        void surface (int nu, int nv, Mat mat, Part part, Fn&& fn)
        {
            nu = std::max (6, (int) ((float) nu * fine)); nv = std::max (4, (int) ((float) nv * fine));
            const auto base = (std::uint32_t) mesh.v.size();
            const auto firstT = mesh.t.size();
            for (int j = 0; j <= nv; ++j)
                for (int i = 0; i <= nu; ++i)
                {
                    Vert q; q.u = (float) i / (float) nu; q.v = (float) j / (float) nv;
                    const float u = q.u, v = q.v;
                    q.p = fn (u, v, q);
                    mesh.v.push_back (q);
                }
            auto id = [&] (int i, int j) { return base + (std::uint32_t) (j * (nu + 1) + i); };
            sum.assign ((size_t) ((nu + 1) * (nv + 1)), {});
            auto face = [&] (std::uint32_t a, std::uint32_t b, std::uint32_t c)
            {
                const V3 k = cross (mesh.v[b].p - mesh.v[a].p, mesh.v[c].p - mesh.v[a].p);
                if (dot (k, k) < 1.0e-18f) return;
                for (auto q : { a, b, c }) sum[q - base] = sum[q - base] + k;
                mesh.t.push_back ({ a, b, c, mat, part, index });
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
        /** A ball turned and stretched by three half sizes; bump (direction) swells it. */
        template <typename Fn>
        void ball (int nu, int nv, Mat mat, Part part, const Xf& x, V3 radii, Fn&& bump)
        {
            surface (nu, nv, mat, part, [&] (float u, float v, Vert& q)
            {
                const float th = u * 2.0f * pi, ph = v * pi;
                q.rest = { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) };
                return x.point (q.rest * radii * bump (q.rest));
            });
        }
        /** A tapering tube along a line, its end rounded. */
        template <typename Line, typename Wide>
        void tube (int nu, int nv, Mat mat, Part part, V3 side, Line&& line, Wide&& wide)
        {
            surface (nu, nv, mat, part, [&] (float u, float v, Vert& q)
            {
                const float e = 0.01f; const V3 along = unit (line (std::min (1.0f, v + e)) - line (std::max (0.0f, v - e))), b = unit (cross (along, side)), a = cross (b, along);
                const float th = u * 2.0f * pi;
                q.rest = { v, std::cos (th), std::sin (th) };
                return line (v) + (a * std::cos (th) + b * std::sin (th)) * wide (v);
            });
        }

    private:
        Mesh& mesh;
        float fine;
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

    /** The trunk's measures in a pose. */
    struct Trunk
    {
        float e, len, fat, high, x0, sway, bob;
        static constexpr float fold[4] { 0.13f, 0.36f, 0.59f, 0.82f };
        explicit Trunk (const Pose& p)
        {
            e = smooth (0.0f, 1.0f, clamp01 (p.dry));
            len = mix (3.95f, 2.75f, e); fat = mix (1.46f, 1.24f, e) * (1.0f + 0.012f * p.breath); high = mix (1.60f, 1.16f, e); x0 = -0.5f * len - 0.55f + 0.22f * e;
            sway = p.stride * 0.05f * std::sin (2.0f * pi * p.round); bob = p.stride * 0.05f * std::cos (4.0f * pi * p.round);
        }
        V3 line (float t) const noexcept { return { x0 + len * t, high + bob + mix (0.10f, 0.0f, e) * std::sin (pi * t), sway * (t - 0.4f) * 2.0f }; }
        float girth (float t) const noexcept
        {
            const float k = std::abs (2.0f * t - 1.0f), cap = std::pow (std::max (0.0f, 1.0f - std::pow (k, mix (2.7f, 3.4f, e))), mix (0.44f, 0.36f, e));
            float r = cap * (1.0f - 0.10f * smooth (0.55f, 0.0f, t));
            // round cushions, a crease between; and in the middle of each, one more, shallow
            for (float f : fold)
            {
                const float q = std::abs (t - f) / 0.115f;
                if (q < 1.0f) r *= 1.0f - mix (0.115f, 0.135f, e) * (1.0f - std::sqrt (std::max (0.0f, 1.0f - (1.0f - q) * (1.0f - q))));
                const float m = std::abs (t - f - 0.115f) / 0.045f;
                if (m < 1.0f) r *= 1.0f - 0.016f * (1.0f - std::sqrt (std::max (0.0f, 1.0f - (1.0f - m) * (1.0f - m))));
            }
            return r;
        }
        /** The skin's own large folds, as a share of its girth; s is up (-1 to 1), th round. */
        float folds (float t, float th) const noexcept
        {
            const float c = std::cos (th), s = std::sin (th);
            const V3 q { t * 5.2f, s * 1.5f, c * 1.5f };
            float f = 0.030f * (fbm (q * 1.4f, 3) - 0.5f);
            if (e > 0.0f)
            {
                // dried: long ridges along it that part and join, and shorter ones across
                const float bend = 1.6f * (fbm (q * 1.1f + V3 { 7, 1, 3 }, 2) - 0.5f);
                f += e * (0.105f * (creased ({ (th + 0.35f * bend) * 2.3f, t * 1.7f + bend, 3.0f }, 2) - 0.72f) * smooth (0.0f, 0.10f, std::min (t, 1.0f - t)) + 0.050f * (creased ({ th * 1.6f, t * 13.0f + bend, 9.0f }, 2) - 0.72f));
            }
            return f;
        }
    };

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f, std::vector<Organ>* organs = nullptr)
    {
        Mesh m; m.v.reserve ((size_t) (26000.0f * fineness * fineness)); m.t.reserve ((size_t) (50000.0f * fineness * fineness));
        Builder b (m, fineness);
        const Trunk k (p);
        const float e = k.e, out = clamp01 (p.legsOut), fat = k.fat;

        // ---- the trunk: four segments, plump, their folds deeper as it dries
        b.surface (80, 104, Mat::skin, Part::body, [&] (float u, float v, Vert& q)
        {
            const float t = 0.5f - 0.5f * std::cos (pi * v), th = u * 2.0f * pi, c = std::cos (th), s = std::sin (th);        // u 0: its right; 0.25 the back
            const float wrap = th > 1.5f * pi ? th - 2.0f * pi : th;             // (the folds meet themselves under the belly, out of sight)
            const float r = fat * k.girth (t) * (1.0f + k.folds (t, wrap));
            q.rest = { t, s, c }; q.v = t;
            float crease = 0.0f;
            for (float f : Trunk::fold) crease = std::max (crease, std::exp (-std::pow ((t - f) / 0.030f, 2.0f)));
            q.ao = (1.0f - mix (0.30f, 0.46f, e) * crease) * mix (0.62f, 1.0f, smooth (-1.0f, 0.15f, s));
            return k.line (t) + V3 { 0, s * r * (s > 0 ? 1.0f : 0.93f), c * r * 1.04f };
        });

        // ---- the head: nearly as big as the rest of it, on a short neck; it draws in as it dries
        const V3 at = k.line (1.0f) + V3 { mix (0.20f, -0.46f, e), mix (0.10f, -0.02f, e) + 0.5f * k.bob, 0.0f };
        face.radii = V3 { 1.20f, 1.20f, 1.38f } * mix (1.0f, 0.86f, e);
        face.head = Xf::about ({}, { 0, 1, 0 }, -p.headYaw) * Xf::about ({}, { 0, 0, 1 }, p.headPitch + 0.06f - 0.10f * e);
        face.head.t = at;
        const auto& head = face.head;
        const float open = 1.0f - clamp01 (p.shut), openness = smooth (0.0f, 0.5f, open);
        auto headForm = [&] (V3 q)
        {
            float r = 1.0f;
            for (float side : { -1.0f, 1.0f })
            {
                r += 0.055f * std::exp (-6.0f * (1.0f - dot (q, Face::blush (side))));                     // full cheeks
                const float a = std::acos (std::min (1.0f, dot (q, Face::eye (side))));                    // the socket, and the soft rim of the lids
                r += (0.030f * std::exp (-std::pow ((a - 0.335f) / 0.060f, 2.0f)) - 0.030f * smooth (0.33f, 0.18f, a)) * openness + 0.016f * std::exp (-std::pow (a / 0.22f, 2.0f)) * (1.0f - openness);
            }
            const float mouth = std::acos (std::min (1.0f, dot (q, Face::snout())));
            r += 0.020f * std::exp (-std::pow ((mouth - 0.27f) / 0.10f, 2.0f));                                 // the muzzle
            r += 0.012f * (fbm (q * 2.6f + V3 { 3, 8, 1 }, 2) - 0.5f);
            if (e > 0.0f)
            {
                const float th = std::atan2 (q.z, q.y), calm = smooth (0.92f, 0.45f, q.x) * smooth (0.10f, 0.35f, std::acos (std::min (1.0f, std::max (dot (q, Face::eye (1.0f)), dot (q, Face::eye (-1.0f))))));
                r += e * calm * (0.080f * (creased ({ th * 2.2f, q.x * 1.6f, 5.0f }, 2) - 0.72f) + 0.035f * (creased ({ th * 1.5f, q.x * 6.0f, 2.0f }, 2) - 0.72f));
            }
            return r;
        };
        b.surface (96, 72, Mat::head, Part::head, [&] (float u, float v, Vert& q)
        {
            const float th = u * 2.0f * pi, ph = v * pi;
            q.rest = { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) };
            q.ao = mix (0.66f, 1.0f, smooth (-1.0f, 0.0f, q.rest.y)) * mix (0.62f, 1.0f, smooth (-0.80f, -0.20f, q.rest.x));
            return head.point (q.rest * face.radii * headForm (q.rest));
        });
        for (int s = 0; s < 2; ++s)
        {
            const float side = s == 0 ? -1.0f : 1.0f;
            const V3 dir = Face::eye (side), on = head.point (dir * face.radii), n = unit (head.dir (dir * V3 { 1.0f, 1.0f, 0.82f }));
            Xf x; x.cx = n; x.cz = unit (cross (n, V3 { 0, 1, 0 })); x.cy = cross (x.cz, x.cx);
            const float r = mix (0.395f, 0.31f, e);
            x.t = on - n * mix (0.38f, 0.100f, openness);
            face.eyes[s] = x; face.eyeSize[s] = r;
            b.index = (std::uint8_t) s;
            b.ball (56, 36, Mat::eye, Part::eyes, x, { r * 0.62f, r * 1.08f * mix (0.12f, 1.0f, open), r * 0.96f }, [] (V3) { return 1.0f; });
            // one feeler on each cheek
            const V3 f = Face::cheekFeeler (side), root = head.point (f * face.radii * headForm (f) * 0.985f), go = unit (head.dir (f * (1.0f / face.radii.x)));
            const float l = mix (0.115f, 0.05f, e);
            b.tube (16, 12, Mat::feeler, Part::head, head.dir ({ 0, 1, 0 }), [=] (float v) { return root + go * (l * v); }, [=] (float v) { return 0.050f * (1.0f - 0.35f * v) * std::sqrt (std::max (0.0f, 1.0f - std::pow (v, 5.0f))); });
        }
        b.index = 0;

        // ---- the mouth, at the very front: a soft ring on a short tube, six flaps round its opening, six feelers round those
        {
            const V3 dir = Face::snout(), root = head.point (dir * face.radii * 0.97f), n = unit (head.dir (dir)), side = unit (cross (n, V3 { 0, 1, 0 })), up = cross (side, n);
            const float l = mix (0.17f, 0.03f, e), r = mix (0.195f, 0.145f, e);
            auto round = [=] (float a) { return side * std::cos (a) + up * std::sin (a); };
            b.surface (60, 32, Mat::snout, Part::snout, [&] (float u, float v, Vert& q)
            {
                const float th = u * 2.0f * pi, h = v < 0.55f ? v / 0.55f : 1.0f, turn = v < 0.55f ? 0.0f : (v - 0.55f) / 0.45f, a = turn * pi, lip = 0.068f;
                const float rr = v < 0.55f ? r * mix (1.30f, 0.98f, smooth (0.0f, 1.0f, h)) - 0.008f * std::pow (std::sin (h * 3.0f * pi), 2.0f) : r * 0.98f - lip * (1.0f - std::cos (a)), z = l * h + lip * std::sin (a);
                q.rest = { v, std::cos (th), std::sin (th) }; q.ao = mix (1.0f, 0.45f, smooth (0.45f, 1.0f, turn));
                return root + n * z + round (th) * rr;
            });
            Xf x; x.cx = n; x.cy = up; x.cz = side; x.t = root + n * (l * 0.45f);
            b.ball (24, 12, Mat::mouth, Part::snout, x, { 0.02f, r * 0.80f, r * 0.80f }, [] (V3) { return 1.0f; });
            for (int q = 0; q < 6; ++q)
            {
                const float a = ((float) q + 0.5f) * pi / 3.0f;
                b.index = (std::uint8_t) q;
                // a flap: a small soft petal, leaning out over the lip
                const V3 go = unit (n * 0.62f + round (a) * 0.60f), wide = cross (n, round (a)), face_ = unit (cross (wide, go)), from = root + n * (l + 0.026f) + round (a) * (r * 0.62f);
                const float len = mix (0.105f, 0.060f, e);
                b.surface (18, 12, Mat::flap, Part::snout, [&] (float u, float v, Vert& w)
                {
                    const float th = u * 2.0f * pi, half = 0.078f * std::pow (std::sin (pi * std::min (0.985f, 0.24f + 0.76f * v)), 0.50f), thick = 0.026f * (1.0f - 0.4f * v);
                    w.rest = { v, std::cos (th), std::sin (th) }; w.ao = mix (0.62f, 1.0f, smooth (0.0f, 0.5f, v));
                    return from + go * (len * v) + round (a) * (0.022f * v * v) + wide * (std::cos (th) * half) + face_ * (std::sin (th) * thick * std::sqrt (std::max (0.0f, 1.0f - v * v)) - 0.016f * std::pow (std::cos (th), 2.0f));
                });
                // a feeler: a small blunt finger between the flaps
                const float g = (float) q * pi / 3.0f;
                const V3 foot = root + n * (l * 0.35f) + round (g) * (r * 1.20f), out_ = unit (n * 0.72f + round (g) * 0.70f);
                const float fl = mix (0.105f, 0.045f, e);
                b.tube (12, 10, Mat::feeler, Part::snout, n, [=] (float v) { return foot + out_ * (fl * v); }, [=] (float v) { return 0.034f * (1.0f - 0.30f * v) * std::sqrt (std::max (0.0f, 1.0f - std::pow (v, 5.0f))); });
            }
            b.index = 0;
        }

        // ---- the legs: stubby, each on its segment, drawn together in soft rings; the last pair turned back
        static constexpr float seat[4] { 0.735f, 0.485f, 0.245f, 0.055f };
        for (int side = 0; side < 2; ++side)
            for (int pair = 0; pair < 4; ++pair)
            {
                const float z = side == 0 ? -1.0f : 1.0f;
                b.index = (std::uint8_t) (side * 4 + pair);
                float along = 0.0f, up = 0.0f;
                if (p.stride > 0.0f) step (p.round, side, pair, along, up);
                along *= p.stride; up *= p.stride;
                const V3 mid = k.line (seat[pair]);
                const float r = fat * k.girth (seat[pair]);
                const bool rear = pair == 3;
                const V3 hip = mid + (rear ? V3 { mix (0.26f, 0.42f, e), -0.40f * r, z * 0.44f * r } : V3 { 0.0f, -0.36f * r, z * 0.50f * r });
                V3 foot = rear ? V3 { hip.x - 0.58f + 0.20f * along, 0.23f + 0.26f * up, z * 0.70f } : V3 { hip.x + (pair == 0 ? 0.16f : (pair == 2 ? -0.10f : 0.03f)) + 0.30f * along, 0.23f + 0.30f * up, z * 1.42f };
                foot = mix (hip + (foot - hip) * 0.16f, foot, out);
                const V3 to = foot - hip, dir = unit (to), across = unit (cross (dir, V3 { 0.1f, 0.1f, z })), other = cross (across, dir);
                const float l = length (to), fatAt = mix (0.60f, 0.48f, e) * (rear ? 0.90f : 1.0f), thin = mix (0.24f, 0.335f, out);
                b.surface (48, 48, Mat::leg, Part::legs, [&] (float u, float v, Vert& q)
                {
                    const float th = u * 2.0f * pi, h = v < 0.74f ? v / 0.74f : 1.0f, over = v < 0.74f ? 0.0f : (v - 0.74f) / 0.26f;
                    // rings: two folds up the leg and a cuff above the foot
                    float ring = 1.0f;
                    for (float f : { 0.36f, 0.60f, 0.86f }) { const float g = std::abs (h - f) / 0.13f; if (g < 1.0f && over <= 0.0f) ring -= 0.060f * (1.0f - std::sqrt (std::max (0.0f, 1.0f - (1.0f - g) * (1.0f - g)))); }
                    const float rr = over > 0.0f ? thin * std::cos (0.5f * pi * over) : mix (fatAt, thin, smooth (0.0f, 1.0f, h)) * ring, zz = l * h + thin * 0.80f * std::sin (0.5f * pi * over);
                    const float shut = v < 0.10f ? std::sqrt (std::max (0.0f, 1.0f - std::pow (1.0f - v / 0.10f, 2.0f))) : 1.0f;        // (its root is round and closed, inside the body)
                    // the sole has soft pads under the claws
                    const float pad = over > 0.0f ? 1.0f + 0.05f * over * std::cos (th * 4.0f) : 1.0f;
                    q.rest = { v, std::cos (th), std::sin (th) };
                    q.ao = mix (0.55f, 1.0f, smooth (0.12f, 0.50f, v)) * mix (0.80f, 1.0f, smooth (1.0f, 0.7f, v));
                    return hip - dir * 0.12f + dir * zz + (across * std::cos (th) + other * std::sin (th)) * (rr * pad * shut);
                });
                // the claws: two long thin ones in front with a spur near the tip, two short ones outside them, each with its hooks
                if (out > 0.25f)
                {
                    const float s = smooth (0.25f, 0.7f, out);
                    const V3 fwd = unit (V3 { rear ? -0.6f : 0.85f, -0.10f, z * (rear ? 0.30f : 0.45f) }), sideways = unit (cross (fwd, V3 { 0, 1, 0 }));
                    for (int c = 0; c < 4; ++c)
                    {
                        const bool slim = c == 1 || c == 2;
                        const float a = ((float) c - 1.5f) * (slim ? 0.40f : 0.56f), len = (slim ? 0.335f : 0.215f) * s, thick = slim ? 0.036f : 0.052f;
                        const V3 go = unit (fwd * std::cos (a) + sideways * std::sin (a) + V3 { 0, slim ? -0.02f : -0.20f, 0 }), root = foot + dir * 0.05f + go * 0.255f + V3 { 0, -0.02f, 0 }, flat = unit (cross (go, V3 { 0, 1, 0 }));
                        auto line = [=] (float v) { return root + go * (len * v) + V3 { 0, (slim ? 0.055f * std::sin (pi * std::min (1.0f, v * 1.15f)) - 0.115f * v * v * v : 0.035f * std::sin (pi * v) - 0.105f * v * v) * s, 0 }; };
                        b.tube (14, 22, Mat::claw, Part::feet, flat, line, [=] (float v) { return s * thick * (1.0f - 0.86f * std::pow (v, 0.85f)) * (1.0f + 0.35f * std::exp (-v * v * 60.0f)) * std::sqrt (std::max (0.0f, 1.0f - std::pow (v, 12.0f))); });
                        for (int h = 0; h < (slim ? 1 : 2); ++h)
                        {
                            const float where = slim ? 0.74f : 0.42f + 0.26f * (float) h, spur = slim ? 0.060f : 0.082f;
                            const V3 from = line (where), hook = unit (go * 0.55f + V3 { 0, -0.95f, 0 } + flat * (slim ? 0.0f : (h == 0 ? 0.35f : -0.35f)));
                            b.tube (8, 8, Mat::claw, Part::feet, flat, [=] (float v) { return from + hook * (spur * s * v) + go * (0.018f * v * v * s); }, [=] (float v) { return s * 0.018f * (1.0f - v) + 0.0008f; });
                        }
                    }
                }
            }
        b.index = 0;

        // ---- inside it
        if (organs != nullptr)
        {
            organs->clear();
            auto within = [&] (float t, float a, float f) { const float r = fat * k.girth (t) * f; return k.line (t) + V3 { 0, std::sin (a) * r * 0.95f, std::cos (a) * r }; };
            for (int i = 0; i < 26; ++i)            // the gut: a lumpy band of green, a little above the middle
            {
                const float t = 0.10f + 0.80f * (float) i / 25.0f, w = 0.42f + 0.10f * std::sin (t * 17.0f);
                organs->push_back ({ k.line (t) + V3 { 0, 0.10f * fat + 0.10f * std::sin (t * 9.0f), 0.13f * std::sin (t * 13.0f) } * (1.0f - 0.3f * e), w * fat * 0.62f * std::min (1.0f, 6.0f * std::min (t, 1.0f - t) + 0.25f), 1, hash (i, 3, 3) });
            }
            for (int i = 0; i < 120; ++i)           // stored food: golden cells that drift between gut and skin
            {
                const float t = 0.07f + 0.86f * hash (i, 1, 7), a = 2.0f * pi * hash (i, 2, 7), f = 0.62f + 0.24f * hash (i, 3, 7);
                organs->push_back ({ within (t, a, f), (0.055f + 0.075f * hash (i, 4, 7) * hash (i, 5, 7)) * mix (1.0f, 0.72f, e), 0, hash (i, 6, 7) });
            }
            for (int i = 0; i < 4; ++i) organs->push_back ({ within (0.24f + 0.085f * (float) i, 1.15f + 0.5f * hash (i, 9, 9), 0.50f), 0.21f * mix (1.0f, 0.8f, e), 3, hash (i, 8, 9) });
            // the throat: a tube from the mouth to a round bulb
            for (int i = 0; i < 7; ++i) organs->push_back ({ head.point (Face::snout() * face.radii * (0.86f - 0.075f * (float) i)), 0.050f, 2, 0.35f });
            organs->push_back ({ head.point (V3 { 0.22f, -0.10f, 0.0f } * face.radii), 0.24f, 2, 0.75f });
        }
        return m;
    }

    //==============================================================================
    /** The skin, plump (0) and dried (1), for each of its three surfaces. A set may hold maps of different sizes. */
    struct Skins
    {
        std::shared_ptr<const Relief> trunk[2], head[2], leg[2];

        void bake (float size, const std::atomic<bool>* stop = nullptr) { bake (0, size, stop); bake (1, size, stop); }
        /** Works out one state's maps. `size` 1 is the full size; an eighth of it is there almost at once. */
        void bake (int dried, float size, const std::atomic<bool>* stop)
        {
            static const V3 honey = hue (0xec9a58), caramel = hue (0xbf5d2c), cream = hue (0xf8c795), berry = hue (0xb0403c), husk = hue (0xcf9254), bark = hue (0x74421f), rose = hue (0xe8605a), pearl = hue (0xffdcb8);
            const auto n = [size] (int v) { return std::max (32, (int) ((float) v * size)); };
            /*  The grain every part of it shares, at a place on the skin in world units: fine lines across, false pores in a
                net of low ridges, small grains. */
            auto grain = [] (V3 q, float across, float pores, float lines, float& pore, float& net)
            {
                const Cell c = cell (q * 15.0f);
                const float ridge = c.second - c.first;
                pore = smooth (0.24f, 0.10f, c.first) * smooth (0.25f, 0.6f, c.own); net = smooth (0.24f, 0.02f, ridge) * (0.45f + 0.55f * noise (q * 3.7f));
                const float wave = std::sin (across * 118.0f + 9.0f * fbm (q * 1.9f, 3)) * smooth (0.25f, 0.65f, noise (q * 2.6f + V3 { 2, 6, 1 }));
                return pores * (0.0032f * net - 0.0070f * pore) + lines * 0.0032f * wave + 0.0060f * (fbm (q * 9.0f, 3) - 0.5f) + 0.0030f * (noise (q * 46.0f) - 0.5f);
            };
            auto freckles = [] (V3 q, float dense, float& rim)
            {
                const Cell c = cell (q * 3.1f + V3 { 0.13f * noise (q * 9.0f), 0.13f * noise (q * 9.0f + V3 { 4, 4, 4 }), 0 });
                const float wide = 0.16f + 0.26f * c.own, there = c.own > 1.0f - dense ? 1.0f : 0.0f, d = c.first / wide + 0.22f * (noise (q * 21.0f) - 0.5f);
                rim = there * smooth (0.22f, 0.0f, std::abs (d - 0.92f)); return there * smooth (1.05f, 0.80f, d);
            };
            const float e = (float) dried;
            auto finish = [&] (V3 colour, float pore, float net, float deep, V3 q)          // what is alike in the colour of every part
            {
                colour = mix (colour, colour * V3 { 0.74f, 0.60f, 0.55f }, 0.55f * pore);
                colour = mix (colour, mix (colour, pearl, 0.30f), 0.14f * net * (1.0f - e));
                colour = colour * (0.94f + 0.12f * fbm (q * 5.0f, 3));
                if (dried) colour = mix (colour, mix (husk, bark, clamp01 (0.18f + 1.25f * deep + 0.55f * (fbm (q * 3.3f, 4) - 0.5f))), 0.80f);
                return colour;
            };
            auto trunkMap = std::make_shared<Relief>();
            trunkMap->bake (n (1536), n (768), [&] (float u, float t)
            {
                const float th = u * 2.0f * pi, c = std::cos (th), s = std::sin (th); const V3 q { t * 3.9f, s * 1.40f, c * 1.40f };
                float pore = 0, net = 0, rim = 0;
                float h = grain (q, t, mix (0.35f, 1.0f, smooth (-0.4f, 0.5f, s)), 1.0f, pore, net);
                float near = 1.0f; for (float f : Trunk::fold) near = std::min (near, std::abs (t - f));
                h += 0.016f * std::exp (-std::pow (near / 0.040f, 2.0f)) * std::sin (t * 340.0f + 3.0f * fbm (q * 2.0f, 2));        // close to a fold, small folds beside it
                const float side = std::exp (-std::pow ((s + 0.35f) / 0.30f, 2.0f));
                h += side * 0.022f * (creased ({ (th > 1.5f * pi ? th - 2.0f * pi : th) * 7.0f, t * 9.0f, 2.0f }, 3) - 0.7f);                                              // where the legs leave, it creases
                float deep = 0.0f;
                if (dried) { const float w = creased ({ q.x * 2.6f, q.y * 5.4f, q.z * 5.4f }, 4), x = creased ({ q.x * 8.0f, q.y * 3.0f, q.z * 3.0f }, 3); h += 0.085f * (w - 0.7f) + 0.040f * (x - 0.7f); deep = clamp01 (0.9f - w) * 0.8f + clamp01 (0.8f - x) * 0.4f; }
                V3 col = mix (honey, caramel, smooth (0.05f, 1.0f, s + 0.35f * (fbm (q * 1.7f, 3) - 0.5f)) * 0.80f);
                col = mix (col, cream, smooth (0.05f, -0.75f, s) * 0.88f);
                const float f = freckles (q, 0.50f, rim) * smooth (-0.05f, 0.40f, s);
                col = mix (col, mix (caramel, berry, 0.45f) * 0.86f, 0.58f * f); col = mix (col, berry * 0.62f, 0.40f * rim * smooth (-0.05f, 0.40f, s));
                col = mix (col, rose, 0.18f * std::exp (-std::pow (near / 0.030f, 2.0f)));
                return Relief::Made { h, finish (col, pore, net, deep, q), mix (0.80f + 0.20f * net - 0.35f * pore, 0.35f, e), mix (0.80f - 0.35f * f, 0.25f, e) };
            }, 0.020f, dried ? 0.028f : 0.012f, stop);
            auto headMap = std::make_shared<Relief>();
            headMap->bake (n (1280), n (640), [&] (float u, float v)
            {
                const float th = u * 2.0f * pi, ph = v * pi; const V3 d { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) }, q = d * 1.27f;
                float pore = 0, net = 0, rim = 0;
                const float m = std::acos (std::min (1.0f, dot (d, Face::snout()))), el = std::acos (std::min (1.0f, dot (d, Face::eye (-1.0f)))), er = std::acos (std::min (1.0f, dot (d, Face::eye (1.0f)))), eye = std::min (el, er);
                float h = grain (q, 0.24f * d.x, mix (0.35f, 0.9f, smooth (0.35f, 0.9f, m)), 0.5f, pore, net);
                // fine folds that ring the lids, and run in to the mouth
                h += 0.0062f * std::exp (-std::pow ((eye - 0.385f) / 0.060f, 2.0f)) * std::sin (eye * 135.0f + 4.0f * fbm (q * 2.2f, 2)) * smooth (0.2f, 0.7f, noise (q * 2.4f));
                const float round = std::atan2 (dot (d, V3 { 0, 0, 1 }), dot (d, unit (V3 { 0.20f, 0.97f, 0 }))), under = pi - std::abs (round);      // 0 straight below the mouth
                const float smile = smooth (1.28f, 1.02f, under) * std::exp (-std::pow ((m - 0.300f - 0.050f * under * under) / mix (0.017f, 0.010f, clamp01 (under)), 2.0f));
                h -= 0.022f * smile;
                float deep = 0.0f;
                if (dried)
                {
                    const float calm = smooth (0.95f, 0.50f, d.x) * smooth (0.24f, 0.45f, eye), w = creased ({ q.x * 2.4f, q.y * 5.0f, q.z * 5.0f }, 4);
                    h += 0.075f * (w - 0.7f) * mix (0.25f, 1.0f, calm); deep = clamp01 (0.9f - w) * mix (0.35f, 0.8f, calm);
                }
                V3 col = mix (honey, caramel, smooth (0.20f, 1.0f, d.y + 0.30f * (fbm (q * 1.7f, 3) - 0.5f)) * 0.66f);
                col = mix (col, cream, clamp01 (smooth (0.05f, -0.75f, d.y) * 0.80f + 0.30f * smooth (0.55f, 0.97f, d.x)));
                const float f = freckles (q + V3 { 5, 5, 5 }, 0.36f, rim) * smooth (0.42f, 0.80f, d.y);
                col = mix (col, mix (caramel, berry, 0.45f) * 0.9f, 0.48f * f); col = mix (col, berry * 0.62f, 0.28f * rim * smooth (0.42f, 0.80f, d.y));
                for (float side : { -1.0f, 1.0f })
                {
                    // the blush is made of fine flecks, as a cheek's is
                    const float away = std::acos (std::min (1.0f, dot (d, Face::blush (side))));
                    col = mix (col, rose, clamp01 (0.95f * std::exp (-std::pow (away / 0.215f, 2.0f)) * (0.80f + 0.45f * (fbm (q * 12.0f, 2) - 0.5f))) * (1.0f - 0.3f * e));
                }
                col = mix (col, mix (caramel, berry, 0.55f) * 0.7f, 0.62f * smile * (1.0f - 0.4f * e));
                col = mix (col, mix (caramel, berry, 0.35f), 0.42f * std::exp (-std::pow ((eye - 0.315f) / 0.045f, 2.0f)) * (1.0f - 0.5f * e));
                return Relief::Made { h, finish (col, pore, net, deep, q), mix (0.85f + 0.15f * net - 0.35f * pore, 0.38f, e), mix (0.75f, 0.28f, e) };
            }, 0.028f, dried ? 0.026f : 0.012f, stop);
            auto legMap = std::make_shared<Relief>();
            legMap->bake (n (512), n (384), [&] (float u, float v)
            {
                const float th = u * 2.0f * pi; const V3 q { v * 1.25f, std::cos (th) * 0.42f, std::sin (th) * 0.42f };
                float pore = 0, net = 0;
                float h = grain (q, v * 0.32f, 0.75f, 0.9f, pore, net);
                float near = 1.0f; for (float f : { 0.266f, 0.444f, 0.636f }) near = std::min (near, std::abs (v - f));
                h += 0.0085f * std::exp (-std::pow (near / 0.050f, 2.0f)) * std::sin (v * 190.0f + 7.0f * fbm (q * 3.0f, 2)) * smooth (0.15f, 0.6f, noise (q * 4.0f));
                h += 0.010f * smooth (0.74f, 0.85f, v) * (cell (q * 9.0f).first - 0.5f);                    // the sole is knobbly
                float deep = 0.0f;
                if (dried) { const float w = creased (q * 4.6f, 3); h += 0.060f * (w - 0.7f); deep = clamp01 (0.9f - w) * 0.7f; }
                V3 col = mix (honey, cream, 0.12f + 0.42f * smooth (0.2f, 0.8f, v)); col = mix (col, rose, 0.30f * smooth (0.66f, 1.0f, v)); col = mix (col, rose, 0.16f * std::exp (-std::pow (near / 0.035f, 2.0f)));
                return Relief::Made { h, finish (col, pore, net, deep, q), mix (0.85f - 0.3f * pore, 0.38f, e), mix (0.85f, 0.28f, e) };
            }, 0.030f, dried ? 0.022f : 0.011f, stop);
            if (stop != nullptr && stop->load (std::memory_order_relaxed)) return;
            trunk[dried] = trunkMap; head[dried] = headMap; leg[dried] = legMap;
        }
    };
}
