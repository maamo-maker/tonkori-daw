#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

/*  What the animals of the series are drawn with: places in space, noise, colours as light, and the camera. Standard C++
    only, no JUCE. */

namespace tonkori::fx::creature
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

    struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool empty() const noexcept { return x1 <= x0 || y1 <= y0; } };

    /** Light to what a screen shows, premultiplied, with how much of the point is covered. */
    inline std::uint32_t pack (V3 c, float cover, int x, int y) noexcept
    {
        auto film = [] (float v) { v = std::max (0.0f, v) * 0.82f; return clamp01 ((v * (2.51f * v + 0.03f)) / (v * (2.43f * v + 0.59f) + 0.14f)); };
        auto screenCurve = [] (float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f; };
        const float grain = (hash (x, y, 1) - 0.5f) * (1.4f / 255.0f);
        auto byte = [&] (float v) { return (std::uint32_t) (clamp01 ((screenCurve (film (v)) + grain) * cover) * 255.0f + 0.5f); };
        return ((std::uint32_t) (cover * 255.0f + 0.5f) << 24) | (byte (c.x) << 16) | (byte (c.y) << 8) | byte (c.z);
    }
}
