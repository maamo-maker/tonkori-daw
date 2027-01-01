#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <map>
#include "../util/NumberText.h"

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
        /** What it is to the host (Miniatures stage 2, the instrument path): an effect (audio in, audio out), an
            instrument (notes in, audio out) or a note tool (notes in, notes out, before an instrument). */
        enum class Kind { effect, instrument, noteTool };

        juce::String id, name, category, equivalent, blurb;
        Kind kind = Kind::effect;
        // An instrument's place in the plug-in library's Instruments menu ("Guitar & Strings" ...); empty for effects.
        juce::String libraryCategory;
        bool sidechain = false;      // has a key input bus
        bool hasInOut = true;        // shows the input / output gain controls
        int width = 760, height = 420;
        // A long name: the rest of it, shown under the name in the processor's own window only (menus, slots and
        // lanes keep the short name). Empty for most.
        juce::String titleTail;
        // Names it had before: search finds it by them (sessions that saved one load by id regardless).
        juce::StringArray formerly;
        // A mark drawn before the name in the window's header and in insert slots; null for none.
        void (*emblem) (juce::Graphics&, juce::Rectangle<float>, juce::Colour) = nullptr;

        /** The name in full, for descriptions and search: the name, then the tail. */
        juce::String fullName() const { return titleTail.isEmpty() ? name : name + " " + titleTail; }
    };

    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    struct Preset
    {
        juce::String name;
        std::map<juce::String, float> values;   // parameter id -> plain value (others reset to default)
        // Build 57: what the browser shows (docs/PRESETS.md). Factory presets come from resources/presets/<id>.json.
        juce::String category, description, basis;
        juce::StringArray tags;
        juce::StringArray formerly;               // names it had before (templates and saved work may use them)
        bool answersTo (const juce::String& n) const { return name == n || formerly.contains (n); }
    };

    /** The factory presets in resources/presets/<pluginId>.json, compiled into the app (src/fx/FxPresets.cpp). Empty
        for a plug-in without a file. A file that does not parse gives nothing, and presetFileProblems() says why. */
    std::vector<Preset> libraryPresets (const juce::String& pluginId);
    /** Every factory preset file's problems, "<file>: <reason>" (the self-test's group 115 lists them). */
    juce::StringArray presetFileProblems();
    /** The plug-in ids that have a factory preset file. */
    juce::StringArray presetFileIds();
    /** The text of a file bundled with the presets (resources/presets or resources/chains), by its file name; empty if none. */
    juce::String bundledFile (const juce::String& fileName);
    /** The categories a preset may have, in the browser's order (docs/PRESETS.md). */
    const juce::StringArray& presetCategories();

    //==============================================================================
    // Parameter helpers
    inline juce::String dbText (float v, int)            { return (v > 0 ? "+" : "") + juce::String (v, std::abs (v) < 10 ? 2 : 1) + " dB"; }
    inline juce::String hzText (float v, int)            { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : tonkori::numbers::fixed (v, v < 100.0f ? 1 : 0) + " Hz"; }
    inline juce::String msText (float v, int)            { return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : tonkori::numbers::fixed (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " ms"; }
    inline juce::String ratioText (float v, int)         { return v >= 99.5f ? juce::String ("inf : 1") : juce::String (v, 2) + " : 1"; }
    inline juce::String qText (float v, int)             { return juce::String (v, v < 10.0f ? 2 : 1); }
    inline juce::String pctText (float v, int)           { return tonkori::numbers::upTo (v, 1) + " %"; }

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

        /** Set by Tonkori (tonkori::bypass::connect) when the effect's window opens: true while the host has the effect
            resting off its graph (switched out at the console, costing nothing), so the window's Bypass shows on; and
            the window's Bypass, clicked then, asks the host to bring it in. Empty outside Tonkori. Message thread. */
        std::function<bool()> hostResting;
        std::function<void()> bringIn;

        /** What the window's Bypass shows: the effect's own Bypass, or the host's rest. */
        bool bypassShown() const
        {
            const auto* b = apvts.getRawParameterValue ("bypass");
            return (b != nullptr && b->load() >= 0.5f) || (hostResting != nullptr && hostResting());
        }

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
        /** Factory presets: by default this plug-in's file in resources/presets (Build 57). */
        virtual std::vector<Preset> factoryPresets() const { return libraryPresets (info.id); }
        /** Extra non-parameter state written next to the parameters (maps, learnt values...). */
        virtual void writeExtraState (juce::ValueTree&) const {}

        //==============================================================================
        // What the figure in the window is told (src/fx/figure): the machine that does with its parts what this does with the sound.
        /** How much it changes the gain at this moment, dB. */
        virtual float gainNowDb() const { return 0.0f; }
        /** What it does to a pitch, dB. */
        virtual double curveNowDb (double hz) const { juce::ignoreUnused (hz); return 0.0; }
        double rateNow() const { return sampleRate; }
        /** Up to thirty-two numbers of its own that its figure shows: what tell() last said, unless it says it otherwise. Any thread. */
        virtual void tellFigure (std::array<float, 32>& to) const { for (size_t k = 0; k < to.size(); ++k) to[k] = told[k].load (std::memory_order_relaxed); }
        void tell (int which, double value) noexcept { told[(size_t) which].store ((float) value, std::memory_order_relaxed); }
        std::array<std::atomic<float>, 32> told {};

        /** The last moment of the sound, before and after: kept only while a window looks. Written by the audio thread, read by
            the window's drawing thread. */
        struct Heard
        {
            static constexpr int size = 8192;
            std::array<std::array<std::atomic<float>, size>, 4> of {};           // in left, in right, out left, out right
            std::atomic<juce::uint32> at { 0 };
        };
        const Heard* watch (bool on)
        {
            if (on && heardKept == nullptr) heardKept = std::make_unique<Heard>();
            heard.store (on ? heardKept.get() : nullptr, std::memory_order_release); return heardKept.get();
        }

        virtual void readExtraState (const juce::ValueTree&) {}
        /** A setting that stays as it is while presets, quick presets and Reset come and go (Nomos' padlocks). */
        virtual bool keptOnLoad (const juce::String& parameterId) const { juce::ignoreUnused (parameterId); return false; }
        /** What one of your presets carries besides the parameters (Nomos' memory keys and imported waves). */
        virtual void writePresetState (juce::ValueTree&) const {}
        virtual void readPresetState (const juce::ValueTree&) {}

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
                    if (t.hasProperty (rp->getParameterID()) && ! keptOnLoad (rp->getParameterID()))
                        rp->setValueNotifyingHost (rp->convertTo0to1 ((float) (double) t[rp->getParameterID()]));
        }

        void applyPreset (const Preset& pr)
        {
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    if (rp->getParameterID() == "bypass" || keptOnLoad (rp->getParameterID())) continue;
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

        juce::File userPresetFile (const juce::String& name) const
        {
            return userPresetFolder().getChildFile (juce::File::createLegalFileName (name) + ".tkpreset");
        }

        /** Your presets for this plug-in, by name. */
        juce::Array<juce::File> userPresetFiles() const
        {
            auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.tkpreset");
            files.sort();
            return files;
        }

        bool saveUserPreset (const juce::String& name, const juce::String& description = {})
        {
            auto f = userPresetFile (name);
            f.getParentDirectory().createDirectory();
            auto snap = parameterSnapshot();
            juce::ValueTree t ("TonkoriPreset");
            t.setProperty ("processor", info.id, nullptr);
            t.setProperty ("name", name, nullptr);
            if (description.isNotEmpty()) t.setProperty ("description", description, nullptr);
            t.appendChild (snap, nullptr);
            writePresetState (t);
            if (auto xml = t.createXml())
                if (xml->writeTo (f)) { markPreset (name, "Yours"); return true; }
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
                    readPresetState (t);
                    applySnapshot (t.getChildWithName ("Snapshot"));
                    markPreset (t["name"].toString().isNotEmpty() ? t["name"].toString() : f.getFileNameWithoutExtension(), "Yours");
                    return true;
                }
            }
            return false;
        }

        bool renameUserPreset (const juce::File& f, const juce::String& newName)
        {
            auto dest = userPresetFile (newName);
            if (newName.trim().isEmpty() || dest.exists() || ! f.existsAsFile()) return false;
            if (auto xml = juce::XmlDocument::parse (f))
            {
                xml->setAttribute ("name", newName);
                if (! xml->writeTo (dest)) return false;
                f.deleteFile();
                if (currentPresetName() == f.getFileNameWithoutExtension()) markPreset (newName, "Yours");
                return true;
            }
            return false;
        }

        bool deleteUserPreset (const juce::File& f) { return f.existsAsFile() && (f.moveToTrash() || f.deleteFile()); }

        //==============================================================================
        /** The preset last loaded, kept with the session; and whether any setting has moved since ("modified"). */
        void applyFactoryPreset (const Preset& pr)
        {
            applyPreset (pr);
            markPreset (pr.name, "Factory");
        }
        juce::String currentPresetName() const { return apvts.state.getProperty ("tkPresetName").toString(); }
        bool currentPresetModified() const
        {
            auto base = apvts.state.getChildWithName ("tkPresetBase");
            if (! base.isValid() || currentPresetName().isEmpty()) return false;
            auto now = parameterSnapshot();
            for (int i = 0; i < now.getNumProperties(); ++i)
            {
                const auto id = now.getPropertyName (i);
                const double a = (double) now[id], b = (double) base.getProperty (id, a);
                if (std::abs (a - b) > 1.0e-4 * std::max (1.0, std::abs (b))) return true;
            }
            return false;
        }
        void markPreset (const juce::String& name, const juce::String& source)
        {
            apvts.state.setProperty ("tkPresetName", name, nullptr);
            apvts.state.setProperty ("tkPresetSource", source, nullptr);
            apvts.state.removeChild (apvts.state.getChildWithName ("tkPresetBase"), nullptr);
            auto base = parameterSnapshot();
            juce::ValueTree t ("tkPresetBase");
            t.copyPropertiesFrom (base, nullptr);
            apvts.state.appendChild (t, nullptr);
        }

        /** Every preset in the order the browser steps through them: factory, then yours. */
        struct PresetEntry { juce::String name, category, description, basis; bool factory = true; Preset preset; juce::File file; };
        std::vector<PresetEntry> allPresetEntries() const
        {
            std::vector<PresetEntry> v;
            for (auto& pr : factoryPresets()) v.push_back ({ pr.name, pr.category, pr.description, pr.basis, true, pr, {} });
            for (auto& f : userPresetFiles())
            {
                juce::String desc;
                if (auto xml = juce::XmlDocument::parse (f)) desc = xml->getStringAttribute ("description");
                v.push_back ({ f.getFileNameWithoutExtension(), "Yours", desc, {}, false, {}, f });
            }
            return v;
        }
        void loadEntry (const PresetEntry& e)
        {
            if (e.factory) applyFactoryPreset (e.preset);
            else loadUserPreset (e.file);
        }
        /** Steps to the next (or previous) preset after the current one, wrapping round. */
        void stepPreset (int direction)
        {
            auto all = allPresetEntries();
            if (all.empty()) return;
            int at = -1;
            for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].name == currentPresetName()) { at = i; break; }
            const int n = (int) all.size();
            const int next = at < 0 ? (direction > 0 ? 0 : n - 1) : ((at + direction) % n + n) % n;
            loadEntry (all[(size_t) next]);
        }

        //==============================================================================
        // AudioPluginInstance
        void fillInPluginDescription (juce::PluginDescription& d) const override
        {
            d.name = info.name;
            d.descriptiveName = info.fullName() + " (Tonkori" + (info.formerly.isEmpty() ? juce::String() : "; formerly " + info.formerly.joinIntoString (", ")) + ")";
            d.pluginFormatName = formatName;
            d.category = info.category;
            d.manufacturerName = "Tonkori";
            d.version = "1.0";
            d.fileOrIdentifier = idPrefix + info.id;
            d.uniqueId = d.deprecatedUid = (int) (juce::DefaultHashFunctions::generateHash (info.id, 0x7fffffff) | 0x10000000);
            d.isInstrument = info.kind == Info::Kind::instrument;
            if (info.kind == Info::Kind::instrument && info.libraryCategory.isNotEmpty()) d.category = info.libraryCategory;
            if (info.kind == Info::Kind::noteTool) d.category = "MIDI " + info.category;     // the library's MIDI effects
            d.numInputChannels = info.kind == Info::Kind::instrument ? 0 : 2;     // an instrument leaves the audio on its track alone (engine patch 0042)
            d.numOutputChannels = 2;
            d.hasSharedContainer = false;
            d.hasARAExtension = false;
            d.lastFileModTime = juce::Time (2026, 11, 4, 0, 0);
            d.lastInfoUpdateTime = juce::Time (2026, 11, 4, 0, 0);
        }

        const juce::String getName() const override        { return info.name; }
        bool acceptsMidi() const override                   { return info.kind != Info::Kind::effect || handsAnswerMidi(); }
        bool producesMidi() const override                  { return info.kind == Info::Kind::noteTool; }
        /** A note tool's output is notes and its audio passes untouched: the host gives it no Dry/Wet (patch 0032). */
        bool isMidiEffect() const override                  { return info.kind == Info::Kind::noteTool; }
        /** Whether an effect's hands are held by MIDI notes (the Miniatures'). */
        virtual bool handsAnswerMidi() const                { return false; }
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
            bypassMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 1.0 : 0.0);
            channelMask = (juce::uint32) (juce::int64) apvts.state.getProperty ("channelMask", (juce::int64) 0xffffffff);
            prepare (rate, blockSize, mainChannels);
            resizeDryDelay();
            setLatencySamples (currentLatency());
        }

        void releaseResources() override {}

        /** The host's reset: the processor plays as one just prepared (group 224). The engine calls it before every
            render (Renderer::flushAllPlugins) and prepares again only if the rate or block changed, so without it an
            export began with whatever the session's playback had left: envelopes, phases, filter and noise states.
            It also calls it as an effect is switched in or out, holding the processing lock the audio thread waits on:
            so the running state only, nothing allocated and nothing designed again (preparing again took up to 121 ms,
            Binaural's). Each processor clears its own in resetState(). */
        void reset() override
        {
            inGain.setCurrentAndTargetValue (gainNow (inOnParam, inParam));
            outGain.setCurrentAndTargetValue (gainNow (outOnParam, outParam));
            bypassMix.setCurrentAndTargetValue (bypassParam->load() > 0.5f ? 1.0 : 0.0);
            for (auto& d : dryDelay) std::fill (d.begin(), d.end(), 0.0);
            dryDelayPos = 0;
            resetState();
        }

        bool supportsDoublePrecisionProcessing() const override { return processesInDouble(); }

        void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
        {
            blocks32.fetch_add (1, std::memory_order_relaxed);
            midiNow = &midi;
            runBlock (buffer, dry);
            midiNow = nullptr;
        }
        void processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi) override
        {
            blocks64.fetch_add (1, std::memory_order_relaxed);
            midiNow = &midi;
            runBlock (buffer, dryD);
            midiNow = nullptr;
        }

        /** The block's MIDI, while process() runs (audio thread); null otherwise. Events are at their samples. A note
            tool may change it: what it leaves goes on to the next plug-in. */
        juce::MidiBuffer* blockMidi() const noexcept { return midiNow; }

        /** Blocks run in each precision (main line, 16 Dec: the self-test's proof that the engine hands every Tonkori
            processor the 64-bit block and none falls back to 32-bit). */
        std::atomic<juce::int64> blocks32 { 0 }, blocks64 { 0 };

    private:
        juce::MidiBuffer* midiNow = nullptr;

    public:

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
            // a trim within 1e-6 of unity is unity: the 0.01 dB snap reads 0 dB back as -5.36e-7 dB on the Mac
            if (inGain.isSmoothing() || std::abs (inGain.getTargetValue() - 1.0) > 1e-6)
                applyGain (inGain, io, n);

            auto* const listener = heard.load (std::memory_order_acquire);
            if (listener != nullptr) keep (*listener, io, ch, n, 0);

            process (io, keyPtr);

            outGain.setTargetValue (gainNow (outOnParam, outParam));
            if (outGain.isSmoothing() || std::abs (outGain.getTargetValue() - 1.0) > 1e-6)
                applyGain (outGain, io, n);

            // inactive channels pass through
            const auto mask = channelMask.load();
            if (mask != 0xffffffff)
                for (int c = 0; c < ch; ++c)
                    if ((mask & (1u << (unsigned) juce::jmin (c, 31))) == 0) io.copyFrom (c, 0, dryBuf, c, 0, n);

            // bypass: crossfade to the delayed dry signal
            bypassMix.setTargetValue (bypassParam->load() > 0.5f ? 1.0 : 0.0);
            if (bypassMix.isSmoothing() || bypassMix.getTargetValue() > 0.5f)
            {
                for (int i = 0; i < n; ++i)
                {
                    const double b = bypassMix.getNextValue();
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        d[i] = (T) ((double) d[i] * (1.0 - b) + (double) dryBuf.getSample (c, i) * b);
                    }
                }
            }

            if (listener != nullptr) keep (*listener, io, ch, n, 2);

            if (currentLatency() != reportedLatency) latencyMayHaveChanged();
        }

        /** For the window's figure: this block, before (0) or after (2). */
        template <typename T>
        static void keep (Heard& h, const juce::AudioBuffer<T>& io, int ch, int n, int which) noexcept
        {
            if (ch < 1) return;
            const auto from = h.at.load (std::memory_order_relaxed);
            for (int c = 0; c < 2; ++c)
            {
                const auto* d = io.getReadPointer (juce::jmin (c, ch - 1)); auto& to = h.of[(size_t) (which + c)];
                for (int i = juce::jmax (0, n - Heard::size); i < n; ++i) to[(size_t) ((from + (juce::uint32) i) & (juce::uint32) (Heard::size - 1))].store ((float) d[i], std::memory_order_relaxed);
            }
            if (which == 2) h.at.store (from + (juce::uint32) n, std::memory_order_release);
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
        // the trims and the bypass crossfade ramp in 64-bit (main line, 16 Dec)
        juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> inGain { 1.0 }, outGain { 1.0 };
        juce::SmoothedValue<double> bypassMix;
        juce::AudioBuffer<float> dry;
        juce::AudioBuffer<double> dryD;
        std::vector<std::vector<double>> dryDelay;           // double: holds either precision exactly
        int dryDelayPos = 0, dryDelayLen = 0;
        std::atomic<int> reportedLatency { 0 };              // written on the message thread, compared on the audio thread
        std::atomic<juce::uint32> channelMask { 0xffffffff };
        std::atomic<Heard*> heard { nullptr }; std::unique_ptr<Heard> heardKept;       // (kept once made: the audio thread may still be writing as a window shuts)

        static double gainNow (std::atomic<float>* on, std::atomic<float>* db)
        {
            return on->load() > 0.5f ? juce::Decibels::decibelsToGain ((double) db->load()) : 1.0;
        }

        void resizeDryDelay()
        {
            dryDelayLen = juce::jmax (0, currentLatency());
            for (auto& d : dryDelay) d.assign ((size_t) dryDelayLen + 1, 0.0f);
            dryDelayPos = 0;
        }

        /** The ramp in 64-bit on samples of either precision. */
        template <typename T>
        static void applyGain (juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative>& g, juce::AudioBuffer<T>& io, int n)
        {
            if (! g.isSmoothing())
            {
                const double v = g.getTargetValue();
                for (int c = 0; c < io.getNumChannels(); ++c) { auto* d = io.getWritePointer (c); for (int i = 0; i < n; ++i) d[i] = (T) ((double) d[i] * v); }
                return;
            }
            for (int i = 0; i < n; ++i)
            {
                const double v = g.getNextValue();
                for (int c = 0; c < io.getNumChannels(); ++c) { auto& s = io.getWritePointer (c)[i]; s = (T) ((double) s * v); }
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

    /** Adds every processor's description to a known-plug-in list (idempotent). A description the list kept from
        an earlier build under another name (a renamed processor) is replaced, so menus and search show the new one. */
    inline void registerAll (juce::KnownPluginList& list)
    {
        for (auto& e : catalogue())
        {
            const auto kept = list.getTypeForFile (idPrefix + e.info.id);
            if (kept != nullptr && kept->name == e.info.name) continue;
            if (auto p = e.create())
            {
                juce::PluginDescription d;
                p->fillInPluginDescription (d);
                if (kept != nullptr) list.removeType (*kept);
                list.addType (d);
            }
        }
    }

    /** A built-in processor's info from its plug-in identifier ("tonkori:fx.eq"); null for anything else. */
    inline const Info* builtInInfo (const juce::String& fileOrIdentifier)
    {
        if (! fileOrIdentifier.startsWith (idPrefix)) return nullptr;
        for (auto& e : catalogue()) if (idPrefix + e.info.id == fileOrIdentifier) return &e.info;
        return nullptr;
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
