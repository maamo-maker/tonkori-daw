#pragma once

/*  What Milnesium's tardigrade stands in (part of MilnesiumRender.h): moss, leaf by leaf, with dew on it, and the drop. */

namespace tonkori::fx::milnesium3d
{
    /** A patch of moss: star-shaped shoots, each of a dozen and a half folded leaves, and beads of dew. Made once. */
    struct Moss
    {
        struct Leaf { V3 p, n; float across = 0, along = 0, deep = 0; std::uint16_t own = 0; };      // deep: how far down among the others (0 open to 1)
        struct Bead { V3 p; float r = 0.05f; };
        struct Kind { std::vector<Leaf> v; std::vector<std::uint32_t> t; } fine, plain;               // two finenesses of the same leaves
        std::vector<Bead> dew;

        static float topAt (float x, float z) noexcept
        {
            const float d = std::sqrt ((x + 0.4f) * (x + 0.4f) + z * z);
            const float cushions = fbm ({ x * 0.42f + 3.0f, 1.0f, z * 0.42f }, 2) - 0.5f;
            return mix (-0.06f, 0.16f + 1.25f * cushions, smooth (3.0f, 6.0f, d)) + 0.16f * cushions;
        }
        void grow()
        {
            static constexpr float reach = 10.8f, apart = 0.60f;
            const int n = (int) (reach / apart) + 1;
            for (int j = -n; j <= n; ++j)
                for (int i = -n; i <= n; ++i)
                {
                    const float x = ((float) i + 0.85f * (hash (i, j, 21) - 0.5f) + 0.5f * (float) (j & 1)) * apart - 0.4f, z = ((float) j + 0.85f * (hash (i, j, 22) - 0.5f)) * apart;
                    if ((x + 0.4f) * (x + 0.4f) + z * z > reach * reach) continue;
                    shoot (i, j, { x, topAt (x, z) - 0.16f * hash (i, j, 23), z });
                }
            // (under the drop there are no beads: it has them)
            dew.erase (std::remove_if (dew.begin(), dew.end(), [] (const Bead& b) { return (b.p.x + 0.4f) * (b.p.x + 0.4f) / 14.0f + b.p.z * b.p.z / 9.5f < 1.0f; }), dew.end());
            // and a few large ones that lie between the shoots, each with a small one beside it
            for (int k = 0; k < 44; ++k)
            {
                const float a = 2.39996f * (float) k + 0.6f * hash (k, 1, 41), d = 4.55f + 3.1f * hash (k, 2, 41), r = 0.11f + 0.17f * std::pow (hash (k, 3, 41), 1.6f), x = d * std::cos (a) - 0.4f, z = d * std::sin (a);
                dew.push_back ({ { x, topAt (x, z) + 0.45f * r, z }, r });
                if (hash (k, 4, 41) > 0.4f) dew.push_back ({ { x + 1.25f * r, topAt (x, z) + 0.20f * r, z + 0.5f * r }, 0.45f * r });
            }
        }

    private:
        void shoot (int i, int j, V3 tip)
        {
            const float size = 0.78f + 0.42f * hash (i, j, 24), turn = 6.2832f * hash (i, j, 25);
            const V3 lean = unit (V3 { 0.34f * (hash (i, j, 26) - 0.5f), 1.0f, 0.34f * (hash (i, j, 27) - 0.5f) }), side = unit (cross (lean, V3 { 1, 0, 0.01f })), other = cross (lean, side);
            const int leaves = 15 + (int) (5.0f * hash (i, j, 28));
            for (int k = 0; k < leaves; ++k)
            {
                // the inner ones stand, the outer ones lie open and bend back
                const float q = (float) k / (float) (leaves - 1), a = turn + 2.39996f * (float) k, rnd = hash (i * 31 + k, j, 29);
                const V3 out = side * std::cos (a) + other * std::sin (a);
                const float length_ = size * mix (0.30f, 0.86f, std::sqrt (q)) * (0.88f + 0.24f * rnd), wide = length_ * mix (0.105f, 0.150f, q), stand = mix (1.35f, 0.18f, std::pow (q, 0.75f)), bend = mix (0.10f, 1.15f, q) * (0.8f + 0.5f * hash (i, j * 31 + k, 30)), twist = 0.5f * (hash (i + k * 7, j, 31) - 0.5f);
                const V3 root = tip - lean * (0.02f + 0.40f * q * size);
                const auto own = (std::uint16_t) (hash (i * 17 + k, j * 13, 32) * 65535.0f);
                for (int which = 0; which < 2; ++which)
                {
                    Kind& to = which == 0 ? fine : plain;
                    const int rows = which == 0 ? 9 : 4;
                    const auto base = (std::uint32_t) to.v.size();
                    for (int s = 0; s <= rows; ++s)
                    {
                        const float v = (float) s / (float) rows, el = stand - bend * v * v * 0.9f;
                        // along the curve, by its mean slope so far
                        const float mean = stand - bend * v * v * 0.3f;
                        const V3 go = unit (out * std::cos (el) + lean * std::sin (el)), place = root + (out * std::cos (mean) + lean * std::sin (mean)) * (length_ * v);
                        const V3 across0 = unit (cross (lean, out)), face0 = unit (cross (go, across0));
                        const float t = twist * v; const V3 across = across0 * std::cos (t) + face0 * std::sin (t), face = unit (cross (go, across)) * (dot (cross (go, across), lean) < 0 ? -1.0f : 1.0f);
                        const float w = wide * std::pow (std::sin (pi * std::min (1.0f, 0.10f + 0.90f * std::pow (v, 0.72f))), 0.75f) * (v >= 1.0f ? 0.02f : 1.0f) * (1.0f + 0.06f * std::sin (v * 23.0f + 9.0f * rnd));
                        const float fold = mix (0.55f, 0.28f, v);                    // its two halves are folded up along the rib
                        for (int c = -1; c <= 1; ++c)
                        {
                            Leaf l; l.along = v; l.across = (float) c; l.own = own;
                            l.p = place + across * ((float) c * w) + face * (std::abs ((float) c) * w * fold);
                            l.n = unit (face - across * ((float) c * fold * 0.9f));
                            l.deep = clamp01 ((tip.y - l.p.y) * 1.9f + 0.55f * (1.0f - v) * (0.3f + 0.7f * q) + 0.03f);
                            to.v.push_back (l);
                        }
                    }
                    for (int s = 0; s < rows; ++s)
                        for (int c = 0; c < 2; ++c)
                        {
                            const auto a0 = base + (std::uint32_t) (s * 3 + c), b0 = a0 + 1, c0 = a0 + 3, d0 = a0 + 4;
                            for (auto id : { a0, c0, d0, a0, d0, b0 }) to.t.push_back (id);
                        }
                    // dew: at the tips of some, and on the open faces of others
                    if (which == 0 && q > 0.25f)
                    {
                        const float has = hash (i * 5 + k, j * 7, 33);
                        const float r = (0.028f + 0.120f * std::pow (hash (i, j + k * 3, 34), 2.4f)) * size;
                        if (has > 0.86f) dew.push_back ({ to.v[base + (std::uint32_t) (rows * 3 + 1)].p - V3 { 0, 0.35f * r, 0 }, r });
                        else if (has < 0.11f)
                        {
                            const auto& on = to.v[base + (std::uint32_t) ((3 + (int) (has * 36.0f)) * 3 + 1)];
                            dew.push_back ({ on.p + on.n * (r * 0.8f), r });
                            dew.push_back ({ to.v[base + (std::uint32_t) (6 * 3 + 1)].p + on.n * (r * 0.3f), r * 0.45f });
                        }
                    }
                }
            }
        }
    };

    //==============================================================================
    class Scenery
    {
    public:
        const std::atomic<bool>* stop = nullptr;
        std::shared_ptr<const Moss> moss;
        bool stopped() const noexcept { return stop != nullptr && stop->load (std::memory_order_relaxed); }

        /** Starts a ground over, for this view and size. `plain`: the quick kind, for one pass while it turns. */
        void begin (const View& v, int width, int height, const Look& l, bool plain)
        {
            view = v; w = width; h = height; look = l; coarse = plain;
            canvas.size (w, h); row = 0;
        }
        /** One more pass: the picture is the mean of those so far. */
        void pass()
        {
            if (row == 0 && ! begun()) return;
            const int k = canvas.passes; const auto& kind = coarse ? moss->plain : moss->fine;
            const float share = 1.0f / (float) (k + 1);
            if (k == 0) spread.assign ((size_t) (w * h), 0.0f);
            for (; row < h && ! stopped(); ++row)
                for (int x = 0; x < w; ++x)
                {
                    const int y = row; const auto at = (size_t) (y * w + x); const auto id = nearest[at];
                    const V3 ray = lens.ray ((float) x + 0.5f, (float) y + 0.5f);
                    V3 c;
                    if (id == none) c = under (lens.from, ray);
                    else if (id >= beads) c = bead (moss->dew[id - beads], (float) x + 0.5f, (float) y + 0.5f, ray);
                    else c = leaf (kind, id, (float) x + 0.5f, (float) y + 0.5f, ray);
                    c = { std::min (c.x, 9.0f), std::min (c.y, 9.0f), std::min (c.z, 9.0f) };
                    auto& to = canvas.c[at]; to = to + (c - to) * share;
                    const float iw = id == none ? 1.0f / 22.0f : depth[at];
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
        int passes() const noexcept { return canvas.passes; }

        static void show (const Canvas& c, Picture& out)
        {
            out.size (c.w, c.h);
            for (int y = 0; y < c.h; ++y) for (int x = 0; x < c.w; ++x) out.argb[(size_t) (y * c.w + x)] = pack (c.c[(size_t) (y * c.w + x)], 1.0f, x, y);
        }

        //==============================================================================
        /** The drop it stands in, this much of it (0 to 1): `behind` is the moss as the water bends it, to lay under the
            animal; `front` what its near side mirrors, to lay over it. */
        static void drawDrop (Picture& behind, Picture& front, float water, const View& v, const Canvas& ground, const Look& look, const std::atomic<bool>* stop = nullptr)
        {
            const int w = ground.w, h = ground.h;
            behind.size (w, h); front.size (w, h);
            const float s = clamp01 (water), wide = 0.58f + 0.42f * std::pow (s, 0.60f);
            if (s < 0.01f) return;
            const Camera cam (v, w, h);
            Light light = lightFor (look, cam);
            // (its own window lies near its rim, clear of the face)
            light.window = unit (light.toEye * 0.10f + light.up * 0.72f - light.right * 0.92f); light.windowAcross = unit (light.right - light.window * dot (light.right, light.window)); light.windowUp = cross (light.windowAcross, light.window); if (dot (light.windowUp, light.up) < 0) light.windowUp = -light.windowUp;
            const V3 mid { -0.25f, -0.10f, 0.0f }, half { 4.25f * wide, 4.05f * s + 0.04f, 3.45f * wide };     // it sinks faster than it draws in: at the last a puddle
            auto into = [&] (V3 p) { return V3 { (p.x - mid.x) / half.x, (p.y - mid.y) / half.y, (p.z - mid.z) / half.z }; };
            // its skin is not quite still
            auto normal = [&] (V3 p)
            {
                const V3 n = unit (V3 { (p.x - mid.x) / (half.x * half.x), (p.y - mid.y) / (half.y * half.y), (p.z - mid.z) / (half.z * half.z) });
                const float a = noise (p * 0.85f), b = noise (p * 0.85f + V3 { 9, 2, 5 }), c = noise (p * 0.85f + V3 { 3, 7, 1 });
                return unit (n + V3 { a - 0.5f, b - 0.5f, c - 0.5f } * 0.10f);
            };
            auto bent = [] (V3 d, V3 n, float ratio) { const float c = -dot (d, n), k = 1.0f - ratio * ratio * (1.0f - c * c); return k <= 0 ? d + n * (2.0f * c) : unit (d * ratio + n * (ratio * c - std::sqrt (k))); };

            // ---- the lamp's light, gathered by the water on the moss: rays sent through it and counted where they land
            static constexpr int cells = 220; static constexpr float reach = 6.4f;
            std::vector<float> caught ((size_t) (cells * cells), 0.0f), soft (caught.size());
            const V3 L = light.toLamp, a1 = unit (cross (L, V3 { 0, 1, 0.01f })), a2 = cross (a1, L);
            static constexpr int rays = 460; static constexpr float span = 5.4f;
            const float each = std::pow (2.0f * span / (float) rays, 2.0f) / L.y / std::pow (2.0f * reach / (float) cells, 2.0f);       // (even light, unbent, counts as 1)
            for (int j = 0; j < rays; ++j)
                for (int i = 0; i < rays; ++i)
                {
                    const float x = ((float) i + 0.5f) / (float) rays * 2.0f - 1.0f, y = ((float) j + 0.5f) / (float) rays * 2.0f - 1.0f;
                    const V3 from = V3 { mid.x, 0.0f, mid.z } + a1 * (x * span) + a2 * (y * span) + L * 9.0f, o = into (from), d { -L.x / half.x, -L.y / half.y, -L.z / half.z };
                    const float a = dot (d, d), b = dot (o, d), c = dot (o, o) - 1.0f, q = b * b - a * c;
                    V3 at = from, go = -L;
                    if (q > 0) { const float t = (-b - std::sqrt (q)) / a; const V3 p = from - L * t; if (p.y > 0.0f) { const V3 n = normal (p); at = p; go = bent (-L, n, 0.752f); } }
                    if (go.y > -0.05f) continue;
                    const V3 land = at + go * (at.y / -go.y);
                    const float gx = (land.x - mid.x + reach) / (2 * reach) * cells - 0.5f, gz = (land.z - mid.z + reach) / (2 * reach) * cells - 0.5f; const int cx = (int) std::floor (gx), cz = (int) std::floor (gz);
                    if (cx < 0 || cz < 0 || cx >= cells - 1 || cz >= cells - 1) continue;
                    const float fx = gx - (float) cx, fz = gz - (float) cz; auto* k = &caught[(size_t) (cz * cells + cx)];
                    k[0] += each * (1 - fx) * (1 - fz); k[1] += each * fx * (1 - fz); k[cells] += each * (1 - fx) * fz; k[cells + 1] += each * fx * fz;
                }
            for (int z = 0; z < cells; ++z) for (int x = 0; x < cells; ++x)
            {
                float t = 0, all = 0;
                for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { const float g = (i == 0 ? 2.0f : 1.0f) * (j == 0 ? 2.0f : 1.0f); t += g * caught[(size_t) (std::min (cells - 1, std::max (0, z + j)) * cells + std::min (cells - 1, std::max (0, x + i)))]; all += g; }
                soft[(size_t) (z * cells + x)] = t / all;
            }
            auto gathered = [&] (V3 p)
            {
                const float gx = (p.x - mid.x + reach) / (2 * reach) * cells - 0.5f, gz = (p.z - mid.z + reach) / (2 * reach) * cells - 0.5f; const int cx = (int) std::floor (gx), cz = (int) std::floor (gz);
                if (cx < 0 || cz < 0 || cx >= cells - 1 || cz >= cells - 1) return 1.0f;
                const float fx = gx - (float) cx, fz = gz - (float) cz; const float* k = &soft[(size_t) (cz * cells + cx)];
                const float edge = smooth (4.6f, 3.9f * 1.32f - 0.95f, std::max (std::abs (p.x - mid.x), std::abs (p.z - mid.z)));
                return mix (1.0f, mix (mix (k[0], k[1], fx), mix (k[cells], k[cells + 1], fx), fz), edge);
            };

            const V3 o = into (cam.eye); const float tint = std::min (1.0f, 2.2f * s);
            struct Hit { bool in = false; V3 p; float edge = -1.0f; };                   // edge: past the water's outline, or its foot, by this much
            auto meet = [&] (float px, float py, V3& ray)
            {
                ray = unit (cam.forward * cam.scale + cam.right * (px - cam.midX) + cam.upward * (cam.midY - py));
                const V3 r { ray.x / half.x, ray.y / half.y, ray.z / half.z };
                const float a = dot (r, r), b = dot (o, r), c = dot (o, o) - 1.0f, q = b * b - a * c;
                const float t = (-b - std::sqrt (std::max (0.0f, q))) / a; const V3 p = cam.eye + ray * t;
                return Hit { q > 0.0f && p.y > 0.0f, p, q };
            };
            for (int y = 0; y < h; ++y)
            {
                if (stop != nullptr && stop->load (std::memory_order_relaxed)) return;
                for (int x = 0; x < w; ++x)
                {
                    V3 ray; const float px = (float) x + 0.5f, py = (float) y + 0.5f;
                    // outside, the lamp's light the water threw out of itself still lands on the moss, and its foot is in shade
                    V3 dummy, firstRay; Hit first = meet (px, py, firstRay);
                    // how much of the point it covers: how far its middle is from the outline, and from the foot, in points
                    float cover = 0.0f;
                    {
                        const Hit right = meet (px + 1.0f, py, dummy), below = meet (px, py + 1.0f, dummy);
                        auto points = [] (float at_, float r, float b) { const float dx = r - at_, dy = b - at_; return at_ / std::max (1.0e-9f, std::sqrt (dx * dx + dy * dy)); };
                        cover = clamp01 (0.5f + std::min (points (first.edge, right.edge, below.edge), points (first.p.y, right.p.y, below.p.y)));
                        if (cover > 0.0f && ! first.in) { static constexpr float nx[8] { -0.6f, 0.6f, 0, 0, -0.5f, 0.5f, -0.5f, 0.5f }, ny[8] { 0, 0, -0.6f, 0.6f, -0.5f, -0.5f, 0.5f, 0.5f }; for (int k = 0; k < 8 && ! first.in; ++k) first = meet (px + nx[k], py + ny[k], firstRay); if (! first.in) cover = 0.0f; }
                    }
                    const auto at = (size_t) (y * w + x);
                    if (cover < 1.0f)
                    {
                        meet (px, py, ray);
                        if (ray.y < -0.02f)
                        {
                            const V3 land = cam.eye + ray * (cam.eye.y / -ray.y); const float g = gathered (land);
                            if (g < 0.985f) behind.argb[at] = (std::uint32_t) (clamp01 ((1.0f - g) * (look.light ? 0.26f : 0.42f)) * 255.0f) << 24;
                            else if (g > 1.03f) { const float a = std::min (0.55f, (g - 1.0f) * 0.16f); behind.argb[at] = pack (ground.at (px, py) * (1.0f + 1.2f * (g - 1.0f)) , a, x, y); }
                        }
                    }
                    if (cover <= 0.0f) continue;
                    const V3 p = first.p, n = normal (p); ray = firstRay;
                    const float ne = std::max (0.0f, -dot (n, ray)), fres = 0.02f + 0.98f * std::pow (1.0f - ne, 4.6f);

                    // ---- through the water to the moss, or out at the far side
                    V3 go = bent (ray, n, 0.752f), seen;
                    float path = 0.0f;
                    {
                        const float ground_ = go.y < -0.001f ? p.y / -go.y : 1.0e9f;
                        const V3 q = into (p), r { go.x / half.x, go.y / half.y, go.z / half.z }; const float far_ = std::max (0.0f, -2.0f * dot (q, r) / dot (r, r));
                        const float leaves = smooth (0.72f, 1.10f, ground_ / std::max (0.001f, far_));          // from the moss inside to what lies beyond
                        V3 floor_, beyond_;
                        if (leaves < 1.0f)
                        {
                            const V3 land = p + go * ground_; const auto to = cam.toScreen (land); path = ground_;
                            const float light_ = gathered (land);
                            floor_ = ground.at (to.x, to.y) * (0.50f + 0.50f * std::min (4.5f, light_));
                            if (light_ > 1.0f) floor_ = floor_ + V3 { 0.95f, 1.0f, 0.72f } * (0.05f * std::min (3.0f, light_ - 1.0f));
                        }
                        if (leaves > 0.0f)
                        {
                            const V3 out = p + go * far_, m = normal (out), away = bent (go, -m, 1.33f); path = leaves > 0.5f ? far_ : path;
                            const V3 on = out + away * (away.y < -0.03f ? std::min (14.0f, out.y / -away.y) : 14.0f); const auto to = cam.toScreen (on);
                            beyond_ = ground.at (to.x, to.y);
                        }
                        seen = mix (floor_, beyond_, leaves);
                        const float t = (look.light ? 0.030f : 0.055f) * path * tint;
                        seen = seen * V3 { std::exp (-1.10f * t), std::exp (-0.28f * t), std::exp (-0.34f * t) } + (look.light ? V3 { 0.42f, 0.62f, 0.62f } : V3 { 0.030f, 0.095f, 0.105f }) * (1.0f - std::exp (-1.4f * t));
                    }
                    // its foot: a dark line where the water turns up at the rim, and a bright one inside it
                    const float rise = p.y / std::max (0.15f, half.y);
                    seen = seen * mix (0.55f, 1.0f, smooth (0.0f, 0.045f, rise)) + (light.lamp * V3 { 0.10f, 0.13f, 0.12f }) * (std::exp (-std::pow ((rise - 0.055f) / 0.035f, 2.0f)) * tint);
                    behind.argb[at] = over (pack (seen, cover, x, y), behind.argb[at]);

                    // ---- what its near side mirrors
                    const V3 R = ray - n * (2.0f * dot (ray, n));
                    V3 add = light.mirrored (R, 0.02f) * fres;
                    const float w_ = dot (R, light.window);
                    float pane = 0.0f;
                    if (w_ > 0.2f)
                    {
                        const float wx = dot (R, light.windowAcross) / w_, wy = dot (R, light.windowUp) / w_;
                        pane = smooth (0.44f, 0.41f, std::abs (wx)) * smooth (0.56f, 0.53f, std::abs (wy)) * (1.0f - std::max (smooth (0.036f, 0.024f, std::abs (wx)), smooth (0.036f, 0.024f, std::abs (wy - 0.05f)))) * (0.55f + 0.45f * smooth (-0.8f, 0.8f, wy - 0.6f * wx));
                    }
                    const float glint = std::pow (std::max (0.0f, dot (R, light.toLamp)), 900.0f);
                    add = add + light.lamp * (pane * 0.20f * smooth (0.15f, 0.5f, s) + glint * 0.9f) + light.rim * (std::pow (1.0f - ne, 3.2f) * 0.22f);
                    const float body = clamp01 (0.012f + 0.70f * fres + 0.20f * pane + 0.8f * glint);
                    front.argb[at] = pack (add * (1.0f / std::max (0.03f, body)), body * cover, x, y); front.near[at] = 1.0f / std::max (0.1f, dot (p - cam.eye, cam.forward));
                }
            }
        }

        /** The water in front of an animal that is taller than it: gone where the animal is the nearer. */
        static void cut (Picture& front, const Picture& animal, Box box)
        {
            if (front.w != animal.w || front.h != animal.h) return;
            for (int y = box.y0; y < box.y1; ++y) for (int x = box.x0; x < box.x1; ++x) { const auto at = (size_t) (y * front.w + x); if (animal.near[at] > front.near[at]) front.argb[at] = 0; }
        }

        static Light lightFor (const Look& look, const Camera& c)
        {
            Light l; l.pale = look.light; l.toLamp = unit (Renderer::toLight); l.aim (c);
            l.lamp = look.light ? V3 { 2.45f, 2.34f, 2.14f } : V3 { 2.62f, 2.42f, 2.06f };
            l.sky = look.light ? V3 { 0.98f, 1.00f, 1.03f } : mix (V3 { 0.36f, 0.48f, 0.53f }, look.high * 2.4f, 0.55f);
            l.ground = mix (look.ground * 0.9f, V3 { 0.44f, 0.36f, 0.26f }, look.light ? 0.62f : 0.28f);
            l.rim = look.light ? V3 { 0.95f, 0.98f, 1.0f } : V3 { 0.70f, 1.22f, 1.36f };
            return l;
        }

    private:
        /** What a pass needs before its first row: the shadows, and what is nearest at every pixel. */
        bool begun()
        {
            const int k = canvas.passes;
            Shift s = shiftFor (k);
            if (coarse) s = {};
            lens = Lens (view, w, h, coarse ? 0.0f : 0.40f, focus, s);
            light = lightFor (look, Camera (view, w, h));
            if (! coarse) { const V3 a = unit (cross (light.toLamp, V3 { 0, 1, 0 })), b = cross (light.toLamp, a); light.toLamp = unit (light.toLamp + a * (0.085f * s.lampA) + b * (0.085f * s.lampB)); }
            const auto& kind = coarse ? moss->plain : moss->fine;
            shade_ (kind);
            if (stopped()) return false;
            nearest.assign ((size_t) (w * h), none); depth.assign ((size_t) (w * h), 0.0f);
            spots.resize (kind.v.size());
            for (size_t i = 0; i < kind.v.size(); ++i) spots[i] = lens.see (kind.v[i].p);
            const auto count = (std::uint32_t) (kind.t.size() / 3);
            for (std::uint32_t n = 0; n < count; ++n)
            {
                const auto &a = spots[kind.t[n * 3]], &b = spots[kind.t[n * 3 + 1]], &c = spots[kind.t[n * 3 + 2]];
                if (a.iw <= 0.07f && b.iw <= 0.035f) continue;
                if (a.iw <= 0 || b.iw <= 0 || c.iw <= 0) continue;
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
            if (stopped()) return false;
            // the beads, as round things
            for (std::uint32_t n = 0; n < (std::uint32_t) moss->dew.size(); ++n)
            {
                const auto& b = moss->dew[n]; const auto s_ = lens.see (b.p);
                if (s_.iw <= 0.035f) continue;
                const float r = b.r * lens.scale * s_.iw; if (r < 0.7f) continue;
                for (int y = std::max (0, (int) (s_.y - r)); y <= std::min (h - 1, (int) (s_.y + r)); ++y)
                    for (int x = std::max (0, (int) (s_.x - r)); x <= std::min (w - 1, (int) (s_.x + r)); ++x)
                    {
                        const float dx = ((float) x + 0.5f - s_.x) / r, dy = ((float) y + 0.5f - s_.y) / r, q = dx * dx + dy * dy;
                        if (q >= 1.0f) continue;
                        const float z = 1.0f / s_.iw - b.r * std::sqrt (1.0f - q), iw = 1.0f / z; const auto at = (size_t) (y * w + x);
                        if (iw > depth[at]) { depth[at] = iw; nearest[at] = beads + n; }
                    }
            }
            return true;
        }

        static constexpr std::uint32_t none = 0xffffffffu, beads = 0x40000000u;
        View view; int w = 0, h = 0; Look look; bool coarse = false;
        Canvas canvas; int row = 0; Lens lens; Light light; const void* shadowOf = nullptr;
        static constexpr float focus = 14.6f;
        std::vector<float> depth, spread, far;
        std::vector<std::uint32_t> nearest;
        std::vector<Camera::Spot> spots;
        V3 lampRight, lampUp, lampAlong; int shadowSize = 0;
        static constexpr float shadowHalf = 10.5f;

        static std::uint32_t over (std::uint32_t a, std::uint32_t b) noexcept
        {
            const unsigned k = 255 - (a >> 24); std::uint32_t q = 0;
            for (int c = 0; c < 32; c += 8) q |= std::min (255u, ((a >> c) & 255) + (((b >> c) & 255) * k + 127) / 255) << c;
            return q;
        }

        void shade_ (const Moss::Kind& kind)
        {
            if (coarse && shadowOf == (const void*) &kind) return;                 // (the lamp stands still: while the view turns, its shadows stay)
            shadowOf = coarse ? (const void*) &kind : nullptr;
            shadowSize = coarse ? 512 : 1280;
            lampAlong = -light.toLamp; lampRight = unit (cross (lampAlong, V3 { 0, 1, 0.001f })); lampUp = cross (lampRight, lampAlong);
            far.assign ((size_t) (shadowSize * shadowSize), 1.0e9f);
            std::vector<V3> at (kind.v.size());
            for (size_t i = 0; i < at.size(); ++i) at[i] = onLamp (kind.v[i].p);
            for (size_t n = 0; n + 2 < kind.t.size(); n += 3)
            {
                const auto &a = at[kind.t[n]], &b = at[kind.t[n + 1]], &c = at[kind.t[n + 2]];
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (std::abs (area) < 1.0e-6f) continue;
                const float inv = 1.0f / area;
                const int x0 = std::max (0, (int) std::floor (std::min ({ a.x, b.x, c.x }))), x1 = std::min (shadowSize - 1, (int) std::floor (std::max ({ a.x, b.x, c.x }))), y0 = std::max (0, (int) std::floor (std::min ({ a.y, b.y, c.y }))), y1 = std::min (shadowSize - 1, (int) std::floor (std::max ({ a.y, b.y, c.y })));
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x)
                    {
                        const float px = (float) x + 0.5f, py = (float) y + 0.5f, l0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv, l1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv, l2 = 1.0f - l0 - l1;
                        if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                        auto& f = far[(size_t) (y * shadowSize + x)]; f = std::min (f, l0 * a.z + l1 * b.z + l2 * c.z);
                    }
            }
        }
        V3 onLamp (V3 p) const noexcept { p.x += 0.4f; return { (dot (p, lampRight) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize, (dot (p, lampUp) / shadowHalf * 0.5f + 0.5f) * (float) shadowSize, dot (p, lampAlong) }; }
        /** How lit a place is, and through how much leaf. */
        float lit (V3 p) const noexcept
        {
            const V3 q = onLamp (p); const int x = (int) q.x, y = (int) q.y;
            if (x < 1 || y < 1 || x >= shadowSize - 1 || y >= shadowSize - 1) return 1.0f;
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += clamp01 (1.0f + (far[(size_t) ((y + (k >> 1)) * shadowSize + x + (k & 1))] - q.z + 0.035f) * 30.0f);
            return s * 0.25f;
        }

        V3 fogged (V3 c, V3 p, V3 back) const noexcept
        {
            const float away = length (V3 { p.x + 0.4f, 0.0f, p.z });
            const float pool = smooth (7.4f, 1.6f, away);
            c = c * (look.light ? mix (0.95f, 1.06f, pool) : mix (0.26f, 1.10f, pool));
            const V3 flat = unit (V3 { std::sin (view.yaw), 0.0f, std::cos (view.yaw) });
            return mix (c, back, std::max (smooth (4.6f, 10.0f, dot (V3 { p.x + 0.4f, 0.0f, p.z }, flat)), smooth (9.0f, 10.7f, away)));
        }
        /** Beyond the moss: soft light, and round lights far out of focus. */
        V3 beyond (V3 ray, const Camera& cam) const noexcept
        {
            const float z = std::max (0.05f, dot (ray, cam.forward)), ax = dot (ray, cam.right) / z * cam.view.zoom * 0.5f, ay = dot (ray, cam.upward) / z * cam.view.zoom * 0.5f;
            V3 back = mix (look.low, look.high, smooth (-0.55f, 0.55f, ay + 0.25f * (0.5f - std::abs (ax + 0.35f))));
            for (int k = 0; k < 22; ++k)
            {
                const float x = -1.0f + 2.1f * hash (k, 1, 4), y = -0.02f + 0.56f * hash (k, 2, 4), size = 0.028f + 0.075f * hash (k, 3, 4);
                const float d = std::sqrt ((ax - x) * (ax - x) + (ay - y) * (ay - y)) / size;
                if (d < 1.15f) back = back + mix (look.high, look.ground, hash (k, 5, 4)) * ((look.light ? 0.05f : 0.50f) * hash (k, 6, 4) * smooth (1.06f, 0.96f, d) * (0.55f + 0.45f * d * d * d));
            }
            return back;
        }
        V3 under (V3 from, V3 ray) const noexcept
        {
            const V3 back = beyond (ray, lens);
            if (ray.y > -0.02f) return back;
            const V3 p = from + ray * ((from.y + 0.9f) / -ray.y);
            if (length (V3 { p.x + 0.4f, 0, p.z }) > 10.6f) return back;
            return fogged (look.light ? mix (look.low * 0.35f, look.ground * 0.3f, 0.6f) : V3 { 0.010f, 0.013f, 0.008f }, p, back);
        }

        V3 leaf (const Moss::Kind& kind, std::uint32_t id, float px, float py, V3 ray) const noexcept
        {
            const auto &va = kind.v[kind.t[id * 3]], &vb = kind.v[kind.t[id * 3 + 1]], &vc = kind.v[kind.t[id * 3 + 2]];
            const auto &a = spots[kind.t[id * 3]], &b = spots[kind.t[id * 3 + 1]], &c = spots[kind.t[id * 3 + 2]];
            const float inv = 1.0f / ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
            float l0 = clamp01 (((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) * inv), l1 = std::min (1.0f - l0, clamp01 (((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) * inv)), l2 = 1.0f - l0 - l1;
            l0 *= a.iw; l1 *= b.iw; l2 *= c.iw; const float r = 1.0f / (l0 + l1 + l2); l0 *= r; l1 *= r; l2 *= r;
            const V3 p = va.p * l0 + vb.p * l1 + vc.p * l2; V3 n = unit (va.n * l0 + vb.n * l1 + vc.n * l2);
            const float across = va.across * l0 + vb.across * l1 + vc.across * l2, along = va.along * l0 + vb.along * l1 + vc.along * l2, deep = va.deep * l0 + vb.deep * l1 + vc.deep * l2, own = (float) va.own / 65535.0f;
            const V3 toEye = -ray;
            const bool back = dot (n, toEye) < 0; if (back) n = -n;

            static const V3 lime = hue (0xb9cf52), fresh = hue (0x6fa03a), deepGreen = hue (0x1f5226), straw = hue (0xc9a552), rust = hue (0x9a5a2c);
            const V3 tone = look.ground * V3 { 1.05f, 1.05f, 0.95f };
            V3 colour = mix (mix (deepGreen, mix (fresh, tone, 0.45f), smooth (0.05f, 0.70f, along) * (0.65f + 0.5f * own)), lime, 0.55f * smooth (0.45f, 1.0f, along) * (0.45f + 0.8f * own));
            if (own > 0.94f) colour = mix (colour, mix (rust, straw, along), 0.75f);                 // an old one here and there
            // its cells, in rows from the rib to the edge, and the rib itself
            const float qx = across * 7.5f + 20.0f, qy = along * 34.0f + (((int) std::floor (qx)) & 1 ? 0.5f : 0.0f), fx = std::abs (qx - std::floor (qx) - 0.5f) * 2.0f, fy = std::abs (qy - std::floor (qy) - 0.5f) * 2.0f, wall = std::max (smooth (0.72f, 0.98f, fx), smooth (0.72f, 0.98f, fy));
            const float grain_ = hash ((int) std::floor (qx), (int) std::floor (qy), va.own), shown = coarse ? 0.3f : 1.0f;
            colour = colour * (1.0f + shown * (0.22f * (grain_ - 0.5f) + 0.20f * wall));
            const float rib = smooth (0.16f, 0.05f, std::abs (across)); colour = mix (colour, mix (lime, straw, 0.4f), 0.50f * rib * smooth (1.0f, 0.75f, along));
            colour = mix (colour, lime * 1.1f, 0.35f * smooth (0.86f, 1.0f, std::abs (across)));

            const float nl = dot (n, light.toLamp), sun = lit (p + n * 0.012f), open = (1.0f - 0.90f * std::min (1.0f, deep)) * (1.0f - 0.35f * std::min (1.0f, deep));
            V3 total = colour * light.lamp * (std::max (0.0f, nl) * sun * 0.92f);
            // held against the lamp it lights up from behind
            total = total + colour * V3 { 1.35f, 1.30f, 0.50f } * light.lamp * (std::max (0.0f, -nl) * sun * 0.72f * (1.0f - 0.55f * rib) * (1.0f + 0.25f * shown * (grain_ - 0.5f)));
            total = total + colour * mix (light.ground, light.sky, 0.55f + 0.45f * n.y) * (0.80f * open);
            total = total + colour * light.rim * (std::max (0.0f, dot (n, light.toRim)) * 0.20f * open);
            const V3 H = unit (light.toLamp + toEye); const float nh = std::max (0.0f, dot (n, H)), a2 = 0.0121f, d = nh * nh * (a2 - 1.0f) + 1.0f, ne = std::max (0.05f, dot (n, toEye)), fres = 0.035f + 0.965f * std::pow (1.0f - ne, 5.0f);
            total = total + light.lamp * (std::min (2.2f, a2 / (pi * d * d) * 0.022f) * std::max (0.0f, nl) * sun * (0.6f + 0.4f * wall));
            total = total + light.mirrored (n * (2.0f * dot (n, toEye)) - toEye, 0.55f) * (fres * open * 0.50f);
            total = look.light ? mix (total * 0.92f, look.low, 0.10f) : total * 0.90f;
            return fogged (total, p, beyond (ray, lens));
        }

        V3 bead (const Moss::Bead& b, float px, float py, V3 ray) const noexcept
        {
            const auto s = lens.see (b.p); const float r = b.r * lens.scale * s.iw, dx = (px - s.x) / r, dy = -(py - s.y) / r, q = std::min (0.999f, dx * dx + dy * dy), dz = std::sqrt (1.0f - q);
            const V3 n = lens.right * dx + lens.upward * dy - lens.forward * dz, toEye = -ray;
            const float ne = std::max (0.0f, dot (n, toEye)), fres = 0.03f + 0.97f * std::pow (1.0f - ne, 4.5f), sun = lit (b.p + light.toLamp * (b.r * 1.2f));
            // what it shows of the world stands on its head: the light below, the moss above; and the lamp's light is gathered at its far side
            const V3 moss_ = mix (look.ground * 0.55f, hue (0x86a83e), 0.4f);
            V3 c = mix (moss_ * 1.25f, moss_ * 0.35f, smooth (-0.7f, 0.5f, dy));
            const V3 to = light.toLamp; const float lx = dot (to, lens.right), ly = dot (to, lens.upward), far_ = std::sqrt ((dx + 0.62f * lx) * (dx + 0.62f * lx) + (dy + 0.62f * ly) * (dy + 0.62f * ly));
            c = c + light.lamp * V3 { 0.95f, 1.0f, 0.62f } * (sun * 0.75f * smooth (0.62f, 0.05f, far_));
            c = c * (1.0f - 0.55f * smooth (0.80f, 1.0f, std::sqrt (q)));
            const V3 R = n * (2.0f * dot (n, toEye)) - toEye;
            c = c + light.mirrored (R, 0.03f) * (fres * 0.9f);
            const float wx = dx + 0.36f, wy = dy - 0.42f;
            c = c + light.lamp * (1.15f * smooth (0.20f, 0.12f, std::sqrt (wx * wx + wy * wy)) * (0.35f + 0.65f * sun));
            return fogged (c, b.p, beyond (ray, lens));
        }
    };

    //==============================================================================
    /** The two things a hand can carry to it: a drop of water and the sun. Pictures of `size` points square. */
    struct Tools
    {
        static void drop (Picture& out, int size, const Look& look)
        {
            const Light light = Scenery::lightFor (look, Camera (View {}, size, size));
            paint (out, size, [&] (float px, float py, V3& c)
            {
                const float x = px * 1.16f, y = py * 1.16f;
                // a drop as it hangs: round below, drawn to a point above
                const float up = -y / 1.12f - 0.02f; if (std::abs (up) >= 1.0f) return 0.0f;
                auto girth = [] (float v) { return std::sqrt (std::max (0.0f, 1.0f - v * v)) * std::pow (std::max (0.0f, 0.5f - 0.5f * v), 0.62f) * 1.12f; };
                const float r = girth (up), q = x / std::max (1.0e-4f, r); if (std::abs (q) >= 1.0f) return 0.0f;
                const float dz = std::sqrt (1.0f - q * q), slope = (girth (std::max (-0.999f, up - 0.01f)) - girth (std::min (0.999f, up + 0.01f))) * 50.0f;
                const V3 n = unit ({ q, slope, dz }); const float ne = n.z, fres = 0.03f + 0.97f * std::pow (1.0f - ne, 4.0f);
                const V3 deep = look.light ? hue (0x2d8fb0) : hue (0x0f5f80), clear = look.light ? hue (0xb8f0ff) : hue (0x8fe6ff);
                // the world in it stands on its head, the light gathered low on the side away from the lamp
                c = mix (deep * 0.8f, clear, 0.75f * smooth (0.55f, -0.95f, n.y + 0.35f * n.x)) * 0.85f;
                const float fx = x - 0.24f, fy = y - 0.52f, far_ = std::sqrt (fx * fx + fy * fy * 1.7f);
                c = c + V3 { 1.5f, 1.7f, 1.5f } * (0.75f * smooth (0.42f, 0.02f, far_));
                c = c + V3 { 0.6f, 0.9f, 1.0f } * (0.22f * smooth (0.25f, 0.9f, noise ({ x * 3.1f + 4.0f, y * 3.1f, 2.0f })) * smooth (0.0f, 0.7f, y));
                c = c * (1.0f - 0.62f * smooth (0.80f, 0.995f, std::sqrt (1.0f - ne * ne)));
                c = c + light.sky * (fres * 1.1f);
                const float wx = (x + 0.36f + 0.10f * y * y) / 0.155f, wy = (y - 0.12f + 0.25f * x) / 0.25f;
                c = c + V3 { 2.1f, 2.1f, 2.1f } * (0.85f * smooth (1.06f, 0.94f, std::abs (wx)) * smooth (1.06f, 0.94f, std::abs (wy)) * (1.0f - 0.85f * std::max (smooth (0.13f, 0.07f, std::abs (wx)), smooth (0.13f, 0.07f, std::abs (wy)))));
                return 0.97f;
            });
        }
        static void sun (Picture& out, int size)
        {
            paint (out, size, [] (float x, float y, V3& c)
            {
                static constexpr float ball = 0.42f; const float d = std::sqrt (x * x + y * y), a = std::atan2 (y, x);
                static const V3 white = hue (0xfff6cf), gold = hue (0xffc23c), orange = hue (0xff7a14);
                if (d < ball)
                {
                    const float z = std::sqrt (1.0f - d * d / (ball * ball)); const V3 q { x / ball, y / ball, z };
                    const Cell k = cell (q * 5.5f + V3 { 0.5f * noise (q * 6.0f), 0.5f * noise (q * 6.0f + V3 { 3, 3, 3 }), 0 });
                    const float grains = smooth (0.05f, 0.45f, k.second - k.first), slow = fbm (q * 2.1f, 3);
                    c = mix (orange * 0.85f, mix (gold, white, 0.30f * z * z), clamp01 (0.05f + 1.00f * std::pow (z, 0.70f))) * (0.66f + 0.24f * grains * (0.4f + slow) + 0.50f * (slow - 0.5f));
                    return 1.0f;
                }
                // tongues of it, and rays that thin out
                const float t = (d - ball) / (1.0f - ball), tongue = fbm ({ std::cos (a) * 3.4f + 6.0f, std::sin (a) * 3.4f + 6.0f, d * 5.0f }, 3), ray = fbm ({ std::cos (a) * 8.0f + 9.0f, std::sin (a) * 8.0f + 9.0f, 1.0f }, 2);
                const float glow = 0.95f * std::exp (-t * mix (26.0f, 9.0f, smooth (0.40f, 0.75f, tongue))) + 0.62f * std::exp (-t * 4.4f) * mix (0.35f, 1.25f, smooth (0.35f, 0.65f, ray));
                c = mix (orange, gold, 0.25f + 0.55f * std::exp (-t * 5.0f)) * 0.95f;
                return clamp01 (glow) * smooth (1.0f, 0.75f, d);
            });
        }
    private:
        template <typename Fn>
        static void paint (Picture& out, int size, Fn&& fn)
        {
            out.size (size, size);
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                {
                    V3 sum; float cover = 0.0f;
                    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i)
                    {
                        V3 c; const float a = fn (((float) x + ((float) i + 0.5f) / 3.0f) / (float) size * 2.0f - 1.0f, ((float) y + ((float) j + 0.5f) / 3.0f) / (float) size * 2.0f - 1.0f, c);
                        sum = sum + c * a; cover += a;
                    }
                    if (cover > 0.0f) out.argb[(size_t) (y * size + x)] = pack (sum * (1.0f / cover), cover / 9.0f, x, y);
                }
        }
    };
}
