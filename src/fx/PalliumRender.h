#pragma once

#include "PalliumModel.h"

/*  Draws Pallium's animal (CreaturePainter.h), and the deep water it hangs in.

    Its skin is dark red velvet with colour cells of every size in it, wet, and lets light through where it is thin. The lamp
    is faint, as it is down there; what lights it is its own: how much the light at each arm's tip, and the two by its fins,
    fall on every point is kept beside the colour, for the window to light with the sound. */

namespace tonkori::fx::pallium3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x0c3350), low = hue (0x020710);
        bool operator== (const Look& o) const noexcept { return light == o.light && length (high - o.high) < 1.0e-5f && length (low - o.low) < 1.0e-5f; }
    };

    /** The skin's own detail, on a tile that repeats: worked out once for all windows. Its colour holds a number of each
        colour cell's own, how deep in one a point is, and the fine cells between. */
    struct Skin
    {
        Relief tile;
        void make (const std::atomic<bool>* stop = nullptr)
        {
            tile.tiled = true;
            tile.bake (768, 768, [] (float u, float v)
            {
                static constexpr int big = 26, small = 84;
                auto nearest = [] (float x, float y, int n, int salt, float& own, float& second) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; second = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.02f + 0.96f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.02f + 0.96f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { second = best; best = d; own = hash (a, b, salt + 2); } else if (d < second) second = d; } return best; };
                float own = 0, own2 = 0, s1 = 0, s2 = 0; const float d = nearest (u * big, v * big, big, 91, own, s1), e = nearest (u * small, v * small, small, 95, own2, s2), size = 0.16f + 0.30f * own, spot = smooth (size, size * 0.55f, d), fine_ = smooth (0.0f, 0.30f, s2 - e);
                const float fold = std::sin (2.0f * pi * (7.0f * v + 0.6f * std::sin (2.0f * pi * (2.0f * u + 0.13f)))) * 0.5f + 0.5f;
                return Relief::Made { 0.0050f * spot * (1.0f - 0.4f * spot) + 0.0015f * fine_ + 0.0012f * fold, { own, spot, fine_ * (0.6f + 0.4f * own2) }, 1.0f, 1.0f };
            }, 0.014f, 0.0040f, stop);
        }
    };

    class Renderer : public Painter
    {
    public:
        std::shared_ptr<const Skin> skin; Look scheme;

        void setPose (const View& v, int width, int height, const Pose& p, bool fine)
        {
            look (v, width, height, fine ? 2 : 1); pose = p;
            mesh = build (p, face, fine ? 1.35f : 0.75f); place();
            toLamp = unit (V3 { 0.46f, 0.80f, -0.42f }); shadow (toLamp, { 0.2f, -0.3f, 0.0f }, 4.4f, fine ? 720 : 360);
            if (fine) { Face unused; sky (build (p, unused, 0.5f), 40, { 0.2f, -0.3f, 0.0f }, 4.4f); }
            else for (auto& q : mesh.v) q.ao = 0.80f;
        }
        const Face& faceNow() const noexcept { return face; }

    private:
        Face face; Pose pose; V3 toLamp;

        bool twoSided (const Triangle& t) const override { return t.mat == (std::uint8_t) Mat::web || t.mat == (std::uint8_t) Mat::lid; }

        V3 colour (const Triangle& t, const At& q, std::array<float, 9>& own) const override
        {
            static const V3 wine = hue (0x3a0812), crimson = hue (0x8a1822), ember = hue (0xd8452f), night = hue (0x14040a), plum = hue (0x2c0a1c), rose = hue (0xe58a7c), shell = hue (0xffd9c4), blue = hue (0x74d4ff), ink = hue (0x120308);
            const auto mat = (Mat) t.mat; if (mat == Mat::eye) return eye_ (q, own);
            V3 n = q.n, base = wine; float rough = 0.36f, wet = 1.0f, thin = 0.6f, hollow = 1.0f, glow = 0.0f; bool inner = false;
            auto detail = [&] (float ku, float kv, float deep, float u, float v)
            {
                if (skin == nullptr || ! q.sloped) return V3 { 0.5f, 0.0f, 0.5f };
                const auto g = skin->tile.at (u * ku, v * kv); n = leaned (n, q.pu, q.pv, g.hu * ku * deep, g.hv * kv * deep); hollow = g.hollow; return g.colour;
            };
            // red velvet: darker cells and brighter ones, each opened by its own number
            auto velvet = [&] (V3 g, V3 where, float bright)
            {
                V3 c = mix (wine, crimson, clamp01 (bright + 0.55f * (fbm (where * 1.7f, 3) - 0.5f)));
                c = mix (c, night, 0.62f * g.y * smooth (0.30f, 0.55f, g.x)); c = mix (c, ember, 0.55f * g.y * smooth (0.26f, 0.12f, g.x)); return c * (0.80f + 0.34f * g.z);
            };
            switch (mat)
            {
                case Mat::skin:
                {
                    const V3 g = detail (3.0f, 1.6f, 0.9f, q.u, q.v), r = q.rest; base = velvet (g, r, 0.40f + 0.30f * smooth (1.9f, 0.2f, r.y));
                    base = mix (base, crimson * 1.15f, 0.40f * std::exp (-std::pow ((r.y - 0.62f) / 0.10f, 2.0f)));
                    // its face: a blush under each eye, and a small smile between them
                    const float a = std::atan2 (r.z, r.x);
                    for (float s : { -1.0f, 1.0f }) base = mix (base, ember * 1.05f, 0.55f * std::exp (-std::pow ((a - s * 0.42f) / 0.15f, 2.0f) - std::pow ((r.y + 0.03f) / 0.10f, 2.0f)));
                    const float line = r.y + 0.095f - 1.25f * a * a, ends = r.x > 0 ? smooth (0.285f, 0.235f, std::abs (a)) : 0.0f, smile = std::exp (-std::pow (line / 0.0165f, 2.0f)) * ends; base = mix (base, ember * 1.1f, 0.45f * std::exp (-std::pow ((line + 0.040f) / 0.026f, 2.0f)) * ends); base = mix (base, ink * 0.5f, 0.97f * smile); wet *= 1.0f - 0.8f * smile;
                    break;
                }
                case Mat::funnel: base = mix (velvet (detail (1.0f, 0.4f, 0.6f, q.u, q.v), q.rest * 2.0f, 0.55f), rose * 0.8f, 0.55f * smooth (0.40f, 0.62f, q.v)); base = mix (base, ink, 0.92f * smooth (0.82f, 0.97f, q.v)); break;
                case Mat::lid: { base = velvet (detail (0.7f, 0.3f, 0.7f, q.u, q.v), q.rest * 1.5f, 0.60f); if (dot (n, q.toEye) < 0) n = -n; base = mix (base, ink, 0.70f * smooth (0.90f, 0.99f, q.v)); thin = 0.3f; break; }
                case Mat::fin:
                {
                    const V3 g = detail (1.6f, 1.1f, 0.6f, q.u, q.v); base = velvet (g, q.rest * 1.4f, 0.55f + 0.25f * q.v); const float across = q.rest.y;
                    base = base * (1.0f - 0.22f * smooth (0.35f, 0.10f, std::abs (std::fmod ((across * (1.0f + 0.7f * q.v) + 2.0f) * 11.0f, 1.0f) - 0.5f)) * smooth (0.05f, 0.4f, q.v)); base = mix (base, rose * 0.75f, 0.45f * smooth (0.80f, 1.0f, std::max (q.v, std::abs (across)))); thin = 1.0f; break;
                }
                case Mat::web:
                {
                    inner = dot (q.rest, q.toEye) < 0; if (dot (n, q.toEye) < 0) n = -n;
                    const V3 g = detail (5.0f, 1.2f, inner ? 0.3f : 0.55f, q.u, q.v); const float between = q.ao;
                    if (inner)
                    {
                        // inside it is nearly black, with fine bands of muscle round it and veins to its edge
                        base = mix (plum, night, 0.35f + 0.5f * fbm ({ q.u * 40.0f, q.v * 5.0f, 2.0f }, 3)); base = base * (0.80f + 0.35f * smooth (0.32f, 0.10f, std::abs (std::fmod (q.v * 30.0f + 0.7f * g.z, 1.0f) - 0.5f)));
                        base = mix (base, hue (0x6a1a36), 0.42f * smooth (0.42f, 0.49f, std::abs (std::fmod (q.u * 96.0f + 1.2f * noise ({ q.v * 5.0f, q.u * 30.0f, 1.0f }), 1.0f) - 0.5f)) * smooth (0.25f, 0.9f, q.v)); base = mix (base, rose * 0.45f, 0.35f * smooth (0.93f, 1.0f, q.v)); wet = 1.35f; rough = 0.28f;
                    }
                    else { const float strand = fbm ({ q.u * 150.0f, q.v * 3.0f, 4.0f }, 3); base = velvet (g, { q.u * 22.0f, q.v * 2.0f, 1.0f }, 0.40f - 0.12f * between + 0.20f * q.v) * (0.72f + 0.56f * strand); base = mix (base, rose * 0.6f, 0.40f * smooth (0.94f, 1.0f, q.v)); }
                    thin = 1.0f; break;
                }
                case Mat::arm:
                {
                    const float oral = q.rest.z; const V3 g = detail (0.6f, 2.2f, 0.8f, q.u, q.v); base = velvet (g, { q.v * 3.0f, q.rest.y, q.rest.z + (float) t.index }, 0.50f + 0.25f * q.v); base = mix (base, mix (plum, hue (0x7a2438), 0.55f), 0.85f * smooth (0.1f, 0.7f, oral)); thin = 0.7f; break;
                }
                case Mat::cirrus: base = mix (hue (0x8f2c33), mix (rose, shell, 0.45f), smooth (0.05f, 0.75f, q.v)); thin = 1.2f; rough = 0.30f; break;
                case Mat::sucker: base = mix (rose, shell, 0.4f) * mix (0.45f, 1.0f, smooth (0.92f, 0.70f, q.rest.x)); thin = 0.8f; rough = 0.25f; break;
                case Mat::lamp: base = mix (hue (0x2a6f86), hue (0xc7f3ff), 0.35f); thin = 1.5f; rough = 0.15f; glow = 1.0f; break;
                case Mat::eyespot: { const float r = std::sqrt (q.rest.y * q.rest.y + q.rest.z * q.rest.z); base = mix (hue (0xbfeaf6), hue (0x2c6a84), smooth (0.1f, 0.95f, r)) * (0.75f + 0.35f * cell (q.rest * 9.0f).own); thin = 1.2f; rough = 0.12f; glow = 1.0f; break; }
                case Mat::thread: base = mix (rose, shell, 0.55f); thin = 1.5f; rough = 0.3f; break;
                case Mat::snow: { const float f = fbm (q.rest * 6.0f, 3); base = mix (hue (0x9fb0ad), hue (0xeef3ea), f); base = mix (base, hue (0xb9a67c), 0.5f * smooth (0.55f, 0.75f, noise (q.rest * 11.0f))); hollow = 0.45f + 0.55f * f; thin = 1.4f; rough = 0.8f; wet = 0.15f; break; }
                default: break;
            }

            // ---- the lamp, faint and cold; what comes through; the water's own light; and a rim from behind
            const V3 even = dot (q.n, q.toEye) < 0 ? -q.n : q.n; const float nl = dot (n, toLamp), ne = std::max (0.0f, dot (n, q.toEye)), flat = std::max (0.0f, dot (even, q.toEye));
            float deep = 0.0f; const float seen = lampOn (q.p + even * 0.07f, 0.05f, deep, over > 1 ? hash ((int) (q.p.x * 311.0f), (int) (q.p.y * 311.0f), (int) (q.p.z * 311.0f)) * 6.2832f : 0.4f), shade = seen * smooth (-0.12f, 0.12f, dot (even, toLamp));
            const V3 lamp = scheme.light ? V3 { 2.10f, 2.02f, 1.90f } : V3 { 1.55f, 1.36f, 1.30f }, skyC = scheme.light ? V3 { 0.95f, 0.98f, 1.02f } : V3 { 0.34f, 0.36f, 0.50f }, below = scheme.light ? V3 { 0.62f, 0.56f, 0.52f } : V3 { 0.11f, 0.11f, 0.20f }, rim = scheme.light ? V3 { 0.95f, 0.98f, 1.0f } : V3 { 0.42f, 1.00f, 1.45f };
            const V3 toRim = unit (right * 0.62f + upward * 0.45f + forward * 0.75f); const float ao = q.ao; const bool webbed = mat == Mat::web; const float open = (webbed ? (inner ? 0.42f : 0.80f) : ao * ao * 0.6f + ao * 0.4f) * mix (0.45f, 1.0f, smooth (0.05f, 0.6f, hollow));
            const V3 wrap { 0.10f + 0.40f * thin, 0.08f + 0.16f * thin, 0.08f + 0.14f * thin }; auto round_ = [nl] (float by) { const float k = std::max (0.0f, (nl + by) / (1.0f + by)); return k * (0.35f + 0.65f * k); };
            V3 lit = lamp * V3 { round_ (wrap.x), round_ (wrap.y), round_ (wrap.z) } * mix (0.05f, 1.0f, shade) + mix (below, skyC, 0.5f + 0.5f * n.y) * (0.95f * open) + rim * (std::max (0.0f, dot (n, toRim)) * 0.50f * open);
            V3 total = base * lit;
            // red light through the web, the fins and the rims of everything soft
            const float away = clamp01 (0.55f - 0.75f * dot (even, toLamp)); total = total + mix (base, crimson, 0.4f) * V3 { std::exp (-0.8f * deep), std::exp (-2.6f * deep), std::exp (-3.0f * deep) } * lamp * (0.60f * thin * away);
            total = total + (mix (base, V3 { 1, 1, 1 }, 0.14f) * rim) * (std::pow (1.0f - flat, 3.6f) * smooth (0.0f, 0.12f, flat) * 1.05f * std::min (1.0f, thin) * open);
            // and a film on it, violet to blue as it turns away
            total = total + mix (V3 { 0.30f, 0.06f, 0.42f }, V3 { 0.05f, 0.26f, 0.50f }, smooth (0.25f, 0.75f, 1.0f - ne + 0.25f * (hollow - 0.8f))) * (0.20f * std::pow (1.0f - ne, 1.4f) * smooth (0.0f, 0.15f, flat) * open * std::min (1.0f, wet) * (mat == Mat::cirrus || mat == Mat::sucker || mat == Mat::snow || mat == Mat::thread ? 0.0f : 1.0f));

            // ---- wet: the lamp's spark, softly mirrored water, and a film over the grain
            const V3 H = unit (toLamp + q.toEye); const float nh = std::max (0.0f, dot (n, H)), a2 = std::pow (rough, 4.0f), d = nh * nh * (a2 - 1.0f) + 1.0f, f0 = 0.032f + 0.968f * std::pow (std::min (0.90f, 1.0f - ne), 5.0f);
            total = total + lamp * (std::min (2.4f, a2 / (pi * d * d) * 0.020f) * std::max (0.0f, nl) * shade * wet);
            const V3 m = unit (even * 0.70f + n * 0.30f), R = m * (2.0f * dot (m, q.toEye)) - q.toEye; const float mh = std::max (0.0f, dot (m, H)), b2 = 0.0016f, e = mh * mh * (b2 - 1.0f) + 1.0f;
            const float pool = smooth (0.35f, 0.85f, dot (R, unit (upward * 0.8f - right * 0.55f - forward * 0.35f)));
            total = total + (lamp * (std::min (3.0f, b2 / (pi * e * e) * 0.014f) * std::max (0.0f, dot (m, toLamp)) * shade) + (skyC * 0.55f * smooth (-0.3f, 0.8f, R.y) + lamp * (0.42f * pool)) * (f0 * open * 1.3f)) * wet;

            // ---- its own lights: how much of each falls here
            auto from = [&] (V3 at, float size) { const V3 to = at - q.p; const float dd = length (to); return (0.30f + 0.70f * std::max (0.0f, dot (even, to * (1.0f / std::max (0.01f, dd))))) / (1.0f + std::pow (dd / size, 2.6f)); };
            const float takes = 0.35f + 1.1f * clamp01 (dot (base, V3 { 0.4f, 0.4f, 0.4f }) * 2.2f) + 0.5f * wet * std::pow (1.0f - ne, 2.0f);
            for (int k = 0; k < 8; ++k) own[(size_t) k] = glow > 0 && mat == Mat::lamp && t.index == k ? 1.0f : 0.90f * takes * from (face.tips[k], 0.62f);
            own[8] = glow > 0 && mat == Mat::eyespot ? 1.0f : 0.80f * takes * std::max (from (face.lamps[0], 0.50f), from (face.lamps[1], 0.50f));
            if (glow > 0) total = total * 0.55f + blue * 0.16f;
            if (scheme.light) total = total * 0.96f;
            return total;
        }

        /** An eye: a clear ball, blue as deep water, over an iris that lies farther in. */
        V3 eye_ (const At& q, std::array<float, 9>& own) const
        {
            static const V3 night = hue (0x04060d), deepBlue = hue (0x0a3a78), sea = hue (0x2f9be0), ice = hue (0xb8f1ff);
            const V3 r = unit (q.rest), n = q.n; const float ne = std::max (0.0f, dot (n, q.toEye));
            // the way in, in the eye's own directions: x out of the head, y up, z along it
            const int which = length (q.p - face.eyes[0]) < length (q.p - face.eyes[1]) ? 0 : 1; const V3 ex = face.eyeOut[which], ez = unit (cross (ex, face.whole.dir ({ 0, 1, 0 }))), ey = cross (ez, ex); const V3 way { dot (q.toEye, ex), dot (q.toEye, ey), dot (q.toEye, ez) };
            const float slide = 0.26f / std::max (0.35f, way.x), iy = r.y - way.y * slide * 0.75f, iz = r.z - way.z * slide * 0.75f, rr = std::sqrt (iy * iy + iz * iz), a = std::atan2 (iy, iz);
            const float thread = fbm ({ std::cos (a) * 9.0f + 20.0f, std::sin (a) * 9.0f + 20.0f, rr * 2.2f }, 3), hair = noise ({ std::cos (a) * 34.0f + 40.0f, std::sin (a) * 34.0f + 40.0f, rr * 5.0f }), low = smooth (0.35f, -0.75f, iy);
            V3 iris = mix (deepBlue, sea, clamp01 (0.20f + 0.85f * low * (0.55f + 0.9f * (thread - 0.35f)))); iris = mix (iris, ice, 0.60f * low * low * smooth (0.45f, 0.80f, 0.6f * thread + 0.4f * hair) * smooth (0.46f, 0.74f, rr));
            V3 c = mix (night, iris, smooth (0.55f, 0.66f, rr + 0.03f * (thread - 0.5f))); c = mix (c, night, smooth (0.84f, 0.99f, rr)); c = c * (0.62f + 1.35f * low);
            const float f = 0.045f + 0.955f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f), up = dot (n, upward), rt = dot (n, right); const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye;
            c = c + (scheme.light ? V3 { 0.9f, 0.95f, 1.0f } : V3 { 0.16f, 0.34f, 0.52f }) * (f * 0.8f * smooth (-0.4f, 0.8f, R.y));
            // two lights on it, that stay where they are
            const float one = std::sqrt ((rt + 0.30f) * (rt + 0.30f) + (up - 0.40f) * (up - 0.40f) * 1.25f), two = std::sqrt ((rt - 0.36f) * (rt - 0.36f) + (up + 0.32f) * (up + 0.32f));
            c = mix (c, V3 { 1.9f, 1.95f, 2.0f }, 0.96f * smooth (0.225f, 0.180f, one)); c = mix (c, V3 { 1.25f, 1.35f, 1.45f }, 0.75f * smooth (0.115f, 0.060f, two));
            c = c + V3 { 0.42f, 0.95f, 1.35f } * (0.35f * std::pow (1.0f - ne, 2.2f) * smooth (-0.2f, -0.8f, up)); c = c * (1.0f - 0.5f * smooth (0.55f, 1.0f, r.y));
            for (int k = 0; k < 8; ++k) own[(size_t) k] = 0.02f + 0.9f * smooth (0.93f, 0.995f, dot (R, unit (face.tips[k] - q.p)));
            own[8] = 0.05f;
            return c;
        }
    };

    //==============================================================================
    /** The deep: water that is black below and faintly blue above, and what drifts down through it, near and far, each flake
        as large and as soft as the lens makes it there. */
    inline void drawDeep (Painting& out, const View& view, int width, int height, const Look& look)
    {
        out.size (width, height); const Camera cam (view, width, height); std::vector<V3> c ((size_t) (width * height));
        for (int y = 0; y < height && ! out.stopped(); ++y)
            for (int x = 0; x < width; ++x)
            {
                const float ax = ((float) x - cam.midX) / (float) height, ay = (cam.midY - (float) y) / (float) height, up = smooth (-0.65f, 0.75f, ay + 0.18f * ax), pool = std::exp (-(ax * ax * 1.1f + (ay - 0.02f) * (ay - 0.02f) * 1.6f) * 3.4f);
                c[(size_t) (y * width + x)] = look.light ? mix (look.low, look.high, up) : mix (look.low, look.high, up * up * 0.75f + 0.34f * pool);
            }
        const float set = view.distance, open = 0.26f;
        for (int k = 0; k < 520; ++k)
        {
            const V3 p { -13.0f + 26.0f * hash (k, 1, 101), -8.0f + 16.0f * hash (k, 2, 101), -13.0f + 26.0f * hash (k, 3, 101) }; const auto s = cam.toScreen (p); if (s.iw <= 0.045f || s.iw > 0.17f) continue;
            const float own = hash (k, 4, 101), size = (0.012f + 0.045f * own * own * own) * cam.scale * s.iw, blur = open * std::abs (s.iw - 1.0f / set) * cam.scale, r = std::max (0.7f, std::sqrt (size * size + blur * blur)), bright = std::min (1.0f, size * size / (r * r) * 1.9f + 0.012f) * (0.35f + 0.65f * hash (k, 5, 101));
            const V3 tone = look.light ? mix (look.low * 0.55f, V3 { 0.42f, 0.36f, 0.32f }, 0.4f) : mix (V3 { 0.36f, 0.62f, 0.78f }, V3 { 0.86f, 0.82f, 0.66f }, 0.5f * hash (k, 6, 101));
            for (int y = std::max (0, (int) (s.y - r - 1)); y <= std::min (height - 1, (int) (s.y + r + 1)); ++y)
                for (int x = std::max (0, (int) (s.x - r - 1)); x <= std::min (width - 1, (int) (s.x + r + 1)); ++x)
                {
                    float dx = ((float) x + 0.5f - s.x) / r, dy = ((float) y + 0.5f - s.y) / r; const float d = std::sqrt (dx * dx + dy * dy), ragged = blur < size ? 0.35f * (noise ({ dx * 2.3f + (float) k, dy * 2.3f, own * 9.0f }) - 0.5f) : 0.0f, a = smooth (1.05f, blur > size ? 0.66f : 0.25f, d + ragged) * bright * (blur > size ? 0.75f + 0.25f * d * d : 1.0f);
                    if (a <= 0.0f) continue;
                    auto& q = c[(size_t) (y * width + x)]; q = look.light ? mix (q, tone, a * 0.42f) : q + tone * (a * 0.55f);
                }
        }
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) out.argb[(size_t) (y * width + x)] = pack (c[(size_t) (y * width + x)], 1.0f, x, y);
    }
    /** The ball of what the thread has gathered, let go: by itself, for the window to sink away. */
    inline void drawBall (Painting& out, int size, const Look& look)
    {
        out.size (size, size); const V3 lamp = unit (V3 { -0.4f, 0.75f, 0.55f });
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const float ax = ((float) x + 0.5f) / (float) size * 2.3f - 1.15f, ay = 1.15f - ((float) y + 0.5f) / (float) size * 2.3f, lumps = 0.86f + 0.20f * (fbm ({ ax * 2.6f + 4.0f, ay * 2.6f + 1.0f, 3.0f }, 4) - 0.3f), d = std::sqrt (ax * ax + ay * ay) / lumps; if (d >= 1.05f) continue;
                const float z = std::sqrt (std::max (0.0f, 1.0f - d * d)), g = fbm ({ ax * 7.0f, ay * 7.0f, z * 7.0f }, 4), h = fbm ({ ax * 7.0f + 0.12f, ay * 7.0f + 0.12f, z * 7.0f }, 4); const V3 n = unit (V3 { ax - 2.2f * (h - g), ay - 2.2f * (h - g), z });
                const V3 base = mix (hue (0x9fb0ad), hue (0xeef3ea), g); out.argb[(size_t) (y * size + x)] = pack (base * ((look.light ? 0.9f : 0.30f) + 1.2f * std::max (0.0f, dot (n, lamp))), smooth (1.03f, 0.93f, d), x, y);
            }
    }
}
