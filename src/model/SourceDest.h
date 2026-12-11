#pragma once

#include <JuceHeader.h>
#include "Takes.h"
#include "Crossfade.h"
#include "Stretch.h"
#include "ClipGroups.h"

namespace te = tracktion;

/*  Source-destination editing (Pyramix, also called 3- and 4-point editing).

    The engineer marks Source In / Out on the takes (source tracks) and Destination In / Out on
    the master (destination tracks), often while listening. The edit then copies the source
    range onto the destination with crossfades at both edit points:

      2-point   Source In + Destination In: the source to the end of its material.
      3-point   any three points; the fourth follows from the other range's length
                (Source In, Source Out, Dest Out is "backtimed": the edit ends at Dest Out).
      4-point   all four; when the lengths differ the source is fitted to the destination
                (time-stretched, Rubber Band R3), as "fit to fill".

    Overwrite replaces the destination range; Insert opens room for it and pushes later material.
    Source track n goes to destination track n. After the edit Destination In moves to the end
    of the edit, so a master can be assembled take by take. */

namespace tonkori::srcdest
{
    struct Points
    {
        std::optional<double> srcIn, srcOut, dstIn, dstOut;
        juce::Array<te::EditItemID> srcTracks, dstTracks;
        juce::Array<int> srcLanes;      // the take layout (Build 52): the source's lane on each source track; empty: the main lanes

        int laneOf (int i) const { return i < srcLanes.size() ? srcLanes[i] : 0; }
        int count() const { return (int) srcIn.has_value() + (int) srcOut.has_value() + (int) dstIn.has_value() + (int) dstOut.has_value(); }
        void clear() { *this = {}; }
    };

    enum class Mode { overwrite, insert };

    struct Plan
    {
        double srcIn = 0, srcOut = 0, dstIn = 0, dstOut = 0;
        double stretch = 1.0;           // destination length / source length (4-point fit)
        juce::String kind, error;
        bool ok = false;
    };

    inline te::AudioTrack* trackFor (te::Edit& e, te::EditItemID id)
    {
        return dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, id));
    }

    /** End of the source material on the source tracks (for 2-point edits). */
    inline double sourceEnd (te::Edit& e, const Points& p)
    {
        double end = 0;
        for (int i = 0; i < p.srcTracks.size(); ++i)
            if (auto* t = trackFor (e, p.srcTracks[i]))
                for (auto* c : tonkori::takes::clipsOnLane (*t, p.laneOf (i)))
                    end = juce::jmax (end, c->getPosition().getEnd().inSeconds());
        return end;
    }

    inline Plan resolve (te::Edit& e, const Points& p)
    {
        Plan r;
        const bool si = p.srcIn.has_value(), so = p.srcOut.has_value(), di = p.dstIn.has_value(), dout = p.dstOut.has_value();
        if (p.srcTracks.isEmpty())                     { r.error = "Set Source In with the source track(s) selected"; return r; }
        if (p.dstTracks.isEmpty())                     { r.error = "Set Destination In or Out with the destination track(s) selected"; return r; }
        if (p.srcTracks.size() != p.dstTracks.size())  { r.error = juce::String (p.srcTracks.size()) + " source track(s) but " + juce::String (p.dstTracks.size()) + " destination track(s)"; return r; }

        if (si && so && di && dout)
        {
            r = { *p.srcIn, *p.srcOut, *p.dstIn, *p.dstOut };
            const double sl = r.srcOut - r.srcIn, dl = r.dstOut - r.dstIn;
            r.stretch = std::abs (sl - dl) < 0.0005 ? 1.0 : dl / sl;
            r.kind = r.stretch == 1.0 ? "4-point" : "4-point fit (" + juce::String (r.stretch * 100.0, 1) + " %)";
        }
        else if (si && so && di)   { r = { *p.srcIn, *p.srcOut, *p.dstIn, *p.dstIn + (*p.srcOut - *p.srcIn) }; r.kind = "3-point"; }
        else if (si && so && dout) { r = { *p.srcIn, *p.srcOut, *p.dstOut - (*p.srcOut - *p.srcIn), *p.dstOut }; r.kind = "3-point backtimed"; }
        else if (si && di && dout) { r = { *p.srcIn, *p.srcIn + (*p.dstOut - *p.dstIn), *p.dstIn, *p.dstOut }; r.kind = "3-point"; }
        else if (so && di && dout) { r = { *p.srcOut - (*p.dstOut - *p.dstIn), *p.srcOut, *p.dstIn, *p.dstOut }; r.kind = "3-point backtimed"; }
        else if (si && di && p.count() == 2)
        {
            const double end = sourceEnd (e, p);
            r = { *p.srcIn, end, *p.dstIn, *p.dstIn + (end - *p.srcIn) };
            r.kind = "2-point";
        }
        else { r.error = "Mark Source In and Destination In at least (2-point), or three or four points"; return r; }

        if (r.srcOut - r.srcIn < 0.001 || r.dstOut - r.dstIn < 0.001) { r.error = "In must come before Out"; return r; }
        if (r.srcIn < 0 || r.dstIn < 0) { r.error = "The edit would start before the session start"; return r; }
        r.ok = true;
        return r;
    }

    /** Main-lane clip on t ending at time t0 (within a sample or two). */
    inline te::AudioClipBase* clipEndingAt (te::AudioTrack& t, double t0)
    {
        for (auto* c : tonkori::takes::clipsOnLane (t, 0))
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && std::abs (a->getPosition().getEnd().inSeconds() - t0) < 1e-4) return a;
        return nullptr;
    }

    inline te::AudioClipBase* clipStartingAt (te::AudioTrack& t, double t0)
    {
        for (auto* c : tonkori::takes::clipsOnLane (t, 0))
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && std::abs (a->getPosition().getStart().inSeconds() - t0) < 1e-4) return a;
        return nullptr;
    }

    /** Performs the edit as one undo step. Returns the plan used (error set on failure). */
    inline Plan perform (te::Edit& e, Points& p, Mode mode, double xfadeSeconds)
    {
        auto plan = resolve (e, p);
        if (! plan.ok) return plan;

        e.getUndoManager().beginNewTransaction ("Source-destination edit (" + plan.kind + ")");
        const auto srcRange = te::TimeRange (te::TimePosition::fromSeconds (plan.srcIn), te::TimePosition::fromSeconds (plan.srcOut));
        const double dstLen = plan.dstOut - plan.dstIn;

        for (int i = 0; i < p.srcTracks.size(); ++i)
        {
            auto* src = trackFor (e, p.srcTracks[i]);
            auto* dst = trackFor (e, p.dstTracks[i]);
            if (src == nullptr || dst == nullptr) continue;

            // 1. copies of the source range, made first (source and destination may be one track)
            juce::Array<te::Clip*> sources, copies;
            for (auto* c : tonkori::takes::clipsOnLane (*src, p.laneOf (i)))
                if (c->getPosition().time.overlaps (srcRange)) sources.add (c);
            for (auto* c : sources)
            {
                auto copy = te::duplicateClip (*c);
                if (copy == nullptr) continue;
                const auto cr = copy->getPosition().time.getIntersectionWith (srcRange);
                if (cr.getStart() > copy->getPosition().getStart()) copy->setStart (cr.getStart(), true, false);
                if (cr.getEnd() < copy->getPosition().getEnd()) copy->setEnd (cr.getEnd(), true);
                tonkori::takes::setLane (*copy, 0);
                copies.add (copy.get());
            }

            // 2. room on the destination (the copies are left alone)
            const auto dstRange = te::TimeRange (te::TimePosition::fromSeconds (plan.dstIn), te::TimePosition::fromSeconds (plan.dstOut));
            if (mode == Mode::overwrite)
                tonkori::takes::clearMainLane (*dst, dstRange, copies);
            else
            {
                te::SelectableList split;
                for (auto* c : tonkori::takes::clipsOnLane (*dst, 0))
                    if (! copies.contains (c) && c->getPosition().time.contains (dstRange.getStart()) && c->getPosition().getStart() != dstRange.getStart())
                        split.add (c);
                if (! split.isEmpty()) te::splitClips (split, dstRange.getStart());
                for (auto* c : tonkori::takes::clipsOnLane (*dst, 0))
                    if (! copies.contains (c) && c->getPosition().getStart().inSeconds() >= plan.dstIn - 1e-6)
                        c->setStart (c->getPosition().getStart() + te::TimeDuration::fromSeconds (dstLen), false, true);
            }

            // 3. the copies into place
            for (auto* copy : copies)
            {
                const double rel = (copy->getPosition().getStart().inSeconds() - plan.srcIn) * plan.stretch;
                if (copy->getTrack() != dst) copy->moveTo (*dst);
                copy->setStart (te::TimePosition::fromSeconds (plan.dstIn + rel), false, true);
                if (plan.stretch != 1.0)
                    if (auto* ac = dynamic_cast<te::AudioClipBase*> (copy))
                    {
                        tonkori::stretch::setPercent (*ac, tonkori::stretch::getPercent (*ac) * plan.stretch);
                        ac->setStart (te::TimePosition::fromSeconds (plan.dstIn + rel), false, true);
                    }
            }

            // 4. crossfades at both edit points, centred on the splice
            if (xfadeSeconds > 0)
                for (double at : { plan.dstIn, plan.dstOut })
                    if (auto* a = clipEndingAt (*dst, at))
                        if (auto* b = clipStartingAt (*dst, at))
                        {
                            tonkori::xfade::Params prm;
                            prm.length = xfadeSeconds;
                            prm.align = 0.5;
                            prm.splice = at;
                            tonkori::xfade::apply ({ a, b }, prm);
                        }
        }

        // ready for the next edit: Destination In at the end of this one
        const double next = plan.dstOut;
        const auto dstTracks = p.dstTracks, srcTracks = p.srcTracks;
        const auto srcLanes = p.srcLanes;
        p.clear();
        p.dstIn = next;
        p.dstTracks = dstTracks;
        p.srcTracks = srcTracks;
        p.srcLanes = srcLanes;
        return plan;
    }

    //==============================================================================
    /** The take layout (Build 52, a view over groups of takes): the source a source point takes from the selected
        clips. Takes on take lanes are the source, each on its own track and lane; a take in a clip group brings every
        take of the group (the same take on every mic). Empty when no selected clip is a take. */
    struct TakeSource { juce::Array<te::EditItemID> tracks; juce::Array<int> lanes; };

    inline TakeSource takeSource (te::Edit& e, const juce::Array<te::Clip*>& selected)
    {
        TakeSource out;
        juce::Array<te::Clip*> all;
        for (auto* c : selected)
        {
            if (c == nullptr || ! tonkori::takes::isTake (*c)) continue;
            all.addIfNotAlreadyThere (c);
            if (const auto gid = tonkori::clipgroups::idOf (*c); gid.isNotEmpty())
                for (auto* m : tonkori::clipgroups::members (e, gid))
                    if (tonkori::takes::isTake (*m)) all.addIfNotAlreadyThere (m);
        }
        // in track order, one lane per track
        for (auto* t : te::getAudioTracks (e))
            for (auto* c : all)
                if (c->getTrack() == t && ! out.tracks.contains (t->itemID))
                {
                    out.tracks.add (t->itemID);
                    out.lanes.add (tonkori::takes::laneOf (*c));
                }
        return out;
    }
}
