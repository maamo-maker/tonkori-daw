#pragma once

#include "CreaturePainter.h"

/*  The nautilus itself, in three dimensions: Pompilius' window is this animal. Standard C++ only, no JUCE.

    The plan and the details are the animal's, from its published descriptions (Nautilus pompilius): a shell wound in one plane,
    that widens about 1.33 times with each quarter turn, white with flames of rust from its middle; in it one chamber behind the
    other, about eighteen to a turn, each closed by a wall that curves inward, with a thin tube through the middle of them all;
    the animal in the last and largest. A leathery hood it can draw shut, an eye with no lens, only a hole; some forty slender
    arms without suckers, each in a sheath; a funnel under them. The shell is cut open along its middle on the side that faces
    the window, so the chambers show, and their mother of pearl. Every surface is made here from formulas; no model, scan or
    picture of anyone's is used.

    Space: x forward, to the arms; y up; z away from the side that is cut and seen. The middle of the spiral is at (0, 0, 0). */

namespace tonkori::fx::pompilius3d
{
    using namespace creature;

    enum class Mat : std::uint8_t { shell, rim, nacre, wall, tube, hood, eye, head, arm, sheath, funnel, solid };
    enum class Part : std::uint8_t { none, shell, chambers, tube, hood, eye, arms, funnel };

    struct Pose
    {
        float ratio = 1.333f;                       // how much the spiral widens in a quarter turn
        int rooms = 24;                             // how many chambers it has
        float shut = 0.0f;                          // the hood: 0 up, 1 drawn down over it
        float round = 0.0f;                         // where in the slow wave of its arms, 0 to 1
        float hole = 0.5f;                          // how wide the eye's hole is
    };

    struct Face { V3 eye, eyeOut, hood, funnel, funnelOut, heart, outer[6], tips[6]; V3 rooms[32]; float size[32]; };

    inline constexpr float large = 2.55f, mouthAt = -0.98f, each = 2.0f * pi / 18.0f, living = 2.30f;       // large: the shell's radius at its mouth; living: how much of a turn the animal's own chamber takes
    /** The outer edge's distance from the middle, so many radians in from the mouth. */
    inline float reach (float in, float ratio) noexcept { return large * std::exp (-std::log (ratio) / (0.5f * pi) * in); }
    /** A place on the whorl: `in` radians from the mouth; `round` once about the whorl (0 its outer edge, a half its inner); `fill` 0 its middle, 1 its wall. */
    inline V3 whorl (float in, float round, float fill, float ratio) noexcept
    {
        const float r = reach (in, ratio), inner = reach (in + 2.0f * pi, ratio), half = 0.5f * (r - inner * 0.72f), mid = r - half, phi = mouthAt - in, c = std::cos (round), s = std::sin (round);
        // (fuller at its sides than a circle, and pressed in where it lies on the whorl before)
        const float wide = 0.56f * r * (s < 0 ? 1.0f : -1.0f) * std::pow (std::abs (s), 0.88f), out = half * (c > 0 ? c : c * (1.0f - 0.16f * c * c)); return V3 { std::cos (phi) * (mid + out * fill), std::sin (phi) * (mid + out * fill), wide * fill };
    }

    inline Mesh build (const Pose& p, Face& face, float fineness = 1.0f)
    {
        Mesh m; Builder b (m, fineness); const float beat = 2.0f * pi * p.round, q_ = p.ratio; const int rooms = std::max (1, std::min (32, p.rooms));
        auto as = [&b] (Mat q, Part w, int index = 0) { b.mat = (std::uint8_t) q; b.part = (std::uint8_t) w; b.index = (std::uint8_t) index; };
        auto frame = [] (V3 d, V3 at) { Xf x; x.cx = d; x.cz = unit (cross (d, { 0, 1, 0 })); x.cy = cross (x.cz, d); x.t = at; return x; };
        const float last = living + each * (float) rooms;               // where the smallest chamber ends
        const float end = std::min (last + 2.2f, living + each * 32.0f + 2.2f);

        // ---- the shell's far half, all of it; and its near half round the animal's own chamber
        as (Mat::shell, Part::shell);
        b.surface (44, 260, false, [&] (float u, float v, Vertex& q) { const float in = v * end, a = pi + u * pi; q.rest = { in, a, 1.0f }; return whorl (in, a, 1.0f, q_); });
        as (Mat::shell, Part::shell, 1);
        b.surface (44, 90, false, [&] (float u, float v, Vertex& q) { const float in = v * (living - 0.18f - 0.10f * std::sin (pi * u)), a = pi - u * pi; q.rest = { in, a, 1.0f }; return whorl (in, a, 1.0f, q_); });
        // its lip at the mouth, and the thickness of the cut
        as (Mat::rim, Part::shell); b.surface (64, 6, false, [&] (float u, float v, Vertex& q) { const float a = 2.0f * pi * u; q.rest = { u, v, 0 }; return whorl (0.02f * std::sin (pi * v), a, 1.0f - 0.045f * v, q_); });
        as (Mat::rim, Part::shell, 1);
        for (int side = 0; side < 2; ++side) b.surface (4, 260, false, [&, side] (float u, float v, Vertex& q) { const float in = living - 0.20f + v * (end - living + 0.20f), a = side == 0 ? 0.0f : pi, t = 1.0f - 0.050f * u; q.rest = { in, u, (float) side }; V3 at = whorl (in, a, t, q_); at.z = -0.004f; return at; });

        // ---- inside: the pearl of each chamber, the wall that closes it, the tube
        for (int k = 0; k < 32; ++k) { const int out = rooms - 1 - k; const float in = living + each * ((float) std::max (0, out) + 0.5f); face.rooms[k] = whorl (in, 0.0f, 0.0f, q_); face.size[k] = 0.5f * (reach (in, q_) - reach (in + 2.0f * pi, q_) * 0.72f); }
        for (int k = 0; k < rooms; ++k)
        {
            // k: 0 the largest, next to the animal. (Its number in the sound counts from the smallest)
            const int number = rooms - 1 - k; const float from = living + each * (float) k, to = from + each; const float less = std::max (0.35f, 1.0f - 0.02f * (float) k); auto q2 = [&] (int n) { return std::max (4, (int) ((float) n * less)); };
            as (Mat::nacre, Part::chambers, number); b.surface (q2 (34), q2 (12), false, [&] (float u, float v, Vertex& q) { const float in = from + v * each, a = pi + u * pi; q.rest = { u, v, 0 }; return whorl (in, a, 0.955f, q_); });
            // the wall behind it, bowed inward (away from the mouth), and the one before it seen from inside
            as (Mat::wall, Part::chambers, number);
            b.surface (q2 (30), q2 (14), false, [&] (float u, float v, Vertex& q)
            {
                const float a = pi + u * pi, bow = 0.62f * each * (1.0f - v * v); q.rest = { v, a, 0 }; return whorl (to + bow - 0.10f * each, a, 0.955f * v, q_);
            });
            as (Mat::rim, Part::chambers, number);
            for (int side = 0; side < 2; ++side) b.surface (3, q2 (18), false, [&, side] (float u, float v, Vertex& q) { const float bow = 0.62f * each * (1.0f - v * v), thick = 0.040f * each * (1.0f + 0.4f * v); q.rest = { v, u, 2.0f }; V3 at = whorl (to + bow - 0.10f * each + thick * (u - 0.5f) * 2.0f, side == 0 ? 0.0f : pi, 0.955f * v, q_); at.z = -0.006f; return at; });
        }
        as (Mat::wall, Part::chambers, rooms - 1); b.surface (40, 20, false, [&] (float u, float v, Vertex& q) { const float a = pi + u * pi, bow = 0.62f * each * (1.0f - v * v); q.rest = { v, a, 0 }; return whorl (living + bow - 0.10f * each, a, 0.955f * v, q_); });
        as (Mat::tube, Part::tube);
        b.tube (14, 40 + rooms * 7, { 0, 0, 1 }, [&] (float s) { const float in = living - 0.05f + s * (last - living); V3 at = whorl (in, 0.0f, 0.10f, q_); at.z = 0.010f * reach (in, q_); return at; }, [&] (float s) { const float in = living - 0.05f + s * (last - living), t = (in - living) / each; return reach (in, q_) * (0.017f + 0.007f * std::pow (0.5f + 0.5f * std::cos (2.0f * pi * (t - 0.42f)), 8.0f)); });
        as (Mat::solid, Part::chambers, 40);        // before the first chamber there is only shell
        b.surface (20, 40, false, [&] (float u, float v, Vertex& q) { const float in = last + v * (end - last); q.rest = { u, v, 0 }; V3 at = whorl (in, u < 0.5f ? 0.0f : pi, std::abs (2.0f * u - 1.0f), q_); at.z = -0.002f; return at; });

        // (where the spiral begins it closes on itself)
        { Xf x; x.t = { 0, 0, 0.0f }; const float r = 0.86f * reach (end - 0.5f, q_); b.ball (28, 20, x, { r, r, r * 0.45f }, [] (V3) { return 1.0f; }); }

        // ---- its body, in the chamber it lives in
        as (Mat::head, Part::arms, 1);
        b.surface (56, 60, true, [&] (float u, float v, Vertex& q) { const float in = 0.25f + v * (living - 0.36f), a = 2.0f * pi * u, close = std::sqrt (std::max (0.0f, 1.0f - std::pow (v, 26.0f))) * std::sqrt (std::max (0.0f, 1.0f - std::pow (1.0f - v, 26.0f))); q.rest = { std::cos (a), v, std::sin (a) }; return whorl (in, a, 0.925f * close, q_); });

        // ---- the animal, in the mouth of its shell. L: forward out of it, up towards the older whorl, and across
        const float tall = 0.5f * (large - reach (2.0f * pi, q_) * 0.72f), wide = 0.56f * large, turn_ = mouthAt + 0.5f * pi - 0.40f; Xf L; L.cx = { std::cos (turn_), std::sin (turn_), 0 }; L.cy = { -std::sin (turn_), std::cos (turn_), 0 }; L.cz = { 0, 0, 1 }; L.t = whorl (0.0f, 0.0f, 0.0f, q_);
        const float in_ = -0.42f * p.shut;                              // (it draws back as the hood comes down)
        face.heart = V3 { 0.2f, 0.0f, 0.0f };
        // its head: a soft round body that fills the mouth
        as (Mat::head, Part::arms);
        { Xf x = L; x.t = L.point ({ -0.05f + in_, -0.06f * tall, 0.0f }); b.ball (64, 44, x, { 0.80f, tall * 0.86f, wide * 0.84f }, [] (V3 d) { return 1.0f + 0.05f * (fbm (d * 3.0f + V3 { 2, 5, 1 }, 3) - 0.5f); }); }
        // the hood: a leathery wedge over its head, that comes down as a door
        as (Mat::hood, Part::hood);
        {
            const V3 hinge { -0.30f, tall * 0.74f, 0.0f }; const Xf turn = Xf::about (hinge, { 0, 0, 1 }, -0.62f * p.shut); const Xf H = L * turn;
            auto hood = [&] (V3 d)
            {
                // round and high behind, drawn to a blunt front edge; flat below
                const float front = smooth (-0.4f, 1.0f, d.x); V3 at = hinge + V3 { 0.50f + 1.05f * d.x, (d.y > 0 ? 0.46f : 0.24f) * d.y * (1.0f - 0.30f * front) - 0.30f * front * front, wide * 0.90f * d.z * (1.0f - 0.26f * front) };
                return at + d * (0.050f * (fbm (d * 4.5f + V3 { 7, 1, 3 }, 3) - 0.5f) + 0.028f * smooth (0.58f, 0.80f, noise (d * 9.0f)));
            };
            b.surface (80, 64, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, ph = pi * v; const V3 d { -std::cos (ph), std::sin (ph) * std::cos (th), std::sin (ph) * std::sin (th) }; q.rest = d; return H.point (hood (d)); });
            face.hood = H.point (hood (unit (V3 { 0.35f, 0.80f, -0.45f })));
        }
        // the eyes: large, each on a short stalk, with a hole for a pupil
        for (int k = 0; k < 2; ++k)
        {
            const float side = k == 0 ? -1.0f : 1.0f; const V3 at = L.point ({ 0.40f + in_, 0.12f * tall, side * wide * 0.66f }), out = L.dir (unit (V3 { 0.42f, 0.10f, side * 0.90f })); const Xf x = frame (out, at); as (Mat::eye, Part::eye, k); b.ball (64, 46, x, { 0.33f, 0.42f, 0.44f }, [] (V3) { return 1.0f; }); if (k == 0) { face.eye = at; face.eyeOut = out; }
            as (Mat::head, Part::eye, k); b.tube (26, 10, L.cy, [&] (float s) { return at + out * (-0.42f + 0.40f * s); }, [] (float s) { return 0.38f + 0.07f * s - 0.28f * smooth (0.90f, 1.0f, s); });
        }
        // the arms: slender, in rings, each out of its sheath; they wave slowly, and draw in when the hood comes down
        for (int k = 0; k < 44; ++k)
        {
            const float ring_ = k < 12 ? 0.30f : (k < 26 ? 0.58f : 0.86f), a = 2.399963f * (float) k + 0.4f, near = hash (k, 3, 71), long_ = (0.62f + 0.62f * near) * (1.0f - 0.60f * p.shut); const V3 root = L.point ({ 0.56f - 0.26f * ring_ + in_, tall * (-0.20f + 0.52f * ring_ * std::cos (a)), wide * 0.62f * ring_ * std::sin (a) });
            const V3 way = L.dir (unit (V3 { 1.0f, 0.62f * ring_ * std::cos (a) - 0.12f, 0.62f * ring_ * std::sin (a) })), side = unit (cross (way, V3 { 0.2f, 0.4f, 1.0f })), up = cross (side, way); const float curl = 0.9f * (hash (k, 4, 71) - 0.5f), ph = 6.2832f * hash (k, 5, 71);
            auto line = [&] (float s) { const float w = 0.16f * s * s * std::sin (beat + ph + 2.0f * s), z = 0.16f * s * s * std::cos (beat + ph * 1.7f); return root + way * (long_ * s) + up * (curl * 0.42f * s * s + w) + side * ((hash (k, 6, 71) - 0.5f) * 0.5f * s * s + z) - V3 { 0, 0.10f * s * s, 0 }; };
            as (Mat::sheath, Part::arms, k); b.tube (12, 14, side, [&] (float s) { return line (0.36f * s - 0.04f); }, [] (float s) { return 0.082f - 0.014f * s - 0.055f * smooth (0.93f, 1.0f, s); });
            as (Mat::arm, Part::arms, k); b.tube (10, 34, side, [&] (float s) { return line (0.26f + 0.74f * s); }, [] (float s) { return (0.052f - 0.026f * s) * std::sqrt (std::max (0.0f, 1.0f - std::pow (s, 14.0f))); });
            if (k >= 32 && k < 38) face.tips[k - 32] = line (0.55f);
        }
        // the funnel, under them
        {
            const V3 on = L.point ({ 0.34f + in_, -0.74f * tall, 0.0f }), out = L.dir (unit (V3 { 0.96f, -0.10f, 0.0f })); const Xf x = frame (out, on); as (Mat::funnel, Part::funnel);
            b.surface (36, 26, true, [&] (float u, float v, Vertex& q) { const float th = 2.0f * pi * u, h = std::min (1.0f, v / 0.62f), t = std::max (0.0f, (v - 0.62f) / 0.38f), lip = 0.040f, r = mix (0.38f, 0.175f, smooth (0.0f, 1.0f, h)) - lip * (1.0f - std::cos (t * pi)), z = -0.16f + 0.70f * h + lip * std::sin (t * pi); q.rest = { v, std::cos (th), std::sin (th) }; return x.point ({ z, std::cos (th) * r, std::sin (th) * r * 1.2f }); });
            face.funnel = x.point ({ 0.52f, 0, 0 }); face.funnelOut = out;
        }
        for (int k = 0; k < 6; ++k) face.outer[k] = whorl (1.6f + 0.55f * (float) k, 0.0f, 1.0f, q_);
        return m;
    }
}
