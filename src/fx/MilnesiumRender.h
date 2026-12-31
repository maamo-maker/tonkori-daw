#pragma once

#include "MilnesiumModel.h"

/*  Draws Milnesium's tardigrade, and what it stands in.

    The animal: every triangle into a buffer of four points a pixel; each surface a pixel shows is coloured once from its
    skin's relief (MilnesiumModel.h, Skins) and the studio's light (CreatureStudio.h): a lamp whose shadows are soft and
    reddened at their edge, as they are on skin; light that comes through where it is thin, by how deep the light had to go;
    hollows darkened from forty directions; two windows mirrored in what is wet; and behind the skin what is inside it. In
    its fine quality the picture is made at twice its size each way and brought down. There is nothing behind it but its
    shadow on the ground, as black with its share, so it can be laid over any ground. Beside the colour each pixel keeps the
    part it belongs to, and how strongly the belly's glow shows there.

    The ground: moss, leaf by leaf, with dew on it, drawn many times over from places on a lens and averaged. The drop: a
    dome of water that bends the ground behind it, gathers the lamp's light on the moss, and mirrors the windows. */

namespace tonkori::fx::milnesium3d
{
    struct Look
    {
        bool light = false;                     // a light colour scheme
        V3 high = hue (0x1f5260), low = hue (0x06131a), ground = hue (0x5a8a3a);
    };

    struct Picture
    {
        int w = 0, h = 0;
        std::vector<std::uint32_t> argb;        // premultiplied
        std::vector<std::uint8_t> part, glow;
        std::vector<float> near;                // one over how far away it is; 0: nothing there
        void size (int width, int height) { w = width; h = height; const auto n = (size_t) (w * h); argb.assign (n, 0); part.assign (n, 0); glow.assign (n, 0); near.assign (n, 0.0f); }
    };
    /** Light, before it is turned into what a screen shows. */
    struct Canvas
    {
        int w = 0, h = 0; std::vector<V3> c; int passes = 0;
        void size (int width, int height) { w = width; h = height; c.assign ((size_t) (w * h), {}); passes = 0; }
        V3 at (float x, float y) const noexcept
        {
            x = std::min ((float) w - 1.001f, std::max (0.0f, x - 0.5f)); y = std::min ((float) h - 1.001f, std::max (0.0f, y - 0.5f));
            const int i = (int) x, j = (int) y; const float a = x - (float) i, b = y - (float) j; const V3* p = &c[(size_t) (j * w + i)];
            return mix (mix (p[0], p[1], a), mix (p[w], p[w + 1], a), b);
        }
    };

    /** How carefully the animal is drawn. */
    struct Quality { float fineness = 0.80f; int over = 1; int skyFrom = 0; bool softest = false; };
    inline constexpr Quality quick { 0.70f, 1, 0, false }, fine { 1.35f, 2, 44, true };

    class Renderer : public Camera
    {
    public:
        const std::atomic<bool>* stop = nullptr;        // set while a picture is no longer wanted
        std::shared_ptr<const Skins> skins;
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }

        void setView (const View& v, int width, int height) { outW = width; outH = height; view_ = v; static_cast<Camera&> (*this) = Camera (v, width, height); }

        /** Takes a pose: makes the mesh, its places on the screen, its shadow. */
        void setPose (const Pose& p, Quality q = quick)
        {
            pose = p; quality = q;
            static_cast<Camera&> (*this) = Camera (view_, outW * q.over, outH * q.over);
            mesh = build (p, face, q.fineness, &organs);
            screen.resize (mesh.v.size());
            for (size_t i = 0; i < mesh.v.size(); ++i) screen[i] = toScreen (mesh.v[i].p);
            drawShadow();
            if (q.skyFrom > 0) hideFromSky (q.skyFrom);
        }

        /** The pixels the animal and its shadow can touch, in the picture that comes out. */
        Box extent() const
        {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            auto add = [&] (Spot s) { x0 = std::min (x0, s.x); x1 = std::max (x1, s.x); y0 = std::min (y0, s.y); y1 = std::max (y1, s.y); };
            for (auto& s : screen) add (s);
            for (float x : { -4.0f, 3.2f }) for (float z : { -2.6f, 2.9f }) add (toScreen ({ x, 0.0f, z }));
            const float k = 1.0f / (float) quality.over;
            return { std::max (0, (int) (x0 * k) - 1), std::max (0, (int) (y0 * k) - 1), std::min (outW, (int) (x1 * k) + 2), std::min (outH, (int) (y1 * k) + 2) };
        }

        void draw (Picture& out, Box outBox, const Look& look)
        {
            if (outBox.empty()) return;
            const int over = quality.over;
            const Box box { outBox.x0 * over, outBox.y0 * over, outBox.x1 * over, outBox.y1 * over };
            const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
            setLight (look);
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
            if (stopped()) return;
            drawInside (box);

            // the shadow on the ground changes slowly from pixel to pixel: at every fourth, and between them by weight
            const int step = 4 * over, gw = bw / step + 2, gh = bh / step + 2;
            under.resize ((size_t) (gw * gh));
            for (int j = 0; j < gh && ! stopped(); ++j)
                for (int i = 0; i < gw; ++i) under[(size_t) (j * gw + i)] = shadeAt ((float) (box.x0 + i * step) + 0.5f, (float) (box.y0 + j * step) + 0.5f, look);

            for (int oy = outBox.y0; oy < outBox.y1 && ! stopped(); ++oy)
                for (int ox = outBox.x0; ox < outBox.x1; ++ox)
                {
                    V3 sum; float cover = 0.0f, glow = 0.0f, nearest_ = 0.0f; std::uint8_t part = 0; int most = 0;
                    for (int j = 0; j < over; ++j)
                        for (int i = 0; i < over; ++i)
                        {
                            const int x = ox * over + i, y = oy * over + j;
                            const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4);
                            unsigned done = 0;
                            for (int k = 0; k < 4; ++k)
                            {
                                if (done & (1u << k)) continue;
                                const auto id = nearest[at + (size_t) k];
                                if (id == none) continue;
                                int same = 0; float cx = 0, cy = 0;
                                for (int q = k; q < 4; ++q)
                                {
                                    const auto o = nearest[at + (size_t) q];
                                    if (o != none && (o == id || (mesh.t[o].mat == mesh.t[id].mat && std::abs (depth[at + (size_t) q] - depth[at + (size_t) k]) < 0.006f * depth[at + (size_t) k]))) { done |= 1u << q; ++same; cx += sx[q]; cy += sy[q]; }
                                }
                                float g = 0.0f;
                                V3 c = shade (id, (float) x + cx / (float) same, (float) y + cy / (float) same, look, g, box);
                                // (a spark one point wide would shimmer: no point counts for more than a bright surface)
                                c = { std::min (c.x, 6.0f), std::min (c.y, 6.0f), std::min (c.z, 6.0f) };
                                sum = sum + c * (float) same; cover += (float) same; glow += g * (float) same;
                                nearest_ = std::max (nearest_, depth[at + (size_t) k]);
                                if (same > most) { most = same; part = (std::uint8_t) mesh.t[id].part; }
                            }
                        }
                    const float all = (float) (4 * over * over), share = cover / all;
                    float dark = 0.0f;
                    if (share < 1.0f)
                    {
                        const int rx = ox * over - box.x0, ry = oy * over - box.y0, i = rx / step, j = ry / step;
                        const float fx = (float) (rx - i * step) / (float) step, fy = (float) (ry - j * step) / (float) step;
                        const float *a = &under[(size_t) (j * gw + i)], *b = a + gw;
                        dark = mix (mix (a[0], a[1], fx), mix (b[0], b[1], fx), fy);
                    }
                    const float alpha = share + (1.0f - share) * dark;
                    const std::uint32_t c = cover == 0.0f ? 0u : pack (sum * (1.0f / cover), share, ox, oy);
                    const auto px = (size_t) (oy * out.w + ox);
                    out.argb[px] = (c & 0x00ffffffu) | ((std::uint32_t) (clamp01 (alpha) * 255.0f + 0.5f) << 24);
                    out.near[px] = nearest_; out.part[px] = part; out.glow[px] = (std::uint8_t) (clamp01 (glow / all) * 255.0f);
                }
        }

        const Mesh& meshNow() const noexcept { return mesh; }
        const Face& faceNow() const noexcept { return face; }
        const Pose& poseNow() const noexcept { return pose; }

        static constexpr V3 toLight { 0.50f, 0.86f, -0.20f };

    private:
        static constexpr std::uint32_t none = 0xffffffffu;
        static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
        static constexpr int cells = 88;
        static constexpr float shadowHalf = 4.6f, cellHalf = 4.4f;
        int outW = 0, outH = 0, shadowSize = 320; View view_;
        Quality quality;
        Mesh mesh; Face face; Pose pose; std::vector<Organ> organs;
        Light light;
        std::vector<Spot> screen;
        std::vector<std::uint32_t> nearest;
        std::vector<float> depth, under, far, close;
        V3 lightRight, lightUp, lightAlong;
        struct Seen { V3 c; float a = 0.0f; };
        std::vector<Seen> inside; int insideW = 0, insideH = 0, insideStep = 2;

        void setLight (const Look& look)
        {
            light.pale = look.light; light.toLamp = unit (toLight); light.aim (*this);
            light.lamp = look.light ? V3 { 2.05f, 1.94f, 1.74f } : V3 { 1.98f, 1.80f, 1.52f };
            light.sky = look.light ? V3 { 0.86f, 0.88f, 0.90f } : mix (V3 { 0.36f, 0.44f, 0.48f }, look.high * 2.2f, 0.50f);
            light.ground = mix (look.ground * 0.9f, V3 { 0.44f, 0.36f, 0.26f }, look.light ? 0.62f : 0.28f);
            light.rim = look.light ? V3 { 0.95f, 0.98f, 1.0f } : V3 { 0.70f, 1.22f, 1.36f };
        }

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
            shadowSize = quality.softest ? 640 : 320;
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
                    x[k] = (dot (q, lightRight) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize; y[k] = (dot (q, lightUp) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize; z[k] = dot (q, lightAlong);
                    gx[k] = (p.x + 0.4f + cellHalf) / (2.0f * cellHalf) * cells; gz[k] = (p.z + cellHalf) / (2.0f * cellHalf) * cells;
                }
                fill (x, y, shadowSize, [&] (int i, int j, float a, float b, float c) { auto& f = far[(size_t) (j * shadowSize + i)]; f = std::min (f, a * z[0] + b * z[1] + c * z[2]); });
                fill (gx, gz, cells, [&] (int i, int j, float a, float b, float c) { auto& f = close[(size_t) (j * cells + i)]; f = std::min (f, a * mesh.v[t.a].p.y + b * mesh.v[t.b].p.y + c * mesh.v[t.c].p.y); });
            }
            // how much stands close above each place on the ground, softened
            for (auto& f : close) f = f < 8.0f ? std::exp (-std::max (0.0f, f) * 1.15f) : 0.0f;
            std::vector<float> t (close.size());
            for (int pass = 0; pass < 3; ++pass)
            {
                static constexpr int r = 3;
                for (int y = 0; y < cells; ++y) for (int x = 0; x < cells; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += close[(size_t) (y * cells + std::min (cells - 1, std::max (0, x + k)))]; t[(size_t) (y * cells + x)] = a / (2 * r + 1); }
                for (int y = 0; y < cells; ++y) for (int x = 0; x < cells; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += t[(size_t) (std::min (cells - 1, std::max (0, y + k)) * cells + x)]; close[(size_t) (y * cells + x)] = a / (2 * r + 1); }
            }
        }
        /** How lit a place is (0 to 1), and how deep the light has gone in to reach it, in `deep`. The farther what hides it, the softer. */
        float lit (V3 p, float bias, float& deep, float turn) const noexcept
        {
            const V3 q = p - V3 { -0.4f, 1.0f, 0.0f };
            const float x = (dot (q, lightRight) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize, y = (dot (q, lightUp) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize, z = dot (q, lightAlong), texel = (float) shadowSize / 320.0f;
            auto at = [&] (float i, float j) { const int a = (int) i, b = (int) j; return a < 0 || b < 0 || a >= shadowSize || b >= shadowSize ? 1.0e9f : far[(size_t) (b * shadowSize + a)]; };
            static constexpr float ox[12] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f, 0.45f, -0.70f, 0.60f, -0.05f }, oy[12] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f, 0.80f, -0.60f, -0.85f, -0.97f };
            const float ct = std::cos (turn), st = std::sin (turn);
            // what stands in the way, and how far off
            float gap = 0.0f; int found = 0; deep = 0.0f; int measured = 0;
            for (int k = 0; k < 6; ++k)
            {
                const float f = at (x + (ox[k] * ct - oy[k] * st) * 5.0f * texel, y + (ox[k] * st + oy[k] * ct) * 5.0f * texel);
                if (f < 1.0e8f) { deep += std::max (0.0f, z - f); ++measured; }
                if (f < z - bias) { gap += z - f; ++found; }
            }
            if (measured > 0) deep /= (float) measured;
            if (found == 0) return 1.0f;
            const float spread = texel * (2.4f + 6.5f * std::min (1.0f, gap / (float) found * 0.45f));
            const int taps = quality.softest ? 12 : 8;
            float s = 0.0f;
            for (int k = 0; k < taps; ++k) s += clamp01 (1.0f + (at (x + (ox[k] * ct - oy[k] * st) * spread, y + (ox[k] * st + oy[k] * ct) * spread) - z + bias) * 9.0f);      // (a slope, not a step: no stripes where the light grazes)
            return s / (float) taps;
        }

        /** How much of the light from all round reaches each vertex, from so many directions. */
        void hideFromSky (int views)
        {
            static constexpr int size = 190; static constexpr float half = 4.3f;
            const V3 middle { -0.4f, 1.3f, 0.0f };
            Face unused; const Mesh plain = build (pose, unused, 0.42f);         // (what hides need not be as fine as what is hidden)
            std::vector<float> got (mesh.v.size(), 0.0f), could (mesh.v.size(), 0.0f), hidden; std::vector<V3> at (plain.v.size());
            for (int k = 0; k < views && ! stopped(); ++k)
            {
                const float y = 1.0f - 1.55f * ((float) k + 0.5f) / (float) views, r = std::sqrt (std::max (0.0f, 1.0f - y * y)), a = (float) k * 2.39996323f;
                const V3 to { r * std::cos (a), y, r * std::sin (a) }, along = -to, rt = unit (cross (along, V3 { 0.013f, 1, 0.007f })), up = cross (rt, along);
                hidden.assign ((size_t) (size * size), 1.0e9f);
                auto from = [&] (V3 p) { const V3 d = p - middle; return V3 { (dot (d, rt) / half * 0.5f + 0.5f) * size, (dot (d, up) / half * 0.5f + 0.5f) * size, dot (d, along) }; };
                for (size_t i = 0; i < at.size(); ++i) at[i] = from (plain.v[i].p);
                for (auto& t : plain.t)
                {
                    const float x[3] { at[t.a].x, at[t.b].x, at[t.c].x }, yy[3] { at[t.a].y, at[t.b].y, at[t.c].y };
                    fill (x, yy, size, [&] (int px, int py, float p, float q, float s) { auto& f = hidden[(size_t) (py * size + px)]; f = std::min (f, p * at[t.a].z + q * at[t.b].z + s * at[t.c].z); });
                }
                for (size_t i = 0; i < mesh.v.size(); ++i)
                {
                    const float facing = dot (mesh.v[i].n, to);
                    if (facing <= 0.02f) continue;
                    const float share = facing * (to.y < 0 ? 0.45f : 1.0f);
                    could[i] += share;
                    const V3 q = from (mesh.v[i].p + mesh.v[i].n * 0.05f); const int px = (int) q.x, py = (int) q.y;
                    const float f = px < 0 || py < 0 || px >= size || py >= size ? 1.0e9f : hidden[(size_t) (py * size + px)];
                    got[i] += share * clamp01 (1.0f + (f - q.z + 0.09f) * 8.0f);
                }
            }
            for (size_t i = 0; i < mesh.v.size(); ++i) mesh.v[i].ao = could[i] > 0 ? 0.10f + 0.90f * clamp01 (got[i] / could[i]) : 0.8f;
        }

        /** What is inside it, as it would look through clear skin: soft balls laid one over the other from the back. */
        void drawInside (Box box)
        {
            insideStep = 2 * quality.over;
            insideW = (box.x1 - box.x0) / insideStep + 2; insideH = (box.y1 - box.y0) / insideStep + 2;
            inside.assign ((size_t) (insideW * insideH), {});
            std::vector<size_t> order (organs.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return dot (organs[a].p - eye, forward) > dot (organs[b].p - eye, forward); });
            static const V3 gold = hue (0xf2b84a), amber = hue (0xb8641e), green = hue (0x7f9c35), dark = hue (0x3d5a1e), flesh = hue (0xd9785a), pale = hue (0xffe6c4);
            for (auto i : order)
            {
                const auto& o = organs[i];
                const auto s = toScreen (o.p);
                const float r = o.r * scale * s.iw / (float) insideStep, x = (s.x - (float) box.x0) / (float) insideStep, y = (s.y - (float) box.y0) / (float) insideStep, soft = o.kind == 1 ? 0.55f : 0.22f;
                const V3 a = o.kind == 0 ? mix (amber, gold, 0.35f + 0.65f * o.shade) : o.kind == 1 ? mix (dark, green, o.shade) : o.kind == 2 ? flesh : pale, edge = o.kind == 0 ? amber : a * 0.6f;
                for (int j = std::max (0, (int) (y - r - 1)); j <= std::min (insideH - 1, (int) (y + r + 1)); ++j)
                    for (int k = std::max (0, (int) (x - r - 1)); k <= std::min (insideW - 1, (int) (x + r + 1)); ++k)
                    {
                        const float dx = ((float) k - x) / r, dy = ((float) j - y) / r, d = std::sqrt (dx * dx + dy * dy), cover = smooth (1.0f, 1.0f - soft, d) * (o.kind == 1 ? 0.60f : 0.88f);
                        if (cover <= 0.0f) continue;
                        const float shine = o.kind == 1 ? 0.0f : smooth (0.42f, 0.05f, std::sqrt ((dx + 0.35f) * (dx + 0.35f) + (dy + 0.40f) * (dy + 0.40f)));
                        V3 c = mix (a, edge, smooth (0.35f, 1.0f, d)) * (0.95f - 0.30f * dy) + V3 { 1, 0.95f, 0.8f } * (0.55f * shine);
                        auto& q = inside[(size_t) (j * insideW + k)];
                        q.c = mix (q.c, c, cover); q.a = q.a + (1.0f - q.a) * cover;
                    }
            }
        }
        Seen seenAt (float px, float py, Box box) const noexcept
        {
            const float x = (px - (float) box.x0) / (float) insideStep, y = (py - (float) box.y0) / (float) insideStep;
            const int i = std::min (insideW - 2, std::max (0, (int) x)), j = std::min (insideH - 2, std::max (0, (int) y)); const float a = clamp01 (x - (float) i), b = clamp01 (y - (float) j);
            const Seen* p = &inside[(size_t) (j * insideW + i)];
            return { mix (mix (p[0].c, p[1].c, a), mix (p[insideW].c, p[insideW + 1].c, a), b), mix (mix (p[0].a, p[1].a, a), mix (p[insideW].a, p[insideW + 1].a, a), b) };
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
            float deep = 0.0f;
            const float cast = 1.0f - lit ({ p.x, 0.0f, p.z }, 0.05f, deep, 0.0f);
            const float edge = smooth (4.3f, 3.3f, length (V3 { p.x + 0.4f, 0.0f, p.z }));
            return clamp01 (1.0f - (1.0f - 0.94f * near) * (1.0f - (look.light ? 0.34f : 0.58f) * cast)) * edge;
        }

        //==============================================================================
        static V3 blend (V3 a, V3 b, float t) noexcept { return mix (a, b, clamp01 (t)); }

        V3 shade (std::uint32_t id, float px, float py, const Look& look, float& glow, Box box) const noexcept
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
            const V3 p = va.p * l0 + vb.p * l1 + vc.p * l2, rest = va.rest * l0 + vb.rest * l1 + vc.rest * l2; V3 n = unit (va.n * l0 + vb.n * l1 + vc.n * l2);
            const float u = va.u * l0 + vb.u * l1 + vc.u * l2, v = va.v * l0 + vb.v * l1 + vc.v * l2; float hide = va.ao * l0 + vb.ao * l1 + vc.ao * l2;
            const V3 toEye = unit (eye - p), smoothN = n;
            const float dry = smooth (0.0f, 1.0f, pose.dry);
            if (t.mat == Mat::eye) return shadeEye (t.index, rest, n, toEye, look);

            static const V3 honey = hue (0xec9a58), caramel = hue (0xbf5d2c), cream = hue (0xf8c795), rose = hue (0xe8605a), berry = hue (0xb0403c), ink = hue (0x1c1210), shell = hue (0xfff0d6), husk = hue (0xd59b60);
            V3 colour; float rough = 0.34f, wet = mix (1.0f, 0.22f, dry), thin = mix (0.8f, 0.3f, dry), hollow = 1.0f;
            glow = 0.0f;

            // ---- the skin's own detail
            const std::shared_ptr<const Relief>* map = nullptr;
            if (skins != nullptr) map = t.mat == Mat::skin ? skins->trunk : t.mat == Mat::head ? skins->head : t.mat == Mat::leg ? skins->leg : nullptr;
            if (map != nullptr && map[0] != nullptr && map[1] != nullptr)
            {
                const float turn = t.mat == Mat::leg ? 0.137f * (float) t.index : 0.0f;                       // (no two legs show the same side of it)
                const auto q = Relief::between (*map[0], *map[1], dry, u + turn, v);
                // how the surface's coordinates run across this triangle
                const float du1 = vb.u - va.u, dv1 = vb.v - va.v, du2 = vc.u - va.u, dv2 = vc.v - va.v, det = du1 * dv2 - du2 * dv1;
                if (std::abs (det) > 1.0e-12f)
                {
                    const V3 e1 = vb.p - va.p, e2 = vc.p - va.p; const float k = 1.0f / det;
                    n = leaned (n, (e1 * dv2 - e2 * dv1) * k, (e2 * du1 - e1 * du2) * k, q.hu, q.hv);
                }
                colour = q.colour; hollow = q.hollow; rough = mix (0.46f, 0.26f, q.gloss) + 0.22f * dry; wet *= 0.45f + 0.55f * q.gloss; thin *= q.thin;
            }
            else switch (t.mat)
            {
                case Mat::snout: colour = blend (mix (honey, rose, 0.38f), mix (rose, cream, 0.30f), smooth (0.30f, 0.70f, v)); colour = blend (colour, berry, 0.80f * smooth (0.84f, 1.0f, v)); colour = colour * (0.90f + 0.20f * noise (rest * 9.0f)); break;
                case Mat::flap:  colour = blend (mix (rose, berry, 0.20f), mix (cream, rose, 0.45f), smooth (0.05f, 0.75f, v)); colour = blend (colour, rose, 0.25f * smooth (0.20f, 0.02f, std::abs (rest.y))); thin = 1.0f; break;
                case Mat::feeler: colour = blend (mix (honey, rose, 0.40f), cream, smooth (0.2f, 1.0f, v)); thin = 1.0f; break;
                case Mat::mouth: colour = mix (berry, ink, 0.55f) * 0.5f; wet = 0.6f; thin = 0.0f; break;
                case Mat::claw:
                    // amber at the root, clear as horn to the tip, with a dark line where it leaves the foot
                    colour = blend (mix (caramel, berry, 0.25f) * 0.9f, shell, smooth (0.04f, 0.55f, v)); colour = blend (colour, berry * 0.55f, 0.65f * smooth (0.10f, 0.02f, v)); rough = 0.16f; wet = 1.25f; thin = 1.4f; break;
                default: colour = honey; break;
            }
            if (map == nullptr && t.mat != Mat::claw && t.mat != Mat::mouth) { colour = blend (colour, mix (husk, colour, 0.35f), 0.65f * dry); rough += 0.2f * dry; }
            const float ne = std::max (0.0f, dot (n, toEye)), flat = std::max (0.0f, dot (smoothN, toEye));

            // ---- what is inside, through the skin: clearest where you look straight in, and where the skin is thin
            if (t.mat == Mat::skin || t.mat == Mat::head)
            {
                const Seen in = seenAt (px, py, box);
                const float clear = in.a * smooth (0.25f, 0.95f, flat) * (0.80f - 0.66f * dry) * (0.55f + 0.45f * thin) * (t.mat == Mat::head ? 0.75f : 1.0f);
                colour = mix (colour, mix (in.c, colour * in.c * 1.7f, 0.35f), clamp01 (clear));
                if (t.mat == Mat::skin)
                {
                    const float belly = smooth (0.06f, 0.26f, rest.x) * smooth (0.92f, 0.68f, rest.x) * smooth (0.30f, 0.95f, flat) * smooth (0.80f, 0.10f, rest.y);
                    glow = belly * (0.30f + 0.70f * in.a) * (0.45f + 0.55f * flat * flat);
                }
            }
            // ---- shut, an eye is a line of lashes, asleep and content
            if (t.mat == Mat::head && pose.shut > 0.3f)
                for (float side : { -1.0f, 1.0f })
                {
                    const V3 q = unit (rest), e = Face::eye (side), across = unit (cross (V3 { 0, 1, 0 }, e)), over = cross (e, across);
                    const float x = dot (q, across), y = dot (q, over);
                    if (dot (q, e) < 0.78f || std::abs (x) > 0.31f) continue;
                    const float curve = y - (2.1f * x * x - 0.055f), thick = 0.024f * std::sqrt (std::max (0.0f, 1.0f - (x / 0.262f) * (x / 0.262f))), shown = smooth (0.5f, 0.9f, pose.shut);
                    float dark = smooth (thick + 0.006f, thick - 0.006f, std::abs (curve) / std::sqrt (1.0f + 17.6f * x * x)) * (thick > 0.0f ? 1.0f : 0.0f);
                    // small lashes, longest at the outer end
                    for (int k = -4; k <= 4; ++k)
                    {
                        const float rx = 0.050f * (float) k, lean = 0.42f * (float) k / 4.0f, ry = 2.1f * rx * rx - 0.055f, l = 0.058f + 0.020f * std::abs ((float) k) / 4.0f, s = clamp01 ((ry - y) / l), cx = rx + lean * l * s;
                        if (y < ry + 0.004f && y > ry - l) dark = std::max (dark, smooth (0.0105f * (1.0f - 0.75f * s) + 0.003f, 0.0105f * (1.0f - 0.75f * s) - 0.003f, std::abs (x - cx)));
                    }
                    colour = blend (colour, ink, 0.95f * dark * shown);
                    // and a soft shade where the lid lies over the ball
                    colour = colour * (1.0f - 0.16f * shown * std::exp (-std::pow ((curve - 0.055f) / 0.05f, 2.0f)) * smooth (0.28f, 0.18f, std::abs (x)));
                }

            // ---- the light
            const V3 L = light.toLamp;
            const float nl = dot (n, L), soften = hash ((int) px, (int) py, 5) * 6.2832f;
            float deep = 0.0f;
            const float seen = lit (p + smoothN * 0.10f, 0.07f, deep, quality.softest ? soften : 0.4f), shadow = seen * smooth (-0.10f, 0.12f, dot (smoothN, L));
            hide *= mix (0.42f, 1.0f, smooth (0.05f, 0.62f, hollow));
            const float open = hide * hide * 0.65f + hide * 0.35f;
            // on skin the lamp's light goes on a little past the edge, and the red of it farthest
            const V3 wrap { 0.10f + 0.42f * thin, 0.08f + 0.20f * thin, 0.06f + 0.12f * thin };
            auto round = [nl] (float past) { const float k = std::max (0.0f, (nl + past) / (1.0f + past)); return k * (0.35f + 0.65f * k); };
            const V3 lampShare { round (wrap.x) * mix (0.10f * thin, 1.0f, std::sqrt (shadow)), round (wrap.y) * mix (0.04f * thin, 1.0f, shadow), round (wrap.z) * mix (0.02f * thin, 1.0f, shadow * (0.5f + 0.5f * shadow)) };
            V3 lightIn = light.lamp * lampShare * (0.55f + 0.45f * clamp01 (hollow * 1.6f));
            lightIn = lightIn + mix (light.ground, light.sky, 0.5f + 0.5f * n.y) * (0.98f * open);
            lightIn = lightIn + light.rim * (std::max (0.0f, dot (n, light.toRim)) * 0.42f * open);
            V3 total = colour * lightIn;
            // through it: what the lamp sends in at the far side comes out here, redder the deeper it went
            const V3 through { std::exp (-0.85f * deep), std::exp (-2.3f * deep), std::exp (-4.2f * deep) };
            const float away = clamp01 (0.55f - 0.75f * dot (smoothN, L));
            total = total + colour * through * light.lamp * (0.62f * thin * away);
            const float edge = std::pow (1.0f - flat, 2.6f) * smooth (0.0f, 0.16f, flat);
            total = total + (mix (colour, V3 { 1, 1, 1 }, 0.30f) * light.rim) * (edge * 0.66f * thin * open * (0.40f + 0.60f * std::max (0.0f, dot (n, light.toRim) * 0.5f + 0.5f)));

            // ---- the wet: the lamp's own spark, and the windows
            const V3 H = unit (L + toEye);
            const float nh = std::max (0.0f, dot (n, H)), a2 = std::pow (rough, 4.0f), d = nh * nh * (a2 - 1.0f) + 1.0f, fres = 0.028f + 0.972f * std::pow (std::min (0.88f, 1.0f - ne), 5.0f);
            total = total + light.lamp * (std::min (2.6f, a2 / (pi * d * d) * 0.012f / std::max (0.15f, nl * 0.5f + ne * 0.5f)) * std::max (0.0f, nl) * shadow * wet * smooth (0.02f, 0.22f, ne));
            const V3 R = n * (2.0f * dot (n, toEye)) - toEye;
            total = total + light.mirrored (R, clamp01 (rough * 1.15f)) * (fres * wet * open * 1.05f);
            // a film of water over it all, smoother than the skin
            if (dry < 0.98f && t.mat != Mat::mouth)
            {
                const V3 m = unit (smoothN * 0.62f + n * 0.38f), Q = m * (2.0f * dot (m, toEye)) - toEye;
                const float g = 0.022f + 0.978f * std::pow (std::min (0.86f, 1.0f - std::max (0.0f, dot (m, toEye))), 5.0f);
                total = total + light.mirrored (Q, 0.10f) * (g * (1.0f - dry) * open * 0.80f * (0.6f + 0.4f * hollow));
            }
            return total;
        }

        /** An eye: a clear ball over an iris that lies deeper in it, with the windows and the moss on its front. */
        V3 shadeEye (int which, V3 rest, V3 n, V3 toEye, const Look& look) const noexcept
        {
            const auto& x = face.eyes[which];
            const V3 q = unit (rest);                                                   // on the ball: x out of the head, y up, z along it
            const V3 from { dot (toEye, x.cx), dot (toEye, x.cy), dot (toEye, x.cz) };
            const float ne = std::max (0.0f, dot (n, toEye));
            // the iris lies a third of the ball down: looked at from the side it slides
            const float slide = 0.26f / std::max (0.35f, from.x);
            const float iy = q.y - from.y * slide * 0.75f, iz = q.z - from.z * slide * 0.75f, r = std::sqrt (iy * iy + iz * iz), a = std::atan2 (iy, iz);
            static const V3 night = hue (0x0b0706), umber = hue (0x3a1a0d), amber = hue (0xb4602a), gold = hue (0xf0b45c);
            const float thread = fbm ({ std::cos (a) * 9.0f + 20.0f, std::sin (a) * 9.0f + 20.0f, r * 2.2f }, 3), fine_ = noise ({ std::cos (a) * 34.0f + 40.0f, std::sin (a) * 34.0f + 40.0f, r * 5.0f });
            const float low = smooth (0.25f, -0.75f, iy);                                 // light falls in from above and gathers below
            V3 iris = mix (umber, amber, clamp01 (0.15f + 0.75f * low * (0.55f + 0.9f * (thread - 0.35f))));
            iris = mix (iris, gold, 0.55f * low * low * smooth (0.45f, 0.80f, 0.6f * thread + 0.4f * fine_) * smooth (0.42f, 0.70f, r));
            V3 c = mix (night, iris, smooth (0.53f, 0.63f, r + 0.03f * (thread - 0.5f)));      // the pupil, large and round
            c = mix (c, night, smooth (0.80f, 0.97f, r));                                  // the dark ring round the iris
            c = c * (0.50f + 1.15f * low) * (look.light ? 1.15f : 1.0f);
            // the front: the moss below, the sky, the window with its panes, and one small round light
            const V3 R = n * (2.0f * dot (n, toEye)) - toEye;
            const float fres = 0.045f + 0.955f * std::pow (std::min (0.92f, 1.0f - ne), 4.2f);
            const V3 mirror = light.mirrored (R, 0.015f);
            c = c + mirror * (fres * 0.66f);
            const float toWindow = dot (R, light.window);
            if (toWindow > 0.2f)
            {
                const float wx = dot (R, light.windowAcross) / toWindow, wy = dot (R, light.windowUp) / toWindow;
                const float box = smooth (0.47f, 0.43f, std::abs (wx)) * smooth (0.60f, 0.56f, std::abs (wy)), bars = 1.0f - std::max (smooth (0.040f, 0.022f, std::abs (wx)), smooth (0.040f, 0.022f, std::abs (wy - 0.05f)));
                c = mix (c, V3 { 1.75f, 1.75f, 1.72f }, box * bars * 0.96f);
            }
            const float sx_ = dot (n, right), sy_ = dot (n, upward);
            const float small = smooth (0.130f, 0.070f, std::sqrt ((sx_ - 0.36f) * (sx_ - 0.36f) + (sy_ + 0.34f) * (sy_ + 0.34f)));
            c = mix (c, V3 { 1.25f, 1.20f, 1.10f }, small * 0.72f);
            const float rim = smooth (-0.35f, -0.80f, sy_) * std::pow (1.0f - ne, 1.6f);
            c = c + look.ground * (rim * 1.1f);
            // the lid's shade over the top of it
            c = c * (1.0f - 0.55f * smooth (0.45f, 1.0f, q.y) * (1.0f - small));
            return c;
        }
    };
}

#include "MilnesiumGround.h"
