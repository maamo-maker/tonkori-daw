#pragma once

#include "MesonychModel.h"

/*  Draws Mesonych's animal (CreaturePainter.h), and the cold water under the ice it hangs in.

    Its skin is seen through: it takes little from the light behind it, more where it is seen along its surface, and shines
    in the colours of a thin film. Colour cells lie in it, coral and rust. What moves with the sound is not drawn into the
    picture but kept beside it, for the window to lay on (each point's nine numbers):

      0, 1   how much of each eye's light organs falls there      4      where the eye's own glints are: nothing covers them
      2      where the colour cells are, and how strongly         5      how much of the light in its gland gets there
      3      in an eye: how near the middle of its iris           6, 7   along the body, and how much of a passing band shows there */

namespace tonkori::fx::mesonych3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x175468), low = hue (0x020b14), ice = hue (0x7fc9d6);
        bool operator== (const Look& o) const noexcept { return light == o.light && length (high - o.high) < 1.0e-5f && length (low - o.low) < 1.0e-5f && length (ice - o.ice) < 1.0e-5f; }
    };

    /** The skin's own detail, on a tile that repeats: its colour cells, large and small, each with a number of its own, and the
        fine net of the skin. Worked out once for all windows. */
    struct Skin
    {
        Relief tile;
        void make (const std::atomic<bool>* stop = nullptr)
        {
            tile.tiled = true;
            tile.bake (768, 768, [] (float u, float v)
            {
                static constexpr int big = 15, small = 46, net = 110; float near_ = 9.0f, own = 0.0f;
                auto cells = [] (float x, float y, int n, int salt, float& number, float& second) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; second = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.05f + 0.90f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.05f + 0.90f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { second = best; best = d; number = hash (a, b, salt + 2); } else if (d < second) second = d; } return best; };
                float s = 0, n2 = 0, n3 = 0; near_ = cells (u * big, v * big, big, 41, own, s); const float r1 = 0.17f + 0.21f * own, a = smooth (r1, r1 * 0.60f, near_); const float e = cells (u * small, v * small, small, 47, n2, s), r2 = 0.12f + 0.22f * n2, b = smooth (r2, r2 * 0.55f, e); const float f = cells (u * net, v * net, net, 53, n3, s), web = smooth (0.0f, 0.22f, s - f);
                const float cell_ = std::max (a, 0.72f * b);
                return Relief::Made { 0.0032f * a + 0.0018f * b + 0.0010f * web, { a > 0.72f * b ? own : n2, cell_, web * (0.7f + 0.3f * n3) }, 1.0f, 1.0f };
            }, 0.014f, 0.0040f, stop);
        }
    };

    class Renderer : public Painter
    {
    public:
        std::shared_ptr<const Skin> skin; Look scheme;

        void setPose (const View& v, int width, int height, const Pose& p, bool fine)
        {
            look (v, width, height, fine ? 2 : 1); anyGlass = true; pose = p; mesh = build (p, face, fine ? 1.25f : 0.72f); place();
            toLamp = unit (V3 { 0.28f, 0.92f, -0.30f }); shadow (toLamp, { 0.2f, 0.0f, 0.0f }, 5.2f, fine ? 760 : 380);
            if (fine) { Face unused; sky (build (p, unused, 0.45f), 30, { 0.2f, 0.0f, 0.0f }, 5.2f); } else for (auto& q : mesh.v) q.ao = 0.80f;
        }
        const Face& faceNow() const noexcept { return face; }

    private:
        Face face; Pose pose; V3 toLamp;

        bool twoSided (const Triangle& t) const override { return t.mat == (std::uint8_t) Mat::lid; }
        bool seeThrough (const Triangle& t) const override { const auto m = (Mat) t.mat; return m == Mat::mantle || m == Mat::fin || m == Mat::head || m == Mat::funnel; }
        V3 clear (const Triangle& t, const At& q) const override
        {
            // the more of the skin the way goes through, the less gets by; a colour cell lets only its own red through
            const float ne = std::abs (dot (q.n, q.toEye)); float way = 1.0f / std::max (0.16f, ne); const auto m = (Mat) t.mat; const float thick = m == Mat::fin ? mix (0.16f, 0.05f, q.rest.x) : m == Mat::funnel ? 0.34f : m == Mat::head ? 0.20f : mix (0.13f, 0.21f, clamp01 (std::abs (q.rest.x + 0.6f) * 0.5f));
            const V3 g = cells (t, q); if (scheme.light) way *= 2.1f;
            const V3 by { std::exp (-0.55f * thick * way), std::exp (-0.95f * thick * way), std::exp (-0.80f * thick * way) }; const float spot = 0.80f * g.y; return by * V3 { 1.0f - 0.45f * spot, 1.0f - spot, 1.0f - 0.92f * spot };
        }
        void shine (std::array<float, 9>& mine, const std::array<float, 9>& its, V3 lets) const override
        {
            // (an eye behind the skin is an eye: its dark is laid on there too, but veiled)
            for (size_t q : { (size_t) 0, (size_t) 1, (size_t) 2, (size_t) 5 }) mine[q] += its[q] * lets.y * 0.8f;
            mine[3] = its[3]; mine[4] = std::max ({ its[4], mine[4], 0.62f }); if (its[3] > 0.0f) mine[2] *= 0.5f;
        }
        /** The skin's tile there: its cell's number, how deep in one, the net. */
        V3 cells (const Triangle& t, const At& q, V3* bend = nullptr) const
        {
            if (skin == nullptr || ! q.sloped) return { 0.5f, 0.0f, 1.0f };
            float ku = 2.0f, kv = 1.3f; switch ((Mat) t.mat) { case Mat::mantle: ku = 3.0f; kv = 1.9f; break; case Mat::fin: ku = 1.6f; kv = 1.0f; break; case Mat::head: ku = 2.0f; kv = 1.2f; break; case Mat::arm: ku = 0.5f; kv = 1.6f; break; case Mat::tentacle: ku = 0.3f; kv = 3.0f; break; default: ku = 1.0f; kv = 0.6f; break; }
            const auto g = skin->tile.at (q.u * ku, q.v * kv); if (bend != nullptr) *bend = leaned (*bend, q.pu, q.pv, g.hu * ku * 0.8f, g.hv * kv * 0.8f); return g.colour;
        }
        /** The colours of a thin film, by how thick it is. */
        static V3 film (float d) { return { 0.5f + 0.5f * std::cos (6.2832f * d), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.22f + 0.12f)), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.46f + 0.30f)) }; }

        V3 colour (const Triangle& t, const At& q, std::array<float, 9>& own) const override
        {
            static const V3 coral = hue (0xf0553a), rust = hue (0xa82a1c), blush = hue (0xf6b7a6), milk = hue (0xe9f1f0), amber = hue (0xd98a2b), honey = hue (0xffd27a), night = hue (0x0c0a10), copper = hue (0xc8783c), gold = hue (0xf3c877), rose = hue (0xf0a39c), lampBlue = hue (0x9ff3ff);
            const auto mat = (Mat) t.mat; if (mat == Mat::eye) return eye_ (q, own);
            V3 n = dot (q.n, q.toEye) < 0 && mat == Mat::lid ? -q.n : q.n; const V3 even = n; const V3 g = cells (t, q, &n); const float ne = std::max (0.0f, dot (n, q.toEye)), flat = std::max (0.0f, dot (even, q.toEye));
            const float along = clamp01 ((q.p.x - tail) / 6.2f);

            // ---- the light: from the ice above, soft and wide; from the water below; and what comes round it from behind
            float deep = 0.0f; const float nl = dot (n, toLamp), seen = lampOn (q.p + even * 0.07f, 0.06f, deep, over > 1 ? hash ((int) (q.p.x * 311.0f), (int) (q.p.y * 311.0f), (int) (q.p.z * 311.0f)) * 6.2832f : 0.4f), shade = mix (0.45f, 1.0f, seen) * smooth (-0.35f, 0.25f, dot (even, toLamp));
            const V3 lamp = scheme.light ? V3 { 1.95f, 2.00f, 2.00f } : V3 { 1.35f, 1.68f, 1.75f }, skyC = scheme.light ? V3 { 0.95f, 1.00f, 1.02f } : V3 { 0.34f, 0.62f, 0.70f }, below = scheme.light ? V3 { 0.62f, 0.66f, 0.68f } : V3 { 0.05f, 0.14f, 0.20f }, rim = scheme.light ? V3 { 0.90f, 0.98f, 1.0f } : V3 { 0.55f, 1.15f, 1.30f };
            const V3 all = lamp * (std::max (0.0f, 0.35f + 0.65f * nl) * shade) + mix (below, skyC, 0.5f + 0.5f * n.y) * (0.95f * q.ao); const V3 H = unit (toLamp + q.toEye); const float nh = std::max (0.0f, dot (n, H)), mh = std::max (0.0f, dot (unit (even * 0.6f + n * 0.4f), H));
            const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const float f0 = 0.03f + 0.97f * std::pow (std::min (0.92f, 1.0f - ne), 5.0f); const V3 sheen = (lamp * (0.030f * std::pow (nh, 60.0f) + 1.5f * std::pow (mh, 700.0f)) * shade + mix (below, skyC * 1.3f, smooth (-0.5f, 0.7f, R.y)) * f0);

            // ---- its own lights and what else the window lays on it
            auto from = [&] (V3 at, float size) { const V3 to = at - q.p; const float dd = length (to); return (0.35f + 0.65f * std::max (0.0f, dot (even, to * (1.0f / std::max (0.01f, dd))))) / (1.0f + std::pow (dd / size, 2.6f)); };
            for (int k = 0; k < 2; ++k) own[(size_t) k] = mat == Mat::lamp ? (t.index == k ? 1.0f : 0.0f) : 0.75f * from (face.lamps[k], 0.46f);

            if (seeThrough (t))
            {
                // skin: a milky veil, thicker where it is seen along; colour cells in it; a film's colours; a bright edge
                const float edge = std::pow (1.0f - flat, 2.2f) * smooth (0.0f, 0.06f, flat + 0.02f), veil = (mat == Mat::fin ? 0.07f : mat == Mat::funnel ? 0.22f : 0.075f) + 0.42f * edge; const V3 cell_ = mix (coral, rust, smooth (0.35f, 0.8f, g.x));
                const float cover = g.y * (0.62f + 0.38f * g.z); V3 c = mix (milk, blush, 0.35f + 0.4f * fbm (q.p * 1.4f, 3)) * all * (veil * (0.75f + 0.25f * g.z)) + cell_ * all * (0.95f * cover);
                c = c + film (0.55f + 0.9f * (1.0f - flat) + 0.5f * fbm (q.p * 0.9f + V3 { 2, 7, 1 }, 3)) * skyC * (0.30f * edge + 0.045f) + rim * (0.55f * std::pow (1.0f - flat, 3.4f)) + sheen;
                if (scheme.light) c = c * V3 { 0.86f, 0.62f, 0.62f };
                if (mat == Mat::fin) { const float ray = std::abs (std::fmod ((q.rest.y * (0.55f + 0.45f * q.v) + 2.0f) * 13.0f, 1.0f) - 0.5f); c = c + milk * all * (0.10f * smooth (0.30f, 0.05f, ray) * smooth (0.02f, 0.3f, q.v)) + blush * all * (0.32f * smooth (0.86f, 1.0f, std::max (q.v, std::abs (q.rest.y)))); }
                if (mat == Mat::head)
                {
                    // its face: a warm cheek under each eye, and a smile that runs round under them
                    const float a = std::atan2 (q.rest.z, q.rest.x), y = q.rest.y; for (float s : { -1.0f, 1.0f }) c = c + coral * all * (0.42f * std::exp (-std::pow ((a - s * 1.24f) / 0.17f, 2.0f) - std::pow ((y + 0.40f) / 0.13f, 2.0f)));
                    const float line = y + 0.755f - 0.15f * a * a, smile = std::exp (-std::pow (line / 0.024f, 2.0f)) * smooth (1.32f, 1.22f, std::abs (a)) * (q.rest.x > 0 ? 1.0f : 0.0f); c = mix (c, scheme.light ? rust * 0.35f : coral * 1.25f + V3 { 0.10f, 0.05f, 0.04f }, 0.92f * smile);
                }
                if (mat == Mat::funnel) c = mix (c, night * 0.5f, 0.85f * smooth (0.86f, 0.98f, q.v));
                own[2] = clamp01 (cover * 1.1f); own[4] = clamp01 (0.9f * (c.x + c.y + c.z) / 3.0f); own[6] = along; own[7] = clamp01 (0.20f + 0.9f * edge + 0.25f * cover) * (mat == Mat::head ? 0.5f : 1.0f); own[5] = 0.55f * from (face.gland, 0.62f);
                return c;
            }
            V3 base = milk; float thin = 0.6f, glossy = 1.0f, steel = 0.0f;
            switch (mat)
            {
                case Mat::lid: base = mix (blush, coral, 0.35f + 0.45f * g.y); base = mix (base, rust, 0.7f * smooth (0.90f, 0.99f, q.v)); own[2] = g.y; break;
                case Mat::arm: { const float oral = q.rest.z; base = mix (mix (blush, coral, 0.55f + 0.40f * q.v), rust, 0.80f * g.y); base = mix (base, milk, 0.35f * smooth (0.2f, 0.9f, oral)); own[2] = g.y; own[6] = along; own[7] = 0.30f; thin = 1.5f; break; }
                case Mat::tentacle: base = mix (mix (blush, milk, 0.35f), rust, 0.60f * g.y); base = mix (base, coral, 0.45f * smooth (0.76f, 0.86f, q.v)); own[2] = g.y; own[6] = along; own[7] = 0.30f; thin = 1.0f; break;
                case Mat::sucker: base = mix (milk, rose, 0.35f) * mix (0.45f, 1.0f, smooth (0.95f, 0.70f, q.rest.x)); thin = 0.9f; break;
                case Mat::hood: base = mix (rose, blush, 0.5f); thin = 1.0f; break;
                case Mat::hook: base = mix (amber, honey, smooth (0.9f, 0.2f, q.v)); base = mix (base, night, 0.55f * smooth (0.72f, 1.0f, q.v)); thin = 0.8f; glossy = 2.2f; break;
                case Mat::beak: base = mix (night, hue (0x5a2a16), 0.75f * smooth (0.55f, 0.0f, q.v)); thin = 0.1f; glossy = 2.4f; break;
                case Mat::gland: { const float f = fbm (q.p * V3 { 3.0f, 7.0f, 7.0f }, 4); base = mix (copper, gold, smooth (0.30f, 0.72f, f)); steel = 0.8f; glossy = 1.8f; own[5] = 1.0f; break; }
                case Mat::gut: base = mix (hue (0xb9a06c), hue (0x7d5b38), fbm (q.rest * 4.0f, 3)); own[5] = 0.3f; break;
                case Mat::gill: { const float leaf = std::abs (std::fmod (q.v * 26.0f + 0.8f * std::abs (q.rest.y), 1.0f) - 0.5f); base = mix (rose, milk, smooth (0.10f, 0.42f, leaf)); base = base * (0.75f + 0.25f * smooth (0.05f, 0.35f, std::abs (q.rest.y))); thin = 1.2f; own[5] = 0.3f; break; }
                case Mat::pen: base = mix (honey, milk, 0.45f); thin = 1.0f; glossy = 1.6f; break;
                case Mat::lamp: base = lampBlue; thin = 1.2f; glossy = 1.5f; break;
                default: break;
            }
            V3 total = base * all; const float away = clamp01 (0.6f - 0.7f * dot (even, toLamp)); total = total + base * V3 { std::exp (-0.9f * deep), std::exp (-2.4f * deep), std::exp (-2.4f * deep) } * lamp * (0.42f * thin * away);
            total = total + mix (base, V3 { 1, 1, 1 }, 0.35f) * rim * (0.60f * std::pow (1.0f - flat, 3.0f) * smooth (0.0f, 0.10f, flat) * std::min (1.0f, thin)); total = total + sheen * glossy;
            if (steel > 0) { const V3 sky_ = mix (below * 0.6f, skyC * 1.7f, smooth (-0.35f, 0.65f, R.y)) + lamp * (0.7f * std::pow (std::max (0.0f, dot (R, toLamp)), 14.0f)); total = mix (total, base * sky_ * 1.9f + film (0.4f + 1.4f * (1.0f - ne) + 0.8f * fbm (q.p * 2.0f, 3)) * sky_ * 0.28f, steel); }
            if (mat == Mat::lamp) total = total * 0.62f + lampBlue * 0.12f;
            return total;
        }

        /** An eye: mother of pearl round a wide dark window. What is dark is laid on by the window, as wide as the filter is open. */
        V3 eye_ (const At& q, std::array<float, 9>& own) const
        {
            static const V3 pearl = hue (0xdbe9ea), silver = hue (0x8fb4bd), teal = hue (0x2a93a6), goldDust = hue (0xf5d58a), night = hue (0x04070b);
            const V3 r = unit (q.rest), n = q.n; const float ne = std::max (0.0f, dot (n, q.toEye));
            const int which = length (q.p - face.eyes[0]) < length (q.p - face.eyes[1]) ? 0 : 1; const V3 ex = face.eyeOut[which], ez = unit (cross (ex, V3 { 0, 1, 0 })), ey = cross (ez, ex); const V3 way { dot (q.toEye, ex), dot (q.toEye, ey), dot (q.toEye, ez) };
            // the iris lies a little way in
            const float slide = 0.20f / std::max (0.35f, way.x), iy = r.y - way.y * slide * 0.7f, iz = r.z - way.z * slide * 0.7f, rr = r.x < 0 ? 1.2f : std::sqrt (iy * iy + iz * iz), a = std::atan2 (iy, iz);
            const float thread = fbm ({ std::cos (a) * 10.0f + 20.0f, std::sin (a) * 10.0f + 20.0f, rr * 2.6f }, 4), hair = noise ({ std::cos (a) * 40.0f + 50.0f, std::sin (a) * 40.0f + 50.0f, rr * 5.0f }), low = smooth (0.45f, -0.75f, iy);
            V3 iris = mix (silver, pearl, smooth (0.30f, 0.70f, thread)); iris = mix (iris, teal, 0.60f * smooth (0.72f, 0.40f, rr) * (0.6f + 0.6f * hair)); iris = mix (iris, goldDust, 0.45f * smooth (0.55f, 0.75f, 0.5f * thread + 0.5f * hair) * low);
            iris = iris * (0.42f + 0.95f * low) + film (0.35f + 0.9f * rr + 0.5f * thread) * V3 { 0.30f, 0.34f, 0.36f } * (0.35f + 0.65f * low); V3 c = mix (iris, night, 0.92f * smooth (0.80f, 0.985f, rr)); c = c * (scheme.light ? 1.12f : 0.95f);
            const float f = 0.045f + 0.955f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f), up = dot (n, upward), rt = dot (n, right); const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const V3 mirrored = (scheme.light ? V3 { 0.9f, 0.95f, 1.0f } : V3 { 0.30f, 0.62f, 0.72f }) * (f * 0.9f * smooth (-0.4f, 0.8f, R.y));
            const float one = std::sqrt ((rt + 0.30f) * (rt + 0.30f) + (up - 0.42f) * (up - 0.42f) * 1.25f), two = std::sqrt ((rt - 0.36f) * (rt - 0.36f) + (up + 0.34f) * (up + 0.34f)), g1 = 0.96f * smooth (0.225f, 0.180f, one), g2 = 0.75f * smooth (0.115f, 0.060f, two);
            c = mix (c + mirrored, V3 { 1.9f, 1.95f, 2.0f }, g1); c = mix (c, V3 { 1.25f, 1.35f, 1.45f }, g2); c = c * (1.0f - 0.45f * smooth (0.60f, 1.0f, r.y));
            own[3] = clamp01 (1.0f - rr); own[4] = std::max ({ g1, g2, std::min (1.0f, mirrored.y * 1.2f) }); return c;
        }
    };

    //==============================================================================
    /** The water under the ice: light that comes down through its cracks in shafts, keels of ice far off, and below them the dark. */
    inline void drawIce (Painting& out, const View& view, int width, int height, const Look& look)
    {
        out.size (width, height); const Camera cam (view, width, height); const float turn = view.yaw * 1.6f;
        for (int y = 0; y < height && ! out.stopped(); ++y)
            for (int x = 0; x < width; ++x)
            {
                const float ax = ((float) x - cam.midX) / (float) height, ay = (cam.midY - (float) y) / (float) height + 0.12f * view.pitch, up = smooth (-0.62f, 0.62f, ay); V3 c = mix (look.low, look.high, up * up * (look.light ? 1.0f : 0.85f));
                // the ice's underside, far off: soft keels hanging into the light
                const float keel = 0.40f - 0.10f * fbm ({ ax * 2.2f + turn + 8.0f, 1.0f, 3.0f }, 4) - 0.07f * std::pow (fbm ({ ax * 5.5f + turn * 1.3f + 3.0f, 5.0f, 1.0f }, 3), 2.0f), under = smooth (keel, keel + 0.10f, ay); c = mix (c, mix (look.high, look.ice, 0.55f + 0.45f * fbm ({ ax * 7.0f + turn, ay * 16.0f, 2.0f }, 4)), under * (look.light ? 0.75f : 0.40f));
                // shafts, from cracks above it
                const float sx = ax + 0.10f, sy = 1.05f - ay, slant = sx / sy * 3.4f + turn * 0.4f, shaft = std::pow (clamp01 (1.7f * fbm ({ slant * 2.4f + 11.0f, sy * 0.35f, 4.0f }, 4) - 0.55f), 1.6f) * smooth (-0.55f, 0.45f, ay); c = c + look.ice * (shaft * (look.light ? 0.16f : 0.22f));
                out.argb[(size_t) (y * width + x)] = pack (c, 1.0f, x, y);
            }
    }
}
