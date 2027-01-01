#pragma once

#include "FigureScene.h"

/*  How a figure is drawn. Standard C++ only, no JUCE, no graphics-card code: a picture is the same on every machine.

      The still parts are drawn many times over, each time from a slightly different place in the pixel, with the lamp a
      little to one side and with one other direction of the sky, and averaged. Smooth edges, soft shadows, the dark where two
      things meet and the blur of what the floor mirrors all come from that, and the picture gets finer as the passes come in.
      The moving parts are drawn into that for every picture of the sound: with the still ones before or behind them, their
      shadows on what is there, and glass over it all, bending what lies behind. */

namespace tonkori::fx::figure
{
    /** The colour scheme's part in it, as light. */
    struct Look
    {
        bool light = false; V3 back { 0.008f, 0.008f, 0.008f }, ground { 0.05f, 0.05f, 0.05f };
        bool operator== (const Look& o) const noexcept { return light == o.light && back.x == o.back.x && back.y == o.back.y && back.z == o.back.z && ground.x == o.ground.x && ground.y == o.ground.y && ground.z == o.ground.z; }
    };

    /** Light to what a screen shows, by a table. */
    struct Film
    {
        static constexpr int n = 4096; std::array<std::uint8_t, n + 1> to {}; std::array<float, 256> from {};
        static float curve (float v) noexcept { v = std::max (0.0f, v) * 0.82f; v = clamp01 ((v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f)); return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f; }
        Film() { for (int i = 0; i <= n; ++i) { const float q = (float) i / (float) n; to[(size_t) i] = (std::uint8_t) (curve (q * q * 9.0f) * 255.0f + 0.5f); } int k = 0; for (int b = 0; b < 256; ++b) { while (k < 60000 && curve ((float) k * (float) k * 2.5e-9f) * 255.0f < (float) b) ++k; from[(size_t) b] = (float) k * (float) k * 2.5e-9f; } }
        static const Film& get() { static const Film f; return f; }
        std::uint32_t pack (V3 c) const noexcept { auto one = [&] (float v) { return (std::uint32_t) to[(size_t) (std::sqrt (std::min (1.0f, std::max (0.0f, v) * (1.0f / 9.0f))) * (float) n)]; }; return 0xff000000u | (one (c.x) << 16) | (one (c.y) << 8) | one (c.z); }
        /** The light that shows as this colour of the screen. */
        V3 light (std::uint32_t rgb) const noexcept { return { from[(rgb >> 16) & 255], from[(rgb >> 8) & 255], from[rgb & 255] }; }
    };

    //==============================================================================
    /** The lamps of the room: a large soft one high on the left, two tall strips beside, a long one behind; and the room itself. */
    struct Studio
    {
        bool light = false; V3 key, keyU, keyV, rimA, rimAU, rimAV, rimB, rimBU, rimBV, top, topU, topV, front, keyColour, floorColour;
        static void frame (V3 d, V3 up, V3& u, V3& v) { u = unit (cross (up, d)); v = cross (d, u); }
        void aim (const Camera& c, const Look& l)
        {
            light = l.light; const V3 eye = -c.forward, r = c.right, up { 0, 1, 0 };
            key = unit (eye * 0.50f + up * 1.05f - r * 0.62f); frame (key, up, keyU, keyV);
            rimA = unit (r * 1.0f + up * 0.32f - eye * 0.10f); frame (rimA, up, rimAU, rimAV);
            rimB = unit (-r * 1.0f + up * 0.18f - eye * 0.42f); frame (rimB, up, rimBU, rimBV);
            top = unit (up * 0.62f - eye * 1.0f); frame (top, up, topU, topV); front = unit (eye + up * 0.30f + r * 0.22f);
            keyColour = light ? V3 { 1.55f, 1.50f, 1.42f } : V3 { 2.7f, 2.55f, 2.32f }; floorColour = l.ground;
        }
        static float box (V3 d, V3 at, V3 u, V3 v, float hu, float hv, float soft) noexcept
        {
            const float w = dot (d, at); if (w < 0.05f) return 0.0f; const float x = std::abs (dot (d, u) / w), y = std::abs (dot (d, v) / w), e = 0.03f + soft * 0.95f;
            return smooth (hu + e, std::max (0.0f, hu - e), x) * smooth (hv + e, std::max (0.0f, hv - e), y) * std::min (1.0f, (hu * hv) / ((hu + 0.55f * e) * (hv + 0.55f * e)) * 1.15f);
        }
        /** What a surface mirrors in a direction: the big lamp by itself, and all the rest. */
        V3 mirror (V3 d, float soft, float& lamp) const noexcept
        {
            lamp = box (d, key, keyU, keyV, 0.46f, 0.32f, soft) * (light ? 3.4f : 5.0f);
            const float up = d.y; V3 c;
            if (light)
            {
                // (white all round would leave metal without a shape: the room is grey, with a bright horizon, dark cloths beside and a white ceiling strip)
                c = mix (floorColour * 0.62f, V3 { 0.155f, 0.158f, 0.165f }, smooth (-0.06f - soft * 0.4f, 0.10f + soft * 0.4f, up)) + V3 { 0.62f, 0.62f, 0.62f } * smooth (0.34f + 0.3f * soft, 0.0f, std::abs (up - 0.10f)) * (1.0f - 0.45f * soft);
                const float dark = std::max (box (d, rimA, rimAU, rimAV, 0.26f, 1.5f, soft), box (d, rimB, rimBU, rimBV, 0.22f, 1.5f, soft)); c = c * (1.0f - 0.90f * dark) + V3 { 1.9f, 1.9f, 1.9f } * box (d, top, topU, topV, 1.2f, 0.12f, soft);
            }
            else
            {
                c = mix (floorColour * 0.75f, V3 { 0.085f, 0.092f, 0.108f }, smooth (-0.10f - soft * 0.4f, 0.12f + soft * 0.4f, up)) + V3 { 0.20f, 0.215f, 0.245f } * smooth (0.60f, 0.0f, std::abs (up - 0.14f));
                c = c + V3 { 2.5f, 2.7f, 3.1f } * box (d, rimA, rimAU, rimAV, 0.12f, 0.80f, soft) + V3 { 1.5f, 1.45f, 1.35f } * box (d, rimB, rimBU, rimBV, 0.09f, 0.75f, soft) + V3 { 1.3f, 1.35f, 1.5f } * box (d, top, topU, topV, 0.95f, 0.10f, soft);
                // (a pale cloth behind the viewer, so that a flat face of metal turned this way has its own colour)
                const float f = std::max (0.0f, dot (d, front)); c = c + V3 { 0.44f, 0.45f, 0.47f } * (f * f * f * f);
            }
            return c;
        }
        /** The light that comes from a direction of the room, for what is not shiny. */
        V3 sky (V3 d) const noexcept
        {
            if (light) return d.y > 0 ? V3 { 0.62f, 0.62f, 0.62f } * (0.75f + 0.35f * d.y) : floorColour * 0.55f;
            const float a = std::max (0.0f, dot (d, rimA)), b = std::max (0.0f, dot (d, rimB)); return d.y > 0 ? V3 { 0.15f, 0.158f, 0.178f } * (0.7f + 0.6f * d.y) + V3 { 0.50f, 0.54f, 0.62f } * (a * a * a) + V3 { 0.30f, 0.29f, 0.27f } * (b * b * b) : floorColour * 0.45f;
        }
    };

    /** What the room looks like in every direction, for each of so many roughnesses: worked out once for a view, looked up after. */
    struct Room
    {
        static constexpr int n = 144, levels = 9; struct Q { float r, g, b, lamp; }; std::vector<Q> t;
        void fill (const Studio& s)
        {
            t.resize ((size_t) (n * n * levels));
            for (int l = 0; l < levels; ++l) for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i)
            {
                float x = ((float) i + 0.5f) / (float) n * 2 - 1, y = ((float) j + 0.5f) / (float) n * 2 - 1; const float z = 1 - std::abs (x) - std::abs (y); if (z < 0) { const float ox = x; x = (1 - std::abs (y)) * (x < 0 ? -1.0f : 1.0f); y = (1 - std::abs (ox)) * (y < 0 ? -1.0f : 1.0f); }
                float lamp = 0; const V3 c = s.mirror (unit ({ x, z, y }), (float) l / (float) (levels - 1) * 0.8f, lamp); t[(size_t) ((l * n + j) * n + i)] = { c.x, c.y, c.z, lamp };
            }
        }
        V3 at (V3 d, float rough, float& lamp) const noexcept
        {
            const float k = 1.0f / (std::abs (d.x) + std::abs (d.y) + std::abs (d.z)); float x = d.x * k, y = d.z * k; if (d.y < 0) { const float ox = x; x = (1 - std::abs (y)) * (x < 0 ? -1.0f : 1.0f); y = (1 - std::abs (ox)) * (y < 0 ? -1.0f : 1.0f); }
            const float fx = std::min ((float) n - 1.001f, std::max (0.0f, (x * 0.5f + 0.5f) * (float) n - 0.5f)), fy = std::min ((float) n - 1.001f, std::max (0.0f, (y * 0.5f + 0.5f) * (float) n - 0.5f)), fl = std::min ((float) levels - 1.001f, std::max (0.0f, rough * 1.25f * (float) (levels - 1)));
            const int i = (int) fx, j = (int) fy, l = (int) fl; const float a = fx - (float) i, b = fy - (float) j, c = fl - (float) l; const Q* q = &t[(size_t) ((l * n + j) * n + i)]; const Q* u = q + n * n; Q o {};
            auto one = [&] (const Q& v, float w) { o.r += v.r * w; o.g += v.g * w; o.b += v.b * w; o.lamp += v.lamp * w; }; const float w00 = (1 - a) * (1 - b), w10 = a * (1 - b), w01 = (1 - a) * b, w11 = a * b; one (q[0], w00 * (1 - c)); one (q[1], w10 * (1 - c)); one (q[n], w01 * (1 - c)); one (q[n + 1], w11 * (1 - c)); one (u[0], w00 * c); one (u[1], w10 * c); one (u[n], w01 * c); one (u[n + 1], w11 * c);
            lamp = o.lamp; return { o.r, o.g, o.b };
        }
    };
    /** Noise from a table: along a line, and in space (it comes round again after 64). */
    struct Dust
    {
        std::vector<float> v; Dust() { v.resize (64 * 64 * 64); for (int i = 0; i < 64 * 64 * 64; ++i) v[(size_t) i] = hash (i & 63, (i >> 6) & 63, i >> 12); }
        static const Dust& get() { static const Dust d; return d; }
        float line (float x, float y) const noexcept { const float f = std::floor (x); const int i = (int) f, k = (int) std::floor (y) * 977; float a = x - f; a = a * a * (3 - 2 * a); return mix (v[(size_t) ((i + k) & 262143)], v[(size_t) ((i + 1 + k) & 262143)], a); }
        float at (V3 p) const noexcept
        {
            const float fx = std::floor (p.x), fy = std::floor (p.y), fz = std::floor (p.z); float a = p.x - fx, b = p.y - fy, c = p.z - fz; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); c = c * c * (3 - 2 * c); const int x0 = (int) fx & 63, x1 = (x0 + 1) & 63, y0 = ((int) fy & 63) << 6, y1 = (y0 + 64) & 4095, z0 = ((int) fz & 63) << 12, z1 = (z0 + 4096) & 262143; auto g = [&] (int q) { return v[(size_t) q]; };
            return mix (mix (mix (g (x0 | y0 | z0), g (x1 | y0 | z0), a), mix (g (x0 | y1 | z0), g (x1 | y1 | z0), a), b), mix (mix (g (x0 | y0 | z1), g (x1 | y0 | z1), a), mix (g (x0 | y1 | z1), g (x1 | y1 | z1), a), b), c);
        }
    };

    //==============================================================================
    class Painter
    {
    public:
        static constexpr int allPasses = 40, noPart = 0;
        const std::atomic<bool>* stop = nullptr;
        std::vector<std::uint32_t> out; std::vector<std::uint8_t> parts; int w = 0, h = 0;

        /** A new picture: everything that stands still is put in its place. */
        void begin (Scene& s, const View& v, int width, int height, const Look& l)
        {
            w = width; h = height; look = l; view = v; cam = Camera (v, w, h); studio.aim (cam, l); room.fill (studio); passes = 0; knowsWhere = false; panesMade = false; scene = &s; const auto n = (size_t) (w * h);
            rest.assign (n, {}); byKey.assign (n, {}); body.assign (n, {}); glowOn.assign (n, {}); z4.assign (n * 4, 0.0f); stillPart.assign (n, 0); out.assign (n, 0xff000000u); parts.assign (n, 0); frame.assign (n, {}); onFloor.assign (n, 0);
            still.clear(); glass.clear(); V3 lo { 1e9f, 1e9f, 1e9f }, hi { -1e9f, -1e9f, -1e9f };
            for (auto& b : s.bodies) { place (b); for (auto& q : b.now) { lo = { std::min (lo.x, q.p.x), std::min (lo.y, q.p.y), std::min (lo.z, q.p.z) }; hi = { std::max (hi.x, q.p.x), std::max (hi.y, q.p.y), std::max (hi.z, q.p.z) }; } }
            middle = (lo + hi) * 0.5f; reach = 0.5f * length (hi - lo) + 0.05f; if (s.bodies.empty()) { middle = v.target; reach = 1; }
            collect (still, [] (const Body& b) { return ! b.moves && b.stuff.clear <= 0; }); depths (still, z4);
        }
        int done() const noexcept { return passes; }
        bool finished() const noexcept { return passes >= allPasses; }

        /** One more look at what stands still. */
        void pass()
        {
            auto radical = [] (int n, int base) { float f = 1.0f, r = 0.0f; for (int i = n + 1; i > 0; i /= base) { f /= (float) base; r += f * (float) (i % base); } return r; };
            const int k = passes; const float jx = radical (k, 2) - 0.5f, jy = radical (k, 3) - 0.5f, la = radical (k, 5) * 2 - 1, lb = radical (k, 7) * 2 - 1;
            const V3 toKey = unit (studio.key + studio.keyU * (la * 0.20f) + studio.keyV * (lb * 0.15f));
            const float sy = 1 - 2 * radical (k, 2), sr = std::sqrt (std::max (0.0f, 1 - sy * sy)), sa = radical (k, 3) * 2 * pi; const V3 toSky { sr * std::cos (sa), sy, sr * std::sin (sa) };
            keyMap.draw (still, toKey, middle, reach, 900); skyMap.draw (still, toSky, middle, reach, 420);
            raster (still, cam, jx, jy, ids, z1);
            const bool mirrors = scene->hasFloor && scene->gloss > 0.01f; if (mirrors) { const float tx = (radical (k, 5) - 0.5f) * 0.10f, tz = (radical (k, 7) - 0.5f) * 0.10f; reflected = still; for (auto& q : reflected.v) q.p = flipped (q.p, tx, tz); raster (reflected, cam, jx, jy, idsM, zM, true); if (k == 0) zStillM = zM; }
            const float turn = radical (k, 11);
            for (int y = 0; y < h; ++y)
            {
                if (stop != nullptr && stop->load (std::memory_order_relaxed)) return;
                for (int x = 0; x < w; ++x)
                {
                    const auto i = (size_t) (y * w + x); const float px = (float) x + 0.5f + jx, py = (float) y + 0.5f + jy; const float xi = std::fmod (hash (x, y, 3) + turn + 0.618034f * (float) k, 1.0f);
                    if (ids[i] != none)
                    {
                        At q = point (still, ids[i], px, py); const auto s = shade (q, *still.t[ids[i]].body, keyMap.lit (q.p + q.n * 0.012f), toKey, toSky, skyMap.lit (q.p + q.n * 0.03f), xi, 1);
                        rest[i] = rest[i] + s.rest; byKey[i] = byKey[i] + s.key; body[i] = body[i] + s.albedo; for (size_t j = 0; j < 3; ++j) glowOn[i][j] += s.lamp[j]; if (k == 0) stillPart[i] = (std::uint8_t) still.t[ids[i]].body->part;
                        continue;
                    }
                    const V3 d = ray (px, py); V3 r = backdrop (py), kk, al; std::array<float, 3> gl {};
                    if (scene->hasFloor && d.y < -0.002f)
                    {
                        const float t = (scene->floor - cam.eye.y) / d.y; const V3 p = cam.eye + d * t; const float far = std::hypot (p.x - view.target.x, p.z - view.target.z), here = std::exp (-far * far / (scene->pool * scene->pool));
                        At q; q.p = p; q.n = { 0, 1, 0 }; q.toEye = -d; q.rest = p; q.u = p.x; q.v = p.z; q.pu = { 1, 0, 0 }; q.pv = { 0, 0, 1 }; q.sloped = true; Body& g = groundBody; g.stuff = scene->ground; g.stuff.base = look.ground;
                        const auto s = shade (q, g, keyMap.lit (p + V3 { 0, 0.01f, 0 }), toKey, toSky, toSky.y > 0 ? skyMap.lit (p + V3 { 0, 0.02f, 0 }) : 1.0f, xi, 1);
                        const float edge = smooth (0.02f, 0.42f, here); V3 sr2 = s.rest; if (mirrors) { const float f = scene->gloss * (0.10f + 0.90f * std::pow (1.0f + d.y, 4.0f)); if (idsM[i] != none) { At m = point (reflected, idsM[i], px, py); m.p = flipped (m.p, 0, 0); m.n.y = -m.n.y; m.toEye = unit (V3 { m.toEye.x, m.toEye.y, m.toEye.z }); m.pu.y = -m.pu.y; m.pv.y = -m.pv.y; const V3 e { d.x, -d.y, d.z }; m.toEye = -e; const auto c = shade (m, *reflected.t[idsM[i]].body, 0.8f, toKey, toSky, 0.8f, xi, 1); sr2 = sr2 + (c.rest + c.key) * f; } }
                        r = mix (r, sr2 * (0.35f + 0.65f * here), edge); kk = s.key * (here * edge); al = s.albedo * edge; for (size_t j = 0; j < 3; ++j) gl[j] = s.lamp[j] * edge; onFloor[i] = 1;
                    }
                    rest[i] = rest[i] + r; byKey[i] = byKey[i] + kk; body[i] = body[i] + al; for (size_t j = 0; j < 3; ++j) glowOn[i][j] += gl[j];
                }
            }
            ++passes;
        }

        /** The picture as it is now: what moves in its place, and what the things' own lights throw. */
        void compose (bool fine = true)
        {
            if (passes == 0) return; auto& s = *scene; const float one = 1.0f / (float) passes;
            for (auto& b : s.bodies) if (b.moves && b.shown) place (b);
            collect (moving, [] (const Body& b) { return b.moves && b.shown && b.stuff.clear <= 0; });
            const bool shadows = ! moving.t.empty(); if (shadows) moveMap.draw (moving, studio.key, middle, reach, 448);
            V3 lampLight[3] {}; int lamps = 0; for (size_t j = 0; j < s.lamps.size() && j < 3; ++j) { lampLight[j] = s.lamps[j].colour * s.lamps[j].bright; lamps = (int) j + 1; }
            // ---- what stands still, with the shadows of what moves
            const Box sb = moveMap.box; const float edge_ = 14.0f, bx0 = (float) sb.x0 - edge_, by0 = (float) sb.y0 - edge_, bx1 = (float) sb.x1 + edge_, by1 = (float) sb.y1 + edge_;
            if (shadows && ! knowsWhere)
            {
                knowsWhere = true; where.assign (frame.size(), { -1.0e6f, 0, 0 });
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
                {
                    const auto i = (size_t) (y * w + x); const float iw = z4[i * 4 + 1], px = (float) x + 0.5f, py = (float) y + 0.5f; if (iw > 0) where[i] = moveMap.on (cam.eye + (cam.forward + cam.right * ((px - cam.midX) / cam.scale) + cam.upward * ((cam.midY - py) / cam.scale)) * (1.0f / iw));
                    else if (onFloor[i]) { const V3 d = ray (px, py); if (d.y < 0) where[i] = moveMap.on (cam.eye + d * ((s.floor - cam.eye.y) / d.y)); }
                }
            }
            // (sixteen turns of the same ten looks, one for each place in a square of four by four, and then each such square's mean: soft, and without grain)
            veil.assign (frame.size(), 2.0f); Box vb { w, h, 0, 0 };
            if (shadows) for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            {
                const auto i = (size_t) (y * w + x); if (byKey[i].y <= 0.0f) continue; const V3& q = where[i]; if (q.x <= bx0 || q.x >= bx1 || q.y <= by0 || q.y >= by1) continue;
                static constexpr float turns[16] { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; veil[i] = moveMap.softAt (q, (turns[(size_t) ((y & 3) * 4 + (x & 3))] + 0.5f) / 16.0f); vb = { std::min (vb.x0, x), std::min (vb.y0, y), std::max (vb.x1, x + 1), std::max (vb.y1, y + 1) };
            }
            const float near_ = 5.0f; auto soft = [&] (int x, int y, size_t i)
            {
                const float mid = veil[i]; const V3& q = where[i]; float sum = 0, n = 0; for (int b = std::max (vb.y0, y - 2); b < std::min (vb.y1, y + 2); ++b) for (int a = std::max (vb.x0, x - 2); a < std::min (vb.x1, x + 2); ++a) { const auto j = (size_t) (b * w + a); const float o = veil[j]; if (o > 1.5f) continue; const V3& r = where[j]; if (std::abs (r.x - q.x) + std::abs (r.y - q.y) > near_ || std::abs (r.z - q.z) > 0.12f) continue; sum += o; ++n; } return n > 0 ? sum / n : mid;
            };
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            {
                const auto i = (size_t) (y * w + x); float lit = 1.0f; const V3 k = byKey[i]; if (veil[i] <= 1.0f) lit = soft (x, y, i);
                V3 c = (rest[i] + k * lit) * one; for (int j = 0; j < lamps; ++j) c = c + body[i] * lampLight[j] * (glowOn[i][(size_t) j] * one * one); frame[i] = c; parts[i] = stillPart[i];
            }
            if (scene->hasFloor && scene->gloss > 0.01f && shadows) mirrorMoving();
            over (moving, fine);
            // (light in the air first, beam by beam, so that it is seen in the glass it goes through)
            for (auto& b : s.bodies) if (b.moves && b.shown && b.stuff.clear > 1.5f) { collect (glass, [&b] (const Body& o) { return &o == &b; }); if (! glass.t.empty()) seenThrough (glass, false, fine); }
            stillPanes(); collect (glass, [] (const Body& b) { return b.shown && b.moves && b.stuff.clear > 0 && b.stuff.clear <= 1.5f; }); if (! glass.t.empty()) seenThrough (glass, false, fine);
            const auto& f = Film::get(); for (size_t i = 0; i < frame.size(); ++i) out[i] = f.pack (frame[i]);
        }
        Camera::Spot spot (V3 p) const noexcept { return cam.toScreen (p); }
        const Camera& camera() const noexcept { return cam; }

    private:
        static constexpr std::uint32_t none = 0xffffffffu;
        struct Face { std::uint32_t a, b, c; const Body* body; };
        struct Many { std::vector<Vtx> v; std::vector<V3> r; std::vector<Face> t; std::vector<Camera::Spot> s; std::vector<std::uint8_t> away; void clear() { v.clear(); r.clear(); t.clear(); } };
        struct At { V3 p, n, rest, pu, pv, toEye; float u = 0, v = 0, turn = 0, step = 0; bool sloped = false; };      // turn: how far its surface turns from one point of the picture to the next; step: how far u goes
        struct Shaded { V3 rest, key, albedo; std::array<float, 3> lamp {}; };

        /** What a lamp sees. */
        struct Map
        {
            int size = 0; V3 right, up, along, middle; float half = 1; std::vector<float> far; Box box;
            void draw (const Many& m, V3 to, V3 mid, float r, int cells)
            {
                size = cells; along = -to; right = unit (cross (along, std::abs (to.y) < 0.98f ? V3 { 0, 1, 0 } : V3 { 1, 0, 0 })); up = cross (right, along); middle = mid; half = r; far.assign ((size_t) (size * size), 1.0e9f); box = { size, size, 0, 0 };
                at.resize (m.v.size()); for (size_t i = 0; i < at.size(); ++i) at[i] = on (m.v[i].p);
                for (auto& t : m.t)
                {
                    if (! t.body->casts) continue; const V3 &a = at[t.a], &b = at[t.b], &c = at[t.c]; const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); if (std::abs (area) < 1.0e-7f) continue; const float inv = 1.0f / area;
                    const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }) - 0.5f)), x1 = std::min (size - 1, (int) std::ceil (std::max ({ a.x, b.x, c.x }) - 0.5f)), y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }) - 0.5f)), y1 = std::min (size - 1, (int) std::ceil (std::max ({ a.y, b.y, c.y }) - 0.5f));
                    if (x0 > x1 || y0 > y1) continue; box = { std::min (box.x0, x0), std::min (box.y0, y0), std::max (box.x1, x1 + 1), std::max (box.y1, y1 + 1) };
                    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x)
                    {
                        const float px = (float) x + 0.5f, py = (float) y + 0.5f, l0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv, l1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv, l2 = 1.0f - l0 - l1; if (l0 < -0.001f || l1 < -0.001f || l2 < -0.001f) continue;
                        auto& f = far[(size_t) (y * size + x)]; f = std::min (f, l0 * a.z + l1 * b.z + l2 * c.z);
                    }
                }
            }
            V3 on (V3 p) const noexcept { p = p - middle; return { (dot (p, right) / half * 0.5f + 0.5f) * (float) size, (dot (p, up) / half * 0.5f + 0.5f) * (float) size, dot (p, along) }; }
            float lit (V3 p) const noexcept
            {
                const V3 q = on (p); const float fx = q.x - 0.5f, fy = q.y - 0.5f; const int x = (int) std::floor (fx), y = (int) std::floor (fy); if (x < 0 || y < 0 || x >= size - 1 || y >= size - 1) return 1.0f; const float a = fx - (float) x, b = fy - (float) y, bias = 2.2f * half / (float) size; const auto* f = &far[(size_t) (y * size + x)];
                auto ok = [&] (float v) { return v > q.z - bias ? 1.0f : 0.0f; }; return mix (mix (ok (f[0]), ok (f[1]), a), mix (ok (f[size]), ok (f[size + 1]), a), b);
            }
            /** The same, softer the farther off what hides it is. */
            float soft (V3 p, float turn) const noexcept { return softAt (on (p), turn); }
            float softAt (V3 q, float turn) const noexcept
            {
                static constexpr float ox[10] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f, 0.45f, -0.70f }, oy[10] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f, 0.80f, -0.60f }; const float ct = std::cos (turn * 6.283f), st = std::sin (turn * 6.283f), cell = 2 * half / (float) size, bias = 2.5f * cell; auto get = [&] (float x, float y) { const int i = (int) x, j = (int) y; return i < 0 || j < 0 || i >= size || j >= size ? 1.0e9f : far[(size_t) (j * size + i)]; };
                float gap = 0; int hid = 0; for (int k = 0; k < 5; ++k) { const float f = get (q.x + (ox[k] * ct - oy[k] * st) * 9, q.y + (ox[k] * st + oy[k] * ct) * 9); if (f < q.z - bias) { gap += q.z - f; ++hid; } } if (hid == 0) return 1.0f;
                const float spread = std::min (14.0f, 0.9f + 0.17f * gap / (float) hid / cell); int lit_ = 0; for (int k = 0; k < 10; ++k) lit_ += get (q.x + (ox[k] * ct - oy[k] * st) * spread, q.y + (ox[k] * st + oy[k] * ct) * spread) > q.z - bias; return (float) lit_ / 10.0f;
            }
        private:
            std::vector<V3> at;
        };

        Scene* scene = nullptr; Look look; View view; Camera cam; Studio studio; Room room; int passes = 0; bool knowsWhere = false; std::vector<V3> where; std::vector<float> zStillM; V3 middle; float reach = 1; Body groundBody;
        Many still, moving, glass, reflected; Map keyMap, skyMap, moveMap;
        std::vector<V3> rest, byKey, body, frame, behind; std::vector<std::array<float, 3>> glowOn; std::vector<float> z4, z1, zM, zD; std::vector<std::uint32_t> ids, idsM, idsD; std::vector<std::uint8_t> stillPart, onFloor, used; std::vector<std::uint32_t> idsFar, idsNear; std::vector<float> zFar, zNear;

        static void place (Body& b) { b.now.resize (b.shape.v.size()); for (size_t i = 0; i < b.now.size(); ++i) { const auto& q = b.shape.v[i]; b.now[i] = { b.x.point (q.p), b.x.dir (q.n), q.u, q.v }; } }
        template <typename Which> void collect (Many& m, Which&& which)
        {
            m.clear(); for (auto& b : scene->bodies) if (which (b)) { const auto base = (std::uint32_t) m.v.size(); m.v.insert (m.v.end(), b.now.begin(), b.now.end()); for (auto& q : b.shape.v) m.r.push_back (q.p); for (auto& t : b.shape.t) m.t.push_back ({ base + t.a, base + t.b, base + t.c, &b }); }
        }
        V3 flipped (V3 p, float tx, float tz) const noexcept { const float up = p.y - scene->floor; return { p.x + tx * up, scene->floor - up, p.z + tz * up }; }
        V3 ray (float px, float py) const noexcept { return unit (cam.forward * cam.scale + cam.right * (px - cam.midX) + cam.upward * (cam.midY - py)); }
        V3 backdrop (float py) const noexcept { const float t = clamp01 (py / (float) h); return look.back * (1.0f + (look.light ? 0.05f : 0.55f) * std::exp (-(t - 0.45f) * (t - 0.45f) * 14.0f)); }

        void project (Many& m, float jx, float jy) const { m.s.resize (m.v.size()); m.away.resize (m.v.size()); for (size_t i = 0; i < m.v.size(); ++i) { auto q = cam.toScreen (m.v[i].p); q.x -= jx; q.y -= jy; m.s[i] = q; m.away[i] = dot (m.v[i].n, cam.eye - m.v[i].p) < 0; } }
        template <typename Fn> void each (const Many& m, int n, const float* ox, const float* oy, bool backs, Fn&& fn) const
        {
            for (std::uint32_t k = 0; k < (std::uint32_t) m.t.size(); ++k)
            {
                const auto& t = m.t[k]; const auto &a = m.s[t.a], &b = m.s[t.b], &c = m.s[t.c]; if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) continue; if (! backs && ! t.body->thin && m.away[t.a] && m.away[t.b] && m.away[t.c]) continue; const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); if (std::abs (area) < 1.0e-7f) continue;
                const float inv = 1.0f / area; const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (w - 1, (int) std::floor (std::max ({ a.x, b.x, c.x }))), y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (h - 1, (int) std::floor (std::max ({ a.y, b.y, c.y })));
                const float ex0 = (c.x - b.x) * inv, ey0 = (c.y - b.y) * inv, ex1 = (a.x - c.x) * inv, ey1 = (a.y - c.y) * inv;
                for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) for (int q = 0; q < n; ++q)
                {
                    const float px = (float) x + ox[q], py = (float) y + oy[q], l0 = ex0 * (py - b.y) - ey0 * (px - b.x), l1 = ex1 * (py - c.y) - ey1 * (px - c.x), l2 = 1.0f - l0 - l1; if (l0 < 0 || l1 < 0 || l2 < 0) continue; fn (k, x, y, q, l0 * a.iw + l1 * b.iw + l2 * c.iw);
                }
            }
        }
        void raster (Many& m, const Camera&, float jx, float jy, std::vector<std::uint32_t>& id, std::vector<float>& z, bool flipped_ = false)
        {
            project (m, jx, jy); id.assign ((size_t) (w * h), none); z.assign ((size_t) (w * h), 0.0f); const float o[1] { 0.5f };
            each (m, 1, o, o, flipped_, [&] (std::uint32_t k, int x, int y, int, float iw) { const auto i = (size_t) (y * w + x); if (iw > z[i]) { z[i] = iw; id[i] = k; } });
        }
        static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
        void depths (Many& m, std::vector<float>& z) { project (m, 0, 0); each (m, 4, sx, sy, false, [&] (std::uint32_t, int x, int y, int q, float iw) { auto& f = z[(size_t) (y * w + x) * 4 + (size_t) q]; f = std::max (f, iw); }); }

        At point (const Many& m, std::uint32_t id, float px, float py) const noexcept
        {
            const auto& t = m.t[id]; auto a = m.s[t.a], b = m.s[t.b], c = m.s[t.c]; const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)); (void) px; (void) py; const float qx = std::floor (px) + 0.5f, qy = std::floor (py) + 0.5f;
            float l0 = clamp01 (((c.x - b.x) * (qy - b.y) - (c.y - b.y) * (qx - b.x)) * inv), l1 = std::min (1.0f - l0, clamp01 (((a.x - c.x) * (qy - c.y) - (a.y - c.y) * (qx - c.x)) * inv)), l2 = 1.0f - l0 - l1; l0 *= a.iw; l1 *= b.iw; l2 *= c.iw; const float r = 1.0f / std::max (1.0e-9f, l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
            const auto &va = m.v[t.a], &vb = m.v[t.b], &vc = m.v[t.c]; At q; q.p = va.p * l0 + vb.p * l1 + vc.p * l2; q.n = unit (va.n * l0 + vb.n * l1 + vc.n * l2); q.rest = m.r[t.a] * l0 + m.r[t.b] * l1 + m.r[t.c] * l2; q.u = va.u * l0 + vb.u * l1 + vc.u * l2; q.v = va.v * l0 + vb.v * l1 + vc.v * l2; q.toEye = unit (cam.eye - q.p); if (dot (q.n, q.toEye) < 0 && t.body->stuff.clear <= 0) { const V3 f = cross (vb.p - va.p, vc.p - va.p); if (dot (unit (f), q.toEye) * dot (f, q.n) < 0) q.n = -q.n; }
            const float du1 = vb.u - va.u, dv1 = vb.v - va.v, du2 = vc.u - va.u, dv2 = vc.v - va.v, det = du1 * dv2 - du2 * dv1; if (std::abs (det) > 1.0e-12f) { const V3 e1 = vb.p - va.p, e2 = vc.p - va.p; const float k = 1.0f / det; q.pu = (e1 * dv2 - e2 * dv1) * k; q.pv = (e2 * du1 - e1 * du2) * k; q.sloped = true; }
            // (what is drawn once, and not over forty passes, has to know this: on a thread of mercury three points wide a sharp gleam would break up into dashes)
            if (t.body->moves || t.body->stuff.clear > 0) { const float ax = -(c.y - b.y) * inv, ay = (c.x - b.x) * inv, bx = -(a.y - c.y) * inv, by = (a.x - c.x) * inv; const V3 along = va.n * ax + vb.n * bx - vc.n * (ax + bx), down = va.n * ay + vb.n * by - vc.n * (ay + by); q.turn = std::min (1.0f, std::sqrt (dot (along, along) + dot (down, down))); q.step = std::hypot (va.u * ax + vb.u * bx - vc.u * (ax + bx), va.u * ay + vb.u * by - vc.u * (ay + by)); }
            return q;
        }

        /** What its making left on a surface. */
        static void finish (const Stuff& s, At& q, V3& base, float& rough, V3& across, float& spread) noexcept
        {
            const auto& dust = Dust::get();
            auto bump = [&] (V3 p, float size, float deep) { const float e = 0.35f * size, k = 1.0f / size; auto f = [&] (V3 o) { return dust.at ((p + o) * k); }; const float c = f ({}); const V3 g { f ({ e, 0, 0 }) - c, f ({ 0, e, 0 }) - c, f ({ 0, 0, e }) - c }; q.n = unit (q.n - (g - q.n * dot (g, q.n)) * deep); };
            switch (s.grain)
            {
                case Grain::turned: case Grain::brushed:
                {
                    across = q.sloped ? unit (q.pv) : V3 { 0, 1, 0 }; spread = 0.10f + 0.10f * s.depth; const float l = dust.line (q.v * s.count, 3 + q.u * 5.0f) - 0.5f, l2 = dust.line (q.v * s.count * 4.3f, 40 + q.u * 9.0f) - 0.5f; q.n = unit (q.n + across * ((l * 0.10f + l2 * 0.10f) * s.depth)); base = base * (1.0f + 0.10f * s.depth * (l + l2)); rough = clamp01 (rough + 0.10f * l2 * s.depth); break;
                }
                case Grain::cast: bump (q.rest, 0.024f, 0.30f * s.depth); if (s.depth > 0.2f) bump (q.rest, 0.009f, 0.22f * s.depth); base = base * (0.93f + 0.14f * dust.at (q.rest * 9.0f)); break;
                case Grain::stone: { bump (q.rest, 0.06f, 0.5f * s.depth); const float a = dust.at (q.rest * 3.1f), b = dust.at (q.rest * 26.0f), c = dust.at (q.rest * 90.0f); base = base * (0.80f + 0.24f * a + 0.16f * b) * (c > 0.80f ? 0.72f : 1.0f); break; }
                case Grain::wood: { const V3 p = q.rest; const float warp = dust.at ({ p.x * 0.8f, p.y * 1.7f, p.z * 1.7f }) * 1.6f, ring = std::fmod (std::abs ((p.z * 0.9f + p.y * 0.55f) * s.count + warp * 2.2f + 40.0f), 1.0f), line = smooth (0.45f, 0.95f, ring) * smooth (1.0f, 0.95f, ring), pore = dust.at ({ p.x * 4.0f, p.y * 70.0f, p.z * 70.0f }); base = mix (base, s.second, 0.70f * line + 0.18f * smooth (0.62f, 0.9f, pore)); rough = clamp01 (rough + 0.12f * pore); break; }
                case Grain::scale:
                {
                    const float x = q.u * s.count, near_ = std::round (x), d = std::abs (x - near_); const int k = (int) near_; const float tall = k % 10 == 0 ? 0.92f : (k % 5 == 0 ? 0.66f : 0.42f); if (d < 0.095f && q.v > 0.04f && q.v < tall && q.u > 0.002f && q.u < 0.998f) { base = s.second; rough = 0.6f; } break;
                }
                case Grain::leather: { const auto c = q.rest * 30.0f; bump (c * (1.0f / 30.0f), 0.045f, 0.9f * s.depth); base = base * (0.85f + 0.3f * dust.at (q.rest * 40.0f)); break; }
                case Grain::wound: { across = q.sloped ? unit (q.pv) : V3 { 0, 1, 0 }; const float t = q.v * s.count, f = t - std::floor (t) - 0.5f; q.n = unit (q.n + across * (f * 1.9f * s.depth)); base = base * (0.35f + 0.65f * smooth (0.5f, 0.30f, std::abs (f))); break; }
                case Grain::rings: case Grain::printed: case Grain::none: break;                          // (the rings are drawn with the glass they are engraved in)
            }
        }

        Shaded shade (At& q, const Body& b, float keyLit, V3 toKey, V3 toSky, float skyLit, float xi, int taps) const noexcept
        {
            Shaded r; auto s = b.stuff; if (b.moves && (s.grain == Grain::turned || s.grain == Grain::brushed)) { s.depth *= 0.35f; s.count *= 0.5f; } V3 base = s.base, across; float rough = s.rough, spread = 0; const V3 n0 = q.n; finish (s, q, base, rough, across, spread); if (q.turn > 0.02f) rough = std::min (1.0f, std::sqrt (rough * rough + q.turn * q.turn)); const V3 n = q.n;
            const float nl = std::max (0.0f, dot (n, toKey)), nv = std::max (std::max (0.02f, 0.5f * q.turn), dot (n, q.toEye)); const V3 dull = base * (1.0f - s.metal);
            r.albedo = dull + base * (0.35f * s.metal); r.key = dull * studio.keyColour * (nl * keyLit); const float ns = std::max (0.0f, dot (n, toSky)); r.rest = dull * studio.sky (toSky) * (4.0f * ns * skyLit) + b.glow;
            // what it mirrors
            const float open = 0.38f + 0.62f * skyLit, f5 = std::pow (1.0f - nv, 5.0f); V3 f0 = mix (V3 { 0.04f, 0.04f, 0.04f }, base, s.metal); const float g = std::max (1.0f - rough, 0.15f); const V3 f = f0 + (V3 { std::max (g, f0.x), std::max (g, f0.y), std::max (g, f0.z) } - f0) * (f5 * (s.metal > 0.5f ? 0.8f : 0.6f));
            const float shade_ = nl > 0 ? mix (1.0f, keyLit, 0.75f) : 1.0f;
            for (int k = 0; k < taps; ++k)
            {
                const float e = taps == 1 ? xi : ((float) k + xi) / (float) taps; const V3 m = spread > 0 ? unit (n + across * ((e - 0.5f) * 2.4f * spread)) : n; const float c = dot (m, q.toEye); const V3 d = m * (2 * c) - q.toEye; float lamp = 0; const V3 c1 = room.at (d, rough, lamp); const float one = 1.0f / (float) taps; r.rest = r.rest + f * c1 * (open * one); r.key = r.key + f * studio.keyColour * (lamp * 0.58f * shade_ * one);
            }
            if (s.coat > 0) { const float c = std::max (0.02f, dot (n0, q.toEye)); const V3 m = unit (n0 * 0.8f + n * 0.2f), d = m * (2 * dot (m, q.toEye)) - q.toEye; float lamp = 0; const V3 c1 = room.at (d, 0.06f, lamp); const float k = s.coat * (0.045f + 0.75f * std::pow (1.0f - c, 5.0f)); r.rest = r.rest + c1 * (k * open); r.key = r.key + studio.keyColour * (lamp * 0.58f * k * shade_); }
            for (size_t j = 0; j < scene->lamps.size() && j < 3; ++j) { const V3 to = scene->lamps[j].at - q.p; const float d = length (to), k = d / std::max (0.01f, scene->lamps[j].reach); r.lamp[j] = (0.12f + 0.88f * std::max (0.0f, dot (n, to * (1.0f / std::max (0.001f, d))))) / (1.0f + 6.0f * k * k); }
            return r;
        }
        V3 shadeMoving (const Many& m, std::uint32_t id, float px, float py, float keyLit, float sky) const noexcept
        {
            At q = point (m, id, px, py); const Body& b = *m.t[id].body; const float xi = 0.5f; const V3 up = unit (V3 { q.n.x * 0.6f, 0.8f + 0.2f * q.n.y, q.n.z * 0.6f });
            if (keyLit < 0) keyLit = dot (q.n, studio.key) <= 0 ? 1.0f : std::min (keyMap.lit (q.p + q.n * 0.03f), moveMap.lit (q.p + q.n * 0.05f));
            const float low = scene->hasFloor ? 0.55f + 0.45f * smooth (0.0f, 0.5f, q.p.y - scene->floor) : 1.0f; auto s = shade (q, b, keyLit, studio.key, up, 0.42f * low * sky, xi, b.stuff.rough < 0.12f || b.stuff.metal < 0.5f ? 1 : 3); V3 c = s.rest + s.key; for (size_t j = 0; j < scene->lamps.size() && j < 3; ++j) c = c + s.albedo * scene->lamps[j].colour * (scene->lamps[j].bright * s.lamp[j]); return c;
        }
        Box screenBox (const Many& m) const noexcept { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (auto& s : m.s) { x0 = std::min (x0, s.x); x1 = std::max (x1, s.x); y0 = std::min (y0, s.y); y1 = std::max (y1, s.y); } return { std::max (0, (int) x0 - 1), std::max (0, (int) y0 - 1), std::min (w, (int) x1 + 2), std::min (h, (int) y1 + 2) }; }

        /** Moving parts, laid over what stands still. The picture is taken in squares: only those that something moves in are looked at. */
        void over (Many& m, bool fine)
        {
            if (m.t.empty()) return; project (m, 0, 0); static constexpr int side = 16; const int tw = (w + side - 1) / side, th = (h + side - 1) / side; used.assign ((size_t) (tw * th), 0); if (idsD.size() != (size_t) (w * h * 4)) { idsD.assign ((size_t) (w * h * 4), none); zD.assign (idsD.size(), 0.0f); }
            for (auto& f : m.t)
            {
                const auto &a = m.s[f.a], &b = m.s[f.b], &c = m.s[f.c]; if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) continue; const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))) / side, x1 = std::min (w - 1, (int) std::floor (std::max ({ a.x, b.x, c.x }))) / side, y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))) / side, y1 = std::min (h - 1, (int) std::floor (std::max ({ a.y, b.y, c.y }))) / side;
                for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) if (auto& u = used[(size_t) (y * tw + x)]; ! u) { u = 1; for (int r = y * side; r < std::min (h, y * side + side); ++r) { const auto from = (size_t) (r * w + x * side) * 4, n = (size_t) (std::min (w, x * side + side) - x * side) * 4; std::fill_n (&idsD[from], n, none); std::fill_n (&zD[from], n, 0.0f); } }
            }
            // (first those that face the eye most: the ones behind them are then left out sooner)
            each (m, 4, sx, sy, false, [&] (std::uint32_t k, int x, int y, int q, float iw) { const auto i = (size_t) (y * w + x) * 4 + (size_t) q; if (iw > zD[i] && iw > z4[i]) { zD[i] = iw; idsD[i] = k; } });
            auto one = [&] (int x, int y)
            {
                const auto* id = &idsD[(size_t) (y * w + x) * 4]; if (id[0] == none && id[1] == none && id[2] == none && id[3] == none) return; V3 c; int n = 0; unsigned did = 0; std::uint32_t top = none;
                for (int k = 0; k < 4; ++k) if (id[k] != none && ! (did & (1u << k))) { int same = 0; for (int q = k; q < 4; ++q) if (id[q] != none && (id[q] == id[k] || (m.t[id[q]].body == m.t[id[k]].body && dot (m.v[m.t[id[q]].a].n, m.v[m.t[id[k]].a].n) > 0.90f))) { ++same; did |= 1u << q; } V3 s = shadeMoving (m, id[k], (float) x + 0.5f, (float) y + 0.5f, -1, 1); s = { std::min (s.x, 7.0f), std::min (s.y, 7.0f), std::min (s.z, 7.0f) }; c = c + s * (float) same; n += same; top = id[k]; }
                auto& f = frame[(size_t) (y * w + x)]; f = c * 0.25f + f * (1.0f - (float) n * 0.25f); if (n >= 2) parts[(size_t) (y * w + x)] = (std::uint8_t) m.t[top].body->part;
            };
            for (int ty = 0; ty < th; ++ty) for (int tx = 0; tx < tw; ++tx) if (used[(size_t) (ty * tw + tx)]) for (int y = ty * side; y < std::min (h, ty * side + side); y += 2) for (int x = tx * side; x < std::min (w, tx * side + side); x += 2)
            {
                // while it moves, a square of four points that lies within one surface is coloured once
                if (! fine && x + 1 < w && y + 1 < h)
                {
                    const auto *a = &idsD[(size_t) (y * w + x) * 4], *b = a + 4, *c = a + (size_t) w * 4, *d = c + 4; const auto id = a[0]; if (id != none)
                    {
                        const Body* body_ = m.t[id].body; const V3 n0 = m.v[m.t[id].a].n; auto alike = [&] (std::uint32_t q) { return q == id || (q != none && m.t[q].body == body_ && dot (m.v[m.t[q].a].n, n0) > 0.955f); };
                        if (alike (a[3]) && alike (b[1]) && alike (b[2]) && alike (c[0]) && alike (c[3]) && alike (d[1]) && alike (d[3]) && a[1] != none && a[2] != none && b[0] != none && b[3] != none && c[1] != none && c[2] != none && d[0] != none && d[2] != none)
                        {
                            V3 s = shadeMoving (m, d[2] != none && alike (d[2]) ? d[2] : id, (float) x + 1.0f, (float) y + 1.0f, -1, 1); s = { std::min (s.x, 7.0f), std::min (s.y, 7.0f), std::min (s.z, 7.0f) };
                            for (int q = 0; q < 4; ++q) { const auto i = (size_t) ((y + (q >> 1)) * w + x + (q & 1)); frame[i] = s; parts[i] = (std::uint8_t) body_->part; } continue;
                        }
                    }
                }
                for (int q = 0; q < 4; ++q) if (x + (q & 1) < w && y + (q >> 1) < h) one (x + (q & 1), y + (q >> 1));
            }
        }
        void mirrorMoving()
        {
            float low = 1.0e9f; for (auto& q : moving.v) low = std::min (low, q.p.y); if (low > scene->floor + 1.2f) return;
            reflected = moving; for (auto& q : reflected.v) q.p = flipped (q.p, 0, 0); raster (reflected, cam, 0, 0, idsM, zM, true);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            {
                const auto i = (size_t) (y * w + x); if (idsM[i] == none || ! onFloor[i] || z4[i * 4] > 0 || (! zStillM.empty() && zM[i] < zStillM[i])) continue; const V3 d = ray ((float) x + 0.5f, (float) y + 0.5f); if (d.y >= 0) continue; At m = point (reflected, idsM[i], (float) x + 0.5f, (float) y + 0.5f); m.n.y = -m.n.y; m.pu.y = -m.pu.y; m.pv.y = -m.pv.y; m.p = flipped (m.p, 0, 0); m.toEye = -V3 { d.x, -d.y, d.z };
                const float up = std::exp (-1.4f * (m.p.y - scene->floor)); if (up < 0.05f) continue; const auto c = shade (m, *reflected.t[idsM[i]].body, 0.8f, studio.key, V3 { 0, 1, 0 }, 0.4f, 0.5f, 1); frame[i] = frame[i] + (c.rest + c.key) * (up * scene->gloss * (0.10f + 0.90f * std::pow (1.0f + d.y, 4.0f)));
            }
        }
        /** Glass: what lies behind it, bent and tinted, and what it mirrors. Its far side first, then its near one. */
        void seenThrough (Many& glass, bool keep, bool fine = true)
        {
            project (glass, 0, 0); const Box b = screenBox (glass); if (b.empty()) return; const int bw = b.x1 - b.x0, bh = b.y1 - b.y0;
            // (the furthest of it and the nearest, in one go: where they are the same piece it is a single sheet, and is seen through once)
            idsFar.assign ((size_t) (bw * bh * 4), none); zFar.assign (idsFar.size(), 1.0e9f); idsNear.assign (idsFar.size(), none); zNear.assign (idsFar.size(), 0.0f);
            each (glass, 4, sx, sy, true, [&] (std::uint32_t k, int x, int y, int q, float iw) { if (iw <= z4[(size_t) (y * w + x) * 4 + (size_t) q]) return; const auto i = (size_t) (((y - b.y0) * bw + x - b.x0) * 4 + q); if (iw < zFar[i]) { zFar[i] = iw; idsFar[i] = k; } if (iw > zNear[i]) { zNear[i] = iw; idsNear[i] = k; } });
            for (int side = 0; side < 2; ++side)
            {
                const auto& idsG = side == 0 ? idsFar : idsNear;
                behind.resize (frame.size()); for (int y = b.y0; y < b.y1; ++y) std::copy_n (&frame[(size_t) (y * w + b.x0)], bw, &behind[(size_t) (y * w + b.x0)]);
                sheen.assign ((size_t) (bw / 2 + 1), {});
                for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x)
                {
                    if (x == b.x0 && ((y - b.y0) & 1) == 0) for (auto& k : sheen) k.of = nullptr;
                    const auto* id = &idsG[(size_t) (((y - b.y0) * bw + x - b.x0) * 4)]; std::uint32_t use = none; int n = 0; for (int k = 0; k < 4; ++k) if (id[k] != none) { ++n; use = id[k]; } if (n == 0) continue;
                    if (side == 0 && glass.t[use].body->thin && glass.t[use].body->moves) { const auto* other = &idsNear[(size_t) (((y - b.y0) * bw + x - b.x0) * 4)]; if (other[0] == id[0] && other[1] == id[1] && other[2] == id[2] && other[3] == id[3]) continue; }
                    At q = point (glass, use, (float) x + 0.5f, (float) y + 0.5f); const Body& g = *glass.t[use].body; const auto& s = g.stuff; const bool away = dot (q.n, q.toEye) < 0; const V3 nn = away ? -q.n : q.n; const float nv = std::max (0.02f, dot (nn, q.toEye)), edge = 1.0f - nv;
                    if (s.clear > 1.5f)
                    {
                        // (on a pale ground more light would not be seen: there it is a tint, as of smoke with the light in it)
                        if (side == 0) continue; const V3 c = g.glow * (std::pow (nv, s.rough) * (1.0f - s.depth * clamp01 (q.v))); const float most = std::max (1.0e-5f, std::max (c.x, std::max (c.y, c.z))), veil_ = studio.light ? 1.0f - std::exp (-3.0f * most) : 0.0f; const V3 lets { 1 - veil_, 1 - veil_, 1 - veil_ }, adds = studio.light ? c * (0.82f * veil_ / most) : c; const auto at_ = (std::uint32_t) (y * w + x);
                        if (keep) panes[1].push_back ({ at_, at_, lets, adds, 0.25f * (float) n, 0 }); else { auto& t = frame[at_]; t = mix (t, t * lets + adds, 0.25f * (float) n); } continue;
                    }
                    const float bend = (side == 1 ? (g.thin ? 0.010f : 0.055f) : 0.0f) * (float) h * edge * edge; const int bx = std::min (b.x1 - 1, std::max (b.x0, (int) ((float) x + 0.5f - dot (nn, cam.right) * bend))), by = std::min (b.y1 - 1, std::max (b.y0, (int) ((float) y + 0.5f + dot (nn, cam.upward) * bend)));
                    V3 base = s.base, across; float rough = s.rough, spread = 0, ring_ = 0;
                    if (s.grain == Grain::rings && side == 1 && std::abs (q.u - std::round (q.u)) < 0.12f)
                    {
                        // (a fine line is never thinner than a pixel, or it would fall to pieces where the sheet lies flat to the eye)
                        const float near_ = std::round (q.u); const int k = (int) near_; if (k > 0) { const float step = std::max (1.0e-5f, q.step), half = std::min (3.0f, std::max ((k % 4 == 0 ? 0.0170f : 0.0075f) * s.count / step, k % 4 == 0 ? 0.85f : 0.55f));          // (and where u stands almost still it is no wider than elsewhere)
                            ring_ = clamp01 (half + 0.5f - std::abs (q.u - near_) / step) * (k % 4 == 0 ? 1.0f : 0.85f); }
                    }
                    if (s.grain == Grain::scale) { V3 b0 = base; finish (s, q, base, rough, across, spread); if (base.x != b0.x && side == 1) { auto& f = frame[(size_t) (y * w + x)]; if (keep) panes[(size_t) side].push_back ({ (std::uint32_t) (y * w + x), (std::uint32_t) (y * w + x), {}, base, 0.25f * (float) n, 0 }); else f = mix (f, base, 0.25f * (float) n); continue; } }
                    // (a sheet that moves is reckoned for four points at once: what it mirrors changes slowly over it. What is engraved in it, and what lies behind, are seen for each)
                    auto& kept = sheen[(size_t) ((x - b.x0) / 2)]; const bool shares = g.thin && ! fine && ! keep; V3 lets, adds; float f5 = 0;
                    if (shares && kept.of == &g) { lets = kept.lets; adds = kept.adds; f5 = kept.f5; }
                    else
                    {
                        rough = std::min (1.0f, std::sqrt (rough * rough + q.turn * q.turn)); const float f1 = 1.0f - std::min (1.0f, std::sqrt (nv * nv + 0.25f * q.turn * q.turn)); f5 = f1 * f1 * f1 * f1 * f1; const float f = (0.04f + 0.80f * f5) * (side == 0 ? 0.55f : 1.0f); const V3 d = nn * (2 * nv) - q.toEye; float lamp = 0; const V3 m = room.at (d, rough, lamp); const float thick = 1.0f + 1.6f * edge * edge * edge; const V3 tint = edge < 0.12f ? s.base : V3 { std::pow (s.base.x, thick), std::pow (s.base.y, thick), std::pow (s.base.z, thick) };
                        lets = tint * (s.clear * (1.0f - f)); adds = m * f + studio.keyColour * (lamp * 0.58f * f) + g.glow + s.base * ((1.0f - s.clear) * 0.25f); if (shares) kept = { &g, lets, adds, f5 };
                    }
                    if (ring_ > 0) { lets = lets * (1.0f - ring_); adds = adds * (1.0f - ring_) + s.second * ring_; } if (keep) { panes[(size_t) side].push_back ({ (std::uint32_t) (y * w + x), (std::uint32_t) (by * w + bx), lets, adds, 0.25f * (float) n, (std::uint8_t) (side == 1 && n >= 2 ? g.part : 0) }); continue; } V3 c = behind[(size_t) (by * w + bx)] * lets + adds; for (size_t j = 0; j < scene->lamps.size() && j < 3; ++j) { const V3 to = scene->lamps[j].at - q.p; const float k = length (to) / std::max (0.01f, scene->lamps[j].reach); c = c + scene->lamps[j].colour * (scene->lamps[j].bright * (0.02f + 0.10f * f5) / (1 + 6 * k * k)); }
                    c = { std::min (c.x, 7.0f), std::min (c.y, 7.0f), std::min (c.z, 7.0f) }; auto& t = frame[(size_t) (y * w + x)]; t = mix (t, c, 0.25f * (float) n); if (side == 1 && n >= 2 && g.part != 0) parts[(size_t) (y * w + x)] = (std::uint8_t) g.part;
                }
            }
        }
        struct Sheen { const Body* of = nullptr; V3 lets, adds; float f5 = 0; }; std::vector<Sheen> sheen;
        struct Pane { std::uint32_t at, from; V3 lets, adds; float cover; std::uint8_t part; };
        std::array<std::vector<Pane>, 2> panes; std::vector<V3> taken; std::vector<float> veil; bool panesMade = false;
        /** Glass that stands still: what it lets by, and what it mirrors, are known. */
        void stillPanes()
        {
            if (! panesMade) { panesMade = true; for (auto& p : panes) p.clear(); collect (glass, [] (const Body& b) { return b.shown && ! b.moves && b.stuff.clear > 0; }); if (! glass.t.empty()) seenThrough (glass, true); }
            for (auto& side : panes) { taken.resize (side.size()); for (size_t i = 0; i < side.size(); ++i) taken[i] = frame[side[i].from]; for (size_t i = 0; i < side.size(); ++i) { const auto& p = side[i]; auto& f = frame[p.at]; f = mix (f, taken[i] * p.lets + p.adds, p.cover); if (p.part != 0) parts[p.at] = p.part; } }
        }
    };
}
