#pragma once

#include "EledoneModel.h"
#include "SepiaRender.h"            // the sea bed it sits on is the cuttlefish's, in other colours

/*  Draws Eledone's animal (CreaturePainter.h) on its sea bed.

    What the sound does is not drawn into the picture but laid over it by the window: the light each arm holds, and the wave that
    runs over its skin when it is touched. For that each point keeps:

      0      whose light falls there most: the arm's number, in ninths (an arm: its own)
      1      how much of that light falls on it
      2      where along its arm it is: 0 at the ring, 1 at the tip
      3      how open a colour cell is that covers it: the wave opens them
      4      1 on an arm, a half on the head, the mantle and the web, 0 on the ground */

namespace tonkori::fx::eledone3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x4a5f8f), low = hue (0x0d1128), sand = hue (0x9a7f78);
        bool operator== (const Look& o) const noexcept { return light == o.light && length (high - o.high) < 1.0e-5f && length (low - o.low) < 1.0e-5f && length (sand - o.sand) < 1.0e-5f; }
    };

    /** Its skin, on a tile that repeats: warts of three sizes, the fine net between them, and the colour cells. Worked out once for all windows. */
    struct Skin
    {
        Relief tile;
        void make (const std::atomic<bool>* stop = nullptr)
        {
            tile.tiled = true;
            tile.bake (800, 800, [] (float u, float v)
            {
                auto cells = [] (float x, float y, int n, int salt, float& number, float& second) { const int cx = (int) std::floor (x), cy = (int) std::floor (y); float best = 9.0f; second = 9.0f; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const int a = (cx + i + n) % n, b = (cy + j + n) % n; const float dx = (float) (cx + i) + 0.1f + 0.8f * hash (a, b, salt) - x, dy = (float) (cy + j) + 0.1f + 0.8f * hash (a, b, salt + 1) - y, d = std::sqrt (dx * dx + dy * dy); if (d < best) { second = best; best = d; number = hash (a, b, salt + 2); } else if (d < second) second = d; } return best; };
                float n1 = 0, n2 = 0, n3 = 0, s1 = 0, s2 = 0, s3 = 0; const float a = cells (u * 9, v * 9, 9, 201, n1, s1), b = cells (u * 27, v * 27, 27, 207, n2, s2), c = cells (u * 72, v * 72, 72, 213, n3, s3);
                const float wart = smooth (0.30f + 0.16f * n1, 0.04f, a) * (n1 > 0.45f ? 1.0f : 0.25f), grain = smooth (0.40f, 0.05f, b), net = smooth (0.0f, 0.22f, s3 - c), patch = smooth (0.02f, 0.34f, s2 - b);
                return Relief::Made { 0.0105f * wart + 0.0042f * grain + 0.0016f * net, { patch * (0.55f + 0.45f * n2), std::max (wart, 0.45f * grain * n2), net * (0.65f + 0.35f * n3) }, 1.0f, 1.0f };
            }, 0.020f, 0.0060f, stop);
        }
    };

    class Renderer : public Painter
    {
    public:
        std::shared_ptr<const Skin> skin; Look scheme;
        Renderer() { numbered = true; anyGlass = true; }

        void setPose (const View& v, int width, int height, const Pose& p, bool fine_)
        {
            fine = fine_; look (v, width, height, fine ? 2 : 1); pose = p; mesh = build (p, face, fine ? 1.2f : 0.70f); place();
            toLamp = unit (V3 { 0.36f, 0.90f, -0.26f }); shadow (toLamp, { 0.0f, -0.6f, -0.9f }, 5.2f, fine ? 1000 : 480);
            if (fine) { Face unused; sky (build (p, unused, 0.45f, false), 30, { 0.0f, -0.6f, -0.9f }, 5.2f); } else for (auto& q : mesh.v) q.ao = 0.85f;
        }
        const Face& faceNow() const noexcept { return face; }

    private:
        Face face; Pose pose; V3 toLamp; bool fine = false;

        bool twoSided (const Triangle& t) const override { const auto m = (Mat) t.mat; return m == Mat::web || m == Mat::lid || m == Mat::shell || m == Mat::ground; }
        bool seeThrough (const Triangle& t) const override { return (Mat) t.mat == Mat::ground; }
        /** The ground is not drawn, only what the animal takes from the light on it. */
        V3 clear (const Triangle&, const At& q) const override
        {
            float deep = 0.0f; const float lit = lampOn (q.p + V3 { 0, 0.03f, 0 }, 0.05f, deep, over > 1 ? hash ((int) (q.p.x * 211.0f), 3, (int) (q.p.z * 211.0f)) * 6.2832f : 0.4f), round = fine ? smooth (0.0f, 1.0f, clamp01 (q.ao)) : 1.0f, edge = smooth (0.0f, 0.10f, q.u) * smooth (1.0f, 0.90f, q.u) * smooth (0.0f, 0.06f, q.v) * smooth (1.0f, 0.90f, q.v);
            const float s = mix (0.40f, 1.0f, lit) * mix (0.42f, 1.0f, round); return V3 { 1, 1, 1 } * mix (1.0f, s, edge);
        }
        V3 leather (const At& q, float ku, float kv, float deep, V3* bend) const { if (skin == nullptr || ! q.sloped) return { 0.5f, 0.0f, 0.8f }; const auto g = skin->tile.at (q.u * ku, q.v * kv); if (bend != nullptr) *bend = leaned (*bend, q.pu, q.pv, g.hu * ku * deep, g.hv * kv * deep); return g.colour; }
        /** Whose light is nearest, how far (squared), and how clearly it is: 0 half way between two of them, so that no edge is seen where one gives way to the next. */
        int nearestTip (V3 p, float& d, float& clearly) const { int k = 0; float next = 1.0e9f; d = 1.0e9f; for (int i = 0; i < armsAll; ++i) if (const V3 to = p - face.tips[i]; dot (to, to) < d) { next = d; d = dot (to, to); k = i; } else next = std::min (next, dot (to, to)); clearly = smooth (0.0f, 0.55f, std::sqrt (next) - std::sqrt (d)); return k; }

        V3 colour (const Triangle& t, const At& q, std::array<float, 9>& own) const override
        {
            static const V3 rust = hue (0xa8482a), ember = hue (0x6e2418), clay = hue (0xc97a4e), apricot = hue (0xe6a877), cream = hue (0xf2dcc4), rose = hue (0xe5a497), plum = hue (0x5d2436), pinkShell = hue (0xe6a6a0), white = hue (0xf3ebe0), night = hue (0x08070b);
            const auto mat = (Mat) t.mat; float dist = 0.0f, clearly = 1.0f;
            if (mat == Mat::ground) { const int k = nearestTip (q.p, dist, clearly); own[0] = ((float) k + 1.0f) / 9.0f; own[1] = clamp01 (1.05f * std::exp (-dist / 0.42f)) * clearly; own[4] = 0.0f; return {}; }
            if (mat == Mat::eye) return eye_ (t, q);
            const V3 even = dot (q.n, q.toEye) < 0 && twoSided (t) ? -q.n : q.n; V3 n = even; const bool light = scheme.light; V3 g { 0.5f, 0, 0.8f };
            switch (mat) { case Mat::body: g = leather (q, 3.0f, 2.6f, 0.95f, &n); break; case Mat::arm: g = leather (q, 1.0f, 4.0f, 0.75f, &n); break; case Mat::web: g = leather (q, 0.9f, 0.7f, 0.6f, &n); break; case Mat::lid: g = leather (q, 1.0f, 0.3f, 0.5f, &n); break; case Mat::funnel: g = leather (q, 1.0f, 0.5f, 0.4f, &n); break; case Mat::horn: g = leather (q, 0.5f, 0.3f, 0.6f, &n); break; default: break; }
            const float flat = std::max (0.0f, dot (even, q.toEye));

            // ---- what it is made of: rusty above, pale below, darker where it is thick with colour cells
            const float cloud = fbm (q.p * 1.3f + V3 { 6, 2, 9 }, 4), fine_ = fbm (q.p * 5.0f, 3); V3 base = mix (mix (clay, rust, smooth (0.30f, 0.62f, cloud)), ember, 0.55f * g.x * smooth (0.35f, 0.75f, 0.5f * cloud + 0.5f * fine_)); base = mix (base, apricot, 0.50f * g.y); float thin = 0.5f, glossy = 1.0f, under = 0.0f, along = 0.0f, on = 0.5f;
            switch (mat)
            {
                case Mat::body: under = smooth (-0.10f, -0.70f, even.y) * 0.5f; base = mix (base, rust, 0.25f * smooth (0.55f, 0.95f, q.rest.x)); { const float spot = smooth (0.62f, 0.86f, noise (q.p * 2.6f + V3 { 3, 8, 1 })); base = mix (base, apricot, 0.40f * spot); } break;
                case Mat::arm: { along = q.rest.x; on = 1.0f; under = smooth (0.05f, -0.45f, q.rest.y); const float band = 0.5f + 0.5f * std::sin (along * 46.0f + 2.0f * cloud); base = mix (base, ember, 0.30f * band * (1.0f - under)); base = mix (base, apricot, 0.35f * smooth (0.65f, 1.0f, along)); thin = 0.6f + 0.9f * along; break; }
                case Mat::sucker: { along = 0.12f + 0.86f * q.rest.x * 0.0f; on = 1.0f; const float v = q.rest.x; base = mix (cream, rose, 0.45f + 0.25f * smooth (0.30f, 0.55f, v)); base = mix (base, plum, 0.62f * smooth (0.70f, 0.95f, v)); thin = 1.1f; glossy = 1.5f; const int k = std::min (7, (int) t.index); along = clamp01 (1.0f - length (q.p - face.tips[k]) / 3.4f); break; }
                case Mat::web: { const float in = q.rest.x; under = dot (q.n, V3 { 0, 1, 0 }) < 0 && dot (q.n, q.toEye) < 0 ? 0.8f : 0.0f; const float free_ = smooth (0.30f, 0.95f, q.rest.z); under *= free_; base = mix (base, mix (rose, apricot, 0.35f), free_ * (0.40f + 0.25f * in)); base = mix (base, cream, 0.45f * free_ * smooth (0.95f, 1.0f, in)); base = base * (0.90f + 0.14f * std::sin (q.rest.y * 60.0f) * free_ * (1.0f - 0.5f * in)); thin = 1.5f; along = 0.0f; break; }
                case Mat::lid: base = mix (base, apricot, 0.35f); base = mix (base, plum, 0.65f * smooth (0.90f, 0.99f, q.v)); break;
                case Mat::horn: base = mix (base, apricot, 0.25f + 0.55f * q.v); thin = 1.3f; break;
                case Mat::funnel: base = mix (mix (apricot, rose, 0.4f), cream, 0.3f); base = mix (base, night, 0.86f * smooth (0.86f, 0.98f, q.v)); thin = 1.4f; break;
                case Mat::shell: { const float v = q.rest.x, a = q.rest.y, ring_ = 0.5f + 0.5f * std::sin (v * 34.0f + 1.4f * fbm ({ v * 3.0f, a * 1.5f, 1.0f }, 3)), rib = 0.5f + 0.5f * std::cos (a * 23.0f); base = mix (mix (white, cream, 0.6f), pinkShell, 0.35f + 0.65f * ring_ * smooth (0.05f, 0.4f, v)); base = mix (base, rust, 0.42f * ring_ * ring_ * (0.4f + 0.6f * rib)); base = base * (0.34f + 0.22f * rib); thin = 0.3f; glossy = 1.0f; on = 0.0f; break; }
                default: break;
            }
            base = mix (base, mix (cream, rose, 0.30f + 0.3f * cloud), under) * (0.80f + 0.20f * g.z);

            // ---- the light: the sun through the surface, the water all round, and what the sand gives back
            float deep = 0.0f; const float ne = std::max (0.0f, dot (n, q.toEye)), nl = dot (n, toLamp), seen = lampOn (q.p + even * 0.045f, 0.045f, deep, over > 1 ? hash ((int) (q.p.x * 311.0f), (int) (q.p.y * 311.0f), (int) (q.p.z * 311.0f)) * 6.2832f : 0.4f), shade = seen * smooth (-0.08f, 0.24f, dot (even, toLamp));
            const float net = mix (1.0f, sepia3d::caustic (q.p.x - q.p.y * toLamp.x / toLamp.y, q.p.z - q.p.y * toLamp.z / toLamp.y), light ? 0.36f : 0.48f);
            const V3 lamp = light ? V3 { 2.00f, 1.92f, 1.76f } : V3 { 1.62f, 1.50f, 1.42f }, skyC = light ? V3 { 0.66f, 0.74f, 0.86f } : V3 { 0.34f, 0.42f, 0.68f }, below = light ? V3 { 0.56f, 0.48f, 0.44f } : V3 { 0.22f, 0.16f, 0.18f }, rim = light ? V3 { 0.80f, 0.86f, 1.0f } : V3 { 0.62f, 0.78f, 1.35f };
            const V3 all = lamp * (std::max (0.0f, 0.12f + 0.88f * nl) * shade * net) + mix (below, skyC, 0.5f + 0.5f * n.y) * (0.95f * q.ao); const V3 H = unit (toLamp + q.toEye); const float nh = std::max (0.0f, dot (n, H)), mh = std::max (0.0f, dot (unit (even * 0.6f + n * 0.4f), H));
            const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; const float f0 = 0.026f + 0.60f * std::pow (std::min (0.92f, 1.0f - ne), 5.0f); const V3 sheen = lamp * ((0.060f * std::pow (nh, 34.0f) + 0.55f * std::pow (mh, 380.0f)) * shade) + mix (below, skyC * 1.3f, smooth (-0.5f, 0.7f, R.y)) * f0;
            const float away = clamp01 (0.6f - 0.7f * dot (even, toLamp)), edge = std::pow (1.0f - flat, 3.0f) * smooth (0.0f, 0.10f, flat); V3 total = base * all + base * V3 { std::exp (-0.7f * deep), std::exp (-1.9f * deep), std::exp (-2.4f * deep) } * lamp * (0.36f * thin * away) + sheen * glossy + mix (base, V3 { 1, 1, 1 }, 0.35f) * rim * (0.45f * edge * std::min (1.0f, 0.5f + thin));
            if (mat == Mat::body) for (int k = 0; k < 2; ++k) { const V3 to = q.p - (face.eyes[k] + V3 { k == 0 ? 0.10f : -0.10f, -0.44f, -0.10f }); total = total + rose * all * (0.38f * std::exp (-dot (to, to) / 0.035f)); }         // (a cheek under each eye)

            // ---- what the window lays its lights on
            if (on == 1.0f) { const int k = std::min (7, (int) t.index); const V3 to = q.p - face.tips[k]; const float d = dot (to, to), facing = 0.35f + 0.65f * std::max (0.0f, -dot (n, unit (to))); own[0] = ((float) k + 1.0f) / 9.0f; own[1] = clamp01 (1.15f * facing / (1.0f + 7.0f * d)); own[2] = along; }
            else { const int k = nearestTip (q.p, dist, clearly); const V3 to = q.p - face.tips[k]; own[0] = ((float) k + 1.0f) / 9.0f; own[1] = clamp01 (0.95f * std::max (0.0f, 0.2f - 0.8f * dot (n, unit (to))) / (1.0f + 1.6f * dist)) * clearly; own[2] = 0.0f; }
            own[3] = clamp01 (0.35f + 0.65f * g.x); own[4] = on; return total;
        }

        /** Its eye: gold, with a bar for a pupil that stays level. */
        V3 eye_ (const Triangle& t, const At& q) const
        {
            static const V3 gold = hue (0xe2b04c), amber = hue (0xa8601f), pale = hue (0xf6e3ae), dark = hue (0x3a1a10), night = hue (0x050508); const bool light = scheme.light;
            const V3 r = unit (q.rest), n = q.n, ex = face.eyeOut[t.index & 1], ez = unit (cross (ex, V3 { 0, 1, 0 })), ey = cross (ez, ex); const V3 way { dot (q.toEye, ex), dot (q.toEye, ey), dot (q.toEye, ez) }; const float ne = std::max (0.0f, dot (n, q.toEye));
            const float slide = 0.14f / std::max (0.35f, way.x), iy_ = r.y - way.y * slide * 0.7f, iz_ = r.z - way.z * slide * 0.7f, lean = (t.index & 1) == 0 ? 0.24f : -0.24f, iy = iy_ * std::cos (lean) - iz_ * std::sin (lean), iz = iz_ * std::cos (lean) + iy_ * std::sin (lean), rr = r.x < 0 ? 1.2f : std::sqrt (iy * iy + iz * iz), a = std::atan2 (iy, iz);
            const float ray = fbm ({ std::cos (a) * 8.0f + 20.0f, std::sin (a) * 8.0f + 20.0f, rr * 2.4f }, 4), hair = noise ({ std::cos (a) * 40.0f + 50.0f, std::sin (a) * 40.0f + 50.0f, rr * 3.0f }), low = smooth (0.45f, -0.70f, iy);
            V3 c = mix (amber, gold, smooth (0.25f, 0.65f, 0.6f * ray + 0.4f * hair)); c = mix (c, pale, 0.45f * smooth (0.30f, 0.62f, rr) * smooth (0.86f, 0.70f, rr)); c = mix (c, dark, 0.70f * smooth (0.74f, 0.96f, rr)); c = c * ((light ? 1.15f : 0.95f) * (0.55f + 0.75f * low));
            // the bar: rounded at its ends, a little higher in the middle
            const float x = std::abs (iz) / 0.56f, tall = 0.205f * std::sqrt (std::max (0.0f, 1.0f - std::pow (x, 5.0f))), bar = x < 1.0f ? smooth (0.020f, -0.020f, std::abs (iy + 0.02f) - tall) : 0.0f; c = mix (c, pale, 0.35f * smooth (0.10f, 0.0f, std::abs (iy + 0.02f) - tall) * (x < 1.1f ? 1.0f : 0.0f)); c = mix (c, night, 0.985f * bar);
            const float f = 0.045f + 0.95f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f), up = dot (n, upward), rt = dot (n, right); const V3 R = n * (2.0f * dot (n, q.toEye)) - q.toEye; c = c + (light ? V3 { 0.85f, 0.92f, 1.0f } : V3 { 0.34f, 0.46f, 0.78f }) * (f * 0.85f * smooth (-0.4f, 0.8f, R.y));
            const float one = std::sqrt ((rt - 0.30f) * (rt - 0.30f) + (up - 0.42f) * (up - 0.42f) * 1.25f), two = std::sqrt ((rt + 0.34f) * (rt + 0.34f) + (up + 0.30f) * (up + 0.30f)); c = mix (c, V3 { 1.95f, 1.95f, 2.0f }, 0.96f * smooth (0.215f, 0.165f, one)); c = mix (c, V3 { 1.2f, 1.25f, 1.4f }, 0.66f * smooth (0.115f, 0.060f, two)); return c;
        }
    };

    //==============================================================================
    /** The sea bed under it, at the end of the day. */
    inline void drawDusk (Painting& out, const View& view, int width, int height, const Look& look) { sepia3d::Look l; l.light = look.light; l.high = look.high; l.low = look.low; l.sand = look.sand; sepia3d::drawBed (out, view, width, height, l); }
}
