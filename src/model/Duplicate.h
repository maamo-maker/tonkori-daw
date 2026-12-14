#pragma once

#include <JuceHeader.h>
#include <map>
#include "Groups.h"
#include "Takes.h"
#include "ClipGroups.h"

namespace te = tracktion;

/*  Cmd-D, Duplicate, as Ableton Live does it (the owner's ask, 13 Dec).

    Tracks: each chosen track is copied with everything on it (clips, plug-ins and their settings, automation, fader,
    pan, mute, solo, colour, sends, routing, comments, height), as a block right after the last chosen track. The copy
    keeps the name. A group comes with all its members (nested ones too), and the copied members belong to, and play
    into, the copied group. A member on its own stays in its group.
    Clips: the copies go right after the selection's end, keeping their places relative to each other, and replace what
    lay under them on the main lane.
    Time: what lies inside the range on the chosen tracks (clips and automation) is copied right after it, replacing
    what was there. The clipboard is never touched.
    Call each inside one undo transaction. */

namespace tonkori::duplicate
{
    enum class What { none, tracks, time, clips };

    /** Which Cmd-D: the tracks when a track header or mixer strip was clicked last; else a time selection; else the
        clips; else a track that is selected on its own. */
    inline What choose (bool trackFocus, bool hasTracks, bool hasTime, bool hasClips)
    {
        if (trackFocus && hasTracks) return What::tracks;
        if (hasTime)                 return What::time;
        if (hasClips)                return What::clips;
        if (hasTracks)               return What::tracks;
        return What::none;
    }

    inline juce::String describe (What w, int n)
    {
        switch (w)
        {
            case What::tracks: return n == 1 ? juce::String ("Duplicate Track") : "Duplicate " + juce::String (n) + " Tracks";
            case What::clips:  return n == 1 ? juce::String ("Duplicate Clip")  : "Duplicate " + juce::String (n) + " Clips";
            case What::time:   return "Duplicate Time";
            case What::none:   break;
        }
        return "Duplicate";
    }

    /** The tracks a Cmd-D copies: the chosen ones and everything inside a chosen group, in session order. */
    inline juce::Array<te::AudioTrack*> block (te::Edit& edit, const juce::Array<te::AudioTrack*>& chosen)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (edit))
        {
            bool take = chosen.contains (t);
            for (auto* c : chosen)
                take = take || (c != nullptr && groups::isGroup (*c) && groups::isInside (*t, *c));
            if (take) r.add (t);
        }
        return r;
    }

    inline juce::Array<te::AudioTrack*> tracks (te::Edit& edit, juce::Array<te::AudioTrack*> chosen)
    {
        const auto toCopy = block (edit, chosen);
        juce::Array<te::AudioTrack*> made;
        if (toCopy.isEmpty()) return made;
        auto* um = &edit.getUndoManager();

        std::map<te::AudioTrack*, te::AudioTrack*> copyOf;
        auto* last = toCopy.getLast();
        te::Track* preceding = last;
        for (auto* t : toCopy)
        {
            auto copy = edit.copyTrack (t, te::TrackInsertPoint (last->getParentTrack(), preceding));
            if (auto* at = dynamic_cast<te::AudioTrack*> (copy.get()))
            {
                copyOf[t] = at;
                made.add (at);
                preceding = at;
            }
        }

        for (auto* t : toCopy)
        {
            auto it = copyOf.find (t);
            if (it == copyOf.end()) continue;
            auto* c = it->second;
            // inside a copied group: the copy belongs to the copied group, and plays into it
            if (auto* g = groups::groupOf (*t))
                if (auto gi = copyOf.find (g); gi != copyOf.end())
                    groups::join (*c, *gi->second);
            // any other output into a track that was copied too goes to its copy
            if (auto* d = t->getOutput().getDestinationTrack())
                if (auto di = copyOf.find (dynamic_cast<te::AudioTrack*> (d)); di != copyOf.end() && groups::groupOf (*t) == nullptr)
                    c->getOutput().setOutputToTrack (di->second);
            // its grouped clips form groups of their own, apart from the original's
            juce::Array<te::Clip*> clips;
            for (auto* cl : c->getClips()) clips.add (cl);
            clipgroups::regroup (clips, um);
        }

        groups::tidy (edit);
        return made;
    }

    inline te::TimeRange shifted (te::TimeRange r, te::TimeDuration by) { return { r.getStart() + by, r.getEnd() + by }; }

    inline juce::Array<te::Clip*> clips (juce::Array<te::Clip*> chosen)
    {
        chosen.removeAllInstancesOf (nullptr);
        juce::Array<te::Clip*> made;
        if (chosen.isEmpty()) return made;

        auto range = chosen.getFirst()->getPosition().time;
        for (auto* c : chosen) range = range.getUnionWith (c->getPosition().time);
        const auto len = range.getLength();
        auto* um = &chosen.getFirst()->edit.getUndoManager();

        // what lies where the copies land goes (clips never overlap on a main lane, as in Live)
        for (auto* c : chosen)
            if (auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack()); ct != nullptr && ! takes::isTake (*c))
                takes::clearMainLane (*ct, shifted (c->getPosition().time, len), chosen);

        for (auto* c : chosen)
            if (auto n = te::duplicateClip (*c))
            {
                n->setStart (c->getPosition().getStart() + len, false, true);
                made.add (n.get());
            }
        clipgroups::regroup (made, um);
        return made;
    }

    /** The track's automation inside `r`, copied to the span right after it, replacing what was there. Guard points
        keep the curve outside both spans as it was. */
    inline void copyAutomation (te::Track& t, te::TimeRange r)
    {
        auto* um = &t.edit.getUndoManager();
        const auto len = r.getLength();
        const auto d0 = r.getEnd(), d1 = r.getEnd() + len;
        for (auto* p : t.getAllAutomatableParams())
        {
            auto& curve = p->getCurve();
            if (curve.getNumPoints() == 0) continue;
            const float base = p->getCurrentBaseValue();
            const float atStart = curve.getValueAt (r.getStart(), base);
            const float atEnd   = curve.getValueAt (r.getEnd(), base);
            const float after   = curve.getValueAt (d1, base);
            auto points = curve.getPointsInRegion (te::TimeRange (r.getStart(), r.getEnd()));

            curve.removePointsInRegion (te::TimeRange (d0, d1), um);
            curve.addPoint (d0, atEnd, 0.0f, um);                 // the original span ends as it did
            curve.addPoint (d0, atStart, 0.0f, um);               // the copy starts as the original did
            for (auto& pt : points)
                curve.addPoint (te::toTime (pt.time, t.edit.tempoSequence) + len, pt.value, pt.curve, um);
            curve.addPoint (d1, atEnd, 0.0f, um);                 // the copy ends as the original did
            curve.addPoint (d1, after, 0.0f, um);                 // and what follows is as it was
        }
    }

    inline juce::Array<te::Clip*> time (juce::Array<te::Track*> trackList, te::TimeRange r)
    {
        juce::Array<te::Clip*> made;
        if (r.getLength() <= te::TimeDuration()) return made;
        const auto len = r.getLength();
        const te::TimeRange dest (r.getEnd(), r.getEnd() + len);
        juce::UndoManager* um = nullptr;

        for (auto* t : trackList)
        {
            if (t == nullptr) continue;
            um = &t->edit.getUndoManager();
            copyAutomation (*t, r);
            auto* ct = dynamic_cast<te::ClipTrack*> (t);
            if (ct == nullptr) continue;
            takes::clearMainLane (*ct, dest);

            juce::Array<te::Clip*> source;
            for (auto* c : takes::clipsOnLane (*ct, 0))
                if (c->getPosition().time.overlaps (r)) source.add (c);

            for (auto* c : source)
                if (auto n = te::duplicateClip (*c))
                {
                    const auto keep = c->getPosition().time.getIntersectionWith (r);
                    if (n->getPosition().getStart() < keep.getStart()) n->setStart (keep.getStart(), true, false);
                    if (n->getPosition().getEnd() > keep.getEnd())     n->setEnd (keep.getEnd(), true);
                    n->setStart (n->getPosition().getStart() + len, false, true);
                    made.add (n.get());
                }
        }
        if (um != nullptr) clipgroups::regroup (made, um);
        return made;
    }
}
