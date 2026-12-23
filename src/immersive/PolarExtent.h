#pragma once

#include "PointSourcePanner.h"

/*  Tonkori Immersive, phase 2 (Build 53): BS.2127's polar extent panner (section 7.3.8 and 7.3.9).

    Ported from EAR's ear/core/objectbased/extent.py and gain_calc.py's PolarExtentHandler (BSD-3-Clause-Clear,
    Copyright (c) 2018 British Broadcasting Corporation and EBU) and libear's src/object_based/polar_extent.cpp
    (Apache-2.0, Copyright 2019 The libear Authors).

    Configure (off the audio thread) pans a fixed spread of virtual sources over the sphere, 37 rows 5 degrees apart.
    Per block, the extent's weighting function (a rounded rectangle in azimuth and elevation around the source, faded
    over 10 degrees) weights those virtual sources' gains; the result is mixed with the point-source gains below 10
    degrees of extent. Distance widens the extent towards the listener; depth averages two distances. No allocation.

    The soak (Build 53, group 79): a virtual source further from the source's direction than the extent's reach and its
    fade has no weight, so one dot product sets it aside before the trigonometry. The gains are the same, bit for bit
    (the sum skips only terms that were zero), at a fraction of the cost for the sizes objects usually have. */

namespace tonkori::immersive::render
{
    class PolarExtent
    {
    public:
        static constexpr double fadeWidth = 10.0;   // degrees

        void configure (const PointSourcePanner& p)
        {
            panner = &p;
            n = p.numChannels();
            positions.clear();
            rowStart.clear(); rowElevation.clear();
            const int rows = 37;
            for (int r = 0; r < rows; ++r)
            {
                const double el = -90.0 + 180.0 * r / (rows - 1);
                const double radius = std::cos (radians (el));
                int points = (int) std::nearbyint (radius * 2.0 * (rows - 1));
                if (points == 0) points = 1;
                rowStart.push_back (positions.size());
                rowElevation.push_back (el);
                for (int k = 0; k < points; ++k) positions.push_back (cart (360.0 / points * k, el, 1.0));
            }
            rowStart.push_back (positions.size());
            results.assign (positions.size() * (size_t) n, 0.0);
            std::vector<double> scratch ((size_t) p.scratchSize() + 8);
            for (size_t i = 0; i < positions.size(); ++i)
                if (! p.handle (positions[i], results.data() + i * (size_t) n, scratch.data()))
                    std::fill (results.begin() + (long) (i * (size_t) n), results.begin() + (long) ((i + 1) * (size_t) n), 0.0);
        }

        /** Doubles of scratch that handle needs. */
        int scratchSize() const { return 3 * n + panner->scratchSize() + 8; }

        /** EAR's PolarExtentHandler.extent_mod: the extent seen from `distance`. */
        static double extentMod (double extent, double distance)
        {
            const double minSize = 0.2;
            const double size = interp (extent, { 0.0, 360.0 }, { minSize, 1.0 });
            const double extent1 = 4.0 * degrees (std::atan2 (size, 1.0));
            return interp (4.0 * degrees (std::atan2 (size, distance)), { 0.0, extent1, 360.0 }, { 0.0, extent, 360.0 });
        }

        /** Gains for a source at `position` with width, height (degrees) and depth into `out` (n). With `cull` false,
            every virtual source is weighed (phase 2's evaluation: the self-test's reference). */
        void handle (const V3& position, double width, double height, double depth, double* out, double* scratch, bool cull = true) const
        {
            const double distance = norm (position);
            double* pv = scratch;
            double* acc = scratch + n;
            double* rest = scratch + 2 * n;
            if (depth != 0)
            {
                const double ds[2] { std::max (0.0, distance + depth / 2.0), std::max (0.0, distance - depth / 2.0) };
                for (int i = 0; i < n; ++i) acc[i] = 0;
                for (double d : ds)
                {
                    calcPvSpread (position, extentMod (width, d), extentMod (height, d), pv, rest, cull);
                    for (int i = 0; i < n; ++i) acc[i] += pv[i] * pv[i];
                }
                for (int i = 0; i < n; ++i) out[i] = std::sqrt (acc[i] / 2.0);
            }
            else
            {
                calcPvSpread (position, extentMod (width, distance), extentMod (height, distance), out, rest, cull);
            }
        }

        /** EAR's calc_pv_spread. */
        void calcPvSpread (const V3& position, double width, double height, double* out, double* scratch, bool cull = true) const
        {
            const double spread = interp (std::max (width, height), { 0.0, fadeWidth }, { 0.0, 1.0 });
            const double point = 1.0 - spread;
            double* tmp = scratch;
            double* panScratch = scratch + n;
            for (int i = 0; i < n; ++i) out[i] = 0;
            if (point > 1e-10)
            {
                if (! panner->handle (position, tmp, panScratch)) for (int i = 0; i < n; ++i) tmp[i] = std::numeric_limits<double>::quiet_NaN();
                for (int i = 0; i < n; ++i) out[i] += point * tmp[i] * tmp[i];
            }
            if (spread > 1e-10)
            {
                spreadGains (position, std::max (width, fadeWidth / 2.0), std::max (height, fadeWidth / 2.0), tmp, cull);
                for (int i = 0; i < n; ++i) out[i] += spread * tmp[i] * tmp[i];
            }
            for (int i = 0; i < n; ++i) out[i] = std::sqrt (out[i]);
        }

    private:
        /** The virtual sources weighted by the extent's shape (EAR's get_weight_func and panning_values_for_weight). */
        void spreadGains (const V3& position, double widthDeg, double heightDeg, double* out, bool cull) const
        {
            double width = radians (widthDeg) / 2.0, height = radians (heightDeg) / 2.0;

            // basis vectors that rotate (0, 1, 0) onto the source
            const V3 sp = safeNorm (position);
            double az = azimuth (sp);
            const double el = elevation (sp);
            if (std::abs (el) > 90.0 - 1e-5) az = 0;
            V3 basis[3];
            localCoordinateSystem (az, el, basis);

            const double circleRadius = std::min (width, height);
            V3 flipped[3] { basis[0], basis[1], basis[2] };
            if (height > width)
            {
                std::swap (width, height);
                flipped[0] = basis[2]; flipped[2] = basis[0];
            }
            // widen so that a wide source meets itself at the back
            const double widthFull = pi + height;
            const double widthMod = interp (width, { 0.0, pi / 2.0, pi }, { 0.0, pi / 2.0, widthFull });
            width = interp (height, { 0.0, pi / 4.0, pi / 2.0, pi }, { widthMod, widthMod, width, width });

            const double circlePos = width - circleRadius;
            V3 circles[2];
            for (int k = 0; k < 2; ++k)
            {
                const double a = k == 0 ? -circlePos : circlePos;
                circles[k] = flipped[0] * std::sin (a) + flipped[1] * std::cos (a);
            }

            const double fade = radians (fadeWidth);

            // the reach: a virtual source with weight is within width + fade of the source's direction (flipped[1]).
            // In the band, |azimuth| <= circlePos and |elevation| < circleRadius + fade; at the ends, within
            // circleRadius + fade of a circle's centre, itself circlePos from the source: either way under
            // circlePos + circleRadius + fade = width + fade. A margin of 1e-9 radians keeps every source whose
            // weight could round to non-zero; near the back of the sphere (reach within 0.01 of pi) nothing is set aside.
            const double reach = width + fade + 1.0e-9;
            const double cosReach = cull && reach < pi - 0.01 ? std::cos (reach) : -2.0;

            for (int i = 0; i < n; ++i) out[i] = 0;

            // a virtual source's weight from dot products (lane-soak-ci): in the band (|azimuth| <= circlePos) the distance
            // is asin |c2| - circleRadius, at the ends acos of the nearer circle's dot - circleRadius. Weight 1 and weight 0
            // are told by comparing with the sines and cosines of circleRadius and circleRadius + fade, worked out once;
            // asin and acos run only in the fade between them, and atan2 not at all (|atan2 (c0, c1)| <= circlePos is
            // c1 >= cos (circlePos) * hypot (c0, c1)). The same weights as before but for rounding at those edges.
            const double halfPi = pi / 2.0;
            const bool allBand = circlePos >= pi;
            const double cosBand = allBand ? -2.0 : std::cos (circlePos);
            const double sinIn = circleRadius >= halfPi ? 2.0 : std::sin (circleRadius);                       // |c2| <= this: weight 1
            const double sinOut = circleRadius + fade >= halfPi ? 2.0 : std::sin (circleRadius + fade);         // |c2| >= this: weight 0
            const double cosIn = std::cos (circleRadius);                                                       // nearer dot >= this: 1
            const double cosOut = circleRadius + fade >= pi ? -2.0 : std::cos (circleRadius + fade);            // nearer dot <= this: 0

            // a whole row of virtual sources (one elevation) is out of reach when its elevation differs from the source's by
            // more than the reach: the angle between two directions is at least the difference of their elevations
            const bool rowsOut = cull && cosReach > -2.0;
            const double sourceEl = elevation (sp), reachDeg = degrees (reach) + 1.0e-6;
            for (size_t row = 0; row + 1 < rowStart.size(); ++row)
            {
                if (rowsOut && std::abs (rowElevation[row] - sourceEl) > reachDeg) continue;
                for (size_t v = rowStart[row]; v < rowStart[row + 1]; ++v)
            {
                const V3& p = positions[v];
                const double c1 = std::clamp (dot (p, flipped[1]), -1.0, 1.0);
                if (c1 < cosReach) continue;
                const double c0 = std::clamp (dot (p, flipped[0]), -1.0, 1.0), c2 = std::clamp (dot (p, flipped[2]), -1.0, 1.0);
                double d = 0;
                bool inside = false;
                if (allBand || c1 >= cosBand * std::sqrt (c0 * c0 + c1 * c1))
                {
                    const double a2 = std::abs (c2);
                    if (a2 <= sinIn) inside = true;
                    else if (a2 >= sinOut) continue;
                    else d = std::asin (a2) - circleRadius;
                }
                else
                {
                    const double m = std::max (std::clamp (dot (p, circles[0]), -1.0, 1.0), std::clamp (dot (p, circles[1]), -1.0, 1.0));
                    if (m >= cosIn) inside = true;
                    else if (m <= cosOut) continue;
                    else d = std::acos (m) - circleRadius;
                }
                double w;
                if (inside || d <= 0) w = 1.0;
                else if (d >= fade) w = 0.0;
                else w = interp (d, { 0.0, fade }, { 1.0, 0.0 });
                if (w == 0.0) continue;
                const double* r = results.data() + v * (size_t) n;
                for (int i = 0; i < n; ++i) out[i] += w * r[i];
            }
            }
            double s = 0;
            for (int i = 0; i < n; ++i) s += out[i] * out[i];
            s = std::sqrt (s);
            for (int i = 0; i < n; ++i) out[i] /= s;
        }

        const PointSourcePanner* panner = nullptr;
        int n = 0;
        std::vector<V3> positions;
        std::vector<size_t> rowStart;             // where each row of virtual sources starts in `positions` (and the end)
        std::vector<double> rowElevation;         // each row's elevation, degrees
        std::vector<double> results;
    };
}
