#pragma once

#include <JuceHeader.h>
#include "TotalMix.h"
#include "../model/Routing.h"

namespace te = tracktion;

/*  The DAW's side of the TotalMix FX connection, for the whole time the app runs:

      - connects when "Connect to TotalMix FX" is on (props tkTotalMixOn), on the ports in props;
      - zero-latency monitoring: the inputs of armed tracks are raised in TotalMix's submix of
        Main Out (and the chosen phones), when stopped or recording (Auto Input) or whenever armed,
        and put back as they were when disarmed; meanwhile the DAW's own input monitoring of
        those inputs is off, so nothing is heard twice (and late);
      - a session can name a TotalMix snapshot, loaded when the session opens.

    Monitoring holds still while TotalMix doesn't answer (a send it never got can't be put back),
    and every send it raised is put back when the feature is turned off or the app quits. */

namespace tonkori::hw
{
    class TotalMixBridge : private juce::Timer
    {
    public:
        TotalMixBridge (te::Engine& e, juce::PropertiesFile& p, std::function<te::Edit*()> currentEdit)
            : engine (e), props (p), edit (std::move (currentEdit))
        {
            if (isOn()) connect();
            startTimer (100);
        }

        ~TotalMixBridge() override
        {
            stopTimer();
            releaseCues();
            monitor.releaseAll (client);
            restoreSoftwareMonitoring ({});
            client.stop();
        }

        rme::Client client;

        //==============================================================================
        bool isOn() const { return props.getBoolValue ("tkTotalMixOn", false); }
        void setOn (bool on)
        {
            props.setValue ("tkTotalMixOn", on);
            if (on) connect();
            else
            {
                releaseCues();
                monitor.releaseAll (client);
                restoreSoftwareMonitoring ({});
                client.stop();
            }
        }

        rme::Client::Settings settings() const
        {
            rme::Client::Settings s;
            s.host = props.getValue ("tkTotalMixHost", "127.0.0.1").trim();
            s.totalMixIn = props.getIntValue ("tkTotalMixIn", 7004);
            s.totalMixOut = props.getIntValue ("tkTotalMixOut", 9004);
            if (s.host.isEmpty()) s.host = "127.0.0.1";
            return s;
        }
        void setSettings (const juce::String& host, int in, int out)
        {
            props.setValue ("tkTotalMixHost", host);
            props.setValue ("tkTotalMixIn", juce::jlimit (1, 65535, in));
            props.setValue ("tkTotalMixOut", juce::jlimit (1, 65535, out));
            if (isOn()) connect();
        }

        //==============================================================================
        // zero-latency monitoring
        bool monitorOn() const              { return props.getBoolValue ("tkTmMonitor", false); }
        int monitorWhen() const             { return props.getIntValue ("tkTmMonitorWhen", 0); }   // 0 Auto Input, 1 whenever armed
        bool silenceDaw() const             { return props.getBoolValue ("tkTmSilenceDaw", true); }
        rme::DirectMonitor::Options monitorOptions() const
        {
            rme::DirectMonitor::Options o;
            o.mainOut = props.getBoolValue ("tkTmMonitorMain", true);
            const int mask = props.getIntValue ("tkTmMonitorPhones", 0);
            for (int i = 0; i < 4; ++i) o.phones[(size_t) i] = (mask >> i) & 1;
            o.levelDb = juce::jlimit (-60.0, 6.0, props.getDoubleValue ("tkTmMonitorLevel", 0.0));
            return o;
        }
        void setMonitor (bool on)           { props.setValue ("tkTmMonitor", on); }
        void setMonitorWhen (int w)         { props.setValue ("tkTmMonitorWhen", w); }
        void setSilenceDaw (bool on)        { props.setValue ("tkTmSilenceDaw", on); }
        void setMonitorMain (bool on)       { props.setValue ("tkTmMonitorMain", on); }
        void setMonitorPhones (int i, bool on)
        {
            int mask = props.getIntValue ("tkTmMonitorPhones", 0);
            mask = on ? (mask | (1 << i)) : (mask & ~(1 << i));
            props.setValue ("tkTmMonitorPhones", mask);
        }
        void setMonitorLevel (double db)    { props.setValue ("tkTmMonitorLevel", juce::jlimit (-60.0, 6.0, db)); }

        std::vector<rme::DirectMonitor::Route> monitorRoutes() const { return monitor.routes(); }

        //==============================================================================
        /** Device input channels (0-based) of armed tracks; with nothing armed, of every track's input. */
        std::vector<int> recordInputs (bool& armed) const
        {
            std::set<int> a = inputsOf (true), all;
            armed = ! a.empty();
            if (! armed) all = inputsOf (false);
            const auto& s = armed ? a : all;
            return { s.begin(), s.end() };
        }

        std::vector<rme::Finding> findings (bool& armed) const
        {
            return rme::checkRecordPath (client.model(), recordInputs (armed));
        }

        //==============================================================================
        // a session's TotalMix snapshot (0: none)
        int sessionSnapshot() const
        {
            auto* e = edit ? edit() : nullptr;
            return e != nullptr ? (int) e->state.getProperty ("tkTotalMixSnapshot", 0) : 0;
        }
        void setSessionSnapshot (int n)
        {
            if (auto* e = edit ? edit() : nullptr)
                e->state.setProperty ("tkTotalMixSnapshot", juce::jlimit (0, 8, n), nullptr);
        }
        /** A session opened: its snapshot and listening level apply as soon as TotalMix answers. */
        void sessionOpened()                { pendingSnapshot = sessionSnapshot(); pendingListen = true; }
        void loadSnapshot (int n)           { if (n > 0) client.send ("/snapshot/load/" + juce::String (n), 1.0); }

        //==============================================================================
        // Calibrated listening level: Main Out's level at which pink noise at -20 dBFS RMS
        // reads the reference SPL at the listening position.
        bool isCalibrated() const           { return props.containsKey ("tkCalMainDb") && props.containsKey ("tkCalSpl"); }
        double calibratedMainDb() const     { return props.getDoubleValue ("tkCalMainDb", 0.0); }
        double calibratedSpl() const        { return props.getDoubleValue ("tkCalSpl", 83.0); }

        int mainOut() const                 { return client.model().controlRoom ("mainout"); }
        double mainOutDb() const
        {
            const auto base = rme::Model::channel ("output", mainOut());
            const auto& m = client.model();
            return m.has (base + "volume") ? m.number (base + "volume", 0.0) : rme::FaderLaw::dbFromPosition (m.number (base + "faderlin", 0.0));
        }
        bool setMainOutDb (double db)
        {
            const int mo = mainOut();
            if (mo < 0 || ! client.isAnswering()) return false;
            client.send (rme::Model::channel ("output", mo) + "volume", juce::jlimit (-64.0, 6.0, db));
            return true;
        }

        /** The SPL meter read 'readingSpl' with the noise playing: the Main Out level for 'referenceSpl'. */
        bool calibrate (double readingSpl, double referenceSpl)
        {
            if (mainOut() < 0 || ! client.hasFullState()) return false;
            const double db = juce::jlimit (-64.0, 6.0, mainOutDb() + (referenceSpl - readingSpl));
            props.setValue ("tkCalMainDb", db);
            props.setValue ("tkCalSpl", referenceSpl);
            props.saveIfNeeded();
            return setMainOutDb (db);
        }

        /** Where Main Out is now, relative to the reference (dB). */
        double listeningOffsetNow() const   { return mainOutDb() - calibratedMainDb(); }

        /** The session's listening level, relative to the reference (absent: the session doesn't set it). */
        bool sessionHasListenLevel() const
        {
            auto* e = edit ? edit() : nullptr;
            return e != nullptr && e->state.hasProperty ("tkListenDb");
        }
        double sessionListenLevel() const
        {
            auto* e = edit ? edit() : nullptr;
            return e != nullptr ? (double) e->state.getProperty ("tkListenDb", 0.0) : 0.0;
        }
        void setSessionListenLevel (std::optional<double> db)
        {
            if (auto* e = edit ? edit() : nullptr)
            {
                if (db) e->state.setProperty ("tkListenDb", *db, nullptr);
                else    e->state.removeProperty ("tkListenDb", nullptr);
            }
        }
        bool applyListenLevel (double offsetDb)
        {
            return isCalibrated() && setMainOutDb (calibratedMainDb() + offsetDb);
        }

        //==============================================================================
        // Room EQ: what TotalMix had before the first correction written from here
        juce::var roomEqBackup() const
        {
            return juce::JSON::parse (props.getValue ("tkRoomEqBackup"));
        }
        void keepRoomEqBackup (const juce::var& v)
        {
            if (props.getValue ("tkRoomEqBackup").isEmpty())
            {
                props.setValue ("tkRoomEqBackup", juce::JSON::toString (v, true));
                props.saveIfNeeded();
            }
        }
        void clearRoomEqBackup()            { props.removeValue ("tkRoomEqBackup"); props.saveIfNeeded(); }

        //==============================================================================
        // Headphone mixes: a bus marked with the TotalMix output it feeds (tkCueOut). Its sends
        // carry the DAW's playback; the musicians' live inputs are mirrored into the same
        // TotalMix submix at the send level, with no latency.
        static inline const juce::Identifier cueProp { "tkCueOut" };

        struct Cue
        {
            te::AudioTrack* bus = nullptr;
            int totalMixOut = -1;        // the musician's output (pair's left channel)
            int dawPair = -1;            // the device output the bus plays on (its left channel), -1 if not a hardware out
        };

        std::vector<Cue> cues() const
        {
            std::vector<Cue> r;
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr) return r;
            for (auto* b : routing::buses (*e))
                if (b->state.hasProperty (cueProp))
                {
                    Cue c;
                    c.bus = b;
                    c.totalMixOut = (int) b->state.getProperty (cueProp, -1);
                    if (auto* w = dynamic_cast<te::WaveOutputDevice*> (b->getOutput().getOutputDevice (false)))
                        if (w->getChannels().getNumChannels() > 0) c.dawPair = w->getChannels()[0].indexInDevice;
                    r.push_back (c);
                }
            return r;
        }

        /** Tracks the last new headphone mix could not take a send from (their chains were full). */
        juce::StringArray lastCueWithoutSend;

        /** A new headphone mix for TotalMix output 'out' (left channel): a bus playing on the DAW
            output pair of the same number (so TotalMix's own routing carries it there), with
            pre-fader sends from every track at its fader's level (a copy of the mix to start). */
        te::AudioTrack* createCue (const juce::String& name, int out)
        {
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr) return nullptr;
            e->getUndoManager().beginNewTransaction ("New Headphone Mix");
            auto* bus = routing::createBus (*e, "Cue: " + name);
            if (bus == nullptr) return nullptr;
            bus->state.setProperty (cueProp, out, &e->getUndoManager());
            setCueOutput (*bus, out);
            lastCueWithoutSend.clear();
            for (auto* t : te::getAudioTracks (*e))
                if (t != bus && ! routing::isBus (*t))
                {
                    float db = 0.0f;
                    if (auto* vp = t->getVolumePlugin()) db = vp->getVolumeDb();
                    if (routing::addSend (*t, routing::busNumberOf (*bus), true, db) == nullptr) lastCueWithoutSend.add (t->getName());
                }
            return bus;
        }

        /** Points a headphone mix at another TotalMix output, and its bus at the DAW pair of that number. */
        void setCueOutput (te::AudioTrack& bus, int out)
        {
            bus.state.setProperty (cueProp, out, &bus.edit.getUndoManager());
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumWaveOutDevices(); ++i)
                if (auto* d = dm.getWaveOutDevice (i); d != nullptr && d->isEnabled()
                      && d->getChannels().getNumChannels() > 0 && d->getChannels()[0].indexInDevice == out)
                    bus.getOutput().setOutputToDeviceID (d->getDeviceID());
        }

        /** What each headphone mix sends into TotalMix now: (source bus, source, output) -> dB. */
        struct CueNode { juce::String bus; int source; int output; double db; };
        std::vector<CueNode> cueNodes() const
        {
            std::vector<CueNode> r;
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr || ! client.hasFullState()) return r;
            const auto& m = client.model();
            const auto live = monitorWhen() == 0 && e->getTransport().isPlaying() && ! e->getTransport().isRecording()
                                ? std::set<int>() : inputsOf (true);
            for (auto& c : cues())
            {
                if (c.totalMixOut < 0) continue;
                if (c.dawPair >= 0) r.push_back ({ "pb", m.pairLeft ("playback", c.dawPair), c.totalMixOut, 0.0 });
                double busDb = 0.0;
                if (auto* vp = c.bus->getVolumePlugin()) busDb = vp->getVolumeDb();
                for (auto* t : te::getAudioTracks (*e))
                {
                    auto* send = routing::findSend (*t, routing::busNumberOf (*c.bus));
                    if (send == nullptr || send->isMute()) continue;
                    for (auto* in : e->getEditInputDevices().getDevicesForTargetTrack (*t))
                        if (in->isRecordingEnabled (t->itemID))
                            if (auto* w = dynamic_cast<te::WaveInputDevice*> (&in->getInputDevice()); w != nullptr && ! w->isTrackDevice())   // another track's sound is no interface channel
                                for (auto& ci : w->getChannels())
                                    if (ci.indexInDevice >= 0 && live.count (ci.indexInDevice) > 0)
                                    {
                                        const double db = send->getGainDb() + busDb;
                                        r.push_back ({ "in", m.pairLeft ("input", ci.indexInDevice), c.totalMixOut,
                                                       db < -64.9 ? rme::FaderLaw::offDb : juce::jmin (6.0, db) });
                                    }
                }
            }
            // one entry per node (a stereo input's two channels, or two tracks on one input: the louder)
            std::map<std::tuple<juce::String, int, int>, double> best;
            for (auto& n : r)
            {
                auto k = std::make_tuple (n.bus, n.source, n.output);
                auto it = best.find (k);
                if (it == best.end() || n.db > it->second) best[k] = n.db;
            }
            r.clear();
            for (auto& [k, db] : best) r.push_back ({ std::get<0> (k), std::get<1> (k), std::get<2> (k), db });
            return r;
        }

        /** The inputs a headphone mix carries live (the DAW's own monitoring of them goes quiet). */
        std::set<int> cueLiveInputs() const
        {
            std::set<int> r;
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr || cues().empty()) return r;
            if (monitorWhen() == 0 && e->getTransport().isPlaying() && ! e->getTransport().isRecording()) return r;
            return inputsOf (true);
        }

    private:
        te::Engine& engine;
        juce::PropertiesFile& props;
        std::function<te::Edit*()> edit;
        rme::DirectMonitor monitor;
        int pendingSnapshot = 0;
        bool pendingListen = false;
        struct SavedNode { juce::String address; juce::var previous; double sent; };
        std::map<std::tuple<juce::String, int, int>, SavedNode> cueSaved;    // (bus, source, output) -> how to put it back

        void updateCues()
        {
            std::map<std::tuple<juce::String, int, int>, double> want;
            for (auto& n : cueNodes()) want[std::make_tuple (n.bus, n.source, n.output)] = n.db;
            const auto& m = client.model();
            for (auto it = cueSaved.begin(); it != cueSaved.end();)
            {
                if (want.count (it->first) == 0)
                {
                    client.send (it->second.address, it->second.previous);
                    it = cueSaved.erase (it);
                }
                else ++it;
            }
            for (auto& [k, db] : want)
            {
                const auto base = "/mix/" + std::get<0> (k) + "/" + juce::String (std::get<1> (k)) + "/" + juce::String (std::get<2> (k)) + "/";
                auto it = cueSaved.find (k);
                if (it == cueSaved.end())
                {
                    SavedNode s;
                    if (m.has (base + "fader"))         s = { base + "fader", m.get (base + "fader"), db };
                    else if (m.has (base + "faderlin")) s = { base + "faderlin", m.get (base + "faderlin"), db };
                    else                                s = { base + "fader", rme::FaderLaw::offDb, db };
                    cueSaved[k] = s;
                    client.send (base + "fader", db);
                }
                else if (std::abs (it->second.sent - db) > 0.01)
                {
                    it->second.sent = db;
                    client.send (base + "fader", db);
                }
            }
        }

        void releaseCues()
        {
            for (auto& [k, s] : cueSaved) client.send (s.address, s.previous);
            cueSaved.clear();
        }
        std::map<juce::String, te::InputDevice::MonitorMode> savedModes;    // device ID -> its mode before

        void connect() { client.start (settings()); }

        std::set<int> inputsOf (bool armedOnly) const
        {
            std::set<int> r;
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr) return r;
            for (auto* t : te::getAudioTracks (*e))
                for (auto* in : e->getEditInputDevices().getDevicesForTargetTrack (*t))
                    if (! armedOnly || in->isRecordingEnabled (t->itemID))
                        if (auto* w = dynamic_cast<te::WaveInputDevice*> (&in->getInputDevice()); w != nullptr && ! w->isTrackDevice())   // another track's sound is no interface channel
                            for (auto& ci : w->getChannels())
                                if (ci.indexInDevice >= 0) r.insert (ci.indexInDevice);
            return r;
        }

        /** The armed inputs to hear through TotalMix now. */
        std::set<int> wanted() const
        {
            auto* e = edit ? edit() : nullptr;
            if (e == nullptr || ! monitorOn()) return {};
            auto& tr = e->getTransport();
            if (monitorWhen() == 0 && tr.isPlaying() && ! tr.isRecording()) return {};   // Auto Input: playback while playing
            return inputsOf (true);
        }

        void timerCallback() override
        {
            if (! isOn()) return;
            if (pendingSnapshot > 0 && client.isAnswering() && client.hasFullState())
            {
                loadSnapshot (pendingSnapshot);
                pendingSnapshot = 0;
            }
            if (! client.isAnswering()) return;          // hold still: what it doesn't hear can't be put back
            if (pendingListen && client.hasFullState())
            {
                if (sessionHasListenLevel()) applyListenLevel (sessionListenLevel());
                pendingListen = false;
            }

            const auto w = wanted();
            monitor.update (client, w, monitorOptions());
            updateCues();
            std::set<int> heard = monitor.isActive() && silenceDaw() ? w : std::set<int>();
            if (! cueSaved.empty() && silenceDaw())
                for (int ch : cueLiveInputs()) heard.insert (ch);
            restoreSoftwareMonitoring (heard);
        }

        /** The DAW's input monitoring off for devices TotalMix now monitors; back for the rest. */
        void restoreSoftwareMonitoring (const std::set<int>& heard)
        {
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
            {
                auto* w = dm.getWaveInDevice (i);
                if (w == nullptr) continue;
                bool inUse = false;
                for (auto& ci : w->getChannels()) inUse = inUse || heard.count (ci.indexInDevice) > 0;
                const auto id = w->getDeviceID();
                auto saved = savedModes.find (id);
                if (inUse && saved == savedModes.end() && w->getMonitorMode() != te::InputDevice::MonitorMode::off)
                {
                    savedModes[id] = w->getMonitorMode();
                    w->setMonitorMode (te::InputDevice::MonitorMode::off);
                }
                else if (! inUse && saved != savedModes.end())
                {
                    if (w->getMonitorMode() == te::InputDevice::MonitorMode::off) w->setMonitorMode (saved->second);
                    savedModes.erase (saved);
                }
            }
        }
    };
}
