#pragma once

#include "SepiaModel.h"
#include "CreatureStudio.h"

/*  Draws Sepia's animal (CreaturePainter.h), and the sand it lives over.

    In the picture its skin is bare: the pale layer under the colour cells, white and a little like mother of pearl. The colour
    cells are alive: they open and close with the sound, so they are not drawn into the picture but laid over it by the window.
    For that each point keeps nine numbers:

      0      where along its body: 0 its tail, 1 the ends of its arms. Low pitches live at the tail, high ones at the arms
      1      which side of it: 0 left, 1 right
      2, 3   how far open the dark cells and the orange ones must be to cover it
      4, 5   how much light falls there, and how much of it is mirrored
      6      its patches (the mottle pattern)        7   its bars and its white square (the disruptive one)
      8      how much of it is skin */

namespace tonkori::fx::sepia3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x2f7780), low = hue (0x062028), sand = hue (0xa08a66);
        bool operator== (const Look& o) const noexcept { return light == o.light && length (high - o.high) < 1.0e-5f && length (low - o.low) < 1.0e-5f && length (sand - o.sand) < 1.0e-5f; }
    };

    /** The net of light a rippled surface throws, at a place on the ground. */
    inline float caustic (float x, float z) noexcept
    {
        const float wx = 1.1f * noise ({ x * 0.60f, 3.0f, z * 0.60f }), wz = 1.1f * noise ({ x * 0.60f + 9.0f, 1.0f, z * 0.60f }); float all = 0.0f;
        for (int k = 0; k < 2; ++k)
        {
            const float s = k == 0 ? 1.05f : 1.73f, px = x * s + wx * s + 5.0f * (float) k, pz = z * s - wz * s; const int cx = (int) std::floor (px), cz = (int) std::floor (pz); float one = 9.0f, two = 9.0f;
            for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const float dx = (float) (cx + i) + hash (cx + i, 81 + k, cz + j) - px, dz = (float) (cz + j) + hash (cx + i, 91 + k, cz + j) - pz, d = dx * dx + dz * dz; if (d < one) { two = one; one = d; } else two = std::min (two, d); }
            const float line = smooth (0.34f, 0.0f, std::sqrt (two) - std::sqrt (one)); all += line * line * (k == 0 ? 0.62f : 0.40f);
        }
        return 0.62f + 1.10f * all;
    }

    /** The skin's own detail, on a tile that repeats: its colour cells of both kinds, by how far each point is from the middle of
        its cell, and the fine net between them. Worked out once for all windows. */
    struct Skin
    {
        Relief tile;
        void make (const std::atomic<bool>* stop = nullptr)
        {
            tile.tiled = true;
            tile.bake (900, 900, [] (float u, float v)
            {
                static constexpr int dark = 25, orange = 34, net = 96;
                auto cells = [] (float x, float y, int n, int salt, float& number, float& second) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; second = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.10f + 0.80f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.10f + 0.80f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { second = best; best = d; number = hash (a, b, salt + 2); } else if (d < second) second = d; } return best; };
                float n1 = 0, n2 = 0, n3 = 0, s1 = 0, s2 = 0, s3 = 0; const float a = cells (u * dark, v * dark, dark, 61, n1, s1), b = cells (u * orange, v * orange, orange, 67, n2, s2), c = cells (u * net, v * net, net, 71, n3, s3), web = smooth (0.0f, 0.25f, s3 - c);
                // (a cell is a little ragged, as muscles pull it open)
                const float ragged = 0.10f * (n3 - 0.5f); const float da = clamp01 (a * (0.80f + 0.55f * n1) + ragged), db_ = clamp01 (b * (0.80f + 0.55f * n2) + ragged);
                return Relief::Made { 0.0026f * smooth (0.42f, 0.0f, a) + 0.0011f * web + 0.0016f * smooth (0.30f, 0.0f, b), { da, db_, web * (0.7f + 0.3f * n3) }, 1.0f, 1.0f };
            }, 0.014f, 0.0040f, stop);
        }
    };

    class Renderer : public Painter
    {
    public:
        std::shared_ptr<const Skin> skin; Look scheme;

        void setPose (const View& v, int width, int height, const Pose& p, bool fine)
        {
            look (v, width, height, fine ? 2 : 1); pose = p; mesh = build (p, face, fine ? 1.25f : 0.72f); place();
            toLamp = unit (V3 { 0.36f, 0.90f, -0.26f }); shadow (toLamp, { 0.3f, 0.0f, 0.0f }, 5.0f, fine ? 800 : 400);
            if (fine) { Face unused; sky (build (p, unused, 0.45f), 30, { 0.3f, 0.0f, 0.0f }, 5.0f); } else for (auto& q : mesh.v) q.ao = 0.80f;
        }
        const Face& faceNow() const noexcept { return face; }

    private:
        Face face; Pose pose; V3 toLamp;

        bool twoSided (const Triangle& t) const override { return t.mat == (std::uint8_t) Mat::lid; }
        /** The skin's tile there: how far from the middle of a dark cell, of an orange one, the net. */
        V3 cells (const Triangle& t, const At& q, V3* bend) const
        {
            if (skin == nullptr || ! q.sloped) return { 0.6f, 0.6f, 1.0f };
            float ku = 3.0f, kv = 2.2f; switch ((Mat) t.mat) { case Mat::mantle: break; case Mat::fin: ku = 0.62f; kv = 2.5f; break; case Mat::head: ku = 3.0f; kv = 1.7f; break; case Mat::arm: ku = 1.0f; kv = 1.0f; break; case Mat::funnel: ku = 1.0f; kv = 0.6f; break; default: ku = 1.0f; kv = 0.35f; break; }
            const auto g = skin->tile.at (q.u * ku, q.v * kv); if (bend != nullptr) *bend = leaned (*bend, q.pu, q.pv, g.hu * ku * 0.8f, g.hv * kv * 0.8f); return g.colour;
        }
        static V3 film (float d) { return { 0.5f + 0.5f * std::cos (6.2832f * d), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.22f + 0.12f)), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.46f + 0.30f)) }; }

        /** Its bars, its white square and the rest of its broken outline, 0 pale to 1 dark, 0.5 neither. */
        float bars (const Triangle& t, const At& q) const
        {
            const auto mat = (Mat) t.mat; const float rag = 0.10f * (fbm (q.p * 3.1f, 3) - 0.5f);
            if (mat == Mat::arm) return 0.5f + 0.45f * std::sin (q.v * 21.0f + (float) (t.index & 1) * 1.6f) * smooth (0.05f, 0.25f, q.v);
            if (mat == Mat::fin) return 0.5f + 0.45f * (std::sin (q.rest.y * 44.0f + rag * 12.0f) > 0 ? 1.0f : -1.0f) * smooth (0.15f, 0.5f, q.rest.x);
            if (mat == Mat::head || mat == Mat::lid) { const float x = q.p.x - 1.62f + rag; return 0.5f + 0.5f * smooth (0.02f, 0.14f, std::abs (x + 0.02f) - 0.16f) - 0.55f * smooth (0.12f, 0.02f, std::abs (x + 0.02f) - 0.16f) * (q.p.y > 0.0f ? 1.0f : 0.3f); }
            const float at = (q.p.x - tail) / (collar - tail) + rag * 0.5f, z = std::abs (q.p.z) / std::max (0.2f, broad (clamp01 (at))) + rag; float d = 0.56f;
            auto block = [] (float x, float a, float b, float e) { return smooth (a - e, a + e, x) * smooth (b + e, b - e, x); };
            d = mix (d, 1.0f, block (at, 0.69f, 0.82f, 0.015f) * smooth (0.90f, 0.80f, z)); d = mix (d, 0.98f, block (at, 0.28f, 0.42f, 0.018f) * smooth (0.80f, 0.70f, z)); d = mix (d, 0.0f, block (at, 0.45f, 0.66f, 0.012f) * smooth (0.47f, 0.43f, z)); d = mix (d, 0.92f, block (at, 0.45f, 0.66f, 0.015f) * smooth (0.47f, 0.52f, z) * smooth (0.86f, 0.78f, z));
            d = mix (d, 0.05f, block (at, 0.86f, 0.93f, 0.012f) * smooth (0.62f, 0.54f, z)); return mix (d, 0.08f, block (at, 0.12f, 0.22f, 0.02f) * smooth (0.55f, 0.45f, z));
        }

        V3 colour (const Triangle& t, const At& q, std::array<float, 9>& own) const override
        {
            static const V3 white = hue (0xddd3c2), blush = hue (0xd9b098), cream = hue (0xe8dfce), rose = hue (0xe7a79a), night = hue (0x0a0d10);
            const auto mat = (Mat) t.mat; if (mat == Mat::eye) return eye_ (q);
            const V3 even = dot (q.n, q.toEye) < 0 && mat == Mat::lid ? -q.n : q.n; V3 n = even; const V3 g = cells (t, q, &n); const float ne = std::max (0.0f, dot (n, q.toEye)), flat = std::max (0.0f, dot (even, q.toEye)); const bool light = scheme.light;

            // ---- the light: the sun through the rippled surface; the water all round; and what the sand gives back
            float deep = 0.0f; const float nl = dot (n, toLamp), seen = lampOn (q.p + even * 0.06f, 0.05f, deep, over > 1 ? hash ((int) (q.p.x * 311.0f), (int) (q.p.y * 311.0f), (int) (q.p.z * 311.0f)) * 6.2832f : 0.4f), shade = seen * smooth (-0.05f, 0.22f, dot (even, toLamp));
            const float net = mix (1.0f, caustic (q.p.x - q.p.y * toLamp.x / toLamp.y, q.p.z - q.p.y * toLamp.z / toLamp.y), light ? 0.42f : 0.55f);
            const V3 lamp = light ? V3 { 1.95f, 1.90f, 1.72f } : V3 { 1.10f, 1.45f, 1.36f }, skyC = light ? V3 { 0.62f, 0.78f, 0.80f } : V3 { 0.20f, 0.44f, 0.50f }, below = light ? V3 { 0.52f, 0.47f, 0.38f } : V3 { 0.12f, 0.15f, 0.12f }, rim = light ? V3 { 0.70f, 0.85f, 0.86f } : V3 { 0.36f, 0.92f, 1.0f };
            const V3 all = lamp * (std::max (0.0f, 0.12f + 0.88f * nl) * shade * net) + mix (below, skyC, 0.5f + 0.5f * n.y) * (0.95f * q.ao); const V3 H = unit (toLamp + q.toEye); const float nh = std::max (0.0f, dot (n, H)), mh = std::max (0.0f, dot (unit (even * 0.6f + n * 0.4f), H));
            const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const float f0 = 0.022f + 0.55f * std::pow (std::min (0.92f, 1.0f - ne), 5.0f); const V3 sheen = lamp * ((0.045f * std::pow (nh, 34.0f) + 0.60f * std::pow (mh, 420.0f)) * shade) + mix (below, skyC * 1.3f, smooth (-0.5f, 0.7f, R.y)) * f0;

            // ---- the bare skin: white, warm where it is thin, with a film's colours over it
            const float under = smooth (0.15f, -0.55f, even.y); V3 base = mix (white, blush, 0.30f + 0.35f * fbm (q.p * 1.5f, 3)); float thin = 0.6f, isSkin = 1.0f, pearl = 0.10f;
            switch (mat)
            {
                case Mat::fin: base = mix (cream, blush, 0.25f); thin = 1.9f; pearl = 0.16f; isSkin = 1.0f - 0.60f * smooth (0.72f, 1.0f, q.rest.x); break;
                case Mat::sucker: base = mix (cream, rose, 0.40f) * mix (0.50f, 1.0f, smooth (0.95f, 0.70f, q.rest.x)); isSkin = 0.0f; thin = 0.9f; break;
                case Mat::arm: base = mix (base, rose, 0.20f + 0.35f * smooth (0.2f, 0.9f, q.rest.z)); isSkin = 1.0f - 0.85f * smooth (0.35f, 0.85f, q.rest.z); thin = 1.2f; break;
                case Mat::funnel: base = mix (cream, rose, 0.22f); base = mix (base, night, 0.85f * smooth (0.88f, 0.98f, q.v)); isSkin = 0.45f * smooth (0.80f, 0.60f, q.v); thin = 1.4f; break;
                case Mat::lid: base = mix (cream, blush, 0.3f); base = mix (base, night, 0.75f * smooth (0.93f, 0.995f, q.v)); isSkin = smooth (1.0f, 0.90f, q.v); pearl = 0.34f; break;
                case Mat::point: base = mix (white, cream, q.v); break;
                case Mat::mantle: case Mat::head: base = mix (base, cream, 0.75f * under); isSkin = 1.0f - 0.72f * under; break;
                default: break;
            }
            V3 total = base * all * (0.90f + 0.10f * g.z); const float away = clamp01 (0.6f - 0.7f * dot (even, toLamp)); total = total + base * V3 { std::exp (-0.8f * deep), std::exp (-1.7f * deep), std::exp (-1.9f * deep) } * lamp * (0.34f * thin * away);
            total = total + film (0.35f + 0.9f * (1.0f - flat) + 0.7f * fbm (q.p * 1.1f + V3 { 2, 7, 1 }, 3)) * (skyC + lamp * (0.4f * shade)) * pearl; if (mat == Mat::fin) { total = total + rim * (0.55f * smooth (0.90f, 1.0f, q.rest.x)) + cream * all * (0.40f * smooth (0.10f, 0.02f, std::abs (q.rest.x - 0.10f)) * smooth (0.55f, 0.35f, std::abs (std::fmod (q.rest.y * 24.0f, 1.0f) - 0.5f) * 2.0f)); }
            const float edge = std::pow (1.0f - flat, 3.0f) * smooth (0.0f, 0.10f, flat); total = total + mix (base, V3 { 1, 1, 1 }, 0.35f) * rim * (0.42f * edge * std::min (1.0f, thin)) + sheen;
            if (mat == Mat::head)
            {
                // its face: a cheek under each eye
                for (int k = 0; k < 2; ++k) { const V3 to = q.p - (face.eyes[k] + V3 { 0.34f, -0.50f, 0.0f }); total = total + rose * all * (0.35f * std::exp (-dot (to, to) / 0.045f)); }
            }

            // ---- what the window needs to lay its colour cells on
            float along = 0.70f * clamp01 ((q.p.x - tail) / (collar - tail)); if (mat == Mat::arm) along = 0.82f + 0.18f * q.v; else if (mat == Mat::head || mat == Mat::lid || (mat == Mat::point && t.part == (std::uint8_t) Part::head)) along = 0.68f + 0.14f * clamp01 ((q.p.x - 0.8f) / 1.7f);
            own[0] = along; own[1] = smooth (0.22f, -0.22f, q.p.z); own[2] = g.x; own[3] = g.y; own[4] = clamp01 ((all.x * 0.30f + all.y * 0.55f + all.z * 0.15f) * 0.42f); own[5] = clamp01 ((sheen.x + sheen.y + sheen.z) / 3.0f * 0.8f + 0.10f * edge);
            own[6] = smooth (0.30f, 0.70f, fbm (q.p * V3 { 1.55f, 1.1f, 1.55f } + V3 { 3, 1, 8 }, 3)); own[7] = clamp01 (bars (t, q)); own[8] = isSkin; return total;
        }

        /** An eye: gold and silver, and a pupil that is a W, wider the more there is to see. */
        V3 eye_ (const At& q) const
        {
            static const V3 silver = hue (0xc9d3cf), gold = hue (0xd9b25a), amber = hue (0x9a6a2a), teal = hue (0x3f8f93), night = hue (0x05070a), milk = hue (0xe8efe9); const bool light = scheme.light;
            const V3 r = unit (q.rest), n = q.n; const float ne = std::max (0.0f, dot (n, q.toEye));
            const int which = length (q.p - face.eyes[0]) < length (q.p - face.eyes[1]) ? 0 : 1; const V3 ex = face.eyeOut[which], ez = unit (cross (ex, V3 { 0, 1, 0 })), ey = cross (ez, ex); const V3 way { dot (q.toEye, ex), dot (q.toEye, ey), dot (q.toEye, ez) };
            // the iris lies a little way in
            const float slide = 0.17f / std::max (0.35f, way.x), iy = r.y - way.y * slide * 0.7f, iz = r.z - way.z * slide * 0.7f, rr = r.x < 0 ? 1.2f : std::sqrt (iy * iy + iz * iz), a = std::atan2 (iy, iz);
            const float thread = fbm ({ std::cos (a) * 9.0f + 20.0f, std::sin (a) * 9.0f + 20.0f, rr * 2.2f }, 4), hair = noise ({ std::cos (a) * 42.0f + 50.0f, std::sin (a) * 42.0f + 50.0f, rr * 4.0f }), low = smooth (0.45f, -0.70f, iy);
            V3 iris = mix (silver, gold, smooth (0.28f, 0.66f, thread)); iris = mix (iris, amber, 0.62f * smooth (0.05f, 0.62f, iy) + 0.25f * hair); iris = mix (iris, teal, 0.40f * smooth (0.62f, 0.84f, rr)); iris = mix (iris, milk, 0.22f * smooth (-0.18f, -0.55f, iy) * smooth (0.92f, 0.75f, rr)); iris = iris * (0.34f + 0.72f * low) * mix (1.0f, 0.55f, smooth (0.45f, 0.88f, rr)) + film_ (0.3f + 0.8f * rr + 0.4f * thread) * V3 { 0.07f, 0.10f, 0.10f };
            // the W: its middle peak and both ends stand up, two bends hang down
            const float x = iz / 0.66f, bend = 0.165f * std::cos (6.2832f * x) + 0.02f, thick = mix (0.085f, 0.420f, pose.awe * pose.awe) * std::sqrt (std::max (0.0f, 1.0f - std::pow (std::abs (x) / mix (1.02f, 0.86f, pose.awe), 4.0f))), w = smooth (0.022f, -0.022f, std::abs (iy - bend * (1.0f - 0.75f * pose.awe)) - thick) * (std::abs (x) < 1.05f ? 1.0f : 0.0f);
            V3 c = iris * (light ? 1.12f : 0.80f); c = mix (c, night, 0.985f * w); c = mix (c, night, 0.93f * smooth (0.86f, 0.985f, rr));
            const float f = 0.045f + 0.955f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f), up = dot (n, upward), rt = dot (n, right); const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const V3 mirrored = (light ? V3 { 0.9f, 0.95f, 0.95f } : V3 { 0.28f, 0.58f, 0.62f }) * (f * 0.9f * smooth (-0.4f, 0.8f, R.y));
            const float one = std::sqrt ((rt + 0.28f) * (rt + 0.28f) + (up - 0.40f) * (up - 0.40f) * 1.25f), two = std::sqrt ((rt - 0.36f) * (rt - 0.36f) + (up + 0.30f) * (up + 0.30f)), g1 = 0.96f * smooth (0.195f, 0.150f, one), g2 = 0.70f * smooth (0.105f, 0.055f, two);
            c = mix (c + mirrored, V3 { 1.9f, 1.95f, 1.95f }, g1); c = mix (c, V3 { 1.2f, 1.32f, 1.34f }, g2); return c * (1.0f - 0.62f * smooth (0.22f, 0.78f, r.y) * (1.0f - g1));
        }
        static V3 film_ (float d) { return film (d); }
    };

    //==============================================================================
    /** The ground: sand in low ripples, with small stones and broken shell in it, under the net of light the surface throws; far
        off it goes into the water. Where the view is up from it, the water itself. */
    inline void drawBed (Painting& out, const View& view, int width, int height, const Look& look)
    {
        out.size (width, height); const Camera cam (view, width, height); const V3 toLamp = unit (V3 { 0.36f, 0.90f, -0.26f }); const bool light = look.light;
        const V3 lamp = light ? V3 { 1.30f, 1.26f, 1.12f } : V3 { 0.98f, 1.14f, 1.00f }, round = light ? V3 { 0.42f, 0.50f, 0.50f } : V3 { 0.08f, 0.17f, 0.19f }, pale = look.sand * 1.25f, dark = look.sand * 0.55f; const float fog = light ? 0.040f : 0.055f;
        // how high the sand lies, and how it slopes: ripples, bent and uneven, on a slow swell
        struct Lie { float high, sx, sz; };
        auto lie = [] (float x, float z, float fine, float e)
        {
            const float warp = 1.5f * noise ({ x * 0.23f, 1.0f, z * 0.23f }) + 0.5f * noise ({ x * 0.7f + 4.0f, 2.0f, z * 0.7f }), a = (x * 0.55f + z * 0.95f) * 2.7f + warp * 3.6f, s = 0.5f + 0.5f * std::sin (a), tall = 0.085f * (0.45f + 0.75f * noise ({ x * 0.31f + 8.0f, 5.0f, z * 0.31f })), root = std::pow (s, 0.6f), by = tall * 1.6f * root * 0.5f * std::cos (a) * 2.7f;
            Lie q { tall * root * s + 0.12f * noise ({ x * 0.35f, 9.0f, z * 0.35f }), by * 0.55f, by * 0.95f };
            if (fine > 0.0f) { auto g = [] (float u, float v) { return 0.013f * noise ({ u * 13.0f, 4.0f, v * 13.0f }); }; const float g0 = g (x, z), k = fine / e; q.high += fine * g0; q.sx += (g (x + e, z) - g0) * k; q.sz += (g (x, z + e) - g0) * k; } return q;
        };
        auto beyond = [&] (float ax, float ay) { const float up = smooth (-0.25f, 0.75f, ay); V3 c = mix (look.low, look.high, 0.35f + 0.65f * up); const float sx = ax + 0.12f, sy = 1.25f - ay, shaft = std::pow (clamp01 (1.7f * fbm ({ sx / sy * 7.0f + view.yaw + 11.0f, sy * 0.35f, 4.0f }, 4) - 0.55f), 1.6f); return c + look.high * (shaft * (light ? 0.25f : 0.55f) * smooth (-0.4f, 0.5f, ay)); };
        for (int y = 0; y < height && ! out.stopped(); ++y)
            for (int x = 0; x < width; ++x)
            {
                const float ax = ((float) x + 0.5f - cam.midX) / (float) height, ay = (cam.midY - (float) y - 0.5f) / (float) height; const V3 ray = unit (cam.forward * cam.scale + cam.right * ((float) x + 0.5f - cam.midX) + cam.upward * (cam.midY - (float) y - 0.5f)); V3 c = beyond (ax, ay);
                if (ray.y < -0.004f)
                {
                    const float far_ = (floorAt - cam.eye.y) / ray.y; const V3 p = cam.eye + ray * far_;
                    if (far_ > 0.0f && far_ < 120.0f)
                    {
                        // (detail finer than a pixel is left out, so the distance is still)
                        const float pixel = far_ / cam.scale / std::max (0.12f, -ray.y), fine = smooth (0.060f, 0.012f, pixel), e = std::max (0.012f, pixel * 0.8f); const auto ground = lie (p.x, p.z, fine, e); const float h0 = ground.high; V3 n = unit (V3 { -ground.sx, 1.0f, -ground.sz });
                        const float grain = hash ((int) std::floor (p.x * 74.0f), 1, (int) std::floor (p.z * 74.0f)), hollow = smooth (0.02f, 0.16f, h0), tone = fbm ({ p.x * 0.8f, 2.0f, p.z * 0.8f }, 3); V3 base = mix (dark, pale, clamp01 (0.25f + 0.45f * hollow + 0.45f * tone)); base = base * (1.0f + 0.26f * (grain - 0.5f) * fine);
                        float gloss = 0.0f, hides = 0.0f; V3 lies = n;
                        // stones and shell, of three sizes; each a low dome with a shadow beside it
                        for (int size = 0; size < 3; ++size)
                        {
                            const float every = size == 0 ? 1.9f : (size == 1 ? 0.66f : 0.21f), chance = size == 0 ? 0.24f : (size == 1 ? 0.30f : 0.38f); if (pixel > every * 0.22f) continue; const int cx = (int) std::floor (p.x / every), cz = (int) std::floor (p.z / every);
                            for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
                            {
                                const int a = cx + i, b = cz + j, s = 31 + size * 7; if (hash (a, s, b) > chance) continue; const float own = hash (a, s + 1, b), r = every * (0.13f + 0.20f * own * own), mx = ((float) a + 0.2f + 0.6f * hash (a, s + 2, b)) * every, mz = ((float) b + 0.2f + 0.6f * hash (a, s + 3, b)) * every, turn = own * 40.0f;
                                float dx = (p.x - mx) / r, dz = (p.z - mz) / r; const float cs = std::cos (turn), sn = std::sin (turn), px = dx * cs + dz * sn, pz = (dz * cs - dx * sn) * (1.25f + 0.5f * hash (a, s + 4, b)), wob = 1.0f + 0.16f * (noise ({ px * 1.7f + own * 90.0f, 1.0f, pz * 1.7f }) - 0.5f) * 2.0f, d = std::sqrt (px * px + pz * pz) / wob;
                                { const float ux = dx + toLamp.x * 0.55f, uz = dz + toLamp.z * 0.55f, sd = std::sqrt (ux * ux + uz * uz); hides = std::max (hides, (size == 2 ? 0.45f : 0.62f) * smooth (1.30f, 0.85f, sd)); }
                                if (d < 1.0f)
                                {
                                    const float up = std::sqrt (1.0f - d * d); const V3 dome = unit (V3 { dx * 0.95f, 0.35f + 0.9f * up, dz * 0.95f }); const float kind = hash (a, s + 5, b); const V3 stone = kind < 0.35f ? mix (look.sand, V3 { 0.78f, 0.72f, 0.62f }, 0.6f) : (kind < 0.7f ? look.sand * 0.45f + V3 { 0.03f, 0.03f, 0.035f } : mix (look.sand, V3 { 0.50f, 0.26f, 0.18f }, 0.45f)); const float vein = fbm ({ px * 2.6f + own * 30.0f, 3.0f, pz * 2.6f }, 3), on = smooth (1.0f, 0.90f, d);
                                    base = mix (base, stone * (0.65f + 0.7f * vein), on); lies = unit (mix (lies, dome, on)); gloss = std::max (gloss, on * 0.4f); hides *= 1.0f - on * smooth (0.2f, 0.7f, up); hides = std::max (hides, on * 0.35f * smooth (0.55f, 0.15f, up));
                                }
                            }
                        }
                        const float nl = std::max (0.0f, dot (lies, toLamp)), net = mix (1.0f, caustic (p.x, p.z), smooth (0.35f, 0.06f, pixel) * (light ? 0.50f : 0.62f)); const V3 H = unit (toLamp - ray); V3 s = base * (lamp * (nl * (1.0f - hides) * net) + round * (0.75f + 0.25f * hollow)) + lamp * (gloss * 0.35f * std::pow (std::max (0.0f, dot (lies, H)), 40.0f));
                        const float gone = 1.0f - std::exp (-fog * std::max (0.0f, far_ - 9.0f)); c = mix (s, c, gone);
                    }
                }
                // it is darker towards the edges, where the controls are
                const float away = smooth (0.42f, 1.10f, std::sqrt (ax * ax * 0.85f + ay * ay * 1.6f)); c = c * (1.0f - (light ? 0.10f : 0.38f) * away); if (! light) c = c * (1.0f - 0.52f * smooth (0.20f, 0.35f, std::abs (((float) y + 0.5f) / (float) height - 0.5f)));
                out.argb[(size_t) (y * width + x)] = pack (c, 1.0f, x, y);
            }
    }

    //==============================================================================
    /** What the colour cells make of one point: laid over the picture by the window. The animal's skin as it is now. */
    struct Colours
    {
        V3 dark = hue (0x1c0f0a), brown = hue (0x4a2614), orange = hue (0xc56a24), sand = hue (0xa08a66), cast { 0.62f, 0.78f, 0.60f }; bool light = false;     // cast: what the light there makes of the sand
        float hide = 0.0f, show = 0.0f;             // how far it hides, how far it shows itself
        float mottle = 0.0f, broken = 0.0f;         // which pattern it wears
        std::array<std::array<float, 64>, 2> open {};       // how open its dark cells are, along each side: 0 shut, 1 all dark

        /** Premultiplied, 0 to 1. */
        void at (const Lit& l, float& a, float& r, float& g, float& b) const noexcept
        {
            a = r = g = b = 0.0f; if (l[8] == 0) return; constexpr float k = 1.0f / 255.0f; const float skin = (float) l[8] * k, along = (float) l[0] * k * 63.0f, side = (float) l[1] * k, m = (float) l[6] * k - 0.5f, d = (float) l[7] * k - 0.5f;
            const int i = std::min (62, (int) along); const float f = along - (float) i; const float left = open[0][(size_t) i] + (open[0][(size_t) i + 1] - open[0][(size_t) i]) * f, rightO = open[1][(size_t) i] + (open[1][(size_t) i + 1] - open[1][(size_t) i]) * f;
            float o = left + (rightO - left) * side; o += mottle * 0.55f * m + broken * 1.05f * d; if (show > 0.0f) { const float stripe = std::sin ((float) l[0] * k * 74.0f + m * 7.0f); o += show * 0.42f * std::max (-0.75f, std::min (0.75f, stripe * 2.2f)); }
            o = clamp01 (o); const float ta = (float) l[2] * k, tb = (float) l[3] * k; const float inDark = clamp01 ((o * 1.10f - 0.10f - ta) * 9.0f + 0.5f) * smooth (0.0f, 0.10f, o), inOrange = clamp01 ((0.22f + 0.75f * o - tb) * 7.0f + 0.5f);
            const float lit = (float) l[4] * k * 2.4f, shine_ = (float) l[5] * k; V3 c = mix (brown, dark, smooth (0.45f, 0.95f, o)); V3 w = mix (orange, brown, smooth (0.35f, 0.85f, o)); const float cover = 1.0f - (1.0f - inDark * 0.94f) * (1.0f - inOrange * 0.70f); V3 tone = mix (w, c, inDark);
            // hiding, all of it takes the sand's colour, bare skin too, and the light on it goes flat
            const V3 like = sand * cast * (0.60f + 0.95f * (1.0f - o)); tone = mix (tone, mix (tone, like, 0.80f), hide); const float all = clamp01 (std::max (cover, hide * 0.80f)) * skin, flat = mix (lit, 0.75f * lit + 0.22f, hide);
            auto screen = [] (float v) { v = std::max (0.0f, v) * 0.82f; v = clamp01 ((v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f)); return std::sqrt (v) * (1.055f - 0.055f * v); }; const float glint = shine_ * (1.0f - 0.55f * hide) * 0.55f;
            a = all; r = screen (tone.x * flat + glint * 0.95f) * all; g = screen (tone.y * flat + glint) * all; b = screen (tone.z * flat + glint) * all;
        }
    };
}
