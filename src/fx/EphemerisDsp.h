#pragma once
/*  Ephemeris's timing (Tonkori Miniatures, stage 2): planets circle; a note sounds each time one crosses a line.

    Each planet keeps Kepler's laws on an ellipse of eccentricity e, the sun at a focus: its mean anomaly M runs
    evenly with time, M = M0 + 2 pi t / T, and where it is, its true anomaly v, follows from Kepler's equation
    M = E - e sin E, with tan (v / 2) = sqrt ((1 + e) / (1 - e)) tan (E / 2). The Lines are rays from the sun at
    equal angles, the first through perihelion. A line at true anomaly v is crossed when M reaches that line's own mean
    anomaly, worked out once from v; so every crossing's time is exact, and its note is played at the first sample at or
    after it. At e = 0.3 with four Lines, the quarter-turns take 0.156, 0.344, 0.344 and 0.156 of the period: a planet
    runs fast near the sun and slow far from it. */

#include <algorithm>
#include <cmath>

namespace tonkori::fx::ephemeris
{
    constexpr double pi = 3.14159265358979323846, twoPi = 2.0 * pi;

    inline double wrap (double a) { a = std::fmod (a, twoPi); return a < 0.0 ? a + twoPi : a; }

    /** The mean anomaly at which a planet of eccentricity e reaches true anomaly v (both in [0, 2 pi)). */
    inline double meanAt (double v, double e)
    {
        const double E = 2.0 * std::atan2 (std::sqrt (1.0 - e) * std::sin (0.5 * v), std::sqrt (1.0 + e) * std::cos (0.5 * v));
        return wrap (E - e * std::sin (E));
    }

    /** Where a planet is (its true anomaly) at mean anomaly M: Kepler's equation by Newton's method. */
    inline double trueAt (double M, double e)
    {
        M = wrap (M);
        double E = e < 0.8 ? M : pi;
        for (int i = 0; i < 30; ++i)
        {
            const double f = E - e * std::sin (E) - M, d = 1.0 - e * std::cos (E);
            const double step = f / d;
            E -= step;
            if (std::abs (step) < 1.0e-14) break;
        }
        return wrap (2.0 * std::atan2 (std::sqrt (1.0 + e) * std::sin (0.5 * E), std::sqrt (1.0 - e) * std::cos (0.5 * E)));
    }

    /** The distance from the sun at true anomaly v, the semi-major axis 1. */
    inline double radiusAt (double v, double e) { return (1.0 - e * e) / (1.0 + e * std::cos (v)); }

    /** A planet's period against the inner one's: 1, 1 + s, 1 + 2s, ... (Spacing s: 0 all together, 1 makes 1:2:3:4). */
    inline double periodRatio (int index, double spacing) { return 1.0 + spacing * index; }
}
