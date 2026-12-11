#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <map>

/*  Tonkori processors: the built-in mixing, mastering and metering set (the Pyramix "native"
    plug-ins, rebuilt). They are juce::AudioPluginInstances made by their own plug-in format
    ("Tonkori"), so the engine hosts them exactly like AU/VST3 plug-ins: automation, sidechain
    routing, delay compensation, state in the session, window per plug-in.

    Every processor shares the common strip of controls a Pyramix plug-in has: bypass (kept in
    circuit, latency included), input and output gain with on/off, per-channel activation (an
    inactive channel passes through, time-aligned), five quick-preset slots, factory and user
    presets, reset, and window scale. */

namespace tonkori::fx
{
    inline const juce::String formatName { "Tonkori" };
    inline const juce::String idPrefix   { "tonkori:" };
    constexpr int maxChannels = 32;

    struct Info
    {
        juce::String id, name, category, equivalent, blurb;
        bool sidechain = false;      // has a key input bus
        bool hasInOut = true;        // shows the input / output gain controls
        int width = 760, height = 420;
    };

    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    struct Preset
    {
        juce::String name;
        std::map<juce::String, float> values;   // parameter id -> plain value (others reset to default)
    };

    //==============================================================================
    // Parameter helpers
    inline juce::String dbText (float v, int)            { return (v > 0 ? "+" : "") + juce::String (v, std::abs (v) < 10 ? 2 : 1) + " dB"; }
    inline juce::String hzText (float v, int)            { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (v, v < 100.0f ? 1 : 0) + " Hz"; }
    inline juce::String msText (float v, int)            { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " ms"; }
    inline juce::String ratioText (float v, int)         { return v >= 99.5f ? juce::String ("inf : 1") : juce::String (v, 2) + " : 1"; }
    inline juce::String qText (float v, int)             { return juce::String (v, v < 10.0f ? 2 : 1); }
    inline juce::String pctText (float v, int)           { return juce::String (v, 0) + " %"; }

    inline juce::NormalisableRange<float> logRange (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    }

    //==============================================================================
    /** The value the DSP reads. Every Tonkori parameter keeps it current itself, whoever sets it and on whichever thread:
        a knob, a preset, the engine's automation, the Assistant.

        The value-tree state keeps a copy of its own for getRawParameterValue(), but that copy follows only changes that
        are announced to the parameter's listeners. The engine sets a hosted parameter with setValue() and announces
        nothing (to a VST3 or an Audio Unit that is the whole message; here the "plug-in" is the processor itself), so
        an automation lane on one of these processors moved the lane's figures and not the sound. */
    struct Mirrored
    {
        std::atomic<float> live { 0.0f };
    };

    class FloatParam final : public juce::AudioParameterFloat, public Mirrored
    {
    public:
        FloatParam (const juce::ParameterID& id, const juce::String& name, juce::NormalisableRange<float> range, float def,
                    const juce::AudioParameterFloatAttributes& attrs)
            : juce::AudioParameterFloat (id, name, std::move (range), def, attrs) { live.store (get()); }
    private:
        void valueChanged (float newValue) override { live.store (newValue, std::memory_order_relaxed); }
    };

    class BoolParam final : public juce::AudioParameterBool, public Mirrored
    {
    public:
        BoolParam (const juce::ParameterID& id, const juce::String& name, bool def) : juce::AudioParameterBool (id, name, def) { live.store (def ? 1.0f : 0.0f); }
    private:
        void valueChanged (bool newValue) override { live.store (newValue ? 1.0f : 0.0f, std::memory_order_relaxed); }
    };

    class ChoiceParam final : public juce::AudioParameterChoice, public Mirrored
    {
    public:
        ChoiceParam (const juce::ParameterID& id, const juce::String& name, const juce::StringArray& choices, int def)
            : juce::AudioParameterChoice (id, name, choices, def) { live.store ((float) getIndex()); }
    private:
        void valueChanged (int newValue) override { live.store ((float) newValue, std::memory_order_relaxed); }
    };

    /** The atomic the DSP reads for a parameter: its own live value (see Mirrored), or the state's copy for a parameter
        that is not one of these. */
    inline std::atomic<float>* liveValue (const juce::AudioProcessorValueTreeState& s, const juce::String& id)
    {
        if (auto* m = dynamic_cast<Mirrored*> (s.getParameter (id))) return &m->live;
        return s.getRawParameterValue (id);
    }

    inline std::unique_ptr<FloatParam> floatParam (const juce::String& id, const juce::String& name,
                                                   juce::NormalisableRange<float> range, float def,
                                                   std::function<juce::String (float, int)> text = {},
                                                   const juce::String& label = {})
    {
        auto attrs = juce::AudioParameterFloatAttributes().withLabel (label);
        if (text) attrs = attrs.withStringFromValueFunction (text);
        return std::make_unique<FloatParam> (juce::ParameterID { id, 1 }, name, range, def, attrs);
    }

    inline std::unique_ptr<FloatParam> dbParam (const juce::String& id, const juce::String& name,
                                                float lo, float hi, float def)
    {
        return floatParam (id, name, { lo, hi, 0.01f }, def, dbText, "dB");
    }

    inline std::unique_ptr<BoolParam> boolParam (const juce::String& id, const juce::String& name, bool def)
    {
        return std::make_unique<BoolParam> (juce::ParameterID { id, 1 }, name, def);
    }

    inline std::unique_ptr<ChoiceParam> choiceParam (const juce::String& id, const juce::String& name,
                                                     const juce::StringArray& choices, int def)
    {
        return std::make_unique<ChoiceParam> (juce::ParameterID { id, 1 }, name, choices, def);
    }

    //==============================================================================
    class Processor : public juce::AudioPluginInstance,
                      private juce::AsyncUpdater
    {
    public:
        Processor (const Info& i, Layout layout)
            : juce::AudioPluginInstance (makeBuses (i)),
              info (i),
              apvts (*this, nullptr, "TonkoriFX", addCommon (std::move (layout)))
        {
            bypassParam = liveValue (apvts, "bypass");
            inParam = liveValue (apvts, "in");
            outParam = liveValue (apvts, "out");
            inOnParam = liveValue (apvts, "inOn");
            outOnParam = liveValue (apvts, "outOn");
            apvts.state.setProperty ("channelMask", (juce::int64) 0xffffffff, nullptr);
        }

        const Info info;
        juce::AudioProcessorValueTreeState apvts;

        //==============================================================================
        // To implement
        virtual void prepare (double rate, int maxBlock, int numChannels) = 0;
        /** io holds the main channels (after input gain); key the sidechain, or null. */
        virtual void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) = 0;
        virtual void resetState() {}
        /** 64-bit: a processor that returns true here and overrides the double process() is run
            by the host in double precision, end to end through its input/output gain and bypass. */
        virtual bool processesInDouble() const { return false; }
        virtual void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) { juce::ignoreUnused (io, key); }
        virtual int currentLatency() const { return 0; }
        virtual std::unique_ptr<juce::Component> createPanel() = 0;
        virtual std::vector<Preset> factoryPresets() const { return {}; }
        /** Extra non-parameter state written next to the parameters (maps, learnt values...). */
        virtual void writeExtraState (juce::ValueTree&) const {}
        virtual void readExtraState (const juce::ValueTree&) {}

        //==============================================================================
        /** A parameter's value; 0 for an id the processor doesn't have (a programming error, never a crash). */
        float raw (const char* id) const
        {
            if (auto* p = liveValue (apvts, id)) return p->load();
            jassertfalse;
            return 0.0f;
        }
        std::atomic<float>* rawPtr (const char* id) const { return liveValue (apvts, id); }
        int numMainChannels() const noexcept { return mainChannels; }
        double rate() const noexcept { return sampleRate; }

        juce::uint32 getChannelMask() const noexcept { return channelMask.load(); }
        void setChannelMask (juce::uint32 m)
        {
            channelMask = m;
            apvts.state.setProperty ("channelMask", (juce::int64) m, nullptr);
        }

        /** Reported latency follows currentLatency() (updated on the message thread). */
        void latencyMayHaveChanged() { triggerAsyncUpdate(); }

        //==============================================================================
        // Presets
        juce::ValueTree parameterSnapshot() const
        {
            juce::ValueTree t ("Snapshot");
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (rp->getParameterID() != "bypass")
                        t.setProperty (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()), nullptr);
            return t;
        }

        void applySnapshot (const juce::ValueTree& t)
        {
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (t.hasProperty (rp->getParameterID()))
                        rp->setValueNotifyingHost (rp->convertTo0to1 ((float) (double) t[rp->getParameterID()]));
        }

        void applyPreset (const Preset& pr)
        {
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    if (rp->getParameterID() == "bypass") continue;
                    auto it = pr.values.find (rp->getParameterID());
                    rp->setValueNotifyingHost (it != pr.values.end() ? rp->convertTo0to1 (it->second) : rp->getDefaultValue());
                }
        }

        void resetToDefaults() { applyPreset ({}); }

        bool quickSlotUsed (int slot) const   { return apvts.state.getChildWithName ("Slot" + juce::String (slot)).isValid(); }
        void storeQuickSlot (int slot)
        {
            auto name = "Slot" + juce::String (slot);
            apvts.state.removeChild (apvts.state.getChildWithName (name), nullptr);
            auto snap = parameterSnapshot();
            juce::ValueTree t (name);
            t.copyPropertiesFrom (snap, nullptr);
            apvts.state.appendChild (t, nullptr);
        }
        void recallQuickSlot (int slot)
        {
            auto t = apvts.state.getChildWithName ("Slot" + juce::String (slot));
            if (t.isValid()) applySnapshot (t);
        }

        juce::File userPresetFolder() const
        {
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("Tonkori DAW").getChildFile ("Presets").getChildFile (info.id);
        }

        bool saveUserPreset (const juce::String& name)
        {
            auto f = userPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".tkpreset");
            f.getParentDirectory().createDirectory();
            auto snap = parameterSnapshot();
            juce::ValueTree t ("TonkoriPreset");
            t.setProperty ("processor", info.id, nullptr);
            t.setProperty ("name", name, nullptr);
            t.appendChild (snap, nullptr);
            if (auto xml = t.createXml()) return xml->writeTo (f);
            return false;
        }

        bool loadUserPreset (const juce::File& f)
        {
            if (auto xml = juce::XmlDocument::parse (f))
            {
                auto t = juce::ValueTree::fromXml (*xml);
                if (t.hasType ("TonkoriPreset") && t["processor"].toString() == info.id)
                {
                    resetToDefaults();
                    applySnapshot (t.getChildWithName ("Snapshot"));
                    return true;
                }
            }
            return false;
        }

        //==============================================================================
        // AudioPluginInstance
        void fillInPluginDescription (juce::PluginDescription& d) const override
        {
            d.name = info.name;
            d.descriptiveName = info.name + " (Tonkori)";
            d.pluginFormatName = formatName;
            d.category = info.category;
            d.manufacturerName = "Tonkori";
            d.version = "1.0";
            d.fileOrIdentifier = idPrefix + info.id;
            d.uniqueId = d.deprecatedUid = (int) (juce::DefaultHashFunctions::generateHash (info.id, 0x7fffffff) | 0x10000000);
            d.isInstrument = false;
            d.numInputChannels = 2;
            d.numOutputChannels = 2;
            d.hasSharedContainer = false;
            d.hasARAExtension = false;
            d.lastFileModTime = juce::Time (2026, 11, 4, 0, 0);
            d.lastInfoUpdateTime = juce::Time (2026, 11, 4, 0, 0);
        }

        const juce::String getName() const override        { return info.name; }
        bool acceptsMidi() const override                   { return false; }
        bool producesMidi() const override                  { return false; }
        double getTailLengthSeconds() const override        { return 0.0; }
        int getNumPrograms() override                       { return 1; }
        int getCurrentProgram() override                    { return 0; }
        void setCurrentProgram (int) override               {}
        const juce::String getProgramName (int) override    { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        bool hasEditor() const override                     { return true; }
        juce::AudioProcessorEditor* createEditor() override;
        juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

        bool isBusesLayoutSupported (const BusesLayout& l) const override
        {
            const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
            if (in != out || in.isDisabled() || in.size() > maxChannels) return false;
            if (l.inputBuses.size() > 1)
            {
                const auto key = l.getChannelSet (true, 1);
                if (! key.isDisabled() && key.size() > maxChannels) return false;
            }
            return true;
        }

        void prepareToPlay (double rate, int maxBlock) override
        {
            sampleRate = rate;
            blockSize = juce::jmax (1, maxBlock);
            mainChannels = juce::jmax (1, getMainBusNumOutputChannels());
            dry.setSize (mainChannels, blockSize, false, true, true);
            if (processesInDouble()) dryD.setSize (mainChannels, blockSize, false, true, true);
            dryDelay.assign ((size_t) mainChannels, {});
            inGain.reset (rate, 0.02); outGain.reset (rate, 0.02);
            inGain.setCurrentAndTargetValue (gainNow (inOnParam, inParam));
            outGain.setCurrentAndTargetValue (gainNow (outOnParam, outParam));
            bypassMix.reset (rate, 0.01);
            bypassMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);
            channelMask = (juce::uint32) (juce::int64) apvts.state.getProperty ("channelMask", (juce::int64) 0xffffffff);
            prepare (rate, blockSize, mainChannels);
            resizeDryDelay();
            setLatencySamples (currentLatency());
        }

        void releaseResources() override {}

        bool supportsDoublePrecisionProcessing() const override { return processesInDouble(); }

        void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override  { runBlock (buffer, dry); }
        void processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) override { runBlock (buffer, dryD); }

        /** The common strip around process(): dry copy, input gain, the processor, output gain,
            inactive channels, bypass crossfade. The same arithmetic in either precision. */
        template <typename T>
        void runBlock (juce::AudioBuffer<T>& buffer, juce::AudioBuffer<T>& dryBuf)
        {
            juce::ScopedNoDenormals nd;
            const int n = buffer.getNumSamples();
            const int ch = juce::jmin (mainChannels, buffer.getNumChannels());
            if (n > dryBuf.getNumSamples() || dryBuf.getNumChannels() < mainChannels) dryBuf.setSize (mainChannels, juce::jmax (n, blockSize), false, true, true);

            juce::AudioBuffer<T> io (buffer.getArrayOfWritePointers(), ch, n);

            const juce::AudioBuffer<T>* keyPtr = nullptr;
            juce::AudioBuffer<T> key;
            if (info.sidechain && getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
            {
                const int k0 = getChannelIndexInProcessBlockBuffer (true, 1, 0);
                const int kn = getBus (true, 1)->getNumberOfChannels();
                if (kn > 0 && k0 + kn <= buffer.getNumChannels())
                {
                    key = juce::AudioBuffer<T> (buffer.getArrayOfWritePointers() + k0, kn, n);
                    keyPtr = &key;
                }
            }

            // dry copy (time-aligned with the processing latency)
            for (int c = 0; c < ch; ++c) dryBuf.copyFrom (c, 0, io, c, 0, n);
            delayDry (dryBuf, ch, n);

            inGain.setTargetValue (gainNow (inOnParam, inParam));
            if (inGain.isSmoothing() || std::abs (inGain.getTargetValue() - 1.0f) > 1e-6f)
                applyGain (inGain, io, n);

            process (io, keyPtr);

            outGain.setTargetValue (gainNow (outOnParam, outParam));
            if (outGain.isSmoothing() || std::abs (outGain.getTargetValue() - 1.0f) > 1e-6f)
                applyGain (outGain, io, n);

            // inactive channels pass through
            const auto mask = channelMask.load();
            if (mask != 0xffffffff)
                for (int c = 0; c < ch; ++c)
                    if ((mask & (1u << (unsigned) juce::jmin (c, 31))) == 0) io.copyFrom (c, 0, dryBuf, c, 0, n);

            // bypass: crossfade to the delayed dry signal
            bypassMix.setTargetValue (bypassParam->load() > 0.5f ? 1.0f : 0.0f);
            if (bypassMix.isSmoothing() || bypassMix.getTargetValue() > 0.5f)
            {
                for (int i = 0; i < n; ++i)
                {
                    const T b = (T) bypassMix.getNextValue();
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        d[i] = d[i] * ((T) 1 - b) + dryBuf.getSample (c, i) * b;
                    }
                }
            }

            if (currentLatency() != reportedLatency) latencyMayHaveChanged();
        }

        using juce::AudioPluginInstance::processBlock;

        void getStateInformation (juce::MemoryBlock& mb) override
        {
            auto s = apvts.copyState();
            // each value from the parameter itself: the state's own copy does not hear what the engine sets (see Mirrored)
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (auto child = s.getChildWithProperty ("id", rp->getParameterID()); child.isValid())
                        child.setProperty ("value", rp->convertFrom0to1 (rp->getValue()), nullptr);
            s.setProperty ("tkVersion", 1, nullptr);
            juce::ValueTree extra ("Extra");
            writeExtraState (extra);
            s.removeChild (s.getChildWithName ("Extra"), nullptr);
            s.appendChild (extra, nullptr);
            if (auto xml = s.createXml()) copyXmlToBinary (*xml, mb);
        }

        void setStateInformation (const void* data, int size) override
        {
            if (auto xml = getXmlFromBinary (data, size))
            {
                auto t = juce::ValueTree::fromXml (*xml);
                if (t.hasType (apvts.state.getType()))
                {
                    apvts.replaceState (t);
                    // and each parameter told its value outright: the state compares with its own copy, which may be behind
                    for (auto* p : getParameters())
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                            if (auto child = apvts.state.getChildWithProperty ("id", rp->getParameterID()); child.isValid() && child.hasProperty ("value"))
                            {
                                const float wanted = rp->convertTo0to1 ((float) (double) child["value"]);
                                if (std::abs (wanted - rp->getValue()) > 1.0e-7f) rp->setValueNotifyingHost (wanted);
                            }
                    channelMask = (juce::uint32) (juce::int64) apvts.state.getProperty ("channelMask", (juce::int64) 0xffffffff);
                    readExtraState (apvts.state.getChildWithName ("Extra"));
                }
            }
        }

        /** Meter data for the editor's in/out meters (peak since last read, per channel 0/1). */
        struct IoMeter { std::atomic<float> in { 0 }, out { 0 }; };

    protected:
        double sampleRate = 48000;
        int blockSize = 512, mainChannels = 2;

    private:
        std::atomic<float>* bypassParam = nullptr, * inParam = nullptr, * outParam = nullptr, * inOnParam = nullptr, * outOnParam = nullptr;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inGain { 1.0f }, outGain { 1.0f };
        juce::SmoothedValue<float> bypassMix;
        juce::AudioBuffer<float> dry;
        juce::AudioBuffer<double> dryD;
        std::vector<std::vector<double>> dryDelay;           // double: holds either precision exactly
        int dryDelayPos = 0, dryDelayLen = 0;
        std::atomic<int> reportedLatency { 0 };              // written on the message thread, compared on the audio thread
        std::atomic<juce::uint32> channelMask { 0xffffffff };

        static float gainNow (std::atomic<float>* on, std::atomic<float>* db)
        {
            return on->load() > 0.5f ? juce::Decibels::decibelsToGain (db->load()) : 1.0f;
        }

        void resizeDryDelay()
        {
            dryDelayLen = juce::jmax (0, currentLatency());
            for (auto& d : dryDelay) d.assign ((size_t) dryDelayLen + 1, 0.0f);
            dryDelayPos = 0;
        }

        template <typename T>
        static void applyGain (juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative>& g, juce::AudioBuffer<T>& io, int n)
        {
            if constexpr (std::is_same_v<T, float>) g.applyGain (io, n);
            else
            {
                if (! g.isSmoothing()) { io.applyGain (0, n, (T) g.getTargetValue()); return; }
                for (int i = 0; i < n; ++i)
                {
                    const T v = (T) g.getNextValue();
                    for (int c = 0; c < io.getNumChannels(); ++c) io.getWritePointer (c)[i] *= v;
                }
            }
        }

        template <typename T>
        void delayDry (juce::AudioBuffer<T>& dryBuf, int ch, int n)
        {
            const int L = currentLatency();
            if (L <= 0) return;
            if (L != dryDelayLen) resizeDryDelay();   // (rare: latency changed; costs one allocation)
            const int len = dryDelayLen + 1;
            int pos = dryDelayPos;
            for (int c = 0; c < ch; ++c)
            {
                auto& line = dryDelay[(size_t) c];
                auto* d = dryBuf.getWritePointer (c);
                pos = dryDelayPos;
                for (int i = 0; i < n; ++i)
                {
                    line[(size_t) pos] = (double) d[i];
                    const int rp = pos - L < 0 ? pos - L + len : pos - L;
                    d[i] = (T) line[(size_t) rp];
                    pos = pos + 1 == len ? 0 : pos + 1;
                }
            }
            dryDelayPos = pos;
        }

        void handleAsyncUpdate() override
        {
            reportedLatency = currentLatency();
            setLatencySamples (reportedLatency.load());
        }

        static BusesProperties makeBuses (const Info& i)
        {
            auto b = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
            if (i.sidechain) b = b.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
            return b;
        }

        static Layout addCommon (Layout l)
        {
            l.add (boolParam ("bypass", "Bypass", false));
            l.add (dbParam ("in", "Input gain", -24.0f, 24.0f, 0.0f));
            l.add (boolParam ("inOn", "Input gain on", true));
            l.add (dbParam ("out", "Output gain", -24.0f, 24.0f, 0.0f));
            l.add (boolParam ("outOn", "Output gain on", true));
            return l;
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
    };

    //==============================================================================
    /** The catalogue (FxRegistry.cpp). */
    struct Entry { Info info; std::function<std::unique_ptr<Processor>()> create; };
    const std::vector<Entry>& catalogue();
    std::unique_ptr<Processor> create (const juce::String& idOrIdentifier);

    /** Adds every processor's description to a known-plug-in list (idempotent). */
    inline void registerAll (juce::KnownPluginList& list)
    {
        for (auto& e : catalogue())
        {
            if (list.getTypeForFile (idPrefix + e.info.id) != nullptr) continue;
            if (auto p = e.create())
            {
                juce::PluginDescription d;
                p->fillInPluginDescription (d);
                list.addType (d);
            }
        }
    }

    //==============================================================================
    class Format : public juce::AudioPluginFormat
    {
    public:
        juce::String getName() const override { return formatName; }

        void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& out, const juce::String& id) override
        {
            if (auto p = create (id))
            {
                auto* d = new juce::PluginDescription();
                p->fillInPluginDescription (*d);
                out.add (d);
            }
        }

        bool fileMightContainThisPluginType (const juce::String& id) override   { return id.startsWith (idPrefix); }
        juce::String getNameOfPluginFromIdentifier (const juce::String& id) override
        {
            for (auto& e : catalogue()) if (idPrefix + e.info.id == id) return e.info.name;
            return id;
        }
        bool pluginNeedsRescanning (const juce::PluginDescription&) override    { return false; }
        bool doesPluginStillExist (const juce::PluginDescription& d) override  { return create (d.fileOrIdentifier) != nullptr; }
        bool canScanForPlugins() const override                                 { return false; }
        bool isTrivialToScan() const override                                   { return true; }
        juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override
        {
            juce::StringArray s;
            for (auto& e : catalogue()) s.add (idPrefix + e.info.id);
            return s;
        }
        juce::FileSearchPath getDefaultLocationsToSearch() override             { return {}; }
        bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

    protected:
        void createPluginInstance (const juce::PluginDescription& d, double rate, int block, PluginCreationCallback cb) override
        {
            if (auto p = create (d.fileOrIdentifier))
            {
                p->setRateAndBufferSizeDetails (rate, block);
                cb (std::move (p), {});
            }
            else cb (nullptr, "Unknown Tonkori processor: " + d.fileOrIdentifier);
        }
    };

    /** True if this plug-in instance is one of ours. */
    inline Processor* asTonkori (juce::AudioProcessor* p) { return dynamic_cast<Processor*> (p); }
}
