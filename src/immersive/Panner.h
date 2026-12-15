#pragma once

#include "ImmersivePlugins.h"
#include "../model/ParamUndo.h"

/*  Tonkori Immersive, phase 4 (Build 54, main line): the panner's model.

    An object's position is its Object plug-in's X, Y and Z parameters (Cartesian, -1 to 1: X to the right, Y to the
    front, Z up, BS.2127's allocentric room) and its Size; their automation lanes are the object's movement, and the
    renderer reads them on its 32-sample grid. The panner window (src/ui/ImmersivePanner.h) moves them; these are the
    edits it makes, each undoable, and the helpers that write movement into the lanes:
    - Orbit: a circle around the room's centre, of a radius, from an azimuth, a number of turns either way, at a
      height, over a range of time. Written as points, `pointsPerCycle` a turn (360: the straight lines between them
      stay within 4e-5 of the circle at radius 1);
    - Spin: an orbit from where the object is at the range's start, keeping its distance and height.
    Both replace the X, Y and Z lanes' points in the range and are one Undo step with the caller's transaction.
    Snap to speakers: the nearest full-range speaker's position in BS.2127's Cartesian table, when within reach. */

namespace tonkori::immersive::panner
{
    using render::V3;

    struct Orbit
    {
        double radius = 1.0, startAzimuth = 0.0, cycles = 1.0, height = 0.0;    // azimuth: degrees, 0 to the front, positive to the left
        bool clockwise = false;                                                  // seen from above: to the right
        int pointsPerCycle = 360;
    };

    /** Where the orbit is at time `t` (seconds), in the room's Cartesian coordinates. */
    inline V3 orbitAt (const Orbit& o, te::TimeRange range, double t)
    {
        const double len = range.getLength().inSeconds();
        const double f = len > 0 ? juce::jlimit (0.0, 1.0, (t - range.getStart().inSeconds()) / len) : 0.0;
        const double r = juce::jlimit (0.0, 1.0, o.radius);
        const double az = juce::degreesToRadians (o.startAzimuth) + (o.clockwise ? -1.0 : 1.0) * juce::MathConstants<double>::twoPi * o.cycles * f;
        return { -r * std::sin (az), r * std::cos (az), juce::jlimit (-1.0, 1.0, o.height) };
    }

    /** Writes the orbit into the X, Y and Z lanes over `range`, replacing their points there. The points per lane. */
    inline int writeOrbit (engine::ObjectPlugin& obj, te::TimeRange range, const Orbit& o, juce::UndoManager* um)
    {
        if (range.getLength() <= te::TimeDuration() || obj.xParam == nullptr) return 0;
        const int n = std::max (2, (int) std::ceil (std::abs (o.cycles) * std::max (8, o.pointsPerCycle)));
        auto& cx = obj.xParam->getCurve();
        auto& cy = obj.yParam->getCurve();
        auto& cz = obj.zParam->getCurve();
        const te::TimeRange clear (range.getStart(), range.getEnd() + te::TimeDuration::fromSeconds (1.0e-6));
        for (auto* c : { &cx, &cy, &cz }) c->removePointsInRegion (clear, um);
        const double t0 = range.getStart().inSeconds(), len = range.getLength().inSeconds();
        for (int i = 0; i <= n; ++i)
        {
            const double t = t0 + len * (double) i / n;
            const auto p = orbitAt (o, range, t);
            const auto at = te::TimePosition::fromSeconds (t);
            cx.addPoint (at, (float) p.x, 0.0f, um);
            cy.addPoint (at, (float) p.y, 0.0f, um);
            cz.addPoint (at, (float) p.z, 0.0f, um);
        }
        return n + 1;
    }

    /** A parameter's value at a time: its lane's, or its own when it has none. */
    inline double valueAt (te::AutomatableParameter& p, te::TimePosition t)
    {
        return p.hasAutomationPoints() ? (double) p.getCurve().getValueAt (t, p.getCurrentValue()) : (double) p.getCurrentValue();
    }

    /** An orbit from where the object is at the range's start, keeping its distance from the centre and its height. */
    inline int writeSpin (engine::ObjectPlugin& obj, te::TimeRange range, double cycles, bool clockwise, juce::UndoManager* um)
    {
        if (obj.xParam == nullptr) return 0;
        const double x = valueAt (*obj.xParam, range.getStart()), y = valueAt (*obj.yParam, range.getStart()), z = valueAt (*obj.zParam, range.getStart());
        Orbit o;
        o.radius = std::min (1.0, std::hypot (x, y));
        o.startAzimuth = juce::radiansToDegrees (std::atan2 (-x, y));
        o.height = z;
        o.cycles = cycles;
        o.clockwise = clockwise;
        return writeOrbit (obj, range, o, um);
    }

    /** Sets a parameter: with an undo manager, as one undoable move (the engine keeps a parameter's value outside the
        undo history, so lane D's paramundo records it); without one, as a drag's intermediate step does. */
    inline void setValue (te::AutomatableParameter& p, float v, juce::UndoManager* um)
    {
        if (um != nullptr) paramundo::set (p, v, *um);
        else p.setParameter (v, juce::sendNotificationSync);
    }

    /** The panner's move: X, Y and Z set, one Undo step with the caller's transaction. */
    inline void setPosition (engine::ObjectPlugin& obj, double x, double y, double z, juce::UndoManager* um)
    {
        if (obj.xParam == nullptr) return;
        setValue (*obj.xParam, (float) juce::jlimit (-1.0, 1.0, x), um);
        setValue (*obj.yParam, (float) juce::jlimit (-1.0, 1.0, y), um);
        setValue (*obj.zParam, (float) juce::jlimit (-1.0, 1.0, z), um);
    }

    inline void setSize (engine::ObjectPlugin& obj, double size, juce::UndoManager* um)
    {
        if (obj.sizeParam != nullptr) setValue (*obj.sizeParam, (float) juce::jlimit (0.0, 1.0, size), um);
    }

    /** A speaker's position in the room's Cartesian coordinates (BS.2127's allocentric table). */
    inline V3 speakerPosition (const Speaker& s) { return render::allocentric::position (s.label, s.azimuth, s.elevation); }

    /** The nearest full-range speaker's position when within `within` of `p`; otherwise `p`. */
    inline V3 snap (const Layout& l, V3 p, double within, bool* snapped = nullptr, juce::String* label = nullptr)
    {
        double best = within;
        int found = -1;
        V3 at = p;
        for (int i = 0; i < l.channels(); ++i)
        {
            const auto& s = l.speakers[(size_t) i];
            if (s.lfe) continue;
            const auto q = speakerPosition (s);
            const double d = std::sqrt ((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y) + (q.z - p.z) * (q.z - p.z));
            if (d <= best) { best = d; found = i; at = q; }
        }
        if (snapped != nullptr) *snapped = found >= 0;
        if (label != nullptr && found >= 0) *label = l.speakers[(size_t) found].label;
        return at;
    }
}
