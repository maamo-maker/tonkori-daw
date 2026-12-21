#pragma once

#include <JuceHeader.h>
#include "ImmersivePlugins.h"
#include "BinauralProcessor.h"

/*  Tonkori Immersive (lane D): headphones beside the speakers.

    The speaker bus rendered by the Binaural processor to a device pair of its own while the speakers play.
    - The feed: a plug-in on the speaker bus, just before the Monitor, so the headphones hear the mix the scene
      renders to the output layout (not the room's trims, delays, fold-down or solo, which are the speakers'). It
      reads the bus and leaves it as it was: the speakers play bit for bit as without it, and it reports no latency
      to the engine, so nothing on the speakers' path waits for it.
    - Its own Tonkori Immersive Binaural processor renders the bus for the ears. The HRTF set is chosen in that
      processor's window (Headphones HRTF... in the monitor section); its Speakers choice, on Auto, follows the
      session's output layout.
    - The pair goes to the sound card beside the engine's own output: a device callback after the engine's writes the
      two channels chosen in the monitor section's Headphones output. The pair is written in the same callback in
      which the engine rendered it, so the headphones are behind the speakers by the processor's latency (128
      samples) and nothing more. That latency is what the monitor section shows.
    - Kept with the session (the output pair and the HRTF set), outside its undo history: how the session is listened
      to, like the Monitor's own choices. Off leaves the feed on the bus, doing nothing.
    - An offline render (bounce, export) leaves the headphones out. */

namespace tonkori::immersive::headphones
{
    //==============================================================================
    /** The device side: writes the headphone pair into the sound card's outputs, after the engine's callback. */
    class Output : public juce::AudioIODeviceCallback
    {
    public:
        static constexpr int capacity = 1 << 15;

        Output() : fifo (capacity)
        {
            left.assign ((size_t) capacity, 0.0f);
            right.assign ((size_t) capacity, 0.0f);
        }

        /** The pair's first output channel on the device (0-based; the pair is it and the next), or -1 for off. */
        void setPair (int firstChannel)
        {
            pair.store (firstChannel);
            remap();
        }
        int getPair() const { return pair.load(); }

        /** Audio thread (the engine's, inside the device callback): the ears for the block just rendered. */
        /** The ears, rounded to 32-bit here: the headphone device's own samples (the device edge). */
        template <typename SampleType>
        void push (const SampleType* l, const SampleType* r, int n)
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (n, s1, n1, s2, n2);
            for (int i = 0; i < n1; ++i) { left[(size_t) (s1 + i)] = (float) l[i]; right[(size_t) (s1 + i)] = (float) r[i]; }
            for (int i = 0; i < n2; ++i) { left[(size_t) (s2 + i)] = (float) l[n1 + i]; right[(size_t) (s2 + i)] = (float) r[n1 + i]; }
            fifo.finishedWrite (n1 + n2);
            if (n1 + n2 < n) ++dropped;
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* d) override
        {
            device = d;
            remap();
        }

        void audioDeviceStopped() override
        {
            device = nullptr;
            remap();
        }

        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outs, int numOuts, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            // the device adds this callback's outputs to the engine's: -0.0 is the one value that adds nothing, bit
            // for bit (0.0 would turn the speakers' -0.0 into +0.0)
            for (int c = 0; c < numOuts; ++c)
                if (outs[c] != nullptr) juce::FloatVectorOperations::fill (outs[c], -0.0f, n);

            // the engine rendered this block's ears in this same callback: never play more than one block behind
            const int ready = fifo.getNumReady();
            if (ready > n) { fifo.finishedRead (ready - n); ++resyncs; }
            const int iL = indexL.load(), iR = indexR.load();
            int s1, n1, s2, n2;
            fifo.prepareToRead (std::min (n, fifo.getNumReady()), s1, n1, s2, n2);
            if (iL >= 0 && iR >= 0 && iL < numOuts && iR < numOuts && outs[iL] != nullptr && outs[iR] != nullptr)
            {
                if (n1 > 0) { std::copy (left.data() + s1, left.data() + s1 + n1, outs[iL]); std::copy (right.data() + s1, right.data() + s1 + n1, outs[iR]); }
                if (n2 > 0) { std::copy (left.data() + s2, left.data() + s2 + n2, outs[iL] + n1); std::copy (right.data() + s2, right.data() + s2 + n2, outs[iR] + n1); }
            }
            fifo.finishedRead (n1 + n2);
            if (n1 + n2 < n && iL >= 0) ++short_;
        }

        /** Whether the chosen pair is open on the sound card now. */
        bool pairIsOpen() const { return indexL.load() >= 0 && indexR.load() >= 0; }

        std::atomic<int> dropped { 0 }, resyncs { 0 }, short_ { 0 };

    private:
        juce::AbstractFifo fifo;
        std::vector<float> left, right;
        std::atomic<int> pair { -1 }, indexL { -1 }, indexR { -1 };
        juce::AudioIODevice* device = nullptr;

        /** The pair's device channels as places in the callback's output array (which lists only the open ones). */
        void remap()
        {
            const int first = pair.load();
            int l = -1, r = -1;
            if (device != nullptr && first >= 0)
            {
                const auto open = device->getActiveOutputChannels();
                auto place = [&open] (int ch) { if (! open[ch]) return -1; int k = 0; for (int i = 0; i < ch; ++i) if (open[i]) ++k; return k; };
                l = place (first);
                r = place (first + 1);
            }
            indexL.store (l);
            indexR.store (r);
        }
    };

    //==============================================================================
    /** The feed on the speaker bus. */
    class HeadphonePlugin : public te::Plugin
    {
    public:
        HeadphonePlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            pairChoice.referTo (state, "pair", nullptr, -1);
            output.setPair (pairChoice.get());
            // the processor's HRTF set and speakers, kept in this plug-in's state
            auto saved = state.getChildWithName ("BINAURAL");
            if (saved.isValid()) binaural.readExtraState (saved);
            binaural.apvts.state.addListener (&keeper);
            if (edit.shouldPlay())
            {
                engine.getDeviceManager().deviceManager.addAudioCallback (&output);
                registered = true;
            }
        }

        ~HeadphonePlugin() override
        {
            binaural.apvts.state.removeListener (&keeper);
            if (registered) engine.getDeviceManager().deviceManager.removeAudioCallback (&output);
            notifyListenersOfDeletion();
        }

        static const char* getPluginName()               { return "Tonkori Immersive Headphones"; }
        static inline const char* xmlTypeName = "tkImmersiveHeadphones";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Phones"; }
        juce::String getSelectableDescription() override  { return getName(); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override              { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override { return n; }

        /** The headphones' first device output (0-based), or -1: off. */
        int pair() const { return pairChoice.get(); }
        void setPair (int firstChannel)
        {
            pairChoice = std::max (-1, firstChannel);
            output.setPair (pairChoice.get());
        }

        /** How far the headphones are behind the speakers: the Binaural processor's latency. */
        int latencySamples() const { return binaural.currentLatency(); }

        BinauralProcessor& processor() { return binaural; }
        Output& deviceOutput() { return output; }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            const auto layout = scene::outputLayout (edit);
            const int channels = std::max (1, layout.channels());
            const int block = std::max (info.blockSizeSamples, 512);
            if (info.sampleRate == preparedRate && channels == preparedChannels && block <= preparedBlock && layout.id == preparedLayout) return;
            const juce::SpinLock::ScopedLockType sl (processLock);
            binaural.setAutoLayout (isPreset (layout.id) ? layout.id : juce::String());
            binaural.setPlayConfigDetails (channels, channels, info.sampleRate, block);
            binaural.prepare (info.sampleRate, block, channels);
            scratch.setSize (channels, block, false, true, false);
            preparedRate = info.sampleRate;
            preparedChannels = channels;
            preparedBlock = block;
            preparedLayout = layout.id;
        }
        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }
        void deinitialise() override {}

        void reset() override
        {
            const juce::SpinLock::ScopedTryLockType tl (processLock);
            if (tl.isLocked()) binaural.resetState();
        }

        /** Main line, 16 Dec: reads the graph's 64-bit bus and renders the ears in 64-bit. */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBufferDouble != nullptr) listen (rc, *rc.destBufferDouble);
            else if (rc.destBuffer != nullptr)  listen (rc, *rc.destBuffer);
        }

        template <typename T>
        void listen (const te::PluginRenderContext& rc, const juce::AudioBuffer<T>& bus)
        {
            // the bus is read, never written: the speakers play as without the headphones
            if (rc.bufferNumSamples <= 0 || rc.isRendering || output.getPair() < 0) return;
            const juce::SpinLock::ScopedTryLockType tl (processLock);
            if (! tl.isLocked() || preparedChannels <= 0) return;
            const int n = preparedChannels;
            for (int done = 0; done < rc.bufferNumSamples; done += preparedBlock)
            {
                const int len = std::min (preparedBlock, rc.bufferNumSamples - done);
                for (int c = 0; c < n; ++c)
                {
                    double* dst = scratch.getWritePointer (c);
                    if (c < bus.getNumChannels()) { const T* src = bus.getReadPointer (c, rc.bufferStartSample + done); for (int i = 0; i < len; ++i) dst[i] = (double) src[i]; }
                    else std::fill (dst, dst + len, 0.0);
                }
                juce::AudioBuffer<double> view (scratch.getArrayOfWritePointers(), n, len);
                binaural.process (view, nullptr);
                output.push (view.getReadPointer (0), view.getReadPointer (std::min (1, n - 1)), len);
            }
        }

    private:
        juce::CachedValue<int> pairChoice;
        BinauralProcessor binaural;
        Output output;
        bool registered = false;
        juce::SpinLock processLock;
        juce::AudioBuffer<double> scratch;     // the bus's copy, in 64-bit
        double preparedRate = 0;
        int preparedChannels = 0, preparedBlock = 0;
        juce::String preparedLayout;

        /** The processor's window changed its HRTF set or speakers: kept with the session, outside the undo history. */
        struct Keeper : juce::ValueTree::Listener
        {
            HeadphonePlugin& owner;
            explicit Keeper (HeadphonePlugin& o) : owner (o) {}
            void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& id) override
            {
                if (id.toString() != "hrtf" && id.toString() != "layout") return;
                juce::ValueTree extra ("BINAURAL");
                owner.binaural.writeExtraState (extra);
                auto saved = owner.state.getChildWithName ("BINAURAL");
                if (! saved.isValid()) { saved = juce::ValueTree ("BINAURAL"); owner.state.appendChild (saved, nullptr); }
                saved.copyPropertiesFrom (extra, nullptr);
            }
        } keeper { *this };
    };

    //==============================================================================
    inline void registerType (te::Engine& engine)
    {
        static std::set<te::Engine*> done;
        if (done.insert (&engine).second) engine.getPluginManager().createBuiltInType<HeadphonePlugin>();
    }

    /** The session's headphone feed (on the speaker bus), or none. */
    inline HeadphonePlugin* find (te::Edit& e)
    {
        if (auto* bus = engine::speakerBus (e))
            return engine::rendererOn<HeadphonePlugin> (*bus);
        return nullptr;
    }

    /** The monitor section's Headphones output: the pair's first device output (0-based), or -1 for off. Puts the feed
        on the speaker bus, before the Monitor, the first time; outside the undo history. Returns the feed. */
    inline HeadphonePlugin* setOutput (te::Edit& e, int firstChannel)
    {
        registerType (e.engine);
        auto* phones = find (e);
        if (phones == nullptr)
        {
            if (firstChannel < 0) return nullptr;
            auto* bus = engine::speakerBus (e);
            if (bus == nullptr) return nullptr;
            auto p = e.getPluginCache().createNewPlugin (HeadphonePlugin::xmlTypeName, {});
            if (p == nullptr) return nullptr;
            int at = -1;
            if (auto* mon = engine::rendererOn<engine::MonitorPlugin> (*bus)) at = bus->pluginList.state.indexOf (mon->state);
            p->removeFromParent();
            bus->pluginList.state.addChild (p->state, at, nullptr);
            phones = dynamic_cast<HeadphonePlugin*> (p.get());
        }
        if (phones != nullptr) phones->setPair (firstChannel);
        return phones;
    }

    /** The sound card's output pairs, as the monitor section lists them: (first channel, name). */
    inline std::vector<std::pair<int, juce::String>> pairs (juce::AudioIODevice* device)
    {
        std::vector<std::pair<int, juce::String>> r;
        if (device == nullptr) return r;
        const auto names = device->getOutputChannelNames();
        for (int c = 0; c + 1 < names.size(); c += 2)
            r.push_back ({ c, names[c] + " + " + names[c + 1] });
        return r;
    }

    /** What the headphones play, in a line, with their latency. */
    inline juce::String describe (HeadphonePlugin* phones)
    {
        if (phones == nullptr || phones->pair() < 0) return "Headphones off";
        const double rate = phones->edit.engine.getDeviceManager().getSampleRate();
        const int lat = phones->latencySamples();
        juce::String s ("Binaural (" + phones->processor().hrtfName() + "), outputs " + juce::String (phones->pair() + 1) + "+" + juce::String (phones->pair() + 2)
                        + ": " + juce::String (lat) + " samples");
        if (rate > 0) s << " (" << juce::String (1000.0 * lat / rate, 1) << " ms)";
        s << " after the speakers";
        if (! phones->deviceOutput().pairIsOpen()) s << ". That pair is not open on the sound card";
        return s;
    }
}
