#pragma once

#include <JuceHeader.h>
#include <map>
#include <set>
#include "Routing.h"

namespace te = tracktion;

/*  Group tracks (Ableton Live's Group Tracks, Logic's summing stacks).

    A group is an audio track of its own, drawn above its members: the members' outputs go into it,
    so it is their summing bus with a fader, pan, plug-ins and sends of its own. It holds no clips;
    on the timeline it shows its members' clips in outline, and it folds to hide them. Groups nest.

    Members carry the group's id and sit together right under it. Moving the group moves them along;
    a track dragged in among the members joins, one dragged out leaves. Ungrouping sends the members
    to where the group was going and removes the group track (and its plug-ins, as in Live).

    A basic folder (Pro Tools' basic folder, build 50) is the same kind of track marked tkBasicFolder: it
    holds, nests and folds tracks in the Edit window, but it sums nothing. Its tracks keep their own outputs
    (or play into the nearest routing folder above it); it is not processed, and the Mixer gives it no strip.
    Its mute and solo act on the tracks inside it. */

namespace tonkori::groups
{
    inline const juce::Identifier groupProp ("tkGroupTrack"), memberProp ("tkGroupId"), foldProp ("tkFolded");

    inline bool isGroup (const te::Track& t)        { return (bool) t.state.getProperty (groupProp, false); }

    // Build 50, row 13: a basic folder (Pro Tools) groups and folds tracks without summing them: its members keep
    // their outputs (or play into the nearest routing folder above it), and it passes no audio and costs none.
    inline const juce::Identifier basicProp ("tkBasicFolder");
    inline bool isBasic (const te::Track& t)        { return isGroup (t) && (bool) t.state.getProperty (basicProp, false); }
    inline juce::String groupIdOf (const te::Track& t) { return t.state.getProperty (memberProp).toString(); }
    inline bool isFolded (const te::Track& t)       { return (bool) t.state.getProperty (foldProp, false); }

    inline te::AudioTrack* groupOf (const te::AudioTrack& t)
    {
        const auto& id = t.state.getProperty (memberProp);
        if (id.isVoid() || id.toString().isEmpty()) return nullptr;
        // the engine's id index, not a walk over every track: sessions hold thousands of folders (build 50)
        auto* g = dynamic_cast<te::AudioTrack*> (t.edit.trackCache.findItem (te::EditItemID::fromVar (id)));
        return g != nullptr && isGroup (*g) ? g : nullptr;
    }

    /** How many groups the track is inside (0 = top level). */
    inline int depthOf (const te::AudioTrack& t)
    {
        int d = 0;
        for (auto* g = groupOf (t); g != nullptr && d < 32; g = groupOf (*g)) ++d;
        return d;
    }

    inline bool isInside (const te::AudioTrack& t, const te::AudioTrack& group)
    {
        int guard = 0;
        for (auto* g = groupOf (t); g != nullptr && guard++ < 32; g = groupOf (*g))
            if (g == &group) return true;
        return false;
    }

    /** The group's members, nested ones included, in track order. */
    inline juce::Array<te::AudioTrack*> membersOf (const te::AudioTrack& group, bool nested = true)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (group.edit))
            if (t != &group && (nested ? isInside (*t, group) : groupOf (*t) == &group)) r.add (t);
        return r;
    }

    // Build 50, row 12: tracks hidden from the Edit and Mixer windows (they still play and record), and tracks
    // pinned to the top of the Edit window (they stay there while the rest scrolls). Saved with the session.
    inline const juce::Identifier hiddenProp ("tkHidden"), pinnedProp ("tkPinned");
    inline bool isHidden (const te::Track& t) { return (bool) t.state.getProperty (hiddenProp, false); }
    inline bool isPinned (const te::Track& t) { return (bool) t.state.getProperty (pinnedProp, false); }
    inline void setHidden (te::Track& t, bool h, juce::UndoManager* um) { if (h) t.state.setProperty (hiddenProp, true, um); else t.state.removeProperty (hiddenProp, um); }
    inline void setPinned (te::Track& t, bool p, juce::UndoManager* um) { if (p) t.state.setProperty (pinnedProp, true, um); else t.state.removeProperty (pinnedProp, um); }

    /** Tracks to draw: those not hidden, and not inside a folded group. */
    inline juce::Array<te::AudioTrack*> visibleTracks (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (e))
        {
            bool hidden = isHidden (*t);
            int guard = 0;
            for (auto* g = groupOf (*t); g != nullptr && guard++ < 32; g = groupOf (*g))
                hidden = hidden || isFolded (*g);
            if (! hidden) r.add (t);
        }
        return r;
    }

    /** Strips the Mixer draws: no basic folder (it carries no audio), and a basic folder's fold is the Edit
        window's tidying only, so its tracks keep their strips; hidden tracks and routing-folder folds as above. */
    inline juce::Array<te::AudioTrack*> mixerTracks (te::Edit& e)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* t : te::getAudioTracks (e))
        {
            if (isBasic (*t)) continue;
            bool hidden = isHidden (*t);
            int guard = 0;
            for (auto* g = groupOf (*t); g != nullptr && guard++ < 32; g = groupOf (*g))
                hidden = hidden || (isFolded (*g) && ! isBasic (*g));
            if (! hidden) r.add (t);
        }
        return r;
    }

    /** What a basic folder's mute and solo act on: everything inside it that carries audio (not the folders). */
    inline juce::Array<te::AudioTrack*> folderAudio (te::AudioTrack& folder)
    {
        juce::Array<te::AudioTrack*> r;
        for (auto* m : membersOf (folder, true)) if (! isBasic (*m)) r.add (m);
        return r;
    }

    inline void setFolded (te::AudioTrack& group, bool folded)
    {
        if (isGroup (group)) group.state.setProperty (foldProp, folded, nullptr);
    }

    /** A drag's drop slot among the shown tracks (a folded group's members are not shown) as an index among all
        the audio tracks, for trackorder::moveToIndex. */
    inline int indexForDrop (te::Edit& edit, te::AudioTrack& dragged, int slot)
    {
        auto shown = visibleTracks (edit);
        auto all = te::getAudioTracks (edit);
        if (shown.isEmpty()) return 0;
        slot = juce::jlimit (0, shown.size() - 1, slot);
        const int target = all.indexOf (shown[slot]);
        const int current = all.indexOf (&dragged);
        // moving down past a folded group lands after its hidden members
        return target > current ? target + (isFolded (*shown[slot]) ? membersOf (*shown[slot]).size() : 0) : target;
    }

    //==============================================================================
    /** Keeps each group's members together right under it, in their present order (after any move). */
    inline void tidy (te::Edit& edit)
    {
        // members whose group is gone are members of nothing
        for (auto* t : te::getAudioTracks (edit))
            if (groupIdOf (*t).isNotEmpty() && groupOf (*t) == nullptr) t->state.removeProperty (memberProp, &edit.getUndoManager());

        // rebuild the order: each track, then (if a group) its direct members, recursively
        // one pass for every group's direct members, so thousands of folders tidy in linear time
        const auto order = te::getAudioTracks (edit);
        std::map<te::AudioTrack*, juce::Array<te::AudioTrack*>> children;
        for (auto* t : order) if (auto* g = groupOf (*t)) children[g].add (t);
        juce::Array<te::AudioTrack*> wanted;
        std::set<te::AudioTrack*> placed;
        std::function<void (te::AudioTrack&)> place = [&] (te::AudioTrack& t)
        {
            if (! placed.insert (&t).second) return;
            wanted.add (&t);
            if (auto it = children.find (&t); it != children.end())
                for (auto* m : it->second) place (*m);
        };
        for (auto* t : order)
            if (groupOf (*t) == nullptr) place (*t);

        auto now = order;
        for (int i = 0; i < wanted.size(); ++i)
        {
            if (now[i] == wanted[i]) continue;
            now = te::getAudioTracks (edit);
            if (now.indexOf (wanted[i]) == i) continue;
            te::Track* preceding = i > 0 ? wanted[i - 1] : nullptr;
            if (preceding == nullptr)
            {
                auto all = te::getAllTracks (edit);
                const int firstAt = all.indexOf (now.getFirst());
                preceding = firstAt > 0 ? all[firstAt - 1] : nullptr;
            }
            edit.moveTrack (wanted[i], te::TrackInsertPoint (wanted[i]->getParentTrack(), preceding));
            now = te::getAudioTracks (edit);
        }
    }

    /** Puts a track into a group: its output into the group, and it moves under the group's members. */
    /** Where a member of `group` plays: the group itself if it sums (a routing folder), else the nearest routing
        folder above it; nothing when there is none (a basic folder's members keep their own outputs). */
    inline te::AudioTrack* routingTargetOf (te::AudioTrack& group)
    {
        int guard = 0;
        for (auto* g = &group; g != nullptr && guard++ < 64; g = groupOf (*g))
            if (! isBasic (*g)) return g;
        return nullptr;
    }

    inline void join (te::AudioTrack& t, te::AudioTrack& group)
    {
        if (&t == &group || isInside (group, t)) return;      // never a group into itself
        t.state.setProperty (memberProp, group.itemID.toString(), &t.edit.getUndoManager());
        if (auto* target = routingTargetOf (group)) t.getOutput().setOutputToTrack (target);
    }

    /** Takes a track out of its group (ungrouping): its output goes where the group's went, and if the group was
        itself inside a group, the track stays a member there. */
    inline void leave (te::AudioTrack& t)
    {
        auto* g = groupOf (t);
        t.state.removeProperty (memberProp, &t.edit.getUndoManager());
        if (g == nullptr) return;
        if (isBasic (*g))
        {
            // its output never went to the folder: it stays, in whatever folder holds this one
            if (auto* outer = groupOf (*g)) join (t, *outer);
            return;
        }
        auto& o = t.getOutput();
        if (auto* d = g->getOutput().getDestinationTrack()) o.setOutputToTrack (d);
        else if (g->getOutput().usesDefaultAudioOut()) o.setOutputToDefaultDevice (false);
        else o.setOutputToDeviceID (g->getOutput().getOutputName());
        if (auto* outer = groupOf (*g)) join (t, *outer);
    }

    inline juce::String nextName (te::Edit& e)
    {
        int n = 1;
        for (auto* t : te::getAudioTracks (e))
            if (isGroup (*t)) ++n;
        return n == 1 ? juce::String ("Group") : "Group " + juce::String (n);
    }

    /** Groups the tracks (Cmd-G): a new group track above the first of them, the tracks under it in their order.
        Returns the group, or nothing when no track was given. */
    inline te::AudioTrack* group (te::Edit& edit, juce::Array<te::AudioTrack*> tracks, bool routing = true);

    /** A new empty folder at the end (or under `after`), basic or routing. */
    inline te::AudioTrack* emptyFolder (te::Edit& edit, bool routing, te::Track* after = nullptr)
    {
        if (after == nullptr) after = te::getAllTracks (edit).getLast();
        auto g = edit.insertNewAudioTrack (te::TrackInsertPoint (nullptr, after), nullptr);
        if (g == nullptr) return nullptr;
        g->setName ((routing ? juce::String ("Group ") : juce::String ("Folder ")) + juce::String (te::getAudioTracks (edit).size()));
        g->state.setProperty (groupProp, true, nullptr);
        if (! routing) { g->state.setProperty (basicProp, true, nullptr); g->setProcessing (false); }
        return g.get();
    }

    inline te::AudioTrack* group (te::Edit& edit, juce::Array<te::AudioTrack*> tracks, bool routing)
    {
        // keep the session's order, and drop tracks already inside another chosen group (they come along)
        auto all = te::getAudioTracks (edit);
        std::sort (tracks.begin(), tracks.end(), [&] (te::AudioTrack* a, te::AudioTrack* b) { return all.indexOf (a) < all.indexOf (b); });
        juce::Array<te::AudioTrack*> top;
        for (auto* t : tracks)
        {
            bool covered = false;
            for (auto* o : tracks) covered = covered || (o != t && isGroup (*o) && isInside (*t, *o));
            if (! covered) top.addIfNotAlreadyThere (t);
        }
        if (top.isEmpty()) return nullptr;

        auto* first = top.getFirst();
        auto* outer = groupOf (*first);                 // a group made inside a group stays inside it
        const int at = all.indexOf (first);
        te::Track* preceding = at > 0 ? all[at - 1] : nullptr;
        if (preceding == nullptr)
        {
            auto every = te::getAllTracks (edit);
            const int firstAt = every.indexOf (first);
            preceding = firstAt > 0 ? every[firstAt - 1] : nullptr;
        }
        auto g = edit.insertNewAudioTrack (te::TrackInsertPoint (first->getParentTrack(), preceding), nullptr);
        if (g == nullptr) return nullptr;
        g->setName (routing ? nextName (edit) : "Folder " + juce::String (nextName (edit).getTrailingIntValue() > 0 ? nextName (edit).getTrailingIntValue() : 1));
        g->state.setProperty (groupProp, true, nullptr);
        if (! routing) { g->state.setProperty (basicProp, true, nullptr); g->setProcessing (false); }   // it carries no audio
        g->setColour (first->getColour());
        g->state.setProperty ("tkColourSlot", first->state.getProperty ("tkColourSlot", -1), nullptr);

        // the group goes where the first track went; the tracks go into the group
        auto& go = g->getOutput();
        if (auto* d = first->getOutput().getDestinationTrack(); d != nullptr && d != g.get()) go.setOutputToTrack (d);
        else go.setOutputToDefaultDevice (false);
        if (outer != nullptr) join (*g, *outer);
        for (auto* t : top) join (*t, *g);
        tidy (edit);
        return g.get();
    }

    /** Ungroups (Cmd-Shift-G): the members go where the group went, and the group track is removed. */
    inline void ungroup (te::AudioTrack& group)
    {
        if (! isGroup (group)) return;
        auto& edit = group.edit;
        for (auto* m : membersOf (group, false)) leave (*m);
        // anything still sending its output into the group goes to the group's destination
        for (auto* t : te::getAudioTracks (edit))
            if (t != &group && t->getOutput().getDestinationTrack() == &group)
            {
                if (auto* d = group.getOutput().getDestinationTrack()) t->getOutput().setOutputToTrack (d);
                else t->getOutput().setOutputToDefaultDevice (false);
            }
        edit.deleteTrack (&group);
        tidy (edit);
    }

    /** After a track was dragged to a new place (the timeline or the mixer): a group brings its members along;
        a track dropped in among a group's members joins it; a member dropped outside its group leaves. */
    inline void afterMove (te::Edit& edit, te::AudioTrack& moved)
    {
        auto tracks = te::getAudioTracks (edit);
        const int i = tracks.indexOf (&moved);
        if (i < 0) return;
        auto* prev = i > 0 ? tracks[i - 1] : nullptr;
        auto* next = i + 1 < tracks.size() ? tracks[i + 1] : nullptr;

        // the group it now lies in: right under a group header, or between two members of the same group
        te::AudioTrack* landedIn = nullptr;
        if (prev != nullptr && isGroup (*prev) && ! isInside (*prev, moved) && prev != &moved) landedIn = prev;
        else if (prev != nullptr && next != nullptr)
            for (auto* g = groupOf (*prev); g != nullptr && landedIn == nullptr; g = groupOf (*g))
                if (isInside (*next, *g) && g != &moved && ! isInside (*g, moved)) landedIn = g;
        // a member that stays at the end of its own group keeps its place
        if (landedIn == nullptr && prev != nullptr)
            if (auto* own = groupOf (moved); own != nullptr && (prev == own || isInside (*prev, *own))) landedIn = own;

        if (landedIn != groupOf (moved))
        {
            // dragged out of every group: to the master, as a new top-level track would
            moved.state.removeProperty (memberProp, &edit.getUndoManager());
            if (landedIn != nullptr) join (moved, *landedIn);
            else moved.getOutput().setOutputToDefaultDevice (false);
        }
        tidy (edit);
    }
}
