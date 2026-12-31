#pragma once

#include "CreatureStudio.h"

/*  Where Squilla's animal lives: a reef's sand, grain by grain, in ripples, with stones, coral rubble, shells and a starfish
    or two, corals and sea grass behind, the net of light that the surface throws, shafts of it in the water, and specks that
    drift. Everything is made here from formulas. Drawn as CreatureStudio.h's grounds are: pass by pass, each from another
    place on the lens and under another place of the lamp.

    Space: as the animal's (SquillaModel.h): one unit is about a centimetre and a half; the sand is y = 0 where it stands. */

namespace tonkori::fx::squilla3d
{
    using namespace creature;

    struct Look
    {
        V3 waterHigh = hue (0x1d5f74), waterLow = hue (0x061a24), sand = hue (0x9a8a6c);
        bool light = false;             // a light colour scheme: the animal on a pale ground
        float depth = 0.0f;             // 0 at the surface, 1 at a hundred metres
    };

    /** The net of light on things under a rippled surface: rays sent down through the ripples and counted where they land,
        on a tile that repeats. 1 is even light. */
    struct Net
    {
        static constexpr int n = 512; static constexpr float wide = 5.2f;          // points, and units, across the tile
        std::vector<float> t;
        Net()
        {
            t.assign ((size_t) (n * n), 0.0f);
            struct Wave { int kx, kz; float high, phase; };
            static constexpr Wave waves[] { { 2, 1, 1.0f, 0.3f }, { -1, 3, 0.85f, 1.9f }, { 3, -2, 0.62f, 4.1f }, { 1, -4, 0.50f, 2.2f }, { -4, -3, 0.40f, 5.3f }, { 5, 2, 0.32f, 0.9f }, { 2, 6, 0.26f, 3.7f }, { -6, 4, 0.19f, 1.1f } };
            static constexpr int rays = 1100; const float share = (float) (n * n) / (float) (rays * rays);
            for (int j = 0; j < rays; ++j)
                for (int i = 0; i < rays; ++i)
                {
                    const float x = ((float) i + 0.5f) / (float) rays, z = ((float) j + 0.5f) / (float) rays; float gx = 0, gz = 0;
                    for (auto& q : waves) { const float c = std::cos (2.0f * pi * ((float) q.kx * x + (float) q.kz * z) + q.phase) * q.high; gx += c * (float) q.kx; gz += c * (float) q.kz; }
                    const float px = (x + gx * 0.0105f) * (float) n, pz = (z + gz * 0.0105f) * (float) n; const int cx = (int) std::floor (px), cz = (int) std::floor (pz); const float fx = px - (float) cx, fz = pz - (float) cz;
                    auto at = [&] (int a, int b) -> float& { return t[(size_t) ((b & (n - 1)) * n + (a & (n - 1)))]; };
                    at (cx, cz) += share * (1 - fx) * (1 - fz); at (cx + 1, cz) += share * fx * (1 - fz); at (cx, cz + 1) += share * (1 - fx) * fz; at (cx + 1, cz + 1) += share * fx * fz;
                }
            // (its brightest points are held, and what that takes is given to all of it, so it stays even light on the whole)
            float sum = 0.0f; for (auto& q : t) { q = std::min (q, 4.0f); sum += q; }
            for (auto& q : t) q *= (float) t.size() / sum;
        }
        float at (float x, float z) const noexcept
        {
            x = x / wide * (float) n; z = z / wide * (float) n; const int cx = (int) std::floor (x), cz = (int) std::floor (z); const float fx = x - (float) cx, fz = z - (float) cz;
            auto q = [&] (int a, int b) { return t[(size_t) ((b & (n - 1)) * n + (a & (n - 1)))]; };
            return mix (mix (q (cx, cz), q (cx + 1, cz), fx), mix (q (cx, cz + 1), q (cx + 1, cz + 1), fx), fz);
        }
        /** At a place in the water, along the lamp's light. */
        float on (V3 p, V3 toLamp) const noexcept { const float k = p.y / std::max (0.2f, toLamp.y); return at (p.x - toLamp.x * k, p.z - toLamp.z * k); }
        /** The same, as light on a thing: softer, and nowhere without the lamp. */
        float light (V3 p, V3 toLamp) const noexcept { return 0.62f + 0.38f * std::pow (on (p, toLamp), 0.85f); }
    };

    /** The sea floor's things, made once. */
    struct Sea
    {
        enum Kind : std::uint8_t { sand, stone, rubble, crust, cockle, spiral, star, grass, coral, horn };
        struct Point { V3 p, n; float u = 0, v = 0; };
        struct Thing { Kind kind = stone; std::uint32_t first = 0, last = 0; V3 at; bool tall = false; float own = 0.0f; };     // its triangles, where it is
        std::vector<Point> v; std::vector<std::uint32_t> t; std::vector<Thing> things; std::vector<std::uint16_t> of;             // of: the thing each triangle belongs to
        std::vector<std::pair<V3, float>> specks;
        Relief grains, shell; Net net;                                     // the sand's grains; the animal's shell

        /** How high the sand is. */
        static float high (float x, float z) noexcept
        {
            const float d = std::sqrt ((x + 0.5f) * (x + 0.5f) + z * z), bend = 1.6f * (fbm ({ x * 0.22f + 4.0f, 2.0f, z * 0.22f }, 2) - 0.5f);
            const float a = (z * 0.86f + x * 0.42f + bend * 1.8f) / 1.55f, q = a - std::floor (a), crest = q < 0.64f ? smooth (0.0f, 0.64f, q) : 1.0f - smooth (0.64f, 1.0f, q);     // long up the current, steep down it
            const float strong = 0.45f + 0.9f * noise ({ x * 0.5f, 7.0f, z * 0.5f });
            return mix (0.075f, 0.20f, smooth (2.5f, 6.5f, d)) * strong * crest + 0.38f * (fbm ({ x * 0.20f, 5.0f, z * 0.20f }, 2) - 0.5f) * smooth (4.0f, 9.0f, d) - 0.05f;
        }

        /** (`stop`: given up half way, and not to be used.) */
        void make (const std::atomic<bool>* stop = nullptr)
        {
            auto halted = [stop] { return stop != nullptr && stop->load (std::memory_order_relaxed); };
            static constexpr float reach = 14.5f, cell_ = 0.095f;
            // ---- the sand
            {
                begin (sand, {}, false);
                const int n = (int) (reach / cell_); std::vector<std::uint32_t> id ((size_t) ((2 * n + 1) * (2 * n + 1)), 0xffffffffu);
                auto place = [&] (int i, int j) -> std::uint32_t& { return id[(size_t) ((j + n) * (2 * n + 1) + i + n)]; };
                for (int j = -n; j <= n; ++j) for (int i = -n; i <= n; ++i)
                {
                    const float x = (float) i * cell_ - 0.5f, z = (float) j * cell_;
                    if ((float) (i * i + j * j) > (float) (n * n)) continue;
                    const float e = 0.05f, h = high (x, z);
                    place (i, j) = (std::uint32_t) v.size(); v.push_back ({ { x, h, z }, unit ({ (high (x - e, z) - high (x + e, z)) / (2 * e), 1.0f, (high (x, z - e) - high (x, z + e)) / (2 * e) }), x, z });
                }
                for (int j = -n; j < n; ++j) for (int i = -n; i < n; ++i)
                {
                    const auto a = place (i, j), b = place (i + 1, j), c = place (i, j + 1), d = place (i + 1, j + 1);
                    if (a == 0xffffffffu || b == 0xffffffffu || c == 0xffffffffu || d == 0xffffffffu) continue;
                    for (auto q : { a, c, d, a, d, b }) t.push_back (q);
                }
                end();
            }
            if (halted()) return;
            // ---- stones and rubble: many small, fewer large, the large ones farther off
            for (int k = 0; k < 330; ++k)
            {
                const float a = 2.39996f * (float) k + 1.1f * hash (k, 1, 51), far_ = std::sqrt (hash (k, 2, 51)), d = 2.6f + 10.5f * far_, r = k < 14 ? 0.55f + 0.75f * hash (k, 3, 51) : 0.055f + 0.24f * std::pow (hash (k, 3, 51), 3.0f), dd = k < 14 ? 7.4f + 5.2f * hash (k, 2, 51) : d;
                boulder (k, { dd * std::cos (a) - 0.5f, 0.0f, dd * std::sin (a) }, r);
            }
            if (halted()) return;
            // ---- shells: what it has eaten
            for (int k = 0; k < 17; ++k)
            {
                const float a = 2.39996f * (float) k + 0.35f, d = 4.4f + 5.6f * hash (k, 1, 52); const V3 at { d * std::cos (a) - 0.5f, 0.0f, d * std::sin (a) };
                if (k % 5 < 3) clam (k, at, 0.30f + 0.32f * hash (k, 2, 52)); else turret (k, at, 0.62f + 0.55f * hash (k, 2, 52));
            }
            starfish (0, { 5.9f, 0, -3.6f }, 1.05f); starfish (1, { -7.2f, 0, 3.4f }, 0.85f); starfish (2, { 1.5f, 0, 7.6f }, 0.95f);
            // ---- corals and grass, all round, far enough to be soft
            for (int k = 0; k < 11; ++k) { const float a = 2.0f * pi * ((float) k + 0.7f * hash (k, 1, 53)) / 11.0f, d = 10.6f + 2.9f * hash (k, 2, 53); if (k % 3 == 0) staghorn (k, { d * std::cos (a), 0, d * std::sin (a) }); else head (k, { d * std::cos (a), 0, d * std::sin (a) }, 1.3f + 1.5f * hash (k, 3, 53)); }
            for (int k = 0; k < 16; ++k) { const float a = 2.0f * pi * ((float) k + 0.8f * hash (k, 1, 54)) / 16.0f, d = 9.4f + 3.8f * hash (k, 2, 54); tuft (k, { d * std::cos (a), 0, d * std::sin (a) }); }
            for (int k = 0; k < 260; ++k) specks.push_back ({ { -13.0f + 26.0f * hash (k, 1, 55), 0.5f + 8.5f * hash (k, 2, 55), -13.0f + 26.0f * hash (k, 3, 55) }, 0.012f + 0.030f * std::pow (hash (k, 4, 55), 3.0f) });

            if (halted()) return;
            // ---- the animal's shell: pits in rows not quite straight, each with a low rim, granules between. Its colour holds
            //      a number of each pit's own, how deep in a pit a point is, and the granules
            shell.tiled = true;
            shell.bake (768, 768, [&] (float gu, float gv)
            {
                static constexpr int big = 46, small = 170;
                auto nearest_ = [] (float x, float y, int n, int salt, float& own) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.2f + 0.6f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.2f + 0.6f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { best = d; own = hash (a, b, salt + 2); } } return best; };
                float own = 0, own2 = 0; const float d = nearest_ (gu * big, gv * big, big, 81, own), e = nearest_ (gu * small, gv * small, small, 85, own2);
                const float size = 0.09f + 0.17f * own * own, pit = smooth (size, size * 0.45f, d), rim = std::exp (-std::pow ((d - size * 1.35f) / 0.07f, 2.0f)), granule = std::sqrt (std::max (0.0f, 1.0f - e * e * 3.0f)) * (0.6f + 0.6f * own2);
                return Relief::Made { -0.0085f * pit + 0.0030f * rim + 0.0022f * granule * (1.0f - pit), { own, pit, granule }, 1.0f, 1.0f };
            }, 0.014f, 0.0050f, stop);
            if (halted()) return;

            // ---- the grains, on a tile that repeats
            static constexpr int cells = 150;
            grains.tiled = true;
            grains.bake (1024, 1024, [&] (float gu, float gv)
            {
                const float x = gu * cells, y = gv * cells; const int cx = (int) std::floor (x), cy = (int) std::floor (y);
                float best = 9.0f, own = 0.0f, own2 = 0.0f, lean = 0.0f;
                for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
                {
                    const int a = (cx + i + cells) % cells, b = (cy + j + cells) % cells;
                    const float dx = (float) (cx + i) + 0.15f + 0.7f * hash (a, b, 61) - x, dy = (float) (cy + j) + 0.15f + 0.7f * hash (a, b, 62) - y, r = 0.42f + 0.42f * hash (a, b, 63), s = 0.7f + 0.6f * hash (a, b, 66), d = std::sqrt (dx * dx * s + dy * dy / s) / r;
                    if (d < best) { best = d; own = hash (a, b, 64); own2 = hash (a, b, 65); lean = dx / r; }
                }
                static const V3 ivory = hue (0xe9dcc0), honey = hue (0xc79a5e), grey = hue (0x9a948a), white = hue (0xfaf6ea), pink = hue (0xdf9f90), dark = hue (0x3b332c), brown = hue (0x86603f);
                V3 c = own < 0.46f ? ivory : own < 0.66f ? honey : own < 0.76f ? grey : own < 0.86f ? white : own < 0.91f ? pink : own < 0.955f ? dark : brown;
                c = c * (0.72f + 0.42f * own2);
                const float dome = std::sqrt (std::max (0.0f, 1.0f - best * best));
                return Relief::Made { 0.0033f * dome * (0.6f + 0.6f * own2) + 0.0010f * lean * dome, c * mix (0.52f, 1.0f, smooth (0.0f, 0.55f, dome)), own2 > 0.90f ? 1.0f : 0.25f, own < 0.86f && own > 0.76f ? 1.0f : 0.4f };
            }, 0.006f, 0.0016f, stop);
        }

    private:
        Thing now;
        void begin (Kind k, V3 at, bool tall, float own = 0.0f) { now = { k, (std::uint32_t) t.size() / 3, 0, at, tall, own }; }
        void end() { now.last = (std::uint32_t) t.size() / 3; of.resize (now.last, (std::uint16_t) things.size()); things.push_back (now); }

        /** A sheet of nu by nv: fn (u, v) gives the place. */
        template <typename Fn>
        void sheet (int nu, int nv, Fn&& fn)
        {
            const auto base = (std::uint32_t) v.size();
            for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) { Point p; p.u = (float) i / (float) nu; p.v = (float) j / (float) nv; p.p = fn (p.u, p.v); v.push_back (p); }
            std::vector<V3> sum ((size_t) ((nu + 1) * (nv + 1)));
            for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i)
            {
                const std::uint32_t a = (std::uint32_t) (j * (nu + 1) + i), b = a + 1, c = a + (std::uint32_t) nu + 1, d = c + 1;
                for (auto q : { std::array<std::uint32_t, 3> { a, c, d }, { a, d, b } })
                {
                    const V3 k = cross (v[base + q[1]].p - v[base + q[0]].p, v[base + q[2]].p - v[base + q[0]].p);
                    if (dot (k, k) < 1.0e-16f) continue;
                    for (auto i_ : q) { sum[i_] = sum[i_] + k; t.push_back (base + i_); }
                }
            }
            // (a sheet that closes on itself is smooth there)
            for (int j = 0; j <= nv; ++j) { auto &a = sum[(size_t) (j * (nu + 1))], &b = sum[(size_t) (j * (nu + 1) + nu)]; if (length (v[base + (size_t) (j * (nu + 1))].p - v[base + (size_t) (j * (nu + 1) + nu)].p) < 1.0e-4f) a = b = a + b; }
            for (size_t i = 0; i < sum.size(); ++i) v[base + i].n = unit (sum[i]);
        }
        static Xf turned (int k, int salt, float tilt) { return Xf::about ({}, { 0, 1, 0 }, 6.2832f * hash (k, salt, 71)) * Xf::about ({}, unit ({ hash (k, salt, 72) - 0.5f, 0.0f, hash (k, salt, 73) - 0.5f }), tilt); }

        void boulder (int k, V3 at, float r)
        {
            const float own = hash (k, 4, 51); const Kind kind = own < 0.36f ? rubble : own < 0.55f ? crust : stone;
            begin (kind, at, false, hash (k, 9, 51));
            const V3 s { r * (0.8f + 0.5f * hash (k, 5, 51)), r * (0.55f + 0.35f * hash (k, 6, 51)), r * (0.8f + 0.5f * hash (k, 7, 51)) }; const Xf x = turned (k, 5, 0.5f * hash (k, 8, 51)); const V3 salt { (float) k * 3.1f, 1.0f, 2.0f };
            const int n = r > 0.5f ? 64 : r > 0.16f ? 30 : 14; const float rough = kind == stone ? 0.35f : 0.75f, up = high (at.x, at.z) + s.y * mix (0.25f, 0.62f, hash (k, 10, 51));
            sheet (n, n * 2 / 3, [&] (float u, float q)
            {
                const float th = u * 2.0f * pi, ph = q * pi; const V3 d { std::sin (ph) * std::cos (th), std::cos (ph), std::sin (ph) * std::sin (th) };
                float h = 1.0f + rough * (fbm (d * 1.4f + salt, 3) - 0.5f);
                if (r > 0.16f && kind != stone) h -= 0.10f * smooth (0.42f, 0.10f, cell (d * 3.2f + salt).first);
                return x.dir (d * s * h) + at + V3 { 0, up, 0 };
            });
            end();
        }
        void clam (int k, V3 at, float r)
        {
            begin (cockle, at, false, hash (k, 3, 52));
            const bool face = hash (k, 4, 52) > 0.35f; const Xf x = turned (k, 6, (face ? 0.35f : pi - 0.30f) * (0.6f + 0.6f * hash (k, 5, 52))); const float up = high (at.x, at.z) + (face ? 0.02f : 0.42f * r);
            sheet (96, 26, [&] (float u, float q)
            {
                const float a = (u - 0.5f) * 2.5f, e = 1.0f - 0.10f * a * a, rib = 0.035f * q * std::abs (std::sin (u * 21.0f * pi)), rr = std::pow (q, 0.9f) * e + 0.02f * std::sin (u * 42.0f * pi) * smooth (0.9f, 1.0f, q);
                return x.dir (V3 { std::sin (a) * rr, 0.62f * std::sqrt (std::max (0.0f, 1.0f - std::pow (1.0f - q, 2.2f))) * (1.0f - q * q * 0.95f) * (1.0f - 0.16f * a * a) + rib, std::cos (a) * rr - 0.45f } * r) + at + V3 { 0, up, 0 };
            });
            end();
        }
        void turret (int k, V3 at, float l)
        {
            begin (spiral, at, false, hash (k, 3, 52));
            const Xf x = turned (k, 7, 0.0f) * Xf::about ({}, { 0, 0, 1 }, 1.45f + 0.10f * hash (k, 5, 52)); const float up = high (at.x, at.z) + 0.13f * l;
            sheet (18, 150, [&] (float u, float q)
            {
                const float turns = 8.0f, g = std::pow (0.035f, 1.0f - q), a = q * turns * 2.0f * pi, th = u * 2.0f * pi, tube = 0.155f * g * (1.0f + 0.05f * std::sin (a * 7.0f) + 0.04f * std::cos (th * 6.0f));
                const float rad = 0.125f * g + tube * std::cos (th), y = (1.0f - g) * 1.0f - 0.45f + tube * 1.15f * std::sin (th);
                return x.dir (V3 { rad * std::cos (a), y, rad * std::sin (a) } * l) + at + V3 { 0, up, 0 };
            });
            end();
        }
        void starfish (int k, V3 at, float r)
        {
            begin (star, at, false, hash (k, 1, 56));
            const float turn = 6.2832f * hash (k, 2, 56);
            sheet (150, 26, [&] (float u, float q)
            {
                const float a = u * 2.0f * pi, five = std::cos (2.5f * a), w = std::pow (std::abs (five), 2.2f), out = r * mix (0.30f, 1.0f, w) * (1.0f + 0.06f * std::sin (a * 1.0f + (float) k)), d = q * out;
                const float side = std::abs (std::sin (std::remainder (a, 2.0f * pi / 5.0f))) * d, half = r * mix (0.30f, 0.055f, clamp01 (d / r)), dome = 0.22f * r * mix (1.0f, 0.42f, clamp01 (d / r)) * std::sqrt (std::max (0.0f, 1.0f - std::pow (clamp01 (side / std::max (0.02f, half)), 2.4f)));
                const Cell c = cell (V3 { d * std::cos (a), 0.0f, d * std::sin (a) } * (13.0f / r)); const float bumps = 0.016f * r * smooth (0.42f, 0.10f, c.first) * smooth (1.0f, 0.86f, q);
                const float x = d * std::cos (a + turn), z = d * std::sin (a + turn);
                return V3 { at.x + x, high (at.x + x, at.z + z) + dome * smooth (1.0f, 0.93f, q) + bumps, at.z + z };
            });
            end();
        }
        void head (int k, V3 at, float r)
        {
            begin (coral, at, true, hash (k, 4, 53));
            const V3 salt { (float) k * 2.7f, 4.0f, 1.0f };
            sheet (110, 66, [&] (float u, float q)
            {
                const float th = u * 2.0f * pi, ph = q * pi * 0.62f; const V3 d { std::sin (ph) * std::cos (th), std::cos (ph), std::sin (ph) * std::sin (th) };
                const float h = 1.0f + 0.34f * (fbm (d * 1.5f + salt, 2) - 0.5f) + 0.050f * (creased (d * 6.0f + salt, 1) - 0.7f);
                return at + V3 { d.x * r * 1.15f, d.y * r * 0.95f - 0.18f * r, d.z * r * 1.15f } * h;
            });
            end();
        }
        void staghorn (int k, V3 at)
        {
            begin (horn, at, true, hash (k, 4, 53));
            for (int b = 0; b < 34; ++b)
            {
                const float a = 2.39996f * (float) b, out = 0.25f + 1.15f * std::sqrt (((float) b + 0.5f) / 34.0f), l = 1.5f + 1.1f * hash (k, b, 57); const V3 root = at + V3 { out * 0.5f * std::cos (a), -0.1f, out * 0.5f * std::sin (a) }, go = unit (V3 { 0.62f * out * std::cos (a), 1.0f, 0.62f * out * std::sin (a) } + V3 { hash (k, b, 58) - 0.5f, 0, hash (k, b, 59) - 0.5f } * 0.6f), s = unit (cross (go, V3 { 0.3f, 0.1f, 1.0f })), o = cross (s, go);
                sheet (8, 12, [&] (float u, float q) { const float th = u * 2.0f * pi, w = mix (0.125f, 0.060f, q) * std::sqrt (std::max (0.0f, 1.0f - std::pow (q, 9.0f))); return root + go * (l * q) + V3 { 0, 0.10f * q * q, 0 } + (s * std::cos (th) + o * std::sin (th)) * w; });
            }
            end();
        }
        void tuft (int k, V3 at)
        {
            begin (grass, at, true, hash (k, 3, 54));
            for (int b = 0; b < 13; ++b)
            {
                const float a = 6.2832f * hash (k, b, 74), l = 1.5f + 2.3f * hash (k, b, 75), w = 0.050f + 0.045f * hash (k, b, 76); const V3 root = at + V3 { 0.75f * (hash (k, b, 77) - 0.5f), high (at.x, at.z) - 0.05f, 0.75f * (hash (k, b, 78) - 0.5f) }, across { std::cos (a), 0, std::sin (a) }, sway { 0.50f + 0.3f * hash (k, b, 79), 0, 0.22f * (hash (k, b, 80) - 0.5f) };
                sheet (2, 18, [&] (float u, float q) { return root + V3 { 0, l * q * (1.0f - 0.12f * q), 0 } + sway * (l * 0.34f * q * q) + V3 { 0.10f * std::sin (q * 5.0f + (float) b), 0, 0.10f * std::cos (q * 4.0f + (float) b) } * q + across * ((u - 0.5f) * 2.0f * w * std::sqrt (std::max (0.0f, 1.0f - std::pow (q, 6.0f)))); });
            }
            end();
        }
    };

    //==============================================================================
    /** The sea floor and the water behind the animal, pass by pass. */
    class SeaFloor : public Ground
    {
    public:
        std::shared_ptr<const Sea> sea;
        static constexpr V3 lamp { 0.36f, 0.84f, -0.42f };

        void begin (const View& view_, int width, int height, const Look& l, bool plain)
        {
            look = l; start (view_, width, height, plain); opening = 0.32f; focus = 14.8f; beyond = 1.0f / 60.0f;
            // what is tall and on the near side would stand in front of the animal: it is left out
            const Camera c (view_, w, h); const V3 flat = unit (V3 { c.forward.x, 0, c.forward.z });
            shown.clear(); number.clear();
            for (size_t k = 0; k < sea->things.size(); ++k)
            {
                const auto& q = sea->things[k];
                if (q.tall && dot (q.at, flat) < 3.0f) continue;
                shown.insert (shown.end(), sea->t.begin() + q.first * 3, sea->t.begin() + q.last * 3); number.insert (number.end(), q.last - q.first, (std::uint16_t) k);
            }
        }
        static V3 sink (const Look& l) noexcept { return { std::exp (-3.0f * l.depth), std::exp (-1.15f * l.depth), std::exp (-0.50f * l.depth) }; }

    private:
        Look look; LampMap map; V3 toLamp; std::vector<std::uint32_t> shown; std::vector<std::uint16_t> number; bool mapDrawn = false;

        bool things() override
        {
            toLamp = unit (lamp);
            if (! coarse) { const V3 a = unit (cross (toLamp, V3 { 0, 1, 0 })), b = cross (toLamp, a); toLamp = unit (toLamp + a * (0.05f * shift.lampA) + b * (0.05f * shift.lampB)); }
            map.middle = { -0.5f, 0.6f, 0.0f }; map.half = 14.5f;
            map.draw (sea->v, shown, toLamp, coarse ? 512 : 1536);
            if (stopped()) return false;
            see (sea->v, shown);
            for (std::uint32_t k = 0; k < (std::uint32_t) sea->specks.size(); ++k) if (dot (sea->specks[k].first, lens.forward) > -1.5f) disc (sea->specks[k].first, sea->specks[k].second, k);
            return true;
        }

        /** The water itself, looked along a ray as far as something: its colour, and the shafts of light in it. */
        V3 water (V3 ray, float far_, float jitter) const noexcept
        {
            const float dim = std::exp (-1.7f * look.depth), z = std::max (0.05f, dot (ray, lens.forward)), ay = dot (ray, lens.upward) / z * view.zoom * 0.5f;
            V3 back = mix (look.waterLow, look.waterHigh, std::pow (smooth (-0.40f, 0.42f, ray.y), 2.0f));
            if (look.light) return back * mix (0.97f, 1.0f, smooth (-0.5f, 0.5f, ay));
            float shaft = 0.0f;
            for (int k = 0; k < 5; ++k)
            {
                const float d = 7.0f + 17.0f * ((float) k + jitter) / 5.0f; if (d > far_) break;
                const V3 p = lens.from + ray * d; const float n = sea->net.on ({ p.x * 0.31f, p.y * 0.31f, p.z * 0.31f }, toLamp);
                shaft += std::max (0.0f, n - 0.75f) * smooth (0.2f, 6.5f, p.y) * std::exp (-0.045f * d);
            }
            back = back + look.waterHigh * (shaft * 0.55f);
            return back * mix (1.0f, dim, 0.8f);
        }
        V3 fogged (V3 c, V3 p, V3 ray, float jitter) const noexcept
        {
            const float d = length (p - lens.from), far_ = std::max (0.0f, d - 13.0f); const V3 back = water (ray, d, jitter);
            const V3 flat = unit (V3 { lens.forward.x, 0, lens.forward.z }); const float edge = smooth (12.0f, 14.3f, length (V3 { p.x + 0.5f, 0, p.z })), behind = smooth (5.0f, 13.5f, dot (V3 { p.x + 0.5f, 0, p.z }, flat));
            const V3 t = look.light ? V3 { 1, 1, 1 } * std::exp (-0.085f * far_) : V3 { std::exp (-0.190f * far_), std::exp (-0.110f * far_), std::exp (-0.095f * far_) }, k = t * (1.0f - edge) * (1.0f - 0.75f * behind);
            return c * k + back * (V3 { 1, 1, 1 } - k);
        }

        V3 seen (std::uint32_t id, float px, float py, V3 ray) const override
        {
            const float jitter = coarse ? 0.5f : hash ((int) px, (int) py, 7 + (int) (shift.x * 4096.0f));
            if (id == none) return water (ray, 40.0f, jitter);
            if (id >= round)
            {
                const auto& s = sea->specks[id - round]; const float on = sea->net.on (s.first * 0.42f, toLamp);
                return fogged (look.light ? look.waterHigh * 0.8f : V3 { 0.50f, 0.72f, 0.76f } * ((0.10f + 0.55f * std::max (0.0f, on - 0.5f)) * std::exp (-1.7f * look.depth)), s.first, ray, jitter);
            }
            float l0, l1, l2; shares (shown, id, px, py, l0, l1, l2);
            const auto &a = sea->v[shown[id * 3]], &b = sea->v[shown[id * 3 + 1]], &c = sea->v[shown[id * 3 + 2]];
            const V3 p = a.p * l0 + b.p * l1 + c.p * l2, toEye = -ray; V3 n = unit (a.n * l0 + b.n * l1 + c.n * l2);
            const float u = a.u * l0 + b.u * l1 + c.u * l2, v = a.v * l0 + b.v * l1 + c.v * l2;
            const auto& thing = sea->things[number[id]]; const float own = thing.own;
            if (thing.kind != Sea::sand && dot (n, toEye) < 0) n = -n;

            V3 colour; float rough = 0.6f, shine = 0.35f, thin = 0.0f, hollow = 1.0f, sparkle = 0.0f;
            const V3 q = p - thing.at;
            auto bumped = [&n] (V3 at, float k, float strong) { const float e = 0.35f, h0 = noise (at * k); const V3 g { noise ((at * k) + V3 { e, 0, 0 }) - h0, noise ((at * k) + V3 { 0, e, 0 }) - h0, noise ((at * k) + V3 { 0, 0, e }) - h0 }; n = unit (n - (g - n * dot (g, n)) * (strong / e)); };
            switch (thing.kind)
            {
                case Sea::sand:
                {
                    // the grains, twice: near and, turned, over them where the tile would show
                    const auto g = sea->grains.at (u * 0.20f, v * 0.20f), g2 = sea->grains.at ((u * 0.81f - v * 0.59f) * 0.155f + 0.3f, (u * 0.59f + v * 0.81f) * 0.155f + 0.6f); const float k = smooth (0.35f, 0.65f, noise ({ u * 0.8f, 3.0f, v * 0.8f }));
                    colour = mix (g.colour, g2.colour, k) * mix (V3 { 1, 1, 1 }, look.sand * 2.3f, 0.75f); hollow = mix (g.hollow, g2.hollow, k);
                    const float hu = mix (g.hu * 0.20f, (g2.hu * 0.81f + g2.hv * 0.59f) * 0.155f, k), hv = mix (g.hv * 0.20f, (g2.hv * 0.81f - g2.hu * 0.59f) * 0.155f, k);
                    n = unit (n + V3 { -hu, 0.0f, -hv } * 0.85f); sparkle = mix (g.gloss, g2.gloss, k);
                    // finer and darker matter gathers in the troughs
                    colour = colour * mix (0.66f, 1.08f, smooth (-0.05f, 0.09f, p.y)) * (0.86f + 0.28f * fbm ({ u * 0.6f, 1.0f, v * 0.6f }, 2));
                    rough = 0.55f; shine = 0.5f;
                    break;
                }
                case Sea::stone:
                {
                    const float f = fbm (q * 5.0f + V3 { own * 9.0f, 0, 0 }, 4), s = noise (q * 34.0f);
                    colour = mix (mix (hue (0x57534e), hue (0x8f7f6a), own), hue (0x2c2b2d), smooth (0.42f, 0.66f, f)); colour = colour * (0.80f + 0.45f * s); colour = mix (colour, hue (0xd9d2c2), 0.55f * smooth (0.66f, 0.72f, fbm (q * 9.0f + V3 { 5, 5, 5 }, 3)));
                    bumped (q, 16.0f, 0.10f); bumped (q, 45.0f, 0.06f); break;
                }
                case Sea::rubble:
                {
                    const Cell k = cell (q * 13.0f); const float pit = smooth (0.42f, 0.16f, k.first), star_ = 0.5f + 0.5f * std::cos (k.own * 40.0f + 12.0f * std::atan2 (q.z, q.x));
                    colour = mix (hue (0xd8cbb0), hue (0xa99574), fbm (q * 4.0f, 3)); colour = mix (colour, hue (0x5f4f3c), 0.62f * pit * (0.7f + 0.3f * star_)); colour = mix (colour, hue (0x6d8450), 0.45f * smooth (0.52f, 0.72f, fbm (q * 3.0f + V3 { 8, 1, 2 }, 3)));
                    hollow = 1.0f - 0.55f * pit; bumped (q, 26.0f, 0.12f); break;
                }
                case Sea::crust:
                {
                    const float f = fbm (q * 4.0f, 4); const Cell k = cell (q * 17.0f);
                    colour = mix (hue (0xa04a6e), hue (0xd98aa0), smooth (0.35f, 0.65f, f)); colour = mix (colour, hue (0xf0c9cc), 0.45f * smooth (0.10f, 0.02f, k.second - k.first)); colour = mix (colour, hue (0x77604e), smooth (0.60f, 0.68f, fbm (q * 2.4f + V3 { 3, 9, 4 }, 3)));
                    bumped (q, 21.0f, 0.11f); break;
                }
                case Sea::cockle:
                {
                    const float rings = std::sin (v * 46.0f + 2.0f * noise ({ u * 5.0f, v * 4.0f, own * 9.0f })), rib = std::abs (std::sin (u * 21.0f * pi)), band = smooth (0.45f, 0.60f, fbm ({ v * 7.0f, own * 20.0f, 1.0f }, 2));
                    colour = mix (hue (0xf3e6d0), own < 0.5f ? hue (0xc77a5b) : hue (0xb58a9c), 0.75f * band); colour = colour * (0.78f + 0.22f * rib) * (0.93f + 0.07f * rings); n = unit (n + (b.p - a.p) * (0.0f)); rough = 0.35f; shine = 0.7f; thin = 0.3f; break;
                }
                case Sea::spiral:
                {
                    const float a_ = v * 8.0f * 2.0f * pi; const float flame = smooth (0.1f, 0.6f, std::sin (a_ * 3.0f + 2.5f * std::sin (u * 2.0f * pi) + own * 6.0f));
                    colour = mix (hue (0xf0dfc0), own < 0.5f ? hue (0x8c4f2c) : hue (0x6b3a34), 0.72f * flame); colour = colour * (0.85f + 0.15f * std::sin (u * 2.0f * pi * 9.0f)); hollow = 0.45f + 0.55f * smooth (-1.0f, -0.2f, std::cos (u * 2.0f * pi)); rough = 0.28f; shine = 0.8f; break;
                }
                case Sea::star:
                {
                    const Cell k = cell (V3 { q.x, 0, q.z } * 13.0f); const V3 warm = own < 0.35f ? hue (0x2f7fc2) : hue (0xe4572e), pale = own < 0.35f ? hue (0xbfe4f5) : hue (0xffd9a0);
                    colour = mix (warm * (0.72f + 0.5f * fbm (q * 5.0f, 3)), pale, 0.85f * smooth (0.34f, 0.18f, k.first)); bumped (q, 22.0f, 0.08f); rough = 0.42f; shine = 0.5f; thin = 0.25f; break;
                }
                case Sea::grass:
                    colour = mix (hue (0x1d4a22), hue (0x86b04a), smooth (0.0f, 0.9f, v) * (0.6f + 0.5f * own)); colour = colour * (0.85f + 0.3f * noise ({ u * 9.0f, v * 40.0f, own * 7.0f })); thin = 0.9f; break;
                case Sea::coral:
                {
                    const V3 d = q * 2.6f; const float groove = creased (d + V3 { own * 7.0f, 0, 0 }, 2); colour = mix (own < 0.4f ? hue (0x7d5a3c) : own < 0.7f ? hue (0x4f7f63) : hue (0x9a5a72), own < 0.4f ? hue (0xd9b577) : own < 0.7f ? hue (0xa9d3a0) : hue (0xe3a3b2), smooth (0.45f, 0.85f, groove)); hollow = 0.35f + 0.65f * smooth (0.35f, 0.8f, groove); break;
                }
                case Sea::horn: colour = mix (own < 0.5f ? hue (0x8a6a35) : hue (0x5b4a9a), hue (0xeee0c0), smooth (0.70f, 1.0f, v)); bumped (q, 14.0f, 0.12f); break;
            }
            const V3 sunk = sink (look), key = V3 { 3.05f, 2.86f, 2.52f } * sunk, sky = (look.light ? V3 { 0.86f, 0.90f, 0.92f } : V3 { 0.30f, 0.50f, 0.60f }) * mix (V3 { 1, 1, 1 }, sunk, 0.75f), below = (look.light ? V3 { 0.60f, 0.55f, 0.48f } : V3 { 0.20f, 0.18f, 0.14f }) * sunk;
            const float nl = dot (n, toLamp), sun = map.lit (p + n * 0.02f), net = look.light ? 0.75f + 0.25f * sea->net.on (p, toLamp) : sea->net.light (p, toLamp), open = hollow * (0.55f + 0.45f * smooth (-0.10f, 0.25f, p.y + 0.12f));
            V3 total = colour * key * ((std::max (0.0f, nl) + thin * 0.5f * std::max (0.0f, -nl)) * sun * net * (0.6f + 0.4f * hollow)) + colour * mix (below, sky, 0.5f + 0.5f * n.y) * (0.72f * open);
            const V3 H = unit (toLamp + toEye); const float nh = std::max (0.0f, dot (n, H)), a2 = std::pow (rough, 4.0f), d_ = nh * nh * (a2 - 1.0f) + 1.0f;
            total = total + key * (std::min (3.0f, a2 / (pi * d_ * d_) * 0.03f) * std::max (0.0f, nl) * sun * net * shine);
            // some grains are clear, and one here and there catches the lamp
            if (sparkle > 0.5f && ! coarse) total = total + key * (0.9f * sun * net * smooth (0.80f, 0.97f, nh) * sparkle);
            // brightest where the animal is
            const float pool = smooth (10.5f, 1.5f, length (V3 { p.x + 0.5f, 0, p.z }));
            total = total * (look.light ? mix (0.34f, 0.38f, pool) : mix (0.13f, 0.42f, pool * pool));
            if (look.light) total = mix (total, look.sand * 0.95f, thing.kind == Sea::sand ? 0.52f : 0.30f);
            return fogged (total, p, ray, jitter);
        }
    };
}
