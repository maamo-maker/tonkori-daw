#pragma once

#include "ImmersivePlugins.h"
#include "Ambisonics.h"
#include "NearField.h"

/*  Tonkori Immersive, phase 9 in the session (Build 55, main line): the ambisonic bed.

    A track of 4, 9 or 16 channels holding ambiX (ACN order, SN3D: what B-format import puts on a track) is made an
    ambisonic bed of order 1, 2 or 3: the Ambisonic Bed plug-in, last on the track, decodes it with phase 9's decoder
    (lane B's AllRAD, BS.2127's HOA path) to the session's output layout and plays to the speaker bus, as a bed does.
    The decoder is rebuilt when the output layout changes, off the audio thread; the audio thread never allocates. An
    ambisonic bed is not part of the scene model (ADM export leaves HOA out, as phase 7 does).

    After Build 55 (lane B), the decoder's options, kept with the session and off by default as in EAR:
    - components: the ACN channels a mixed-order source holds ("0,3,1": FuMa's W X Y), decoded for exactly those
      (B-format import sets it); empty, every component of the order.
    - maxRE: maxRE weighting.
    - nfcRefDist (metres; 0 off) and speakerDistance (metres): near-field compensation, each order filtered before
      decoding; its 512 samples of latency go to the engine's delay compensation. */

namespace tonkori::immersive::engine
{
    class AmbisonicBedPlugin : public te::Plugin
    {
    public:
        AmbisonicBedPlugin (te::PluginCreationInfo info) : te::Plugin (info)
        {
            order.referTo (state, "order", getUndoManager(), 1);
            components.referTo (state, "components", getUndoManager(), juce::String());
            maxRE.referTo (state, "maxRE", getUndoManager(), false);
            nfcRefDist.referTo (state, "nfcRefDist", getUndoManager(), 0.0);
            speakerDistance.referTo (state, "speakerDistance", getUndoManager(), 2.0);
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
        juce::CachedValue<juce::String> components;
        juce::CachedValue<bool> maxRE;
        juce::CachedValue<double> nfcRefDist, speakerDistance;

        /** The components decoded: `components` when it names some within the order, else every one. */
        std::vector<int> componentList() const
        {
            const int o = std::clamp (order.get(), 1, ambi::maxOrder);
            std::vector<int> set;
            for (auto& t : juce::StringArray::fromTokens (components.get(), ",", ""))
                if (t.trim().isNotEmpty()) { const int a = t.trim().getIntValue(); if (a >= 0 && a < ambi::channelsForOrder (o)) set.push_back (a); }
            return set.empty() ? ambi::fullSet (o) : set;
        }

        double getLatencySeconds() override
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            return nearField != nullptr && nearField->active() && sampleRate > 0 ? nearField->latency() / sampleRate : 0.0;
        }

        void initialiseWithoutStopping (const te::PluginInitialisationInfo& info) override { initialise (info); }

        void initialise (const te::PluginInitialisationInfo& info) override
        {
            const auto out = scene::outputLayout (edit);
            const int o = std::clamp (order.get(), 1, ambi::maxOrder);
            const auto set = componentList();
            ambi::DecoderOptions opts;
            opts.maxRE = maxRE.get();
            const double r1 = nfcRefDist.get(), r2 = speakerDistance.get();
            const bool nfcOn = r1 > 0 && r2 > 0;
            const auto key = out.toState().toXmlString() + juce::String (o) + "|" + juce::StringArray::fromTokens (components.get(), ",", "").joinIntoString (",")
                             + "|" + juce::String ((int) opts.maxRE) + "|" + (nfcOn ? juce::String (r1) + "/" + juce::String (r2) + "@" + juce::String (info.sampleRate) : juce::String());
            const int block = std::max (info.blockSizeSamples, 8192);
            std::shared_ptr<ambi::Decoder> d;
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                if (key == decoderKey && decoder != nullptr && ! bus.empty() && (int) bus[0].size() >= block) return;
                d = decoder;
            }
            if (key != decoderKey || d == nullptr) d = std::make_shared<ambi::Decoder> (out, set, ambi::Norm::sn3d, opts);
            std::shared_ptr<ambi::nfc::NearField> nf;
            if (nfcOn)
            {
                nf = std::make_shared<ambi::nfc::NearField>();
                nf->prepare (set, r1, r2, info.sampleRate, block);
            }
            std::vector<std::vector<double>> b ((size_t) d->outputs(), std::vector<double> ((size_t) block, 0.0));
            std::vector<std::vector<double>> in ((size_t) d->inputs(), std::vector<double> ((size_t) block, 0.0));
            const juce::SpinLock::ScopedLockType sl (lock);
            decoder = d;
            decoderKey = key;
            nearField = nf;
            sampleRate = info.sampleRate;
            bus = std::move (b);
            inCopy = std::move (in);
            busPtr.clear(); inPtr.clear();
            for (auto& v : bus) busPtr.push_back (v.data());
            for (auto& v : inCopy) inPtr.push_back (v.data());
        }
        void deinitialise() override {}

        /** Main line, 16 Dec: decoded on the graph's 64-bit block, the near-field filter and the decoder in 64-bit. */
        bool takesDoubleBuffers() const override { return true; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            if (rc.bufferNumSamples <= 0) return;
            if (rc.destBufferDouble != nullptr) decode (rc, *rc.destBufferDouble);
            else if (rc.destBuffer != nullptr)  decode (rc, *rc.destBuffer);
        }

        template <typename T>
        void decode (const te::PluginRenderContext& rc, juce::AudioBuffer<T>& buf)
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            const int start = rc.bufferStartSample, num = rc.bufferNumSamples;
            if (! sl.isLocked() || decoder == nullptr || bus.empty() || num > (int) bus[0].size())
            {
                buf.clear (start, num);                       // never the raw harmonics on the speakers
                return;
            }
            const int ins = decoder->inputs(), outs = std::min (decoder->outputs(), buf.getNumChannels());
            const auto& set = decoder->components();
            for (int c = 0; c < ins; ++c)
            {
                const int ch = set[(size_t) c];                  // the decoder's input c is the track's channel (ACN) set[c]
                double* dst = inPtr[(size_t) c];
                if (ch < buf.getNumChannels()) { const T* src = buf.getReadPointer (ch, start); for (int i = 0; i < num; ++i) dst[i] = (double) src[i]; }
                else std::fill (dst, dst + num, 0.0);
            }
            if (nearField != nullptr) nearField->process (inPtr.data(), ins, num);
            for (auto* b : busPtr) std::fill (b, b + num, 0.0);
            decoder->process (inPtr.data(), num, busPtr.data());
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                T* o = buf.getWritePointer (c, start);
                if (c >= outs) { std::fill (o, o + num, (T) 0); continue; }
                const double* b = busPtr[(size_t) c];
                for (int i = 0; i < num; ++i) o[i] = std::abs (b[i]) < (double) std::numeric_limits<float>::min() ? (T) 0 : (T) b[i];
            }
        }

        void restorePluginStateFromValueTree (const juce::ValueTree& v) override { te::copyPropertiesToCachedValues (v, order, components, maxRE, nfcRefDist, speakerDistance); }

    private:
        juce::SpinLock lock;
        std::shared_ptr<ambi::Decoder> decoder;
        std::shared_ptr<ambi::nfc::NearField> nearField;
        double sampleRate = 0;
        juce::String decoderKey;
        std::vector<std::vector<double>> bus;
        std::vector<std::vector<double>> inCopy;
        std::vector<double*> busPtr;
        std::vector<double*> inPtr;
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
