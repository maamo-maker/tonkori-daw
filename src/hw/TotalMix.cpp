#include "../net/Gate.h"
#include "TotalMix.h"
#include "../engine/LatencyProbe.h"

namespace tonkori::rme
{
    //==============================================================================
    // Client

    Client::Client() = default;
    Client::~Client() { stop(); }

    bool Client::start (const Settings& s)
    {
        stop();
        settings = s;
        // a mixer on another machine is a line that leaves this one: asked of the gate, like every other
        juce::String refused;
        if (! net::isThisMac (s.host) && ! net::mayUse (net::What::mixer, refused)) { setState (State::unplugged); return false; }
        socket = std::make_unique<juce::DatagramSocket> (false);
        socket->setEnablePortReuse (false);
        if (! socket->bindToPort (s.totalMixOut))
        {
            socket.reset();
            setState (State::portBusy);
            return false;
        }
        receiver.addListener (this);
        receiver.connectToSocket (*socket);
        sender.connect (s.host, s.totalMixIn);
        open = true;
        mixer.clear();
        fullState = false;
        lastHeard = everHeard = lastRequest = 0;
        setState (State::waiting);
        startTimer (30);
        requestAll();
        return true;
    }

    void Client::stop()
    {
        stopTimer();
        if (open)
        {
            receiver.disconnect();            // stops the network thread before the listener and the socket go
            receiver.removeListener (this);
            socket.reset();
            sender.disconnect();
            open = false;
        }
        {
            const juce::ScopedLock sl (lock);
            incoming.clear();
        }
        setState (State::off);
    }

    juce::String Client::stateText() const
    {
        const auto ports = "port " + juce::String (settings.totalMixIn) + " in, " + juce::String (settings.totalMixOut) + " out";
        switch (state)
        {
            case State::off:       return "Not connected.";
            case State::unplugged: return net::unplugged() ? net::whyNot (net::What::mixer) : juce::String ("Not connected.");
            case State::portBusy:  return "Port " + juce::String (settings.totalMixOut) + " is taken by another program. Choose another outgoing port, here and in TotalMix FX.";
            case State::waiting:   return "Waiting for TotalMix FX (" + ports + ", " + settings.host + ").";
            case State::silent:    return "TotalMix FX stopped answering: closed, or OSC Control turned off.";
            case State::answering:
            {
                auto t = mixer.deviceName();
                if (t.isEmpty()) t = "TotalMix FX";
                t << " answering";
                if (! fullState) t << ", reading its mixer...";
                const auto dsp = mixer.number ("/status/dsp", -1.0);
                if (dsp >= 0) t << " (DSP " << juce::roundToInt (dsp) << " %)";
                return t;
            }
        }
        return {};
    }

    bool Client::send (const juce::String& address, const juce::var& value)
    {
        if (onSend) onSend (address, value);
        const bool trigger = address.startsWith ("/send") || address.startsWith ("/snapshot/load/")
                              || address == "/undo" || address == "/redo";
        if (! trigger)
        {
            mixer.set (address, value);
            sendChangeMessage();
        }
        if (! open) return false;
        try
        {
            juce::OSCMessage m { juce::OSCAddressPattern (address) };
            if (value.isString()) m.addString (value.toString());
            else                  m.addFloat32 ((float) (double) value);
            return sender.send (m);
        }
        catch (...) { return false; }      // an address JUCE won't format: nothing sent
    }

    void Client::requestAll()
    {
        lastRequest = juce::Time::getMillisecondCounter();
        send ("/sendall", 1.0);
    }

    void Client::oscMessageReceived (const juce::OSCMessage& m) { take (m); }

    void Client::oscBundleReceived (const juce::OSCBundle& b)
    {
        for (auto& e : b)
        {
            if (e.isMessage())     take (e.getMessage());
            else if (e.isBundle()) oscBundleReceived (e.getBundle());
        }
    }

    void Client::take (const juce::OSCMessage& m)
    {
        juce::var v;
        if (! m.isEmpty())
        {
            const auto& a = m[0];
            if (a.isFloat32())     v = (double) a.getFloat32();
            else if (a.isInt32())  v = a.getInt32();
            else if (a.isString()) v = a.getString();
        }
        const juce::ScopedLock sl (lock);
        if (incoming.size() < 500000) incoming.emplace_back (m.getAddressPattern().toString(), v);
    }

    void Client::pump()
    {
        std::vector<std::pair<juce::String, juce::var>> got;
        {
            const juce::ScopedLock sl (lock);
            got.swap (incoming);
        }
        if (got.empty()) return;

        bool changed = false;
        for (auto& [address, value] : got)
        {
            mixer.set (address, value);
            if (! address.startsWith ("/level/")) changed = true;
            if (address.endsWith ("/name") && ! address.startsWith ("/status")) fullState = true;
        }
        lastHeard = juce::Time::getMillisecondCounter();
        if (everHeard == 0) everHeard = lastHeard;
        if (state != State::answering)
        {
            const bool cameBack = state == State::silent;
            setState (State::answering);
            if (cameBack) requestAll();          // TotalMix restarted: its mixer may differ now
        }
        if (changed) sendChangeMessage();
    }

    void Client::timerCallback()
    {
        pump();
        if (! open) return;
        const auto now = juce::Time::getMillisecondCounter();
        if (! fullState && now - lastRequest > 3000)
            requestAll();
        else if (now - lastHeard > 2000 && now - lastRequest > 2000)
        {
            lastRequest = now;
            send ("/sendstate", 1.0);            // quiet when nothing changes: ask for a sign of life
        }
        if (state == State::answering && now - lastHeard > 5000)
            setState (State::silent);
    }

    void Client::setState (State s)
    {
        if (state == s) return;
        state = s;
        sendChangeMessage();
    }

    //==============================================================================
    std::vector<Finding> checkRecordPath (const Model& m, const std::vector<int>& inputs)
    {
        std::vector<Finding> out;
        std::set<juce::String> seen;
        auto processing = [&m] (const juce::String& base)
        {
            juce::StringArray fx;
            if (m.number (base + "eq/enable", 0) > 0.5)       fx.add ("EQ");
            if (m.number (base + "dynamics/enable", 0) > 0.5) fx.add ("Dynamics");
            if (m.number (base + "lowcut/enable", 0) > 0.5)   fx.add ("Low Cut");
            return fx;
        };

        for (int ch : inputs)
        {
            // Loopback is set per output: record channel n then carries output n instead of input n
            const int ol = m.pairLeft ("output", ch);
            const auto outBase = Model::channel ("output", ol);
            if (m.number (outBase + "loopback", 0) > 0.5)
            {
                if (! seen.insert (outBase).second) continue;
                out.push_back ({ ch, "Records " + m.channelName ("output", ol) + " (its Loopback is on), not the input "
                                       + m.channelName ("input", m.pairLeft ("input", ch)) + ".", true });
                const auto fx = processing (outBase);
                if (! fx.isEmpty())
                    out.push_back ({ ch, m.channelName ("output", ol) + ": its " + fx.joinIntoString (", ")
                                           + " is recorded too (with Loopback the output's processing is in the record path).", true });
                continue;
            }

            const int l = m.pairLeft ("input", ch);
            const auto inBase = Model::channel ("input", l);
            if (! seen.insert (inBase).second) continue;
            const auto fx = processing (inBase);
            if (! fx.isEmpty())
                out.push_back ({ ch, m.channelName ("input", l) + ": " + fx.joinIntoString (", ")
                                       + " on in TotalMix. Recorded only if TotalMix's 'EQ+D for Record' option is on (it is off by default).", false });
        }
        return out;
    }

    //==============================================================================
    void DirectMonitor::update (Client& c, const std::set<int>& wanted, const Options& o)
    {
        const auto& m = c.model();
        std::set<std::pair<int, int>> want;
        if (c.hasFullState())
        {
            std::vector<int> outs;
            if (o.mainOut)
                if (const int x = m.controlRoom ("mainout"); x >= 0) outs.push_back (x);
            for (int i = 0; i < 4; ++i)
                if (o.phones[(size_t) i])
                    if (const int x = m.controlRoom ("phones" + juce::String (i + 1)); x >= 0) outs.push_back (x);
            for (int ch : wanted)
                for (int out : outs)
                    want.insert ({ m.pairLeft ("input", ch), out });
        }

        for (auto it = nodes.begin(); it != nodes.end();)
        {
            if (want.count (it->first) == 0)
            {
                c.send (it->second.address, it->second.previous);
                it = nodes.erase (it);
            }
            else ++it;
        }

        const bool levelChanged = std::abs (o.levelDb - appliedLevel) > 1.0e-9;
        appliedLevel = o.levelDb;
        for (auto& k : want)
        {
            const auto base = "/mix/in/" + juce::String (k.first) + "/" + juce::String (k.second) + "/";
            if (nodes.count (k) == 0)
            {
                Saved s;
                if (m.has (base + "fader"))         s = { base + "fader", m.get (base + "fader") };
                else if (m.has (base + "faderlin")) s = { base + "faderlin", m.get (base + "faderlin") };
                else                                s = { base + "fader", FaderLaw::offDb };
                nodes[k] = s;
                c.send (base + "fader", o.levelDb);
            }
            else if (levelChanged)
                c.send (base + "fader", o.levelDb);
        }
    }

    void DirectMonitor::releaseAll (Client& c)
    {
        for (auto& [k, s] : nodes) c.send (s.address, s.previous);
        nodes.clear();
    }

    std::vector<DirectMonitor::Route> DirectMonitor::routes() const
    {
        std::vector<Route> r;
        for (auto& [k, s] : nodes) r.push_back ({ k.first, k.second });
        return r;
    }

    //==============================================================================
    namespace bitexact
    {
        std::vector<int> makeSequence (int length, juce::uint32 seed)
        {
            std::vector<int> s ((size_t) juce::jmax (0, length));
            juce::uint32 x = seed != 0 ? seed : 1u;
            for (auto& v : s)
            {
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;          // xorshift32
                v = (int) (x >> 9) - (1 << 22);                    // 23 random bits, centred: +-2^22
            }
            return s;
        }

        Result analyse (const std::vector<int>& sent, const std::vector<float>& received, int maxLag)
        {
            Result r;
            const int n = (int) sent.size();
            float peak = 0;
            for (auto x : received) peak = juce::jmax (peak, std::abs (x));
            maxLag = juce::jmin (maxLag, (int) received.size() - n);
            if (n == 0 || peak < 1.0e-7f || maxLag < 0) return r;      // silent

            // the first 32 samples, exactly, at each lag; a changed path falls back to correlation
            int lag = -1;
            const int head = juce::jmin (32, n);
            for (int l = 0; l <= maxLag && lag < 0; ++l)
            {
                int j = 0;
                while (j < head && toInt (received[(size_t) (l + j)]) == sent[(size_t) j]) ++j;
                if (j == head) lag = l;
            }
            if (lag < 0)
            {
                std::vector<float> s (sent.size());
                for (size_t i = 0; i < sent.size(); ++i) s[i] = toFloat (sent[i]);
                lag = juce::jlimit (0, maxLag, juce::roundToInt (latency::Probe::estimate (s, received, maxLag).samples));
            }
            r.lag = lag;

            double xs = 0, ss = 0;
            for (int i = 0; i < n; ++i)
            {
                const float x = received[(size_t) (lag + i)];
                const int err = std::abs (toInt (x) - sent[(size_t) i]);
                if (err != 0 || x != toFloat (sent[(size_t) i])) ++r.differing;      // off the 24-bit grid counts too
                r.maxErrorLsb = juce::jmax (r.maxErrorLsb, err);
                const double s = toFloat (sent[(size_t) i]);
                xs += x * s;
                ss += s * s;
            }
            r.compared = n;
            if (r.differing == 0) { r.kind = Result::Kind::exact; return r; }

            const double g = ss > 0 ? xs / ss : 0.0;
            double res = 0;
            for (int i = 0; i < n; ++i)
            {
                const double e = received[(size_t) (lag + i)] - g * toFloat (sent[(size_t) i]);
                res += e * e;
            }
            r.gainDb = std::abs (g) > 1.0e-9 ? 20.0 * std::log10 (std::abs (g)) : -300.0;
            r.kind = (ss > 0 && res / ss < 1.0e-9 && std::abs (r.gainDb) > 0.0005) ? Result::Kind::levelDiffers : Result::Kind::changed;
            return r;
        }

        juce::String describe (const Result& r, double sr, int reported)
        {
            auto ms = [sr] (int n) { return juce::String (n * 1000.0 / sr, 2) + " ms"; };
            auto trip = [&] (const Result& x)
            {
                juce::String t;
                t << "Digital round trip: " << x.lag << " samples (" << ms (x.lag) << "); the driver reports " << reported;
                if (x.lag != reported) t << " (" << (x.lag > reported ? "+" : "") << (x.lag - reported) << ")";
                return t + ".";
            };
            switch (r.kind)
            {
                case Result::Kind::exact:
                    return "Bit-exact. All " + juce::String (r.compared) + " samples came back identical, 24-bit, through TotalMix and the driver. " + trip (r);
                case Result::Kind::levelDiffers:
                    return "Not bit-exact: the level changed by " + juce::String (r.gainDb, 3) + " dB on the way (a fader, pan, or a mono channel's pan law in TotalMix). " + trip (r);
                case Result::Kind::changed:
                    return "Not bit-exact: " + juce::String (r.differing) + " of " + juce::String (r.compared) + " samples differ (up to "
                           + juce::String (r.maxErrorLsb) + " LSB). Something changes the signal: processing, dither, or a sample-rate mismatch between the DAW and the interface.";
                case Result::Kind::silent:
                    return "Nothing came back. Check that TotalMix FX is answering (Loopback is set over OSC), and that this output and input are on in the audio settings.";
            }
            return {};
        }

        std::vector<Change> plan (const Model& m, int outputChannel, juce::String& whyNot)
        {
            whyNot.clear();
            std::vector<Change> c;
            const int L = m.pairLeft ("output", outputChannel);
            const auto out = Model::channel ("output", L);
            if (! m.has (out + "loopback"))
            {
                whyNot = "TotalMix FX hasn't reported output " + juce::String (L + 1) + " yet: connect, and wait for it to send its mixer.";
                return {};
            }

            auto add = [&] (const juce::String& address, const juce::var& value)
            {
                if (! m.has (address)) return;                  // only what TotalMix reported: it must go back exactly
                const auto prev = m.get (address);
                if (prev.isString() || std::abs ((double) prev - (double) value) > 1.0e-9)
                    c.push_back ({ address, value, prev });
            };
            auto level = [&] (const juce::String& base, const juce::String& dbKey, double db)
            {
                if (m.has (base + dbKey))           { add (base + dbKey, db); return true; }
                if (m.has (base + "faderlin"))      { add (base + "faderlin", FaderLaw::positionFromDb (db)); return true; }
                return false;
            };
            auto straight = [&] (const juce::String& bus, int ch)
            {
                const auto base = Model::channel (bus, ch);
                add (base + "mute", 0.0);
                add (base + "phase", 0.0);
                add (base + "msproc", 0.0);
                if (m.isStereo (bus, ch)) add (Model::channel (bus, ch + 1) + "phase", 0.0);
                for (auto& a : m.withPrefix (base))
                    if (a.endsWith ("/enable")) add (a, 0.0);   // EQ, dynamics, low cut, AutoLevel, room EQ...
            };

            add (out + "loopback", 1.0);
            if (! level (out, "volume", 0.0))
            {
                whyNot = "TotalMix FX hasn't reported the level of " + m.channelName ("output", L) + ".";
                return {};
            }
            add (out + "balpan", 0.0);
            straight ("output", L);
            const int pb = m.pairLeft ("playback", L);
            straight ("playback", pb);

            const int ins = juce::jmax (m.numChannels ("input"), L + 2), pbs = juce::jmax (m.numChannels ("playback"), L + 2);
            bool through = false;
            for (int s = 0; s < pbs; ++s)
            {
                const auto base = "/mix/pb/" + juce::String (s) + "/" + juce::String (L) + "/";
                if (s == pb)
                {
                    through = level (base, "fader", 0.0);
                    add (base + "balpan", 0.0);
                }
                else if (m.has (base + "fader"))    add (base + "fader", FaderLaw::offDb);
                else if (m.has (base + "faderlin")) add (base + "faderlin", 0.0);
            }
            if (! through)
            {
                whyNot = "TotalMix FX hasn't reported the send from playback " + juce::String (pb + 1) + " to " + m.channelName ("output", L) + ".";
                return {};
            }
            for (int s = 0; s < ins; ++s)
            {
                const auto base = "/mix/in/" + juce::String (s) + "/" + juce::String (L) + "/";
                if (m.has (base + "fader"))         add (base + "fader", FaderLaw::offDb);
                else if (m.has (base + "faderlin")) add (base + "faderlin", 0.0);
            }

            for (int g = 1; g <= 4; ++g)
            {
                add ("/fadergroup/" + juce::String (g), 0.0);
                add ("/mutegroup/" + juce::String (g), 0.0);
                add ("/sologroup/" + juce::String (g), 0.0);
            }
            add ("/globalsolo", 0.0);
            add ("/controlroom/talkback", 0.0);
            if (m.controlRoom ("mainout") == L)
            {
                add ("/controlroom/dim", 0.0);
                add ("/controlroom/mainmono", 0.0);
                add ("/controlroom/speakerb", 0.0);
            }
            return c;
        }

        Run::Run (int o, int i, std::vector<int> seq, int lag)
            : outCh (o), inCh (i), maxLag (lag), sequence (std::move (seq))
        {
            played.resize (sequence.size());
            for (size_t k = 0; k < sequence.size(); ++k) played[k] = toFloat (sequence[k]);
            recorded.assign (sequence.size() + (size_t) juce::jmax (0, maxLag), 0.0f);
        }

        void Run::audioDeviceAboutToStart (juce::AudioIODevice* d)
        {
            if (d == nullptr) return;
            sampleRate = d->getCurrentSampleRate();
            reportedRoundTrip = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
        }

        void Run::audioDeviceIOCallbackWithContext (const float* const* ins, int numIns, float* const* outs, int numOuts,
                                                    int n, const juce::AudioIODeviceCallbackContext&)
        {
            for (int ch = 0; ch < numOuts; ++ch)
                if (outs[ch] != nullptr) juce::FloatVectorOperations::clear (outs[ch], n);
            if (done.load()) return;

            for (int i = 0; i < n && pos < recorded.size(); ++i, ++pos)
            {
                if (outCh >= 0 && outCh < numOuts && outs[outCh] != nullptr && pos < played.size()) outs[outCh][i] = played[pos];
                if (inCh >= 0 && inCh < numIns && ins[inCh] != nullptr) recorded[pos] = ins[inCh][i];
            }
            if (pos >= recorded.size()) done = true;
        }
    }
}
