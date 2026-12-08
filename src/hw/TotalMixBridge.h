#pragma once

#include <JuceHeader.h>
#include "TotalMix.h"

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
        /** A session opened: its snapshot loads as soon as TotalMix answers. */
        void sessionOpened()                { pendingSnapshot = sessionSnapshot(); }
        void loadSnapshot (int n)           { if (n > 0) client.send ("/snapshot/load/" + juce::String (n), 1.0); }

    private:
        te::Engine& engine;
        juce::PropertiesFile& props;
        std::function<te::Edit*()> edit;
        rme::DirectMonitor monitor;
        int pendingSnapshot = 0;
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
                        if (auto* w = dynamic_cast<te::WaveInputDevice*> (&in->getInputDevice()))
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

            const auto w = wanted();
            monitor.update (client, w, monitorOptions());
            restoreSoftwareMonitoring (monitor.isActive() && silenceDaw() ? w : std::set<int>());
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
