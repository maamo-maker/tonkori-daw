#pragma once

#include "CreatureStudio.h"

/*  How an animal of the series is drawn, from Pallium on: what each of them needs alike. Standard C++ only, no JUCE, no
    graphics-card code.

      Mesh, Builder   Surfaces from formulas: closed rounds, tubes along a line, open sheets.
      Painter         Turns a mesh into a picture. Every triangle goes into a buffer of four points a pixel (sixteen in the
                      fine quality, slice by slice); each surface a pixel shows is coloured once, by the animal's own
                      colour(). Behind the animal there is nothing, so it can be laid over anything. Beside the colour each
                      pixel keeps its part, and how much each of up to nine lights of its own falls on it: the window can
                      then light them with the sound, and nothing is drawn again. */

namespace tonkori::fx::creature
{
    struct Vertex { V3 p, n, rest; float u = 0, v = 0, ao = 1; };
    struct Triangle { std::uint32_t a, b, c; std::uint8_t mat, part, index; };        // index: which of the alike (an arm; an eye)
    struct Mesh { std::vector<Vertex> v; std::vector<Triangle> t; };

    class Builder
    {
    public:
        Builder (Mesh& m, float fineness) : mesh (m), fine (fineness) {}
        std::uint8_t mat = 0, part = 0, index = 0;

        /** A surface: fn (u, v, vertex) gives the place and may set what the vertex keeps; u across or once round, v along.
            `closed`: it encloses something, and is made to face out. An open sheet faces as its u and v turn. */
        template <typename Fn>
        void surface (int nu, int nv, bool closed, Fn&& fn)
        {
            nu = std::max (closed ? 6 : 2, (int) ((float) nu * fine + 0.5f)); nv = std::max (3, (int) ((float) nv * fine + 0.5f));
            const auto base = (std::uint32_t) mesh.v.size(); const auto firstT = mesh.t.size();
            for (int j = 0; j <= nv; ++j)
                for (int i = 0; i <= nu; ++i) { Vertex q; q.u = (float) i / (float) nu; q.v = (float) j / (float) nv; const float u = q.u, v = q.v; q.p = fn (u, v, q); mesh.v.push_back (q); }
            auto id = [&] (int i, int j) { return base + (std::uint32_t) (j * (nu + 1) + i); };
            sum.assign ((size_t) ((nu + 1) * (nv + 1)), {});
            auto face = [&] (std::uint32_t a, std::uint32_t b, std::uint32_t c)
            {
                const V3 k = cross (mesh.v[b].p - mesh.v[a].p, mesh.v[c].p - mesh.v[a].p);
                if (dot (k, k) < 1.0e-18f) return;
                for (auto q : { a, b, c }) sum[q - base] = sum[q - base] + k;
                mesh.t.push_back ({ a, b, c, mat, part, index });
            };
            for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) { face (id (i, j), id (i, j + 1), id (i + 1, j + 1)); face (id (i, j), id (i + 1, j + 1), id (i + 1, j)); }
            // where it comes round to itself it is smooth, and an end drawn to a point is one point
            for (int j = 0; j <= nv; ++j) if (length (mesh.v[id (0, j)].p - mesh.v[id (nu, j)].p) < 1.0e-4f) { auto &a = sum[(size_t) (j * (nu + 1))], &b = sum[(size_t) (j * (nu + 1) + nu)]; a = b = a + b; }
            for (int j : { 0, nv })
                if (length (mesh.v[id (0, j)].p - mesh.v[id (nu / 2, j)].p) < 1.0e-4f) { V3 all; for (int i = 0; i <= nu; ++i) all = all + sum[(size_t) (j * (nu + 1) + i)]; for (int i = 0; i <= nu; ++i) sum[(size_t) (j * (nu + 1) + i)] = all; }
            bool inside = false;
            if (closed)
            {
                V3 middle; for (size_t k = 0; k < sum.size(); ++k) middle = middle + mesh.v[base + k].p * (1.0f / (float) sum.size());
                float volume = 0.0f; for (size_t k = firstT; k < mesh.t.size(); ++k) { const auto& f = mesh.t[k]; volume += dot (mesh.v[f.a].p - middle, cross (mesh.v[f.b].p - middle, mesh.v[f.c].p - middle)); }
                inside = volume < 0.0f;
                if (inside) for (size_t k = firstT; k < mesh.t.size(); ++k) std::swap (mesh.t[k].b, mesh.t[k].c);
            }
            for (size_t k = 0; k < sum.size(); ++k) mesh.v[base + k].n = unit (inside ? -sum[k] : sum[k]);
        }
        /** A ball turned and stretched by three half sizes; bump (direction) swells it. */
        template <typename Fn>
        void ball (int nu, int nv, const Xf& x, V3 radii, Fn&& bump)
        {
            surface (nu, nv, true, [&] (float u, float v, Vertex& q)
            {
                const float th = u * 2.0f * pi, ph = v * pi; q.rest = { std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) };
                return x.point (q.rest * radii * bump (q.rest));
            });
        }
        /** A tube along a line, its end drawn to a point by `wide`. */
        template <typename Line, typename Wide>
        void tube (int nu, int nv, V3 side, Line&& line, Wide&& wide)
        {
            surface (nu, nv, true, [&] (float u, float v, Vertex& q)
            {
                const float e = 0.01f; const V3 along = unit (line (std::min (1.0f, v + e)) - line (std::max (0.0f, v - e))), b = unit (cross (along, side)), a = cross (b, along);
                const float th = u * 2.0f * pi; q.rest = { v, std::cos (th), std::sin (th) };
                return line (v) + (a * std::cos (th) + b * std::sin (th)) * wide (v);
            });
        }

    private:
        Mesh& mesh; float fine; std::vector<V3> sum;
    };

    //==============================================================================
    using Lit = std::array<std::uint8_t, 9>;            // how much each light of the animal's own falls on a point

    struct Painting
    {
        int w = 0, h = 0;
        std::vector<std::uint32_t> argb;                // premultiplied
        std::vector<std::uint8_t> part; std::vector<Lit> lit;
        const std::atomic<bool>* stop = nullptr;        // a long drawing looks at it row by row, and is left when it is set
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
        void size (int width, int height) { w = width; h = height; const auto n = (size_t) (w * h); argb.assign (n, 0); part.assign (n, 0); lit.assign (n, {}); }
    };

    class Painter : public Camera
    {
    public:
        const std::atomic<bool>* stop = nullptr;
        virtual ~Painter() = default;
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
        const Mesh& meshNow() const noexcept { return mesh; }

        /** The pixels the animal can touch, in the picture that comes out. */
        Box extent() const
        {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (auto& s : screen) { x0 = std::min (x0, s.x); x1 = std::max (x1, s.x); y0 = std::min (y0, s.y); y1 = std::max (y1, s.y); }
            const float k = 1.0f / (float) over;
            return { std::max (0, (int) (x0 * k) - 1), std::max (0, (int) (y0 * k) - 1), std::min (outW, (int) (x1 * k) + 2), std::min (outH, (int) (y1 * k) + 2) };
        }

        void paint (Painting& out, Box outBox)
        {
            if (outBox.empty()) return;
            if (over > 1 && outBox.y1 - outBox.y0 > slice) { for (int y = outBox.y0; y < outBox.y1 && ! stopped(); y += slice) paint (out, { outBox.x0, y, outBox.x1, std::min (outBox.y1, y + slice) }); return; }
            const Box box { outBox.x0 * over, outBox.y0 * over, outBox.x1 * over, outBox.y1 * over };
            const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
            nearest.assign ((size_t) (bw * bh * 4), none); depth.assign ((size_t) (bw * bh * 4), 0.0f);
            if (anyGlass) { solid.assign (nearest.size(), none); solidDepth.assign (nearest.size(), 0.0f); }
            for (std::uint32_t number = 0; number < (std::uint32_t) mesh.t.size(); ++number)
            {
                const auto& t = mesh.t[number]; const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
                if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) continue;
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (area == 0.0f || (area > 0.0f && ! twoSided (t))) continue;             // it faces away
                const float inv = 1.0f / area;
                const bool hard = anyGlass && ! seeThrough (t);
                const int x0 = std::max (box.x0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (box.x1 - 1, (int) std::floor (std::max ({ a.x, b.x, c.x })));
                const int y0 = std::max (box.y0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (box.y1 - 1, (int) std::floor (std::max ({ a.y, b.y, c.y })));
                const float ex0 = (c.x - b.x) * inv, ey0 = (c.y - b.y) * inv, ex1 = (a.x - c.x) * inv, ey1 = (a.y - c.y) * inv;
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x)
                        for (int k = 0; k < 4; ++k)
                        {
                            const float px = (float) x + sx[k], py = (float) y + sy[k], l0 = ex0 * (py - b.y) - ey0 * (px - b.x), l1 = ex1 * (py - c.y) - ey1 * (px - c.x), l2 = 1.0f - l0 - l1;
                            if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                            const float iw = l0 * a.iw + l1 * b.iw + l2 * c.iw; const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4 + k);
                            if (iw > depth[at]) { depth[at] = iw; nearest[at] = number; }
                            if (hard && iw > solidDepth[at]) { solidDepth[at] = iw; solid[at] = number; }
                        }
            }
            for (int oy = outBox.y0; oy < outBox.y1 && ! stopped(); ++oy)
                for (int ox = outBox.x0; ox < outBox.x1; ++ox)
                {
                    V3 light; float covered = 0.0f; int most = 0; std::uint8_t part = 0; std::array<float, 9> own {}; float name = 0.0f;
                    for (int j = 0; j < over; ++j)
                        for (int i = 0; i < over; ++i)
                        {
                            const int x = ox * over + i, y = oy * over + j; const size_t at = (size_t) (((y - box.y0) * bw + (x - box.x0)) * 4); unsigned done = 0;
                            for (int k = 0; k < 4; ++k)
                            {
                                if (done & (1u << k)) continue;
                                const auto id = nearest[at + (size_t) k]; if (id == none) continue;
                                int same = 0; float cx = 0, cy = 0;
                                for (int q = k; q < 4; ++q)
                                {
                                    const auto o = nearest[at + (size_t) q];
                                    if (o != none && (o == id || (mesh.t[o].mat == mesh.t[id].mat && mesh.t[o].part == mesh.t[id].part && std::abs (depth[at + (size_t) q] - depth[at + (size_t) k]) < 0.005f * depth[at + (size_t) k]))) { done |= 1u << q; ++same; cx += sx[q]; cy += sy[q]; }
                                }
                                std::array<float, 9> mine {}; V3 c = shaded (id, (float) x + cx / (float) same, (float) y + cy / (float) same, mine);
                                // (no point counts for more than a bright surface: a spark one point wide would shimmer)
                                c = { std::min (c.x, 6.0f), std::min (c.y, 6.0f), std::min (c.z, 6.0f) };
                                float there = 1.0f;
                                if (anyGlass && seeThrough (mesh.t[id]))
                                {
                                    // what is behind it, or the water
                                    const V3 lets = through; const auto under = solid[at + (size_t) k];
                                    if (under != none) { std::array<float, 9> its {}; V3 u = shaded (under, (float) x + cx / (float) same, (float) y + cy / (float) same, its); u = { std::min (u.x, 6.0f), std::min (u.y, 6.0f), std::min (u.z, 6.0f) }; c = c + u * lets; shine (mine, its, lets); }
                                    else there = std::max (1.0f - (lets.x + lets.y + lets.z) / 3.0f, std::min (1.0f, 0.9f * std::max ({ c.x, c.y, c.z })));       // (a light on it is there, however clear it is)
                                }
                                light = light + c * (float) same; covered += there * (float) same; for (size_t q = 0; q < 9; ++q) own[q] += mine[q] * (float) same;
                                if (same > most) { most = same; part = mesh.t[id].part; if (numbered) name = mine[0]; }
                            }
                        }
                    const auto px = (size_t) (oy * out.w + ox); const float all = (float) (4 * over * over); if (numbered) own[0] = name * all;
                    out.argb[px] = most == 0 ? 0u : pack (light * (1.0f / std::max (0.02f, covered)), covered / all, ox, oy);
                    out.part[px] = part; for (size_t q = 0; q < 9; ++q) out.lit[px][q] = (std::uint8_t) (clamp01 (own[q] / all) * 255.0f + 0.5f);
                }
        }

    protected:
        bool numbered = false;          // the first of the nine is a number (which chamber), not an amount: the surface a point shows most of gives it

        /** A point on a surface, with all that its colour can need. pu, pv: how its u and v run in space there. */
        struct At { V3 p, n, rest, pu, pv, toEye; float u = 0, v = 0, ao = 1; bool sloped = false; };
        virtual V3 colour (const Triangle&, const At&, std::array<float, 9>& own) const = 0;
        virtual bool twoSided (const Triangle&) const { return false; }
        /** A surface that is seen through: what is behind it (of the animal's own) shows in it, by how clear it is there. */
        virtual bool seeThrough (const Triangle&) const { return false; }
        /** How much of what is behind it a see-through surface lets by, and in what colour. */
        virtual V3 clear (const Triangle&, const At&) const { return {}; }
        /** What a point's own numbers are where something lies behind the glass: its lights shine through. */
        virtual void shine (std::array<float, 9>& mine, const std::array<float, 9>& its, V3 lets) const { for (size_t q = 0; q < 9; ++q) mine[q] += its[q] * lets.y * 0.8f; }
        bool anyGlass = false;                          // set by the animal: whether it has any

        int outW = 0, outH = 0, over = 1; View view_;
        Mesh mesh; std::vector<Spot> screen;

        void look (const View& v, int width, int height, int quality) { view_ = v; outW = width; outH = height; over = quality; static_cast<Camera&> (*this) = Camera (v, width * over, height * over); }
        void place() { screen.resize (mesh.v.size()); for (size_t i = 0; i < mesh.v.size(); ++i) screen[i] = toScreen (mesh.v[i].p); }

        //==============================================================================
        /** What the lamp sees of the animal, for its shadows on itself. */
        void shadow (V3 toLamp, V3 middle, float half, int size)
        {
            lampAlong = -toLamp; lampRight = unit (cross (lampAlong, V3 { 0, 1, 0.001f })); lampUp = cross (lampRight, lampAlong); lampMiddle = middle; lampHalf = half; lampSize = size;
            far_.assign ((size_t) (size * size), 1.0e9f); std::vector<V3> at (mesh.v.size());
            for (size_t i = 0; i < at.size(); ++i) at[i] = onLamp (mesh.v[i].p);
            for (auto& t : mesh.t) { const float x[3] { at[t.a].x, at[t.b].x, at[t.c].x }, y[3] { at[t.a].y, at[t.b].y, at[t.c].y }; fill (x, y, size, [&] (int i, int j, float a, float b, float c) { auto& f = far_[(size_t) (j * size + i)]; f = std::min (f, a * at[t.a].z + b * at[t.b].z + c * at[t.c].z); }); }
        }
        /** How lit a place is (0 to 1), and how deep the light went in to reach it. The farther off what hides it, the softer. */
        float lampOn (V3 p, float bias, float& deep, float turn) const noexcept
        {
            const V3 q = onLamp (p); const float texel = (float) lampSize / 320.0f, ct = std::cos (turn), st = std::sin (turn);
            auto at = [&] (float i, float j) { const int a = (int) i, b = (int) j; return a < 0 || b < 0 || a >= lampSize || b >= lampSize ? 1.0e9f : far_[(size_t) (b * lampSize + a)]; };
            static constexpr float ox[12] { -0.33f, 0.71f, -0.87f, 0.28f, 0.05f, -0.52f, 0.92f, -0.12f, 0.45f, -0.70f, 0.60f, -0.05f }, oy[12] { -0.80f, -0.48f, -0.12f, 0.31f, -0.27f, 0.58f, 0.24f, 0.94f, 0.80f, -0.60f, -0.85f, -0.97f };
            float gap = 0.0f; int found = 0, measured = 0; deep = 0.0f;
            for (int k = 0; k < 6; ++k)
            {
                const float f = at (q.x + (ox[k] * ct - oy[k] * st) * 7.0f * texel, q.y + (ox[k] * st + oy[k] * ct) * 7.0f * texel);
                if (f < 1.0e8f) { deep += std::max (0.0f, q.z - f); ++measured; }
                if (f < q.z - bias) { gap += q.z - f; ++found; }
            }
            if (measured > 0) deep /= (float) measured;
            if (found == 0) return 1.0f;
            const float spread = texel * (2.0f + 6.0f * std::min (1.0f, gap / (float) found * 0.45f)); const int taps = over > 1 ? 12 : 8; float s = 0.0f;
            for (int k = 0; k < taps; ++k) s += clamp01 (1.0f + (at (q.x + (ox[k] * ct - oy[k] * st) * spread, q.y + (ox[k] * st + oy[k] * ct) * spread) - q.z + bias) * 9.0f);
            return s / (float) taps;
        }
        /** How much of the light from all round reaches each vertex, seen from so many directions. `plain`: the same animal, more
            roughly made. */
        void sky (const Mesh& plain, int views, V3 middle, float half)
        {
            static constexpr int size = 190; std::vector<float> got (mesh.v.size(), 0.0f), could (mesh.v.size(), 0.0f), hidden; std::vector<V3> at (plain.v.size());
            for (int k = 0; k < views && ! stopped(); ++k)
            {
                const float y = 1.0f - 1.90f * ((float) k + 0.5f) / (float) views, r = std::sqrt (std::max (0.0f, 1.0f - y * y)), a = (float) k * 2.39996323f;
                const V3 to { r * std::cos (a), y, r * std::sin (a) }, along = -to, rt = unit (cross (along, V3 { 0.013f, 1, 0.007f })), up = cross (rt, along);
                auto from = [&] (V3 p) { const V3 d = p - middle; return V3 { (dot (d, rt) / half * 0.5f + 0.5f) * size, (dot (d, up) / half * 0.5f + 0.5f) * size, dot (d, along) }; };
                hidden.assign ((size_t) (size * size), 1.0e9f); for (size_t i = 0; i < at.size(); ++i) at[i] = from (plain.v[i].p);
                for (auto& t : plain.t) { const float x[3] { at[t.a].x, at[t.b].x, at[t.c].x }, yy[3] { at[t.a].y, at[t.b].y, at[t.c].y }; fill (x, yy, size, [&] (int px, int py, float p, float q, float s) { auto& f = hidden[(size_t) (py * size + px)]; f = std::min (f, p * at[t.a].z + q * at[t.b].z + s * at[t.c].z); }); }
                for (size_t i = 0; i < mesh.v.size(); ++i)
                {
                    const float facing = dot (mesh.v[i].n, to); if (facing <= 0.02f) continue;
                    could[i] += facing; const V3 q = from (mesh.v[i].p + mesh.v[i].n * 0.05f); const int px = (int) q.x, py = (int) q.y;
                    const float f = px < 0 || py < 0 || px >= size || py >= size ? 1.0e9f : hidden[(size_t) (py * size + px)]; got[i] += facing * clamp01 (1.0f + (f - q.z + 0.07f) * 9.0f);
                }
            }
            for (size_t i = 0; i < mesh.v.size(); ++i) mesh.v[i].ao = could[i] > 0 ? 0.08f + 0.92f * clamp01 (got[i] / could[i]) : 0.8f;
        }

        template <typename Fn>
        static void fill (const float* x, const float* y, int n, Fn&& fn)
        {
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]); if (std::abs (area) < 1.0e-9f) return;
            const float inv = 1.0f / area; const int x0 = std::max (0, (int) std::floor (std::min ({ x[0], x[1], x[2] }))), x1 = std::min (n - 1, (int) std::floor (std::max ({ x[0], x[1], x[2] }))), y0 = std::max (0, (int) std::floor (std::min ({ y[0], y[1], y[2] }))), y1 = std::min (n - 1, (int) std::floor (std::max ({ y[0], y[1], y[2] })));
            for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i)
            {
                const float px = (float) i + 0.5f, py = (float) j + 0.5f, a = ((x[2] - x[1]) * (py - y[1]) - (y[2] - y[1]) * (px - x[1])) * inv, b = ((x[0] - x[2]) * (py - y[2]) - (y[0] - y[2]) * (px - x[2])) * inv, c = 1.0f - a - b;
                if (a >= 0 && b >= 0 && c >= 0) fn (i, j, a, b, c);
            }
        }

    private:
        static constexpr std::uint32_t none = 0xffffffffu; static constexpr int slice = 160;
        static constexpr float sx[4] { 0.375f, 0.875f, 0.125f, 0.625f }, sy[4] { 0.125f, 0.375f, 0.625f, 0.875f };
        std::vector<std::uint32_t> nearest, solid; std::vector<float> depth, solidDepth, far_; mutable V3 through; V3 lampRight, lampUp, lampAlong, lampMiddle; float lampHalf = 5.0f; int lampSize = 0;
        V3 onLamp (V3 p) const noexcept { p = p - lampMiddle; return { (dot (p, lampRight) / lampHalf * 0.5f + 0.5f) * (float) lampSize, (dot (p, lampUp) / lampHalf * 0.5f + 0.5f) * (float) lampSize, dot (p, lampAlong) }; }

        V3 shaded (std::uint32_t id, float px, float py, std::array<float, 9>& own) const
        {
            const auto& t = mesh.t[id]; const auto &a = screen[t.a], &b = screen[t.b], &c = screen[t.c];
            const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            float l0 = clamp01 (((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv), l1 = std::min (1.0f - l0, clamp01 (((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv)), l2 = 1.0f - l0 - l1;
            l0 *= a.iw; l1 *= b.iw; l2 *= c.iw; const float r = 1.0f / (l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
            const auto &va = mesh.v[t.a], &vb = mesh.v[t.b], &vc = mesh.v[t.c]; At q;
            q.p = va.p * l0 + vb.p * l1 + vc.p * l2; q.rest = va.rest * l0 + vb.rest * l1 + vc.rest * l2; q.n = unit (va.n * l0 + vb.n * l1 + vc.n * l2);
            q.u = va.u * l0 + vb.u * l1 + vc.u * l2; q.v = va.v * l0 + vb.v * l1 + vc.v * l2; q.ao = va.ao * l0 + vb.ao * l1 + vc.ao * l2; q.toEye = unit (eye - q.p);
            const float du1 = vb.u - va.u, dv1 = vb.v - va.v, du2 = vc.u - va.u, dv2 = vc.v - va.v, det = du1 * dv2 - du2 * dv1;
            if (std::abs (det) > 1.0e-12f) { const V3 e1 = vb.p - va.p, e2 = vc.p - va.p; const float k = 1.0f / det; q.pu = (e1 * dv2 - e2 * dv1) * k; q.pv = (e2 * du1 - e1 * du2) * k; q.sloped = true; }
            if (anyGlass && seeThrough (t)) through = clear (t, q);
            return colour (t, q, own);
        }
    };
}
