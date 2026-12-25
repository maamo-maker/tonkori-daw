#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include <set>
#include <vector>

/*  RME TotalMix FX, driven from the DAW over Global OSC (TotalMix FX 2.1 or later).

    Global OSC addresses every channel absolutely: "/input/3/mute", "/output/0/volume",
    "/mix/in/4/0/fader" (the send from input 5 to output 1's submix), "/controlroom/dim",
    "/snapshot/load/2". Channels count from 0; a stereo pair is addressed by its left channel.
    TotalMix answers "/sendall" with its whole state and, with "Send changes" and "Send status"
    ticked in its Global OSC details, reports every change and a status message about once a
    second. It does not echo a command back to the client that sent it, so the client keeps
    what it sent in its own picture of the mixer.

    TotalMix FX setup (Options > Settings > OSC), one Remote Controller slot:
        In Use; Port incoming 7004, Port outgoing 9004, Remote Controller Address 127.0.0.1;
        Compatibility (Mode): Global OSC; Details: Send changes, Send status.
        Options > Enable OSC Control.

    What is here:
        Model           every value TotalMix has reported, by address
        Client          the two UDP ports, the request for the whole state, liveness
        FaderLaw        TotalMix's 'faderlin' positions <-> dB
        checkRecordPath what TotalMix does to the channels the DAW records
        DirectMonitor   armed inputs heard through TotalMix's hardware mixer (no latency),
                        every send put back exactly as it was afterwards
        bitexact        the loopback test: a 24-bit pseudo-random signal sent out of the DAW,
                        through TotalMix and back in, compared sample for sample */

namespace tonkori::rme
{
    //==============================================================================
    /** TotalMix FX's fader law, over 1023 steps (position = step / 1023). RME's published curve:
        from step 649 (-6 dB) to step 1023 (+6 dB) linear, 6/187 dB a step; below, a quadratic
        from -65 dB that meets it at -6 dB. Unity is step 836. Below -64.9 dB the node is off. */
    struct FaderLaw
    {
        static constexpr double offDb = -300.0;      // what TotalMix reports for a node that is off

        static double dbFromPosition (double position)
        {
            const double s = juce::jlimit (0.0, 1.0, position) * 1023.0;
            const double db = s >= 649.0 ? (s - 836.0) * 6.0 / 187.0
                                         : -65.0 + 28.0 * s / 187.0 - s * s / 11033.0;
            return db < -64.9 ? offDb : db;
        }

        static double positionFromDb (double db)
        {
            if (db < -64.9) return 0.0;
            db = juce::jmin (6.0, db);
            const double s = db >= -6.0 ? (187.0 * db + 5016.0) / 6.0
                                        : 826.0 - std::sqrt (juce::jmax (0.0, -34869.0 - 11033.0 * db));
            return juce::jlimit (0.0, 1.0, s / 1023.0);
        }
    };

    //==============================================================================
    /** Everything TotalMix FX has reported, by address. */
    class Model
    {
    public:
        /** A level arrives as dB ("fader", "volume") or as a position ("faderlin"), depending on
            TotalMix's "Send faders in linear scale"; the newest form replaces the other, so a
            stale one is never read back. */
        void set (const juce::String& address, const juce::var& v)
        {
            const auto leaf = address.fromLastOccurrenceOf ("/", false, false);
            if (leaf == "fader" || leaf == "faderlin" || leaf == "volume")
            {
                const auto base = address.upToLastOccurrenceOf ("/", true, false);
                for (auto* other : { "fader", "faderlin", "volume" })
                    if (leaf != other) values.erase (base + other);
            }
            values[address] = v;
        }
        bool has (const juce::String& address) const                 { return values.count (address) > 0; }
        juce::var get (const juce::String& address) const
        {
            auto it = values.find (address);
            return it != values.end() ? it->second : juce::var();
        }
        double number (const juce::String& address, double fallback) const
        {
            auto it = values.find (address);
            if (it == values.end() || ! (it->second.isDouble() || it->second.isInt() || it->second.isInt64() || it->second.isBool()))
                return fallback;
            return (double) it->second;
        }
        juce::String text (const juce::String& address) const
        {
            auto it = values.find (address);
            return it != values.end() ? it->second.toString() : juce::String();
        }
        /** Every address beginning with this prefix. */
        std::vector<juce::String> withPrefix (const juce::String& prefix) const
        {
            std::vector<juce::String> r;
            for (auto it = values.lower_bound (prefix); it != values.end() && it->first.startsWith (prefix); ++it)
                r.push_back (it->first);
            return r;
        }
        size_t size() const { return values.size(); }
        void clear()        { values.clear(); }

        /** "MADIface XT (23635763)": the interface and its serial number, from "/status/device". */
        juce::String deviceName() const { return text ("/status/device"); }

        static juce::String channel (const juce::String& bus, int ch) { return "/" + bus + "/" + juce::String (ch) + "/"; }

        /** The left channel of the stereo pair 'ch' belongs to ('ch' itself when mono). bus: input, playback, output. */
        int pairLeft (const juce::String& bus, int ch) const
        {
            if (ch > 0 && (ch % 2) == 1 && number (channel (bus, ch - 1) + "stereo", 0.0) > 0.5) return ch - 1;
            return ch;
        }
        bool isStereo (const juce::String& bus, int ch) const { return number (channel (bus, pairLeft (bus, ch)) + "stereo", 0.0) > 0.5; }

        /** A channel's name as TotalMix shows it, or "Input 3" when it hasn't said. */
        juce::String channelName (const juce::String& bus, int ch) const
        {
            const int l = pairLeft (bus, ch);
            auto n = text (channel (bus, l) + "name");
            if (n.isNotEmpty()) return n;
            const auto kind = bus == "input" ? juce::String ("Input") : bus == "playback" ? juce::String ("Playback") : juce::String ("Output");
            return kind + " " + juce::String (l + 1) + (isStereo (bus, l) ? "/" + juce::String (l + 2) : juce::String());
        }

        /** A control room assignment ("mainout", "phones1"...): the output's left channel, -1 for none. */
        int controlRoom (const juce::String& key) const { return juce::roundToInt (number ("/controlroom/" + key, -1.0)); }

        /** A mixer node's level: "/mix/<in|pb>/<source>/<output>/fader" (dB) or "faderlin" (position). */
        double nodeDb (const juce::String& srcBus, int source, int output) const
        {
            const auto base = "/mix/" + srcBus + "/" + juce::String (source) + "/" + juce::String (output) + "/";
            if (has (base + "fader"))    return number (base + "fader", FaderLaw::offDb);
            if (has (base + "faderlin")) return FaderLaw::dbFromPosition (number (base + "faderlin", 0.0));
            return FaderLaw::offDb;
        }

        /** Channels TotalMix has reported on a bus (the highest number + 1). */
        int numChannels (const juce::String& bus) const
        {
            int n = 0;
            for (auto& a : withPrefix ("/" + bus + "/"))
                n = juce::jmax (n, a.fromFirstOccurrenceOf ("/" + bus + "/", false, false).upToFirstOccurrenceOf ("/", false, false).getIntValue() + 1);
            return n;
        }

    private:
        std::map<juce::String, juce::var> values;
    };

    //==============================================================================
    /** The connection to TotalMix FX: messages out to its incoming port, messages in on its
        outgoing port. Received on the network thread, applied on the message thread. */
    class Client : public juce::ChangeBroadcaster,
                   private juce::OSCReceiver::Listener<juce::OSCReceiver::RealtimeCallback>,
                   private juce::Timer
    {
    public:
        struct Settings
        {
            juce::String host = "127.0.0.1";
            int totalMixIn = 7004;      // TotalMix's "Port incoming": we send here
            int totalMixOut = 9004;     // TotalMix's "Port outgoing": we listen here
        };

        enum class State { off, portBusy, waiting, answering, silent, unplugged };

        Client();
        ~Client() override;

        /** Opens both ports and asks for the whole state. False if the listening port is taken. */
        bool start (const Settings&);
        void stop();

        State getState() const          { return state; }
        bool isAnswering() const        { return state == State::answering; }
        /** TotalMix has answered "/sendall" (it has reported channel names). */
        bool hasFullState() const       { return fullState; }
        const Model& model() const      { return mixer; }
        const Settings& getSettings() const { return settings; }
        juce::String stateText() const;

        /** Sends one value (a number goes as a 32-bit float) and keeps it in the model, since
            TotalMix does not echo what a client sends. */
        bool send (const juce::String& address, const juce::var& value);
        void requestAll();

        /** Applies what arrived. Called by the client's own timer; tests call it directly. */
        void pump();

        /** Tests: watch what goes out, or feed what comes in. */
        std::function<void (const juce::String&, const juce::var&)> onSend;
        void receiveForTest (const juce::OSCMessage& m) { take (m); }

    private:
        Settings settings;
        juce::OSCSender sender;
        std::unique_ptr<juce::DatagramSocket> socket;      // bound without port reuse: a taken port is reported, not shared
        juce::OSCReceiver receiver { "TotalMix FX" };
        bool open = false;
        State state = State::off;
        Model mixer;
        bool fullState = false;
        juce::uint32 lastHeard = 0, lastRequest = 0, everHeard = 0;

        juce::CriticalSection lock;
        std::vector<std::pair<juce::String, juce::var>> incoming;

        void oscMessageReceived (const juce::OSCMessage&) override;
        void oscBundleReceived (const juce::OSCBundle&) override;
        void take (const juce::OSCMessage&);
        void timerCallback() override;
        void setState (State);
    };

    //==============================================================================
    /** One thing TotalMix does to a channel the DAW records. */
    struct Finding
    {
        int input = 0;                 // device input channel (0-based)
        juce::String text;
        bool altersRecording = false;  // true: the recording is changed; false: it may be
    };

    /** What TotalMix does between these hardware inputs (0-based device channels) and the DAW. */
    std::vector<Finding> checkRecordPath (const Model&, const std::vector<int>& inputs);

    //==============================================================================
    /** Zero-latency monitoring: the inputs the DAW wants to hear are raised in TotalMix's submix
        of the chosen outputs, and each send is put back to exactly what it was when no longer
        wanted. Engages only once TotalMix has reported its state (so "what it was" is known). */
    class DirectMonitor
    {
    public:
        struct Options
        {
            bool mainOut = true;
            std::array<bool, 4> phones { { false, false, false, false } };
            double levelDb = 0.0;
        };

        struct Route { int input; int output; };

        /** Brings TotalMix in line with the inputs wanted now (device input channels, 0-based). */
        void update (Client&, const std::set<int>& wantedInputs, const Options&);
        /** Puts every send back as it was. */
        void releaseAll (Client&);

        std::vector<Route> routes() const;
        bool isActive() const { return ! nodes.empty(); }

    private:
        struct Saved { juce::String address; juce::var previous; };
        std::map<std::pair<int, int>, Saved> nodes;    // (input pair's left channel, output) -> how to put it back
        double appliedLevel = 0.0;
    };

    //==============================================================================
    namespace bitexact
    {
        /** Pseudo-random 24-bit words, within half of full scale (+-2^22). */
        std::vector<int> makeSequence (int length, juce::uint32 seed = 0x7e57b175u);
        inline float toFloat (int v)   { return (float) v / 8388608.0f; }
        inline int toInt (float x)     { return (int) std::lround ((double) x * 8388608.0); }

        struct Result
        {
            enum class Kind { exact, levelDiffers, changed, silent };
            Kind kind = Kind::silent;
            int lag = -1;                  // samples from sending to receiving (digital round trip)
            int compared = 0, differing = 0;
            int maxErrorLsb = 0;
            double gainDb = 0;             // levelDiffers: by how much
        };

        /** Finds 'sent' in 'received' (0 ... maxLag samples late) and compares every sample. */
        Result analyse (const std::vector<int>& sent, const std::vector<float>& received, int maxLag);
        juce::String describe (const Result&, double sampleRate, int reportedRoundTrip);

        /** One TotalMix setting for the test, and the value to put back afterwards. */
        struct Change { juce::String address; juce::var value, previous; };

        /** The settings that make output 'outputChannel' (0-based) a straight, unity path from the
            DAW's playback channel of the same number back to its record channel: Loopback on,
            output and playback at 0 dB with their EQ, dynamics and filters off, every other send
            into that output off, groups and solo released. Empty, with the reason, if TotalMix
            hasn't reported enough to put it all back. */
        std::vector<Change> plan (const Model&, int outputChannel, juce::String& whyNot);

        /** Plays the sequence on one output channel and records one input channel; runs as an
            extra callback of the audio device (its output is added to the engine's). Channel
            numbers here are the device's active-channel indexes. */
        class Run : public juce::AudioIODeviceCallback
        {
        public:
            Run (int outActiveIndex, int inActiveIndex, std::vector<int> sequence, int maxLagSamples);

            void audioDeviceAboutToStart (juce::AudioIODevice*) override;
            void audioDeviceStopped() override {}
            void audioDeviceIOCallbackWithContext (const float* const* ins, int numIns, float* const* outs, int numOuts,
                                                   int n, const juce::AudioIODeviceCallbackContext&) override;

            bool isDone() const { return done.load(); }
            Result result() const { return analyse (sequence, recorded, maxLag); }
            double sampleRate = 48000.0;
            int reportedRoundTrip = 0;

        private:
            int outCh, inCh, maxLag;
            std::vector<int> sequence;
            std::vector<float> played, recorded;
            size_t pos = 0;
            std::atomic<bool> done { false };
        };

        /** A hardware channel's index among the device's active channels, -1 if it isn't active. */
        inline int activeIndex (const juce::BigInteger& active, int hardwareChannel)
        {
            if (hardwareChannel < 0 || ! active[hardwareChannel]) return -1;
            int n = 0;
            for (int i = 0; i < hardwareChannel; ++i) if (active[i]) ++n;
            return n;
        }
    }
}
