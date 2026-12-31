#pragma once

#include "MilnesiumModel.h"

/*  Draws Milnesium's tardigrade: a small renderer of its own, in standard C++, made for something soft and wet. The whole
    animal is drawn anew for each pose (it bends everywhere), so it is made to be quick: four points a pixel, each surface
    a pixel shows coloured once, light that wraps round and shows through, a small shadow map, and hollows darkened from
    the model's own knowledge of them. The picture has nothing behind it but the shadow on the ground, as black with its
    share, so it can be laid over any ground; beside the colour each pixel keeps the part it belongs to, and how strongly
    the belly's glow shows there.

    The ground and the drop of water it stands in are made here too: the ground once for each way of looking at it, the
    drop once for each size. */

namespace tonkori::fx::milnesium3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x20505c), low = hue (0x07151c), ground = hue (0x4f7a3c);
    };

    struct Picture
    {
        int w = 0, h = 0;
        std::vector<std::uint32_t> argb;        // premultiplied
        std::vector<std::uint8_t> part, glow;
        void size (int width, int height) { w = width; h = height; const auto n = (size_t) (w * h); argb.assign (n, 0); part.assign (n, 0); glow.assign (n, 0); }
    };

    class Renderer : public Camera
    {
    public:
        const std::atomic<bool>* stop = nullptr;        // set while a picture is no longer wanted
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }

        void setView (const View& v, int width, int height) { static_cast<Camera&> (*this) = Camera (v, width, height); }

        /** Takes a pose: makes the mesh, its places on the screen, its shadow. */
        void setPose (const Pose& p)
        {
            pose = p;
            mesh = build (p, face);
            screen.resize (mesh.v.size());
            for (size_t i = 0; i < mesh.v.size(); ++i) screen[i] = toScreen (mesh.v[i].p);
            drawShadow();
        }

        /** The pixels the animal and its shadow can touch. */
        Box extent() const
        {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            auto add = [&] (Spot s) { x0 = std::min (x0, s.x); x1 = std::max (x1, s.x); y0 = std::min (y0, s.y); y1 = std::max (y1, s.y); };
            for (auto& s : screen) add (s);
            for (float x : { -4.0f, 3.2f }) for (float z : { -2.6f, 2.9f }) add (toScreen ({ x, 0.0f, z }));
            return { std::max (0, (int) x0 - 1), std::max (0, (int) y0 - 1), std::min (w, (int) x1 + 2), std::min (h, (int) y1 + 2) };
        }

        void draw (Picture& out, Box box, const Look& look)
        {
            if (box.empty()) return;
            const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
            nearest.assign ((size_t) (bw * bh * 4), none);
            depth.assign ((size_t) (bw * bh * 4), 0.0f);
            for (std::uint32_t number = 0; number < (std::uint32_t) mesh.t.size(); ++number)
            {
                const auto& t = mesh.t[number];
                const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
                if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) continue;
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (area >= 0.0f) continue;                                             // it faces away
                const float inv = 1.0f / area;
                const int x0 = std::max (box.x0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (box.x1 - 1, (int) std::floor (std::max ({ a.x, b.x, c.x })));
                const int y0 = std::max (box.y0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (box.y1 - 1, (int) std::floor (std::max ({ a.y, b.y, c.y })));
                const float ex0 = (c.x - b.x) * inv, ey0 = (c.y - b.y) * inv, ex1 = (a.x - c.x) * inv, ey1 = (a.y - c.y) * inv;
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x)
                        for (int k = 0; k < 4; ++k)
                        {
                            const float px = (float) x + sx[k], py = (float) y + sy[k];
                            const float l0 = ex0 * (py - b.y) - ey0 * (px - b.x), l1 = ex1 * (py - c.y) - ey1 * (px - c.x), l2 = 1.0f - l0 - l1;
                            if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                            const float iw = l0 * a.iw + l1 * b.iw + l2 * c.iw;
                            const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4 + k);
                            if (iw > depth[at]) { depth[at] = iw; nearest[at] = number; }
                        }
            }

            // the shadow on the ground changes slowly from pixel to pixel: at every fourth, and between them by weight
            const int gw = bw / step + 2, gh = bh / step + 2;
            under.resize ((size_t) (gw * gh));
            for (int j = 0; j < gh && ! stopped(); ++j)
                for (int i = 0; i < gw; ++i) under[(size_t) (j * gw + i)] = shadeAt ((float) (box.x0 + i * step) + 0.5f, (float) (box.y0 + j * step) + 0.5f, look);

            for (int y = box.y0; y < box.y1 && ! stopped(); ++y)
                for (int x = box.x0; x < box.x1; ++x)
                {
                    const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4), px = (size_t) (y * w + x);
                    V3 sum; int covered = 0; std::uint8_t part = 0; float glow = 0.0f; unsigned done = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        if (done & (1u << k)) continue;
                        const auto id = nearest[at + (size_t) k];
                        if (id == none) continue;
                        int same = 0; float cx = 0, cy = 0;
                        for (int j = k; j < 4; ++j)
                        {
                            const auto o = nearest[at + (size_t) j];
                            if (o != none && (o == id || (mesh.t[o].mat == mesh.t[id].mat && std::abs (depth[at + (size_t) j] - depth[at + (size_t) k]) < 0.006f * depth[at + (size_t) k]))) { done |= 1u << j; ++same; cx += sx[j]; cy += sy[j]; }
                        }
                        float g = 0.0f;
                        sum = sum + shade (id, (float) x + cx / (float) same, (float) y + cy / (float) same, look, g) * (float) same;
                        covered += same; glow += g * (float) same;
                        if (part == 0 || same >= 2) part = (std::uint8_t) mesh.t[id].part;
                    }
                    float dark = 0.0f;
                    if (covered < 4)
                    {
                        const int i = (x - box.x0) / step, j = (y - box.y0) / step;
                        const float fx = (float) ((x - box.x0) - i * step) / (float) step, fy = (float) ((y - box.y0) - j * step) / (float) step;
                        const float *a = &under[(size_t) (j * gw + i)], *b = a + gw;
                        dark = mix (mix (a[0], a[1], fx), mix (b[0], b[1], fx), fy);
                    }
                    const float cover = (float) covered * 0.25f, alpha = cover + (1.0f - cover) * dark;
                    std::uint32_t c = covered == 0 ? 0u : squilla3d::Renderer::pack (sum * (1.0f / (float) covered), cover, x, y);
                    out.argb[px] = (c & 0x00ffffffu) | ((std::uint32_t) (clamp01 (alpha) * 255.0f + 0.5f) << 24);
                    out.part[px] = part; out.glow[px] = (std::uint8_t) (clamp01 (glow * 0.25f) * 255.0f);
                }
        }

        /** What it stands on, and what is behind: moss, soft with distance, and round lights out of focus. The whole picture. */
        void drawGround (Picture& out, const Look& look) const
        {
            out.size (w, h);
            for (int y = 0; y < h && ! stopped(); ++y)
                for (int x = 0; x < w; ++x) out.argb[(size_t) (y * w + x)] = squilla3d::Renderer::pack (groundAt ((float) x + 0.5f, (float) y + 0.5f, look), 1.0f, x, y);
        }

        /** The drop it stands in: a dome of water, this much of it (0 to 1), as light to lay over the picture. */
        void drawDrop (Picture& out, float water, const Look& look) const
        {
            out.size (w, h);
            const float s = clamp01 (water), wide = std::pow (s, 0.30f);
            if (s < 0.01f) return;
            const V3 mid { -0.25f, 0.0f, 0.0f }, half { 4.25f * wide, 3.95f * s, 3.45f * wide };             // it sinks faster than it draws in: at the last a puddle
            const V3 o { (eye.x - mid.x) / half.x, (eye.y - mid.y) / half.y, (eye.z - mid.z) / half.z };
            const V3 L = unit (toLight);
            for (int y = 0; y < h && ! stopped(); ++y)
                for (int x = 0; x < w; ++x)
                {
                    V3 light; float cover = 0.0f;
                    for (int k = 0; k < 4; ++k)
                    {
                        const V3 ray = unit (forward * scale + right * ((float) x + sx[k] - midX) + upward * (midY - (float) y - sy[k])), r { ray.x / half.x, ray.y / half.y, ray.z / half.z };
                        const float a = dot (r, r), b = dot (o, r), c = dot (o, o) - 1.0f, q = b * b - a * c;
                        if (q <= 0.0f) continue;
                        const float root = std::sqrt (q), t0 = (-b - root) / a, t1 = (-b + root) / a;
                        const float ground = ray.y < 0.0f ? -eye.y / ray.y : 1.0e9f;
                        if (t0 > ground) continue;
                        const V3 p = eye + ray * t0, n = unit (V3 { (p.x - mid.x) / (half.x * half.x), (p.y - mid.y) / (half.y * half.y), (p.z - mid.z) / (half.z * half.z) });
                        const float ne = std::max (0.0f, -dot (n, ray)), fres = 0.02f + 0.98f * std::pow (1.0f - ne, 4.2f);
                        const V3 R = ray - n * (2.0f * dot (ray, n));
                        // what it mirrors: the lamp as a soft window, the ground's green low down
                        const float hx = dot (n, right) + 0.56f, hy = dot (n, upward) - 0.60f, across = hx * 0.80f + hy * 0.60f, along = -hx * 0.60f + hy * 0.80f;          // a window high on the left
                        const float lamp = smooth (0.17f, 0.12f, std::abs (across)) * smooth (0.085f, 0.05f, std::abs (along)) * smooth (0.15f, 0.5f, s), broad = smooth (0.55f, 1.0f, dot (R, L));
                        const V3 seen = mix (look.ground * 0.5f, look.light ? V3 { 1.05f, 1.05f, 1.05f } : look.high * 2.6f, smooth (-0.2f, 0.7f, R.y));
                        V3 add = seen * (fres * 0.85f) + V3 { 1.0f, 0.98f, 0.92f } * (lamp * 0.75f + broad * 0.07f);
                        // and the light gathered at its foot, on the far side
                        const float low = std::exp (-p.y * 3.2f) * fres;
                        add = add + V3 { 0.8f, 1.0f, 0.9f } * (low * 0.35f);
                        const float body = clamp01 (0.030f + 0.42f * fres + 0.55f * lamp);
                        light = light + add; cover += body; (void) t1;
                    }
                    if (cover > 0.0f) out.argb[(size_t) (y * w + x)] = squilla3d::Renderer::pack (light * (0.25f / std::max (0.05f, cover * 0.25f)), clamp01 (cover * 0.25f), x, y);
                }
        }

        static constexpr V3 toLight { 0.50f, 0.86f, -0.20f };
        const Mesh& meshNow() const noexcept { return mesh; }
        const Face& faceNow() const noexcept { return face; }
        const Pose& poseNow() const noexcept { return pose; }

    private:
        static constexpr std::uint32_t none = 0xffffffffu;
        static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
        static constexpr int step = 4, shadowSize = 320, cells = 88;
        static constexpr float shadowHalf = 4.6f, cellHalf = 4.4f;
        Mesh mesh; Face face; Pose pose;
        std::vector<Spot> screen;
        std::vector<std::uint32_t> nearest;
        std::vector<float> depth, under, far, close;
        V3 lightRight, lightUp, lightAlong;

        template <typename Fn>
        static void fill (const float* x, const float* y, int n, Fn&& fn)
        {
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
            if (std::abs (area) < 1.0e-9f) return;
            const float inv = 1.0f / area;
            const int x0 = std::max (0, (int) std::floor (std::min ({ x[0], x[1], x[2] }))), x1 = std::min (n - 1, (int) std::floor (std::max ({ x[0], x[1], x[2] })));
            const int y0 = std::max (0, (int) std::floor (std::min ({ y[0], y[1], y[2] }))), y1 = std::min (n - 1, (int) std::floor (std::max ({ y[0], y[1], y[2] })));
            for (int j = y0; j <= y1; ++j)
                for (int i = x0; i <= x1; ++i)
                {
                    const float px = (float) i + 0.5f, py = (float) j + 0.5f;
                    const float a = ((x[2] - x[1]) * (py - y[1]) - (y[2] - y[1]) * (px - x[1])) * inv, b = ((x[0] - x[2]) * (py - y[2]) - (y[0] - y[2]) * (px - x[2])) * inv, c = 1.0f - a - b;
                    if (a >= 0 && b >= 0 && c >= 0) fn (i, j, a, b, c);
                }
        }

        void drawShadow()
        {
            lightAlong = -unit (toLight); lightRight = unit (cross (lightAlong, V3 { 0, 1, 0.001f })); lightUp = cross (lightRight, lightAlong);
            far.assign ((size_t) (shadowSize * shadowSize), 1.0e9f);
            close.assign ((size_t) (cells * cells), 9.0f);
            for (auto& t : mesh.t)
            {
                const std::uint32_t id[3] { t.a, t.b, t.c };
                float x[3], y[3], z[3], gx[3], gz[3];
                for (int k = 0; k < 3; ++k)
                {
                    const V3 p = mesh.v[id[k]].p, q = p - V3 { -0.4f, 1.0f, 0.0f };
                    x[k] = (dot (q, lightRight) / shadowHalf * 0.5f + 0.5f) * shadowSize; y[k] = (dot (q, lightUp) / shadowHalf * 0.5f + 0.5f) * shadowSize; z[k] = dot (q, lightAlong);
                    gx[k] = (p.x + 0.4f + cellHalf) / (2.0f * cellHalf) * cells; gz[k] = (p.z + cellHalf) / (2.0f * cellHalf) * cells;
                }
                fill (x, y, shadowSize, [&] (int i, int j, float a, float b, float c) { auto& f = far[(size_t) (j * shadowSize + i)]; f = std::min (f, a * z[0] + b * z[1] + c * z[2]); });
                fill (gx, gz, cells, [&] (int i, int j, float a, float b, float c) { auto& f = close[(size_t) (j * cells + i)]; f = std::min (f, a * mesh.v[t.a].p.y + b * mesh.v[t.b].p.y + c * mesh.v[t.c].p.y); });
            }
            // how much stands close above each place on the ground, softened
            for (auto& f : close) f = f < 8.0f ? std::exp (-std::max (0.0f, f) * 1.5f) : 0.0f;
            std::vector<float> t (close.size());
            for (int pass = 0; pass < 3; ++pass)
            {
                static constexpr int r = 3;
                for (int y = 0; y < cells; ++y) for (int x = 0; x < cells; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += close[(size_t) (y * cells + std::min (cells - 1, std::max (0, x + k)))]; t[(size_t) (y * cells + x)] = a / (2 * r + 1); }
                for (int y = 0; y < cells; ++y) for (int x = 0; x < cells; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += t[(size_t) (std::min (cells - 1, std::max (0, y + k)) * cells + x)]; close[(size_t) (y * cells + x)] = a / (2 * r + 1); }
            }
        }
        float lit (V3 p, float bias, float spread) const noexcept
        {
            const V3 q = p - V3 { -0.4f, 1.0f, 0.0f };
            const float x = (dot (q, lightRight) / shadowHalf * 0.5f + 0.5f) * shadowSize, y = (dot (q, lightUp) / shadowHalf * 0.5f + 0.5f) * shadowSize, z = dot (q, lightAlong) - bias;
            static constexpr float ox[8] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f }, oy[8] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f };
            float s = 0.0f;
            for (int k = 0; k < 8; ++k)
            {
                const int i = (int) (x + ox[k] * spread), j = (int) (y + oy[k] * spread);
                s += i < 0 || j < 0 || i >= shadowSize || j >= shadowSize ? 1.0f : clamp01 (1.0f + (far[(size_t) (j * shadowSize + i)] - z) * 9.0f);      // (a slope, not a step: no stripes where the light grazes)
            }
            return s * 0.125f;
        }

        /** How dark the ground is behind this pixel for the animal standing there. */
        float shadeAt (float px, float py, const Look& look) const noexcept
        {
            const V3 ray = unit (forward * scale + right * (px - midX) + upward * (midY - py));
            if (ray.y > -0.02f) return 0.0f;
            const V3 p = eye + ray * (eye.y / -ray.y);
            const float gx = (p.x + 0.4f + cellHalf) / (2.0f * cellHalf) * cells - 0.5f, gz = (p.z + cellHalf) / (2.0f * cellHalf) * cells - 0.5f;
            const int i = (int) std::floor (gx), j = (int) std::floor (gz);
            float near = 0.0f;
            if (i >= 0 && j >= 0 && i < cells - 1 && j < cells - 1)
            {
                const float fx = gx - (float) i, fz = gz - (float) j;
                auto q = [&] (int a, int b) { return close[(size_t) (b * cells + a)]; };
                near = mix (mix (q (i, j), q (i + 1, j), fx), mix (q (i, j + 1), q (i + 1, j + 1), fx), fz);
            }
            const float cast = 1.0f - lit ({ p.x, 0.0f, p.z }, 0.05f, 5.0f);
            const float edge = smooth (4.3f, 3.3f, length (V3 { p.x + 0.4f, 0.0f, p.z }));
            return clamp01 (1.0f - (1.0f - 0.80f * near) * (1.0f - (look.light ? 0.26f : 0.42f) * cast)) * edge;
        }

        //==============================================================================
        static V3 blend (V3 a, V3 b, float t) noexcept { return mix (a, b, clamp01 (t)); }

        V3 shade (std::uint32_t id, float px, float py, const Look& look, float& glow) const noexcept
        {
            const Tri& t = mesh.t[id];
            const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
            const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            float l0 = clamp01 (((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv), l1 = clamp01 (((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv);
            l1 = std::min (l1, 1.0f - l0);
            float l2 = 1.0f - l0 - l1;
            l0 *= a.iw; l1 *= b.iw; l2 *= c.iw;
            const float r = 1.0f / (l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
            const Vert &va = mesh.v[t.a], &vb = mesh.v[t.b], &vc = mesh.v[t.c];
            const V3 p = va.p * l0 + vb.p * l1 + vc.p * l2, rest = va.rest * l0 + vb.rest * l1 + vc.rest * l2, n = unit (va.n * l0 + vb.n * l1 + vc.n * l2);
            const float v = va.v * l0 + vb.v * l1 + vc.v * l2, hide = va.ao * l0 + vb.ao * l1 + vc.ao * l2;
            const V3 toEye = unit (eye - p);
            const float ne = std::max (0.0f, dot (n, toEye)), dry = smooth (0.0f, 1.0f, pose.dry);

            static const V3 honey = hue (0xf0ad72), caramel = hue (0xcf7440), cream = hue (0xfbd3a8), rose = hue (0xee6f6a), bark = hue (0x9a6238), husk = hue (0xd9a066), ink = hue (0x1c1210), shell = hue (0xfff3dc), berry = hue (0xb8524c), leaf = hue (0x86a04a);
            V3 colour; float rough = mix (0.26f, 0.60f, dry), shine = mix (0.85f, 0.25f, dry), thin = mix (0.75f, 0.30f, dry);
            glow = 0.0f;
            switch (t.mat)
            {
                case Mat::skin: case Mat::leg:
                {
                    const float up = t.mat == Mat::skin ? rest.y : mix (0.1f, -0.5f, v);
                    colour = mix (honey, caramel, smooth (0.15f, 1.0f, up) * 0.75f);
                    colour = blend (colour, cream, smooth (0.05f, -0.75f, up) * 0.85f);
                    if (t.mat == Mat::skin)
                    {
                        // freckles over the back, each its own size
                        const float gx = rest.x * 15.0f, gy = std::atan2 (rest.z, rest.y) * 3.4f;
                        for (int j = -1; j <= 1; ++j)
                            for (int i = -1; i <= 1; ++i)
                            {
                                const int cx = (int) std::floor (gx) + i, cy = (int) std::floor (gy) + j;
                                if (hash (cx, cy, 3) < 0.48f) continue;
                                const float dx = gx - (float) cx - 0.2f - 0.6f * hash (cx, cy, 5), dy = gy - (float) cy - 0.2f - 0.6f * hash (cx, cy, 6), size = 0.13f + 0.17f * hash (cx, cy, 8);
                                colour = blend (colour, mix (caramel, berry, 0.35f), 0.50f * smooth (size * 1.35f, size * 0.55f, std::sqrt (dx * dx + dy * dy)) * smooth (0.05f, 0.45f, rest.y));
                            }
                        // the meal of green inside it, seen through the skin
                        const float inside = smooth (0.10f, 0.32f, rest.x) * smooth (0.86f, 0.62f, rest.x) * smooth (0.35f, 0.95f, ne) * smooth (0.75f, 0.10f, rest.y);
                        colour = blend (colour, leaf, 0.24f * inside * (1.0f - 0.7f * dry));
                        glow = inside * (0.35f + 0.65f * ne * ne);
                    }
                    else colour = blend (colour, rose, 0.22f * smooth (0.55f, 1.0f, v));
                    break;
                }
                case Mat::head:
                {
                    const V3 q = unit (rest);
                    colour = mix (honey, caramel, smooth (0.25f, 1.0f, q.y) * 0.60f);
                    colour = blend (colour, cream, smooth (0.10f, -0.70f, q.y) * 0.80f + 0.30f * smooth (0.5f, 0.95f, q.x));
                    for (float side : { -1.0f, 1.0f })
                    {
                        const float away = 1.0f - dot (q, Face::blush (side));
                        colour = blend (colour, rose, 0.62f * std::exp (-away * away / 0.0026f) * (1.0f - 0.35f * dry));
                        if (pose.shut < 0.5f) colour = blend (colour, caramel, 0.35f * smooth (0.055f, 0.030f, 1.0f - dot (q, Face::eye (side))));
                    }
                    break;
                }
                case Mat::snout: colour = mix (mix (honey, rose, 0.25f), mix (rose, cream, 0.35f), smooth (0.35f, 0.75f, v)); colour = blend (colour, berry, 0.75f * smooth (0.86f, 1.0f, v)); break;
                case Mat::mouth: colour = mix (berry, ink, 0.45f) * 0.6f; shine = 0.3f; thin = 0.0f; break;
                case Mat::claw:  colour = mix (caramel, shell, smooth (0.0f, 0.6f, v)); rough = 0.2f; shine = 0.9f; thin = 0.4f; break;
                case Mat::eye:
                {
                    // black and wet, brown where the light falls through, with two lights in it that stay where they are
                    const float x = dot (n, right), y = dot (n, upward);
                    V3 e = mix (hue (0x0d0808), hue (0x5b2f1c), smooth (-0.05f, -0.75f, y) * 0.75f);
                    auto spot = [&] (float cx, float cy, float size) { return smooth (size, size * 0.72f, std::sqrt ((x - cx) * (x - cx) + (y - cy) * (y - cy))); };
                    V3 light = e * (look.light ? 1.0f : 0.85f);
                    light = light + (look.light ? V3 { 0.6f, 0.75f, 0.85f } : look.high * 1.8f) * (0.16f * std::pow (1.0f - ne, 3.0f));
                    light = mix (light, V3 { 1.7f, 1.7f, 1.7f }, std::max ({ spot (-0.32f, 0.44f, 0.33f), 0.85f * spot (0.36f, -0.30f, 0.15f), 0.6f * spot (0.10f, 0.62f, 0.09f) }));
                    return light;
                }
            }
            if (t.mat != Mat::claw && t.mat != Mat::mouth)
            {
                // dried, it goes the colour of a husk, darker in its folds
                colour = blend (colour, mix (husk, bark, clamp01 (1.35f - 1.25f * hide + 0.35f * (cloud (rest * 5.0f) - 0.5f))), 0.80f * dry);
            }

            // shut, an eye is a small curved line, asleep and content
            if (t.mat == Mat::head && pose.shut > 0.3f)
                for (float side : { -1.0f, 1.0f })
                {
                    const V3 q = unit (rest), e = Face::eye (side), across = unit (cross (V3 { 0, 1, 0 }, e)), over = cross (e, across);
                    const float x = dot (q, across), y = dot (q, over);
                    if (dot (q, e) < 0.8f || std::abs (x) > 0.26f) continue;
                    const float curve = y - (2.1f * x * x - 0.055f), thick = 0.034f * std::sqrt (std::max (0.0f, 1.0f - (x / 0.25f) * (x / 0.25f)));
                    colour = blend (colour, ink, 0.94f * smooth (thick + 0.007f, thick - 0.007f, std::abs (curve) / std::sqrt (1.0f + 17.6f * x * x)) * smooth (0.5f, 0.9f, pose.shut) * (thick > 0.0f ? 1.0f : 0.0f));
                }

            // soft light: it wraps round, reddens where it fades, and shows through the edges
            const V3 L = unit (toLight), B = unit (V3 { -0.60f, 0.34f, 0.72f });
            const V3 key = look.light ? V3 { 2.30f, 2.20f, 2.02f } : V3 { 2.15f, 2.00f, 1.74f }, over = look.light ? V3 { 0.98f, 1.00f, 1.02f } : mix (V3 { 0.34f, 0.46f, 0.50f }, look.high * 2.2f, 0.55f),
                     below = mix (look.ground * 0.9f, V3 { 0.42f, 0.36f, 0.28f }, look.light ? 0.75f : 0.35f), rim = look.light ? V3 { 0.95f, 0.98f, 1.0f } : V3 { 0.72f, 1.25f, 1.35f };
            const float nl = dot (n, L), shadow = nl > -0.35f ? lit (p + n * 0.10f, 0.07f, 4.2f) : 0.0f, wrap = 0.35f + 0.25f * thin;
            const float soft = std::max (0.0f, (nl + wrap) / (1.0f + wrap)), sun = soft * soft * mix (0.22f, 1.0f, shadow);
            V3 light = key * sun + mix (below, over, 0.5f + 0.5f * n.y) * (0.95f * hide * hide);
            light = light + V3 { 0.95f, 0.36f, 0.20f } * (0.30f * thin * std::exp (-6.0f * (nl - 0.02f) * (nl - 0.02f)) * mix (0.4f, 1.0f, shadow));
            light = light + rim * (std::max (0.0f, dot (n, B)) * 0.40f * hide);
            V3 total = colour * light;
            const float edge = std::pow (1.0f - ne, 2.4f) * smooth (0.0f, 0.16f, ne);
            total = total + (mix (colour, V3 { 1, 1, 1 }, 0.35f) * rim) * (edge * 0.62f * thin * hide * hide * (0.45f + 0.55f * std::max (0.0f, dot (n, B) * 0.5f + 0.5f)));

            const V3 H = unit (L + toEye);
            const float nh = std::max (0.0f, dot (n, H)), a2 = std::pow (rough, 4.0f), d = nh * nh * (a2 - 1.0f) + 1.0f, fres = 0.03f + 0.97f * std::pow (std::min (0.86f, 1.0f - ne), 5.0f);
            total = total + key * (std::min (3.2f, a2 / (pi * d * d) * 0.013f / std::max (0.15f, nl * 0.5f + ne * 0.5f)) * std::max (0.0f, nl) * shadow * shine * smooth (0.02f, 0.22f, ne));
            const V3 R = n * (2.0f * dot (n, toEye)) - toEye;
            total = total + (over * smooth (-0.1f, 0.8f, R.y) + key * (0.22f * smooth (0.70f, 0.95f, dot (R, L)))) * (fres * shine * hide * 0.75f);
            return total;
        }

        //==============================================================================
        V3 groundAt (float px, float py, const Look& look) const noexcept
        {
            const V3 ray = unit (forward * scale + right * (px - midX) + upward * (midY - py));
            const float ax = (px - midX) / (float) h, ay = (midY - py) / (float) h;
            V3 back = mix (look.low, look.high, smooth (-0.55f, 0.55f, ay + 0.25f * (0.5f - std::abs (ax + 0.35f))));
            // round lights, far out of focus
            for (int k = 0; k < 16; ++k)
            {
                const float x = -1.0f + 2.1f * hash (k, 1, 4), y = -0.05f + 0.62f * hash (k, 2, 4), size = 0.030f + 0.085f * hash (k, 3, 4);
                const float d = std::sqrt ((ax - x) * (ax - x) + (ay - y) * (ay - y)) / size;
                if (d < 1.15f) back = back + mix (look.high, look.ground, hash (k, 5, 4)) * ((look.light ? 0.05f : 0.42f) * hash (k, 6, 4) * smooth (1.10f, 0.96f, d) * (0.65f + 0.35f * d * d));
            }
            if (ray.y < -0.01f)
            {
                const float far_ = eye.y / -ray.y;
                const V3 p = eye + ray * far_;
                const float away = length (V3 { p.x + 0.4f, 0.0f, p.z });
                // moss: small cushions, each with its lit side, finer grain on them, softer as they are farther off
                const float blur = smooth (2.5f, 8.0f, away);
                const V3 flat = unit (V3 { forward.x, 0.0f, forward.z }); const float gx = dot (p, right), gz = dot (p, flat) * 0.45f;              // (longer away from the eye than across it, so they are as wide as high to look at)
                const float big = cloud ({ gx * 0.75f, 2.0f, gz * 0.75f }), mid = cloud ({ gx * 2.7f, 5.0f, gz * 2.7f }), midL = cloud ({ gx * 2.7f - 0.12f, 5.0f, gz * 2.7f + 0.16f }), fine = noise ({ gx * 15.0f, 9.0f, gz * 15.0f });
                const float bump = clamp01 (0.5f + (mid - midL) * 3.2f * (1.0f - 0.7f * blur));
                V3 moss = mix (look.ground * 0.55f, mix (look.ground, hue (0xb4c65c), 0.42f), clamp01 (0.18f + 0.50f * bump + 0.35f * (big - 0.4f)));
                moss = moss * (1.0f + (fine - 0.5f) * 0.42f * (1.0f - blur));
                if (look.light) moss = mix (moss * 1.25f, look.low, 0.42f);
                const float pool = smooth (5.2f, 1.2f, away);
                moss = moss * (look.light ? mix (0.92f, 1.10f, pool) : mix (0.20f, 1.12f, pool));
                back = mix (moss, back, smooth (4.6f, 10.5f, away));
            }
            return back;
        }
    };
}
