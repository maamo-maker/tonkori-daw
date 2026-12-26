#pragma once

#include <JuceHeader.h>
#include "../model/Groups.h"
#include "../model/TrackSafe.h"
#include "../model/SoloModes.h"
#include "../model/LinkGroups.h"
#include "../model/Routing.h"

namespace te = tracktion;

/*  Native Instruments Komplete Kontrol S-series MK3 (and MK2, A and M series): host integration.

    The keyboard has a port of its own for the DAW ("KONTROL S88 MK3 DAW" on a Mac). Over it, NI's host
    integration protocol: the keyboard's transport and edit buttons, its 4-D encoder and its eight knobs come in
    as control changes on MIDI channel 16; the DAW sends back the lights, and the track bank (names, colours,
    volume and pan, mute, solo, arm, selection, meters) as System Exclusive for the keyboard's screen. The protocol
    is version 4 on the MK3. (Its facts are as DrivenByMoss documents and uses them; no code is taken from it.)

    Played notes and the keyboard's own pitch and mod wheels, poly aftertouch and touch strip come on its main port,
    which stays an ordinary MIDI input: the DAW port is taken away from the session's MIDI inputs, so the
    integration's messages never reach a track or a recording.

    A track whose instrument is NI's Komplete Kontrol plug-in is named to the keyboard (its instance), so the
    keyboard's screen, browser and Light Guide follow the selected track. */

namespace tonkori::kk
{
    // control changes, channel 16
    enum Cc
    {
        hello = 0x01, goodbye = 0x02, shift = 0x04, modeSelect = 0x05, useSysexParams = 0x06,
        play = 0x10, restart = 0x11, record = 0x12, countIn = 0x13, stop = 0x14, clear = 0x15, loop = 0x16, metro = 0x17, tapTempo = 0x18,
        undo = 0x20, redo = 0x21, quantise = 0x22, automation = 0x23,
        navigateTracks = 0x30, navigateBanks = 0x31, navigateClips = 0x32, moveTransport = 0x34, moveLoop = 0x35, navigatePresets = 0x36,
        trackVolume = 0x50, trackPan = 0x58,
        playSelectedClip = 0x60, stopClip = 0x61, playScene = 0x62, recordSession = 0x63,
        selectedTrackVolume = 0x64, selectedTrackPan = 0x65, selectedTrackMute = 0x66, selectedTrackSolo = 0x67,
        selectedTrackAvailable = 0x68, selectedTrackMutedBySolo = 0x69
    };

    // System Exclusive state ids
    enum Sx
    {
        surfaceConfiguration = 0x03, identity = 0x07, setTempo = 0x19,
        trackAvailable = 0x40, trackInstance = 0x41, trackSelected = 0x42, trackMute = 0x43, trackSolo = 0x44, trackRecArm = 0x45,
        trackVolumeText = 0x46, trackPanText = 0x47, trackName = 0x48, trackVu = 0x49, trackMutedBySolo = 0x4A, trackColour = 0x4B
    };

    enum TrackType { empty = 0, generic = 1, midi = 2, audio = 3, group = 4, returnBus = 5, master = 6 };

    constexpr int protocolVersion = 4;

    inline juce::MidiMessage cc (int number, int value) { return juce::MidiMessage::controllerEvent (16, number, juce::jlimit (0, 127, value)); }

    inline juce::MidiMessage sysex (int id, int value, int index, const juce::String& text = {}, const std::vector<int>& data = {})
    {
        std::vector<juce::uint8> b { 0x00, 0x21, 0x09, 0x00, 0x00, 0x44, 0x43, 0x01, 0x00 };
        b.push_back ((juce::uint8) id);
        b.push_back ((juce::uint8) (value & 0x7f));
        b.push_back ((juce::uint8) (index & 0x7f));
        for (auto c : text.toStdString())
        {
            const auto u = (unsigned char) c;
            b.push_back ((juce::uint8) (u < 0x80 ? u : '?'));       // plain ASCII on the keyboard's screen
        }
        for (int d : data) b.push_back ((juce::uint8) (d & 0x7f));
        return juce::MidiMessage::createSysExMessage (b.data(), (int) b.size());
    }

    /** Tempo as the keyboard keeps it: ten-nanosecond steps per minute's beat, seven bits at a time. */
    inline juce::MidiMessage tempo (double bpm)
    {
        const auto tens = (juce::int64) (6.0e9 / juce::jmax (1.0, bpm));
        std::vector<int> d;
        for (int i = 0; i < 5; ++i) d.push_back ((int) ((tens >> (7 * i)) & 0x7f));
        return sysex (setTempo, 0, 0, {}, d);
    }

    /** The knobs and encoder: two's complement steps (1..63 up, 65..127 down). */
    inline int relative (int value) { return value < 64 ? value : value - 128; }

    inline bool isFromKeyboard (const juce::MidiMessage& m) { return m.isController() && m.getChannel() == 16; }

    /** A port name of the keyboard's DAW port (any S-, A- or M-series, MK2 or MK3). */
    inline bool isDawPort (const juce::String& name)
    {
        const auto n = name.toUpperCase();
        return (n.contains ("KONTROL") || n.contains ("KOMPLETE")) && n.contains ("DAW");
    }

    //==============================================================================
    /** What the keyboard may ask of the DAW (the parts that are not the session's own data). */
    struct Host
    {
        std::function<te::Edit*()> edit;
        std::function<juce::Array<te::AudioTrack*>()> tracks;          // in order, as shown (groups folded away)
        std::function<te::AudioTrack*()> selectedTrack;
        std::function<void (te::AudioTrack*)> selectTrack;
        std::function<void (const juce::String& command)> run;         // a menu command by name
        std::function<void (int direction)> selectClip;                // the 4-D encoder up / down
    };

    /** The integration: speaks the protocol over a pair of MIDI callbacks; the ports are opened by Connection. */
    class Surface : private juce::Timer
    {
    public:
        explicit Surface (Host h, std::function<void (const juce::MidiMessage&)> send) : host (std::move (h)), out (std::move (send)) {}
        ~Surface() override { stopTimer(); }

        /** Starts the handshake: the keyboard answers with its own version. */
        void begin()
        {
            connected = false;
            sent.clear();
            out (cc (hello, protocolVersion));
        }

        void end()
        {
            if (connected) out (cc (goodbye, 0));
            connected = false;
            stopTimer();
        }

        bool isConnected() const { return connected; }
        int keyboardProtocol() const { return protocol; }
        int bankStart() const { return bank; }

        /** A message from the DAW port, on the message thread. */
        void handle (const juce::MidiMessage& m)
        {
            if (! isFromKeyboard (m)) return;
            const int n = m.getControllerNumber(), v = m.getControllerValue();
            if (n == hello)
            {
                protocol = v;
                connected = true;
                out (sysex (identity, 0, 49, "Tonkori DAW"));             // version 0.49
                sent.clear();
                update();
                startTimerHz (15);
                return;
            }
            if (! connected) return;
            auto* edit = host.edit ? host.edit() : nullptr;
            if (edit == nullptr) return;
            const bool press = v > 0;
            switch (n)
            {
                case play:     if (press) host.run ("Play from Insert Marker / Stop"); break;
                case restart:  if (press) host.run ("Play from Session Start"); break;
                case record:   if (press) host.run ("Record"); break;
                case countIn:  if (press) { host.run ("Count-In On/Off"); host.run ("Record"); } break;
                case stop:     if (press) host.run ("Stop"); break;
                case loop:     if (press) host.run ("Loop On/Off"); break;
                case metro:    if (press) host.run ("Metronome"); break;
                case tapTempo: if (press) tap (*edit); break;
                case undo:     if (press) edit->getUndoManager().undo(); break;
                case redo:     if (press) edit->getUndoManager().redo(); break;
                case quantise: if (press) host.run ("Quantise MIDI"); break;
                case clear:    if (press) host.run ("Delete"); break;
                case automation: if (press) host.run ("Automation Write (Touch)"); break;
                case navigateTracks: moveSelection (v == 127 ? -1 : 1); break;
                case navigateBanks:  moveBank (v == 127 ? -1 : 1); break;
                case navigateClips:  if (host.selectClip) host.selectClip (v == 127 ? -1 : 1); break;
                case moveTransport:  nudgePlayhead (*edit, relative (v)); break;
                case moveLoop:       nudgeLoop (*edit, relative (v)); break;
                case selectedTrackVolume: if (auto* t = host.selectedTrack()) changeVolume (*t, relative (v)); break;
                case selectedTrackPan:    if (auto* t = host.selectedTrack()) changePan (*t, relative (v)); break;
                case selectedTrackMute:   if (auto* t = host.selectedTrack(); t != nullptr && press) { edit->getUndoManager().beginNewTransaction ("Mute"); tonkori::links::toggleMute (*t); } break;
                case selectedTrackSolo:   if (auto* t = host.selectedTrack(); t != nullptr && press) { tonkori::links::soloPress (*t); } else if (auto* t = host.selectedTrack(); t != nullptr && ! press) tonkori::links::soloRelease (*t); break;
                default:
                    if (n >= trackVolume && n < trackVolume + 8) { if (auto* t = bankTrack (n - trackVolume)) changeVolume (*t, relative (v)); }
                    else if (n >= trackPan && n < trackPan + 8) { if (auto* t = bankTrack (n - trackPan)) changePan (*t, relative (v)); }
                    break;
            }
            update();
        }

        /** Sends what changed: lights, tempo, the bank of eight tracks, meters. */
        void update()
        {
            if (! connected) return;
            auto* edit = host.edit ? host.edit() : nullptr;
            if (edit == nullptr) return;
            auto& t = edit->getTransport();
            light (play, t.isPlaying() ? 1 : 0);
            light (record, t.isRecording() ? 1 : 0);
            light (loop, t.looping.get() ? 1 : 0);
            light (metro, edit->clickTrackEnabled.get() ? 1 : 0);
            light (undo, edit->getUndoManager().canUndo() ? 1 : 0);
            light (redo, edit->getUndoManager().canRedo() ? 1 : 0);
            if (protocol >= 4)
            {
                const double bpm = edit->tempoSequence.getBpmAt (t.getPosition());
                if (std::abs (bpm - lastBpm) > 1e-6) { lastBpm = bpm; out (tempo (bpm)); }
            }
            const auto list = host.tracks();
            auto* sel = host.selectedTrack();
            bool anySolo = false;
            for (auto* tr : list) anySolo = anySolo || tr->isSolo (false);
            std::vector<int> vu;
            for (int i = 0; i < 8; ++i)
            {
                auto* tr = bankTrack (i);
                state (trackAvailable, tr != nullptr ? typeOf (*tr) : empty, i);
                state (trackSelected, tr != nullptr && tr == sel ? 1 : 0, i);
                state (trackMute, tr != nullptr && tr->isMuted (false) ? 1 : 0, i);
                state (trackSolo, tr != nullptr && tr->isSolo (false) ? 1 : 0, i);
                state (trackMutedBySolo, tr != nullptr && anySolo && ! tr->isSolo (false) ? 1 : 0, i);
                state (trackRecArm, tr != nullptr && armed (*tr) ? 1 : 0, i);
                state (trackName, 0, i, tr != nullptr ? juce::String (bank + i + 1) + ": " + tr->getName() : juce::String());
                state (trackVolumeText, 0, i, tr != nullptr ? volumeText (*tr) : juce::String());
                state (trackPanText, 0, i, tr != nullptr ? panText (*tr) : juce::String());
                if (protocol >= 4) state (trackColour, 0, i, tr != nullptr ? "#" + tr->getColour().toDisplayString (false) : juce::String());
                const auto lv = tr != nullptr ? levelOf (*tr) : std::pair<float, float> { 0.0f, 0.0f };
                vu.push_back ((int) std::lround (juce::jlimit (0.0f, 1.0f, lv.first) * 127.0f));
                vu.push_back ((int) std::lround (juce::jlimit (0.0f, 1.0f, lv.second) * 127.0f));
            }
            // the selected track's Komplete Kontrol instance: the keyboard's screen and Light Guide follow it
            state (trackInstance, 0, 0, sel != nullptr ? instanceOf (*sel) : juce::String());
            light (selectedTrackAvailable, sel != nullptr ? typeOf (*sel) : 0);
            light (selectedTrackMutedBySolo, sel != nullptr && anySolo && ! sel->isSolo (false) ? 1 : 0);
            if (vu != lastVu) { lastVu = vu; out (sysex (trackVu, 2, 0, {}, vu)); }
        }

        /** The name the Komplete Kontrol plug-in on a track gives itself (its first parameter, "NIKB01" and so on). */
        static juce::String instanceOf (te::AudioTrack& t)
        {
            for (auto* p : t.pluginList.getPlugins())
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                    if (ext->getName().containsIgnoreCase ("Komplete Kontrol") || ext->getName().containsIgnoreCase ("Kontrol"))
                        if (auto* ap = ext->getAudioPluginInstance())
                        {
                            const auto& params = ap->getParameters();
                            if (! params.isEmpty()) return params[0]->getName (32);
                        }
            return {};
        }

    private:
        Host host;
        std::function<void (const juce::MidiMessage&)> out;
        bool connected = false;
        int protocol = 0, bank = 0;
        double lastBpm = -1;
        std::vector<int> lastVu;
        std::map<juce::String, juce::String> sent;          // what the keyboard already shows, so only changes go out
        std::vector<double> taps;

        void timerCallback() override { update(); }

        /** A track's meter: the engine's measurer on its meter plug-in, read the way the mixer reads it. Held by a
            weak reference: a track (or session) gone takes its measurer with it, and the meter is simply dropped. */
        struct Meter
        {
            te::Selectable::WeakRef plugin;
            te::LevelMeasurer* measurer = nullptr;
            te::LevelMeasurer::Client client;
            ~Meter() { if (plugin.get() != nullptr && measurer != nullptr) measurer->removeClient (client); }
        };
        std::map<te::EditItemID, std::unique_ptr<Meter>> meters;
        te::Edit* meteredEdit = nullptr;

        std::pair<float, float> levelOf (te::AudioTrack& t)
        {
            if (&t.edit != meteredEdit) { meters.clear(); meteredEdit = &t.edit; }
            auto* lm = t.getLevelMeterPlugin();
            auto& m = meters[t.itemID];
            if (lm == nullptr) { m = nullptr; return { 0.0f, 0.0f }; }
            if (m == nullptr || m->plugin.get() != lm)
            {
                m = std::make_unique<Meter>();
                m->plugin = lm;
                m->measurer = &lm->measurer;
                m->measurer->addClient (m->client);
            }
            auto norm = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
            return { norm (m->client.getAndClearAudioLevel (0).dB), norm (m->client.getAndClearAudioLevel (1).dB) };
        }

    public:
        /** Before a session closes: let go of its meters (and forget what the keyboard shows). */
        void sessionClosing() { meters.clear(); meteredEdit = nullptr; sent.clear(); lastVu.clear(); }

    private:

        void light (int number, int value)
        {
            const auto key = "cc" + juce::String (number);
            const auto v = juce::String (value);
            if (sent[key] == v) return;
            sent[key] = v;
            out (cc (number, value));
        }

        void state (int id, int value, int index, const juce::String& text = {})
        {
            const auto key = juce::String (id) + "/" + juce::String (index);
            const auto v = juce::String (value) + "|" + text;
            if (sent[key] == v) return;
            sent[key] = v;
            out (sysex (id, value, index, text));
        }

        te::AudioTrack* bankTrack (int i)
        {
            const auto list = host.tracks();
            const int k = bank + i;
            return k >= 0 && k < list.size() ? list[k] : nullptr;
        }

        static int typeOf (te::AudioTrack& t)
        {
            if (tonkori::groups::isGroup (t)) return group;
            if (tonkori::routing::isBus (t)) return returnBus;
            for (auto* p : t.pluginList.getPlugins()) if (p->isSynth()) return midi;
            for (auto* c : t.getClips()) if (dynamic_cast<te::MidiClip*> (c) != nullptr) return midi;
            return audio;
        }

        static bool armed (te::AudioTrack& t)
        {
            for (auto* in : t.edit.getAllInputDevices())
                if (in->isRecordingActive (t.itemID)) return true;
            return false;
        }

        static juce::String volumeText (te::AudioTrack& t)
        {
            if (auto* vp = t.getVolumePlugin())
            {
                const float db = vp->getVolumeDb();
                return db <= -95.0f ? juce::String ("-inf dB") : juce::String (db, 1) + " dB";
            }
            return {};
        }

        static juce::String panText (te::AudioTrack& t)
        {
            if (auto* vp = t.getVolumePlugin())
            {
                const int p = juce::roundToInt (vp->getPan() * 100.0f);
                return p == 0 ? juce::String ("C") : juce::String (std::abs (p)) + (p < 0 ? "L" : "R");
            }
            return {};
        }

        void moveSelection (int dir)
        {
            const auto list = host.tracks();
            if (list.isEmpty()) return;
            auto* sel = host.selectedTrack();
            const int i = juce::jlimit (0, list.size() - 1, (sel != nullptr ? list.indexOf (sel) : -1) + dir);
            host.selectTrack (list[i]);
            // the bank follows the selection
            if (i < bank) bank = (i / 8) * 8;
            if (i >= bank + 8) bank = (i / 8) * 8;
        }

        void moveBank (int dir)
        {
            const int n = host.tracks().size();
            bank = juce::jlimit (0, juce::jmax (0, ((n - 1) / 8) * 8), bank + dir * 8);
            if (auto* t = bankTrack (0)) host.selectTrack (t);
        }

        void changeVolume (te::AudioTrack& t, int steps)
        {
            if (auto* vp = t.getVolumePlugin())
            {
                // half a dB a step near unity, larger steps far down (as a fader's law has it)
                const float db = vp->getVolumeDb();
                const float step = db > -20.0f ? 0.5f : db > -40.0f ? 1.0f : 3.0f;
                vp->setVolumeDb (juce::jlimit (-96.0f, 12.0f, db + step * (float) steps));
            }
        }

        void changePan (te::AudioTrack& t, int steps)
        {
            if (auto* vp = t.getVolumePlugin()) vp->setPan (juce::jlimit (-1.0f, 1.0f, vp->getPan() + 0.01f * (float) steps));
        }

        void nudgePlayhead (te::Edit& e, int steps)
        {
            auto& ts = e.tempoSequence;
            auto& t = e.getTransport();
            const double b = std::round (ts.toBeats (t.getPosition()).inBeats()) + steps;
            if (! t.isRecording()) t.setPosition (ts.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, b))));      // (moving it would end the take)
        }

        void nudgeLoop (te::Edit& e, int steps)
        {
            auto& ts = e.tempoSequence;
            auto& t = e.getTransport();
            const auto r = t.getLoopRange();
            const double len = ts.toBeats (r.getEnd()).inBeats() - ts.toBeats (r.getStart()).inBeats();
            const double s = juce::jmax (0.0, ts.toBeats (r.getStart()).inBeats() + steps * juce::jmax (1.0, len));
            t.setLoopRange ({ ts.toTime (te::BeatPosition::fromBeats (s)), ts.toTime (te::BeatPosition::fromBeats (s + len)) });
        }

        void tap (te::Edit& e)
        {
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            if (! taps.empty() && now - taps.back() > 2.0) taps.clear();
            taps.push_back (now);
            if (taps.size() > 8) taps.erase (taps.begin());
            if (taps.size() < 3) return;
            const double bpm = 60.0 * (double) (taps.size() - 1) / (taps.back() - taps.front());
            if (auto* t0 = e.tempoSequence.getTempo (0)) { e.getUndoManager().beginNewTransaction ("Tap tempo"); t0->setBpm (juce::jlimit (30.0, 300.0, bpm)); }
        }
    };

    //==============================================================================
    /** Finds the keyboard's DAW port (also when plugged in later), opens it, and runs a Surface over it. */
    class Connection : private juce::Timer, private juce::MidiInputCallback
    {
    public:
        explicit Connection (Host h) : surface (std::move (h), [this] (const juce::MidiMessage& m) { send (m); })
        {
            startTimer (2000);
            timerCallback();
        }
        ~Connection() override
        {
            stopTimer();
            surface.end();
            input = nullptr;
            output = nullptr;
        }

        Surface& getSurface() { return surface; }
        juce::String portName() const { return name; }

    private:
        Surface surface;
        std::unique_ptr<juce::MidiInput> input;
        std::unique_ptr<juce::MidiOutput> output;
        juce::String name;

        void send (const juce::MidiMessage& m) { if (output != nullptr) output->sendMessageNow (m); }

        void timerCallback() override
        {
            // the port gone (unplugged): close, and look again
            if (input != nullptr)
            {
                bool still = false;
                for (auto& d : juce::MidiInput::getAvailableDevices()) still = still || d.name == name;
                if (still) return;
                surface.end();
                input = nullptr; output = nullptr; name.clear();
            }
            juce::MidiDeviceInfo in, out;
            for (auto& d : juce::MidiInput::getAvailableDevices()) if (isDawPort (d.name)) { in = d; break; }
            for (auto& d : juce::MidiOutput::getAvailableDevices()) if (isDawPort (d.name)) { out = d; break; }
            if (in.identifier.isEmpty() || out.identifier.isEmpty()) return;
            input = juce::MidiInput::openDevice (in.identifier, this);
            output = juce::MidiOutput::openDevice (out.identifier);
            if (input == nullptr || output == nullptr) { input = nullptr; output = nullptr; return; }
            name = in.name;
            input->start();
            surface.begin();
        }

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        {
            // the keyboard's messages arrive on the MIDI thread: the session is touched on the message thread only
            juce::MessageManager::callAsync ([this, m, alive = juce::WeakReference<Connection> (this)]
            {
                if (alive != nullptr) surface.handle (m);
            });
        }

        JUCE_DECLARE_WEAK_REFERENCEABLE (Connection)
    };
}
