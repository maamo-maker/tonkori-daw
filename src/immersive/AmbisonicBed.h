#pragma once

#include "ImmersivePlugins.h"
#include "Ambisonics.h"

/*  Tonkori Immersive, phase 9 in the session (Build 55, main line): the ambisonic bed.

    A track of 4, 9 or 16 channels holding ambiX (ACN order, SN3D: what B-format import puts on a track) is made an
    ambisonic bed of order 1, 2 or 3: the Ambisonic Bed plug-in, last on the track, decodes it with phase 9's decoder
    (lane B's AllRAD, BS.2127's HOA path) to the session's output layout and plays to the speaker bus, as a bed does.
    The decoder is rebuilt when the output layout changes, off the audio thread; the audio thread never allocates. An
    ambisonic bed is not part of the scene model (ADM export leaves HOA out, as phase 7 does). */

namespace tonkori::immersive::engine
{
    class AmbisonicBedPlugin : public te::Plugin
    {
    public:
        AmbisonicBedPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            order.referTo (state, "order", getUndoManager(), 1);
        }
        ~AmbisonicBedPlugin() override { notifyListenersOfDeletion(); }

        static const char* getPluginName()               { return "Tonkori Immersive Ambisonic Bed"; }
        static inline const char* xmlTypeName = "tkImmersiveAmbi";
        juce::String getName() const override             { return getPluginName(); }
        juce::String getPluginType() override             { return xmlTypeName; }
        juce::String getShortName (int) override          { return "Ambi"; }
        juce::String getSelectableDescription() override  { return getName() + ", order " + juce::String (order.get()); }
        bool canBeAddedToClip() override                  { return false; }
        BusLayout getBusses() const override
        {
            BusLayout b;
            b.inputs.push_back (te::ChannelConfiguration::discreteChannels (inputChannels()));
            b.outputs.push_back (te::ChannelConfiguration::discreteChannels (std::max (1, outputChannels())));
            return b;
        }
        int getNumOutputChannelsGivenInputs (int) override { return std::max (1, outputChannels()); }
        int outputChannels() const { return scene::outputLayout (edit).channels(); }
        int inputChannels() const  { return ambi::channelsForOrder (std::clamp (order.get(), 1, ambi::maxOrder)); }

        juce::CachedValue<int> order;

        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            const auto out = scene::outputLayout (edit);
            const int o = std::clamp (order.get(), 1, ambi::maxOrder);
            const auto key = out.toState().toXmlString() + juce::String (o);
            const int block = std::max (info.blockSizeSamples, 8192);
            std::shared_ptr<ambi::Decoder> d;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                if (key == decoderKey && decoder != nullptr && ! bus.empty() && (int) bus[0].size() >= block) return;
                d = decoder;
            }
            if (key != decoderKey || d == nullptr) d = std::make_shared<ambi::Decoder> (out, o);
            std::vector<std::vector<double>> b ((size_t) d->outputs(), std::vector<double> ((size_t) block, 0.0));
            std::vector<std::vector<float>> in ((size_t) d->inputs(), std::vector<float> ((size_t) block, 0.0f));
            const juce::SpinLock::ScopedLockType sl (lock);
            decoder = d;
            decoderKey = key;
            bus = std::move (b);
            inCopy = std::move (in);
            busPtr.clear(); inPtr.clear();
            for (auto& v : bus) busPtr.push_back (v.data());
            for (auto& v : inCopy) inPtr.push_back (v.data());
        }
        void deinitialise() override {}

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.destBuffer == nullptr || rc.bufferNumSamples <= 0) return;
            const juce::SpinLock::ScopedTryLockType sl (lock);
            auto& buf = *rc.destBuffer;
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || decoder == nullptr || bus.empty() || num > (int) bus[0].size())
            {
                buf.clear (start, num);                       // never the raw harmonics on the speakers
                return;
            }
            const int ins = decoder->inputs(), outs = std::min (decoder->outputs(), buf.getNumChannels());
            for (int c = 0; c < ins; ++c)
            {
                if (c < buf.getNumChannels()) juce::FloatVectorOperations::copy (inPtr[(size_t) c], buf.getReadPointer (c, start), num);
                else juce::FloatVectorOperations::clear (inPtr[(size_t) c], num);
            }
            for (auto* b : busPtr) std::fill (b, b + num, 0.0);
            decoder->process (inPtr.data(), num, busPtr.data());
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                float* o = buf.getWritePointer (c, start);
                if (c >= outs) { juce::FloatVectorOperations::clear (o, num); continue; }
                const double* b = busPtr[(size_t) c];
                for (int i = 0; i < num; ++i) o[i] = std::abs (b[i]) < (double) std::numeric_limits<float>::min() ? 0.0f : (float) b[i];
            }
        }

        void restorePluginStateFromValueTree (const juce::ValueTree& v) override { te::copyPropertiesToCachedValues (v, order); }

    private:
        juce::SpinLock lock;
        std::shared_ptr<ambi::Decoder> decoder;
        juce::String decoderKey;
        std::vector<std::vector<double>> bus;
        std::vector<std::vector<float>> inCopy;
        std::vector<double*> busPtr;
        std::vector<float*> inPtr;
    };

    inline void registerAmbisonicType (te::Engine& engine)
    {
        static std::set<te::Engine*> done;
        if (! done.insert (&engine).second) return;
        engine.getPluginManager().createBuiltInType<AmbisonicBedPlugin>();
    }

    /** Makes a track of `channels` channels (4, 9 or 16: ambiX of order 1, 2 or 3) an ambisonic bed: the plug-in last on
        it, its output to the speaker bus. Anything else is refused, the reason in `error`, and the track is not touched. */
    inline AmbisonicBedPlugin* makeAmbisonicBed (te::Edit& e, te::AudioTrack& t, int channels, juce::UndoManager* um, juce::String& error)
    {
        error.clear();
        const int o = ambi::orderForChannels (channels);
        if (o < 1 || o > ambi::maxOrder)
        {
            error = "An ambisonic bed needs 4, 9 or 16 channels (ambiX of order 1, 2 or 3); this track has " + juce::String (channels) + ".";
            return nullptr;
        }
        auto* bed = rendererOn<AmbisonicBedPlugin> (t);
        if (bed == nullptr)
            if (auto p = e.getPluginCache().createNewPlugin (AmbisonicBedPlugin::xmlTypeName, {}))
            {
                t.pluginList.insertPlugin (p, -1, nullptr);
                bed = dynamic_cast<AmbisonicBedPlugin*> (p.get());
            }
        if (bed == nullptr) { error = "The Ambisonic Bed plug-in could not be made."; return nullptr; }
        bed->order.setValue (o, um);
        if (auto* bus = ensureSpeakerBus (e, um)) outputToBus (t, *bus);
        return bed;
    }
}
