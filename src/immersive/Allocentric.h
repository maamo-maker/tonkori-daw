#pragma once

#include "RenderGeometry.h"
#include <juce_core/juce_core.h>
#include <cstring>

/*  Tonkori Immersive, phase 2 (Build 53): BS.2127's Cartesian (allocentric) object path, sections 7.3.5 to 7.3.7.

    Ported from EAR's ear/core/allocentric.py, point_source.py's AllocentricPanner and objectbased/allo_extent.py
    (BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting Corporation and EBU). libear leaves this path out.

    Speakers sit on the cube at BS.2127's allocentric positions (EAR's allo_positions.yaml, which agrees by label across
    every layout it lists); M+SC and M-SC map from their azimuth as BS.2127 says. Layouts outside BS.2051 never take
    this path (ObjectRenderer converts their Cartesian objects to polar); position() still gives any other label its
    direction projected onto the cube, so that nothing is undefined.

    Point panning walks the speakers' planes, rows and columns with sine/cosine crossfades; extent weights a 40-point grid
    on each axis. Both work on whichever speakers zone exclusion leaves, in scratch sized once (no allocation).

    The soak (Build 53, group 79): a speaker's gains along an axis are often the same as another's (the speakers of one
    row share their front-to-back gains, those of one layer their height gains), and zero outside a stretch of the
    grid. The grid is read once per set of speakers in play: a speaker whose row of grid gains equals an earlier one's
    takes that one's sum, and each sum runs over its non-zero stretch only. The gains are the same, bit for bit. */

namespace tonkori::immersive::render::allocentric
{
    inline bool knownPosition (const juce::String& label, V3& p)
    {
        struct E { const char* label; double x, y, z; };
        static const E table[] {
            { "B+000", 0, 1, -1 }, { "B+045", -1, 1, -1 }, { "B-045", 1, 1, -1 }, { "LFE1", -1, 1, -1 }, { "LFE2", 1, 1, -1 },
            { "M+000", 0, 1, 0 }, { "M+030", -1, 1, 0 }, { "M+060", -1, 0.414214, 0 }, { "M+090", -1, 0, 0 }, { "M+110", -1, -1, 0 },
            { "M+135", -1, -1, 0 }, { "M+180", 0, -1, 0 }, { "M-030", 1, 1, 0 }, { "M-060", 1, 0.414214, 0 }, { "M-090", 1, 0, 0 },
            { "M-110", 1, -1, 0 }, { "M-135", 1, -1, 0 }, { "T+000", 0, 0, 1 }, { "U+000", 0, 1, 1 }, { "U+030", -1, 1, 1 },
            { "U+045", -1, 1, 1 }, { "U+090", -1, 0, 1 }, { "U+110", -1, -1, 1 }, { "U+135", -1, -1, 1 }, { "U+180", 0, -1, 1 },
            { "U-030", 1, 1, 1 }, { "U-045", 1, 1, 1 }, { "U-090", 1, 0, 1 }, { "U-110", 1, -1, 1 }, { "U-135", 1, -1, 1 }, { "UH+180", 0, -1, 1 } };
        for (auto& e : table) if (label == e.label) { p = { e.x, e.y, e.z }; return true; }
        return false;
    }

    /** A speaker's allocentric position. */
    inline V3 position (const juce::String& label, double az, double el)
    {
        V3 p;
        if (knownPosition (label, p)) return p;
        if (label == "M+SC" || label == "M-SC")
        {
            // EAR's _screen_spk_position_to_cart: on the front edge or the side
            V3 l = conversion::polarToCart (std::abs (az), 0.0, 1.0);
            if (std::abs (l.y - 1.0) < 1e-10) l.y = 1.0;
            if (std::abs (l.x + 1.0) < 1e-10) l.x = -1.0;
            return { l.x * (az > 0 ? 1.0 : (az < 0 ? -1.0 : 0.0)), l.y, l.z };
        }
        // Tonkori's own: the direction projected onto the cube
        const V3 d = cart (az, el, 1.0);
        const double m = std::max ({ std::abs (d.x), std::abs (d.y), std::abs (d.z) });
        auto snap = [] (double v) { return std::abs (v) < 1e-12 ? 0.0 : (std::abs (std::abs (v) - 1.0) < 1e-12 ? (v > 0 ? 1.0 : -1.0) : v); };
        return { snap (d.x / m), snap (d.y / m), snap (d.z / m) };
    }

    /** EAR's allocentric.get_excluded: a side speaker excluded takes its whole row with it; nothing excluded if all would be. */
    inline void extendExcluded (const V3* pos, int n, bool* excluded)
    {
        bool extra[256] {};
        for (int i = 0; i < n; ++i)
            if (excluded[i] && std::abs (pos[i].x) == 1.0 && std::abs (pos[i].y) != 1.0)
                for (int k = 0; k < n; ++k) if (pos[k].y == pos[i].y && pos[k].z == pos[i].z) extra[k] = true;
        bool all = true;
        for (int i = 0; i < n; ++i) { excluded[i] = excluded[i] || extra[i]; all = all && excluded[i]; }
        if (all) for (int i = 0; i < n; ++i) excluded[i] = false;
    }

    //==============================================================================
    /** Per-object working storage for the Cartesian path, sized once for the layout. */
    struct Scratch
    {
        static constexpr int grid = 40;
        int n = 0;
        // the speakers in play (after exclusion): their indices and positions
        std::vector<int> active;
        std::vector<V3> pos;
        int count = 0;
        // the speaker tree: indices into `active` sorted by z, y, x; planes and rows as ranges
        std::vector<int> sorted, planeStart, rowStart, rowPlane;
        int planes = 0, rows = 0;
        // extent: the per-speaker axis gains on the grid, for the speakers in play (cached while they stay the same)
        std::vector<double> gx, gy, gz, fx, fy, fz, gIn, gBound, gSize, gPoint;
        // per axis (x, y, z) and speaker: the earlier speaker with the same grid gains (itself when none), and the
        // stretch [lo, hi) of the grid where its gains are not zero
        std::vector<int> same[3], lo[3], hi[3];
        std::vector<char> cachedMask;
        bool cacheValid = false;
        int nz = 0;
        double zs[grid] {}, xs[grid] {}, ys[grid] {};

        void prepare (int channels)
        {
            n = channels;
            const size_t c = (size_t) std::max (1, channels);
            active.assign (c, 0); pos.assign (c, {}); sorted.assign (c, 0); planeStart.assign (c + 1, 0); rowStart.assign (c + 1, 0); rowPlane.assign (c + 1, 0);
            for (auto* v : { &gx, &gy, &gz }) v->assign (c * grid, 0.0);
            for (auto* v : { &fx, &fy, &fz, &gIn, &gBound, &gSize, &gPoint }) v->assign (c, 0.0);
            for (int a = 0; a < 3; ++a) { same[a].assign (c, 0); lo[a].assign (c, 0); hi[a].assign (c, 0); }
            cachedMask.assign (c, 0);
            cacheValid = false;
        }
    };

    /** Sets `s.active`/`s.pos` from the layout's allocentric positions and the exclusion mask; builds the tree. */
    inline void setActive (Scratch& s, const V3* all, int n, const bool* excluded)
    {
        s.count = 0;
        for (int i = 0; i < n; ++i) if (! excluded[i]) { s.active[(size_t) s.count] = i; s.pos[(size_t) s.count] = all[i]; ++s.count; }
        for (int i = 0; i < s.count; ++i) s.sorted[(size_t) i] = i;
        const auto& p = s.pos;
        std::sort (s.sorted.begin(), s.sorted.begin() + s.count, [&p] (int a, int b)
        {
            const V3 &u = p[(size_t) a], &v = p[(size_t) b];
            if (u.z != v.z) return u.z < v.z;
            if (u.y != v.y) return u.y < v.y;
            return u.x < v.x;
        });
        s.planes = 0; s.rows = 0;
        for (int i = 0; i < s.count; ++i)
        {
            const V3& c = p[(size_t) s.sorted[(size_t) i]];
            const bool newPlane = i == 0 || c.z != p[(size_t) s.sorted[(size_t) i - 1]].z;
            if (newPlane) s.planeStart[(size_t) s.planes++] = s.rows;
            if (newPlane || c.y != p[(size_t) s.sorted[(size_t) i - 1]].y) { s.rowStart[(size_t) s.rows] = i; s.rowPlane[(size_t) s.rows] = s.planes - 1; ++s.rows; }
        }
        s.planeStart[(size_t) s.planes] = s.rows;
        s.rowStart[(size_t) s.rows] = s.count;
    }

    /** EAR's AllocentricPanner._single_balance_pan */
    inline void balance (double lo, double hi, double v, double& a, double& b)
    {
        if (lo == hi) { a = 1; b = 1; return; }
        if (v <= lo) { a = 0; b = 1; return; }
        if (v >= hi) { a = 1; b = 0; return; }
        const double t = (v - lo) / (hi - lo) * pi / 2.0;
        a = std::cos (t); b = std::sin (t);
    }

    /** Two neighbours in a sorted list of values (EAR's _find_planes, _find_rows and _find_columns). */
    template <typename Get>
    inline void bracket (int count, double v, Get get, int& a, int& b)
    {
        if (v <= get (0)) { a = b = 0; return; }
        for (int i = 0; i < count; ++i)
        {
            const double g = get (i);
            if (g == v) { a = b = i; return; }
            if (g > v) { a = i - 1; b = i; return; }
        }
        a = b = count - 1;
    }

    /** EAR's AllocentricPanner.handle over the speakers in play: gains into out (indexed like `active`). */
    inline void pointGains (const Scratch& s, const V3& p, double* out)
    {
        for (int i = 0; i < s.count; ++i) out[i] = 0;
        if (s.count == 0) return;
        const auto& P = s.pos;
        auto at = [&] (int sortedIndex) -> const V3& { return P[(size_t) s.sorted[(size_t) sortedIndex]]; };
        auto planeZ = [&] (int k) { return at (s.rowStart[(size_t) s.planeStart[(size_t) k]]).z; };
        int z0, z1;
        bracket (s.planes, p.z, planeZ, z0, z1);
        double zg[2];
        balance (planeZ (z0), planeZ (z1), p.z, zg[0], zg[1]);
        const int zz[2] { z0, z1 };
        for (int a = 0; a < 2; ++a)
        {
            const int plane = zz[a];
            const int r0 = s.planeStart[(size_t) plane], nr = s.planeStart[(size_t) plane + 1] - r0;
            auto rowY = [&] (int k) { return at (s.rowStart[(size_t) (r0 + k)]).y; };
            int y0, y1;
            bracket (nr, p.y, rowY, y0, y1);
            double yg[2];
            balance (rowY (y0), rowY (y1), p.y, yg[0], yg[1]);
            const int yy[2] { y0, y1 };
            for (int b = 0; b < 2; ++b)
            {
                const int row = r0 + yy[b];
                const int c0 = s.rowStart[(size_t) row], nc = s.rowStart[(size_t) row + 1] - c0;
                auto colX = [&] (int k) { return at (c0 + k).x; };
                int x0, x1;
                bracket (nc, p.x, colX, x0, x1);
                double xg[2];
                balance (colX (x0), colX (x1), p.x, xg[0], xg[1]);
                const int xx[2] { x0, x1 };
                for (int c = 0; c < 2; ++c) out[s.sorted[(size_t) (c0 + xx[c])]] = zg[a] * yg[b] * xg[c];
            }
        }
    }

    //==============================================================================
    // allo_extent.py
    constexpr double neg130dbExp = 6.5;
    inline double neg130db() { static const double v = std::pow (10.0, -neg130dbExp); return v; }

    inline double scaleSize (double v)
    {
        static const double xp[] { 0.0, 0.2, 0.5, 0.75, 1.0 }, yp[] { 0.0, 0.3, 1.0, 1.8, 2.8 };
        return interp (std::min (v, 1.0), xp, yp, 5);
    }

    /** One axis of _calc_g_point_separated for one speaker: the speaker's gain at value v along `axis`, among the speakers
        sharing its plane (axis y) or its plane and row (axis x). */
    inline double axisGain (const Scratch& s, int speaker, int axis, double v)
    {
        const V3& me = s.pos[(size_t) speaker];
        bool haveLo = false, haveHi = false;
        double lo = 0, hi = 0;
        for (int k = 0; k < s.count; ++k)
        {
            const V3& o = s.pos[(size_t) k];
            if (axis <= 1 && o.z != me.z) continue;
            if (axis == 0 && o.y != me.y) continue;
            const double c = o[axis];
            if (c <= v) { lo = haveLo ? std::max (lo, c) : c; haveLo = true; }
            if (c >= v) { hi = haveHi ? std::min (hi, c) : c; haveHi = true; }
        }
        const double mine = me[axis];
        if (! haveLo) return mine != hi ? 0.0 : 1.0;
        if (! haveHi) return mine != lo ? 0.0 : 1.0;
        if (lo <= mine && mine <= hi)
        {
            if (lo == hi) return 1.0;
            if (lo == mine) return std::cos ((v - lo) / (hi - lo) * pi / 2.0);
            return std::sin ((v - lo) / (hi - lo) * pi / 2.0);
        }
        return 0.0;
    }

    inline int dims (const Scratch& s)
    {
        int d = 0;
        for (int a = 0; a < 3; ++a)
        {
            bool differs = false;
            for (int i = 1; i < s.count; ++i) if (s.pos[(size_t) i][a] != s.pos[0][a]) differs = true;
            d += differs ? 1 : 0;
        }
        return d;
    }

    inline int distinctZ (const Scratch& s)
    {
        double seen[3];
        int k = 0;
        for (int i = 0; i < s.count && k < 3; ++i)
        {
            bool found = false;
            for (int j = 0; j < k; ++j) if (seen[j] == s.pos[(size_t) i].z) found = true;
            if (! found) seen[k++] = s.pos[(size_t) i].z;
        }
        return k;
    }

    inline void linspace (double a, double b, int n, double* out)
    {
        // numpy.linspace: start + step * i, the last exactly `b`
        const double step = (b - a) / (n - 1);
        for (int i = 0; i < n; ++i) out[i] = a + step * i;
        out[n - 1] = b;
    }

    /** Fills the per-speaker grid gains for the speakers in play (once per exclusion set). */
    inline void prepareGrid (Scratch& s)
    {
        const int N = Scratch::grid;
        const bool cube = distinctZ (s) >= 3;
        s.nz = cube ? N : N / 2;
        linspace (-1.0, 1.0, N, s.xs);
        linspace (-1.0, 1.0, N, s.ys);
        if (cube) linspace (-1.0, 1.0, s.nz, s.zs); else linspace (0.0, 1.0, s.nz, s.zs);
        for (int c = 0; c < s.count; ++c)
        {
            for (int i = 0; i < N; ++i) s.gx[(size_t) (c * N + i)] = axisGain (s, c, 0, s.xs[i]);
            for (int i = 0; i < N; ++i) s.gy[(size_t) (c * N + i)] = axisGain (s, c, 1, s.ys[i]);
            for (int i = 0; i < s.nz; ++i) s.gz[(size_t) (c * N + i)] = axisGain (s, c, 2, s.zs[i]);
        }
        const std::vector<double>* rows[3] { &s.gx, &s.gy, &s.gz };
        for (int a = 0; a < 3; ++a)
        {
            const int len = a == 2 ? s.nz : N;
            const double* g = rows[a]->data();
            for (int c = 0; c < s.count; ++c)
            {
                const double* row = g + c * N;
                int k = 0;
                while (k < c && std::memcmp (g + k * N, row, sizeof (double) * (size_t) len) != 0) ++k;
                s.same[a][(size_t) c] = k;
                int first = 0, last = len;
                while (first < len && row[first] == 0.0) ++first;
                while (last > first && row[last - 1] == 0.0) --last;
                s.lo[a][(size_t) c] = first;
                s.hi[a][(size_t) c] = last;
            }
        }
    }

    inline double h (double sz, double dBound)
    {
        if (dBound >= 2.0 * sz && dBound >= 0.4)
        {
            const double n = std::max (2.0 * sz, 0.4);
            return std::pow (n * n * n / (0.16 * 2.0 * sz), 1.0 / 3.0);
        }
        const double a = dBound / 0.4;
        return std::pow (dBound / 2.0 * (a * a), 1.0 / 3.0);
    }

    /** EAR's allo_extent.get_gains over the speakers in play (gains into out, indexed like `active`). */
    inline void extentGains (Scratch& s, V3 p, double sizeX, double sizeY, double sizeZ, double* out, bool share = true)
    {
        const int N = Scratch::grid, n = s.count;
        if (n == 0) return;
        const bool cube = distinctZ (s) >= 3;
        double xo = p.x, yo = p.y, zo = p.z;
        if (! cube) zo = std::max (0.0, zo);
        const double sx = std::max (scaleSize (sizeX), 2.0 / (N - 1)), sy = std::max (scaleSize (sizeY), 2.0 / (N - 1)), sz = std::max (scaleSize (sizeZ), 2.0 / (s.nz - 1));

        // s_eff and p
        double sEff;
        bool line = true, plane = true;
        for (int i = 0; i < n; ++i)
        {
            if (s.pos[(size_t) i].y != s.pos[0].y || s.pos[(size_t) i].z != s.pos[0].z) line = false;
            if (s.pos[(size_t) i].z != s.pos[0].z) plane = false;
        }
        if (line) sEff = sx;
        else if (plane) { const double a = std::min (sx, sy), b = std::max (sx, sy); sEff = 0.75 * b + 0.25 * a; }
        else
        {
            double v[3] { sx, sy, sz };
            std::sort (v, v + 3);
            sEff = (6.0 / 9.0) * v[2] + (2.0 / 9.0) * v[1] + (1.0 / 9.0) * v[0];
        }
        const double pw = sEff <= 0.5 ? 6.0 : 6.0 - 4.0 * ((sEff - 0.5) / (2.8 - 0.5));

        // mu
        const int dim = dims (s);
        double dBound;
        if (dim == 1) dBound = std::min (xo + 1, 1 - xo);
        else if (dim == 2) dBound = std::min ({ xo + 1, 1 - xo, yo + 1, 1 - yo });
        else dBound = std::min ({ xo + 1, 1 - xo, yo + 1, 1 - yo, zo + 1, 1 - zo });
        double mu;
        if (dim == 1) { const double hh = h (sx, dBound); mu = hh * hh * hh; }
        else if (dim == 2) mu = std::pow (h (sx, dBound) * h (sy, dBound), 1.5);
        else mu = h (sx, dBound) * h (sy, dBound) * h (sz, dBound);

        // x to the power pw: with pw 6 (every effective size up to 0.5) three multiplications, not pow (lane-soak-ci);
        // the same values but for rounding
        const bool six = pw == 6.0;
        auto toPw = [six, pw] (double x) { if (six) { const double x2 = x * x; return x2 * x2 * x2; } return std::pow (x, pw); };

        // weights along each axis: 10^-min (u^4, 6.5), u^4 as two multiplications and 10^-v as exp
        const double ln10 = std::log (10.0);
        auto weight = [ln10] (double u) { const double u2 = u * u; return std::exp (-std::min (u2 * u2, neg130dbExp) * ln10); };
        double wx[N], wy[N], wz[N];
        for (int i = 0; i < N; ++i)
        {
            wx[i] = weight (1.5 * (s.xs[i] - xo) / (2.0 * sx));
            wy[i] = weight (1.5 * (s.ys[i] - yo) / (2.0 * sy));
        }
        for (int i = 0; i < s.nz; ++i)
            wz[i] = weight (1.5 * (s.zs[i] - zo) / sz) * std::cos (s.zs[i] * pi * (3.0 / 7.0));

        // a sum over the grid; with `share`, a speaker with an earlier one's grid gains takes its sum, and the sum skips
        // the terms where the gain is zero (pow (0, pw) is 0, and adding 0 leaves a sum as it was)
        auto f = [&] (int axis, std::vector<double>& fs, const std::vector<double>& g, const double* w, int count, int c)
        {
            if (share && s.same[axis][(size_t) c] < c) return fs[(size_t) s.same[axis][(size_t) c]];
            const int from = share ? s.lo[axis][(size_t) c] : 0, to = share ? s.hi[axis][(size_t) c] : count;
            double sum = 0;
            for (int i = from; i < to; ++i) sum += toPw (g[(size_t) (c * N + i)] * w[i]);
            return sum < neg130db() ? 0.0 : sum;
        };
        double inNorm = 0;
        for (int c = 0; c < n; ++c)
        {
            s.fx[(size_t) c] = f (0, s.fx, s.gx, wx, N, c);
            s.fy[(size_t) c] = f (1, s.fy, s.gy, wy, N, c);
            s.fz[(size_t) c] = f (2, s.fz, s.gz, wz, s.nz, c);
            s.gIn[(size_t) c] = s.fx[(size_t) c] * s.fy[(size_t) c] * s.fz[(size_t) c];
            inNorm += s.gIn[(size_t) c] * s.gIn[(size_t) c];
        }
        inNorm = std::sqrt (inNorm);
        double sizeNorm = 0;
        for (int c = 0; c < n; ++c)
        {
            const size_t k = (size_t) c;
            const double gin = inNorm > 1e-16 ? s.gIn[k] / inNorm : 0.0;
            const double bFloor = toPw (s.gz[(size_t) (c * N)] * wz[0]), bCeil = toPw (s.gz[(size_t) (c * N + s.nz - 1)] * wz[s.nz - 1]);
            const double bLeft = toPw (s.gx[(size_t) (c * N)] * wx[0]), bRight = toPw (s.gx[(size_t) (c * N + N - 1)] * wx[N - 1]);
            const double bFront = toPw (s.gy[(size_t) (c * N)] * wy[0]), bBack = toPw (s.gy[(size_t) (c * N + N - 1)] * wy[N - 1]);
            const double gBound = bLeft * s.fy[k] * s.fz[k] + bRight * s.fy[k] * s.fz[k] + s.fx[k] * bFront * s.fz[k] + s.fx[k] * bBack * s.fz[k]
                                  + s.fx[k] * s.fy[k] * bCeil + s.fx[k] * s.fy[k] * bFloor;
            s.gSize[k] = std::pow (gBound + mu * gin, 1.0 / pw);
            sizeNorm += s.gSize[k] * s.gSize[k];
        }
        sizeNorm = std::sqrt (sizeNorm);

        double alpha = 0, beta = 1;
        const double sFade = 0.2;
        if (sEff < sFade) { alpha = std::cos ((sEff * pi) / (sFade * 2.0)); beta = std::sin ((sEff * pi) / (sFade * 2.0)); }

        double totalNorm = 0;
        for (int c = 0; c < n; ++c)
        {
            const double gp = axisGain (s, c, 0, xo) * axisGain (s, c, 1, yo) * axisGain (s, c, 2, zo);
            const double gs = sizeNorm > 1e-16 ? s.gSize[(size_t) c] / sizeNorm : 0.0;
            out[c] = alpha * gp + beta * gs;
            totalNorm += out[c] * out[c];
        }
        totalNorm = std::sqrt (totalNorm);
        for (int c = 0; c < n; ++c) out[c] = totalNorm > 1e-16 ? out[c] / totalNorm : 0.0;
    }
}
