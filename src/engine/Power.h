#pragma once

#include <JuceHeader.h>
#include "../model/Routing.h"

namespace te = tracktion;

/*  Power: getting the most out of the Mac (and the interface) for playback, mixing and renders.

    - Buffer modes. Small buffers cost CPU; large ones cost monitoring latency. With monitoring in
      the interface (TotalMix FX on the MADIface), the DAW's latency stops mattering while you play,
      so the session can run the large Mixing buffer even while recording: the interface's DSP
      carries the monitoring, the Mac carries the plug-ins.
    - Freeze. A track's inserts are rendered once to a 32-bit float file and switched off; its sends,
      fader and pan stay live. Tonkori places the Freeze Point itself (Build 64, item 64.1): after the
      last insert before the track's first send, or its first rack that feeds another track. So no send,
      headphone mix, rack or bus output stops a freeze, and a send hears what it heard before. A track
      whose output is a bus is rendered as if it played alone, then plays into the bus as before.
      Freeze and Unfreeze are each one undo step. Editing a frozen track's clips unfreezes it.
      A bus freezes too (64.3): what feeds it is rendered with it (engine patch 0036), its tracks' sends to
      other buses still play, and changing anything that feeds it unfreezes it. When a frozen track's
      chain changes (a send moved in front of its plug-ins, a plug-in added or taken out before its Freeze
      Point), Tonkori re-freezes it with the Freeze Point placed anew, never the engine (patch 0037).
    - Each plug-in's share of the audio deadline, shown where it lives (slot, chip, Power window).
    - A larger read-ahead for audio files, from the Mac's memory. */

namespace tonkori::power
{
    //==============================================================================
    // Buffer modes
    struct Buffers { int tracking = 128, mixing = 1024; };

    /** The tracking and mixing sizes from what the device offers: tracking is the preferred size
        (or the nearest offered above it), mixing the largest offered up to the preferred one. */
    inline Buffers chooseBuffers (const juce::Array<int>& offered, int preferredTracking = 64, int preferredMixing = 2048)
    {
        Buffers b;
        if (offered.isEmpty()) return b;
        auto sorted = offered;
        sorted.sort();
        b.tracking = sorted.getLast();
        for (int s : sorted) if (s >= preferredTracking) { b.tracking = s; break; }
        b.mixing = sorted.getFirst();
        for (int s : sorted) if (s <= preferredMixing) b.mixing = s;
        if (b.mixing < b.tracking) b.mixing = b.tracking;
        return b;
    }

    inline juce::AudioIODevice* device (te::Engine& e) { return e.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

    inline int currentBuffer (te::Engine& e)
    {
        auto* d = device (e);
        return d != nullptr ? d->getCurrentBufferSizeSamples() : 0;
    }

    inline Buffers buffersFor (te::Engine& e, juce::PropertiesFile& props)
    {
        auto* d = device (e);
        return chooseBuffers (d != nullptr ? d->getAvailableBufferSizes() : juce::Array<int>(),
                              props.getIntValue ("tkBufferTracking", 64), props.getIntValue ("tkBufferMixing", 2048));
    }

    /** Asks the device for a buffer size (it restarts; playback carries on). An error text, or empty. */
    inline juce::String setBuffer (te::Engine& e, int size)
    {
        auto& dm = e.getDeviceManager().deviceManager;
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        dm.getAudioDeviceSetup (setup);
        if (setup.bufferSize == size) return {};
        setup.bufferSize = size;
        return dm.setAudioDeviceSetup (setup, true);
    }

    inline double latencyMs (int samples, double rate) { return rate > 0 ? 1000.0 * samples / rate : 0.0; }

    //==============================================================================
    // Read-ahead from memory
    /** Seconds of each audio file the engine keeps read ahead, for the Mac's memory: the engine's
        own 6 s up to 8 GB, more with more (a slow or external drive then stalls nothing). */
    inline int cacheSecondsFor (juce::int64 memoryMB)
    {
        if (memoryMB >= 32 * 1024) return 30;
        if (memoryMB >= 16 * 1024) return 15;
        return 6;
    }

    inline void applyReadAhead (te::Engine& e)
    {
        e.getAudioFileManager().cache.setCacheSizeSamples ((te::SampleCount) cacheSecondsFor (juce::SystemStats::getMemorySizeInMegabytes()) * 48000);
    }

    inline double readAheadSeconds (te::Engine& e) { return (double) e.getAudioFileManager().cache.getCacheSizeSamples() / 48000.0; }

    //==============================================================================
    // CPU
    inline bool isUserPlugin (te::Plugin* p)
    {
        return dynamic_cast<te::VolumeAndPanPlugin*> (p) == nullptr && dynamic_cast<te::LevelMeterPlugin*> (p) == nullptr
            && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr && dynamic_cast<te::AuxReturnPlugin*> (p) == nullptr
            && dynamic_cast<te::FreezePointPlugin*> (p) == nullptr;
    }

    /** The plug-in's share of the audio deadline, 0..1 (smoothed by the engine). */
    inline double cpuOf (const te::Plugin& p) { return p.getCpuUsage(); }

    inline double cpuOf (te::AudioTrack& t)
    {
        double sum = 0;
        for (auto* p : t.pluginList) if (isUserPlugin (p)) sum += p->getCpuUsage();
        return sum;
    }

    inline te::Plugin* heaviest (te::AudioTrack& t)
    {
        te::Plugin* best = nullptr;
        for (auto* p : t.pluginList)
            if (isUserPlugin (p) && (best == nullptr || p->getCpuUsage() > best->getCpuUsage())) best = p;
        return best;
    }

    /** "4.2 %" below 10 %, "54 %" above (juce::String with 0 decimals would print them all). */
    inline juce::String percent (double share)
    {
        return (share < 0.1 ? juce::String (share * 100.0, 1) : juce::String (juce::roundToInt (share * 100.0))) + " %";
    }

    //==============================================================================
    // Freeze
    inline bool isFrozen (const te::AudioTrack& t) { return t.isFrozen (te::Track::individualFreeze); }

    inline bool& freezingNow() { static bool b = false; return b; }

    /** A send, or a rack whose type also plays on another track: it feeds another track, so it stays live. */
    inline bool feedsAnotherTrack (te::AudioTrack& t, te::Plugin& p)
    {
        if (dynamic_cast<te::AuxSendPlugin*> (&p) != nullptr) return true;
        if (auto* ri = dynamic_cast<te::RackInstance*> (&p); ri != nullptr && ri->type != nullptr)
            for (auto* other : te::getRackInstancesInEditForType (*ri->type))
                if (auto* owner = other->getOwnerTrack(); owner != nullptr && owner != &t) return true;
        return false;
    }

    inline const juce::Identifier freezeWithProp ("tkFreezeWith");      // what a frozen bus was rendered with (engine patch 0036 reads it)
    inline const juce::Identifier frozenChainProp ("tkFrozenChain");    // the plug-ins in front of the Freeze Point when it froze
    inline const juce::Identifier freezeAgainProp ("tkFreezeAgain");    // a re-freeze was undone: freeze it again once the chain is back

    /** Every track whose sound reaches t, by a send to its return or by its output, and so on back (t not included). */
    inline juce::Array<te::AudioTrack*> feedersOf (te::AudioTrack& t)
    {
        juce::Array<te::AudioTrack*> result;
        juce::Array<te::AudioTrack*> todo { &t };
        const auto all = te::getAudioTracks (t.edit);
        for (int k = 0; k < todo.size(); ++k)
        {
            auto* into = todo[k];
            const int bus = routing::busNumberOf (*into);                    // (-1: no sends come to it)
            for (auto* f : all)
            {
                if (f == &t || f == into || result.contains (f)) continue;
                bool feeds = f->getOutput().getDestinationTrack() == into;
                if (! feeds && bus >= 0)
                    for (auto* p : f->pluginList)
                        if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p); s != nullptr && s->isEnabled() && s->busNumber.get() == bus)
                        { feeds = true; break; }
                if (feeds) { result.add (f); todo.add (f); }
            }
        }
        return result;
    }

    /** While it lives, whatever plays, sends or keys into some tracks is part of a render of them and is heard only through them:
        a stem, a commit or a measurement of a track that others go into is what comes out of that track. (The tracks'
        own outputs need nothing: a track rendered without the one it plays into is heard by itself, engine patch 0041.) */
    struct WithFeeders
    {
        explicit WithFeeders (juce::Array<te::Track*>& tracks)
        {
            std::set<te::Track*> in (tracks.begin(), tracks.end()), own (in);
            if (own.empty() || *own.begin() == nullptr) return;
            const routing::Graph graph ((*own.begin())->edit, false);
            for (auto* t : own)
                for (auto* f : graph.reaching (*t))
                    if (auto* at = dynamic_cast<te::AudioTrack*> (f); at != nullptr && in.insert (at).second) { tracks.add (at); feeders.add (at); }
            for (auto* f : feeders)
            {
                auto* dest = f->getOutput().getDestinationTrack();
                if (dest != nullptr && in.count (dest) > 0) continue;
                auto setting = f->state.getChildWithName (te::IDs::OUTPUTDEVICES).getChildWithName (te::IDs::DEVICE);
                if (! setting.isValid()) continue;
                kept.push_back ({ setting, setting.getProperty (te::IDs::name) });
                setting.setProperty (te::IDs::name, "(none)", nullptr);
            }
        }
        ~WithFeeders() { for (auto& k : kept) k.first.setProperty (te::IDs::name, k.second, nullptr); }

        juce::Array<te::AudioTrack*> feeders;
    private:
        std::vector<std::pair<juce::ValueTree, juce::var>> kept;
        JUCE_DECLARE_NON_COPYABLE (WithFeeders)
    };

    namespace detail
    {
        using Key = std::pair<const void*, juce::uint64>;

        /** Edits inside a track's clips (by the track's ID) and inside a plug-in (by the plug-in's ID), counted by
            FreezeGuard: what a frozen bus's fingerprint reads, so an edit upstream shows. */
        inline std::map<Key, int>& revisions()                      { static std::map<Key, int> m; return m; }
        inline int revisionOf (const te::Edit& e, te::EditItemID id) { const auto i = revisions().find ({ &e, id.getRawID() }); return i == revisions().end() ? 0 : i->second; }
        inline void bump (const te::Edit& e, te::EditItemID id)      { ++revisions()[{ &e, id.getRawID() }]; }

        /** What fed each frozen bus when it froze. */
        inline std::map<Key, juce::StringArray>& busBaselines()     { static std::map<Key, juce::StringArray> m; return m; }
        inline Key keyOf (const te::Track& t)                         { return { &t.edit, t.itemID.getRawID() }; }

        inline juce::String idsOf (const juce::Array<te::AudioTrack*>& tracks)
        {
            juce::StringArray s;
            for (auto* t : tracks) s.add (t->itemID.toString());
            return s.joinIntoString (" ");
        }
    }

    /** One line per track that feeds the bus: everything about it that shapes what reaches the bus (its clips, its
        mute, where it plays, and each plug-in up to its last send into the bus, or all of them if its output is the
        bus), so any change to what feeds a frozen bus shows. Sorted by the feeder's ID. */
    inline juce::StringArray busFingerprint (te::AudioTrack& bus)
    {
        const auto feeders = feedersOf (bus);
        juce::Array<int> buses;                                              // the buses this one's sound comes through
        if (routing::receives (bus)) buses.add (routing::busNumberOf (bus));
        for (auto* f : feeders) if (routing::receives (*f)) buses.add (routing::busNumberOf (*f));

        juce::StringArray lines;
        for (auto* f : feeders)
        {
            auto* dest = f->getOutput().getDestinationTrack();
            const bool whole = dest != nullptr && (dest == &bus || feeders.contains (dest));
            int last = whole ? f->pluginList.size() - 1 : -1;
            if (! whole)
                for (int i = 0; i < f->pluginList.size(); ++i)
                    if (auto* s = dynamic_cast<te::AuxSendPlugin*> (f->pluginList[i]); s != nullptr && s->isEnabled() && buses.contains (s->busNumber.get()))
                        last = i;

            juce::String line;
            line << f->itemID.toString() << " " << (f->isMuted (false) ? "muted" : "on") << " into " << f->getOutput().getOutputName()
                 << " clips " << detail::revisionOf (f->edit, f->itemID);
            for (int i = 0; i <= last; ++i)
            {
                auto* p = f->pluginList[i];
                if (p == nullptr || dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) continue;
                line << " | " << p->itemID.toString() << (p->isEnabled() ? "" : " off") << " r" << detail::revisionOf (f->edit, p->itemID);
                for (auto* ap : p->getAutomatableParameters())                // a plug-in's controls (external ones never touch the session until saved)
                    if (ap != nullptr && ! ap->isAutomationActive())          // an automated one moves as it plays; its curve's edits are counted
                        line << " " << juce::String (ap->getCurrentExplicitValue(), 9);
            }
            lines.add (line);
        }
        lines.sort (false);
        return lines;
    }

    /** The plug-ins in front of the Freeze Point, by ID: what a frozen track's file holds. */
    inline juce::String chainInFrontOfFreezePoint (te::AudioTrack& t)
    {
        juce::StringArray ids;
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) break;
            ids.add (p->itemID.toString());
        }
        return ids.joinIntoString (" ");
    }

    /** Where Tonkori puts the Freeze Point: after the last insert before the first plug-in that feeds another
        track (a send or a shared rack), or the fader. Inserts after that stay live. On a bus, the return (what
        feeds it) is rendered too, so the Freeze Point comes after it at the earliest. */
    struct FreezePlan { int index = 0; int frozen = 0; int stayLive = 0; };

    inline FreezePlan planFreeze (te::AudioTrack& t)
    {
        FreezePlan plan;
        enum { beforeSends, afterASend, afterTheFader } where = beforeSends;
        int i = 0;
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) continue;
            if (dynamic_cast<te::AuxReturnPlugin*> (p) != nullptr)
            {
                if (where == beforeSends) plan.index = i + 1;                // a bus's return: rendered with what feeds it
                ++i;
                continue;
            }
            const bool fader = dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr;
            const bool feeds = feedsAnotherTrack (t, *p);

            if (fader)                               where = afterTheFader;
            else if (feeds && where == beforeSends)  where = afterASend;
            else if (isUserPlugin (p) && ! feeds)
            {
                if (where == beforeSends)            { plan.index = i + 1; ++plan.frozen; }
                else if (where == afterASend)        ++plan.stayLive;     // after the fader they were never frozen
            }
            ++i;
        }
        return plan;
    }

    /** What a freeze did, or why it didn't, in Tonkori's words. */
    struct FreezeOutcome
    {
        juce::String error;          // empty: done
        int frozenPlugins = 0;       // inserts rendered and switched off
        int stayedLive = 0;          // inserts after a send (or the fader) that stay live
        bool bus = false;            // a bus, frozen with what feeds it
        int feeders = 0;             // the tracks rendered with it
    };

    namespace detail
    {
        inline void removeFreezePoints (te::AudioTrack& t)
        {
            for (int i = t.pluginList.size(); --i >= 0;)
                if (auto* f = dynamic_cast<te::FreezePointPlugin*> (t.pluginList[i]))
                {
                    auto v = f->state;
                    v.getParent().removeChild (v, nullptr);                   // bookkeeping, never an undo step
                }
        }

        inline void insertFreezePoint (te::AudioTrack& t, int index)
        {
            auto& pl = t.pluginList;
            int treeIndex = -1;
            if (index >= 0 && index < pl.size())
                if (auto* sibling = pl[index]) treeIndex = pl.state.indexOf (sibling->state);
            pl.state.addChild (te::FreezePointPlugin::create(), treeIndex, nullptr);
            t.edit.dispatchPendingUpdatesSynchronously();
        }

        inline bool hasSomethingToRender (te::AudioTrack& t, const juce::Array<te::AudioTrack*>& feeders)
        {
            if (! t.getClips().isEmpty()) return true;
            for (auto* in : t.getInputTracks())
                if (auto* ct = dynamic_cast<te::ClipTrack*> (in); ct != nullptr && ! ct->getClips().isEmpty()) return true;
            for (auto* f : feeders)
                if (! f->getClips().isEmpty()) return true;
            return false;
        }

        /** A freeze's bookkeeping, never an undo step: gone once the track is unfrozen. */
        inline void forgetFreeze (te::AudioTrack& t)
        {
            t.state.removeProperty (freezeWithProp, nullptr);
            t.state.removeProperty (frozenChainProp, nullptr);
            busBaselines().erase (keyOf (t));
        }
    }

    /** Freezes or unfreezes, with no undo step of its own (freezeAsStep makes one). Tonkori places the Freeze Point,
        so nothing about routing refuses. */
    inline FreezeOutcome applyFreeze (te::AudioTrack& t, bool frozen)
    {
        FreezeOutcome out;
        if (isFrozen (t) == frozen) return out;
        const juce::ScopedValueSetter<bool> busy (freezingNow(), true);

        if (! frozen)
        {
            if (auto r = t.setFrozen (false, te::Track::individualFreeze); r.failed())
                out.error = t.getName() + " could not be unfrozen";
            detail::removeFreezePoints (t);
            detail::forgetFreeze (t);
            return out;
        }

        // A bus is frozen with what feeds it (64.3): those tracks are rendered with it, heard only through it, and
        // what it plays then comes from its file (engine patch 0036).
        out.bus = routing::isBus (t) || ! feedersOf (t).isEmpty();             // (any track that others play into)
        const auto feeders = out.bus ? feedersOf (t) : juce::Array<te::AudioTrack*>();
        if (! detail::hasSomethingToRender (t, feeders))
        {
            out.error = out.bus ? t.getName() + " has nothing to freeze: nothing plays into it"
                                : t.getName() + " has nothing to freeze: no clip plays on it";
            return out;
        }

        detail::removeFreezePoints (t);                                   // one left by an earlier freeze
        const auto plan = planFreeze (t);
        detail::insertFreezePoint (t, plan.index);
        if (out.bus) t.state.setProperty (freezeWithProp, detail::idsOf (feeders), nullptr);

        const auto r = t.setFrozen (true, te::Track::individualFreeze);   // a track that outputs to a bus is rendered as if it
                                                                          // played alone (engine patch 0023)
        if (r.failed() || ! isFrozen (t))
        {
            if (isFrozen (t)) t.setFrozen (false, te::Track::individualFreeze);
            detail::removeFreezePoints (t);
            detail::forgetFreeze (t);
            out.error = t.getName() + " could not be frozen: the render made no audio";
            return out;
        }
        t.state.setProperty (frozenChainProp, chainInFrontOfFreezePoint (t), nullptr);
        if (out.bus) detail::busBaselines()[detail::keyOf (t)] = busFingerprint (t);
        out.feeders = feeders.size();

        // A freeze can rewrite a file the cache has read before (Unfreeze, then Freeze, or Edit > Undo). The cache may
        // still map the old file, and if it tried to open the file while the render was writing it, it waits 4 to 7 s
        // before trying again: the next Play would start silent, or play the old audio. So drop the old mapping, let
        // it open the file at once, and read its start here, waiting for the cache, so Play starts with the new sound.
        te::AudioFile file (t.edit.engine, te::TemporaryFileManager::getFreezeFileForTrack (t));
        auto& files = t.edit.engine.getAudioFileManager();
        files.releaseFile (file);
        files.validateFile (file, true);
        if (auto reader = files.cache.createReader (file))
        {
            float lmax = 0, lmin = 0, rmax = 0, rmin = 0;
            reader->setReadPosition (0);
            reader->getRange (256, lmax, lmin, rmax, rmin, 2000);
        }

        out.frozenPlugins = plan.frozen;
        out.stayedLive = plan.stayLive;
        return out;
    }

    /** Compatibility: freezes or unfreezes with no undo step; an empty result means done. */
    inline juce::String setFrozen (te::AudioTrack& t, bool frozen) { return applyFreeze (t, frozen).error; }

    /** Freeze or Unfreeze as one step of the undo history: undoing a Freeze unfreezes, undoing an Unfreeze freezes
        again (rendering anew). It finds its track by ID, so it still reaches one brought back by undo. */
    struct FreezeStep : public juce::UndoableAction
    {
        FreezeStep (te::Edit& e, te::EditItemID id, bool f, FreezeOutcome* first) : edit (e), track (id), to (f), firstOutcome (first) {}

        bool perform() override { return run (to); }
        bool undo() override    { return run (! to); }
        int getSizeInUnits() override { return 64; }

        bool run (bool frozen)
        {
            auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, track));
            if (t == nullptr) return true;                               // a track that is gone leaves nothing to do
            const auto o = applyFreeze (*t, frozen);
            if (firstOutcome != nullptr) { *firstOutcome = o; firstOutcome = nullptr; }
            return o.error.isEmpty();
        }

        te::Edit& edit;
        const te::EditItemID track;
        const bool to;
        FreezeOutcome* firstOutcome;
    };

    inline FreezeOutcome freezeAsStep (te::AudioTrack& t, bool frozen)
    {
        FreezeOutcome out;
        if (isFrozen (t) == frozen) return out;
        auto& um = t.edit.getUndoManager();
        um.beginNewTransaction ((frozen ? "Freeze " : "Unfreeze ") + t.getName());
        um.perform (new FreezeStep (t.edit, t.itemID, frozen, &out));    // nothing is recorded if it fails
        return out;
    }

    inline juce::String plugins (int n) { return juce::String (n) + (n == 1 ? " plug-in" : " plug-ins"); }

    /** The status line after a freeze or unfreeze. */
    inline juce::String describeFreeze (const te::AudioTrack& t, const FreezeOutcome& o, bool frozen)
    {
        if (o.error.isNotEmpty()) return o.error;
        if (! frozen) return t.getName() + " unfrozen: its plug-ins are on again";
        juce::String s = t.getName() + " frozen";
        if (o.bus)
        {
            s << " with what feeds it (" << o.feeders << (o.feeders == 1 ? " track" : " tracks") << "): ";
            s << (o.frozenPlugins > 0 ? plugins (o.frozenPlugins) + " rendered and switched off" : juce::String ("what comes in rendered (no plug-in comes before its sends)"));
            s << "; its sends, fader and pan stay live. Changing a track that feeds it unfreezes it";
            return s;
        }
        s << ": ";
        s << (o.frozenPlugins > 0 ? plugins (o.frozenPlugins) + " rendered and switched off" : juce::String ("its clips rendered (no plug-in comes before its sends)"));
        s << "; its sends, fader and pan stay live";
        if (o.stayedLive > 0)
            s << ". " << plugins (o.stayedLive) << " after a send stay" << (o.stayedLive == 1 ? "s" : "") << " live, so the send hears the track as before";
        return s;
    }

    /** Is v a clip, or inside one? */
    inline bool inClip (juce::ValueTree v)
    {
        for (; v.isValid(); v = v.getParent())
            if (te::Clip::isClipState (v)) return true;
        return false;
    }

    /** The frozen audio track whose clips v belongs to, if any. */
    inline te::AudioTrack* frozenTrackOf (te::Edit& edit, juce::ValueTree v)
    {
        if (! inClip (v)) return nullptr;
        for (; v.isValid(); v = v.getParent())
            if (v.hasType (te::IDs::TRACK))
                if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForState (edit, v)); t != nullptr && isFrozen (*t))
                    return t;
        return nullptr;
    }

    /** The status line when Tonkori re-froze a track whose chain changed. */
    inline juce::String describeRefreeze (const te::AudioTrack& t, const FreezeOutcome& o)
    {
        if (o.error.isNotEmpty()) return t.getName() + "'s chain changed, so it was unfrozen: " + o.error;
        return describeFreeze (t, o, true).replace (t.getName() + " frozen", t.getName() + " frozen again (its chain changed)", false);
    }

    namespace detail
    {
        inline int treeIndexOfFreezePoint (te::AudioTrack& t)
        {
            for (auto* p : t.pluginList)
                if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) return t.pluginList.state.indexOf (p->state);
            return -1;
        }

        /** Where a freeze would put the Freeze Point now, as an index among the track's children (taking out the one
            that is there first, as a freeze does). */
        inline int plannedTreeIndex (te::AudioTrack& t)
        {
            const int now = treeIndexOfFreezePoint (t);
            const int planned = planFreeze (t).index;
            int n = 0;
            for (auto* p : t.pluginList)
            {
                if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) continue;
                if (n++ == planned)
                {
                    const int sibling = t.pluginList.state.indexOf (p->state);
                    return now >= 0 && sibling > now ? sibling - 1 : sibling;
                }
            }
            return t.pluginList.state.getNumChildren() - (now >= 0 ? 1 : 0);      // at the end
        }
    }

    /** Freezing a track again because the plug-ins in front of its Freeze Point changed: a step of the undo history
        that joins the change itself, so one Undo takes both back. Undoing it puts the Freeze Point exactly where it was
        (the change's own undo moves plug-ins by position, so every position must be as it was) and leaves the track to
        be frozen again once the chain is back (FreezeGuard does it). */
    struct RefreezeStep : public juce::UndoableAction
    {
        RefreezeStep (te::Edit& e, te::EditItemID id, std::function<void (const juce::String&)> s) : edit (e), track (id), say (std::move (s)) {}

        bool perform() override
        {
            auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, track));
            if (t == nullptr) return true;
            const te::AudioTrack::Ptr keep (t);
            oldTreeIndex = detail::treeIndexOfFreezePoint (*t);
            applyFreeze (*t, false);
            const auto o = applyFreeze (*t, true);                // the Freeze Point placed anew, in Tonkori's words
            if (say) say (describeRefreeze (*keep, o));
            return true;                                           // kept even if it failed: its undo still puts positions back
        }

        bool undo() override
        {
            auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, track));
            if (t == nullptr) return true;
            {
                const juce::ScopedValueSetter<bool> busy (freezingNow(), true);
                if (isFrozen (*t)) t->setFrozen (false, te::Track::individualFreeze);
                detail::removeFreezePoints (*t);
                detail::forgetFreeze (*t);
                if (oldTreeIndex >= 0)
                {
                    t->pluginList.state.addChild (te::FreezePointPlugin::create(), juce::jmin (oldTreeIndex, t->pluginList.state.getNumChildren()), nullptr);
                    t->edit.dispatchPendingUpdatesSynchronously();
                }
            }
            t->state.setProperty (freezeAgainProp, true, nullptr);   // FreezeGuard freezes it again once the change is undone too
            return true;
        }

        int getSizeInUnits() override { return 64; }

        te::Edit& edit;
        const te::EditItemID track;
        std::function<void (const juce::String&)> say;
        int oldTreeIndex = -1;
    };

    /** Keeps frozen audio true to what it stands for:
        - editing a frozen track's clips unfreezes it (its frozen audio would no longer match);
        - changing anything that feeds a frozen bus (a clip, a plug-in or its controls, a send, a fader, a mute, where
          a track plays, a track added to or taken from what feeds it) unfreezes the bus (64.3);
        - when the plug-ins in front of a frozen track's Freeze Point change (a send moved in front of them, one added,
          taken out or moved), Tonkori freezes it again with the Freeze Point placed anew (64.3; the engine no longer
          re-renders on its own, patch 0037). */
    class FreezeGuard : private juce::ValueTree::Listener, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        explicit FreezeGuard (te::Edit& e) : edit (e), state (e.state)
        {
            state.addListener (this);
            startTimer (400);                    // a frozen bus's feeders, checked (external plug-ins' controls never touch the session)
        }

        ~FreezeGuard() override
        {
            state.removeListener (this);
            cancelPendingUpdate();
            stopTimer();
            sameStep.reset();
            auto forget = [this] (auto& m) { for (auto i = m.begin(); i != m.end();) i = i->first.first == &edit ? m.erase (i) : std::next (i); };
            forget (detail::revisions());
            forget (detail::busBaselines());
        }

        std::function<void (const juce::String& trackName)> onUnfrozen;                               // its clips were edited
        std::function<void (const juce::String& busName, const juce::String& feederName)> onBusUnfrozen; // what feeds it changed
        std::function<void (const juce::String& statusLine)> onRefrozen;                              // its chain changed

        /** Checks the frozen buses now (the timer does it every 400 ms). */
        void checkBuses()
        {
            if (freezingNow()) return;
            std::optional<std::set<te::Track*>> fed;             // the tracks that something plays or sends into, read when it matters
            for (auto* t : te::getAudioTracks (edit))
            {
                if (! isFrozen (*t)) continue;
                // (its own plug-ins have just changed, as when something sends into it: it is about to be frozen again with what they
                // are now. To unfreeze it here first was to lose the freeze, whenever this check came before that)
                if (pendingChains.contains (t->itemID)) continue;
                if (! routing::isBus (*t) && ! t->state.hasProperty (freezeWithProp))
                {
                    // frozen by itself: if something plays into it now, its file doesn't hold that
                    if (! fed) fed = routing::fedTracks (edit);
                    if (fed->count (t) == 0) continue;
                }
                const te::AudioTrack::Ptr bus (t);
                auto& base = detail::busBaselines()[detail::keyOf (*t)];
                const auto now = busFingerprint (*t);
                if (base.isEmpty() && ! now.isEmpty() && t->state.hasProperty (freezeWithProp) && ! known.contains (t->itemID))
                {
                    base = now;                                  // frozen before this session was opened here
                    known.add (t->itemID);
                    continue;
                }
                if (now == base) continue;
                const auto who = changedFeeder (base, now);
                setFrozen (*t, false);
                if (onBusUnfrozen) onBusUnfrozen (bus->getName(), who);
                return;                                          // the rest next time: one change at a time
            }
        }

    private:
        te::Edit& edit;
        juce::ValueTree state;
        juce::Array<te::EditItemID> pending, pendingChains, known, changedByUndo;
        std::shared_ptr<int> life = std::make_shared<int> (0);
        std::unique_ptr<te::Edit::UndoTransactionInhibitor> sameStep;    // held from a chain change until its re-freeze

        /** The name of the feeder whose line differs (or that came or went), for the status line. */
        juce::String changedFeeder (const juce::StringArray& before, const juce::StringArray& now)
        {
            auto idOf = [] (const juce::String& line) { return te::EditItemID::fromString (line.upToFirstOccurrenceOf (" ", false, false)); };
            for (auto& l : now)     if (! before.contains (l)) if (auto* t = te::findTrackForID (edit, idOf (l))) return t->getName();
            for (auto& l : before)  if (! now.contains (l))    if (auto* t = te::findTrackForID (edit, idOf (l))) return t->getName();
            return {};
        }

        void timerCallback() override { checkBuses(); }

        /** Is a bus of this session frozen? (Each has an entry from its freeze, or from the first check after the session
            opened with it frozen.) */
        bool anyFrozenBus() const
        {
            const auto& m = detail::busBaselines();
            const auto i = m.lower_bound ({ &edit, 0 });
            return i != m.end() && i->first.first == &edit;
        }

        void touched (juce::ValueTree v)
        {
            if (freezingNow()) return;
            if (auto* t = frozenTrackOf (edit, v)) { pending.addIfNotAlreadyThere (t->itemID); triggerAsyncUpdate(); }
        }

        /** Counts an edit inside a track's clips, or inside a plug-in: what a frozen bus's fingerprint reads. A plug-in's
            own setting that changed counts too, unless one of its controls is automated or modulated: as it plays (or
            the play position moves) the engine writes such a control's value into the session, which is no edit. A
            control's own value is in the fingerprint either way, as set by hand. */
        void counted (juce::ValueTree v, bool aSettingOfV = false)
        {
            if (freezingNow() || ! anyFrozenBus()) return;           // what a frozen bus's fingerprint reads: no frozen bus, nothing to count
            if (aSettingOfV && v.hasType (te::IDs::PLUGIN))
                if (auto p = edit.getPluginCache().getPluginFor (v))
                    for (auto* ap : p->getAutomatableParameters())
                        if (ap != nullptr && ap->isAutomationActive()) return;
            bool inAClip = false;
            juce::ValueTree plugin;
            for (; v.isValid(); v = v.getParent())
            {
                if (te::Clip::isClipState (v)) inAClip = true;
                else if (v.hasType (te::IDs::PLUGIN) && ! plugin.isValid()) plugin = v;
                else if (v.hasType (te::IDs::TRACK))
                {
                    if (inAClip) detail::bump (edit, te::EditItemID::fromVar (v[te::IDs::id]));
                    if (plugin.isValid()) detail::bump (edit, te::EditItemID::fromVar (plugin[te::IDs::id]));
                    return;
                }
            }
        }

        /** A plug-in came, went or moved on a frozen track: look at what is in front of its Freeze Point. */
        void chainChanged (juce::ValueTree& parent, const juce::ValueTree& child)
        {
            if (freezingNow() || ! parent.hasType (te::IDs::TRACK) || (child.isValid() && ! child.hasType (te::IDs::PLUGIN))) return;
            if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForState (edit, parent));
                t != nullptr && (isFrozen (*t) || t->state.hasProperty (freezeAgainProp)))
            {
                pendingChains.addIfNotAlreadyThere (t->itemID);
                if (edit.getUndoManager().isPerformingUndoRedo()) changedByUndo.addIfNotAlreadyThere (t->itemID);
                // from this moment until the re-freeze is done, the engine starts no new undo step (its timer may already
                // be due from earlier work), so the re-freeze joins the change's own step
                else if (sameStep == nullptr) sameStep = std::make_unique<te::Edit::UndoTransactionInhibitor> (edit);
                triggerAsyncUpdate();
            }
        }

        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override
        {
            if (id == freezeAgainProp && v.hasType (te::IDs::TRACK) && (bool) v[id])      // a re-freeze was undone
                if (auto* t = te::findTrackForState (edit, v)) { pendingChains.addIfNotAlreadyThere (t->itemID); triggerAsyncUpdate(); }
            touched (v);
            // a plug-in window's place, and an external plug-in's state written out when the session is saved (its
            // controls, which that state holds, are in the fingerprint as they are set), are no edit to the sound
            if (id != te::IDs::windowX && id != te::IDs::windowY && id != te::IDs::state && id != te::IDs::programNum)
                counted (v, true);
        }
        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override
        {
            touched (te::Clip::isClipState (child) ? child : parent);
            counted (te::Clip::isClipState (child) ? child : parent);
            chainChanged (parent, child);
        }
        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int) override
        {
            counted (parent);
            if (te::Clip::isClipState (child) && parent.hasType (te::IDs::TRACK) && ! freezingNow())
                detail::bump (edit, te::EditItemID::fromVar (parent[te::IDs::id]));      // a clip taken from a track
            chainChanged (parent, child);
            if (te::Clip::isClipState (child))                        // a clip removed from a frozen track
                if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForState (edit, parent)); t != nullptr && isFrozen (*t) && ! freezingNow())
                { pending.addIfNotAlreadyThere (t->itemID); triggerAsyncUpdate(); return; }
            touched (parent);
        }
        void valueTreeChildOrderChanged (juce::ValueTree& parent, int, int) override
        {
            counted (parent);
            chainChanged (parent, {});
        }

        void handleAsyncUpdate() override
        {
            auto ids = pending;
            pending.clear();
            for (auto id : ids)
                if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, id)); t != nullptr && isFrozen (*t))
                {
                    setFrozen (*t, false);
                    if (onUnfrozen) onUnfrozen (t->getName());
                }

            auto chains = pendingChains;
            auto byUndo = changedByUndo;
            pendingChains.clear();
            changedByUndo.clear();
            // the step lives in the undo history, which can outlast this guard: it speaks only while the guard is here
            auto say = [this, alive = std::weak_ptr<int> (life)] (const juce::String& line) { if (! alive.expired() && onRefrozen) onRefrozen (line); };
            for (auto id : chains)
            {
                auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (edit, id));
                if (t == nullptr) continue;
                const te::AudioTrack::Ptr keep (t);

                if (t->state.hasProperty (freezeAgainProp) && ! isFrozen (*t))
                {
                    // a re-freeze was undone with the change that caused it: the chain is back, so freeze it again. Only
                    // if that leaves the Freeze Point where it is, so a further Undo still finds every plug-in where it was
                    t->state.removeProperty (freezeAgainProp, nullptr);
                    if (detail::plannedTreeIndex (*t) == detail::treeIndexOfFreezePoint (*t))
                        say (describeRefreeze (*keep, applyFreeze (*t, true)));
                    else
                        say (t->getName() + " is not frozen: its chain changed. Freeze it again when you're done");
                    continue;
                }

                if (! isFrozen (*t) || chainInFrontOfFreezePoint (*t) == t->state[frozenChainProp].toString()) continue;

                if (byUndo.contains (id))
                {
                    // the chain changed by an Undo or Redo with no re-freeze of its own in it: freeze it anew here
                    applyFreeze (*t, false);
                    say (describeRefreeze (*keep, applyFreeze (*t, true)));
                    continue;
                }

                // the change just made: the re-freeze joins its undo step (no new step has begun since: sameStep is held)
                edit.getUndoManager().perform (new RefreezeStep (edit, id, say));
            }
            sameStep.reset();
        }
    };
}
