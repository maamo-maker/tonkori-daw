#pragma once

#include "../CreatureSpace.h"
#include <array>
#include <cstring>
#include <functional>
#include <string>

/*  The figure of a plug-in: a machine or an instrument that does with its parts what the plug-in does with the sound.
    Standard C++ only, no JUCE, no graphics-card code. Every surface comes from formulas.

      Stuff    What a thing is made of: its colour, whether it is metal, how rough, and the marks its making left on it.
      Shape    A surface as triangles. Maker makes them: turned, extruded, bent from rod, wound into springs, cut into teeth.
               Every edge is broken, as a machinist breaks it, so that it catches the light.
      Scene    Bodies of one stuff each. A body that moves has a place (x) that is set for every picture. */

namespace tonkori::fx::figure
{
    using creature::V3; using creature::Xf; using creature::View; using creature::Camera; using creature::Box;
    using creature::dot; using creature::cross; using creature::unit; using creature::length; using creature::mix; using creature::smooth; using creature::clamp01; using creature::hue; using creature::hash; using creature::noise; using creature::pi;

    struct P2 { float x = 0, y = 0; };

    //==============================================================================
    enum class Grain : std::uint8_t { none, turned, brushed, cast, stone, wood, scale, leather, wound, printed, rings };
    struct Stuff
    {
        V3 base { 0.5f, 0.5f, 0.5f };
        float metal = 0.0f, rough = 0.4f;
        Grain grain = Grain::none;
        float count = 90.0f, depth = 0.5f;          // of its marks: how many across, how deep
        float clear = 0.0f;                         // 0 solid; to 1, how much is seen through it
        float coat = 0.0f;                          // a layer of varnish over it
        V3 second { 0, 0, 0 };                      // the colour of its marks (a scale's lines, wood's dark rings)
    };
    namespace of
    {
        inline Stuff steel (float rough = 0.22f)   { Stuff s; s.base = { 0.58f, 0.57f, 0.55f }; s.metal = 1; s.rough = rough; s.grain = Grain::turned; s.count = 70; s.depth = 0.35f; return s; }
        inline Stuff brushed (float rough = 0.30f) { auto s = steel (rough); s.grain = Grain::brushed; s.count = 120; s.depth = 0.5f; return s; }
        inline Stuff chrome()                      { auto s = steel (0.06f); s.base = { 0.66f, 0.66f, 0.67f }; s.grain = Grain::none; return s; }
        inline Stuff brass (float rough = 0.20f)   { auto s = steel (rough); s.base = { 0.86f, 0.60f, 0.26f }; return s; }
        inline Stuff bronze (float rough = 0.34f)  { auto s = steel (rough); s.base = { 0.52f, 0.33f, 0.17f }; s.grain = Grain::cast; s.depth = 0.25f; return s; }
        inline Stuff copper (float rough = 0.24f)  { auto s = steel (rough); s.base = { 0.86f, 0.43f, 0.27f }; return s; }
        inline Stuff gun (float rough = 0.34f)     { auto s = steel (rough); s.base = { 0.105f, 0.108f, 0.115f }; s.depth = 0.3f; return s; }
        inline Stuff iron()                        { Stuff s; s.base = { 0.115f, 0.118f, 0.125f }; s.metal = 0.45f; s.rough = 0.50f; s.grain = Grain::cast; s.depth = 0.55f; return s; }
        inline Stuff enamel (V3 c)                 { Stuff s; s.base = c; s.rough = 0.40f; s.coat = 1.0f; s.grain = Grain::cast; s.depth = 0.05f; return s; }
        /** The deep enamel of a good machine: green near black, ink blue, oxblood, or grey. */
        inline Stuff green()                       { return enamel ({ 0.012f, 0.034f, 0.028f }); }
        inline Stuff ink()                         { return enamel ({ 0.013f, 0.022f, 0.045f }); }
        inline Stuff oxblood()                     { return enamel ({ 0.085f, 0.013f, 0.012f }); }
        inline Stuff grey()                        { return enamel ({ 0.085f, 0.090f, 0.095f }); }
        inline Stuff polished (Stuff s)            { s.grain = Grain::none; s.rough = 0.07f; return s; }
        inline Stuff ebonite()                     { return enamel ({ 0.018f, 0.018f, 0.020f }); }
        inline Stuff ivory()                       { Stuff s; s.base = hue (0xe9dfc6); s.rough = 0.45f; s.coat = 0.35f; return s; }
        inline Stuff glass (V3 tint = { 0.94f, 0.97f, 0.97f }, float clear = 0.94f) { Stuff s; s.base = tint; s.rough = 0.03f; s.clear = clear; return s; }
        inline Stuff stone (V3 c)                  { Stuff s; s.base = c; s.rough = 0.72f; s.grain = Grain::stone; s.depth = 0.6f; return s; }
        inline Stuff walnut()                      { Stuff s; s.base = hue (0x6b4226); s.second = hue (0x2c180c); s.rough = 0.46f; s.coat = 0.55f; s.grain = Grain::wood; s.count = 9; s.depth = 0.2f; return s; }
        inline Stuff spruce()                      { Stuff s; s.base = hue (0xc89a5f); s.second = hue (0x8f6231); s.rough = 0.44f; s.coat = 0.6f; s.grain = Grain::wood; s.count = 26; s.depth = 0.12f; return s; }
        inline Stuff leather (V3 c)                { Stuff s; s.base = c; s.rough = 0.55f; s.grain = Grain::leather; s.depth = 0.6f; return s; }
        inline Stuff wire (V3 c)                   { Stuff s; s.base = c; s.metal = 1; s.rough = 0.26f; s.grain = Grain::wound; s.count = 40; s.depth = 1.0f; return s; }
        inline Stuff matt (V3 c, float rough = 0.7f) { Stuff s; s.base = c; s.rough = rough; return s; }
        /** Light that hangs in the air, a beam or a glow: nothing but its body's glow, brighter where more of it is looked through. How sharp its edge is, and how much it fades towards v = 1. */
        inline Stuff air (float edge = 1.5f, float fade = 0.0f) { Stuff s; s.clear = 2; s.rough = edge; s.depth = fade; return s; }
        /** An engraved scale: so many divisions along u, longer at every fifth and tenth. */
        inline Stuff scale (Stuff on, V3 ink, float divisions) { on.grain = Grain::scale; on.count = divisions; on.second = ink; return on; }
    }

    //==============================================================================
    struct Vtx { V3 p, n; float u = 0, v = 0; };
    struct Tri { std::uint32_t a, b, c; };
    struct Shape { std::vector<Vtx> v; std::vector<Tri> t; void clear() { v.clear(); t.clear(); } };

    /** Makes shapes, each added to what is there. x: where the next one is put. */
    class Maker
    {
    public:
        explicit Maker (Shape& s) : o (s) {}
        Xf x;
        Maker& to (float px, float py, float pz) { x = {}; x.t = { px, py, pz }; return *this; }
        Maker& at (const Xf& f) { x = f; return *this; }
        /** Its own axis (y) along a direction. */
        static Xf along (V3 from, V3 d)
        {
            Xf f; f.cy = unit (d); f.cx = unit (cross (std::abs (f.cy.y) < 0.95f ? V3 { 0, 1, 0 } : V3 { 1, 0, 0 }, f.cy)); f.cz = cross (f.cx, f.cy); f.t = from; return f;
        }

        /** A grid of points with their directions. */
        template <typename Fn> Maker& sheet (int nu, int nv, Fn&& fn, bool flip = false)
        {
            const auto base = (std::uint32_t) o.v.size();
            for (int j = 0; j <= nv; ++j) for (int i = 0; i <= nu; ++i) { Vtx q; q.u = (float) i / (float) nu; q.v = (float) j / (float) nv; fn (q.u, q.v, q); q.p = x.point (q.p); q.n = x.dir (q.n); o.v.push_back (q); }
            for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i)
            {
                const auto a = base + (std::uint32_t) (j * (nu + 1) + i), b = a + 1, c = a + (std::uint32_t) nu + 1, d = c + 1;
                if (flip) { o.t.push_back ({ a, d, b }); o.t.push_back ({ a, c, d }); } else { o.t.push_back ({ a, b, d }); o.t.push_back ({ a, d, c }); }
            }
            return *this;
        }

        /** Turned round y: the outline from bottom to top on the outside (radius, height). Corners are broken by `edge`. */
        Maker& turned (const std::vector<P2>& outline, int round = 72, float edge = 0.02f, float from = 0.0f, float to = 2.0f * pi)
        {
            struct Row { P2 p, n; float v; }; std::vector<Row> rows; float all = 0; for (size_t i = 1; i < outline.size(); ++i) all += dist (outline[i - 1], outline[i]);
            float run = 0; const size_t n = outline.size();
            for (size_t i = 0; i + 1 < n; ++i)
            {
                const P2 a = outline[i], b = outline[i + 1]; const float l = std::max (1.0e-6f, dist (a, b)); const P2 d { (b.x - a.x) / l, (b.y - a.y) / l }, out { d.y, -d.x };
                const float e0 = i == 0 ? 0.0f : std::min (edge, 0.45f * l), e1 = i + 2 == n ? 0.0f : std::min (edge, 0.45f * l);
                auto put = [&] (float s, P2 nn) { rows.push_back ({ { a.x + d.x * s, a.y + d.y * s }, nn, (run + s) / std::max (1.0e-6f, all) }); };
                put (e0, out); put (l - e1, out);
                if (i + 2 < n)
                {
                    // the corner: a small arc from this side's direction to the next one's
                    const P2 c = outline[i + 2]; const float l2 = std::max (1.0e-6f, dist (b, c)); const P2 d2 { (c.x - b.x) / l2, (c.y - b.y) / l2 }, out2 { d2.y, -d2.x }; const float e2 = std::min (edge, 0.45f * l2);
                    if (d.x * d2.x + d.y * d2.y > 0.9f) { auto& last = rows.back(); last.n = norm ({ out.x + out2.x, out.y + out2.y }); last.p = b; }
                    else for (int k = 1; k <= 2; ++k)
                    {
                        const float t = (float) k / 3.0f, m = 1 - t; const P2 p0 { b.x - d.x * e1, b.y - d.y * e1 }, p2 { b.x + d2.x * e2, b.y + d2.y * e2 };
                        rows.push_back ({ { m * m * p0.x + 2 * m * t * b.x + t * t * p2.x, m * m * p0.y + 2 * m * t * b.y + t * t * p2.y }, norm ({ out.x * m + out2.x * t, out.y * m + out2.y * t }), (run + l) / std::max (1.0e-6f, all) });
                    }
                }
                run += l;
            }
            const auto base = (std::uint32_t) o.v.size(); const int m = (int) rows.size();
            for (auto& r : rows) for (int i = 0; i <= round; ++i)
            {
                const float a = from + (to - from) * (float) i / (float) round, c = std::cos (a), s = std::sin (a); Vtx q; q.p = x.point ({ r.p.x * c, r.p.y, r.p.x * s }); q.n = x.dir (unit ({ r.n.x * c, r.n.y, r.n.x * s })); q.u = (float) i / (float) round; q.v = r.v; o.v.push_back (q);
            }
            for (int j = 0; j + 1 < m; ++j) for (int i = 0; i < round; ++i)
            {
                const auto a = base + (std::uint32_t) (j * (round + 1) + i), b = a + 1, c = a + (std::uint32_t) round + 1, d = c + 1; o.t.push_back ({ a, d, b }); o.t.push_back ({ a, c, d });
            }
            return *this;
        }
        /** A solid round of a radius from y0 to y1. */
        Maker& disc (float r, float y0, float y1, int round = 72, float edge = 0.02f) { return turned ({ { 0, y0 }, { r, y0 }, { r, y1 }, { 0, y1 } }, round, edge); }
        Maker& ringed (float inner, float outer, float y0, float y1, int round = 72, float edge = 0.02f) { return turned ({ { inner, y1 }, { inner, y0 }, { outer, y0 }, { outer, y1 }, { inner, y1 } }, round, edge); }
        Maker& ball (V3 c, float r, int round = 40) { const auto keep = x; x = x * moved (c); std::vector<P2> p; const int n = round / 2; for (int i = 0; i <= n; ++i) { const float a = pi * ((float) i / (float) n - 0.5f); p.push_back ({ r * std::max (0.0f, std::cos (a)), r * std::sin (a) }); } turned (p, round, 0.0f); x = keep; return *this; }
        /** A ball stretched along each axis. */
        Maker& egg (V3 c, V3 r, int round = 40) { return sheet (round, round / 2, [&] (float u, float v, Vtx& q) { const float a = u * 2 * pi, b = (v - 0.5f) * pi; const V3 d { std::cos (b) * std::cos (a), std::sin (b), std::cos (b) * std::sin (a) }; q.p = c + d * r; q.n = unit (V3 { d.x / r.x, d.y / r.y, d.z / r.z }); }, true); }
        /** A wire through points, rounded at its bends. */
        Maker& wire (const std::vector<V3>& p, float r, int round = 10)
        {
            const int n = (int) p.size() - 1; return bent (n * 14, round, [&] (float t) { const float f = t * (float) n; const int i = std::min (n - 1, (int) f); const float a = f - (float) i; auto at = [&] (int k) { return p[(size_t) std::max (0, std::min (n, k))]; }; const V3 p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2); return (p1 * 2 + (p2 - p0) * a + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (a * a) + (p1 * 3 - p0 - p2 * 3 + p3) * (a * a * a)) * 0.5f; }, [&] (float) { return r; });
        }
        Maker& rod (V3 a, V3 b, float r, int round = 24, float edge = 0.012f) { const auto keep = x; x = x * along (a, b - a); disc (r, 0, length (b - a), round, std::min (edge, r * 0.4f)); x = keep; return *this; }
        Maker& taper (V3 a, V3 b, float r0, float r1, int round = 24) { const auto keep = x; x = x * along (a, b - a); const float l = length (b - a); turned ({ { 0, 0 }, { r0, 0 }, { r1, l }, { 0, l } }, round, std::min (0.012f, 0.4f * std::min (r0, r1))); x = keep; return *this; }

        /** A block with rounded edges: its middle and its three half sizes. */
        Maker& block (V3 c, V3 h, float edge = 0.02f)
        {
            edge = std::min (edge, 0.98f * std::min ({ h.x, h.y, h.z })); const V3 in { h.x - edge, h.y - edge, h.z - edge }; static const float an[4] { -0.7853982f, -0.35f, 0, 0 }; (void) an;
            const float s[6] { -1, -0.4142f, 0, 0, 0.4142f, 1 };
            for (int f = 0; f < 6; ++f)
            {
                const int ax = f / 2, bx = (ax + 1) % 3, cx = (ax + 2) % 3; const float sign = f & 1 ? 1.0f : -1.0f; const auto base = (std::uint32_t) o.v.size(); auto get = [] (const V3& v, int k) { return k == 0 ? v.x : (k == 1 ? v.y : v.z); }; auto set = [] (V3& v, int k, float q) { (k == 0 ? v.x : (k == 1 ? v.y : v.z)) = q; };
                for (int j = 0; j < 6; ++j) for (int i = 0; i < 6; ++i)
                {
                    V3 core, d; set (core, ax, sign * get (in, ax)); set (core, bx, (i < 3 ? -1.0f : 1.0f) * get (in, bx)); set (core, cx, (j < 3 ? -1.0f : 1.0f) * get (in, cx)); set (d, ax, sign); set (d, bx, s[i]); set (d, cx, s[j]); d = unit (d);
                    Vtx q; const V3 p = core + d * edge; q.p = x.point (c + p); q.n = x.dir (d); const float lu = std::max (h.x, std::max (h.y, h.z)); q.u = 0.5f + 0.5f * get (p, bx) / lu; q.v = 0.5f + 0.5f * get (p, cx) / lu; if (get (h, cx) > get (h, bx)) std::swap (q.u, q.v); o.v.push_back (q);
                }
                for (int j = 0; j < 5; ++j) for (int i = 0; i < 5; ++i) { const auto a = base + (std::uint32_t) (j * 6 + i), b = a + 1, e = a + 6, g = e + 1; if (sign > 0) { o.t.push_back ({ a, b, g }); o.t.push_back ({ a, g, e }); } else { o.t.push_back ({ a, g, b }); o.t.push_back ({ a, e, g }); } }
            }
            return *this;
        }

        /** A rod bent along a line; r may change along it. */
        template <typename Line, typename Wide> Maker& bent (int along_, int round, Line&& line, Wide&& wide, bool ends = true)
        {
            V3 side { 0, 0, 0 }; const auto base = (std::uint32_t) o.v.size(); float run = 0; V3 before = line (0.0f);
            for (int j = 0; j <= along_; ++j)
            {
                const float t = (float) j / (float) along_, e = 0.5f / (float) along_; const V3 p = line (t), d = unit (line (std::min (1.0f, t + e)) - line (std::max (0.0f, t - e)));
                if (j == 0) side = unit (cross (d, std::abs (d.y) < 0.9f ? V3 { 0, 1, 0 } : V3 { 1, 0, 0 })); else side = unit (side - d * dot (side, d)); const V3 up = cross (side, d); const float r = wide (t); run += length (p - before); before = p;
                for (int i = 0; i <= round; ++i) { const float a = 2 * pi * (float) i / (float) round; const V3 n = side * std::cos (a) + up * std::sin (a); Vtx q; q.p = x.point (p + n * r); q.n = x.dir (n); q.u = (float) i / (float) round; q.v = run; o.v.push_back (q); }
            }
            for (int j = 0; j < along_; ++j) for (int i = 0; i < round; ++i) { const auto a = base + (std::uint32_t) (j * (round + 1) + i), b = a + 1, c = a + (std::uint32_t) round + 1, d = c + 1; o.t.push_back ({ a, b, d }); o.t.push_back ({ a, d, c }); }
            if (ends) for (int k = 0; k < 2; ++k)
            {
                const float t = (float) k; const V3 p = line (t), d = unit (line (std::min (1.0f, t + 0.002f)) - line (std::max (0.0f, t - 0.002f))) * (k ? 1.0f : -1.0f); const auto c = (std::uint32_t) o.v.size(); Vtx q; q.p = x.point (p); q.n = x.dir (d); o.v.push_back (q);
                for (int i = 0; i <= round; ++i) { auto r = o.v[base + (std::uint32_t) ((k ? along_ : 0) * (round + 1) + i)]; r.n = x.dir (d); o.v.push_back (r); }
                for (int i = 0; i < round; ++i) { const auto a = c + 1 + (std::uint32_t) i; if (k) o.t.push_back ({ c, a + 1, a }); else o.t.push_back ({ c, a, a + 1 }); }
            }
            return *this;
        }
        /** A coil spring between two points: its radius, its wire, its turns, with flat ends. */
        Maker& spring (V3 a, V3 b, float radius, float wire, float turns, int per = 22, int round = 9)
        {
            const Xf f = along (a, b - a); const float l = length (b - a);
            return bent ((int) (turns * (float) per), round, [&] (float t) { const float w = t * turns * 2 * pi, flat = 0.9f / turns; const float y = t < flat ? 0.5f * t * t / flat : (t > 1 - flat ? 1 - flat - 0.5f * (1 - t) * (1 - t) / flat + 0.0f : t - 0.5f * flat); return f.point ({ radius * std::cos (w), wire + (l - 2 * wire) * y / (1 - flat), radius * std::sin (w) }); }, [&] (float) { return wire; });
        }

        /** A plate whose outline is a distance from the middle at every angle (a gear, a cam), with a hole, from y0 to y1. */
        template <typename Fn> Maker& cut (Fn&& outer, float hole, float y0, float y1, int round, float edge = 0.015f)
        {
            struct Q { float r; float c, s; V3 n; }; std::vector<Q> q ((size_t) round + 1); 
            for (int i = 0; i <= round; ++i) { const float a = 2 * pi * (float) i / (float) round; q[(size_t) i] = { outer (a), std::cos (a), std::sin (a), {} }; }
            for (int i = 0; i <= round; ++i) { const auto &a = q[(size_t) (i == 0 ? round - 1 : i - 1)], &b = q[(size_t) (i == round ? 1 : i + 1)]; const V3 d { b.r * b.c - a.r * a.c, 0, b.r * b.s - a.r * a.s }; q[(size_t) i].n = unit (V3 { d.z, 0, -d.x }); }
            auto row = [&] (float in, float y, float up, bool side) { const auto base = (std::uint32_t) o.v.size(); for (int i = 0; i <= round; ++i) { const auto& k = q[(size_t) i]; Vtx w; w.p = x.point (V3 { k.r * k.c, y, k.r * k.s } - k.n * in); w.n = x.dir (unit (k.n * (side ? 1.0f : 0.0f) + V3 { 0, up, 0 })); w.u = (float) i / (float) round; w.v = side ? (y - y0) / (y1 - y0) : 1.0f; o.v.push_back (w); } return base; };
            auto hub = [&] (float y, float up) { const auto base = (std::uint32_t) o.v.size(); for (int i = 0; i <= round; ++i) { const auto& k = q[(size_t) i]; Vtx w; w.p = x.point ({ hole * k.c, y, hole * k.s }); w.n = x.dir ({ 0, up, 0 }); w.u = (float) i / (float) round; w.v = 0; o.v.push_back (w); } return base; };
            auto join = [&] (std::uint32_t a, std::uint32_t b) { for (int i = 0; i < round; ++i) { const auto p = a + (std::uint32_t) i, r = b + (std::uint32_t) i; o.t.push_back ({ p, r + 1, p + 1 }); o.t.push_back ({ p, r, r + 1 }); } };
            const auto b0 = hub (y0, -1), b1 = row (edge, y0, -1, false); join (b0, b1); const auto c0 = row (edge, y0, -0.7f, true), c1 = row (0, y0 + edge, 0, true), c2 = row (0, y1 - edge, 0, true), c3 = row (edge, y1, 0.7f, true); join (c0, c1); join (c1, c2); join (c2, c3); const auto t1 = row (edge, y1, 1, false), t0 = hub (y1, 1); join (t1, t0);
            if (hole > 0.0f) { const auto keep = x; turned ({ { hole, y1 }, { hole, y0 } }, std::min (round, 72), 0); x = keep; }
            return *this;
        }
        /** A spur gear: its pitch radius, its teeth, its hole, its width. */
        Maker& gear (float pitch, int teeth, float hole, float y0, float y1, float edge = 0.012f)
        {
            const float m = 2 * pitch / (float) teeth; return cut ([=] (float a) { float t = a * (float) teeth / (2 * pi); t -= std::floor (t); const float d = std::abs (t - 0.5f) * 2.0f; return pitch - 1.12f * m + 2.05f * m * smooth (0.70f, 0.26f, d); }, hole, y0, y1, teeth * 14, edge);
        }
        /** An outline in a plane (x, y), as thick as from z0 to z1; it must be seen whole from its middle. */
        Maker& plate (const std::vector<P2>& outline, float z0, float z1, float edge = 0.015f)
        {
            const int n = (int) outline.size(); P2 m; for (auto& p : outline) { m.x += p.x / (float) n; m.y += p.y / (float) n; } float area = 0; for (int i = 0; i < n; ++i) { const auto &a = outline[(size_t) i], &b = outline[(size_t) ((i + 1) % n)]; area += a.x * b.y - b.x * a.y; } const float s = area > 0 ? 1.0f : -1.0f; float big = 0; for (auto& p : outline) big = std::max (big, dist (p, m));
            auto tri = [&] (std::uint32_t a, std::uint32_t b, std::uint32_t c) { if (s > 0) o.t.push_back ({ a, b, c }); else o.t.push_back ({ a, c, b }); };
            for (int i = 0; i < n; ++i)
            {
                const P2 z = outline[(size_t) ((i + n - 1) % n)], a = outline[(size_t) i], b = outline[(size_t) ((i + 1) % n)], c = outline[(size_t) ((i + 2) % n)]; auto side = [s] (P2 p, P2 q) { const float l = std::max (1.0e-6f, dist (p, q)); return P2 { s * (q.y - p.y) / l, -s * (q.x - p.x) / l }; };
                const P2 n0 = side (z, a), n1 = side (a, b), n2 = side (b, c); auto near_ = [] (P2 p, P2 q) { return p.x * q.x + p.y * q.y > 0.80f ? norm ({ p.x + q.x, p.y + q.y }) : q; }; const P2 na = near_ (n0, n1), nb = near_ (n2, n1); const P2 ma = norm ({ n0.x + n1.x, n0.y + n1.y }), mb = norm ({ n1.x + n2.x, n1.y + n2.y });
                auto add = [&] (P2 p, P2 mitre, P2 nn, float in, float zz, float nz) { Vtx w; w.p = x.point ({ p.x - mitre.x * in, p.y - mitre.y * in, zz }); w.n = x.dir (unit ({ nn.x, nn.y, nz })); w.u = 0.5f + 0.5f * (p.x - m.x) / big; w.v = 0.5f + 0.5f * (p.y - m.y) / big; o.v.push_back (w); return (std::uint32_t) o.v.size() - 1; };
                const float z4[4] { z0, z0 + edge, z1 - edge, z1 }, in4[4] { edge, 0, 0, edge }, nz4[4] { -0.8f, 0, 0, 0.8f }; std::uint32_t pa = 0, pb = 0;
                for (int k = 0; k < 4; ++k) { const auto qa = add (a, ma, na, in4[k], z4[k], nz4[k]), qb = add (b, mb, nb, in4[k], z4[k], nz4[k]); if (k > 0) { tri (pa, pb, qb); tri (pa, qb, qa); } pa = qa; pb = qb; }
                for (int f = 0; f < 2; ++f) { const float zz = f ? z1 : z0, nz = f ? 1.0f : -1.0f; const auto c0 = add (m, {}, {}, 0, zz, nz), qa = add (a, ma, {}, edge, zz, nz), qb = add (b, mb, {}, edge, zz, nz); if (f) tri (c0, qa, qb); else tri (c0, qb, qa); }
            }
            return *this;
        }
        static Xf moved (V3 p) { Xf f; f.t = p; return f; }

    private:
        Shape& o;
        static float dist (P2 a, P2 b) { return std::hypot (a.x - b.x, a.y - b.y); }
        static P2 norm (P2 a) { const float l = std::max (1.0e-9f, std::hypot (a.x, a.y)); return { a.x / l, a.y / l }; }
    };

    //==============================================================================
    struct Body
    {
        Shape shape; Stuff stuff; int part = 0;
        bool moves = false, casts = true, shown = true, thin = false;      // thin: a sheet that is seen from both sides
        Xf x; V3 glow;                              // where it is, and light of its own (both set for every picture when it moves)
        std::vector<Vtx> now;                       // the painter's: where it is, in the scene
    };
    /** A light of a thing's own: where it is, what colour, how far it reaches. How bright is set for every picture. */
    struct Lamp { V3 at, colour { 1, 1, 1 }; float reach = 1.0f, bright = 0.0f; };

    struct Scene
    {
        std::vector<Body> bodies; std::vector<Lamp> lamps;      // at most three lamps
        View view; float floor = 0.0f; bool hasFloor = true; Stuff ground = of::matt ({ 0.06f, 0.06f, 0.06f }, 0.42f); float gloss = 0.35f; float pool = 6.0f; int version = 0;   // version: one more when something that stands still has been made anew
          // pool: how wide the light on the floor is
        int add (Stuff s, int part = 0, bool moves = false) { bodies.push_back ({}); auto& b = bodies.back(); b.stuff = s; b.part = part; b.moves = moves; return (int) bodies.size() - 1; }
        Maker make (int body) { return Maker (bodies[(size_t) body].shape); }
        /** A new still body, to be shaped at once. */
        Maker still (Stuff s, int part = 0) { return make (add (s, part)); }
        Body& operator[] (int k) { return bodies[(size_t) k]; }
    };
}
