#pragma once

#include "SquillaModel.h"
#include <atomic>

/*  Draws Squilla's animal: a small renderer of its own, in standard C++, that turns the mesh into a picture on the
    processor. (No graphics-card code: the picture is the same on every machine, a test can read it back, and nothing
    here can stop the app's own drawing.)

    How a picture is made:
      1. every triangle is drawn into a buffer that keeps, for four points in each pixel, the nearest triangle and how
         near it is. Setae are cut into hairs here, so they have real gaps;
      2. each pixel is coloured once for each different surface its four points show, so edges are smooth and the cost
         stays that of one point a pixel;
      3. a surface's colour comes from its pattern (made from its own coordinates), a warm light above, the water's
         light from all round, a cool light from behind, what it would mirror, and how much of the sky the rest of the
         body hides from it (worked out once for the mesh, from sixty-odd directions);
      4. beside the colour each pixel keeps which part it belongs to, and how strongly that part can glow: the panel
         lights parts and finds what is under the pointer from those two without drawing the animal again. */

namespace tonkori::fx::squilla3d
{
    /** A colour from its usual 0xRRGGBB, as light. */
    inline V3 hue (std::uint32_t rgb) noexcept
    {
        auto lin = [] (float c) { return c <= 0.04045f ? c / 12.92f : std::pow ((c + 0.055f) / 1.055f, 2.4f); };
        return { lin ((float) ((rgb >> 16) & 255) / 255.0f), lin ((float) ((rgb >> 8) & 255) / 255.0f), lin ((float) (rgb & 255) / 255.0f) };
    }

    inline float hash (int x, int y, int z) noexcept
    {
        auto h = (std::uint32_t) x * 374761393u + (std::uint32_t) y * 668265263u + (std::uint32_t) z * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
    }
    /** Smooth noise in space, 0 to 1. */
    inline float noise (V3 p) noexcept
    {
        const float fx = std::floor (p.x), fy = std::floor (p.y), fz = std::floor (p.z);
        const int x = (int) fx, y = (int) fy, z = (int) fz;
        float a = p.x - fx, b = p.y - fy, c = p.z - fz;
        a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); c = c * c * (3 - 2 * c);
        auto h = [&] (int i, int j, int k) { return hash (x + i, y + j, z + k); };
        return mix (mix (mix (h (0, 0, 0), h (1, 0, 0), a), mix (h (0, 1, 0), h (1, 1, 0), a), b),
                    mix (mix (h (0, 0, 1), h (1, 0, 1), a), mix (h (0, 1, 1), h (1, 1, 1), a), b), c);
    }

    /** Two octaves of it, the second turned so the grid does not show. */
    inline float cloud (V3 p) noexcept
    {
        return 0.62f * noise (p) + 0.38f * noise ({ 1.63f * p.x + 1.21f * p.y + 0.31f * p.z + 5.1f, -1.18f * p.x + 1.58f * p.y + 0.52f * p.z + 2.7f, 0.12f * p.x - 0.62f * p.y + 1.97f * p.z + 8.3f });
    }

    struct View
    {
        float yaw = -0.62f;             // radians: 0 looks at the animal's left side, negative goes round to its face
        float pitch = 0.30f;            // from above
        float distance = 15.5f;
        V3 target { -0.55f, 1.75f, 0.0f };
        float zoom = 3.0f;             // the lens: larger is narrower
        float shiftX = 0.0f, shiftY = 0.0f;     // moves the picture, in half heights
    };

    /** Where the eye is and what it sees, for a picture this size. */
    struct Camera
    {
        View view;
        int w = 0, h = 0;
        V3 eye, forward, right, upward;
        float scale = 1, midX = 0, midY = 0;

        Camera() = default;
        Camera (const View& v, int width, int height) : view (v), w (width), h (height)
        {
            const float cy = std::cos (v.yaw), sy = std::sin (v.yaw), cp = std::cos (v.pitch), sp = std::sin (v.pitch);
            const V3 away = V3 { -sy * cp, sp, -cy * cp };                   // from the animal to the eye
            eye = v.target + away * v.distance;
            forward = -away;
            right = unit (cross (forward, V3 { 0, 1, 0 }));
            upward = cross (right, forward);
            scale = v.zoom * (float) h * 0.5f;
            midX = (float) w * 0.5f + v.shiftX * (float) h * 0.5f; midY = (float) h * 0.5f + v.shiftY * (float) h * 0.5f;
        }
        struct Spot { float x, y, iw; };
        Spot toScreen (V3 p) const noexcept
        {
            const V3 d = p - eye;
            const float z = dot (d, forward), iw = z > 0.05f ? 1.0f / z : 0.0f;
            return { midX + dot (d, right) * scale * iw, midY - dot (d, upward) * scale * iw, iw };
        }
    };

    struct Look
    {
        V3 waterHigh = hue (0x1d5f74), waterLow = hue (0x061a24), sand = hue (0x9a8a6c);
        bool light = false;             // a light colour scheme: the animal on a pale ground
        float depth = 0.0f;             // 0 at the surface, 1 at a hundred metres
    };

    /** What a pixel can light up as. */
    enum Glow : std::uint8_t { glowNone = 0, glowSaddle, glowClub, glowScales, glowCarapace, glowTelson, glowEyes, glowBand0 /* to 11 */ , glowBandLast = glowBand0 + 11, glows };

    /** One picture: colour (light already turned into 8-bit, with how much of the pixel is covered), the part and the glow. */
    struct Picture
    {
        int w = 0, h = 0;
        std::vector<std::uint32_t> argb;            // premultiplied
        std::vector<std::uint8_t> part, glow, glowAmount;
        std::vector<float> near;                    // one over the distance, four points a pixel; 0: nothing there
        void size (int width, int height)
        {
            w = width; h = height;
            const auto n = (size_t) (w * h);
            argb.assign (n, 0); part.assign (n, 0); glow.assign (n, 0); glowAmount.assign (n, 0); near.assign (n * 4, 0.0f);
        }
    };

    struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool empty() const noexcept { return x1 <= x0 || y1 <= y0; } };

    //==============================================================================
    class Renderer : public Camera
    {
    public:
        const Mesh& mesh;
        const std::atomic<bool>* stop = nullptr;        // set while a picture is no longer wanted: what is being drawn is left unfinished
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
        explicit Renderer (const Mesh& m) : mesh (m), place (m.v.size()), normal (m.v.size()), screen (m.v.size()) {}

        /** The camera for a picture this size. */
        void setView (const View& v, int width, int height)
        {
            static_cast<Camera&> (*this) = Camera (v, width, height);
        }

        void setPose (const Pose& p, unsigned piecesWanted)
        {
            const auto x = pose (p);
            for (int k = 0; k < pieces; ++k)
                if (piecesWanted & (1u << k))
                    for (auto i = mesh.firstVert[(size_t) k]; i < mesh.firstVert[(size_t) k + 1]; ++i)
                    {
                        place[i] = k == body ? mesh.v[i].p : x[(size_t) k].point (mesh.v[i].p);
                        normal[i] = k == body ? mesh.v[i].n : x[(size_t) k].dir (mesh.v[i].n);
                    }
        }
        /** The vertices on the screen, for the pieces placed since the view changed. */
        void project (unsigned piecesWanted)
        {
            for (int k = 0; k < pieces; ++k)
                if (piecesWanted & (1u << k))
                    for (auto i = mesh.firstVert[(size_t) k]; i < mesh.firstVert[(size_t) k + 1]; ++i) screen[i] = toScreen (place[i]);
        }
        /** The pixels these pieces can touch. */
        Box extent (unsigned piecesWanted) const
        {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (int k = 0; k < pieces; ++k)
                if (piecesWanted & (1u << k))
                    for (auto i = mesh.firstVert[(size_t) k]; i < mesh.firstVert[(size_t) k + 1]; ++i)
                    {
                        x0 = std::min (x0, screen[i].x); x1 = std::max (x1, screen[i].x);
                        y0 = std::min (y0, screen[i].y); y1 = std::max (y1, screen[i].y);
                    }
            return { std::max (0, (int) x0 - 1), std::max (0, (int) y0 - 1), std::min (w, (int) x1 + 2), std::min (h, (int) y1 + 2) };
        }

        //==============================================================================
        /** The light above, seen as a picture of how far it reaches: what hides from it is in shadow. */
        struct ShadowMap
        {
            static constexpr int size = 1024;
            std::vector<float> far;                     // how far along the light each place is lit
            V3 right, up, along;
            static constexpr float half = 7.4f;         // units covered either way
            V3 middle { -0.6f, 1.4f, 0 };
            void aim (V3 toLight) { along = -unit (toLight); right = unit (cross (along, V3 { 0, 1, 0.001f })); up = cross (right, along); far.assign ((size_t) (size * size), 1.0e9f); }
            /** 0 in shadow to 1 lit, softened over `spread` texels. */
            float lit (V3 p, float bias, float spread, float turn = 0.0f) const noexcept
            {
                const V3 d = p - middle;
                const float x = (dot (d, right) / half * 0.5f + 0.5f) * size, y = (dot (d, up) / half * 0.5f + 0.5f) * size, z = dot (d, along) - bias;
                static constexpr float ox[8] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f }, oy[8] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f };
                float s = 0;
                const float c = std::cos (turn) * spread, q = std::sin (turn) * spread;
                for (int k = 0; k < 8; ++k)
                {
                    const int i = (int) (x + ox[k] * c - oy[k] * q), j = (int) (y + ox[k] * q + oy[k] * c);
                    s += i < 0 || j < 0 || i >= size || j >= size || far[(size_t) (j * size + i)] > z ? 1.0f : 0.0f;
                }
                return s * 0.125f;
            }
        };

        void drawShadow (ShadowMap& m, unsigned piecesWanted, V3 toLight)
        {
            m.aim (toLight);
            forTriangles (piecesWanted, [&] (const Tri& t)
            {
                float x[3], y[3], z[3];
                const std::uint32_t id[3] { t.a, t.b, t.c };
                for (int k = 0; k < 3; ++k)
                {
                    const V3 d = place[id[k]] - m.middle;
                    x[k] = (dot (d, m.right) / m.half * 0.5f + 0.5f) * m.size; y[k] = (dot (d, m.up) / m.half * 0.5f + 0.5f) * m.size; z[k] = dot (d, m.along);
                }
                fill (x, y, 0, 0, m.size, m.size, [&] (int px, int py, float a, float b, float c)
                {
                    auto& f = m.far[(size_t) (py * m.size + px)];
                    f = std::min (f, a * z[0] + b * z[1] + c * z[2]);
                });
            });
        }

        /** How much of the light from all round reaches each vertex: the animal seen from many directions, and how
            often each vertex was in view. Done once for a mesh, in the pose it was made in. */
        static void hideFromSky (Mesh& m)
        {
            static constexpr int views = 72, size = 220;
            static constexpr float half = 7.2f;
            const V3 middle { -0.6f, 1.5f, 0 };
            std::vector<float> got (m.v.size(), 0.0f), could (m.v.size(), 0.0f), far;
            for (int k = 0; k < views; ++k)
            {
                const float y = 1.0f - 1.86f * ((float) k + 0.5f) / (float) views, r = std::sqrt (std::max (0.0f, 1.0f - y * y)), a = (float) k * 2.39996323f;
                const V3 to { r * std::cos (a), y, r * std::sin (a) }, along = -to, right = unit (cross (along, V3 { 0.013f, 1, 0.007f })), up = cross (right, along);
                far.assign ((size_t) (size * size), 1.0e9f);
                std::vector<V3> at (m.v.size());
                for (size_t i = 0; i < m.v.size(); ++i)
                {
                    const V3 d = m.v[i].p - middle;
                    at[i] = { (dot (d, right) / half * 0.5f + 0.5f) * size, (dot (d, up) / half * 0.5f + 0.5f) * size, dot (d, along) };
                }
                for (auto& t : m.t)
                {
                    if (t.mat == Mat::fringe || t.mat == Mat::feeler) continue;
                    const float x[3] { at[t.a].x, at[t.b].x, at[t.c].x }, yy[3] { at[t.a].y, at[t.b].y, at[t.c].y }, z[3] { at[t.a].z, at[t.b].z, at[t.c].z };
                    fill (x, yy, 0, 0, size, size, [&] (int px, int py, float p, float q, float s)
                    {
                        auto& f = far[(size_t) (py * size + px)];
                        f = std::min (f, p * z[0] + q * z[1] + s * z[2]);
                    });
                }
                // the sand hides the sky from below, and gives a little back
                for (size_t i = 0; i < m.v.size(); ++i)
                {
                    const float facing = dot (m.v[i].n, to);
                    if (facing <= 0.02f) continue;
                    could[i] += facing;
                    const int px = (int) at[i].x, py = (int) at[i].y;
                    const bool seen = px < 0 || py < 0 || px >= size || py >= size || far[(size_t) (py * size + px)] > at[i].z - 0.11f;
                    if (seen) got[i] += facing * (to.y < 0 ? 0.55f : 1.0f);
                }
            }
            for (size_t i = 0; i < m.v.size(); ++i) m.v[i].ao = could[i] > 0 ? clamp01 (got[i] / could[i]) : 1.0f;
        }

        //==============================================================================
        /** Draws these pieces into the picture, inside the box. With `behind`, what is nearer there hides them, and
            only they are drawn, on nothing; without it the water and the sand are drawn too. */
        void draw (Picture& out, Box box, unsigned piecesWanted, const Look& look, const ShadowMap& shadow, const std::vector<float>* sandShade, const Picture* behind)
        {
            if (box.empty()) return;
            const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
            nearest.assign ((size_t) (bw * bh * 4), none);
            depth.assign ((size_t) (bw * bh * 4), 0.0f);
            static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
            std::uint32_t number = 0;
            forTriangles (piecesWanted, [&] (const Tri& t)
            {
                number = (std::uint32_t) (&t - mesh.t.data());
                const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
                if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) return;
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                const bool twoSided = t.mat == Mat::fringe || t.mat == Mat::saddle;
                if (area == 0.0f || (area > 0.0f && ! twoSided)) return;              // it faces away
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
                            if (iw <= depth[at]) continue;
                            if (behind != nullptr && iw <= behind->near[(size_t) ((y * w + x) * 4 + k)]) continue;
                            if (t.mat == Mat::fringe)
                            {
                                const float r = 1.0f / iw, q0 = l0 * a.iw * r, q1 = l1 * b.iw * r, q2 = l2 * c.iw * r;
                                if (! hair (q0 * mesh.v[t.a].u + q1 * mesh.v[t.b].u + q2 * mesh.v[t.c].u, q0 * mesh.v[t.a].v + q1 * mesh.v[t.b].v + q2 * mesh.v[t.c].v)) continue;
                            }
                            depth[at] = iw; nearest[at] = number;
                        }
            });

            // the water and the sand change slowly from pixel to pixel: worked out at every third one, and between them by weight
            const int gw = bw / step + 2;
            if (behind == nullptr)
            {
                distance.resize ((size_t) (gw * (bh / step + 2)));
                for (int j = 0; j < bh / step + 2 && ! stopped(); ++j)
                    for (int i = 0; i < gw; ++i) distance[(size_t) (j * gw + i)] = water ((float) (box.x0 + i * step) + 0.5f, (float) (box.y0 + j * step) + 0.5f, look, shadow, sandShade);
            }
            auto waterAt = [&] (int x, int y)
            {
                const int i = (x - box.x0) / step, j = (y - box.y0) / step;
                const float fx = (float) ((x - box.x0) - i * step) / (float) step, fy = (float) ((y - box.y0) - j * step) / (float) step;
                const V3 *a = &distance[(size_t) (j * gw + i)], *b = a + gw;
                return mix (mix (a[0], a[1], fx), mix (b[0], b[1], fx), fy);
            };

            for (int y = box.y0; y < box.y1 && ! stopped(); ++y)
                for (int x = box.x0; x < box.x1; ++x)
                {
                    const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4), px = (size_t) (y * w + x);
                    V3 sum; int covered = 0;
                    std::uint8_t part = 0, glow = 0; float amount = 0.0f;
                    unsigned done = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        if (done & (1u << k)) continue;
                        const auto id = nearest[at + (size_t) k];
                        if (id == none) continue;
                        // the points that show this surface: the same triangle, or its neighbour in the same material
                        int same = 0; float cx = 0, cy = 0;
                        for (int j = k; j < 4; ++j)
                        {
                            const auto o = nearest[at + (size_t) j];
                            if (o != none && (o == id || (mesh.t[o].mat == mesh.t[id].mat && mesh.t[o].part == mesh.t[id].part && std::abs (depth[at + (size_t) j] - depth[at + (size_t) k]) < 0.004f * depth[at + (size_t) k])))
                            {
                                done |= 1u << j; ++same; cx += sx[j]; cy += sy[j];
                            }
                        }
                        Shaded s = shade (id, (float) x + cx / (float) same, (float) y + cy / (float) same, look, shadow);
                        sum = sum + s.light * (float) same; covered += same;
                        if (part == 0 || same >= 2) { part = (std::uint8_t) mesh.t[id].part; glow = s.glow; amount = s.amount; }
                    }
                    if (behind == nullptr)
                    {
                        if (covered < 4)
                        {
                            sum = sum + waterAt (x, y) * ((float) (4 - covered) * (1.0f + 0.10f * (hash (x, y, 2) - 0.5f)));
                        }
                        out.argb[px] = pack (sum * 0.25f, 1.0f, x, y);
                    }
                    else out.argb[px] = covered == 0 ? 0u : pack (sum * (1.0f / (float) covered), (float) covered * 0.25f, x, y);
                    out.part[px] = part; out.glow[px] = glow; out.glowAmount[px] = (std::uint8_t) (clamp01 (amount * (float) covered * 0.25f) * 255.0f);
                    for (int k = 0; k < 4; ++k) out.near[px * 4 + (size_t) k] = depth[at + (size_t) k];
                }
        }

        /** The soft shade the animal lays on the sand, from how much of it stands close above each place. */
        std::vector<float> shadeOnSand (unsigned piecesWanted)
        {
            static constexpr int n = sandCells;
            std::vector<float> low ((size_t) (n * n), 9.0f), s ((size_t) (n * n), 0.0f), t = s;
            forTriangles (piecesWanted, [&] (const Tri& tri)
            {
                const std::uint32_t id[3] { tri.a, tri.b, tri.c };
                float x[3], y[3], z[3];
                for (int k = 0; k < 3; ++k) { x[k] = (place[id[k]].x + sandHalf + 0.6f) / (2 * sandHalf) * n; y[k] = (place[id[k]].z + sandHalf) / (2 * sandHalf) * n; z[k] = place[id[k]].y; }
                fill (x, y, 0, 0, n, n, [&] (int px, int py, float a, float b, float c) { auto& f = low[(size_t) (py * n + px)]; f = std::min (f, a * z[0] + b * z[1] + c * z[2]); });
            });
            for (size_t i = 0; i < s.size(); ++i) s[i] = low[i] < 8.0f ? std::exp (-std::max (0.0f, low[i]) * 0.75f) : 0.0f;
            for (int pass = 0; pass < 3; ++pass)            // three box blurs: near enough round
            {
                static constexpr int r = 5;
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += s[(size_t) (y * n + std::min (n - 1, std::max (0, x + k)))]; t[(size_t) (y * n + x)] = a / (2 * r + 1); }
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x) { float a = 0; for (int k = -r; k <= r; ++k) a += t[(size_t) (std::min (n - 1, std::max (0, y + k)) * n + x)]; s[(size_t) (y * n + x)] = a / (2 * r + 1); }
            }
            return s;
        }

        static constexpr V3 toLight { 0.36f, 0.84f, -0.42f };

    private:
        static constexpr std::uint32_t none = 0xffffffffu;
        static constexpr int sandCells = 160;
        static constexpr float sandHalf = 8.0f;
        std::vector<V3> place, normal;
        std::vector<Spot> screen;
        std::vector<std::uint32_t> nearest;
        std::vector<float> depth;
        std::vector<V3> distance;
        static constexpr int step = 3;

        template <typename Fn>
        void forTriangles (unsigned piecesWanted, Fn&& fn) const
        {
            for (int k = 0; k < pieces; ++k)
                if (piecesWanted & (1u << k))
                    for (auto i = mesh.firstTri[(size_t) k]; i < mesh.firstTri[(size_t) k + 1]; ++i) fn (mesh.t[i]);
        }

        /** Every pixel whose middle is in a triangle, with its three shares. */
        template <typename Fn>
        static void fill (const float* x, const float* y, int bx0, int by0, int bx1, int by1, Fn&& fn)
        {
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
            if (std::abs (area) < 1.0e-9f) return;
            const float inv = 1.0f / area;
            const int x0 = std::max (bx0, (int) std::floor (std::min ({ x[0], x[1], x[2] }))), x1 = std::min (bx1 - 1, (int) std::floor (std::max ({ x[0], x[1], x[2] })));
            const int y0 = std::max (by0, (int) std::floor (std::min ({ y[0], y[1], y[2] }))), y1 = std::min (by1 - 1, (int) std::floor (std::max ({ y[0], y[1], y[2] })));
            for (int j = y0; j <= y1; ++j)
                for (int i = x0; i <= x1; ++i)
                {
                    const float px = (float) i + 0.5f, py = (float) j + 0.5f;
                    const float a = ((x[2] - x[1]) * (py - y[1]) - (y[2] - y[1]) * (px - x[1])) * inv, b = ((x[0] - x[2]) * (py - y[2]) - (y[0] - y[2]) * (px - x[2])) * inv, c = 1.0f - a - b;
                    if (a >= 0 && b >= 0 && c >= 0) fn (i, j, a, b, c);
                }
        }

        /** Whether a place on a fringe is on a hair: tapering, each of its own length. */
        static bool hair (float u, float v) noexcept
        {
            const float f = u * 210.0f, k = std::floor (f), x = f - k - 0.5f;
            const float len = 0.72f + 0.28f * hash ((int) k, 7, 3);
            if (v > len) return false;
            return std::abs (x + 0.25f * (hash ((int) k, 1, 9) - 0.5f) * v) < 0.47f * (1.0f - 0.72f * v / len);
        }

        static V3 blend (V3 a, V3 b, float t) noexcept { return mix (a, b, clamp01 (t)); }

        struct Surface { V3 colour; float rough = 0.35f, shine = 0.5f, bump = 0.0f, bumpSize = 9.0f, thin = 0.0f, pearl = 0.0f; };
        struct Shaded { V3 light; std::uint8_t glow = 0; float amount = 0; };

        /** The pattern of each part, from its own coordinates (u round, v along) and its place on the animal at rest. */
        Surface surfaceOf (const Tri& t, float u, float v, V3 rest, V3 n, V3 toEye, std::uint8_t& glow, float& amount) const noexcept
        {
            static const V3 olive = hue (0x5f7a2c), moss = hue (0x3c6a35), emerald = hue (0x14796a), teal = hue (0x0e5f78), cream = hue (0xf0e2c4), maroon = hue (0x5a1a14),
                            vermilion = hue (0xe2401c), orange = hue (0xf07a22), scarlet = hue (0xd6261c), deepBlue = hue (0x1a3fb8), sky = hue (0x2fa3d8), pearlC = hue (0xf6ead2),
                            ink = hue (0x20120e), rose = hue (0xe89a8a), mint = hue (0xbfe0c8), gold = hue (0xd8b24a);
            Surface s;
            const float mottle = cloud (rest * 2.7f), fine = cloud (rest * 8.5f);
            switch (t.mat)
            {
                case Mat::shell:
                {
                    const float up = -std::cos (u * 2.0f * pi);                          // 1 on the back, -1 below
                    s.colour = mix (emerald, olive, smooth (0.25f, 0.95f, up + 0.25f * (mottle - 0.5f)));
                    s.colour = blend (s.colour, moss, 0.55f * smooth (0.45f, 0.75f, mottle));
                    s.colour = blend (s.colour, teal, 0.75f * smooth (0.42f, 0.02f, std::abs (up - 0.10f)));
                    // the rear edge of each plate: a dark line, then a bright rim
                    s.colour = blend (s.colour, maroon, 0.90f * smooth (0.76f, 0.83f, v) * smooth (0.905f, 0.88f, v));
                    s.colour = blend (s.colour, mix (orange, gold, 0.4f), 0.92f * smooth (0.885f, 0.915f, v));
                    // an eyespot low on each side of the first and fifth segments of the abdomen, and pale flecks along the flank
                    if (t.part == Part::abdomen)
                    {
                        const float side = std::abs (u - 0.5f) * 2.0f, dx = (side - 0.60f) / 0.085f, dy = (v - 0.48f) / 0.20f, d = std::sqrt (dx * dx + dy * dy);
                        if (t.index == 0 || t.index == 4)
                        {
                            s.colour = blend (s.colour, pearlC, smooth (1.25f, 1.10f, d));
                            s.colour = blend (s.colour, deepBlue, smooth (0.88f, 0.76f, d));
                            s.colour = blend (s.colour, ink, smooth (0.48f, 0.38f, d));
                        }
                        glow = (std::uint8_t) (glowBand0 + t.index * 2 + (v > 0.46f ? 1 : 0));
                        amount = smooth (-0.05f, 0.30f, up) * (0.35f + 0.65f * std::pow (0.5f + 0.5f * std::sin (v * 2.0f * pi * 2.0f - 0.5f * pi), 2.0f));
                    }
                    s.colour = blend (s.colour, mix (cream, rose, 0.35f), smooth (-0.42f, -0.62f, up));
                    s.rough = 0.30f; s.shine = 0.75f; s.bump = 0.13f; s.bumpSize = 13.0f; s.pearl = 0.55f;
                    break;
                }
                case Mat::carapace:
                {
                    const float side = u > 0.5f ? 1.0f - (u - 0.5f) * 4.0f : u * 4.0f - 1.0f, a = std::abs (side);        // 0 on the ridge, 1 at the rim
                    s.colour = mix (olive, moss, smooth (0.3f, 0.8f, mottle));
                    s.colour = blend (s.colour, emerald, 0.85f * smooth (0.30f, 0.62f, a));
                    // the leopard spots: pale, with a dark heart, on the front of the sides
                    const float where = smooth (0.44f, 0.60f, a + 0.10f * (mottle - 0.5f)) * smooth (0.93f, 0.70f, v);
                    if (where > 0.0f)
                    {
                        s.colour = blend (s.colour, mix (cream, mix (olive, emerald, 0.5f), 0.50f + 0.35f * (mottle - 0.5f)), 0.92f * where);
                        const float gx = rest.x * 4.5f, gy = (rest.y + std::abs (rest.z) * 0.35f) * 4.7f;
                        float d1 = 9.0f, size = 1.0f;
                        for (int j = -1; j <= 1; ++j)
                            for (int i = -1; i <= 1; ++i)
                            {
                                const int cx = (int) std::floor (gx) + i, cy = (int) std::floor (gy) + j;
                                const float px = (float) cx + 0.22f + 0.56f * hash (cx, cy, 5), py = (float) cy + 0.22f + 0.56f * hash (cx, cy, 6);
                                const float d = std::sqrt ((gx - px) * (gx - px) + (gy - py) * (gy - py));
                                const float r = 0.25f + 0.15f * hash (cx, cy, 8);
                                if (d - r < d1 - size) { d1 = d; size = r; }
                            }
                        const float d = d1 + 0.10f * (fine - 0.5f);
                        s.colour = blend (s.colour, cream, 0.90f * where * smooth (size + 0.20f, size + 0.07f, d));
                        s.colour = blend (s.colour, mix (ink, maroon, 0.35f), where * smooth (size, size * 0.80f, d));
                        s.colour = blend (s.colour, mix (orange, maroon, 0.45f), 0.65f * where * smooth (size * 0.50f, size * 0.28f, d));
                    }
                    s.colour = blend (s.colour, mix (orange, gold, 0.3f), 0.85f * smooth (0.945f, 0.985f, a));
                    s.colour = blend (s.colour, mix (orange, gold, 0.3f), 0.80f * smooth (0.93f, 0.965f, v));
                    s.rough = 0.24f; s.shine = 0.9f; s.bump = 0.05f; s.bumpSize = 7.0f; s.pearl = 0.6f;
                    glow = glowCarapace; amount = 0.25f + 0.75f * smooth (0.75f, 0.2f, a);
                    break;
                }
                case Mat::belly:
                    s.colour = mix (cream, rose, 0.45f + 0.3f * mottle) * 0.8f; s.rough = 0.6f; s.shine = 0.25f;
                    break;
                case Mat::leg:
                    s.colour = mix (vermilion, orange, 0.5f * smooth (0.3f, 0.8f, mottle) + 0.3f * v);
                    s.colour = blend (s.colour, cream, 0.75f * smooth (0.10f, 0.02f, v));
                    s.rough = 0.35f; s.shine = 0.6f; s.thin = 0.25f;
                    break;
                case Mat::merus:
                {
                    const float up = std::sin (u * 2.0f * pi);
                    s.colour = mix (emerald, olive, smooth (0.3f, 0.8f, mottle));
                    s.colour = blend (s.colour, teal, 0.6f * smooth (0.1f, 0.7f, std::abs (up)));
                    s.colour = blend (s.colour, vermilion, 0.92f * smooth (0.80f, 0.93f, v) + 0.35f * smooth (0.16f, 0.0f, v));
                    s.colour = blend (s.colour, mix (cream, sky, 0.4f), 0.30f * smooth (0.60f, 0.70f, fine) * smooth (0.75f, 0.4f, v));
                    s.rough = 0.26f; s.shine = 0.85f; s.bump = 0.05f; s.pearl = 0.6f;
                    break;
                }
                case Mat::saddle:
                    s.colour = mix (mix (pearlC, gold, 0.60f) * 0.36f, mix (gold, orange, 0.5f) * 0.42f, smooth (0.55f, 0.90f, v));
                    s.colour = blend (s.colour, s.colour * 0.72f, 0.6f * smooth (0.30f, 0.48f, std::abs (std::fmod (std::cos (u * 2.0f * pi) * v * 7.0f + 20.0f, 1.0f) - 0.5f)));
                    s.colour = blend (s.colour, mix (vermilion, maroon, 0.4f), smooth (0.90f, 0.97f, v));
                    s.rough = 0.24f; s.shine = 0.55f; s.pearl = 0.9f;
                    glow = glowSaddle; amount = smooth (0.98f, 0.70f, v);
                    break;
                case Mat::propodus:
                    s.colour = mix (scarlet, vermilion, mottle);
                    s.colour = blend (s.colour, mix (rose, orange, 0.5f), 0.55f * smooth (0.52f, 0.68f, fine));
                    s.rough = 0.25f; s.shine = 0.85f; s.pearl = 0.3f; s.thin = 0.12f;
                    glow = glowClub; amount = 0.30f * smooth (0.4f, 1.0f, v);
                    break;
                case Mat::club:
                {
                    // red at the root, orange, then the pale, hard nose with its fine striping
                    s.colour = mix (scarlet, orange, smooth (0.25f, 0.55f, v + 0.06f * (mottle - 0.5f)));
                    s.colour = blend (s.colour, mix (cream, orange, 0.18f), smooth (0.60f, 0.86f, v + 0.05f * (fine - 0.5f)));
                    s.colour = blend (s.colour, mix (orange, maroon, 0.3f), 0.35f * smooth (0.35f, 0.0f, std::abs (std::fmod (v * 26.0f, 1.0f) - 0.5f)) * smooth (0.58f, 0.75f, v));
                    s.rough = 0.17f; s.shine = 1.0f; s.pearl = 0.45f;
                    glow = glowClub; amount = 0.45f + 0.55f * smooth (0.4f, 0.8f, v);
                    break;
                }
                case Mat::dart:
                    s.colour = mix (scarlet, mix (rose, cream, 0.4f), smooth (0.45f, 1.0f, v)); s.rough = 0.2f; s.shine = 0.9f; s.thin = 0.2f;
                    glow = glowClub; amount = 0.35f;
                    break;
                case Mat::stalk:
                    s.colour = mix (sky, deepBlue, 0.35f * mottle); s.colour = blend (s.colour, rose, 0.65f * smooth (0.55f, 0.15f, v)); s.rough = 0.3f; s.shine = 0.7f; s.pearl = 0.4f;
                    break;
                case Mat::cornea:
                {
                    // the eye is a ball whose axis is the stalk: v 0 at the stalk, 1 at its crown; the band runs over the crown
                    const float th = u * 2.0f * pi, ph = v * pi, band = std::sin (ph) * std::sin (th), rise = -std::cos (ph);
                    s.colour = mix (hue (0x5fa085), hue (0x7f74b0), smooth (0.35f, 0.75f, mottle * 0.5f + 0.5f * (0.5f - 0.5f * rise)));
                    s.colour = blend (s.colour, mix (sky, rose, 0.45f) * 0.8f, 0.65f * smooth (-0.10f, -0.70f, rise));
                    // six rows across the middle
                    const float b6 = band / 0.17f;
                    if (std::abs (b6) < 1.0f)
                    {
                        const float row = std::abs (std::fmod ((b6 + 1.0f) * 3.0f, 1.0f) - 0.5f);
                        s.colour = blend (mix (gold, rose, 0.45f) * 0.85f, maroon, 0.80f * smooth (0.34f, 0.48f, row));
                    }
                    else s.colour = blend (s.colour, s.colour * 0.55f, 0.65f * smooth (0.28f, 0.46f, std::max (std::abs (std::fmod (u * 84.0f, 1.0f) - 0.5f), std::abs (std::fmod (v * 56.0f + 0.5f * std::fmod (std::floor (u * 84.0f), 2.0f), 1.0f) - 0.5f))));
                    s.rough = 0.11f; s.shine = 0.85f; s.pearl = 1.0f;
                    // the pupils: each half of the eye looks a little towards the band, so an eye seen from in front has three
                    const V3 across = bandAxis (t, n), alongBand = unit (cross (across, toEye));
                    const float tilt = std::abs (b6) < 1.0f ? 0.0f : (band > 0 ? -0.30f : 0.30f);
                    const V3 look1 = unit (n + across * tilt);
                    const float px1 = dot (look1, alongBand) / 0.115f, py1 = (dot (look1, across) - dot (toEye, across)) / (tilt == 0.0f ? 0.17f : 0.20f);
                    if (dot (n, toEye) > 0.5f)
                    {
                        const float d = std::sqrt (px1 * px1 + py1 * py1);
                        s.colour = blend (s.colour, s.colour * 0.45f, smooth (1.5f, 1.0f, d));
                        s.colour = blend (s.colour, hue (0x0c0810), smooth (1.02f, 0.86f, d));
                    }
                    glow = glowEyes; amount = 0.5f;
                    break;
                }
                case Mat::feeler:
                    s.colour = mix (scarlet, orange, v); s.rough = 0.4f; s.shine = 0.4f; s.thin = 0.4f;
                    break;
                case Mat::scale:
                {
                    const float across = std::cos (u * 2.0f * pi);
                    s.colour = mix (orange, vermilion, smooth (0.2f, 0.9f, v + 0.2f * (mottle - 0.5f)));
                    s.colour = blend (s.colour, gold, 0.55f * smooth (0.35f, 0.0f, std::abs (across)));
                    s.colour = blend (s.colour, maroon, 0.35f * smooth (0.05f, 0.02f, std::abs (across)));                    // the midrib
                    const float vein = std::abs (std::fmod ((v * 9.0f + std::abs (across) * 2.2f), 1.0f) - 0.5f);
                    s.colour = blend (s.colour, s.colour * 0.7f, 0.5f * smooth (0.40f, 0.49f, vein));
                    s.colour = blend (s.colour, deepBlue, 0.80f * smooth (0.84f, 0.95f, std::max (std::abs (across), v)));
                    s.rough = 0.28f; s.shine = 0.7f; s.thin = 0.55f; s.pearl = 0.5f;
                    // the marks that take in blue light and give back yellow-green: two rows of ovals either side of the midrib
                    const float fx = std::abs (across) - 0.42f, fy = std::fmod (v * 6.0f, 1.0f) - 0.5f, d = std::sqrt (fx * fx / 0.045f + fy * fy / 0.10f);
                    const float mark = smooth (1.0f, 0.7f, d) * smooth (0.05f, 0.14f, v) * smooth (0.95f, 0.85f, v);
                    s.colour = blend (s.colour, mix (gold, mint, 0.45f), 0.75f * mark);
                    glow = glowScales; amount = 0.16f + 0.84f * mark;
                    break;
                }
                case Mat::fringe:
                    s.colour = t.part == Part::scales ? mix (vermilion, orange, 0.5f + 0.5f * v) : mix (scarlet, mix (vermilion, rose, 0.3f), v);
                    s.rough = 0.5f; s.shine = 0.25f; s.thin = 0.6f;
                    if (t.part == Part::scales) { glow = glowScales; amount = 0.25f; }
                    break;
                case Mat::telson:
                {
                    const float across = std::cos (u * 2.0f * pi), up = std::sin (u * 2.0f * pi);
                    s.colour = mix (olive, emerald, smooth (0.2f, 0.9f, v + 0.3f * (mottle - 0.5f)));
                    s.colour = blend (s.colour, teal, 0.75f * smooth (0.55f, 0.90f, std::abs (across)));
                    s.colour = blend (s.colour, deepBlue, 0.75f * smooth (0.55f, 0.95f, v));
                    s.colour = blend (s.colour, mix (orange, gold, 0.4f), 0.75f * smooth (0.045f, 0.015f, std::abs (std::abs (across) - 0.32f)) * smooth (0.1f, 0.3f, v) + 0.85f * smooth (0.05f, 0.02f, std::abs (across)));
                    s.colour = blend (s.colour, cream, smooth (-0.1f, -0.5f, up));
                    s.rough = 0.25f; s.shine = 0.85f; s.bump = 0.07f; s.pearl = 0.6f;
                    glow = glowTelson; amount = 0.45f + 0.55f * smooth (0.12f, 0.02f, std::abs (std::abs (across) - 0.32f));
                    break;
                }
                case Mat::uropod:
                {
                    const float across = std::abs (std::cos (u * 2.0f * pi));
                    s.colour = mix (deepBlue, sky, 0.55f * smooth (0.65f, 0.0f, across) + 0.25f * (mottle - 0.5f));
                    s.colour = blend (s.colour, mix (mint, sky, 0.5f), 0.55f * smooth (0.07f, 0.02f, across));
                    s.colour = blend (s.colour, s.colour * 0.55f, 0.6f * smooth (0.40f, 0.49f, std::abs (std::fmod (v * 11.0f + across * 2.6f, 1.0f) - 0.5f)));
                    s.colour = blend (s.colour, scarlet, 0.85f * smooth (0.93f, 0.985f, std::max (across, v)));
                    s.rough = 0.24f; s.shine = 0.85f; s.thin = 0.45f; s.pearl = 0.8f;
                    break;
                }
                case Mat::spine:
                    s.colour = mix (mix (deepBlue, scarlet, 0.6f), cream, smooth (0.45f, 1.0f, v)); s.rough = 0.2f; s.shine = 0.9f;
                    break;
                case Mat::gill:
                    s.colour = mix (rose, vermilion, 0.35f + 0.5f * smooth (0.3f, 0.9f, v)); s.rough = 0.4f; s.shine = 0.45f; s.thin = 0.6f; s.pearl = 0.2f;
                    break;
            }
            return s;
        }

        /** Across an eye's band, from where the eye is now: the ball's own third axis, found from two of its vertices. */
        V3 bandAxis (const Tri& t, V3) const noexcept
        {
            const bool left = t.a < mesh.firstVert[eyeRight];
            const auto last = mesh.firstVert[left ? eyeRight : merusLeft] - 1;      // the cornea is the eye's last surface: 57 a ring, 41 rings
            const auto ring = last - 40u * 57u + 20u * 57u - 56u;
            return unit (place[ring + 14u] - place[ring + 42u]);
        }

        Shaded shade (std::uint32_t id, float px, float py, const Look& look, const ShadowMap& shadow) const noexcept
        {
            const Tri& t = mesh.t[id];
            const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
            const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            float l0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv, l1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv;
            l0 = clamp01 (l0); l1 = std::min (clamp01 (l1), 1.0f - l0);
            float l2 = 1.0f - l0 - l1;
            l0 *= a.iw; l1 *= b.iw; l2 *= c.iw;
            const float r = 1.0f / (l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
            const Vert &va = mesh.v[t.a], &vb = mesh.v[t.b], &vc = mesh.v[t.c];
            const V3 p = place[t.a] * l0 + place[t.b] * l1 + place[t.c] * l2, rest = va.p * l0 + vb.p * l1 + vc.p * l2;
            V3 n = unit (normal[t.a] * l0 + normal[t.b] * l1 + normal[t.c] * l2);
            const float u = va.u * l0 + vb.u * l1 + vc.u * l2, v = va.v * l0 + vb.v * l1 + vc.v * l2, sky = va.ao * l0 + vb.ao * l1 + vc.ao * l2;
            const V3 toEye = unit (eye - p);
            if ((t.mat == Mat::fringe || t.mat == Mat::saddle) && dot (n, toEye) < 0) n = -n;

            Shaded out;
            Surface s = surfaceOf (t, u, v, rest, n, toEye, out.glow, out.amount);
            if (s.bump > 0)
            {
                const float e = 0.05f, k = s.bumpSize, h0 = noise (rest * k);
                const V3 g { noise ((rest + V3 { e, 0, 0 }) * k) - h0, noise ((rest + V3 { 0, e, 0 }) * k) - h0, noise ((rest + V3 { 0, 0, e }) * k) - h0 };
                n = unit (n - (g - n * dot (g, n)) * (s.bump / e * 0.9f));
            }
            return finish (out, s, p, n, toEye, sky, look, shadow);
        }

        /** Light on a surface. */
        Shaded finish (Shaded out, const Surface& s, V3 p, V3 n, V3 toEye, float sky, const Look& look, const ShadowMap& shadow) const noexcept
        {
            // under water the red goes first, then the yellow; the lamp above weakens
            const V3 sink { std::exp (-3.0f * look.depth), std::exp (-1.15f * look.depth), std::exp (-0.50f * look.depth) };
            const V3 key = V3 { 3.05f, 2.86f, 2.52f } * sink, over = (look.light ? V3 { 0.86f, 0.90f, 0.92f } : V3 { 0.42f, 0.62f, 0.72f }) * mix (V3 { 1, 1, 1 }, sink, 0.75f),
                     under = (look.light ? V3 { 0.62f, 0.57f, 0.50f } : V3 { 0.26f, 0.23f, 0.18f }) * sink, behind = (look.light ? V3 { 0.75f, 0.85f, 0.95f } : V3 { 0.55f, 1.25f, 1.55f }) * mix (V3 { 1, 1, 1 }, sink, 0.5f);
            const V3 L = unit (toLight), B = unit (V3 { -0.42f, 0.42f, 0.86f });
            const float nl = dot (n, L), ne = std::max (0.0f, dot (n, toEye));
            const float lit = nl > -0.3f ? shadow.lit (p + n * 0.03f, 0.035f, 3.4f) : 0.0f;
            const float wrap = 0.18f + 0.4f * s.thin, diffuse = std::max (0.0f, (nl + wrap) / (1.0f + wrap));
            const float hide = sky * sky * 0.75f + sky * 0.25f;
            V3 light = key * (diffuse * mix (0.10f, 1.0f, lit));
            light = light + mix (under, over, 0.5f + 0.5f * n.y) * (hide * 1.15f);
            light = light + behind * (std::max (0.0f, dot (n, B)) * 0.55f * hide);
            // light through a thin part
            const float through = s.thin * std::pow (std::max (0.0f, dot (-toEye, L) * 0.5f + 0.5f), 1.5f) * std::max (0.0f, -nl * 0.7f + 0.3f);
            light = light + key * (through * 0.8f * mix (0.3f, 1.0f, lit));

            // mother-of-pearl: the hue turns with the angle
            V3 colour = s.colour;
            if (s.pearl > 0)
            {
                const float f = (1.0f - ne) * 1.35f + 0.15f * n.y;
                const V3 shimmer { 0.5f + 0.5f * std::cos (6.2832f * (f + 0.00f)), 0.5f + 0.5f * std::cos (6.2832f * (f + 0.33f)), 0.5f + 0.5f * std::cos (6.2832f * (f + 0.62f)) };
                const float grey = 0.3f * colour.x + 0.55f * colour.y + 0.15f * colour.z;
                colour = colour + (shimmer * (grey * 1.5f + 0.05f) - colour * 0.35f) * (0.26f * s.pearl * (1.0f - ne * 0.6f));
                colour = { std::max (0.0f, colour.x), std::max (0.0f, colour.y), std::max (0.0f, colour.z) };
            }
            V3 total = colour * light;

            // the gloss: a sharp lamp, and what a wet shell mirrors of the bright surface overhead
            const V3 H = unit (L + toEye);
            const float nh = std::max (0.0f, dot (n, H)), a2 = std::pow (s.rough, 4.0f), d = nh * nh * (a2 - 1.0f) + 1.0f;
            const float fres = 0.045f + 0.955f * std::pow (1.0f - ne, 5.0f);
            const float spec = a2 / (pi * d * d) * 0.25f * (0.05f + 0.95f * std::pow (1.0f - std::max (0.0f, dot (H, toEye)), 5.0f)) / std::max (0.12f, std::max (nl, 0.0f) * 0.5f + ne * 0.5f);
            total = total + key * (std::min (6.0f, spec) * std::max (0.0f, nl) * lit * s.shine);
            const V3 R = n * (2.0f * dot (n, toEye)) - toEye;
            const float window = smooth (0.55f, 0.92f, R.y + 0.10f * (noise (R * 5.0f + V3 { 3, 1, 7 }) - 0.5f)), side = smooth (0.72f, 0.97f, dot (R, unit (V3 { 0.75f, 0.10f, -0.62f })));
            const V3 mirrored = mix (under * 0.5f, over, smooth (-0.4f, 0.7f, R.y)) + key * (0.40f * window) + key * (0.22f * side);
            total = total + mirrored * (fres * s.shine * hide * 1.3f);
            // the edge that the light from behind catches
            total = total + behind * (std::pow (1.0f - ne, 3.2f) * (0.25f + 0.75f * std::max (0.0f, dot (n, B))) * 0.50f * hide);

            // the water between
            const float away = 1.0f - std::exp (-std::max (0.0f, length (eye - p) - view.distance + 2.0f) * (0.030f + 0.05f * look.depth));
            out.light = mix (total, look.light ? look.waterLow : mix (look.waterLow, look.waterHigh, 0.45f), look.light ? away * 0.35f : away);
            return out;
        }

    public:
        /** Light to what a screen shows: a film-like shoulder, then the screen's own curve, and a hair of dither. */
        static std::uint32_t pack (V3 c, float cover, int x, int y) noexcept
        {
            auto film = [] (float v) { v = std::max (0.0f, v) * 0.82f; return clamp01 ((v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f)); };
            auto screenCurve = [] (float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f; };
            const float grain = (hash (x, y, 1) - 0.5f) * (1.4f / 255.0f);
            auto byte = [&] (float v) { return (std::uint32_t) (clamp01 ((screenCurve (film (v)) + grain) * cover) * 255.0f + 0.5f); };
            return ((std::uint32_t) (cover * 255.0f + 0.5f) << 24) | (byte (c.x) << 16) | (byte (c.y) << 8) | byte (c.z);
        }

    private:
        /** What is behind the animal: the water, light above and dark below, and the sand with the shadow on it. */
        V3 water (float px, float py, const Look& look, const ShadowMap& shadow, const std::vector<float>* sandShade) const noexcept
        {
            const V3 ray = unit (forward * scale + right * (px - midX) + upward * (midY - py));
            const float high = smooth (-0.40f, 0.42f, ray.y);
            const float dim = std::exp (-1.7f * look.depth);
            V3 back = mix (look.waterLow, look.waterHigh, high * high);
            if (! look.light)
            {
                // shafts of light from the surface, up and to the left
                const float ax = (px - midX) / (float) h, ay = (midY - py) / (float) h;
                const float fan = (ax + 0.55f) / (1.9f - ay * 0.9f);
                const float shaft = std::pow (noise ({ fan * 11.0f, 0.3f, 2.0f }) * 0.65f + noise ({ fan * 27.0f, 1.3f, 5.0f }) * 0.35f, 2.2f) * smooth (-0.35f, 0.50f, ay) * smooth (0.95f, 0.0f, std::abs (ax + 0.25f + ay * 0.2f));
                back = back + look.waterHigh * (shaft * 1.5f);
                back = back * mix (1.0f, dim, 0.8f);
            }
            if (ray.y < -0.02f)
            {
                const float t = eye.y / -ray.y;
                const V3 p = eye + ray * t;
                const float away = length (V3 { p.x - view.target.x, 0, p.z });
                const float dunes = noise ({ p.x * 1.1f + p.z * 0.7f, 4.0f, p.z * 2.6f - p.x * 0.5f }), bits = noise ({ p.x * 9.0f, 8.0f, p.z * 9.0f });
                V3 sand = look.sand * (0.70f + 0.34f * dunes + 0.30f * (bits - 0.5f) * (look.light ? 0.25f : 1.0f));
                if (look.light) sand = look.sand * (0.96f + 0.08f * (dunes - 0.5f));
                const float lit = (shadow.lit ({ p.x, 0.0f, p.z }, 0.02f, 15.0f) + shadow.lit ({ p.x, 0.0f, p.z }, 0.02f, 12.0f, 2.1f) + shadow.lit ({ p.x, 0.0f, p.z }, 0.02f, 7.0f, 4.2f)) * 0.33333f;
                float shade = 0.0f;
                if (sandShade != nullptr)
                {
                    const float gx = (p.x + sandHalf + 0.6f) / (2 * sandHalf) * sandCells - 0.5f, gz = (p.z + sandHalf) / (2 * sandHalf) * sandCells - 0.5f;
                    const int i = (int) std::floor (gx), j = (int) std::floor (gz);
                    if (i >= 0 && j >= 0 && i < sandCells - 1 && j < sandCells - 1)
                    {
                        const float fx = gx - (float) i, fz = gz - (float) j;
                        auto q = [&] (int x, int z) { return (*sandShade)[(size_t) (z * sandCells + x)]; };
                        shade = mix (mix (q (i, j), q (i + 1, j), fx), mix (q (i, j + 1), q (i + 1, j + 1), fx), fz);
                    }
                }
                // the net of light a rippled surface throws
                const float cx = p.x * 1.1f + 0.9f * noise ({ p.x * 0.9f, 0, p.z * 0.9f }), cz = p.z * 1.1f + 0.6f * noise ({ p.x * 0.8f, 3.0f, p.z * 0.8f });
                const float net = std::pow (1.0f - std::abs (2.0f * noise ({ cx, 11.0f, cz }) - 1.0f), 7.0f) + 0.6f * std::pow (1.0f - std::abs (2.0f * noise ({ cx * 1.9f, 17.0f, cz * 1.9f }) - 1.0f), 7.0f);
                const V3 sink { std::exp (-3.0f * look.depth), std::exp (-1.15f * look.depth), std::exp (-0.50f * look.depth) };
                V3 ground = look.light ? sand * (0.62f + 0.38f * lit) * (1.0f - 0.62f * shade)
                                       : sand * sink * ((0.09f + 0.27f * lit * (1.0f + 0.65f * net * (1.0f - look.depth))) * (1.0f - 0.85f * shade));
                const float fade = look.light ? smooth (4.5f, 9.5f, away) : smooth (3.8f, 13.0f, away);
                back = mix (ground, back, fade);
            }
            return back;
        }
    };

    constexpr unsigned bit (Piece p) noexcept { return 1u << (unsigned) p; }
    constexpr unsigned everything = (1u << pieces) - 1u;
}
