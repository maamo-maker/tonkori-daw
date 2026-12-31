#pragma once

#include <JuceHeader.h>
#include "Chase.h"
#include "SessionClock.h"
#include "CardClock.h"

/*  Timecode sync for the app: chase MTC or LTC, send MTC, send and answer MMC.

    - MIDI in (one port, chosen in the Sync window): MTC for chasing, MMC commands to obey.
    - LTC in: one channel of the audio interface, read in an audio callback.
    - MTC out: through the engine's MIDI output (patch 0007), sample-placed in each block, at the
      session's rate (23.976 and 29.97 at their speed, drop-frame, rates above 30 at their half).
    - MMC out: play, stop, record and locate as the transport does them (incoming MMC isn't echoed).
    - LTC out: the Signal Generator plug-in's LTC waveform follows the session timecode.

    Everything runs on the message thread except the MIDI callback (queues the messages with
    their arrival time) and the audio callback (LTC readings and the transport's audible position,
    through lock-free queues). */

namespace tonkori::sync
{
    class SyncController : private juce::Timer,
                           private juce::MidiInputCallback,
                           public juce::AudioIODeviceCallback
    {
    public:
        enum class Source { off = 0, mtc = 1, ltc = 2 };

        struct Settings
        {
            Source chase = Source::off;
            juce::String midiIn;             // MIDI input identifier (MTC to chase, MMC to obey)
            int ltcChannel = 0;              // audio input channel carrying LTC
            double offsetSeconds = 0;        // added to the incoming timecode
            double relockFrames = 1.0;
            bool obeyMmc = true;
            juce::String mtcOut;             // MIDI output name sending MTC ("" = none)
            juce::String mmcOut;             // MIDI output name sending MMC ("" = none)
            int mmcDeviceId = 0x7F;
        };

        struct Status
        {
            Chase::State state = Chase::State::parked;
            bool chasing = false, incomingRunning = false, haveIncoming = false;
            double incoming = 0;             // timecode clock seconds
            int incomingRate = -1;           // tc rate index it was read in
            bool rateMismatch = false;       // incoming frame type isn't the session's
            double errorMs = 0;
            int relocks = 0, fineTrims = 0;
            Chase::FineCheck fineCheck;          // the last look at a standing offset (see Chase::update)
            juce::String lastMmc;
        };

        SyncController (te::Engine&, juce::PropertiesFile&);
        ~SyncController() override;

        void setEdit (te::Edit*);
        /** The session's timecode rate or start changed. */
        void sessionTimecodeChanged();

        const Settings& getSettings() const { return settings; }
        void setSettings (const Settings&);          // saves and applies
        Status getStatus() const { return status; }

        // For the self-test: feed MIDI and LTC without devices, and run the chase at a given time.
        void handleMidi (const juce::MidiMessage&, double at);
        void handleLtc (const float* samples, int n, double sampleRate, double firstSampleAt);
        void tick (double now);
        /** For the transport's position, which steps with the card's blocks: the time since the last one. */
        double sinceLastBlock() const;
        void setTransport (std::unique_ptr<Chase::Transport> t) { transport = std::move (t); chase.reset(); }
        std::function<double()> clock;               // seconds; the default is the high-resolution counter

        // juce::AudioIODeviceCallback (registered with the device manager)
        void audioDeviceIOCallbackWithContext (const float* const* ins, int numIns, float* const* outs, int numOuts,
                                               int n, const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override;
        void audioDeviceStopped() override {}

    private:
        struct LtcReading { double tc, at; };
        struct MidiItem { juce::MidiMessage m; double at; };

        te::Engine& engine;
        juce::PropertiesFile& props;
        te::Edit* edit = nullptr;
        Settings settings;
        Status status;
        Chase chase;
        MtcReader mtc;
        std::unique_ptr<juce::MidiInput> midiInput;

        juce::CriticalSection midiLock;
        std::vector<MidiItem> midiQueue;

        juce::AbstractFifo ltcFifo { 256 };
        std::array<LtcReading, 256> ltcBuffer;
        ltc::Decoder ltcDecoder;
        std::atomic<int> ltcChannel { 0 };
        std::atomic<bool> ltcOn { false };
        double deviceRate = 48000, inputLatency = 0;

        std::atomic<bool> ltcMismatch { false };
        std::atomic<double> lastCallbackAt { 0.0 };     // when the audio callback last ran (the engine's ran just before)
        static constexpr double longestQuiet = 0.1;     // no block for this long: the card has stopped, for now at least
        CardClock card;                                 // the time LTC and the transport are compared by
        double blockStartAt = 0, blockRate = 48000;     // for LTC readings (the thread feeding handleLtc)
        struct EditTransport;
        std::unique_ptr<Chase::Transport> transport;

        bool lastPlaying = false, lastRecording = false, suppressMmc = false;
        double lastPos = 0;

        void load();
        void save() const;
        void apply();
        void timerCallback() override { tick (now()); }
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        double now() const { return clock ? clock() : juce::Time::getMillisecondCounterHiRes() * 0.001; }
        void obeyMmc (const juce::MidiMessage&);
        void sendMmcEdges();
        void sendMmc (const juce::MidiMessage&);
        te::MidiOutputDevice* outputNamed (const juce::String&) const;
    };
}
