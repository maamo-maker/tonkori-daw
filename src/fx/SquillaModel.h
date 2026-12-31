#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

/*  The mantis shrimp itself, in three dimensions: Squilla's window is this animal. Standard C++ only, no JUCE.

    It is modelled on the peacock mantis shrimp, Odontodactylus scyllarus, from its published descriptions: an olive
    green body, orange antennal scales, red raptorial limbs, deep blue uropods, every fringe of setae bright red, and
    leopard spots on the sides of the carapace. Every surface is made here from formulas; no model, scan or picture of
    anyone's is used.

    Space: x forward, y up, z to the animal's right; the sand is y = 0; the animal is about ten units long, its head at
    x = 4. The mesh is made once. What moves (the two striking limbs, the eyes, the antennules) are pieces of their own,
    each with a transform that pose() sets. */

namespace tonkori::fx::squilla3d
{
    constexpr float pi = 3.14159265358979f;

    struct V3
    {
        float x = 0, y = 0, z = 0;
        V3 operator+ (V3 o) const noexcept { return { x + o.x, y + o.y, z + o.z }; }
        V3 operator- (V3 o) const noexcept { return { x - o.x, y - o.y, z - o.z }; }
        V3 operator* (float k) const noexcept { return { x * k, y * k, z * k }; }
        V3 operator* (V3 o) const noexcept { return { x * o.x, y * o.y, z * o.z }; }
        V3 operator-() const noexcept { return { -x, -y, -z }; }
    };
    inline float dot (V3 a, V3 b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline V3 cross (V3 a, V3 b) noexcept { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    inline float length (V3 a) noexcept { return std::sqrt (dot (a, a)); }
    inline V3 unit (V3 a) noexcept { const float l = length (a); return l > 1.0e-12f ? a * (1.0f / l) : V3 { 0, 1, 0 }; }
    inline float clamp01 (float v) noexcept { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); }
    inline float mix (float a, float b, float t) noexcept { return a + (b - a) * t; }
    inline V3 mix (V3 a, V3 b, float t) noexcept { return a + (b - a) * t; }
    inline float smooth (float a, float b, float x) noexcept { const float t = clamp01 ((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }

    /** A rotation (its three columns) and a move. */
    struct Xf
    {
        V3 cx { 1, 0, 0 }, cy { 0, 1, 0 }, cz { 0, 0, 1 }, t;
        V3 dir (V3 v) const noexcept { return cx * v.x + cy * v.y + cz * v.z; }
        V3 point (V3 v) const noexcept { return dir (v) + t; }
        Xf operator* (const Xf& o) const noexcept { return { dir (o.cx), dir (o.cy), dir (o.cz), point (o.t) }; }
        /** A turn of this many radians about an axis through a point. */
        static Xf about (V3 centre, V3 axis, float a) noexcept
        {
            const V3 u = unit (axis);
            const float c = std::cos (a), s = std::sin (a);
            auto turn = [&] (V3 v) { return v * c + cross (u, v) * s + u * (dot (u, v) * (1.0f - c)); };
            Xf m { turn ({ 1, 0, 0 }), turn ({ 0, 1, 0 }), turn ({ 0, 0, 1 }), {} };
            m.t = centre - m.dir (centre);
            return m;
        }
    };

    /** What a surface is made of: the renderer has a colour and a finish for each. */
    enum class Mat : std::uint8_t
    {
        shell,          // the body's plates
        carapace,       // the shield, with the leopard spots
        belly,          // the soft underside
        leg,            // walking legs and the small limbs of the mouth
        merus,          // the striking limb's upper arm
        saddle,         // its spring
        propodus,       // its forearm
        club,           // the heel that hits
        dart,           // the pointed part of the dactyl, and a Spearer's spines
        stalk, cornea,  // the eyes
        feeler,         // antennules
        scale,          // antennal scales
        fringe,         // setae
        telson, uropod, spine,
        gill            // swimmerets
    };

    /** The parts a person can take hold of or that light up. */
    enum class Part : std::uint8_t { none, eyes, scales, carapace, merus, saddle, club, thorax, abdomen, telson, uropods, limbs };

    struct Vert { V3 p, n; float u = 0, v = 0, ao = 1; };
    struct Tri { std::uint32_t a, b, c; Mat mat; Part part; std::uint8_t index; };      // index: which of a row of alike things (the abdomen's segments: 0 to 5)

    enum Piece { body = 0, eyeLeft, eyeRight, merusLeft, armLeft, merusRight, armRight, feelersLeft, feelersRight, pieces };

    struct Mesh
    {
        std::vector<Vert> v;
        std::vector<Tri> t;
        /** Where each piece's vertices and triangles begin (the next one's begin where it ends). */
        std::array<std::uint32_t, pieces + 1> firstVert {}, firstTri {};
    };

    /** How the animal stands: everything that moves. */
    struct Pose
    {
        float cock = 1.0f;              // 0: the limb hangs, 1: the spring is full and the limb is drawn tight
        float strikeLeft = 0.0f;        // 0: folded, 1: thrown out in front
        float strikeRight = 0.0f;
        float eyeYawLeft = 0.0f, eyePitchLeft = 0.0f, eyeRollLeft = 0.0f;       // radians
        float eyeYawRight = 0.0f, eyePitchRight = 0.0f, eyeRollRight = 0.0f;
        float feelLeft = 0.0f, feelRight = 0.0f;                                // the antennules' sway, radians
    };

    //==============================================================================
    /** The body's line, from the front of the carapace to the end of the abdomen: a place, which way is back, which is up. */
    struct Spine
    {
        static constexpr int n = 7;
        static V3 at (float s) noexcept
        {
            static constexpr V3 p[n] { { 3.95f, 3.28f, 0 }, { 2.90f, 3.06f, 0 }, { 1.72f, 2.42f, 0 }, { 0.42f, 1.72f, 0 }, { -1.30f, 1.34f, 0 }, { -3.05f, 1.30f, 0 }, { -4.55f, 1.52f, 0 } };
            const float f = clamp01 (s) * (float) (n - 1);
            const int i = std::min (n - 2, (int) f);
            const float t = f - (float) i;
            const V3 a = p[std::max (0, i - 1)], b = p[i], c = p[i + 1], d = p[std::min (n - 1, i + 2)];
            // Catmull-Rom
            return (b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * (t * t) + (b * 3.0f - a - c * 3.0f + d) * (t * t * t)) * 0.5f;
        }
        static V3 back (float s) noexcept { const float e = 0.004f; return unit (at (std::min (1.0f, s + e)) - at (std::max (0.0f, s - e))); }
        static V3 up (float s) noexcept { const V3 b = back (s); return unit (V3 { b.y, -b.x, 0 } * (b.x < 0 ? 1.0f : -1.0f)); }
    };

    //==============================================================================
    class Builder
    {
    public:
        explicit Builder (Mesh& m) : mesh (m) {}

        /** A closed-round surface: fn (u, v) gives the place, u once round (0 to 1), v along (0 to 1). */
        template <typename Fn>
        void surface (int nu, int nv, Mat mat, Part part, Fn&& fn, bool wrap = true)
        {
            const auto base = (std::uint32_t) mesh.v.size();
            const size_t firstT = mesh.t.size();
            for (int j = 0; j <= nv; ++j)
                for (int i = 0; i <= nu; ++i)
                {
                    Vert q;
                    q.u = (float) i / (float) nu; q.v = (float) j / (float) nv;
                    q.p = fn (q.u, q.v);
                    mesh.v.push_back (q);
                }
            auto id = [&] (int i, int j) { return base + (std::uint32_t) (j * (nu + 1) + i); };
            std::vector<V3> sum ((size_t) ((nu + 1) * (nv + 1)));
            auto face = [&] (std::uint32_t a, std::uint32_t b, std::uint32_t c)
            {
                const V3 n = cross (mesh.v[b].p - mesh.v[a].p, mesh.v[c].p - mesh.v[a].p);
                if (dot (n, n) < 1.0e-16f) return;
                sum[a - base] = sum[a - base] + n; sum[b - base] = sum[b - base] + n; sum[c - base] = sum[c - base] + n;
                mesh.t.push_back ({ a, b, c, mat, part, index });
            };
            for (int j = 0; j < nv; ++j)
                for (int i = 0; i < nu; ++i)
                {
                    face (id (i, j), id (i, j + 1), id (i + 1, j + 1));
                    face (id (i, j), id (i + 1, j + 1), id (i + 1, j));
                }
            if (wrap)       // the seam's two sides are one line, and an end drawn to a point is one point
            {
                for (int j = 0; j <= nv; ++j)
                {
                    auto& a = sum[(size_t) (j * (nu + 1))];
                    auto& b = sum[(size_t) (j * (nu + 1) + nu)];
                    a = b = a + b;
                }
                for (int j : { 0, nv })
                    if (length (mesh.v[id (0, j)].p - mesh.v[id (nu / 2, j)].p) < 1.0e-4f)
                    {
                        V3 all;
                        for (int i = 0; i <= nu; ++i) all = all + sum[(size_t) (j * (nu + 1) + i)];
                        for (int i = 0; i <= nu; ++i) sum[(size_t) (j * (nu + 1) + i)] = all;
                    }
            }
            for (size_t k = 0; k < sum.size(); ++k) mesh.v[base + k].n = unit (sum[k]);

            // every surface faces out: one whose volume comes out negative was drawn inside out, and is turned over
            V3 middle;
            for (size_t k = 0; k < sum.size(); ++k) middle = middle + mesh.v[base + k].p * (1.0f / (float) sum.size());
            float volume = 0.0f;
            for (size_t k = firstT; k < mesh.t.size(); ++k)
            {
                const auto& f = mesh.t[k];
                volume += dot (mesh.v[f.a].p - middle, cross (mesh.v[f.b].p - middle, mesh.v[f.c].p - middle));
            }
            if (volume < 0.0f)
            {
                for (size_t k = firstT; k < mesh.t.size(); ++k) std::swap (mesh.t[k].b, mesh.t[k].c);
                for (size_t k = 0; k < sum.size(); ++k) mesh.v[base + k].n = -mesh.v[base + k].n;
            }
        }

        std::uint8_t index = 0;             // given to the triangles made from here on

        /** A round limb along a line: line (v) its middle, wide (v) and deep (v) its half sizes, side the way it is wide. */
        template <typename Line, typename Wide, typename Deep>
        void limb (int nu, int nv, Mat mat, Part part, V3 side, Line&& line, Wide&& wide, Deep&& deep)
        {
            surface (nu, nv, mat, part, [&] (float u, float v)
            {
                const float e = 0.004f;
                const V3 along = unit (line (std::min (1.0f, v + e)) - line (std::max (0.0f, v - e)));
                const V3 b = unit (cross (along, side)), a = unit (cross (b, along));
                const float th = u * 2.0f * pi;
                return line (v) + a * (std::cos (th) * wide (v)) + b * (std::sin (th) * deep (v));
            });
        }
        /** A limb between two places, its ends rounded, thickest where bulge says. */
        void bone (int nu, int nv, Mat mat, Part part, V3 from, V3 to, V3 side, float w0, float w1, float d0, float d1, float bulge = 0.0f)
        {
            auto cap = [] (float v) { return std::sqrt (std::max (0.0f, 1.0f - std::pow (std::abs (2.0f * v - 1.0f), 9.0f))); };
            limb (nu, nv, mat, part, side, [=] (float v) { return mix (from, to, v); },
                  [=] (float v) { return (mix (w0, w1, v) + bulge * std::sin (pi * v)) * cap (v); },
                  [=] (float v) { return (mix (d0, d1, v) + bulge * 0.8f * std::sin (pi * v)) * cap (v); });
        }
        void ball (int nu, int nv, Mat mat, Part part, V3 c, V3 axis, V3 side, float ra, float rb, float rc)
        {
            const V3 w = unit (axis), b = unit (cross (w, side)), a = unit (cross (b, w));
            surface (nu, nv, mat, part, [=] (float u, float v)
            {
                const float th = u * 2.0f * pi, ph = v * pi;
                return c + w * (-std::cos (ph) * ra) + a * (std::sin (ph) * std::cos (th) * rb) + b * (std::sin (ph) * std::sin (th) * rc);
            });
        }

        /** A paddle: flat, rounded, thin, with its fringe of setae round the rim, one face turned the way `facing` points.
            outline (t) is its half width along its length (0 to 1); curl bends it over, away from that face. */
        template <typename Outline>
        void paddle (Mat mat, Part part, V3 root, V3 along, V3 facing, float len, float thick, float curl, float fringe, Outline&& outline, int nv = 26)
        {
            const V3 l = unit (along), s = unit (cross (facing, l)), n = unit (cross (l, s));
            auto line = [=] (float v) { return root + l * (len * v) + n * (-curl * v * v * len); };
            surface (28, nv, mat, part, [&] (float u, float v)
            {
                const float th = u * 2.0f * pi, w = outline (v), c = std::cos (th);
                const float body = thick * std::sqrt (std::max (0.0f, 1.0f - c * c * 0.96f)) * std::min (1.0f, w * 8.0f);
                return line (v) + s * (c * w) + n * (std::sin (th) * body - 0.12f * curl * c * c * w);
            });
            if (fringe <= 0) return;
            // the fringe: a band that leaves the rim; the renderer cuts it into hairs
            const int m = 96;
            auto rim = [&] (float q)            // once round the paddle from one side of its root to the other
            {
                const bool left = q < 0.5f;
                const float v = left ? q * 2.0f : (1.0f - q) * 2.0f;
                const float vv = 1.0f - (1.0f - v) * (1.0f - v);      // more points near the tip
                const float w = outline (vv);
                return line (vv) + s * ((left ? -1.0f : 1.0f) * w) + n * (-0.12f * curl * w);
            };
            surface (m, 3, Mat::fringe, part, [&] (float u, float v)
            {
                const float q = mix (0.035f, 0.965f, u);
                const V3 at = rim (q), t = unit (rim (std::min (1.0f, q + 0.004f)) - rim (std::max (0.0f, q - 0.004f)));
                const V3 out = unit (cross (t, n));
                const V3 lean = unit (out + l * 0.55f);
                return at + lean * (fringe * v) + n * (-0.10f * curl * fringe * v * v);
            }, false);
        }

    private:
        Mesh& mesh;
    };

    //==============================================================================
    /** Where the limbs hinge, on the animal's left (z is turned over for its right). */
    struct Joints
    {
        static constexpr V3 hip { 1.95f, 2.02f, -0.64f };          // the merus leaves the body
        static constexpr V3 elbow { 3.66f, 2.02f, -1.06f };        // and holds the forearm here
        static constexpr V3 heel { 2.66f, 0.80f, -1.22f };         // the club, with the limb hanging
        static constexpr V3 eye { 3.92f, 3.36f, -0.26f };
        static constexpr V3 feeler { 4.02f, 2.98f, -0.17f };
    };

    inline void buildBody (Builder& b)
    {
        // ---- the plates of the back: four free segments of the thorax, then six of the abdomen
        struct Plate { float from, to, w0, w1, top0, top1, low0, low1; Part part; };
        const Plate plates[] {
            { 0.385f, 0.455f, 0.86f, 0.86f, 0.52f, 0.52f, 0.44f, 0.42f, Part::thorax },
            { 0.448f, 0.518f, 0.86f, 0.88f, 0.52f, 0.53f, 0.42f, 0.42f, Part::thorax },
            { 0.511f, 0.578f, 0.88f, 0.91f, 0.53f, 0.55f, 0.42f, 0.41f, Part::thorax },
            { 0.571f, 0.632f, 0.91f, 0.96f, 0.55f, 0.57f, 0.41f, 0.40f, Part::thorax },
            { 0.624f, 0.704f, 0.96f, 1.02f, 0.57f, 0.60f, 0.40f, 0.40f, Part::abdomen },
            { 0.696f, 0.776f, 1.01f, 1.07f, 0.60f, 0.61f, 0.40f, 0.40f, Part::abdomen },
            { 0.768f, 0.846f, 1.06f, 1.10f, 0.61f, 0.61f, 0.40f, 0.39f, Part::abdomen },
            { 0.838f, 0.912f, 1.09f, 1.10f, 0.61f, 0.59f, 0.39f, 0.37f, Part::abdomen },
            { 0.904f, 0.968f, 1.09f, 1.05f, 0.59f, 0.54f, 0.37f, 0.34f, Part::abdomen },
            { 0.960f, 1.000f, 1.03f, 0.96f, 0.53f, 0.44f, 0.34f, 0.28f, Part::abdomen },
        };
        int number = 0;
        for (auto& p : plates)
        {
            b.index = (std::uint8_t) (p.part == Part::abdomen ? number - 4 : number);
            ++number;
            b.surface (56, 22, Mat::shell, p.part, [&] (float u, float v)
            {
                const float bulk = 1.10f, s = mix (p.from, p.to, v), th = u * 2.0f * pi - 0.5f * pi;       // u = 0: the middle of the underside
                const float c = std::cos (th), sn = std::sin (th);
                // each plate starts tucked under the one before it, swells, and ends in a rolled lip
                const float tuck = mix (0.90f, 1.0f, smooth (0.0f, 0.24f, v));
                const float lip = 1.0f + 0.028f * smooth (0.72f, 0.94f, v) - 0.11f * smooth (0.955f, 1.0f, v);
                const float k = sn > 0 ? tuck * lip : mix (1.0f, tuck * lip, 0.6f);
                const float w = bulk * mix (p.w0, p.w1, v), top = bulk * mix (p.top0, p.top1, v), low = bulk * mix (p.low0, p.low1, v);
                // boxier than an ellipse, with the side of the plate hanging a little below the middle
                const float cc = std::copysign (std::pow (std::abs (c), 0.80f), c), ss = std::copysign (std::pow (std::abs (sn), 0.92f), sn);
                const float flap = smooth (0.45f, 1.0f, std::abs (c)) * (p.part == Part::abdomen ? 0.13f : 0.06f);
                return Spine::at (s) + V3 { 0, 0, 1 } * (cc * w * k) + Spine::up (s) * ((ss > 0 ? ss * top : ss * low) * k - flap * (sn < 0.35f ? 1.0f : smooth (1.0f, 0.35f, sn)));
            });
        }
        b.index = 0;

        // ---- the body inside the shield
        b.surface (40, 24, Mat::belly, Part::carapace, [] (float u, float v)
        {
            const float s = mix (0.015f, 0.40f, v), th = u * 2.0f * pi - 0.5f * pi;
            const float open = std::sqrt (std::max (0.0f, 1.0f - std::pow (1.0f - v, 7.0f)));
            const float w = mix (0.40f, 0.76f, smooth (0.0f, 0.7f, v)) * open, t = mix (0.34f, 0.44f, v) * open, l = mix (0.38f, 0.44f, v) * open;
            const float c = std::cos (th), sn = std::sin (th);
            return Spine::at (s) + V3 { 0, 0, 1 } * (c * w) + Spine::up (s) * (sn > 0 ? sn * t : sn * l) + V3 { 0, -0.05f, 0 };
        });

        // ---- the shield: over the top and down the sides, open below, with a thickness and a turned rim
        b.surface (64, 44, Mat::carapace, Part::carapace, [] (float u, float v)
        {
            // u runs from the left rim over the back to the right rim (0 to 0.5) and back inside (0.5 to 1)
            const bool inside = u > 0.5f;
            const float a = inside ? (1.0f - u) * 2.0f : u * 2.0f;
            const float s = mix (0.012f, 0.392f, v);
            const float front = smooth (0.0f, 0.30f, v), rear = smooth (0.80f, 1.0f, v);
            const float reach = mix (0.98f, 1.22f, front) * pi * 0.5f - 0.10f * rear;                    // how far down the side it hangs
            const float th = (a * 2.0f - 1.0f) * reach;
            const float w = mix (0.52f, 1.05f, std::pow (front, 0.8f)) + 0.05f * std::sin (pi * v), top = mix (0.36f, 0.66f, std::pow (front, 0.7f));
            const float rim = std::pow (std::abs (a * 2.0f - 1.0f), 10.0f);
            // the two long grooves that part the stomach from the gills
            const float groove = 0.030f * std::exp (-std::pow ((std::abs (th) - 0.60f) / 0.075f, 2.0f)) * smooth (0.05f, 0.2f, v) * (1.0f - rear);
            float k = 1.0f + 0.05f * rim - groove - 0.10f * smooth (0.955f, 1.0f, v) - 0.10f * smooth (0.05f, 0.0f, v);
            if (inside) k -= 0.055f;
            const float si = std::sin (th), co = std::cos (th);
            const float down = co > 0 ? co * top : co * 0.66f;
            return Spine::at (s) + V3 { 0, 0, 1 } * (std::copysign (std::pow (std::abs (si), 0.86f), si) * w * k) + Spine::up (s) * (down * k);
        });

        // ---- the rostral plate: a small rounded triangle over the eyes' roots
        b.surface (28, 14, Mat::carapace, Part::carapace, [] (float u, float v)
        {
            const float th = u * 2.0f * pi, w = 0.27f * std::pow (1.0f - v, 0.62f) + 0.001f, x = 3.90f + 0.52f * v;
            return V3 { x, 3.61f - 0.16f * v * v + std::sin (th) * 0.045f * (1.0f - v * 0.7f) - 0.10f * std::pow (std::cos (th) * w / 0.27f, 2.0f), std::cos (th) * w };
        });

        // ---- the telson: a broad shield with a keel and ridges, its rear edge toothed
        {
            const V3 root = Spine::at (1.0f) + V3 { 0.06f, 0.02f, 0 }, back = unit (V3 { -1.0f, 0.20f, 0 }), up = unit (V3 { 0.20f, 1.0f, 0 });
            auto half = [] (float v) { return 1.02f * std::pow (std::max (0.0f, 1.0f - std::pow (v, 3.4f)), 0.62f) * mix (0.93f, 1.0f, smooth (0.0f, 0.35f, v)); };
            b.surface (72, 30, Mat::telson, Part::telson, [&] (float u, float v)
            {
                const float th = u * 2.0f * pi, c = std::cos (th), sn = std::sin (th), w = half (v);
                const float across = c * w, ax = std::abs (across);
                const float keel = 0.10f * std::exp (-std::pow (across / 0.055f, 2.0f)) * smooth (1.0f, 0.75f, v)
                                 + 0.055f * std::exp (-std::pow ((ax - 0.30f) / 0.045f, 2.0f)) * smooth (0.95f, 0.6f, v) * smooth (0.0f, 0.2f, v)
                                 + 0.045f * std::exp (-std::pow ((ax - 0.56f) / 0.045f, 2.0f)) * smooth (0.8f, 0.45f, v) * smooth (0.0f, 0.2f, v);
                const float dome = mix (0.30f, 0.09f, v);
                const float y = sn > 0 ? std::sqrt (std::max (0.0f, 1.0f - c * c)) * dome + keel * sn : sn * mix (0.18f, 0.05f, v);
                return root + back * (1.38f * v) + up * (y + 0.05f * v * v) + V3 { 0, 0, 1 } * across;
            });
            // three pairs of teeth
            for (float side : { -1.0f, 1.0f })
                for (int k = 0; k < 3; ++k)
                {
                    static constexpr float at[3] { 0.18f, 0.52f, 0.83f }, along[3] { 1.30f, 1.16f, 0.90f }, size[3] { 0.33f, 0.30f, 0.24f };
                    const V3 from = root + back * along[k] + up * 0.07f + V3 { 0, 0, side * at[k] };
                    const V3 to = from + back * size[k] + up * 0.05f + V3 { 0, 0, side * (0.02f + 0.05f * (float) k) };
                    b.limb (12, 10, Mat::spine, Part::telson, { 0, 0, 1 }, [=] (float v) { return mix (from, to, v); },
                            [] (float v) { return 0.075f * (1.0f - v) + 0.002f; }, [] (float v) { return 0.055f * (1.0f - v) + 0.002f; });
                }
        }

        // ---- on each side
        for (float side : { -1.0f, 1.0f })
        {
            const V3 z { 0, 0, side };
            // the uropods: a root with two spines, then two paddles
            {
                const V3 root = Spine::at (0.985f) + V3 { 0, -0.10f, side * 0.80f }, knee = root + V3 { -0.42f, 0.0f, side * 0.36f };
                b.bone (18, 12, Mat::uropod, Part::uropods, root, knee, { 0, 1, 0 }, 0.13f, 0.12f, 0.20f, 0.18f, 0.02f);
                for (float s2 : { 0.10f, 0.32f })
                {
                    const V3 from = knee + V3 { 0.02f, 0.02f, side * (s2 - 0.26f) }, to = from + V3 { -0.62f, -0.02f, side * 0.02f };
                    b.limb (10, 10, Mat::spine, Part::uropods, z, [=] (float v) { return mix (from, to, v) + V3 { 0, 0.03f * std::sin (pi * v), 0 }; },
                            [] (float v) { return 0.055f * (1.0f - v) + 0.002f; }, [] (float v) { return 0.045f * (1.0f - v) + 0.002f; });
                }
                auto leaf = [] (float v) { return std::pow (std::max (0.0f, v), 0.42f) * std::pow (std::max (0.0f, 1.0f - v), 0.40f); };
                b.paddle (Mat::uropod, Part::uropods, knee + V3 { 0.02f, 0.02f, side * 0.06f }, { -0.74f, 0.34f, side * 0.66f }, { 0.30f, 0.86f, side * 0.34f }, 1.62f, 0.050f, 0.12f, 0.34f,
                          [=] (float v) { return 0.70f * leaf (v); });
                b.paddle (Mat::uropod, Part::uropods, knee + V3 { 0.08f, -0.06f, -side * 0.10f }, { -0.97f, 0.16f, side * 0.24f }, { 0.20f, 0.94f, side * 0.20f }, 1.36f, 0.045f, 0.10f, 0.28f,
                          [=] (float v) { return 0.46f * leaf (v); });
            }

            // the walking legs: three, out to a knee and down to the sand
            for (int k = 0; k < 3; ++k)
            {
                static constexpr float s[3] { 0.488f, 0.548f, 0.606f }, fx[3] { 0.55f, 0.12f, -0.42f };
                const V3 hip = Spine::at (s[k]) + V3 { 0, -0.36f, side * 0.50f }, knee = hip + V3 { fx[k] * 0.45f + 0.05f, 0.02f, side * 0.66f }, foot { hip.x + fx[k] * 1.1f + 0.06f, 0.02f, side * (1.50f + 0.06f * (float) k) };
                b.bone (14, 14, Mat::leg, Part::limbs, hip, knee, { 0, 1, 0 }, 0.10f, 0.085f, 0.115f, 0.085f, 0.02f);
                b.limb (12, 18, Mat::leg, Part::limbs, { 1, 0, 0 }, [=] (float v) { return mix (knee, foot, v) + V3 { 0, 0.10f, side * 0.16f } * std::sin (pi * v); },
                        [] (float v) { return mix (0.085f, 0.012f, std::pow (v, 1.2f)); }, [] (float v) { return mix (0.085f, 0.012f, std::pow (v, 1.2f)); });
            }

            // the swimmerets: under each segment of the abdomen, two leaves with their fringe
            for (int k = 0; k < 5; ++k)
            {
                static constexpr float s[5] { 0.668f, 0.738f, 0.808f, 0.876f, 0.938f };
                const V3 root = Spine::at (s[k]) + V3 { 0, -0.30f, side * 0.62f };
                const float lean = -0.30f - 0.10f * std::sin (1.4f * (float) k + 0.5f);
                auto leaf = [] (float v) { return 0.30f * std::pow (std::max (0.0f, v), 0.40f) * std::pow (std::max (0.0f, 1.0f - v), 0.46f) * 1.35f; };
                b.paddle (Mat::gill, Part::limbs, root, { lean, -0.86f, side * 0.34f }, { 0.55f, 0.15f, side * 0.85f }, 0.76f, 0.035f, 0.10f, 0.13f, leaf, 16);
                b.paddle (Mat::gill, Part::limbs, root + V3 { -0.05f, 0, -side * 0.16f }, { lean - 0.12f, -0.90f, side * 0.06f }, { 0.55f, 0.15f, side * 0.85f }, 0.68f, 0.035f, 0.10f, 0.11f, leaf, 16);
            }

            // the small limbs of the mouth: three, folded, each ending in a round hairy pad
            for (int k = 0; k < 3; ++k)
            {
                const float f = (float) k;
                const V3 a { 2.55f + 0.34f * f, 2.42f + 0.13f * f, side * (0.42f - 0.05f * f) }, elbow { 2.98f + 0.40f * f, 1.94f + 0.24f * f, side * (0.62f - 0.12f * f) }, pad { 3.34f + 0.34f * f, 2.32f + 0.19f * f, side * (0.40f - 0.10f * f) };
                b.bone (12, 10, Mat::leg, Part::limbs, a, elbow, z, 0.075f, 0.065f, 0.075f, 0.065f, 0.01f);
                b.bone (12, 10, Mat::leg, Part::limbs, elbow, pad, z, 0.065f, 0.07f, 0.065f, 0.07f, 0.02f);
                b.ball (16, 10, Mat::leg, Part::limbs, pad + V3 { 0.05f, 0.03f, 0 }, { 1, 0.3f, 0 }, z, 0.13f, 0.11f, 0.075f);
            }

            // the antennal scales: orange paddles held out beside the head
            {
                const V3 root { 3.58f, 2.86f, side * 0.46f }, knee = root + V3 { 0.26f, -0.02f, side * 0.26f };
                b.bone (14, 10, Mat::stalk, Part::scales, root, knee, { 0, 1, 0 }, 0.11f, 0.10f, 0.11f, 0.10f, 0.01f);
                b.paddle (Mat::scale, Part::scales, knee + V3 { -0.02f, 0, 0 }, { 0.80f, -0.16f, side * 0.50f }, { -0.30f, 0.52f, side * 0.80f }, 1.34f, 0.040f, 0.12f, 0.22f,
                          [] (float v) { return 0.66f * std::pow (std::max (0.0f, v), 0.45f) * std::pow (std::max (0.0f, 1.0f - v), 0.42f); });
                // the antenna's own thread, trailing back from below the scale
                b.limb (8, 40, Mat::feeler, Part::limbs, { 0, 1, 0 }, [=] (float v)
                        { return knee + V3 { -0.06f + 0.25f * v - 1.7f * v * v, -0.10f - 0.75f * v + 0.55f * v * v, side * (0.02f + 1.05f * v) }; },
                        [] (float v) { return mix (0.034f, 0.006f, v); }, [] (float v) { return mix (0.034f, 0.006f, v); });
            }
        }
    }

    inline void buildEye (Builder& b, float side)
    {
        const V3 root { Joints::eye.x, Joints::eye.y, side * -Joints::eye.z };
        const V3 out = unit (V3 { 0.46f, 0.72f, side * 0.50f });
        const V3 neck = root + out * 0.40f, centre = root + out * 0.60f;
        b.limb (22, 14, Mat::stalk, Part::eyes, { 1, 0, 0 }, [=] (float v) { return mix (root - out * 0.10f, neck, v); },
                [] (float v) { return mix (0.115f, 0.20f, smooth (0.2f, 1.0f, v)); }, [] (float v) { return mix (0.115f, 0.20f, smooth (0.2f, 1.0f, v)); });
        // the cornea: wider than tall, its band across the middle (the renderer draws it from the place on the surface)
        const V3 wide = unit (V3 { 0.62f, -0.46f, -side * 0.40f });
        b.ball (56, 40, Mat::cornea, Part::eyes, centre, out, wide, 0.262f, 0.300f, 0.345f);
    }

    /** The striking limb's upper arm: fixed at the hip; it lifts a little as the spring fills. */
    inline void buildMerus (Builder& b, float side)
    {
        const V3 hip { Joints::hip.x, Joints::hip.y, side * -Joints::hip.z }, elbow { Joints::elbow.x, Joints::elbow.y, side * -Joints::elbow.z };
        const V3 along = unit (elbow - hip), out { 0, 0, side };
        const V3 up = unit (cross (cross (along, V3 { 0, 1, 0 }), along));
        const float len = length (elbow - hip);
        b.bone (16, 10, Mat::merus, Part::merus, hip + V3 { -0.35f, 0.10f, -side * 0.25f }, hip + along * 0.12f, out, 0.20f, 0.22f, 0.20f, 0.24f, 0.02f);
        b.limb (40, 44, Mat::merus, Part::merus, out, [=] (float v) { return hip + along * (len * v) + up * (0.10f * std::sin (pi * v)); },
                [] (float v) { return (0.185f + 0.095f * std::sin (pi * std::pow (v, 0.8f))) * std::sqrt (std::max (0.0f, 1.0f - std::pow (std::abs (2.0f * v - 1.0f), 7.0f))); },
                [] (float v) { return (0.250f + 0.150f * std::sin (pi * std::pow (v, 0.75f)) - 0.05f * smooth (0.55f, 0.75f, v) * smooth (0.95f, 0.8f, v)) * std::sqrt (std::max (0.0f, 1.0f - std::pow (std::abs (2.0f * v - 1.0f), 7.0f))); });
        // the saddle: a patch of the arm's own top near the elbow, bent down along the arm and up across it, its rim standing free
        const V3 middle = hip + along * (len * 0.735f) + up * 0.075f;
        b.surface (56, 20, Mat::saddle, Part::saddle, [=] (float u, float v)
        {
            const float th = u * 2.0f * pi, r = std::sin (0.5f * pi * v);
            const float a = std::cos (th) * r, c = std::sin (th) * r;                       // along and across, -1 to 1
            const float turn = c * 1.25f, lift = 0.028f + 0.085f * a * a - 0.015f * c * c - 0.045f * smooth (0.90f, 1.0f, v);
            return middle + along * (a * 0.33f) + up * (std::cos (turn) * (0.335f + lift)) + out * (std::sin (turn) * (0.235f + lift));
        });
        // the wrist
        b.ball (22, 14, Mat::merus, Part::merus, elbow + along * 0.02f + up * -0.02f, along, out, 0.215f, 0.175f, 0.235f);
    }

    /** The forearm and what it carries, in the pose with the limb hanging. A Smasher's dactyl has the club for a heel; a
        Spearer's is long, thin and barbed. */
    inline void buildArm (Builder& b, float side, bool spearer)
    {
        const V3 elbow { Joints::elbow.x, Joints::elbow.y, side * -Joints::elbow.z }, heel { Joints::heel.x, Joints::heel.y, side * -Joints::heel.z };
        const V3 out { 0, 0, side }, down = unit (heel - elbow);
        const V3 front = unit (cross (down, out)) * side;                    // the side of the forearm the dactyl folds on (forward)
        const V3 fore = dot (front, V3 { 1, 0, 0 }) > 0 ? front : -front;
        const float len = length (heel - elbow);
        b.ball (20, 12, Mat::propodus, Part::club, elbow + down * 0.10f, down, out, 0.20f, 0.155f, 0.19f);
        b.limb (30, 34, Mat::propodus, Part::club, out, [=] (float v) { return elbow + down * (0.10f + (len - 0.16f) * v) - fore * (0.10f * std::sin (pi * v)); },
                [] (float v) { return mix (0.130f, 0.150f, v) + 0.035f * std::sin (pi * v); }, [] (float v) { return mix (0.150f, 0.190f, v) + 0.055f * std::sin (pi * v); });
        if (! spearer)
        {
            // the club: a swollen heel, flat-nosed where it lands, running into the point that folds up along the forearm
            b.surface (48, 34, Mat::club, Part::club, [=] (float u, float v)
            {
                const float th = u * 2.0f * pi, ph = v * pi;
                const float s = -std::cos (ph), r = std::sin (ph);
                const float nose = s > 0 ? 0.40f * (1.0f - 0.10f * smooth (0.5f, 1.0f, s)) : 0.40f;
                const V3 c = heel + down * 0.02f - fore * 0.02f;
                const float keel = 1.0f + 0.05f * std::cos (th * 2.0f);
                return c + down * (s * nose) + out * (std::cos (th) * r * 0.265f * keel) + fore * (std::sin (th) * r * 0.330f * keel);
            });
            b.limb (18, 30, Mat::dart, Part::club, out, [=] (float v)
                    { return heel + fore * (0.24f + 0.10f * std::sin (pi * std::min (1.0f, v * 1.1f)) - 0.10f * v) - down * (-0.06f + (len - 0.42f) * v); },
                    [] (float v) { return mix (0.105f, 0.006f, std::pow (v, 0.85f)); }, [] (float v) { return mix (0.135f, 0.006f, std::pow (v, 0.85f)); });
        }
        else
        {
            b.ball (22, 14, Mat::club, Part::club, heel, down, out, 0.20f, 0.155f, 0.20f);
            auto blade = [=] (float v) { return heel + fore * (0.12f + 0.30f * std::sin (pi * std::min (1.0f, 0.12f + v * 0.80f)) - 0.08f * v) - down * (-0.05f + (len + 0.12f) * v); };
            b.limb (18, 40, Mat::dart, Part::club, out, blade, [] (float v) { return mix (0.080f, 0.008f, v); }, [] (float v) { return mix (0.115f, 0.008f, v); });
            for (int k = 0; k < 8; ++k)
            {
                const float at = 0.14f + 0.105f * (float) k;
                const V3 from = blade (at), to = from - fore * mix (0.20f, 0.40f, smooth (0.0f, 1.0f, (float) k / 7.0f)) - down * 0.16f;
                b.limb (9, 9, Mat::spine, Part::club, out, [=] (float v) { return mix (from, to, v) - down * (0.05f * std::sin (pi * v)); },
                        [] (float v) { return 0.040f * (1.0f - v) + 0.002f; }, [] (float v) { return 0.044f * (1.0f - v) + 0.002f; });
            }
        }
    }

    inline void buildFeelers (Builder& b, float side)
    {
        const V3 root { Joints::feeler.x, Joints::feeler.y, side * -Joints::feeler.z };
        const V3 a = root + V3 { 0.42f, 0.07f, side * 0.08f }, c = a + V3 { 0.36f, 0.12f, side * 0.10f };
        b.bone (12, 10, Mat::stalk, Part::limbs, root - V3 { 0.12f, 0, 0 }, a, { 0, 1, 0 }, 0.075f, 0.062f, 0.075f, 0.062f, 0.008f);
        b.bone (12, 10, Mat::stalk, Part::limbs, a, c, { 0, 1, 0 }, 0.062f, 0.052f, 0.062f, 0.052f, 0.006f);
        // three threads each: up and out, forward, and down and out
        static constexpr float dx[3] { 0.62f, 1.28f, 0.98f }, dy[3] { 1.45f, 0.62f, -0.10f }, dz[3] { 0.72f, 0.30f, 0.92f }, bend[3] { -0.55f, -0.42f, -0.30f };
        for (int k = 0; k < 3; ++k)
            b.limb (8, 44, Mat::feeler, Part::limbs, { 0, 1, 0 }, [=] (float v)
                    { return c + V3 { dx[k] * v, dy[k] * v + bend[k] * v * v * v, side * dz[k] * v } + V3 { -0.18f, 0.10f, side * 0.06f } * std::sin (pi * v); },
                    [] (float v) { return mix (0.036f, 0.005f, std::pow (v, 0.8f)); }, [] (float v) { return mix (0.036f, 0.005f, std::pow (v, 0.8f)); });
    }

    /** The whole animal. About a tenth of a second's work, done once. */
    inline Mesh build (bool spearer)
    {
        Mesh m;
        Builder b (m);
        auto begin = [&] (Piece p) { m.firstVert[(size_t) p] = (std::uint32_t) m.v.size(); m.firstTri[(size_t) p] = (std::uint32_t) m.t.size(); };
        begin (body);          buildBody (b);
        begin (eyeLeft);       buildEye (b, -1.0f);
        begin (eyeRight);      buildEye (b, 1.0f);
        begin (merusLeft);     buildMerus (b, -1.0f);
        begin (armLeft);       buildArm (b, -1.0f, spearer);
        begin (merusRight);    buildMerus (b, 1.0f);
        begin (armRight);      buildArm (b, 1.0f, spearer);
        begin (feelersLeft);   buildFeelers (b, -1.0f);
        begin (feelersRight);  buildFeelers (b, 1.0f);
        m.firstVert[pieces] = (std::uint32_t) m.v.size(); m.firstTri[pieces] = (std::uint32_t) m.t.size();

        return m;
    }

    /** Where each piece is, for a pose. */
    inline std::array<Xf, pieces> pose (const Pose& p)
    {
        std::array<Xf, pieces> x {};
        auto eye = [] (float side, float yaw, float pitch, float roll)
        {
            const V3 root { Joints::eye.x, Joints::eye.y, side * -Joints::eye.z }, out = unit (V3 { 0.46f, 0.72f, side * 0.50f });
            const V3 across = unit (cross (out, V3 { 0, 0, 1 }));
            return Xf::about (root, { 0, 1, 0 }, yaw) * Xf::about (root, across, pitch) * Xf::about (root, out, roll);
        };
        x[eyeLeft] = eye (-1.0f, p.eyeYawLeft, p.eyePitchLeft, p.eyeRollLeft);
        x[eyeRight] = eye (1.0f, p.eyeYawRight, p.eyePitchRight, p.eyeRollRight);
        auto limb = [&] (float side, float strike, Piece upper, Piece fore)
        {
            const V3 hip { Joints::hip.x, Joints::hip.y, side * -Joints::hip.z }, elbow { Joints::elbow.x, Joints::elbow.y, side * -Joints::elbow.z };
            const V3 across { 0, 0, 1 };
            // drawn tight, the forearm folds up under the upper arm; thrown, it swings past straight down and out in front
            const float lift = 0.05f * p.cock + 0.13f * strike;
            const float fold = -0.40f * p.cock * (1.0f - strike) + 1.74f * strike;
            x[upper] = Xf::about (hip, across, lift);
            x[fore] = x[upper] * Xf::about (elbow, across, fold);
        };
        limb (-1.0f, p.strikeLeft, merusLeft, armLeft);
        limb (1.0f, p.strikeRight, merusRight, armRight);
        auto feel = [] (float side, float a)
        {
            const V3 root { Joints::feeler.x, Joints::feeler.y, side * -Joints::feeler.z };
            return Xf::about (root, { 0, 0, 1 }, a) * Xf::about (root, { 0, 1, 0 }, a * 0.6f * side);
        };
        x[feelersLeft] = feel (-1.0f, p.feelLeft);
        x[feelersRight] = feel (1.0f, p.feelRight);
        return x;
    }
}
