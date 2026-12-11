#pragma once

#include <JuceHeader.h>
#include <optional>
#include "ImmersivePlugins.h"
#include "Allocentric.h"

namespace te = tracktion;

/*  Tonkori Immersive, phase 4: the object panner's model (the window is ui/ImmersivePanner.h).

    The Object plug-in (ImmersivePlugins.h, phase 3) holds the position as X, Y and Z (-1..1) and Size (0..1),
    automatable parameters, so every position lane is an ordinary automation lane. A polar object (an imported one)
    keeps its direction and distance in X, Y and Z in Cartesian form; the scene says it is polar, and the panner shows
    and edits its azimuth, elevation and distance.

    - Make Object: phase 3's, in one undo step: the Object last on the track, the object in the scene, straight ahead.
    - A move is a drag: one undo step from start to end, with the lanes' controls held like a hand on a fader, so the
      engine records it in Touch, Latch, Write and Trim and leaves the lanes alone in Read. Out-of-range positions
      clamp to the cube (or the sphere's angles); a NaN keeps the last value. The scene keeps the position and the
      extent in step with the plug-in (the ADM export reads them).
    - Snap to Speakers: a position near one of the output layout's speakers goes exactly to it (its allocentric position
      for a Cartesian object, its direction at distance 1 for a polar one), where the renderer plays that speaker alone.
    - Write Orbit: a circle round the room's centre on the X and Y lanes. Write Spin: a circle over the listener's head
      (front, up, back, down) on the Y and Z lanes. Points every 10 ms: within 4e-5 of the circle at a 4-second turn. */

namespace tonkori::panner
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;

    inline ie::ObjectPlugin* objectOf (te::Track& t)
    {
        for (auto* p : t.pluginList)
            if (auto* o = dynamic_cast<ie::ObjectPlugin*> (p)) return o;
        return nullptr;
    }

    inline bool isPolar (te::AudioTrack& t) { return ! im::scene::objectMeta (t.edit, t.itemID).position.cartesian; }

    /** Cartesian (allocentric) to polar, as the renderer reads a polar object's X, Y and Z. */
    inline im::Position toPolar (double x, double y, double z)
    {
        im::Position p;
        p.cartesian = false;
        p.x = x; p.y = y; p.z = z;
        const double d = std::sqrt (x * x + y * y + z * z);
        p.azimuth = juce::radiansToDegrees (std::atan2 (-x, y));
        p.elevation = d > 0 ? juce::radiansToDegrees (std::asin (juce::jlimit (-1.0, 1.0, z / d))) : 0.0;
        p.distance = std::min (1.0, d);
        return p;
    }

    inline void polarToXyz (double az, double el, double d, double& x, double& y, double& z)
    {
        const double a = juce::degreesToRadians (az), e = juce::degreesToRadians (el);
        x = -std::sin (a) * std::cos (e) * d;
        y = std::cos (a) * std::cos (e) * d;
        z = std::sin (e) * d;
    }

    /** Where the object is: what its lanes play while the transport runs, else its controls. */
    inline im::Position position (te::AudioTrack& t)
    {
        auto* o = objectOf (t);
        if (o == nullptr) return {};
        const double x = o->xParam->getCurrentValue(), y = o->yParam->getCurrentValue(), z = o->zParam->getCurrentValue();
        if (isPolar (t)) return toPolar (x, y, z);
        im::Position p;
        p.cartesian = true;
        p.x = x; p.y = y; p.z = z;
        return p;
    }

    inline double size (te::AudioTrack& t) { auto* o = objectOf (t); return o != nullptr ? (double) o->sizeParam->getCurrentValue() : 0.0; }

    /** The scene's record of the object, from the plug-in: position (polar or Cartesian) and the extent its size gives
        (0..1 on each axis for a Cartesian object; width 360 and height 180 degrees at size 1 for a polar one). */
    inline void syncScene (te::AudioTrack& t, bool cartesian, juce::UndoManager* um)
    {
        auto* o = objectOf (t);
        if (o == nullptr) return;
        auto meta = im::scene::objectMeta (t.edit, t.itemID);
        const double x = o->xParam->getCurrentValue(), y = o->yParam->getCurrentValue(), z = o->zParam->getCurrentValue();
        meta.position = cartesian ? im::Position {} : toPolar (x, y, z);
        meta.position.cartesian = cartesian;
        meta.position.x = x; meta.position.y = y; meta.position.z = z;
        const double s = o->sizeParam->getCurrentValue();
        meta.width = cartesian ? s : 360.0 * s;
        meta.height = cartesian ? s : 180.0 * s;
        meta.depth = s;
        im::scene::setObjectMeta (t.edit, t.itemID, meta, um);
        o->refreshFromScene();
    }

    /** Makes the track an object (or returns the one it is), in one undo step. */
    inline ie::ObjectPlugin* makeObject (te::AudioTrack& t)
    {
        if (auto* o = objectOf (t)) return o;
        auto& um = t.edit.getUndoManager();
        um.beginNewTransaction ("Make Object");
        ie::registerTypes (t.edit.engine);
        im::ObjectMeta meta;
        meta.position.cartesian = true;
        return ie::makeObject (t.edit, t, meta, &um);
    }

    inline int numObjects (te::Edit& e)
    {
        int n = 0;
        for (auto* t : te::getAudioTracks (e)) if (objectOf (*t) != nullptr) ++n;
        return n;
    }

    /** The output layout's speakers (no LFE): label and the position a snapped object takes. */
    struct SpeakerSpot { juce::String label; double x, y, z, azimuth, elevation; };
    inline std::vector<SpeakerSpot> speakerSpots (te::Edit& e)
    {
        std::vector<SpeakerSpot> v;
        for (auto& s : im::scene::outputLayout (e).speakers)
        {
            if (s.lfe) continue;
            const auto p = im::render::allocentric::position (s.label, s.azimuth, s.elevation);
            v.push_back ({ s.label, p.x, p.y, p.z, s.azimuth, s.elevation });
        }
        return v;
    }

    /** The speaker `p` is within `within` of (in the room's units, -1..1 a side), and the position that puts the object
        exactly on it; empty when none is near. */
    inline std::optional<std::pair<im::Position, juce::String>> snapToSpeaker (te::Edit& e, const im::Position& p, double within = 0.15)
    {
        double x = p.x, y = p.y, z = p.z;
        if (! p.cartesian) polarToXyz (p.azimuth, p.elevation, p.distance, x, y, z);
        const SpeakerSpot* best = nullptr;
        double bestD = within;
        const auto spots = speakerSpots (e);
        for (auto& s : spots)
        {
            double sx = s.x, sy = s.y, sz = s.z;
            if (! p.cartesian) polarToXyz (s.azimuth, s.elevation, 1.0, sx, sy, sz);
            const double d = std::sqrt ((x - sx) * (x - sx) + (y - sy) * (y - sy) + (z - sz) * (z - sz));
            if (d <= bestD) { bestD = d; best = &s; }
        }
        if (best == nullptr) return std::nullopt;
        im::Position out;
        out.cartesian = p.cartesian;
        if (p.cartesian) { out.x = best->x; out.y = best->y; out.z = best->z; }
        else { out.azimuth = best->azimuth; out.elevation = best->elevation; out.distance = 1.0; }
        return std::make_pair (out, best->label);
    }

    /** A hand on the panner: one undo step from begin to end, the lanes' controls held while it lasts. */
    class Drag
    {
    public:
        explicit Drag (te::AudioTrack& t, const juce::String& name = "Move Object") : track (t), object (objectOf (t))
        {
            if (object == nullptr) return;
            track.edit.getUndoManager().beginNewTransaction (name);
            last = position (track);
        }
        ~Drag() { end(); }

        /** The object goes to `p` (clamped; a NaN keeps the last value). A polar position makes the object polar, a
            Cartesian one Cartesian. */
        void move (im::Position p)
        {
            if (object == nullptr) return;
            p = im::clamped (p, last);
            double x = p.x, y = p.y, z = p.z;
            if (! p.cartesian) polarToXyz (p.azimuth, p.elevation, p.distance, x, y, z);
            set (*object->xParam, juce::jlimit (-1.0, 1.0, x));
            set (*object->yParam, juce::jlimit (-1.0, 1.0, y));
            set (*object->zParam, juce::jlimit (-1.0, 1.0, z));
            syncScene (track, p.cartesian, &track.edit.getUndoManager());
            last = p;
        }

        void resize (double s)
        {
            if (object == nullptr) return;
            set (*object->sizeParam, std::isfinite (s) ? juce::jlimit (0.0, 1.0, s) : size (track));
            syncScene (track, ! isPolar (track), &track.edit.getUndoManager());
        }

        /** Lets go: the controls are released (Touch glides back, Latch holds from here). */
        void end()
        {
            for (auto* p : held) p->parameterChangeGestureEnd();
            held.clear();
        }

        ie::ObjectPlugin* getObject() const { return object; }

    private:
        te::AudioTrack& track;
        ie::ObjectPlugin* object;
        im::Position last;
        std::vector<te::AutomatableParameter*> held;

        void set (te::AutomatableParameter& p, double v)
        {
            if (std::find (held.begin(), held.end(), &p) == held.end()) { p.parameterChangeGestureBegin(); held.push_back (&p); }
            p.setParameter ((float) v, juce::sendNotification);
        }
    };

    inline void setPosition (te::AudioTrack& t, const im::Position& p) { Drag d (t); d.move (p); }
    inline void setSize (te::AudioTrack& t, double s) { Drag d (t, "Object Size"); d.resize (s); }

    /** A circle written on two lanes over `range`: point i at angle start + turns * 360 * i / n. One undo step. */
    inline int writeCircle (te::AudioTrack& t, te::TimeRange range, const juce::String& name, int axisA, int axisB, int axisFixed,
                            double turns, double radius, double startDegrees, double fixedValue,
                            std::function<std::pair<double, double> (double angle, double r)> place)
    {
        auto* o = objectOf (t);
        if (o == nullptr || range.getLength() <= te::TimeDuration() || ! std::isfinite (turns) || turns == 0.0) return 0;
        auto& um = t.edit.getUndoManager();
        um.beginNewTransaction (name);
        te::AutomatableParameter* lanes[] { o->xParam.get(), o->yParam.get(), o->zParam.get() };
        radius = juce::jlimit (0.0, 1.0, std::isfinite (radius) ? radius : 1.0);
        fixedValue = juce::jlimit (-1.0, 1.0, std::isfinite (fixedValue) ? fixedValue : 0.0);
        for (int a : { axisA, axisB, axisFixed }) lanes[a]->getCurve().removePointsInRegion (range, &um);
        const double t0 = range.getStart().inSeconds(), t1 = range.getEnd().inSeconds();
        const int n = std::max (2, (int) std::ceil ((t1 - t0) / 0.01));
        for (int i = 0; i <= n; ++i)
        {
            const double s = t0 + (t1 - t0) * i / n;
            const double angle = juce::degreesToRadians (startDegrees) + juce::MathConstants<double>::twoPi * turns * (double) i / n;
            const auto [va, vb] = place (angle, radius);
            lanes[axisA]->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) va, 0.0f, &um);
            lanes[axisB]->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) vb, 0.0f, &um);
        }
        lanes[axisFixed]->getCurve().addPoint (range.getStart(), (float) fixedValue, 0.0f, &um);
        lanes[axisFixed]->getCurve().addPoint (range.getEnd(), (float) fixedValue, 0.0f, &um);
        return n + 1;
    }

    /** Write Orbit: `turns` turns round the room's centre towards positive azimuth (counter-clockwise seen from above),
        from `startAzimuth` degrees, at `radius` and height `height`, on the X and Y lanes. */
    inline int writeOrbit (te::AudioTrack& t, te::TimeRange range, double turns, double radius, double startAzimuth, double height)
    {
        return writeCircle (t, range, "Write Orbit", 0, 1, 2, turns, radius, startAzimuth, height,
                            [] (double a, double r) { return std::make_pair (-r * std::sin (a), r * std::cos (a)); });
    }

    /** Write Spin: `turns` turns over the listener's head (front, up, back, down) from `startDegrees` (0 is in front,
        90 overhead), at `radius`, with X held at `x`, on the Y and Z lanes. */
    inline int writeSpin (te::AudioTrack& t, te::TimeRange range, double turns, double radius, double startDegrees, double x)
    {
        return writeCircle (t, range, "Write Spin", 1, 2, 0, turns, radius, startDegrees, x,
                            [] (double a, double r) { return std::make_pair (r * std::cos (a), r * std::sin (a)); });
    }
}
