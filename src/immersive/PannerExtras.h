#pragma once

#include "Panner.h"

/*  Tonkori Immersive, phase 4, lane C's follow-up: the arithmetic behind the panner window's extras
    (src/ui/ImmersivePanner.h), beside the main line's panner model (Panner.h).
    - A move along one axis: the X, Y and Z handles on a view's edges change that coordinate alone.
    - The size from an Alt-drag: the distance from the object to the mouse in the view, in the room's units (the ring
      the window draws has that radius).
    - Azimuth, elevation and distance: BS.2076's polar form (azimuth 0 to the front, positive to the left; elevation
      positive up; distance 0 to 1), which an imported polar object keeps in the scene. Its Object's X, Y and Z hold the
      same point in Cartesian form, as the renderer reads them. */

namespace tonkori::immersive::panner
{
    struct Polar { double azimuth = 0, elevation = 0, distance = 1; };

    inline V3 fromPolar (double azimuth, double elevation, double distance)
    {
        const double a = juce::degreesToRadians (azimuth), e = juce::degreesToRadians (elevation);
        return { -std::sin (a) * std::cos (e) * distance, std::cos (a) * std::cos (e) * distance, std::sin (e) * distance };
    }

    inline Polar toPolar (V3 p)
    {
        Polar r;
        r.distance = std::sqrt (p.x * p.x + p.y * p.y + p.z * p.z);
        r.azimuth = juce::radiansToDegrees (std::atan2 (-p.x, p.y));
        r.elevation = r.distance > 0 ? juce::radiansToDegrees (std::asin (juce::jlimit (-1.0, 1.0, p.z / r.distance))) : 0.0;
        return r;
    }

    /** `from` with its coordinate on `axis` (0 X, 1 Y, 2 Z) taken from `to`. */
    inline V3 alongAxis (V3 from, V3 to, int axis)
    {
        if (axis == 0) from.x = to.x;
        else if (axis == 1) from.y = to.y;
        else if (axis == 2) from.z = to.z;
        return from;
    }

    /** An Alt-drag's size: the distance from the object to the mouse in the view (room units), at most 1. */
    inline double sizeFromDrag (juce::Point<double> object, juce::Point<double> mouse)
    {
        return juce::jlimit (0.0, 1.0, object.getDistanceFrom (mouse));
    }

    /** Moves the object to a direction and distance (clamped: elevation to +-90 degrees, distance to 0..1), one Undo step
        with the caller's transaction (without an undo manager, a drag's step). */
    inline void setPolar (engine::ObjectPlugin& obj, double azimuth, double elevation, double distance, juce::UndoManager* um)
    {
        if (! std::isfinite (azimuth) || ! std::isfinite (elevation) || ! std::isfinite (distance)) return;
        const auto p = fromPolar (azimuth, juce::jlimit (-90.0, 90.0, elevation), juce::jlimit (0.0, 1.0, distance));
        setPosition (obj, p.x, p.y, p.z, um);
    }
}
