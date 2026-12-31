#pragma once

#include "CreatureSpace.h"
#include <array>

/*  The studio the animals of the series are drawn in: what their pictures share. Standard C++ only, no JUCE, no
    graphics-card code: a picture is the same on every machine, and a test can read it back.

      Relief      A skin's detail (folds, pores, grain, freckles), worked out once from formulas at many points and kept as a
                  map: height as slopes, colour, hollows, gloss. A picture then costs a look-up a pixel however fine it is.
      Studio      The light: a warm lamp, the sky and what the ground gives back, a rim from behind, and two soft windows
                  that everything wet mirrors.
      Grounds     Things that stand still (moss, sand, dew) are drawn many times over, each time from a slightly different
                  place on the lens and under a slightly different lamp, and averaged: smooth edges, soft shadows and depth
                  of field come from the same passes, and the picture on the screen gets finer as they come in. */

namespace tonkori::fx::creature
{
    inline float fbm (V3 p, int octaves) noexcept
    {
        float s = 0.0f, a = 0.5f, all = 0.0f;
        for (int k = 0; k < octaves; ++k) { s += a * noise (p); all += a; a *= 0.5f; p = V3 { 1.63f * p.x + 1.21f * p.y + 0.31f * p.z + 5.1f, -1.18f * p.x + 1.58f * p.y + 0.52f * p.z + 2.7f, 0.12f * p.x - 0.62f * p.y + 1.97f * p.z + 8.3f }; }
        return s / all;
    }
    /** Creases: sharp valleys between rounded backs, 0 in the valley to 1 on the back. */
    inline float creased (V3 p, int octaves) noexcept
    {
        float s = 0.0f, a = 0.5f, all = 0.0f;
        for (int k = 0; k < octaves; ++k) { const float q = std::abs (2.0f * noise (p) - 1.0f); s += a * std::sqrt (q); all += a; a *= 0.5f; p = V3 { 1.63f * p.x + 1.21f * p.y + 0.31f * p.z + 5.1f, -1.18f * p.x + 1.58f * p.y + 0.52f * p.z + 2.7f, 0.12f * p.x - 0.62f * p.y + 1.97f * p.z + 8.3f }; }
        return s / all;
    }
    /** Cells in space: how far the nearest middle is, how much farther the second, and a number of the cell's own. */
    struct Cell { float first = 9.0f, second = 9.0f, own = 0.0f; };
    inline Cell cell (V3 p) noexcept
    {
        const int x = (int) std::floor (p.x), y = (int) std::floor (p.y), z = (int) std::floor (p.z);
        Cell c;
        for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
        {
            const int cx = x + i, cy = y + j, cz = z + k;
            const V3 d { (float) cx + hash (cx, cy, cz * 7 + 1) - p.x, (float) cy + hash (cx, cy, cz * 7 + 2) - p.y, (float) cz + hash (cx, cy, cz * 7 + 3) - p.z };
            const float q = dot (d, d);
            if (q < c.first) { c.second = c.first; c.first = q; c.own = hash (cx, cy, cz * 7 + 4); } else if (q < c.second) c.second = q;
        }
        c.first = std::sqrt (c.first); c.second = std::sqrt (c.second);
        return c;
    }

    //==============================================================================
    /** A skin's detail over a surface's own two coordinates (u once round, v along). */
    struct Relief
    {
        struct Point { float hu = 0, hv = 0; V3 colour; float hollow = 1.0f, gloss = 1.0f, thin = 1.0f; };
        struct Made { float height = 0.0f; V3 colour; float gloss = 1.0f, thin = 1.0f; };

        int w = 0, h = 0;
        bool tiled = false;                         // v goes round too
        /** make (u, v) gives the detail at a place. `hollowOver`: how wide a dip counts as one, as a share of the height. */
        template <typename Fn>
        void bake (int width, int height, Fn&& make, float hollowOver, float hollowDepth, const std::atomic<bool>* stop = nullptr)
        {
            w = width; h = height;
            std::vector<float> high ((size_t) (w * h));
            t.resize ((size_t) (w * h));
            auto byte = [] (float v) { return (std::uint8_t) (clamp01 (v) * 255.0f + 0.5f); };
            for (int y = 0; y < h; ++y)
            {
                if (stop != nullptr && stop->load (std::memory_order_relaxed)) return;
                for (int x = 0; x < w; ++x)
                {
                    const Made m = make (((float) x + 0.5f) / (float) w, ((float) y + 0.5f) / (float) h);
                    const auto i = (size_t) (y * w + x);
                    high[i] = m.height;
                    // (the colour is kept as its root, so the dark end has steps enough)
                    t[i].r = byte (std::sqrt (m.colour.x)); t[i].g = byte (std::sqrt (m.colour.y)); t[i].b = byte (std::sqrt (m.colour.z)); t[i].gloss = byte (m.gloss); t[i].thin = byte (m.thin);
                }
            }
            // slopes, per whole turn of u and whole length of v
            auto at = [&] (int i, int j) { return high[(size_t) ((tiled ? ((j % h) + h) % h : std::min (h - 1, std::max (0, j))) * w + ((i % w) + w) % w)]; };
            auto slopeU = [&] (int x, int y) { return (at (x + 1, y) - at (x - 1, y)) * 0.5f * (float) w; };
            auto slopeV = [&] (int x, int y) { return (at (x, y + 1) - at (x, y - 1)) * 0.5f * (float) h; };
            float most = 1.0e-6f;
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) most = std::max ({ most, std::abs (slopeU (x, y)), std::abs (slopeV (x, y)) });
            steepest = most / 32767.0f;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) { auto& p = t[(size_t) (y * w + x)]; p.hu = (std::int16_t) (slopeU (x, y) / steepest); p.hv = (std::int16_t) (slopeV (x, y) / steepest); }
            // hollows: how far a place lies under the ground around it
            std::vector<float> soft = high, other (high.size());
            const int r = std::max (1, (int) (hollowOver * (float) h));
            for (int pass = 0; pass < 2; ++pass)
            {
                for (int y = 0; y < h; ++y) { float s = 0; for (int k = -r; k <= r; ++k) s += soft[(size_t) (y * w + ((k % w) + w) % w)]; for (int x = 0; x < w; ++x) { other[(size_t) (y * w + x)] = s / (float) (2 * r + 1); s += soft[(size_t) (y * w + (x + r + 1) % w)] - soft[(size_t) (y * w + ((x - r) % w + w) % w)]; } }
                for (int x = 0; x < w; ++x) { float s = 0; for (int k = -r; k <= r; ++k) s += other[(size_t) (std::min (h - 1, std::max (0, k)) * w + x)]; for (int y = 0; y < h; ++y) { soft[(size_t) (y * w + x)] = s / (float) (2 * r + 1); s += other[(size_t) (std::min (h - 1, y + r + 1) * w + x)] - other[(size_t) (std::max (0, y - r) * w + x)]; } }
            }
            for (size_t i = 0; i < high.size(); ++i) t[i].hollow = byte (0.5f + 0.5f * std::tanh ((high[i] - soft[i]) / hollowDepth));
        }
        bool empty() const noexcept { return t.empty(); }
        Point at (float u, float v) const noexcept
        {
            u -= std::floor (u); if (tiled) v -= std::floor (v);
            const float fx = u * (float) w - 0.5f, fy = clamp01 (v) * (float) h - 0.5f;
            const int x = (int) std::floor (fx), y = (int) std::floor (fy);
            const float a = fx - (float) x, b = fy - (float) y;
            const int x0 = (x + w) % w, x1 = (x + 1) % w, y0 = tiled ? (y + h) % h : std::max (0, y), y1 = tiled ? (y + 1) % h : std::min (h - 1, y + 1);
            const Kept &p = t[(size_t) (y0 * w + x0)], &q = t[(size_t) (y0 * w + x1)], &r = t[(size_t) (y1 * w + x0)], &s = t[(size_t) (y1 * w + x1)];
            const float k0 = (1 - a) * (1 - b), k1 = a * (1 - b), k2 = (1 - a) * b, k3 = a * b;
            auto blend = [&] (auto m) { return k0 * (float) (p.*m) + k1 * (float) (q.*m) + k2 * (float) (r.*m) + k3 * (float) (s.*m); };
            Point o; o.hu = blend (&Kept::hu) * steepest; o.hv = blend (&Kept::hv) * steepest;
            const float cr = blend (&Kept::r) / 255.0f, cg = blend (&Kept::g) / 255.0f, cb = blend (&Kept::b) / 255.0f;
            o.colour = { cr * cr, cg * cg, cb * cb }; o.hollow = blend (&Kept::hollow) / 255.0f; o.gloss = blend (&Kept::gloss) / 255.0f; o.thin = blend (&Kept::thin) / 255.0f;
            return o;
        }
        /** Two states of one skin, and somewhere between them. */
        static Point between (const Relief& a, const Relief& b, float k, float u, float v) noexcept
        {
            if (k <= 0.002f) return a.at (u, v);
            if (k >= 0.998f) return b.at (u, v);
            const Point p = a.at (u, v), q = b.at (u, v);
            Point o; o.hu = mix (p.hu, q.hu, k); o.hv = mix (p.hv, q.hv, k); o.colour = mix (p.colour, q.colour, k); o.hollow = mix (p.hollow, q.hollow, k); o.gloss = mix (p.gloss, q.gloss, k); o.thin = mix (p.thin, q.thin, k);
            return o;
        }
    private:
        struct Kept { std::int16_t hu = 0, hv = 0; std::uint8_t r = 0, g = 0, b = 0, hollow = 0, gloss = 0, thin = 0; };
        std::vector<Kept> t;
        float steepest = 1.0f;
    };

    /** A normal leaned over by a height map's slopes, from how the surface's own coordinates run across the triangle. */
    inline V3 leaned (V3 n, V3 pu, V3 pv, float hu, float hv) noexcept
    {
        const V3 face = cross (pu, pv);
        const float area = dot (face, face);
        if (area < 1.0e-14f) return n;
        const float side = dot (face, n) < 0 ? -1.0f : 1.0f, inv = side / std::sqrt (area);
        // (steepest at about 50 degrees: past that a map is no longer a slope)
        V3 d = (cross (n, pv) * hu + cross (pu, n) * hv) * inv;
        const float steep = length (d);
        if (steep > 1.2f) d = d * (1.2f / steep);
        return unit (n + d);
    }

    //==============================================================================
    /** The light everything stands in. */
    struct Light
    {
        bool pale = false;                      // a light colour scheme
        V3 toLamp { 0.50f, 0.86f, -0.20f }, lamp, sky, ground, rim, toRim;
        V3 right, up, toEye;                    // the camera's: the windows stand beside it
        V3 window, windowAcross, windowUp;      // the large soft window, high on the left; a smaller one low on the right
        V3 second;

        void aim (const Camera& c)
        {
            right = c.right; up = c.upward; toEye = -c.forward;
            window = unit (toEye * 0.62f + up * 0.74f - right * 0.62f); windowAcross = unit (right - window * dot (right, window)); windowUp = cross (windowAcross, window) * -1.0f;
            if (dot (windowUp, up) < 0) windowUp = -windowUp;
            second = unit (toEye * 0.50f - up * 0.02f + right * 0.95f);
            toRim = unit (-toEye * 0.75f + up * 0.55f + right * 0.45f);
        }
        /** What a wet surface mirrors in a direction, softened (0 sharp to 1). The large window has four panes. */
        V3 mirrored (V3 d, float soft) const noexcept
        {
            const float rise = d.y;
            V3 c = mix (ground * 0.55f, sky, smooth (-0.35f - 0.4f * soft, 0.45f + 0.4f * soft, rise));
            const float w = dot (d, window);
            if (w > 0.2f)
            {
                const float x = dot (d, windowAcross) / w, y = dot (d, windowUp) / w, e = 0.025f + 0.55f * soft;
                const float box = smooth (0.36f + e, 0.36f - e, std::abs (x)) * smooth (0.46f + e, 0.46f - e, std::abs (y));
                const float bars = soft > 0.35f ? 1.0f : 1.0f - (1.0f - soft / 0.35f) * std::max (smooth (0.030f + 0.6f * soft, 0.012f, std::abs (x)), smooth (0.030f + 0.6f * soft, 0.012f, std::abs (y - 0.04f)));
                c = c + lamp * (box * bars * (1.05f - 0.55f * soft));
            }
            const float s = dot (d, second);
            c = c + (sky * 0.8f + lamp * 0.25f) * (smooth (0.955f - 0.30f * soft, 0.985f, s) * (0.75f - 0.45f * soft));
            return c;
        }
    };

    //==============================================================================
    /** Where a pass looks from: a place on the lens, a place in the pixel, a place on the lamp. */
    struct Shift { float x = 0, y = 0, lensX = 0, lensY = 0, lampA = 0, lampB = 0; };
    inline Shift shiftFor (int pass) noexcept
    {
        // a sequence that fills evenly at any length
        auto radical = [] (int n, int base) { float f = 1.0f, r = 0.0f; for (int i = n + 1; i > 0; i /= base) { f /= (float) base; r += f * (float) (i % base); } return r; };
        const float a = radical (pass, 5) * 2.0f * pi, r = std::sqrt (radical (pass, 7));
        return { radical (pass, 2) - 0.5f, radical (pass, 3) - 0.5f, r * std::cos (a), r * std::sin (a), radical (pass, 11) * 2.0f - 1.0f, radical (pass, 13) * 2.0f - 1.0f };
    }

    /** A camera with a lens: what lies at the distance it is set to is sharp, the rest is spread as the passes add up. */
    struct Lens : Camera
    {
        float open = 0.0f, set = 15.5f; Shift s; V3 from;
        Lens() = default;
        Lens (const View& v, int w_, int h_, float opening, float distance, Shift shift) : Camera (v, w_, h_), open (opening), set (distance), s (shift) { from = eye + right * (s.lensX * open) + upward * (s.lensY * open); }
        Spot see (V3 p) const noexcept
        {
            const V3 d = p - from;
            const float z = dot (d, forward), iw = z > 0.05f ? 1.0f / z : 0.0f;
            return { midX - s.x + (dot (d, right) * iw + s.lensX * open / set) * scale, midY - s.y - (dot (d, upward) * iw + s.lensY * open / set) * scale, iw };
        }
        V3 ray (float px, float py) const noexcept
        {
            const V3 far_ = eye + unit (forward * scale + right * (px + s.x - midX) + upward * (midY - py - s.y)) * (set / std::max (0.2f, dot (forward, unit (forward * scale + right * (px + s.x - midX) + upward * (midY - py - s.y)))));
            return unit (far_ - from);
        }
    };

    //==============================================================================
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

    /** The lamp's view of things that stand still: what hides what from it. */
    struct LampMap
    {
        int size = 0; float half = 10.5f; V3 middle, right, up, along;
        std::vector<float> far;

        /** `places`: any row of things that begin with their place. */
        template <typename Point>
        void draw (const std::vector<Point>& points, const std::vector<std::uint32_t>& triangles, V3 toLamp, int cells)
        {
            size = cells;
            along = -toLamp; right = unit (cross (along, V3 { 0, 1, 0.001f })); up = cross (right, along);
            far.assign ((size_t) (size * size), 1.0e9f);
            std::vector<V3> at (points.size());
            for (size_t i = 0; i < at.size(); ++i) at[i] = on (points[i].p);
            for (size_t n = 0; n + 2 < triangles.size(); n += 3)
            {
                const auto &a = at[triangles[n]], &b = at[triangles[n + 1]], &c = at[triangles[n + 2]];
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (std::abs (area) < 1.0e-6f) continue;
                const float inv = 1.0f / area;
                const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (size - 1, (int) std::floor (std::max ({ a.x, b.x, c.x }))), y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (size - 1, (int) std::floor (std::max ({ a.y, b.y, c.y })));
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x)
                    {
                        const float px = (float) x + 0.5f, py = (float) y + 0.5f, l0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv, l1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv, l2 = 1.0f - l0 - l1;
                        if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                        auto& f = far[(size_t) (y * size + x)]; f = std::min (f, l0 * a.z + l1 * b.z + l2 * c.z);
                    }
            }
        }
        V3 on (V3 p) const noexcept { p = p - middle; return { (dot (p, right) / half * 0.5f + 0.5f) * (float) size, (dot (p, up) / half * 0.5f + 0.5f) * (float) size, dot (p, along) }; }
        float lit (V3 p) const noexcept
        {
            const V3 q = on (p); const int x = (int) q.x, y = (int) q.y;
            if (x < 1 || y < 1 || x >= size - 1 || y >= size - 1) return 1.0f;
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += clamp01 (1.0f + (far[(size_t) ((y + (k >> 1)) * size + x + (k & 1))] - q.z + 0.035f) * 30.0f);
            return s * 0.25f;
        }
    };

    /** A ground that stands still, drawn pass by pass. What is in it, and how a point of it looks, are its own (below). A pass
        may be put down in the middle (`stop`) and is taken up again by the next call. */
    class Ground
    {
    public:
        const std::atomic<bool>* stop = nullptr;
        virtual ~Ground() = default;
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }
        int passes() const noexcept { return canvas.passes; }

        /** One more pass: the picture is the mean of those so far. */
        void pass()
        {
            if (row == 0 && ! begun()) return;
            const int k = canvas.passes; const float share = 1.0f / (float) (k + 1);
            if (k == 0 && row == 0) spread.assign ((size_t) (w * h), 0.0f);
            for (; row < h && ! stopped(); ++row)
                for (int x = 0; x < w; ++x)
                {
                    const auto at = (size_t) (row * w + x); const auto id = nearest[at];
                    V3 c = seen (id, (float) x + 0.5f, (float) row + 0.5f, lens.ray ((float) x + 0.5f, (float) row + 0.5f));
                    c = { std::min (c.x, 9.0f), std::min (c.y, 9.0f), std::min (c.z, 9.0f) };
                    auto& to = canvas.c[at]; to = to + (c - to) * share;
                    const float iw = id == none ? beyond : depth[at];
                    spread[at] += (lens.open * std::abs (iw - 1.0f / focus) * lens.scale - spread[at]) * share;
                }
            if (row >= h) { canvas.passes = k + 1; row = 0; }
        }
        /** The mean, with what so few passes leave between their places on the lens filled in. */
        void settle (Canvas& out) const
        {
            out.w = w; out.h = h; out.passes = canvas.passes;
            if (coarse || canvas.passes == 0) { out.c = canvas.c; return; }
            const float k = 1.30f / std::sqrt ((float) canvas.passes);
            Canvas half; half.c.resize (canvas.c.size()); out.c.resize (canvas.c.size());
            for (int way = 0; way < 2; ++way)
            {
                const auto& from = way == 0 ? canvas.c : half.c; auto& to = way == 0 ? half.c : out.c;
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x)
                    {
                        const auto at = (size_t) (y * w + x); const float r = std::min (14.0f, spread[at] * k); const int n = (int) std::ceil (r);
                        if (r < 0.35f) { to[at] = from[at]; continue; }
                        V3 s; float all = 0.0f;
                        for (int i = -n; i <= n; ++i)
                        {
                            const int a = way == 0 ? x + i : x, b = way == 0 ? y : y + i;
                            if (a < 0 || b < 0 || a >= w || b >= h) continue;
                            const auto o = (size_t) (b * w + a);
                            // (a sharp place gives nothing to a blurred one beside it)
                            const float g = std::exp (-2.0f * (float) (i * i) / (r * r)) * std::min (1.0f, 0.08f + spread[o] / std::max (0.5f, spread[at]));
                            s = s + from[o] * g; all += g;
                        }
                        to[at] = s * (1.0f / all);
                    }
            }
        }

    protected:
        static constexpr std::uint32_t none = 0xffffffffu, round = 0x40000000u;          // from `round` on: round things of its own
        View view; int w = 0, h = 0; bool coarse = false;
        float opening = 0.40f, focus = 14.6f, beyond = 1.0f / 22.0f;                      // beyond: one over how far away it is where there is nothing
        Lens lens; Shift shift;
        std::vector<float> depth, spread;
        std::vector<std::uint32_t> nearest;
        std::vector<Camera::Spot> spots;

        void start (const View& v, int width, int height, bool plain) { view = v; w = width; h = height; coarse = plain; canvas.size (w, h); row = 0; }

        /** The light of this pass, its shadows, and everything drawn into `nearest` with see() and disc(). False: put down
            before the end, and to be done over. */
        virtual bool things() = 0;
        /** What a point of the picture shows: a triangle, a round thing, or none. */
        virtual V3 seen (std::uint32_t id, float px, float py, V3 ray) const = 0;

        template <typename Point>
        void see (const std::vector<Point>& points, const std::vector<std::uint32_t>& triangles)
        {
            spots.resize (points.size());
            for (size_t i = 0; i < points.size(); ++i) spots[i] = lens.see (points[i].p);
            const auto count = (std::uint32_t) (triangles.size() / 3);
            for (std::uint32_t n = 0; n < count; ++n)
            {
                const auto &a = spots[triangles[n * 3]], &b = spots[triangles[n * 3 + 1]], &c = spots[triangles[n * 3 + 2]];
                if (a.iw <= 0.035f || b.iw <= 0 || c.iw <= 0) continue;
                const int x0 = std::max (0, (int) std::ceil (std::min ({ a.x, b.x, c.x }) - 0.5f)), x1 = std::min (w - 1, (int) std::floor (std::max ({ a.x, b.x, c.x }) - 0.5f));
                const int y0 = std::max (0, (int) std::ceil (std::min ({ a.y, b.y, c.y }) - 0.5f)), y1 = std::min (h - 1, (int) std::floor (std::max ({ a.y, b.y, c.y }) - 0.5f));
                if (x0 > x1 || y0 > y1) continue;
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (std::abs (area) < 1.0e-6f) continue;
                const float inv = 1.0f / area, ex0 = (c.x - b.x) * inv, ey0 = (c.y - b.y) * inv, ex1 = (a.x - c.x) * inv, ey1 = (a.y - c.y) * inv;
                for (int y = y0; y <= y1; ++y)
                {
                    const float py = (float) y + 0.5f;
                    for (int x = x0; x <= x1; ++x)
                    {
                        const float px = (float) x + 0.5f, l0 = ex0 * (py - b.y) - ey0 * (px - b.x), l1 = ex1 * (py - c.y) - ey1 * (px - c.x), l2 = 1.0f - l0 - l1;
                        if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                        const float iw = l0 * a.iw + l1 * b.iw + l2 * c.iw;
                        const auto at = (size_t) (y * w + x);
                        if (iw > depth[at]) { depth[at] = iw; nearest[at] = n; }
                    }
                }
            }
        }
        /** A ball, drawn as a round thing. */
        void disc (V3 p, float radius, std::uint32_t number)
        {
            const auto s = lens.see (p);
            if (s.iw <= 0.035f) return;
            const float r = radius * lens.scale * s.iw; if (r < 0.7f) return;
            for (int y = std::max (0, (int) (s.y - r)); y <= std::min (h - 1, (int) (s.y + r)); ++y)
                for (int x = std::max (0, (int) (s.x - r)); x <= std::min (w - 1, (int) (s.x + r)); ++x)
                {
                    const float dx = ((float) x + 0.5f - s.x) / r, dy = ((float) y + 0.5f - s.y) / r, q = dx * dx + dy * dy;
                    if (q >= 1.0f) continue;
                    const float z = 1.0f / s.iw - radius * std::sqrt (1.0f - q), iw = 1.0f / z; const auto at = (size_t) (y * w + x);
                    if (iw > depth[at]) { depth[at] = iw; nearest[at] = round + number; }
                }
        }
        /** How far a point of a triangle on the screen is towards each of its corners, in space. */
        void shares (const std::vector<std::uint32_t>& t, std::uint32_t id, float px, float py, float& l0, float& l1, float& l2) const noexcept
        {
            const auto &a = spots[t[id * 3]], &b = spots[t[id * 3 + 1]], &c = spots[t[id * 3 + 2]];
            const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            l0 = clamp01 (((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv); l1 = std::min (1.0f - l0, clamp01 (((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv)); l2 = 1.0f - l0 - l1;
            l0 *= a.iw; l1 *= b.iw; l2 *= c.iw; const float r = 1.0f / (l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
        }

    private:
        Canvas canvas; int row = 0;
        /** What a pass needs before its first row: the shadows, and what is nearest at every pixel. */
        bool begun()
        {
            shift = coarse ? Shift {} : shiftFor (canvas.passes);
            lens = Lens (view, w, h, coarse ? 0.0f : opening, focus, shift);
            nearest.assign ((size_t) (w * h), none); depth.assign ((size_t) (w * h), 0.0f);
            return things();
        }
    };
}
