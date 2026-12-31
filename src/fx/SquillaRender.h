#pragma once

#include "SquillaModel.h"
#include "SquillaSea.h"

/*  Draws Squilla's animal: a small renderer of its own, in standard C++, that turns the mesh into a picture on the
    processor. (No graphics-card code: the picture is the same on every machine, a test can read it back, and nothing
    here can stop the app's own drawing.)

    How a picture is made:
      1. every triangle is drawn into a buffer that keeps, for four points in each pixel, the nearest triangle and how
         near it is; in the fine quality for sixteen. Setae are cut into hairs here, so they have real gaps;
      2. each pixel is coloured once for each different surface its points show, so edges are smooth and the cost stays
         that of one point a pixel (four in the fine quality);
      3. a surface's colour comes from its pattern (made from its own coordinates) and the shell's grain (pits, granules,
         bristles: SquillaSea.h), a warm lamp through the rippled surface, the water's light from all round, a cool light
         from behind, what it would mirror, and how much of the sky the rest of the body hides from it (worked out once for
         the mesh, from seventy-odd directions);
      4. beside the colour each pixel keeps which part it belongs to, and how strongly that part can glow: the panel
         lights parts and finds what is under the pointer from those two without drawing the animal again.
    Behind the animal there is nothing but its shadow, as black with its share: the sea floor (SquillaSea.h) lies under it. */

namespace tonkori::fx::squilla3d
{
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

    //==============================================================================
    class Renderer : public Camera
    {
    public:
        const Mesh& mesh;
        const std::atomic<bool>* stop = nullptr;        // set while a picture is no longer wanted: what is being drawn is left unfinished
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
        explicit Renderer (const Mesh& m) : mesh (m), place (m.v.size()), normal (m.v.size()), screen (m.v.size()) {}

        std::shared_ptr<const Sea> sea;                 // the shell's grain and the net of light
        int over = 1;                                   // 2: the fine quality, made at twice its size each way and brought down

        /** The camera for a picture this size. */
        void setView (const View& v, int width, int height, int over_ = 1)
        {
            outW = width; outH = height; over = over_;
            static_cast<Camera&> (*this) = Camera (v, width * over, height * over);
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
            const float k = 1.0f / (float) over;
            return { std::max (0, (int) (x0 * k) - 1), std::max (0, (int) (y0 * k) - 1), std::min (outW, (int) (x1 * k) + 2), std::min (outH, (int) (y1 * k) + 2) };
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
            /** 0 in shadow to 1 lit. The farther off what hides the lamp is, the softer. */
            float lit (V3 p, float bias, float turn = 0.0f, float least = 1.6f) const noexcept
            {
                const V3 d = p - middle;
                const float x = (dot (d, right) / half * 0.5f + 0.5f) * size, y = (dot (d, up) / half * 0.5f + 0.5f) * size, z = dot (d, along);
                static constexpr float ox[12] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f, 0.45f, -0.70f, 0.60f, -0.05f }, oy[12] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f, 0.80f, -0.60f, -0.85f, -0.97f };
                const float c = std::cos (turn), s = std::sin (turn);
                auto at = [&] (int k, float spread) { const int i = (int) (x + (ox[k] * c - oy[k] * s) * spread), j = (int) (y + (ox[k] * s + oy[k] * c) * spread); return i < 0 || j < 0 || i >= size || j >= size ? 1.0e9f : far[(size_t) (j * size + i)]; };
                float gap = 0.0f; int found = 0;
                for (int k = 0; k < 6; ++k) if (const float f = at (k, least + 13.3f); f < z - bias) { gap += z - f; ++found; }
                if (found == 0) return 1.0f;
                const float spread = least + 9.5f * std::min (1.4f, gap / (float) found * 0.33f);
                float sum = 0.0f;
                for (int k = 0; k < 12; ++k) sum += clamp01 (1.0f + (at (k, spread) - z + bias) * 22.0f);
                return sum / 12.0f;
            }
        };

        void drawShadow (ShadowMap& m, unsigned piecesWanted, V3 toLamp)
        {
            m.aim (toLamp);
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
        /** (`plain`: the same animal, more roughly made: what hides need not be as fine as what is hidden.) */
        static void hideFromSky (Mesh& m, const Mesh& plain, const std::atomic<bool>* halt = nullptr)
        {
            static constexpr int views = 72, size = 220;
            static constexpr float half = 7.2f;
            const V3 middle { -0.6f, 1.5f, 0 };
            std::vector<float> got (m.v.size(), 0.0f), could (m.v.size(), 0.0f), far; std::vector<V3> at (plain.v.size());
            for (int k = 0; k < views; ++k)
            {
                if (halt != nullptr && halt->load (std::memory_order_relaxed)) return;
                const float y = 1.0f - 1.86f * ((float) k + 0.5f) / (float) views, r = std::sqrt (std::max (0.0f, 1.0f - y * y)), a = (float) k * 2.39996323f;
                const V3 to { r * std::cos (a), y, r * std::sin (a) }, along = -to, right = unit (cross (along, V3 { 0.013f, 1, 0.007f })), up = cross (right, along);
                far.assign ((size_t) (size * size), 1.0e9f);
                auto from = [&] (V3 p) { const V3 d = p - middle; return V3 { (dot (d, right) / half * 0.5f + 0.5f) * size, (dot (d, up) / half * 0.5f + 0.5f) * size, dot (d, along) }; };
                for (size_t i = 0; i < at.size(); ++i) at[i] = from (plain.v[i].p);
                for (auto& t : plain.t)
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
                    const V3 q = from (m.v[i].p + m.v[i].n * 0.03f); const int px = (int) q.x, py = (int) q.y;
                    const float f = px < 0 || py < 0 || px >= size || py >= size ? 1.0e9f : far[(size_t) (py * size + px)];
                    got[i] += facing * (to.y < 0 ? 0.55f : 1.0f) * clamp01 (1.0f + (f - q.z + 0.09f) * 12.0f);
                }
            }
            for (size_t i = 0; i < m.v.size(); ++i) m.v[i].ao = could[i] > 0 ? clamp01 (got[i] / could[i]) : 1.0f;
        }

        //==============================================================================
        /** Draws these pieces into the picture, inside the box, on nothing. With `behind`, what is nearer there hides them;
            without it the shadow on the sand is drawn too, as black with its share. */
        void draw (Picture& out, Box outBox, unsigned piecesWanted, const Look& look, const ShadowMap& shadow, const std::vector<float>* sandShade, const Picture* behind)
        {
            if (outBox.empty()) return;
            if (over > 1 && outBox.y1 - outBox.y0 > slice)
            {
                // (sixteen points a pixel are many: the fine quality goes slice by slice, so they never take much memory)
                for (int y = outBox.y0; y < outBox.y1 && ! stopped(); y += slice) draw (out, { outBox.x0, y, outBox.x1, std::min (outBox.y1, y + slice) }, piecesWanted, look, shadow, sandShade, behind);
                return;
            }
            const Box box { outBox.x0 * over, outBox.y0 * over, outBox.x1 * over, outBox.y1 * over };
            const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
            nearest.assign ((size_t) (bw * bh * 4), none);
            depth.assign ((size_t) (bw * bh * 4), 0.0f);
            static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
            // (a picture keeps four distances a pixel: its four points, or in the fine quality its four quarters)
            auto kept = [&] (int x, int y, int k) { return over == 1 ? (size_t) ((y * outW + x) * 4 + k) : (size_t) (((y >> 1) * outW + (x >> 1)) * 4 + (x & 1) + 2 * (y & 1)); };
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
                            if (behind != nullptr && iw <= behind->near[kept (x, y, k)]) continue;
                            if (t.mat == Mat::fringe)
                            {
                                const float r = 1.0f / iw, q0 = l0 * a.iw * r, q1 = l1 * b.iw * r, q2 = l2 * c.iw * r;
                                if (! hair (q0 * mesh.v[t.a].u + q1 * mesh.v[t.b].u + q2 * mesh.v[t.c].u, q0 * mesh.v[t.a].v + q1 * mesh.v[t.b].v + q2 * mesh.v[t.c].v)) continue;
                            }
                            depth[at] = iw; nearest[at] = number;
                        }
            });
            if (stopped()) return;

            // the shadow on the sand changes slowly from pixel to pixel: at every fourth, and between them by weight
            const int wide = step * over, gw = bw / wide + 2, gh = bh / wide + 2;
            if (behind == nullptr)
            {
                onSand.resize ((size_t) (gw * gh));
                for (int j = 0; j < gh && ! stopped(); ++j)
                    for (int i = 0; i < gw; ++i) onSand[(size_t) (j * gw + i)] = shadeAt ((float) (box.x0 + i * wide) + 0.5f, (float) (box.y0 + j * wide) + 0.5f, look, shadow, sandShade);
            }

            for (int oy = outBox.y0; oy < outBox.y1 && ! stopped(); ++oy)
                for (int ox = outBox.x0; ox < outBox.x1; ++ox)
                {
                    const size_t px = (size_t) (oy * outW + ox);
                    V3 sum; int covered = 0, most = 0; float amount = 0.0f;
                    std::uint8_t part = 0, glow = 0; float nearQ[4] { 0, 0, 0, 0 };
                    for (int j = 0; j < over; ++j)
                        for (int i = 0; i < over; ++i)
                        {
                            const int x = ox * over + i, y = oy * over + j;
                            const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4);
                            unsigned done = 0;
                            for (int k = 0; k < 4; ++k)
                            {
                                auto& q4 = nearQ[over == 1 ? k : i + 2 * j]; q4 = std::max (q4, depth[at + (size_t) k]);
                                if (done & (1u << k)) continue;
                                const auto id = nearest[at + (size_t) k];
                                if (id == none) continue;
                                // the points that show this surface: the same triangle, or its neighbour in the same material
                                int same = 0; float cx = 0, cy = 0;
                                for (int q = k; q < 4; ++q)
                                {
                                    const auto o = nearest[at + (size_t) q];
                                    if (o != none && (o == id || (mesh.t[o].mat == mesh.t[id].mat && mesh.t[o].part == mesh.t[id].part && std::abs (depth[at + (size_t) q] - depth[at + (size_t) k]) < 0.004f * depth[at + (size_t) k])))
                                    {
                                        done |= 1u << q; ++same; cx += sx[q]; cy += sy[q];
                                    }
                                }
                                Shaded s = shade (id, (float) x + cx / (float) same, (float) y + cy / (float) same, look, shadow);
                                // (no point counts for more than a bright surface: a spark one point wide would shimmer)
                                s.light = { std::min (s.light.x, 6.0f), std::min (s.light.y, 6.0f), std::min (s.light.z, 6.0f) };
                                sum = sum + s.light * (float) same; covered += same;
                                if (same > most) { most = same; part = (std::uint8_t) mesh.t[id].part; glow = s.glow; amount = s.amount; }
                            }
                        }
                    const float all = (float) (4 * over * over), share = (float) covered / all;
                    float dark = 0.0f;
                    if (behind == nullptr && share < 1.0f)
                    {
                        const int rx = ox * over - box.x0, ry = oy * over - box.y0, i = rx / wide, j = ry / wide;
                        const float fx = (float) (rx - i * wide) / (float) wide, fy = (float) (ry - j * wide) / (float) wide;
                        const float *a = &onSand[(size_t) (j * gw + i)], *b = a + gw;
                        dark = mix (mix (a[0], a[1], fx), mix (b[0], b[1], fx), fy);
                    }
                    const std::uint32_t c = covered == 0 ? 0u : pack (sum * (1.0f / (float) covered), share, ox, oy);
                    out.argb[px] = (c & 0x00ffffffu) | ((std::uint32_t) (clamp01 (share + (1.0f - share) * dark) * 255.0f + 0.5f) << 24);
                    out.part[px] = part; out.glow[px] = glow; out.glowAmount[px] = (std::uint8_t) (clamp01 (amount * share) * 255.0f);
                    for (int k = 0; k < 4; ++k) out.near[px * 4 + (size_t) k] = nearQ[k];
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

        static constexpr V3 toLight = SeaFloor::lamp;

    private:
        static constexpr std::uint32_t none = 0xffffffffu;
        static constexpr int sandCells = 160;
        static constexpr float sandHalf = 8.0f;
        std::vector<V3> place, normal;
        std::vector<Spot> screen;
        std::vector<std::uint32_t> nearest;
        std::vector<float> depth;
        std::vector<float> onSand;
        static constexpr int step = 4, slice = 160;         // (a slice is so many steps high: the shadow's grid is the same in each)
        int outW = 0, outH = 0;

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
            const float f = u * 300.0f, k = std::floor (f), x = f - k - 0.5f;
            const float len = 0.72f + 0.28f * hash ((int) k, 7, 3);
            if (v > len) return false;
            return std::abs (x + 0.25f * (hash ((int) k, 1, 9) - 0.5f) * v) < 0.47f * (1.0f - 0.72f * v / len);
        }

        static V3 blend (V3 a, V3 b, float t) noexcept { return mix (a, b, clamp01 (t)); }

        struct Surface { V3 colour; float rough = 0.35f, shine = 0.5f, bump = 0.0f, bumpSize = 9.0f, thin = 0.0f, pearl = 0.0f, gu = 0.0f, gv = 0.0f, grain = 0.0f, hollow = 1.0f, eye = 0.0f; };       // gu, gv: how often the grain's tile goes round and along; grain: how deep it is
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
                    // marbled, and finely lined where one plate slides over the next
                    s.colour = blend (s.colour, mix (gold, olive, 0.35f), 0.38f * smooth (0.55f, 0.72f, fbm (rest * 5.0f, 4)) * smooth (-0.1f, 0.5f, up));
                    s.colour = s.colour * (1.0f - 0.22f * smooth (0.55f, 0.75f, v) * smooth (0.35f, 0.05f, std::abs (std::fmod (u * 210.0f + 0.4f * mottle, 1.0f) - 0.5f)));
                    s.colour = blend (s.colour, s.colour * 0.55f, smooth (0.16f, 0.0f, v));
                    s.rough = 0.27f; s.shine = 0.80f; s.bump = 0.05f; s.bumpSize = 9.0f; s.pearl = 0.60f; s.gu = 2.0f; s.gv = 0.26f; s.grain = 0.85f;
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
                    // fine lines of growth, and marbling on the back
                    s.colour = blend (s.colour, mix (gold, olive, 0.3f), 0.42f * smooth (0.54f, 0.72f, fbm (rest * 4.0f + V3 { 4, 1, 7 }, 4)) * smooth (0.55f, 0.25f, a));
                    s.colour = s.colour * (1.0f - 0.10f * smooth (0.30f, 0.05f, std::abs (std::fmod (v * 46.0f + 1.6f * mottle + a * 2.0f, 1.0f) - 0.5f)));
                    s.rough = 0.22f; s.shine = 0.95f; s.bump = 0.03f; s.bumpSize = 7.0f; s.pearl = 0.6f; s.gu = 3.0f; s.gv = 1.15f; s.grain = 0.65f;
                    glow = glowCarapace; amount = 0.25f + 0.75f * smooth (0.75f, 0.2f, a);
                    break;
                }
                case Mat::belly:
                    s.colour = mix (cream, rose, 0.45f + 0.3f * mottle) * 0.8f; s.rough = 0.5f; s.shine = 0.35f; s.thin = 0.3f; s.gu = 1.0f; s.gv = 0.5f; s.grain = 0.8f;
                    break;
                case Mat::leg:
                    s.colour = mix (vermilion, orange, 0.5f * smooth (0.3f, 0.8f, mottle) + 0.3f * v);
                    s.colour = blend (s.colour, cream, 0.75f * smooth (0.10f, 0.02f, v));
                    // joints paler, and rings of fine dark points down the shin
                    s.colour = blend (s.colour, maroon, 0.35f * smooth (0.34f, 0.22f, std::abs (std::fmod (v * 13.0f, 1.0f) - 0.5f)) * smooth (0.55f, 0.75f, fine));
                    s.rough = 0.30f; s.shine = 0.7f; s.thin = 0.35f; s.gu = 0.22f; s.gv = 0.40f; s.grain = 0.9f;
                    break;
                case Mat::merus:
                {
                    const float up = std::sin (u * 2.0f * pi);
                    s.colour = mix (emerald, olive, smooth (0.3f, 0.8f, mottle));
                    s.colour = blend (s.colour, teal, 0.6f * smooth (0.1f, 0.7f, std::abs (up)));
                    s.colour = blend (s.colour, vermilion, 0.92f * smooth (0.80f, 0.93f, v) + 0.35f * smooth (0.16f, 0.0f, v));
                    s.colour = blend (s.colour, mix (cream, sky, 0.4f), 0.30f * smooth (0.60f, 0.70f, fine) * smooth (0.75f, 0.4f, v));
                    s.colour = blend (s.colour, mix (gold, olive, 0.3f), 0.35f * smooth (0.56f, 0.72f, fbm (rest * 6.0f, 3)));
                    s.rough = 0.24f; s.shine = 0.9f; s.bump = 0.03f; s.pearl = 0.65f; s.gu = 0.8f; s.gv = 0.70f; s.grain = 1.0f;
                    break;
                }
                case Mat::saddle:
                    s.colour = mix (mix (pearlC, gold, 0.60f) * 0.36f, mix (gold, orange, 0.5f) * 0.42f, smooth (0.55f, 0.90f, v));
                    s.colour = blend (s.colour, s.colour * 0.72f, 0.6f * smooth (0.30f, 0.48f, std::abs (std::fmod (std::cos (u * 2.0f * pi) * v * 7.0f + 20.0f, 1.0f) - 0.5f)));
                    s.colour = blend (s.colour, mix (vermilion, maroon, 0.4f), smooth (0.90f, 0.97f, v));
                    s.rough = 0.22f; s.shine = 0.65f; s.pearl = 0.9f; s.gu = 1.0f; s.gv = 0.5f; s.grain = 0.4f;
                    glow = glowSaddle; amount = smooth (0.98f, 0.70f, v);
                    break;
                case Mat::propodus:
                    s.colour = mix (scarlet, vermilion, mottle);
                    s.colour = blend (s.colour, mix (rose, orange, 0.5f), 0.55f * smooth (0.52f, 0.68f, fine));
                    s.colour = blend (s.colour, maroon, 0.35f * smooth (0.60f, 0.76f, fbm (rest * 7.0f + V3 { 2, 2, 2 }, 3)));
                    s.rough = 0.22f; s.shine = 0.95f; s.pearl = 0.35f; s.thin = 0.18f; s.gu = 0.5f; s.gv = 0.55f; s.grain = 0.45f;
                    glow = glowClub; amount = 0.30f * smooth (0.4f, 1.0f, v);
                    break;
                case Mat::club:
                {
                    // red at the root, orange, then the pale, hard nose with its fine striping
                    s.colour = mix (scarlet, orange, smooth (0.25f, 0.55f, v + 0.06f * (mottle - 0.5f)));
                    s.colour = blend (s.colour, mix (cream, orange, 0.18f), smooth (0.60f, 0.86f, v + 0.05f * (fine - 0.5f)));
                    s.colour = blend (s.colour, mix (orange, maroon, 0.3f), 0.35f * smooth (0.35f, 0.0f, std::abs (std::fmod (v * 26.0f, 1.0f) - 0.5f)) * smooth (0.58f, 0.75f, v));
                    // the nose is worn by what it has struck: fine scratches, and small chips where the red shows
                    { const float worn = smooth (0.66f, 0.90f, v), scratch = smooth (0.045f, 0.0f, std::abs (std::fmod (rest.y * 17.0f + rest.z * 9.0f + 1.2f * mottle + 40.0f, 1.0f) - 0.5f)) * smooth (0.50f, 0.64f, noise (rest * 6.0f + V3 { 9, 2, 1 })); s.colour = blend (s.colour, s.colour * 0.62f, 0.55f * worn * scratch); s.colour = blend (s.colour, mix (orange, maroon, 0.4f), 0.75f * worn * smooth (0.70f, 0.76f, fbm (rest * 15.0f, 3))); }
                    s.rough = 0.15f; s.shine = 1.1f; s.pearl = 0.45f; s.gu = 0.5f; s.gv = 0.35f; s.grain = 0.12f;
                    glow = glowClub; amount = 0.45f + 0.55f * smooth (0.4f, 0.8f, v);
                    break;
                }
                case Mat::dart:
                    s.colour = mix (scarlet, mix (rose, cream, 0.4f), smooth (0.45f, 1.0f, v)); s.rough = 0.2f; s.shine = 0.9f; s.thin = 0.25f; s.gu = 0.25f; s.gv = 0.40f; s.grain = 0.6f;
                    glow = glowClub; amount = 0.35f;
                    break;
                case Mat::stalk:
                    s.colour = mix (sky, deepBlue, 0.35f * mottle); s.colour = blend (s.colour, rose, 0.65f * smooth (0.55f, 0.15f, v)); s.rough = 0.26f; s.shine = 0.8f; s.pearl = 0.5f; s.gu = 0.35f; s.gv = 0.18f; s.grain = 0.9f;
                    break;
                case Mat::cornea:
                {
                    // the eye is a ball whose axis is the stalk: v 0 at the stalk, 1 at its crown; the band runs over the crown
                    const float th = u * 2.0f * pi, ph = v * pi, band = std::sin (ph) * std::sin (th), rise = -std::cos (ph);
                    s.colour = mix (hue (0x4fb39a), hue (0x8b78c8), smooth (0.30f, 0.80f, mottle * 0.4f + 0.6f * (0.5f - 0.5f * rise)));
                    s.colour = blend (s.colour, mix (sky, rose, 0.45f) * 0.8f, 0.65f * smooth (-0.10f, -0.70f, rise));
                    // each facet a small dome in a net of rows; six larger rows across the middle
                    const float b6 = band / 0.17f; const bool middle = std::abs (b6) < 1.0f;
                    const float fu = u * (middle ? 72.0f : 118.0f), fv = v * (middle ? 47.0f : 78.0f), col = std::floor (fv), hu = fu + 0.5f * std::fmod (col, 2.0f), dx = hu - std::floor (hu) - 0.5f, dy = fv - col - 0.5f, dome = std::sqrt (dx * dx + dy * dy);
                    if (middle)
                    {
                        const float row = std::abs (std::fmod ((b6 + 1.0f) * 3.0f, 1.0f) - 0.5f);
                        s.colour = blend (mix (gold, rose, 0.45f) * 0.95f, maroon, 0.80f * smooth (0.34f, 0.48f, row));
                    }
                    s.colour = s.colour * mix (1.16f, 0.62f, smooth (0.22f, 0.62f, dome)) * (0.90f + 0.20f * hash ((int) std::floor (hu), (int) col, 12));
                    s.rough = 0.10f; s.shine = 0.95f; s.pearl = 1.0f; s.hollow = 1.0f - 0.35f * smooth (0.40f, 0.65f, dome);
                    // the pupils: each half of the eye looks a little towards the band, so an eye seen from in front has three.
                    // One is large and round, the other two lie close by it
                    const V3 across = bandAxis (t, n), alongBand = unit (cross (across, toEye));
                    if (dot (n, toEye) > 0.35f)
                    {
                        auto pupil = [&] (float tilt, float wide, float tall) { const V3 look1 = unit (n + across * tilt); const float px1 = dot (look1, alongBand) / wide, py1 = (dot (look1, across) - dot (toEye, across)) / tall; return std::sqrt (px1 * px1 + py1 * py1); };
                        const float d = std::min (pupil (0.0f, 0.30f, 0.30f), middle ? 9.0f : pupil (band > 0 ? -0.62f : 0.62f, 0.13f, 0.16f));
                        s.colour = blend (s.colour, s.colour * V3 { 0.42f, 0.36f, 0.48f }, smooth (1.55f, 1.0f, d));
                        s.colour = blend (s.colour, hue (0x0c0810), smooth (1.03f, 0.90f, d));
                    }
                    s.eye = 1.0f;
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
                    s.colour = blend (s.colour, s.colour * 1.25f, 0.5f * smooth (0.35f, 0.2f, std::abs (std::fmod (v * 38.0f + std::abs (across) * 7.0f, 1.0f) - 0.5f)));
                    s.rough = 0.25f; s.shine = 0.8f; s.thin = 0.75f; s.pearl = 0.5f; s.gu = 0.8f; s.gv = 0.45f; s.grain = 0.45f;
                    // the marks that take in blue light and give back yellow-green: two rows of ovals either side of the midrib
                    const float fx = std::abs (across) - 0.42f, fy = std::fmod (v * 6.0f, 1.0f) - 0.5f, d = std::sqrt (fx * fx / 0.045f + fy * fy / 0.10f);
                    const float mark = smooth (1.0f, 0.7f, d) * smooth (0.05f, 0.14f, v) * smooth (0.95f, 0.85f, v);
                    s.colour = blend (s.colour, mix (gold, mint, 0.45f), 0.75f * mark);
                    glow = glowScales; amount = 0.16f + 0.84f * mark;
                    break;
                }
                case Mat::fringe:
                    s.colour = t.part == Part::scales ? mix (vermilion, mix (orange, gold, 0.5f * v), 0.4f + 0.6f * v) : mix (scarlet * 0.8f, mix (vermilion, rose, 0.45f), v); s.colour = s.colour * (0.75f + 0.5f * hash ((int) std::floor (u * 300.0f), 3, 4));
                    s.rough = 0.35f; s.shine = 0.45f; s.thin = 0.9f;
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
                    s.colour = blend (s.colour, mix (gold, olive, 0.3f), 0.40f * smooth (0.55f, 0.70f, fbm (rest * 6.0f + V3 { 1, 8, 3 }, 3)) * smooth (0.7f, 0.3f, v));
                    s.rough = 0.23f; s.shine = 0.9f; s.bump = 0.03f; s.pearl = 0.65f; s.gu = 1.5f; s.gv = 0.45f; s.grain = 1.1f;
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
                    s.colour = blend (s.colour, mix (sky, mint, 0.5f), 0.30f * smooth (0.35f, 0.22f, std::abs (std::fmod (v * 34.0f + across * 8.0f, 1.0f) - 0.5f)) * smooth (0.95f, 0.6f, across));
                    s.rough = 0.22f; s.shine = 0.9f; s.thin = 0.6f; s.pearl = 0.85f; s.gu = 0.9f; s.gv = 0.50f; s.grain = 0.55f;
                    break;
                }
                case Mat::spine:
                    s.colour = mix (mix (deepBlue, scarlet, 0.6f), cream, smooth (0.45f, 1.0f, v)); s.rough = 0.2f; s.shine = 0.9f;
                    break;
                case Mat::gill:
                    s.colour = mix (rose, vermilion, 0.35f + 0.5f * smooth (0.3f, 0.9f, v)); s.colour = blend (s.colour, maroon, 0.45f * smooth (0.30f, 0.44f, std::abs (std::fmod (v * 9.0f + std::abs (std::cos (u * 2.0f * pi)) * 3.0f, 1.0f) - 0.5f)));
                    s.rough = 0.35f; s.shine = 0.5f; s.thin = 0.8f; s.pearl = 0.25f; s.gu = 0.4f; s.gv = 0.25f; s.grain = 0.5f;
                    break;
            }
            return s;
        }

        /** Across an eye's band, from where the eye is now: the ball's own third axis, found from two of its vertices. */
        V3 bandAxis (const Tri& t, V3) const noexcept
        {
            const auto& e = mesh.eyeAcross[t.a < mesh.firstVert[eyeRight] ? 0 : 1];
            return unit (place[e[0]] - place[e[1]]);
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
            const V3 even = n;

            Shaded out;
            Surface s = surfaceOf (t, u, v, rest, n, toEye, out.glow, out.amount);
            if (s.bump > 0)
            {
                const float e = 0.05f, k = s.bumpSize, h0 = noise (rest * k);
                const V3 g { noise ((rest + V3 { e, 0, 0 }) * k) - h0, noise ((rest + V3 { 0, e, 0 }) * k) - h0, noise ((rest + V3 { 0, 0, e }) * k) - h0 };
                n = unit (n - (g - n * dot (g, n)) * (s.bump / e * 0.9f));
            }
            if (s.grain > 0 && sea != nullptr)
            {
                // pits with a low rim, granules between them, and here and there a bristle's root
                const auto g = sea->shell.at (u * s.gu + 0.37f * (float) t.index, v * s.gv);
                const float du1 = vb.u - va.u, dv1 = vb.v - va.v, du2 = vc.u - va.u, dv2 = vc.v - va.v, det = du1 * dv2 - du2 * dv1;
                if (std::abs (det) > 1.0e-12f)
                {
                    const V3 e1 = place[t.b] - place[t.a], e2 = place[t.c] - place[t.a]; const float k = 1.0f / det;
                    n = leaned (n, (e1 * dv2 - e2 * dv1) * k, (e2 * du1 - e1 * du2) * k, g.hu * s.gu * s.grain, g.hv * s.gv * s.grain);
                }
                const float fleck = g.colour.x, pit = g.colour.y;
                s.colour = s.colour * (0.86f + 0.26f * g.colour.z);
                s.colour = blend (s.colour, s.colour * V3 { 0.50f, 0.48f, 0.46f }, 0.62f * pit * std::min (1.0f, s.grain * 1.1f));
                s.colour = blend (s.colour, s.colour * V3 { 0.85f, 1.25f, 1.45f } + V3 { 0.010f, 0.030f, 0.040f }, 0.70f * s.pearl * smooth (0.72f, 0.80f, fleck));
                s.colour = blend (s.colour, s.colour * V3 { 1.45f, 1.20f, 0.70f } + V3 { 0.030f, 0.022f, 0.004f }, 0.55f * s.pearl * smooth (0.22f, 0.15f, fleck));
                s.hollow = std::min (1.0f, mix (1.0f, g.hollow * 1.6f, 0.75f));
            }
            return finish (out, s, p, n, even, toEye, sky, look, shadow);
        }

        /** Light on a surface. */
        Shaded finish (Shaded out, const Surface& s, V3 p, V3 n, V3 even, V3 toEye, float sky, const Look& look, const ShadowMap& shadow) const noexcept
        {
            // under water the red goes first, then the yellow; the lamp above weakens
            const V3 sink { std::exp (-3.0f * look.depth), std::exp (-1.15f * look.depth), std::exp (-0.50f * look.depth) };
            const float net = sea != nullptr && ! look.light ? 0.80f + 0.28f * std::min (2.6f, sea->net.on (p, unit (toLight))) * smooth (0.0f, 0.5f, even.y) : 1.0f;         // the net of light plays over its back
            const V3 key = V3 { 2.75f, 2.56f, 2.22f } * sink * net, above = (look.light ? V3 { 0.86f, 0.90f, 0.92f } : V3 { 0.42f, 0.62f, 0.72f }) * mix (V3 { 1, 1, 1 }, sink, 0.75f),
                     under = (look.light ? V3 { 0.62f, 0.57f, 0.50f } : V3 { 0.26f, 0.23f, 0.18f }) * sink, behind = (look.light ? V3 { 0.75f, 0.85f, 0.95f } : V3 { 0.55f, 1.25f, 1.55f }) * mix (V3 { 1, 1, 1 }, sink, 0.5f);
            const V3 L = unit (toLight), B = unit (V3 { -0.42f, 0.42f, 0.86f });
            const float nl = dot (n, L), ne = std::max (0.0f, dot (n, toEye));
            const float lit = dot (even, L) > -0.35f ? shadow.lit (p + even * 0.045f, 0.040f, over > 1 ? hash ((int) (p.x * 311.0f), (int) (p.y * 311.0f), (int) (p.z * 311.0f)) * 6.2832f : 0.4f) * smooth (-0.22f, 0.10f, dot (even, L)) : 0.0f;
            const float wrap = 0.16f + 0.4f * s.thin, diffuse = std::max (0.0f, (nl + wrap) / (1.0f + wrap)) * (0.5f + 0.5f * s.hollow);
            const float hide = (sky * sky * 0.80f + sky * 0.20f) * (0.35f + 0.65f * s.hollow);
            V3 light = key * (diffuse * mix (0.05f, 1.0f, lit));
            // where the shadow ends on it, the light that went in comes out red
            light = light + key * V3 { 0.34f, 0.07f, 0.02f } * (diffuse * (0.35f + s.thin) * 4.0f * lit * (1.0f - lit));
            light = light + mix (under, above, 0.5f + 0.5f * n.y) * (hide * 1.10f);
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
            // the surface overhead is bright only within a circle; round it the sea is dark, and the sand lies below
            const float ripple = sea != nullptr ? 0.55f + 0.45f * std::min (2.2f, sea->net.at (R.x * 2.6f + p.x * 0.2f, R.z * 2.6f + p.z * 0.2f)) : 1.0f, blur = 0.04f + 0.30f * s.rough;
            const float window = smooth (0.66f - blur, 0.66f + blur, R.y) * ripple, side = smooth (0.72f, 0.97f, dot (R, unit (V3 { 0.75f, 0.10f, -0.62f })));
            const V3 mirrored = mix (under * 0.5f, above, smooth (-0.4f, 0.7f, R.y)) + key * (0.42f * window) + key * (0.20f * side);
            total = total + mirrored * (fres * s.shine * hide * 1.3f);
            // over the grain lies a clear skin, smoother than it
            if (s.grain > 0 || s.eye > 0)
            {
                const V3 m = unit (even * 0.72f + n * 0.28f), H2 = unit (L + toEye), Q = m * (2.0f * dot (m, toEye)) - toEye; const float me = std::max (0.0f, dot (m, toEye)), mh = std::max (0.0f, dot (m, H2)), b2 = 0.0011f, e = mh * mh * (b2 - 1.0f) + 1.0f;
                const float f2 = 0.040f + 0.960f * std::pow (1.0f - me, 5.0f), pool = smooth (0.56f, 0.80f, Q.y) * ripple;
                total = total + key * (std::min (3.5f, b2 / (pi * e * e) * 0.018f) * std::max (0.0f, dot (m, L)) * lit * s.shine);
                total = total + (above * 0.8f * smooth (-0.2f, 0.7f, Q.y) + key * (0.85f * pool)) * (f2 * s.shine * hide * 1.1f);
            }
            if (s.eye > 0)
            {
                // on an eye the surface is a round bright pool, and a small light lies low on the other side
                const float x = dot (even, this->right), y = dot (even, upward), a_ = std::sqrt ((x + 0.34f) * (x + 0.34f) + (y - 0.42f) * (y - 0.42f) * 1.3f), b_ = std::sqrt ((x - 0.40f) * (x - 0.40f) + (y + 0.30f) * (y + 0.30f));
                total = mix (total, V3 { 2.0f, 2.05f, 2.0f } * (look.light ? 0.9f : 1.0f), 0.92f * smooth (0.235f, 0.185f, a_ + 0.018f * std::sin (3.0f * std::atan2 (y - 0.42f, x + 0.34f) + 1.0f)) + 0.60f * smooth (0.11f, 0.05f, b_));
            }
            // the edge that the light from behind catches
            total = total + behind * (std::pow (1.0f - ne, 3.2f) * (0.25f + 0.75f * std::max (0.0f, dot (n, B))) * 0.50f * hide);

            // the water between
            const float away = 1.0f - std::exp (-std::max (0.0f, length (eye - p) - view.distance + 2.0f) * (0.030f + 0.05f * look.depth));
            out.light = mix (total, look.light ? look.waterLow : mix (look.waterLow, look.waterHigh, 0.45f), look.light ? away * 0.35f : away);
            return out;
        }

    public:
        /** Light to what a screen shows (CreatureSpace.h). */
        static std::uint32_t pack (V3 c, float cover, int x, int y) noexcept { return creature::pack (c, cover, x, y); }

    private:
        /** How dark the sand is behind this pixel for the animal standing there. */
        float shadeAt (float px, float py, const Look& look, const ShadowMap& shadow, const std::vector<float>* sandShade) const noexcept
        {
            const V3 ray = unit (forward * scale + right * (px - midX) + upward * (midY - py));
            if (ray.y > -0.02f) return 0.0f;
            const V3 p = eye + ray * (eye.y / -ray.y);
            const float away = length (V3 { p.x + 0.6f, 0, p.z });
            if (away > 9.0f) return 0.0f;
            const float lit = (shadow.lit ({ p.x, 0.0f, p.z }, 0.02f, 0.0f, 5.0f) + shadow.lit ({ p.x, 0.0f, p.z }, 0.02f, 2.1f, 9.0f)) * 0.5f;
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
            return clamp01 (1.0f - (1.0f - (look.light ? 0.42f : 0.66f) * (1.0f - lit)) * (1.0f - (look.light ? 0.62f : 0.84f) * shade)) * smooth (9.0f, 7.0f, away);
        }
    };

    constexpr unsigned bit (Piece p) noexcept { return 1u << (unsigned) p; }
    constexpr unsigned everything = (1u << pieces) - 1u;
}
