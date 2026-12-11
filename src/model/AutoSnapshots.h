#pragma once

#include <JuceHeader.h>
#include "Automation.h"
#include "Library.h"

namespace te = tracktion;

/*  Build 51, row 6: automation snapshots and versions.

    A snapshot is every automation lane in the session at one moment: each lane that has points, by its track and
    its plug-in's parameter, with every point (time, value, curve). Snapshots are library items (kind
    automationSnapshot), so they carry the library's id, name, creation date and version and are kept inside the
    session; they are not copied to the shared folder, because they name this session's tracks.

    Recall makes the session's automation what the snapshot holds, compared by value: a lane in the snapshot gets
    its points back exactly; a lane that had no points then is cleared. Isolated lanes are left as they are. One
    Undo takes a recall back. */

namespace tonkori::autosnap
{
    inline const char* kind = "automationSnapshot";
    inline const juce::Identifier snapType ("AUTOSNAPSHOT"), laneType ("LANE"), pointType ("P"),
                                  ownerProp ("owner"), keyProp ("key"), tProp ("t"), vProp ("v"), cProp ("c"), atProp ("at");

    /** The lane's owner: its track, or the master for the master's fader and plug-ins. */
    inline juce::String ownerOf (const te::AutomatableParameter& p)
    {
        if (auto* t = p.getTrack()) return t->itemID.toString();
        return "master";
    }

    inline juce::String idOf (const te::AutomatableParameter& p) { return ownerOf (p) + "|" + automation::keyOf (p); }

    /** Every lane a person automates: plug-in parameters (fader and pan included), not a VCA's hidden gain stage. */
    inline juce::Array<te::AutomatableParameter*> params (te::Edit& e)
    {
        juce::Array<te::AutomatableParameter*> r;
        for (auto* p : e.getAllAutomatableParams (true))
            if (p->getPlugin() != nullptr && automation::isOwn (*p)) r.add (p);
        return r;
    }

    struct Point { double t; float v, c; bool operator== (const Point& o) const { return t == o.t && v == o.v && c == o.c; } };

    inline std::vector<Point> pointsOf (te::AutomationCurve& c)
    {
        std::vector<Point> r;
        r.reserve ((size_t) c.getNumPoints());
        for (int i = 0; i < c.getNumPoints(); ++i) r.push_back ({ c.getPointTime (i).inSeconds(), c.getPointValue (i), c.getPointCurve (i) });
        return r;
    }

    inline std::vector<Point> pointsOf (const juce::ValueTree& lane)
    {
        std::vector<Point> r;
        r.reserve ((size_t) lane.getNumChildren());
        for (auto pt : lane) r.push_back ({ (double) pt[tProp], (float) (double) pt[vProp], (float) (double) pt[cProp] });
        return r;
    }

    /** Every lane with points, now. */
    inline juce::ValueTree payload (te::Edit& e)
    {
        juce::ValueTree snap (snapType);
        snap.setProperty (atProp, e.getTransport().getPosition().inSeconds(), nullptr);
        for (auto* p : params (e))
        {
            auto& c = p->getCurve();
            if (c.getNumPoints() == 0) continue;
            juce::ValueTree lane (laneType);
            lane.setProperty (ownerProp, ownerOf (*p), nullptr).setProperty (keyProp, automation::keyOf (*p), nullptr);
            for (auto& pt : pointsOf (c))
                lane.appendChild (juce::ValueTree (pointType, { { tProp, pt.t }, { vProp, (double) pt.v }, { cProp, (double) pt.c } }), nullptr);
            snap.appendChild (lane, nullptr);
        }
        return snap;
    }

    inline int lanesIn (const juce::ValueTree& snap) { return snap.getNumChildren(); }

    struct Result { int changed = 0, isolatedKept = 0, missing = 0; };

    /** What each lane would get from the snapshot (no points for a lane it does not hold). */
    template <typename Fn>
    inline Result visit (te::Edit& e, const juce::ValueTree& snap, Fn&& fn)
    {
        std::map<juce::String, juce::ValueTree> lanes;
        for (auto lane : snap) lanes[lane[ownerProp].toString() + "|" + lane[keyProp].toString()] = lane;
        Result r;
        for (auto* p : params (e))
        {
            const auto id = idOf (*p);
            auto it = lanes.find (id);
            const auto want = it != lanes.end() ? pointsOf (it->second) : std::vector<Point>();
            if (it != lanes.end()) lanes.erase (it);
            fn (*p, want, r);
        }
        r.missing = (int) lanes.size();          // lanes whose plug-in has gone since
        return r;
    }

    /** Is the session's automation what the snapshot holds, point for point? (Isolated lanes are not compared.) */
    inline bool matches (te::Edit& e, const juce::ValueTree& snap, juce::String* firstDifference = nullptr)
    {
        bool same = true;
        visit (e, snap, [&] (te::AutomatableParameter& p, const std::vector<Point>& want, Result&)
        {
            if (! same || automation::isolated (p)) return;
            if (pointsOf (p.getCurve()) != want)
            {
                same = false;
                if (firstDifference != nullptr) *firstDifference = automation::displayName (p);
            }
        });
        return same;
    }

    /** Puts the snapshot's automation back, lane by lane; isolated lanes are kept. Call inside an undo transaction. */
    inline Result recall (te::Edit& e, const juce::ValueTree& snap, juce::UndoManager* um)
    {
        return visit (e, snap, [um] (te::AutomatableParameter& p, const std::vector<Point>& want, Result& r)
        {
            auto& c = p.getCurve();
            if (pointsOf (c) == want) return;
            if (automation::isolated (p)) { ++r.isolatedKept; return; }
            c.clear (um);
            for (auto& pt : want) c.addPoint (te::TimePosition::fromSeconds (pt.t), pt.v, pt.c, um);
            ++r.changed;
        });
    }

    inline juce::ValueTree take (te::Edit& e, const juce::String& name, juce::UndoManager* um)
    {
        return library::add (e, kind, name, payload (e), um);
    }

    /** The versions list: every snapshot, newest first (the library keeps them in the order they were taken). */
    inline juce::Array<juce::ValueTree> versions (te::Edit& e)
    {
        auto v = library::items (e, kind);
        std::reverse (v.begin(), v.end());
        return v;
    }

    /** "Before the bridge  ·  Dec 10, 14:32" */
    inline juce::String label (const juce::ValueTree& item)
    {
        const auto when = juce::Time::fromISO8601 (item[library::createdProp].toString());
        return item[library::nameProp].toString() + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + when.formatted ("%b %d, %H:%M");
    }
}
