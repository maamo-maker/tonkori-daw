#pragma once

#include "PompiliusModel.h"
#include "CreatureStudio.h"

/*  Draws Pompilius' animal (CreaturePainter.h), and the blue water it hangs in.

    The light that goes round its shell with the sound, and the liquid in its chambers, are not drawn into the picture but laid
    over it by the window. For that each point inside the shell keeps:

      0      which chamber it is in: its number from the smallest, in 33rds
      1      how much of the light in the middle of that chamber falls on it
      2      how high in its chamber it lies: 0 at the bottom, 1 at the top
      3      how much of what falls on it is mirrored: the pearl
      4      1 inside the shell, 0 elsewhere */

namespace tonkori::fx::pompilius3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x2f8fc4), low = hue (0x04142e);
        bool operator== (const Look& o) const noexcept { return light == o.light && length (high - o.high) < 1.0e-5f && length (low - o.low) < 1.0e-5f; }
    };

    /** The leather of its hood: warts, folds and pale spots, on a tile that repeats. Worked out once for all windows. */
    struct Skin
    {
        Relief tile;
        void make (const std::atomic<bool>* stop = nullptr)
        {
            tile.tiled = true;
            tile.bake (640, 640, [] (float u, float v)
            {
                auto cells = [] (float x, float y, int n, int salt, float& number, float& second) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; second = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.1f + 0.8f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.1f + 0.8f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { second = best; best = d; number = hash (a, b, salt + 2); } else if (d < second) second = d; } return best; };
                float n1 = 0, n2 = 0, s1 = 0, s2 = 0; const float a = cells (u * 13, v * 13, 13, 101, n1, s1), b = cells (u * 46, v * 46, 46, 107, n2, s2), wart = smooth (0.42f + 0.12f * n1, 0.10f, a), grain = smooth (0.0f, 0.24f, s2 - b);
                return Relief::Made { 0.0085f * wart + 0.0022f * grain, { n1, wart, grain * (0.7f + 0.3f * n2) }, 1.0f, 1.0f };
            }, 0.020f, 0.0060f, stop);
        }
    };

    class Renderer : public Painter
    {
    public:
        std::shared_ptr<const Skin> skin; Look scheme;
        Renderer() { numbered = true; }

        void setPose (const View& v, int width, int height, const Pose& p, bool fine)
        {
            look (v, width, height, fine ? 2 : 1); pose = p; mesh = build (p, face, fine ? 1.2f : 0.72f); place();
            toLamp = unit (V3 { 0.34f, 0.80f, -0.50f }); shadow (toLamp, { 0.4f, 0.0f, 0.0f }, 4.4f, fine ? 800 : 400);
            if (fine) { Face unused; sky (build (p, unused, 0.45f), 30, { 0.4f, 0.0f, 0.0f }, 4.4f); } else for (auto& q : mesh.v) q.ao = 0.80f;
        }
        const Face& faceNow() const noexcept { return face; }

    private:
        Face face; Pose pose; V3 toLamp;

        bool twoSided (const Triangle& t) const override { const auto m = (Mat) t.mat; return m == Mat::shell || m == Mat::rim || m == Mat::nacre || m == Mat::wall || m == Mat::solid; }
        static V3 film (float d) { return { 0.5f + 0.5f * std::cos (6.2832f * d), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.22f + 0.12f)), 0.5f + 0.5f * std::cos (6.2832f * (d * 1.46f + 0.30f)) }; }
        V3 leather (const At& q, float ku, float kv, V3* bend) const { if (skin == nullptr || ! q.sloped) return { 0.5f, 0.0f, 1.0f }; const auto g = skin->tile.at (q.u * ku, q.v * kv); if (bend != nullptr) *bend = leaned (*bend, q.pu, q.pv, g.hu * ku * 0.8f, g.hv * kv * 0.8f); return g.colour; }

        V3 colour (const Triangle& t, const At& q, std::array<float, 9>& own) const override
        {
            static const V3 ivory = hue (0xf3e9d6), cream = hue (0xe9d8ba), rust = hue (0xa8431c), ember = hue (0x7a2a12), pearl = hue (0xdfe3e2), warmPearl = hue (0xf0d9cf), tan_ = hue (0xb06a3a), umber = hue (0x6e3a20), sandy = hue (0xe6c39c), rose = hue (0xe3a58c), chalk = hue (0xe9e2d2), night = hue (0x0a0c10);
            const auto mat = (Mat) t.mat; if (mat == Mat::eye) return eye_ (t, q);
            const V3 even = dot (q.n, q.toEye) < 0 && twoSided (t) ? -q.n : q.n; const bool back = mat == Mat::shell && dot (q.p - whorl (q.rest.x, 0.0f, 0.0f, pose.ratio), even) < 0.0f; V3 n = even; const bool light = scheme.light;
            V3 g { 0.5f, 0, 1 }; if (mat == Mat::hood) g = leather (q, 3.0f, 1.6f, &n); else if (mat == Mat::head) g = leather (q, 3.0f, 1.5f, &n); else if (mat == Mat::sheath) g = leather (q, 0.5f, 0.3f, &n);
            const float flat = std::max (0.0f, dot (even, q.toEye));

            // ---- what it is made of
            V3 base = ivory; float thin = 0.2f, glossy = 1.0f, nacre_ = 0.0f, inside = 0.0f;
            switch (mat)
            {
                case Mat::shell:
                {
                    const float in = q.rest.x, a = std::abs (std::remainder (q.rest.y, 2.0f * pi)) / pi;           // a: 0 its outer edge, 1 its middle
                    if (back) { base = mix (chalk, warmPearl, 0.4f); break; }
                    // flames from its middle, broad at the outer edge and drawn thin where they meet; none near the mouth
                    const float warp = 0.55f * (fbm ({ in * 1.7f, a * 2.2f, 3.0f }, 3) - 0.5f) + 0.30f * a * a, wave = 0.5f + 0.5f * std::sin (in * 8.2f + warp * 9.0f), wide = 0.52f + 0.20f * std::cos (pi * a), some = smooth (0.85f, 1.65f, in + 0.5f * (fbm ({ in * 3.0f, a * 3.0f, 8.0f }, 2) - 0.5f));
                    const float flame = smooth (1.0f - wide - 0.045f, 1.0f - wide + 0.045f, wave) * some; base = mix (ivory, cream, 0.6f * fbm ({ in * 2.0f, a * 3.0f, 1.0f }, 3)); base = mix (base, mix (rust, ember, smooth (0.3f, 0.7f, fbm ({ in * 5.0f, a * 4.0f, 6.0f }, 3))), 0.94f * flame);
                    // the fine lines of its growing
                    const float line = noise ({ in * 95.0f, a * 5.0f, 2.0f }); base = base * (0.93f + 0.09f * line); n = unit (n + q.pv * ((noise ({ in * 95.0f + 0.3f, a * 5.0f, 2.0f }) - line) * 0.045f / std::max (0.05f, length (q.pv)))); glossy = 1.5f; break;
                }
                case Mat::rim: base = q.rest.z > 1.5f ? mix (pearl, chalk, 0.35f) : mix (chalk, ivory, 0.5f + 0.5f * std::sin (q.rest.y * 40.0f)); thin = 0.5f; break;
                case Mat::solid: base = mix (chalk, pearl, fbm (q.p * 5.0f, 3)); nacre_ = 0.4f; break;
                case Mat::nacre: base = pearl; nacre_ = 1.0f; inside = 1.0f; glossy = 2.0f; break;
                case Mat::wall: base = mix (pearl, warmPearl, 0.35f); nacre_ = 0.8f; inside = 1.0f; glossy = 1.8f; thin = 0.9f; break;
                case Mat::tube: { base = mix (hue (0xe2c9a4), hue (0x9a5f3a), 0.45f * noise (q.p * 22.0f)); thin = 1.1f; glossy = 1.4f; break; }
                case Mat::hood: { const float spots = smooth (0.58f, 0.80f, noise (q.rest * 9.0f)); base = mix (mix (tan_, umber, 0.55f * fbm (q.rest * 3.0f, 3)), sandy, 0.80f * spots); base = mix (base, sandy, 0.35f * g.y) * (0.78f + 0.22f * g.z); base = mix (base, rose, 0.35f * smooth (0.6f, 1.0f, q.rest.x)); thin = 0.4f; break; }
                case Mat::head: base = mix (mix (rose, sandy, 0.45f), umber, (t.index == 1 ? 0.12f : 0.35f) * g.y); if (t.index == 1) base = mix (base, ivory, 0.45f); thin = 0.8f; break;
                case Mat::sheath: base = mix (mix (tan_, rose, 0.45f), sandy, 0.5f * g.z); thin = 0.7f; break;
                case Mat::arm: { const float ring_ = 0.5f + 0.5f * std::sin (q.v * 88.0f); base = mix (mix (sandy, rose, 0.35f), ivory, 0.45f * q.v); base = base * (0.84f + 0.16f * ring_); thin = 1.5f; break; }
                case Mat::funnel: base = mix (sandy, rose, 0.35f); base = mix (base, night, 0.88f * smooth (0.86f, 0.98f, q.v)); thin = 1.3f; break;
                default: break;
            }

            // ---- the light: from the surface, high and soft; the blue all round; a rim of it from behind
            float deep = 0.0f; const float ne = std::max (0.0f, dot (n, q.toEye)), nl = dot (n, toLamp), seen = lampOn (q.p + even * 0.05f, 0.045f, deep, over > 1 ? hash ((int) (q.p.x * 311.0f), (int) (q.p.y * 311.0f), (int) (q.p.z * 311.0f)) * 6.2832f : 0.4f), shade = seen * smooth (-0.10f, 0.25f, dot (even, toLamp));
            const V3 lamp = light ? V3 { 1.75f, 1.75f, 1.68f } : V3 { 1.42f, 1.62f, 1.62f }, skyC = light ? V3 { 0.74f, 0.86f, 0.95f } : V3 { 0.28f, 0.56f, 0.80f }, below = light ? V3 { 0.62f, 0.70f, 0.78f } : V3 { 0.20f, 0.36f, 0.52f }, rim = light ? V3 { 0.75f, 0.90f, 1.0f } : V3 { 0.42f, 0.95f, 1.25f };
            const V3 all = lamp * (std::max (0.0f, 0.14f + 0.86f * nl) * shade) + mix (below, skyC, 0.5f + 0.5f * n.y) * (0.95f * q.ao); const V3 H = unit (toLamp + q.toEye); const float nh = std::max (0.0f, dot (n, H)), mh = std::max (0.0f, dot (unit (even * 0.6f + n * 0.4f), H));
            const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const float f0 = 0.030f + 0.75f * std::pow (std::min (0.92f, 1.0f - ne), 5.0f); const V3 sheen = lamp * ((0.050f * std::pow (nh, 40.0f) + 0.95f * std::pow (mh, 520.0f)) * shade) + mix (below, skyC * 1.3f, smooth (-0.5f, 0.7f, R.y)) * f0;
            const float away = clamp01 (0.6f - 0.7f * dot (even, toLamp)), edge = std::pow (1.0f - flat, 3.0f) * smooth (0.0f, 0.10f, flat); V3 total = base * all + base * V3 { std::exp (-0.8f * deep), std::exp (-1.8f * deep), std::exp (-2.0f * deep) } * lamp * (0.32f * thin * away) + sheen * glossy;
            if (nacre_ > 0.0f)
            {
                // mother of pearl: thin sheets, whose colour goes with how it is looked at and where
                const float along = fbm (q.p * 1.9f + V3 { 4, 2, 7 }, 3), layers = 0.55f + 1.7f * (1.0f - flat) + 1.5f * along + 0.35f * fbm (q.p * 7.0f, 2); const V3 sky_ = mix (below, skyC * 1.5f, smooth (-0.5f, 0.7f, R.y)) + lamp * (0.55f * std::pow (std::max (0.0f, dot (R, toLamp)), 9.0f) * (0.3f + 0.7f * shade));
                total = mix (total, total * 0.55f + (film (layers) * 0.62f + V3 { 0.36f, 0.36f, 0.36f }) * sky_ * base, 0.75f * nacre_); if (! light) total = total * mix (1.0f, 0.50f, inside);         // (dim in the dark, so that its own light is seen)
            }
            total = total + mix (base, V3 { 1, 1, 1 }, 0.35f) * rim * ((mat == Mat::shell && back ? 0.0f : 0.50f) * edge * (inside > 0.0f ? 0.25f : 1.0f));

            // ---- what the window lays its light and its liquid on
            if (t.part == (std::uint8_t) Part::chambers && t.index < 33 && mat != Mat::solid)
            {
                const int k = std::min (31, (int) t.index); const V3 lampAt = face.rooms[k]; const float size = std::max (0.02f, face.size[k]), d = length (q.p - lampAt) / size; own[0] = ((float) k + 1.0f) / 33.0f; own[1] = clamp01 (1.25f / (1.0f + 1.6f * d * d)); own[2] = clamp01 (0.5f + 0.5f * (q.p.y - lampAt.y) / (size * 1.02f)); own[3] = clamp01 (0.30f + 0.7f * edge + 0.4f * (sheen.x + sheen.y) * 0.5f); own[4] = 1.0f;
            }
            else if (mat == Mat::tube) { const float in = living - 0.05f + q.v * (each * (float) pose.rooms); own[0] = clamp01 (((float) pose.rooms - (in - living) / each + 0.5f) / 33.0f); own[1] = 1.0f; own[2] = 1.0f; own[3] = 1.0f; own[4] = 0.0f; }
            return total;
        }

        /** Its eye: a dark cup with a hole in it, and no lens. */
        V3 eye_ (const Triangle& t, const At& q) const
        {
            static const V3 brown = hue (0x8a5530), dark = hue (0x3d2215), sandy = hue (0xe3bd92), night = hue (0x040507); const bool light = scheme.light;
            const V3 r = unit (q.rest), n = q.n; const float ne = std::max (0.0f, dot (n, q.toEye)), rr = r.x < 0 ? 1.2f : std::sqrt (r.y * r.y + r.z * r.z), a = std::atan2 (r.y, r.z), hole = mix (0.13f, 0.40f, pose.hole);
            const float ray = fbm ({ std::cos (a) * 7.0f + 20.0f, std::sin (a) * 7.0f + 20.0f, rr * 2.6f }, 4), hair = noise ({ std::cos (a) * 34.0f + 50.0f, std::sin (a) * 34.0f + 50.0f, rr * 3.0f }); V3 c = mix (dark, brown, smooth (0.25f, 0.70f, 0.6f * ray + 0.4f * hair)); c = mix (c, sandy, 0.55f * smooth (0.66f, 0.92f, rr) + 0.25f * smooth (hole + 0.12f, hole + 0.02f, rr));
            // from the hole a fine groove runs down to its edge, as in the animal
            const float groove = smooth (0.030f, 0.012f, std::abs (r.z + 0.03f * std::sin (r.y * 9.0f))) * (r.y < 0 ? 1.0f : 0.0f) * smooth (hole * 0.8f, hole, rr) * smooth (0.98f, 0.90f, rr);
            const float nl = std::max (0.0f, 0.25f + 0.75f * dot (n, toLamp)); c = c * ((light ? 1.25f : 1.0f) * (0.45f + 0.95f * nl)); c = mix (c, night, std::max (0.88f * groove, 0.99f * smooth (hole + 0.018f, hole - 0.018f, rr)));
            const float f = 0.04f + 0.9f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f), up = dot (n, upward), rt = dot (n, right); const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; c = c + (light ? V3 { 0.85f, 0.95f, 1.0f } : V3 { 0.28f, 0.58f, 0.80f }) * (f * 0.8f * smooth (-0.4f, 0.8f, R.y));
            const float one = std::sqrt ((rt + 0.30f) * (rt + 0.30f) + (up - 0.42f) * (up - 0.42f) * 1.25f), two = std::sqrt ((rt - 0.34f) * (rt - 0.34f) + (up + 0.32f) * (up + 0.32f)); c = mix (c, V3 { 1.85f, 1.95f, 2.0f }, 0.96f * smooth (0.200f, 0.155f, one)); c = mix (c, V3 { 1.1f, 1.25f, 1.35f }, 0.62f * smooth (0.105f, 0.055f, two)); (void) t; return c;
        }
    };

    //==============================================================================
    /** The water off a reef: blue, light above and deep below, with shafts from the surface; far off the wall goes down. */
    inline void drawBlue (Painting& out, const View& view, int width, int height, const Look& look)
    {
        out.size (width, height); const Camera cam (view, width, height); const float turn = view.yaw * 1.4f; const bool light = look.light;
        std::vector<V3> c ((size_t) (width * height));
        for (int y = 0; y < height && ! out.stopped(); ++y)
            for (int x = 0; x < width; ++x)
            {
                const float ax = ((float) x - cam.midX) / (float) height, ay = (cam.midY - (float) y) / (float) height + 0.15f * view.pitch, up = smooth (-0.75f, 0.70f, ay); V3 q = mix (look.low, look.high, light ? up : up * up * 0.92f + 0.06f);
                // shafts, wide and slow, from the surface
                const float sx = ax + 0.22f, sy = 1.15f - ay, slant = sx / sy * 3.0f + turn * 0.4f, shaft = std::pow (clamp01 (1.75f * fbm ({ slant * 2.6f + 7.0f, sy * 0.30f, 2.0f }, 4) - 0.55f), 1.5f) * smooth (-0.60f, 0.45f, ay); q = q + (light ? V3 { 0.9f, 0.95f, 1.0f } : look.high) * (shaft * (light ? 0.14f : 0.55f));
                // the wall of the reef, far off: two depths of it
                for (int k = 0; k < 2; ++k) { const float far_ = k == 0 ? 1.0f : 0.0f, edge = -0.02f - 0.30f * far_ + (0.20f + 0.10f * far_) * std::sin (ax * (1.1f + 0.5f * far_) + turn + 2.0f * far_) + 0.16f * (fbm ({ ax * 3.4f + turn * (1.2f - 0.4f * far_) + 9.0f * far_, 3.0f, 5.0f }, 4) - 0.5f) - 0.30f, in = smooth (edge + 0.035f, edge - 0.10f, ay); q = mix (q, mix (look.low, look.high, light ? 0.55f - 0.2f * far_ : 0.10f) * (0.80f + 0.25f * fbm ({ ax * 8.0f + turn, ay * 8.0f, 4.0f + far_ }, 3)), in * (light ? 0.35f : 0.42f)); }
                c[(size_t) (y * width + x)] = q;
            }
        // what drifts in it, near and far, each as large and as soft as the lens makes it there
        const float set = view.distance, open = 0.24f;
        for (int k = 0; k < 360; ++k)
        {
            const V3 p { -13.0f + 26.0f * hash (k, 1, 141), -8.0f + 16.0f * hash (k, 2, 141), -13.0f + 26.0f * hash (k, 3, 141) }; const auto s = cam.toScreen (p); if (s.iw <= 0.045f || s.iw > 0.17f) continue;
            const float own = hash (k, 4, 141), size = (0.008f + 0.028f * own * own * own) * cam.scale * s.iw, blur = open * std::abs (s.iw - 1.0f / set) * cam.scale, r = std::max (0.7f, std::sqrt (size * size + blur * blur)), bright = std::min (1.0f, size * size / (r * r) * 1.7f + 0.010f) * (0.35f + 0.65f * hash (k, 5, 141)); const V3 tone = light ? look.low * 0.6f : V3 { 0.55f, 0.85f, 1.0f };
            for (int y = std::max (0, (int) (s.y - r - 1)); y <= std::min (height - 1, (int) (s.y + r + 1)); ++y)
                for (int x = std::max (0, (int) (s.x - r - 1)); x <= std::min (width - 1, (int) (s.x + r + 1)); ++x) { const float dx = ((float) x + 0.5f - s.x) / r, dy = ((float) y + 0.5f - s.y) / r, d = std::sqrt (dx * dx + dy * dy), a = smooth (1.05f, blur > size ? 0.66f : 0.25f, d) * bright; if (a <= 0.0f) continue; auto& q = c[(size_t) (y * width + x)]; q = light ? mix (q, tone, a * 0.35f) : q + tone * (a * 0.40f); }
        }
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) out.argb[(size_t) (y * width + x)] = pack (c[(size_t) (y * width + x)], 1.0f, x, y);
    }
}
