#pragma once

#include <JuceHeader.h>
#include <map>
#include "Library.h"

namespace te = tracktion;

/*  Build 51, row 2: clip groups (Pro Tools' clip groups), saved to and inserted from the library.

    Clips in a group carry the group's id (tkClipGroup; Tonkori's own, apart from the engine's folder-track
    collections). Selecting one selects the group, so moving, copying, nudging and deleting act on all of it.
    Splitting splits every clip of the group at that time, and the pieces after it become a group of their own.
    Copies (paste, duplicate, a copying drag) get a group of their own instead of joining the original.

    A group saved to the library keeps each clip with its offset in time from the group's start and in tracks
    from its first track; inserted at a time on a track, the clips land at the same offsets. */

namespace tonkori::clipgroups
{
    inline const juce::Identifier groupProp ("tkClipGroup"), trackOffsetProp ("tkTrackOffset"), timeOffsetProp ("tkTimeOffset");
    inline const char* libraryKind = "clipGroup";

    inline juce::String idOf (const te::Clip& c) { return c.state[groupProp].toString(); }

    /** Every clip in the group, in track then time order. */
    inline juce::Array<te::Clip*> members (te::Edit& e, const juce::String& id)
    {
        juce::Array<te::Clip*> r;
        if (id.isEmpty()) return r;
        for (auto* t : te::getClipTracks (e))
            for (auto* c : t->getClips())
                if (idOf (*c) == id) r.add (c);
        return r;
    }

    /** Puts the clips in one new group (two or more). Returns its id. */
    inline juce::String group (const juce::Array<te::Clip*>& clips, juce::UndoManager* um)
    {
        if (clips.size() < 2) return {};
        const auto id = juce::Uuid().toString();
        for (auto* c : clips) c->state.setProperty (groupProp, id, um);
        return id;
    }

    /** Takes the clips' whole groups apart. */
    inline void ungroup (te::Edit& e, const juce::Array<te::Clip*>& clips, juce::UndoManager* um)
    {
        juce::StringArray ids;
        for (auto* c : clips) if (idOf (*c).isNotEmpty()) ids.addIfNotAlreadyThere (idOf (*c));
        for (auto& id : ids) for (auto* c : members (e, id)) c->state.removeProperty (groupProp, um);
    }

    /** The other members of the selected clips' groups. */
    inline juce::Array<te::Selectable*> expand (te::Edit& e, const te::SelectableList& sel)
    {
        juce::Array<te::Selectable*> add;
        juce::StringArray seen;
        for (auto* c : sel.getItemsOfType<te::Clip>())
        {
            const auto id = idOf (*c);
            if (id.isEmpty() || seen.contains (id)) continue;
            seen.add (id);
            for (auto* m : members (e, id)) if (! sel.contains (m)) add.add (m);
        }
        return add;
    }

    /** Copies just made of grouped clips: each group among them becomes a new group of its own. */
    inline void regroup (const juce::Array<te::Clip*>& copies, juce::UndoManager* um)
    {
        std::map<juce::String, juce::String> fresh;
        for (auto* c : copies)
        {
            const auto id = idOf (*c);
            if (id.isEmpty()) continue;
            if (! fresh.count (id)) fresh[id] = juce::Uuid().toString();
            c->state.setProperty (groupProp, fresh[id], um);
        }
    }

    /** Splits the clips at `t`, with the rest of their groups: the pieces after `t` (and members wholly after it)
        become a group of their own. Returns what te::splitClips returns. */
    inline te::SelectableList split (te::Edit& e, te::SelectableList targets, te::TimePosition t, juce::UndoManager* um)
    {
        juce::StringArray ids;
        for (auto* c : targets.getItemsOfType<te::Clip>()) if (idOf (*c).isNotEmpty()) ids.addIfNotAlreadyThere (idOf (*c));
        for (auto& id : ids)
            for (auto* m : members (e, id))
                if (! targets.contains (m) && m->getPosition().time.contains (t) && m->getPosition().getStart() != t) targets.add (m);
        auto made = te::splitClips (targets, t);
        for (auto& id : ids)
        {
            const auto right = juce::Uuid().toString();
            for (auto* m : members (e, id))
                if (m->getPosition().getStart() >= t) m->state.setProperty (groupProp, right, um);
        }
        return made;
    }

    //==============================================================================
    /** The group as a library payload: each clip's state with its offsets from the group's start and first track. */
    inline juce::ValueTree toPayload (te::Edit& e, const juce::String& id)
    {
        juce::ValueTree p ("CLIPGROUP");
        auto ms = members (e, id);
        if (ms.isEmpty()) return p;
        auto tracks = te::getClipTracks (e);
        te::TimePosition start = ms.getFirst()->getPosition().getStart();
        int first = tracks.size();
        for (auto* c : ms)
        {
            start = std::min (start, c->getPosition().getStart());
            first = std::min (first, tracks.indexOf (dynamic_cast<te::ClipTrack*> (c->getTrack())));
        }
        for (auto* c : ms)
        {
            auto s = c->state.createCopy();
            s.setProperty (trackOffsetProp, tracks.indexOf (dynamic_cast<te::ClipTrack*> (c->getTrack())) - first, nullptr);
            s.setProperty (timeOffsetProp, (c->getPosition().getStart() - start).inSeconds(), nullptr);
            s.removeProperty (groupProp, nullptr);
            p.appendChild (s, nullptr);
        }
        return p;
    }

    /** Inserts a saved group at `at`, its first track at `firstTrack` (audio tracks are added below if needed):
        the clips keep their offsets and form a new group. Returns the clips made. */
    inline juce::Array<te::Clip*> insertPayload (te::Edit& e, const juce::ValueTree& payload, te::TimePosition at, te::AudioTrack& firstTrack, juce::UndoManager* um)
    {
        juce::Array<te::Clip*> made;
        auto audioTracks = te::getAudioTracks (e);
        const int base = audioTracks.indexOf (&firstTrack);
        if (base < 0) return made;
        int deepest = 0;
        for (auto c : payload) deepest = std::max (deepest, (int) c[trackOffsetProp]);
        if (base + deepest >= audioTracks.size()) e.ensureNumberOfAudioTracks (base + deepest + 1);
        audioTracks = te::getAudioTracks (e);
        const auto id = juce::Uuid().toString();
        for (auto c : payload)
        {
            auto* track = audioTracks[base + (int) c[trackOffsetProp]];
            if (track == nullptr) continue;
            auto s = c.createCopy();
            const double offset = (double) s[timeOffsetProp];
            s.removeProperty (trackOffsetProp, nullptr);
            s.removeProperty (timeOffsetProp, nullptr);
            te::EditItemID::remapIDs (s, nullptr, [&e] { return e.createNewItemID(); });
            s.setProperty (te::IDs::start, (at + te::TimeDuration::fromSeconds (offset)).inSeconds(), nullptr);
            s.setProperty (groupProp, id, nullptr);
            if (auto* clip = track->insertClipWithState (s)) made.add (clip);
        }
        juce::ignoreUnused (um);       // the inserts are steps of the edit's undo history themselves
        return made;
    }

    /** Saves the group to the session's library (one undo step's change). */
    inline juce::ValueTree saveToLibrary (te::Edit& e, const juce::String& id, const juce::String& name, juce::UndoManager* um)
    {
        if (members (e, id).isEmpty()) return {};
        return library::add (e, libraryKind, name, toPayload (e, id), um);
    }
}
