#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  Power: getting the most out of the Mac (and the interface) for playback, mixing and renders.

    - Buffer modes. Small buffers cost CPU; large ones cost monitoring latency. With monitoring in
      the interface (TotalMix FX on the MADIface), the DAW's latency stops mattering while you play,
      so the session can run the large Mixing buffer even while recording: the interface's DSP
      carries the monitoring, the Mac carries the plug-ins.
    - Freeze. A track's inserts (up to its fader) are rendered once to a 32-bit float file and
      switched off; its fader, pan and sends stay live. Editing a frozen track's clips unfreezes it.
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

    /** Freezes or unfreezes. Freezing renders the track (with Cancel); an empty result means done. */
    inline juce::String setFrozen (te::AudioTrack& t, bool frozen)
    {
        if (isFrozen (t) == frozen) return {};
        const juce::ScopedValueSetter<bool> busy (freezingNow(), true);
        auto r = t.setFrozen (frozen, te::Track::individualFreeze);
        if (r.failed()) return r.getErrorMessage();
        if (frozen && ! isFrozen (t)) return "nothing was rendered";
        return {};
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
