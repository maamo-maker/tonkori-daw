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

    /** Where Tonkori puts the Freeze Point: after the last insert before the first plug-in that feeds another
        track (a send or a shared rack), the fader, or a bus's return. Inserts after that stay live. */
    struct FreezePlan { int index = 0; int frozen = 0; int stayLive = 0; };

    inline FreezePlan planFreeze (te::AudioTrack& t)
    {
        FreezePlan plan;
        enum { beforeSends, afterASend, afterTheFader } where = beforeSends;
        int i = 0;
        for (auto* p : t.pluginList)
        {
            if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr) continue;
            const bool fader = dynamic_cast<te::VolumeAndPanPlugin*> (p) != nullptr || dynamic_cast<te::AuxReturnPlugin*> (p) != nullptr;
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

        inline bool hasSomethingToRender (te::AudioTrack& t)
        {
            if (! t.getClips().isEmpty()) return true;
            for (auto* in : t.getInputTracks())
                if (auto* ct = dynamic_cast<te::ClipTrack*> (in); ct != nullptr && ! ct->getClips().isEmpty()) return true;
            return false;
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
            return out;
        }

        if (routing::isBus (t))
        {
            out.error = t.getName() + " is a bus: what it plays comes in live from the tracks that feed it, so freeze those tracks instead";
            return out;
        }
        if (! detail::hasSomethingToRender (t))
        {
            out.error = t.getName() + " has nothing to freeze: no clip plays on it";
            return out;
        }

        detail::removeFreezePoints (t);                                   // one left by an earlier freeze
        const auto plan = planFreeze (t);
        detail::insertFreezePoint (t, plan.index);

        const auto r = t.setFrozen (true, te::Track::individualFreeze);   // a track that outputs to a bus is rendered as if it
                                                                          // played alone (engine patch 0023)
        if (r.failed() || ! isFrozen (t))
        {
            if (isFrozen (t)) t.setFrozen (false, te::Track::individualFreeze);
            detail::removeFreezePoints (t);
            out.error = t.getName() + " could not be frozen: the render made no audio";
            return out;
        }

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
        juce::String s = t.getName() + " frozen: ";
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

    /** Editing a frozen track's clips unfreezes it (its frozen audio would no longer match). */
    class FreezeGuard : private juce::ValueTree::Listener, private juce::AsyncUpdater
    {
    public:
        explicit FreezeGuard (te::Edit& e) : edit (e), state (e.state) { state.addListener (this); }
        ~FreezeGuard() override { state.removeListener (this); cancelPendingUpdate(); }

        std::function<void (const juce::String& trackName)> onUnfrozen;

    private:
        te::Edit& edit;
        juce::ValueTree state;
        juce::Array<te::EditItemID> pending;

        void touched (juce::ValueTree v)
        {
            if (freezingNow()) return;
            if (auto* t = frozenTrackOf (edit, v)) { pending.addIfNotAlreadyThere (t->itemID); triggerAsyncUpdate(); }
        }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier&) override  { touched (v); }
        void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override     { touched (te::Clip::isClipState (child) ? child : parent); }
        void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int) override
        {
            if (te::Clip::isClipState (child))                        // a clip removed from a frozen track
                if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForState (edit, parent)); t != nullptr && isFrozen (*t) && ! freezingNow())
                { pending.addIfNotAlreadyThere (t->itemID); triggerAsyncUpdate(); return; }
            touched (parent);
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
        }
    };
}
