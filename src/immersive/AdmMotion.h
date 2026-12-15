#pragma once
// Tonkori Immersive (lane D): an ADM object's movement as its Object plug-in's automation (Build 55's deferred row,
// on lane C's phase 7 code). docs/DESIGN-IMMERSIVE.md: "ADM export writes one block format per automation segment".
//
// Import: an object's audioBlockFormats become its X, Y and Z lanes (and Size, when its extent changes and is one
// size), moving as the ADM says between blocks:
//   - a ramp: from the previous block's position to its own over the whole block;
//   - jumpPosition with an interpolationLength: the same move over that length, then still until the next block;
//   - a step (jumpPosition, length 0): two points at the block's start, the old position then the new.
//   Lanes are Cartesian (BS.2127's allocentric room). A Cartesian object's ramps are straight lines, two points each.
//   A polar object's ramps are straight in azimuth, elevation and distance, which are curves in the room: they are
//   written as points close enough that the straight lines between them stay within 1e-6 of the curve.
// Export: the lanes back as blocks, one per segment between points, each moving over its whole length. A step before a
// ramp becomes a block one sample long. While the lanes are still the ones an import wrote, the object's own blocks
// (kept beside them, TKADMMOTION) are written instead, block for block as the file had them.

#include <JuceHeader.h>
#include <optional>
#include "Adm.h"
#include "ImmersivePlugins.h"

namespace tonkori::immersive::adm::motion
{
    struct Point { double t = 0; float v = 0; };

    struct Lanes
    {
        std::vector<Point> x, y, z, size;     // size empty: the extent stays the object's own
    };

    struct Xyz { double x = 0, y = 0, z = 0; };

    /** A position in the room's Cartesian coordinates, as the Object plug-in's X, Y and Z hold it (a polar object's
        direction and distance in Cartesian form, as the plug-in reads them back). */
    inline Xyz toXyz (const Position& p)
    {
        if (p.cartesian) return { p.x, p.y, p.z };
        const double az = juce::degreesToRadians (p.azimuth), el = juce::degreesToRadians (p.elevation), d = p.distance;
        return { -d * std::sin (az) * std::cos (el), d * std::cos (az) * std::cos (el), d * std::sin (el) };
    }

    /** The lanes' X, Y and Z as a position of the object's kind (the Object plug-in's own reading of them). */
    inline Position fromXyz (Xyz v, bool cartesian)
    {
        Position p;
        p.cartesian = cartesian;
        if (cartesian) { p.x = v.x; p.y = v.y; p.z = v.z; return p; }
        const double dist = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z);
        p.azimuth = juce::radiansToDegrees (std::atan2 (-v.x, v.y));
        p.elevation = dist > 0 ? juce::radiansToDegrees (std::asin (juce::jlimit (-1.0, 1.0, v.z / dist))) : 0.0;
        p.distance = std::min (1.0, dist);
        return p;
    }

    /** The extent as the plug-in's Size (Cartesian: width = height = depth = size; polar: 360 and 180 degrees times
        size), when it is one. */
    inline std::optional<double> sizeOf (const ObjectMeta& m)
    {
        if (m.position.cartesian)
        {
            if (m.width == m.height && m.height == m.depth) return m.width;
            return {};
        }
        if (std::abs (m.width / 360.0 - m.height / 180.0) < 1e-12 && m.depth == 0) return m.width / 360.0;
        return {};
    }

    inline void setSize (ObjectMeta& m, double size)
    {
        if (m.position.cartesian) m.width = m.height = m.depth = size;
        else { m.width = 360.0 * size; m.height = 180.0 * size; m.depth = 0; }
    }

    //==============================================================================
    /** The lanes an object's blocks move along, by the ADM's interpolation. */
    inline Lanes fromBlocks (const std::vector<Block>& blocks)
    {
        Lanes l;
        if (blocks.empty()) return l;

        // Size: a lane only when every block's extent is a size and they are not all the same
        bool sized = true, varies = false;
        for (auto& b : blocks)
        {
            const auto s = sizeOf (b.meta);
            if (! s) { sized = false; break; }
            if (*s != *sizeOf (blocks.front().meta)) varies = true;
        }
        const bool withSize = sized && varies;

        auto add = [&l, withSize] (double t, Xyz v, double size)
        {
            auto put = [t] (std::vector<Point>& lane, double value)
            {
                const auto f = (float) value;
                // the same point twice adds nothing (a hold that ends where the next move starts)
                if (lane.size() >= 1 && lane.back().t == t && lane.back().v == f) return;
                lane.push_back ({ t, f });
            };
            put (l.x, v.x); put (l.y, v.y); put (l.z, v.z);
            if (withSize) put (l.size, size);
        };
        auto sizeAt = [] (const Block& b) { const auto s = sizeOf (b.meta); return s ? *s : 0.0; };

        add (blocks.front().rtime, toXyz (blocks.front().meta.position), sizeAt (blocks.front()));
        for (size_t k = 1; k < blocks.size(); ++k)
        {
            const auto& b = blocks[k];
            const auto& prevPos = blocks[k - 1].meta.position;
            const double prevSize = sizeAt (blocks[k - 1]), size = sizeAt (b);
            const double len = b.jump ? b.interpolationLength : b.duration;
            const auto from = toXyz (prevPos), to = toXyz (b.meta.position);

            add (b.rtime, from, prevSize);                                     // still where the last block left it
            if (len <= 0 || prevPos.cartesian != b.meta.position.cartesian)
            {
                add (b.rtime, to, size);                                       // a step
                continue;
            }
            if (b.meta.position.cartesian)
            {
                add (b.rtime + len, to, size);                                 // a straight move
                continue;
            }
            // polar: straight in azimuth, elevation and distance, a curve in the room. Points where the chords would
            // stray more than 1e-6 from it.
            auto at = [&] (double f)
            {
                auto p = b.meta.position;
                p.azimuth = prevPos.azimuth + (b.meta.position.azimuth - prevPos.azimuth) * f;
                p.elevation = prevPos.elevation + (b.meta.position.elevation - prevPos.elevation) * f;
                p.distance = prevPos.distance + (b.meta.position.distance - prevPos.distance) * f;
                return toXyz (p);
            };
            std::vector<double> cuts { 0.0, 1.0 };
            std::function<void (double, double, Xyz, Xyz, int)> split = [&] (double fa, double fb, Xyz a, Xyz c, int depth)
            {
                const double fm = 0.5 * (fa + fb);
                const auto m = at (fm);
                const Xyz chord { 0.5 * (a.x + c.x), 0.5 * (a.y + c.y), 0.5 * (a.z + c.z) };
                const double err = std::sqrt ((m.x - chord.x) * (m.x - chord.x) + (m.y - chord.y) * (m.y - chord.y) + (m.z - chord.z) * (m.z - chord.z));
                if (err <= 1e-6 || depth >= 18) return;
                cuts.push_back (fm);
                split (fa, fm, a, m, depth + 1);
                split (fm, fb, m, c, depth + 1);
            };
            split (0.0, 1.0, from, to, 0);
            std::sort (cuts.begin(), cuts.end());
            for (size_t i = 1; i < cuts.size(); ++i)
                add (b.rtime + len * cuts[i], i + 1 == cuts.size() ? to : at (cuts[i]), prevSize + (size - prevSize) * cuts[i]);
        }
        return l;
    }

    //==============================================================================
    /** A lane's points as the engine holds them. */
    inline std::vector<Point> pointsOf (te::AutomatableParameter& p)
    {
        std::vector<Point> r;
        auto& c = p.getCurve();
        for (int i = 0; i < c.getNumPoints(); ++i) r.push_back ({ c.getPointTime (i).inSeconds(), c.getPointValue (i) });
        return r;
    }

    inline bool hasLanes (engine::ObjectPlugin& obj)
    {
        return obj.xParam != nullptr && (obj.xParam->hasAutomationPoints() || obj.yParam->hasAutomationPoints() || obj.zParam->hasAutomationPoints());
    }

    /** Writes the lanes onto the Object plug-in, replacing its X, Y, Z and Size points. */
    inline void write (engine::ObjectPlugin& obj, const Lanes& l, juce::UndoManager* um)
    {
        if (obj.xParam == nullptr) return;
        auto put = [um] (te::AutomatableParameter& p, const std::vector<Point>& pts)
        {
            auto& c = p.getCurve();
            c.clear (um);
            for (auto& q : pts) c.addPoint (te::TimePosition::fromSeconds (q.t), q.v, 0.0f, um);
        };
        put (*obj.xParam, l.x);
        put (*obj.yParam, l.y);
        put (*obj.zParam, l.z);
        put (*obj.sizeParam, l.size);
    }

    /** Whether the plug-in's lanes are still those the blocks give (an imported object nobody has moved since). */
    inline bool lanesAre (engine::ObjectPlugin& obj, const Lanes& l)
    {
        auto same = [] (const std::vector<Point>& a, const std::vector<Point>& b)
        {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i)
                if (std::abs (a[i].t - b[i].t) > 1e-9 || std::abs (a[i].v - b[i].v) > 1e-6f) return false;
            return true;
        };
        return same (pointsOf (*obj.xParam), l.x) && same (pointsOf (*obj.yParam), l.y) && same (pointsOf (*obj.zParam), l.z)
               && same (pointsOf (*obj.sizeParam), l.size);
    }

    //==============================================================================
    /** The lanes back as blocks, one per segment between points. `base` gives each block what the lanes don't hold
        (gain, extent, zones...): `kept` (the object's own blocks, if any) at the block's time, else the object's
        metadata. `rate`: a block one sample long carries a step that a ramp follows. */
    inline std::vector<Block> toBlocks (engine::ObjectPlugin& obj, const ObjectMeta& base, const std::vector<Block>& kept, double rate)
    {
        std::vector<Block> out;
        if (obj.xParam == nullptr) return out;
        const bool cartesian = base.position.cartesian;
        auto lane = [] (te::AutomatableParameter& p) { return engine::CurveCopy::of (p); };   // a curved segment sampled every 5 ms
        const auto cx = lane (*obj.xParam), cy = lane (*obj.yParam), cz = lane (*obj.zParam), cs = lane (*obj.sizeParam);
        const bool withSize = ! cs.empty();

        // every time a lane has a point; for each, the value just before it and from it on
        std::vector<double> times;
        for (auto* c : { &cx, &cy, &cz, &cs }) times.insert (times.end(), c->t.begin(), c->t.end());
        std::sort (times.begin(), times.end());
        times.erase (std::unique (times.begin(), times.end()), times.end());
        auto valueOf = [] (const engine::CurveCopy& c, te::AutomatableParameter& p, double t, bool before) -> double
        {
            if (c.empty()) return p.getCurrentValue();
            const auto first = std::lower_bound (c.t.begin(), c.t.end(), t);
            if (first != c.t.end() && *first == t)
            {
                if (before) return c.v[(size_t) (first - c.t.begin())];
                auto last = std::upper_bound (c.t.begin(), c.t.end(), t);
                return c.v[(size_t) (last - c.t.begin()) - 1];
            }
            return c.valueAt (t);
        };
        struct State { Xyz v; double size = 0; };
        auto stateAt = [&] (double t, bool before) -> State
        {
            return { { valueOf (cx, *obj.xParam, t, before), valueOf (cy, *obj.yParam, t, before), valueOf (cz, *obj.zParam, t, before) },
                     withSize ? valueOf (cs, *obj.sizeParam, t, before) : 0.0 };
        };
        auto same = [] (const State& a, const State& b) { return a.v.x == b.v.x && a.v.y == b.v.y && a.v.z == b.v.z && a.size == b.size; };
        auto metaAt = [&] (double t)
        {
            if (kept.empty()) return base;
            size_t k = 0;
            for (size_t i = 0; i < kept.size(); ++i) if (kept[i].rtime <= t + 1e-12) k = i;
            return kept[k].meta;
        };
        auto block = [&] (double rtime, double duration, const State& s, bool jump, double len)
        {
            Block b;
            b.rtime = rtime;
            b.duration = duration;
            b.meta = metaAt (rtime);
            b.meta.position = fromXyz (s.v, cartesian);
            if (withSize) setSize (b.meta, s.size);
            b.jump = jump;
            b.interpolationLength = jump ? len : 0.0;
            // a polar object's azimuth goes the short way, as the lanes do: a segment across the back is written past
            // +/-180 degrees (the ADM interpolates azimuth as a number, so it would otherwise go round the front)
            if (! cartesian && ! out.empty())
            {
                const double prev = out.back().meta.position.azimuth, az = b.meta.position.azimuth;
                if (std::abs (az - prev) > 180.0) b.meta.position.azimuth = az + (prev > az ? 360.0 : -360.0);
            }
            out.push_back (b);
        };

        if (times.empty())
        {
            block (0.0, 0.0, stateAt (0.0, false), false, 0.0);
            return out;
        }
        const double step = 1.0 / std::max (1.0, rate);
        size_t first = 0;
        if (times.front() > 0)
            block (0.0, times.front(), stateAt (times.front(), true), false, 0.0);           // still at the first point's value until it
        else
        {
            // the lanes start at 0: the first block stays there, or is one sample long before a move
            const auto from = stateAt (0.0, false);
            if (times.size() == 1) { block (0.0, 0.0, from, false, 0.0); return out; }
            const double next = times[1];
            const auto to = stateAt (next, true);
            if (same (from, to)) block (0.0, next, from, false, 0.0);
            else { block (0.0, step, from, false, 0.0); block (step, next - step, to, true, next - step); }
            first = 1;
        }
        for (size_t i = first; i < times.size(); ++i)
        {
            const double t = times[i];
            const auto before = stateAt (t, true), from = stateAt (t, false);
            const bool stepHere = ! same (before, from);
            if (i + 1 == times.size())
            {
                if (stepHere) block (t, 0.0, from, true, 0.0);                 // the last step, then still
                break;
            }
            const double next = times[i + 1], length = next - t;
            const auto to = stateAt (next, true);
            if (stepHere)
            {
                if (same (from, to)) { block (t, length, from, true, 0.0); continue; }     // a step, then still
                block (t, step, from, true, 0.0);                                         // a step, then a move
                block (t + step, length - step, to, true, length - step);
                continue;
            }
            block (t, length, to, true, length);                                          // a move over the whole segment
        }
        return out;
    }

    //==============================================================================
    /** An object's kept blocks (TKADMMOTION), if it has them. */
    inline std::vector<Block> keptBlocks (const juce::ValueTree& objectNode, const juce::Identifier& motionType)
    {
        std::vector<Block> r;
        const auto motion = objectNode.getChildWithName (motionType);
        for (const auto& mb : motion)
        {
            Block b;
            b.rtime = mb["rtime"]; b.duration = mb["duration"];
            b.jump = mb["jump"]; b.interpolationLength = mb["interpolationLength"];
            b.meta = scene::readMeta (mb);
            r.push_back (b);
        }
        return r;
    }
}
