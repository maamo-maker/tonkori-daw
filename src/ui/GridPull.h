#pragma once

#include <algorithm>
#include <cmath>
#include <optional>
#include "../platform/Haptics.h"

/*  The grid as a hand feels it (editing feel, 5), in beats. What is dragged always lands on the nearest line of the grid; on
    the way it follows the pointer: near a line it rests on it, half way to the next it slides across. Where it is drawn is
    worked out from where the pointer is and from nothing else, so it never lags. Taking a line gives one tick of the
    trackpad; the line is kept a little past half way, so a hand that trembles there does not get a second. */

namespace tonkori::ui
{
    class GridPull
    {
    public:
        struct At { double shown, lands; };

        /** A drag begins on something that lies here: if that is a line of the grid, it is the one already held. */
        void begin (double beat, double grid)
        {
            held.reset();
            if (grid > 0.0) if (const double k = std::round (beat / grid); std::abs (beat - k * grid) < grid * 1.0e-4) held = k * grid;
        }

        /** The pointer has brought it here; a step of the grid is this many pixels wide. */
        At to (double beat, double grid, double pixels)
        {
            grid = std::max (1.0e-6, grid);
            const double pastHalf = std::min (0.12, 3.0 / std::max (1.0, pixels));            // in steps: 3 pixels, or an eighth of a step
            double k = std::round (beat / grid);
            if (held)
                if (const double h = *held / grid; std::abs (h - std::round (h)) < 1.0e-6 && std::abs (beat / grid - h) < 0.5 + pastHalf) k = std::round (h);
            const double line = k * grid;
            if (! held || std::abs (*held - line) > grid * 1.0e-4) { held = line; ++taken; haptics::tick(); }
            if (pixels < 8.0) return { line, line };                                          // lines this close: it goes from one to the next
            // it rests for three quarters of the way, and crosses in the quarter around the middle
            const double away = beat / grid - k, rest = 0.375;
            const double moved = std::clamp ((std::abs (away) - rest) * 0.5 / (0.5 - rest), 0.0, 0.5);
            return { line + (away < 0.0 ? -moved : moved) * grid, line };
        }

        void end() { held.reset(); }

        std::optional<double> held;                  // the line it is on
        int taken = 0;                               // how many lines it has taken
    };
}
