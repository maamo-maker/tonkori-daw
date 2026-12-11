#pragma once

#include <algorithm>
#include <limits>
#include <cmath>
#include <vector>

/*  Tonkori Immersive, phase 2 (Build 53; docs/DESIGN-IMMERSIVE.md): geometry for the BS.2127 object renderer.

    Ported from the EBU ADM Renderer (EAR, ear/common.py, ear/core/geom.py, ear/core/point_source.py, ear/core/util.py
    and ear/core/objectbased/conversion.py; BSD-3-Clause-Clear, Copyright (c) 2018 British Broadcasting Corporation
    and EBU) and from libear (src/common/geom.cpp; Apache-2.0, Copyright 2019 The libear Authors). Same conventions as
    EAR: azimuth in degrees, anticlockwise from the front (positive left); elevation in degrees, up; Cartesian x to the
    right, y to the front, z up.

    Everything here that runs per block (all but hullFacets) works on the stack and never allocates. */

namespace tonkori::immersive::render
{
    constexpr double pi = 3.14159265358979323846;
    inline double radians (double d) { return d * (pi / 180.0); }
    inline double degrees (double r) { return r * (180.0 / pi); }

    struct V3
    {
        double x = 0, y = 0, z = 0;
        V3 operator+ (const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
        V3 operator- (const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
        V3 operator* (double s) const     { return { x * s, y * s, z * s }; }
        V3 operator/ (double s) const     { return { x / s, y / s, z / s }; }
        double operator[] (int i) const   { return i == 0 ? x : (i == 1 ? y : z); }
    };

    inline double dot (const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline V3 cross (const V3& a, const V3& b)   { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    inline double norm (const V3& a)             { return std::sqrt (dot (a, a)); }
    inline V3 clip (const V3& a, double lo, double hi) { return { std::clamp (a.x, lo, hi), std::clamp (a.y, lo, hi), std::clamp (a.z, lo, hi) }; }

    /** EAR's cart: ADM polar to Cartesian. */
    inline V3 cart (double az, double el, double d)
    {
        return { std::sin (radians (-az)) * std::cos (radians (el)) * d, std::cos (radians (-az)) * std::cos (radians (el)) * d, std::sin (radians (el)) * d };
    }
    inline double azimuth (const V3& p)   { return degrees (std::atan2 (-p.x, p.y)); }
    inline double elevation (const V3& p) { return degrees (std::atan2 (p.z, std::hypot (p.x, p.y))); }

    /** EAR's safe_norm_position: the unit vector, or straight ahead for the origin. */
    inline V3 safeNorm (const V3& p)
    {
        const double n = norm (p);
        return n < 1e-10 ? V3 { 0, 1, 0 } : p / n;
    }

    /** EAR's local_coordinate_system: x, y and z rotated so that +y points at cart (az, el, 1); rows of the basis. */
    inline void localCoordinateSystem (double az, double el, V3 out[3])
    {
        out[0] = cart (az - 90.0, 0.0, 1.0);
        out[1] = cart (az, el, 1.0);
        out[2] = cart (az, el + 90.0, 1.0);
    }

    inline double relativeAngle (double x, double y)
    {
        while (y - 360.0 >= x) y -= 360.0;
        while (y < x) y += 360.0;
        return y;
    }

    inline bool insideAngleRange (double x, double start, double end, double tol = 0.0)
    {
        while (end - 360.0 > start) end -= 360.0;
        while (end < start) end += 360.0;
        const double startTol = start - tol;
        while (x - 360.0 >= startTol) x -= 360.0;
        while (x < startTol) x += 360.0;
        return x <= end + tol;
    }

    /** numpy.interp, for increasing (possibly repeated) xp. */
    inline double interp (double x, const double* xp, const double* yp, int n)
    {
        if (x > xp[n - 1]) return yp[n - 1];
        if (x < xp[0]) return yp[0];
        int j = 0;
        for (int i = 0; i < n; ++i) if (xp[i] <= x) j = i;
        if (j == n - 1 || xp[j] == x) return yp[j];
        const double slope = (yp[j + 1] - yp[j]) / (xp[j + 1] - xp[j]);
        double r = slope * (x - xp[j]) + yp[j];
        if (std::isnan (r))
        {
            r = slope * (x - xp[j + 1]) + yp[j + 1];
            if (std::isnan (r) && yp[j] == yp[j + 1]) r = yp[j];
        }
        return r;
    }
    template <int N> double interp (double x, const double (&xp)[N], const double (&yp)[N]) { return interp (x, xp, yp, N); }

    /** EAR's ngon_vertex_order: the order of the corners of a convex, roughly planar polygon. `order` gets n indices. */
    inline void ngonVertexOrder (const V3* v, int n, int* order)
    {
        V3 centre;
        for (int i = 0; i < n; ++i) centre = centre + v[i];
        centre = centre / (double) n;
        const V3 a = v[0] - centre;
        V3 b = v[1] - centre;
        double best = std::abs (dot (b, a));
        for (int i = 2; i < n; ++i)
        {
            const V3 c = v[i] - centre;
            const double d = std::abs (dot (c, a));
            if (d < best) { best = d; b = c; }
        }
        double angle[64];
        for (int i = 0; i < n; ++i)
        {
            const V3 r = v[i] - centre;
            angle[i] = std::atan2 (dot (r, a), dot (r, b));
            order[i] = i;
        }
        std::stable_sort (order, order + n, [&] (int p, int q) { return angle[p] < angle[q]; });
    }

    /** The convex hull of a few points (configure stage: it allocates), with coplanar triangles merged into facets of any
        number of corners, as EAR's _convex_hull_facets does with Qhull: triangles whose plane equations (unit outward
        normal and offset) differ by less than 1e-5 are one facet. `ok` is false when the points span no volume. */
    struct Facet { V3 normal; double offset = 0; std::vector<int> verts; };

    inline std::vector<Facet> hullFacets (const std::vector<V3>& p, bool& ok)
    {
        std::vector<Facet> facets;
        const int n = (int) p.size();
        ok = false;
        if (n < 4) return facets;
        double scale = 0;
        for (auto& q : p) scale = std::max (scale, norm (q));
        const double eps = 1e-9 * std::max (1.0, scale);
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j)
                for (int k = j + 1; k < n; ++k)
                {
                    V3 nrm = cross (p[(size_t) j] - p[(size_t) i], p[(size_t) k] - p[(size_t) i]);
                    const double len = norm (nrm);
                    if (len < 1e-12) continue;
                    nrm = nrm / len;
                    double off = -dot (nrm, p[(size_t) i]);
                    bool above = false, below = false;
                    for (int m = 0; m < n && ! (above && below); ++m)
                    {
                        const double s = dot (nrm, p[(size_t) m]) + off;
                        if (s > eps) above = true; else if (s < -eps) below = true;
                    }
                    if (above && below) continue;
                    if (! below && ! above) continue;           // every point on this plane: no volume here
                    if (above) { nrm = nrm * -1.0; off = -off; }
                    bool merged = false;
                    for (auto& f : facets)
                    {
                        const V3 dn = f.normal - nrm;
                        const double d = std::sqrt (dot (dn, dn) + (f.offset - off) * (f.offset - off));
                        if (d < 1e-5)
                        {
                            for (int v : { i, j, k }) if (std::find (f.verts.begin(), f.verts.end(), v) == f.verts.end()) f.verts.push_back (v);
                            merged = true;
                            break;
                        }
                    }
                    if (! merged) facets.push_back ({ nrm, off, { i, j, k } });
                }
        for (auto& f : facets) std::sort (f.verts.begin(), f.verts.end());
        ok = facets.size() >= 4;
        return facets;
    }

    //==============================================================================
    /** BS.2127 section 10: the mapping between polar and Cartesian positions (EAR's objectbased/conversion.py). */
    namespace conversion
    {
        struct Sector { double az; V3 pos; };
        inline const Sector* mapping()
        {
            static const Sector m[5] { { 0, { 0, 1, 0 } }, { -30, { 1, 1, 0 } }, { -110, { 1, -1, 0 } }, { 110, { -1, -1, 0 } }, { 30, { -1, 1, 0 } } };
            return m;
        }
        constexpr double elTop = 30.0, elTopTilde = 45.0;

        inline double mapAzToLinear (double leftAz, double rightAz, double az)
        {
            const double mid = (leftAz + rightAz) / 2.0, range = rightAz - mid;
            const double gainR = 0.5 + 0.5 * std::tan (radians (az - mid)) / std::tan (radians (range));
            return std::atan2 (gainR, 1.0 - gainR) * (2.0 / pi);
        }

        inline double mapLinearToAz (double leftAz, double rightAz, double x)
        {
            const double mid = (leftAz + rightAz) / 2.0, range = rightAz - mid;
            const double gl = std::cos (x * (pi / 2.0)), gr = std::sin (x * (pi / 2.0));
            const double gainR = gr / (gl + gr);
            return mid + degrees (std::atan (2.0 * (gainR - 0.5) * std::tan (radians (range))));
        }

        inline V3 polarToCart (double az, double el, double d)
        {
            double z, rxy;
            if (std::abs (el) > elTop)
            {
                const double elTilde = elTopTilde + (90.0 - elTopTilde) * (std::abs (el) - elTop) / (90.0 - elTop);
                z = d * (el > 0 ? 1.0 : (el < 0 ? -1.0 : 0.0));
                rxy = d * std::tan (radians (90.0 - elTilde));
            }
            else
            {
                const double elTilde = elTopTilde * el / elTop;
                z = std::tan (radians (elTilde)) * d;
                rxy = d;
            }
            const auto* m = mapping();
            int li = 0, ri = 1;
            for (int i = 0; i < 5; ++i)
            {
                const int j = (i + 1) % 5;
                if (insideAngleRange (az, m[j].az, m[i].az)) { li = i; ri = j; break; }
            }
            const double relAz = relativeAngle (m[ri].az, az), relLeftAz = relativeAngle (m[ri].az, m[li].az);
            const double p = mapAzToLinear (relLeftAz, m[ri].az, relAz);
            const V3 xy = (m[li].pos + (m[ri].pos - m[li].pos) * p) * rxy;
            return { xy.x, xy.y, z };
        }

        inline void cartToPolar (const V3& c, double& az, double& el, double& d)
        {
            const double eps = 1e-10;
            if (std::abs (c.x) < eps && std::abs (c.y) < eps)
            {
                if (std::abs (c.z) < eps) { az = 0; el = 0; d = 0; }
                else { az = 0; el = (c.z > 0 ? 90.0 : -90.0); d = std::abs (c.z); }
                return;
            }
            const auto* m = mapping();
            const double a = azimuth ({ c.x, c.y, 0 });
            int li = 0, ri = 1;
            for (int i = 0; i < 5; ++i)
            {
                const int j = (i + 1) % 5;
                if (insideAngleRange (a, azimuth (m[j].pos), azimuth (m[i].pos))) { li = i; ri = j; break; }
            }
            // [x y] = g . [[l.x l.y], [r.x r.y]]
            const V3 l = m[li].pos, r = m[ri].pos;
            const double det = l.x * r.y - l.y * r.x;
            const double g0 = (c.x * r.y - c.y * r.x) / det, g1 = (l.x * c.y - l.y * c.x) / det;
            const double rxy = g0 + g1;
            const double relLeftAz = relativeAngle (m[ri].az, m[li].az);
            az = relativeAngle (-180.0, mapLinearToAz (relLeftAz, m[ri].az, g1 / rxy));
            const double elTilde = degrees (std::atan (c.z / rxy));
            if (std::abs (elTilde) > elTopTilde)
            {
                const double absEl = elTop + (90.0 - elTop) * (std::abs (elTilde) - elTopTilde) / (90.0 - elTopTilde);
                el = elTilde > 0 ? absEl : -absEl;
                d = std::abs (c.z);
            }
            else
            {
                el = elTop * elTilde / elTopTilde;
                d = rxy;
            }
        }

        // EAR's _whd2xyz and _xyz2whd
        inline void whdToXyz (double width, double height, double depth, double& xs, double& ys, double& zs)
        {
            xs = width < 180.0 ? std::sin (radians (width / 2.0)) : 1.0;
            const double yWidth = (1.0 - std::cos (radians (width / 2.0))) / 2.0;
            zs = height < 180.0 ? std::sin (radians (height / 2.0)) : 1.0;
            const double yHeight = (1.0 - std::cos (radians (height / 2.0))) / 2.0;
            ys = std::max ({ yWidth, yHeight, depth });
        }

        inline void xyzToWhd (double sx, double sy, double sz, double& width, double& height, double& depth)
        {
            const double wsx = 2.0 * degrees (std::asin (sx)), wsy = 2.0 * degrees (std::acos (1.0 - 2.0 * sy));
            width = wsx + sx * std::max (wsy - wsx, 0.0);
            const double hsz = 2.0 * degrees (std::asin (sz)), hsy = 2.0 * degrees (std::acos (1.0 - 2.0 * sy));
            height = hsz + sz * std::max (hsy - hsz, 0.0);
            double ex, ey, ez;
            whdToXyz (width, height, 0.0, ex, ey, ez);
            depth = std::max (0.0, sy - ey);
        }

        /** EAR's extent_cart_to_polar: position and sizes (x: width, y: depth, z: height) to polar. */
        inline void extentCartToPolar (const V3& c, double xs, double ys, double zs, double& az, double& el, double& dist, double& width, double& height, double& depth)
        {
            cartToPolar (c, az, el, dist);
            V3 b[3];
            localCoordinateSystem (az, el, b);
            const double s[3] { xs, ys, zs };
            double m[3];
            for (int j = 0; j < 3; ++j)
            {
                const double a0 = b[j].x * s[0], a1 = b[j].y * s[1], a2 = b[j].z * s[2];
                m[j] = std::sqrt (a0 * a0 + a1 * a1 + a2 * a2);
            }
            xyzToWhd (m[0], m[1], m[2], width, height, depth);
        }

        /** EAR's extent_polar_to_cart: position and extent to Cartesian, with sizes x (width), y (depth), z (height). */
        inline void extentPolarToCart (double az, double el, double dist, double width, double height, double depth, V3& c, double& xs, double& ys, double& zs)
        {
            c = polarToCart (az, el, dist);
            double fx, fy, fz;
            whdToXyz (width, height, depth, fx, fy, fz);
            V3 b[3];
            localCoordinateSystem (az, el, b);
            const double f[3] { fx, fy, fz };
            double out[3] {};
            for (int j = 0; j < 3; ++j)
            {
                double sum = 0;
                for (int i = 0; i < 3; ++i) { const double v = b[i][j] * f[i]; sum += v * v; }
                out[j] = std::sqrt (sum);
            }
            xs = out[0]; ys = out[1]; zs = out[2];
        }
    }
}
