#pragma once

#include <JuceHeader.h>
#include "model/ClipFades.h"
#include "model/GainLine.h"
#include "plugins/Sandbox.h"
#include "midi/NoteVariation.h"
#include "midi/Mpe.h"

namespace te = tracktion;

/*  The "Pyramix profile": how the engine is configured to behave like
    Merging's Pyramix on macOS.

    - 32-bit floating-point processing end to end (Pyramix's own internal format).
    - Recording written as 32-bit float WAV at the device rate, up to 384 kHz / DXD.
    - Real-time worker threads joined to Core Audio's audio workgroup, so macOS
      schedules them against the device deadline on the performance cores: the
      macOS counterpart of MassCore's dedicated real-time cores.
    - Unity path: linear pan law (centre = 0 dB, no attenuation), no automatic
      clip-edge fades, so an untouched clip at 0 dB renders bit-identical.
    - DSD imported as DXD (352.8 kHz float), see dsd/DsdDecoder.h. */

namespace tonkori
{
    class EngineBehaviour : public te::EngineBehaviour
    {
    public:
        /** The threads the engine plays (and renders) its graph on: the device's own plus the helpers. The engine takes
            the device's thread off in a size_t, so this is never 0 (0 wrapped round to every core but one). */
        int getNumberOfCPUsToUseForAudio() override
        {
            const int helpers = audioHelpers.load();
            return 1 + (helpers >= 0 ? helpers : helpersFor (juce::SystemStats::getNumCpus()));
        }

        /** The engine's helper threads beside the device's own: -1 (always, in the app) is helpersFor (this machine's
            cores); the self-test's soak (group 79) also measures 0, 1 and every core but the device's. */
        static inline std::atomic<int> audioHelpers { -1 };

        /** Helpers by the machine's cores. Under 4 the device's thread works alone: helpers there share the cores with
            the device's thread, the message thread and the system, and a block waits for whichever is descheduled (the
            3-core Mac runner, run 119: 2 helpers, 2 cores busy, a 64-object block at 1.42 ms of its 1.33). From 4 cores,
            every core but the device's has a helper, as the engine's own default. */
        static int helpersFor (int numCpus)    { return numCpus < 4 ? 0 : numCpus - 1; }

        /** A clip read at its own rate is copied, not interpolated (engine patch 0026; the same samples). Always on in the
            app; the self-test (group 79) turns it off to compare with the interpolator. */
        bool copyClipsReadAtUnity() override  { return clipsCopiedAtUnity.load (std::memory_order_relaxed); }
        static inline std::atomic<bool> clipsCopiedAtUnity { true };
        bool autoAddClipEdgeFades() override            { return false; }

        /** A plug-in that runs in its own process is not in the scanned list: its description wraps the real one. */
        std::unique_ptr<juce::PluginDescription> findDescriptionForFileOrIDInEdit (te::Edit& e, const juce::String& id) override
        {
            if (auto d = tonkori::sandbox::findWrapped (id)) return d;
            return te::EngineBehaviour::findDescriptionForFileOrIDInEdit (e, id);
        }
        bool shouldOpenAudioInputByDefault() override   { return true; }

        // The engine's defaults (16 on a track, counting its fader, meter and sends; 4 on the master)
        // are too few for mixing and mastering chains; the engine only checks them on insert.
        te::EditLimits getEditLimits() override
        {
            te::EditLimits l;
            l.maxPluginsOnTrack = 48;
            l.maxNumMasterPlugins = 24;
            l.maxNumTracks = 4096;          // build 50: 2,000 basic and 128 routing folders, and their tracks
            return l;
        }

        // Numeric fade curves, per-clip fade on/off and session auto-fades (engine patch 0001).
        te::FadeOverride getFadeOverride (const te::AudioClipBase& clip, bool isFadeIn) override
        {
            return fades::resolve (clip, isFadeIn);
        }

        // Clip gain lines (engine patch 0002).
        std::shared_ptr<const te::ClipGainEnvelope> getClipGainEnvelope (const te::AudioClipBase& clip) override
        {
            return gainline::envelopeFor (clip);
        }

        // Note chance, velocity range and probability groups: a fresh roll for each variation the engine asks for (patch 0013).
        // MPE (Build 52): an MPE clip starts with the MPE Configuration Message, so a synth reads its notes' channels and
        // their bend over the 48 semitones the engine plays them at.
        juce::MidiMessageSequence createPlaybackMidiSequence (const te::MidiList& list, te::MidiClip& clip, te::MidiList::TimeBase tb, bool generateMPE) override
        {
            auto seq = notevar::playbackSequence (list, clip, tb, generateMPE);
            if (! generateMPE) return seq;
            juce::MidiMessageSequence out;
            for (auto& m : tonkori::mpe::configuration()) out.addEvent (m);
            out.addSequence (seq, 0.0);
            out.updateMatchedPairs();
            return out;
        }

        /** A recording made into a slot of the clip launcher (engine patch 0047): music/SlotRecorder.h, while a session is open. */
        te::Clip* placeSlotRecording (te::ClipSlot& s, const juce::File& f, te::TimeRange at) override                  { return soundForSlot ? soundForSlot (s, f, at) : nullptr; }
        te::Clip* placeSlotRecording (te::ClipSlot& s, const juce::MidiMessageSequence& m, te::TimeRange at) override   { return notesForSlot ? notesForSlot (s, m, at) : nullptr; }
        static inline std::function<te::Clip* (te::ClipSlot&, const juce::File&, te::TimeRange)> soundForSlot;
        static inline std::function<te::Clip* (te::ClipSlot&, const juce::MidiMessageSequence&, te::TimeRange)> notesForSlot;

        // %projectdir% resolves to the session's folder; takes go in "<Session> Audio/".
        juce::String getDefaultAudioRecordingFilePattern() override
        {
            return "%projectdir%/%edit% Audio/%track% Take %take%";
        }
    };

    /** Audio clips that Tracktion plays on its real-time player (tempo-synced, warped, pitched,
        or at another speed) resampled with the best sinc filter (libsamplerate's best) instead of
        4-point Lagrange, whose images reach audible levels. Plain clips play through the proxy
        player, which resamples only with Lagrange: those are converted on import instead (140 dB
        SRC), so they play at the session's rate untouched. A clip given another quality on
        purpose keeps it. Set without undo: it is the engine's setting, not an edit. */
    class BestResampling : private juce::ValueTree::Listener
    {
    public:
        explicit BestResampling (te::Edit& edit) : state (edit.state)
        {
            upgradeAll (state);
            state.addListener (this);
        }
        ~BestResampling() override { state.removeListener (this); }

        static bool isAudioClip (const juce::ValueTree& v) { return v.hasType (te::IDs::AUDIOCLIP); }

        static void upgrade (juce::ValueTree v)
        {
            if (! isAudioClip (v)) return;
            const auto q = v.getProperty (te::IDs::resamplingQuality).toString();
            if (q.isEmpty() || q == "lagrange") v.setProperty (te::IDs::resamplingQuality, "sincBest", nullptr);
        }

        static void upgradeAll (juce::ValueTree v)
        {
            upgrade (v);
            for (auto c : v) upgradeAll (c);
        }

    private:
        juce::ValueTree state;
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override { upgradeAll (child); }
    };

    struct EngineProfile
    {
        static constexpr int recordBitDepth = 32;   // IEEE float WAV

        /** Must be called before any Edit's playback context is created. */
        static void applyGlobal()
        {
            te::EditPlaybackContext::enableAudioWorkgroup (true);
            te::ExternalPlugin::useDoublePrecisionWhenSupported() = true;     // plug-ins that can run in 64-bit do
            te::EditPlaybackContext::setThreadPoolStrategy ((int) tracktion::graph::ThreadPoolStrategy::realTime);
            te::setDefaultPanLaw (te::PanLawLinear);
        }

        /** 64-bit float summing on every bus and the master (Tracktion sums in 32-bit unless asked):
            the sum of many tracks keeps double precision until it leaves the mix bus. */
        static void applyToEngine (te::Engine& engine)
        {
            engine.getPropertyStorage().setProperty (te::SettingID::use64Bit, true);
            // Tonkori, not the engine, freezes a track again when its chain changes, placing the Freeze Point anew
            // (64.3, engine patch 0037): the engine's own re-render could refuse in its own words
            engine.getPropertyStorage().setProperty (te::SettingID::autoFreeze, false);
            // The engine silences whole blocks, cut off in mid-wave, while its smoothed load is over 98 %, and takes no input in
            // them. One busy moment was enough: a click, or several, in sound that was in time. Here no block is left out: a
            // late one is the interface's to report. (The load it compares is never more than 1)
            engine.getDeviceManager().setCpuLimitBeforeMuting (neverSilenced);
        }
        static constexpr double neverSilenced = 1.0e9;

        static bool sums64Bit (te::Engine& engine)
        {
            return (bool) engine.getPropertyStorage().getProperty (te::SettingID::use64Bit, false);
        }

        /** Applies recording format to every audio input. Call after device changes too. */
        static void applyToInputs (te::Engine& engine)
        {
            auto& dm = engine.getDeviceManager();
            const auto wavName = engine.getAudioFileFormatManager().getWavFormat()->getFormatName();

            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                {
                    wip->setOutputFormat (wavName);
                    wip->setBitDepth (recordBitDepth);
                }
        }

        /** Unity master (Tracktion creates new Edits with master at −3 dB; Pyramix is 0 dB).
            Applied once per session; a session tagged with the profile keeps the user's level. */
        static void applyToEdit (te::Edit& edit)
        {
            static const juce::Identifier tag ("tonkoriProfile");

            if ((int) edit.state.getProperty (tag, 0) >= 1)
                return;

            if (auto mv = edit.getMasterVolumePlugin())
            {
                mv->setVolumeDb (0.0f);
                mv->setPan (0.0f);
            }

            edit.state.setProperty (tag, 1, nullptr);
        }

        static juce::String describe (te::Engine& engine)
        {
            auto& dm = engine.getDeviceManager();
            const bool wg = (bool) dm.deviceManager.getDeviceAudioWorkgroup();

            return juce::String (sums64Bit (engine) ? "64-bit engine | rec WAV 32f | " : "32-bit engine | rec WAV 32f | ")
                 + juce::String (juce::SystemStats::getNumCpus()) + " thr"
                 + (wg ? " +workgroup" : "");
        }
    };
}
