#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <vector>
#include "Layouts.h"

namespace te = tracktion;

/*  Tonkori Immersive: the scene (phase 1, Build 53; docs/DESIGN-IMMERSIVE.md).

    The session's beds and objects with their metadata, and the output layout, in one child tree of the session,
    TKIMMERSIVE, with a schema version. A bed is a track whose channels carry a layout; an object is a mono track with
    a position and the ADM's object metadata (BS.2076): gain, extent (width, height, depth), divergence, zone exclusion,
    channel lock and screen reference. Every change goes through the undo manager it is given.

    The scene is the one place an object's metadata lives: the object plug-in's automatable X, Y, Z and Size are
    attached to these properties (phase 4), so automation, the panner and ADM export all read the same values.

    An older build keeps the tree when it saves (engines keep children they do not know); a build that knows an older
    schema says what it cannot play (unreadableMessage). */

namespace tonkori::immersive
{
    inline const juce::Identifier sceneType ("TKIMMERSIVE"), bedType ("TKBED"), objectType ("TKOBJECT"), zoneType ("TKZONE"),
                                  outputType ("TKOUTPUT"), schemaProp ("schema"), trackProp ("track"), layoutProp ("layout");
    constexpr int schemaVersion = 1;
    constexpr int defaultObjectLimit = 128;          // lowered if the soak test fails (docs/DESIGN-IMMERSIVE.md)

    /** ADM coordinates. Cartesian: x -1 left .. 1 right, y -1 back .. 1 front, z -1 down .. 1 up. Polar: azimuth
        degrees (positive left), elevation degrees (positive up), distance 0..1. `cartesian` says which form the object
        is in, and so which BS.2127 path renders it. */
    struct Position
    {
        bool cartesian = true;
        double x = 0, y = 1, z = 0;
        double azimuth = 0, elevation = 0, distance = 1;

        bool operator== (const Position& o) const
        {
            return cartesian == o.cartesian && x == o.x && y == o.y && z == o.z && azimuth == o.azimuth && elevation == o.elevation && distance == o.distance;
        }
    };

    /** A zone the object keeps out of (the ADM's zoneExclusion). Cartesian: the box minX..maxX, minY..maxY, minZ..maxZ.
        Polar: azimuth minX..maxX, elevation minY..maxY (the Z pair unused). */
    struct Zone
    {
        bool cartesian = true;
        double minX = 0, maxX = 0, minY = 0, maxY = 0, minZ = 0, maxZ = 0;
        bool operator== (const Zone& o) const
        {
            return cartesian == o.cartesian && minX == o.minX && maxX == o.maxX && minY == o.minY && maxY == o.maxY && minZ == o.minZ && maxZ == o.maxZ;
        }
    };

    struct ObjectMeta
    {
        Position position;
        double gain = 1.0;
        double width = 0, height = 0, depth = 0;          // extent: degrees (polar) or 0..1 (Cartesian)
        double divergence = 0, divergenceRange = 45.0;    // 0..1; the range in degrees (polar) or 0..1 (Cartesian)
        std::vector<Zone> zones;
        bool channelLock = false;
        double channelLockMaxDistance = 2.0;
        bool screenRef = false;

        bool operator== (const ObjectMeta& o) const
        {
            return position == o.position && gain == o.gain && width == o.width && height == o.height && depth == o.depth
                   && divergence == o.divergence && divergenceRange == o.divergenceRange && zones == o.zones && channelLock == o.channelLock
                   && channelLockMaxDistance == o.channelLockMaxDistance && screenRef == o.screenRef;
        }
    };

    /** Out-of-range positions clamp; a NaN or infinite value keeps the last valid one (`last`). */
    inline Position clamped (Position p, const Position& last)
    {
        auto fix = [] (double v, double prev, double lo, double hi) { return std::isfinite (v) ? juce::jlimit (lo, hi, v) : (std::isfinite (prev) ? juce::jlimit (lo, hi, prev) : 0.0); };
        p.x = fix (p.x, last.x, -1.0, 1.0);
        p.y = fix (p.y, last.y, -1.0, 1.0);
        p.z = fix (p.z, last.z, -1.0, 1.0);
        if (std::isfinite (p.azimuth)) { p.azimuth = std::fmod (p.azimuth + 180.0, 360.0); if (p.azimuth < 0) p.azimuth += 360.0; p.azimuth -= 180.0; }
        else p.azimuth = std::isfinite (last.azimuth) ? last.azimuth : 0.0;
        p.elevation = fix (p.elevation, last.elevation, -90.0, 90.0);
        p.distance = fix (p.distance, last.distance, 0.0, 1.0);
        return p;
    }

    namespace scene
    {
        /** The session's scene; created (schema set) when `create` and there is none. */
        inline juce::ValueTree get (te::Edit& edit, bool create = false, juce::UndoManager* um = nullptr)
        {
            auto v = edit.state.getChildWithName (sceneType);
            if (! v.isValid() && create)
            {
                v = juce::ValueTree (sceneType);
                v.setProperty (schemaProp, schemaVersion, nullptr);
                edit.state.appendChild (v, um);
            }
            return v;
        }

        inline juce::ValueTree findFor (te::Edit& edit, te::EditItemID track)
        {
            const auto s = get (edit);
            for (const auto& c : s)
                if ((c.hasType (bedType) || c.hasType (objectType)) && te::EditItemID::fromVar (c[trackProp]) == track) return c;
            return {};
        }

        inline juce::Array<juce::ValueTree> childrenOf (te::Edit& edit, const juce::Identifier& type)
        {
            juce::Array<juce::ValueTree> out;
            for (const auto& c : get (edit)) if (c.hasType (type)) out.add (c);
            return out;
        }
        inline juce::Array<juce::ValueTree> beds (te::Edit& edit)    { return childrenOf (edit, bedType); }
        inline juce::Array<juce::ValueTree> objects (te::Edit& edit) { return childrenOf (edit, objectType); }

        //==============================================================================
        /** The layout the scene renders to (the speaker bus and the speaker set): 7.1.4 when none is set. */
        inline Layout outputLayout (te::Edit& edit)
        {
            const auto o = get (edit).getChildWithName (outputType);
            const auto l = o.getChildWithName (layoutType);
            return l.isValid() ? Layout::fromState (l) : preset ("7.1.4");
        }

        inline void setOutputLayout (te::Edit& edit, const Layout& layout, juce::UndoManager* um)
        {
            auto s = get (edit, true, um);
            auto o = s.getChildWithName (outputType);
            if (! o.isValid()) { o = juce::ValueTree (outputType); s.appendChild (o, um); }
            auto old = o.getChildWithName (layoutType);
            if (old.isValid()) o.removeChild (old, um);
            o.appendChild (layout.toState(), um);
        }

        //==============================================================================
        /** The track becomes a bed in the given layout (a preset's id or a layout saved in the scene). */
        inline juce::ValueTree addBed (te::Edit& edit, te::EditItemID track, const juce::String& layoutId, juce::UndoManager* um)
        {
            auto s = get (edit, true, um);
            if (auto old = findFor (edit, track); old.isValid()) s.removeChild (old, um);
            juce::ValueTree b (bedType);
            b.setProperty (trackProp, track.toVar(), nullptr);
            b.setProperty (layoutProp, layoutId, nullptr);
            s.appendChild (b, um);
            return b;
        }

        //==============================================================================
        inline void writeMeta (juce::ValueTree& v, const ObjectMeta& m, juce::UndoManager* um)
        {
            const auto& p = m.position;
            v.setProperty ("cartesian", p.cartesian, um);
            v.setProperty ("x", p.x, um);  v.setProperty ("y", p.y, um);  v.setProperty ("z", p.z, um);
            v.setProperty ("az", p.azimuth, um); v.setProperty ("el", p.elevation, um); v.setProperty ("dist", p.distance, um);
            v.setProperty ("gain", m.gain, um);
            v.setProperty ("width", m.width, um); v.setProperty ("height", m.height, um); v.setProperty ("depth", m.depth, um);
            v.setProperty ("divergence", m.divergence, um); v.setProperty ("divergenceRange", m.divergenceRange, um);
            v.setProperty ("channelLock", m.channelLock, um); v.setProperty ("channelLockMaxDistance", m.channelLockMaxDistance, um);
            v.setProperty ("screenRef", m.screenRef, um);
            for (int i = v.getNumChildren(); --i >= 0;) if (v.getChild (i).hasType (zoneType)) v.removeChild (i, um);
            for (auto& z : m.zones)
            {
                juce::ValueTree zv (zoneType);
                zv.setProperty ("cartesian", z.cartesian, nullptr);
                zv.setProperty ("minX", z.minX, nullptr); zv.setProperty ("maxX", z.maxX, nullptr);
                zv.setProperty ("minY", z.minY, nullptr); zv.setProperty ("maxY", z.maxY, nullptr);
                zv.setProperty ("minZ", z.minZ, nullptr); zv.setProperty ("maxZ", z.maxZ, nullptr);
                v.appendChild (zv, um);
            }
        }

        inline ObjectMeta readMeta (const juce::ValueTree& v)
        {
            ObjectMeta m;
            auto d = [&v] (const char* id, double def) { return (double) v.getProperty (id, def); };
            m.position.cartesian = (bool) v.getProperty ("cartesian", true);
            m.position.x = d ("x", 0); m.position.y = d ("y", 1); m.position.z = d ("z", 0);
            m.position.azimuth = d ("az", 0); m.position.elevation = d ("el", 0); m.position.distance = d ("dist", 1);
            m.gain = d ("gain", 1);
            m.width = d ("width", 0); m.height = d ("height", 0); m.depth = d ("depth", 0);
            m.divergence = d ("divergence", 0); m.divergenceRange = d ("divergenceRange", 45.0);
            m.channelLock = (bool) v.getProperty ("channelLock", false); m.channelLockMaxDistance = d ("channelLockMaxDistance", 2.0);
            m.screenRef = (bool) v.getProperty ("screenRef", false);
            for (const auto& z : v)
                if (z.hasType (zoneType))
                    m.zones.push_back ({ (bool) z.getProperty ("cartesian", true), (double) z["minX"], (double) z["maxX"], (double) z["minY"],
                                         (double) z["maxY"], (double) z["minZ"], (double) z["maxZ"] });
            return m;
        }

        /** The track becomes an object with this metadata. */
        inline juce::ValueTree addObject (te::Edit& edit, te::EditItemID track, const ObjectMeta& meta, juce::UndoManager* um)
        {
            auto s = get (edit, true, um);
            if (auto old = findFor (edit, track); old.isValid()) s.removeChild (old, um);
            juce::ValueTree o (objectType);
            o.setProperty (trackProp, track.toVar(), nullptr);
            writeMeta (o, meta, nullptr);
            s.appendChild (o, um);
            return o;
        }

        inline ObjectMeta objectMeta (te::Edit& edit, te::EditItemID track)
        {
            const auto o = findFor (edit, track);
            return o.isValid() && o.hasType (objectType) ? readMeta (o) : ObjectMeta();
        }

        inline bool setObjectMeta (te::Edit& edit, te::EditItemID track, const ObjectMeta& meta, juce::UndoManager* um)
        {
            auto o = findFor (edit, track);
            if (! o.isValid() || ! o.hasType (objectType)) return false;
            writeMeta (o, meta, um);
            return true;
        }

        /** The track is no longer a bed or an object. */
        inline void remove (te::Edit& edit, te::EditItemID track, juce::UndoManager* um)
        {
            auto s = get (edit);
            if (auto old = findFor (edit, track); old.isValid()) s.removeChild (old, um);
        }

        //==============================================================================
        /** What a build that knows `knownSchema` says about this session: empty when it can play its scene (or there is
            none). Build 52 is built with knownSchema 0. */
        inline juce::String unreadableMessage (te::Edit& edit, int knownSchema)
        {
            const auto s = get (edit);
            if (! s.isValid()) return {};
            const int schema = (int) s.getProperty (schemaProp, 1);
            if (schema <= knownSchema) return {};
            return "This session uses Tonkori Immersive (scene schema " + juce::String (schema) + "), which this build cannot play: "
                   "its " + juce::String (objects (edit).size()) + " objects and " + juce::String (beds (edit).size()) + " beds play as plain tracks.";
        }
    }
}
