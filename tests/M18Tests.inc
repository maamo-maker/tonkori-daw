// Included by EngineSelfTest.cpp. RME TotalMix FX over Global OSC: the fader law; a fake TotalMix FX
// on two real UDP ports (the request for its state, the state in nested bundles, the record-path
// check, zero-latency monitoring raised and put back exactly); the bit-exact loopback test (its
// TotalMix plan and the way back, the analysis, and the device callback through a delay line).

#include "../src/hw/TotalMix.h"
#include "../src/engine/Resample.h"

namespace tmtest
{
    using namespace tonkori;

    /** TotalMix FX as the client sees it: listens on its incoming port, sends from its outgoing one. */
    struct FakeTotalMix : juce::OSCReceiver::Listener<juce::OSCReceiver::RealtimeCallback>
    {
        juce::OSCReceiver in;
        juce::OSCSender out;
        juce::CriticalSection lock;
        std::vector<std::pair<juce::String, float>> got;

        bool start (int inPort, int outPort)
        {
            if (! in.connect (inPort)) return false;
            in.addListener (this);
            return out.connect ("127.0.0.1", outPort);
        }
        ~FakeTotalMix() override { in.disconnect(); in.removeListener (this); }

        void oscMessageReceived (const juce::OSCMessage& m) override
        {
            const juce::ScopedLock sl (lock);
            got.emplace_back (m.getAddressPattern().toString(), (! m.isEmpty() && m[0].isFloat32()) ? m[0].getFloat32() : -12345.0f);
        }
        void oscBundleReceived (const juce::OSCBundle&) override {}

        bool received (const juce::String& address, float value)
        {
            const juce::ScopedLock sl (lock);
            for (auto& [a, v] : got) if (a == address && std::abs (v - value) < 1.0e-4f) return true;
            return false;
        }
        bool received (const juce::String& address)
        {
            const juce::ScopedLock sl (lock);
            for (auto& [a, v] : got) if (a == address) return true;
            return false;
        }
        void clear() { const juce::ScopedLock sl (lock); got.clear(); }
    };

    template <typename Cond>
    static bool waitFor (rme::Client& c, Cond cond, int ms = 2000)
    {
        for (int t = 0; t < ms; t += 5)
        {
            c.pump();
            if (cond()) return true;
            juce::Thread::sleep (5);
        }
        c.pump();
        return cond();
    }

    static juce::OSCMessage msg (const juce::String& a, float v)            { juce::OSCMessage m { juce::OSCAddressPattern (a) }; m.addFloat32 (v); return m; }
    static juce::OSCMessage msg (const juce::String& a, const char* text)   { juce::OSCMessage m { juce::OSCAddressPattern (a) }; m.addString (text); return m; }

    /** The fake interface's mixer: a MADIface with stereo and mono channels, Loopback on one output,
        EQ on one input, and sends in dB and in positions. */
    static std::vector<juce::OSCMessage> mixerState()
    {
        return {
            msg ("/status/device", "MADIface XT (23635763)"),
            msg ("/input/0/name", "MADI 1/2"), msg ("/input/0/stereo", 1.0f), msg ("/input/0/eq/enable", 1.0f),
            msg ("/input/0/dynamics/enable", 0.0f), msg ("/input/0/lowcut/enable", 1.0f),
            msg ("/input/2/name", "MADI 3/4"), msg ("/input/2/stereo", 1.0f),
            msg ("/input/4/name", "MADI 5"), msg ("/input/4/stereo", 0.0f),
            msg ("/output/0/name", "AN 1/2"), msg ("/output/0/stereo", 1.0f), msg ("/output/0/volume", 0.0f), msg ("/output/0/loopback", 0.0f),
            msg ("/output/2/name", "MADI 3/4"), msg ("/output/2/stereo", 1.0f), msg ("/output/2/loopback", 1.0f),
            msg ("/output/2/eq/enable", 1.0f), msg ("/output/2/volume", -3.0f),
            msg ("/output/4/name", "MADI 5/6"), msg ("/output/4/stereo", 1.0f), msg ("/output/4/loopback", 0.0f), msg ("/output/4/volume", -10.0f),
            msg ("/output/4/balpan", 0.0f), msg ("/output/4/mute", 1.0f), msg ("/output/4/eq/enable", 1.0f), msg ("/output/4/phase", 0.0f),
            msg ("/output/5/phase", 1.0f),
            msg ("/output/6/name", "Phones"), msg ("/output/6/stereo", 1.0f),
            msg ("/playback/4/name", "MADI 5/6"), msg ("/playback/4/stereo", 1.0f), msg ("/playback/4/mute", 0.0f),
            msg ("/mix/pb/4/4/fader", -300.0f), msg ("/mix/pb/0/4/fader", -6.0f), msg ("/mix/in/0/4/faderlin", 0.5f),
            msg ("/mix/in/0/0/fader", -300.0f), msg ("/mix/in/0/6/fader", -12.0f), msg ("/mix/in/4/0/faderlin", 0.25f),
            msg ("/controlroom/mainout", 0.0f), msg ("/controlroom/phones1", 6.0f), msg ("/controlroom/phones2", -1.0f),
            msg ("/fadergroup/1", 1.0f), msg ("/globalsolo", 0.0f),
            msg ("/level/in/0", -20.0f)
        };
    }

    /** Sent as TotalMix does: bundles of up to 16 messages, one of them nested. */
    static void sendState (FakeTotalMix& fake)
    {
        auto all = mixerState();
        for (size_t i = 0; i < all.size(); i += 16)
        {
            juce::OSCBundle b;
            for (size_t k = i; k < juce::jmin (all.size(), i + 16); ++k)
            {
                if (k == i + 3)
                {
                    juce::OSCBundle inner;
                    inner.addElement (all[k]);
                    b.addElement (inner);
                }
                else b.addElement (all[k]);
            }
            fake.out.send (b);
        }
    }

    //==============================================================================
    static void faderLawTests()
    {
        using L = rme::FaderLaw;
        check (std::abs (L::dbFromPosition (0.5) - -12.13) < 0.01, "Fader law: position 0.5 is -12.13 dB (RME's curve)");
        check (std::abs (L::dbFromPosition (836.0 / 1023.0)) < 1.0e-9 && std::abs (L::dbFromPosition (1.0) - 6.0) < 1.0e-9
                 && std::abs (L::dbFromPosition (649.0 / 1023.0) - -6.0) < 1.0e-9,
               "Fader law: unity at step 836, +6 dB at the top, the two segments meet at -6 dB");
        check (L::dbFromPosition (0.0) == L::offDb && L::positionFromDb (-80.0) == 0.0, "Fader law: off below -64.9 dB, both ways");
        double worst = 0, prev = -1000;
        bool rising = true;
        for (int s = 1; s <= 1023; ++s)
        {
            const double p = s / 1023.0, db = L::dbFromPosition (p);
            if (db == L::offDb) continue;
            rising = rising && db > prev;
            prev = db;
            worst = juce::jmax (worst, std::abs (L::positionFromDb (db) - p));
        }
        check (worst < 1.0e-9 && rising, "Fader law: every step rises, and dB back to the same position (worst " + juce::String (worst, 12) + ")");
    }

    static void clientTests()
    {
        const int tmIn = 47104, tmOut = 49104;
        FakeTotalMix fake;
        check (fake.start (tmIn, tmOut), "Fake TotalMix FX listening (UDP " + juce::String (tmIn) + ")");

        rme::Client client;
        juce::StringArray sent;
        client.onSend = [&sent] (const juce::String& a, const juce::var&) { sent.add (a); };
        check (client.start ({ "127.0.0.1", tmIn, tmOut }), "Client opens its port (UDP " + juce::String (tmOut) + ")");
        check (waitFor (client, [&] { return fake.received ("/sendall", 1.0f); }), "Client asks TotalMix for its whole state (/sendall 1.0)");
        check (! client.isAnswering() && ! client.hasFullState(), "Nothing claimed before TotalMix answers");

        sendState (fake);
        check (waitFor (client, [&] { return client.model().has ("/level/in/0") && client.model().has ("/mix/in/4/0/faderlin"); }),
               "The state arrives in bundles, a nested one included");
        const auto& m = client.model();
        check (client.isAnswering() && client.hasFullState() && m.deviceName() == "MADIface XT (23635763)"
                 && client.stateText().contains ("MADIface XT (23635763)"),
               "Answering, with the interface and its serial number: " + client.stateText());

        check (m.pairLeft ("input", 1) == 0 && m.pairLeft ("input", 5) == 5 && m.channelName ("input", 1) == "MADI 1/2"
                 && m.channelName ("input", 5) == "Input 6",
               "Stereo pairs addressed by the left channel; a channel without a name gets one");
        check (std::abs (m.nodeDb ("in", 4, 0) - rme::FaderLaw::dbFromPosition (0.25)) < 1.0e-6 && m.nodeDb ("in", 0, 0) == rme::FaderLaw::offDb,
               "Sends read in dB or as positions");

        {
            rme::Model x;
            x.set ("/mix/in/0/0/fader", -6.0);
            x.set ("/mix/in/0/0/faderlin", 0.5);
            check (! x.has ("/mix/in/0/0/fader") && x.has ("/mix/in/0/0/faderlin"), "A level's newest form replaces the other (no stale value read back)");
        }

        // record path
        const auto found = rme::checkRecordPath (m, { 0, 1, 2, 3, 4 });
        bool eqInput = false, loop = false, loopEq = false;
        for (auto& f : found)
        {
            eqInput = eqInput || (f.input == 0 && f.text.contains ("EQ, Low Cut") && f.text.contains ("EQ+D for Record") && ! f.altersRecording);
            loop = loop || (f.input == 2 && f.text.contains ("Loopback") && f.altersRecording);
            loopEq = loopEq || (f.input == 2 && f.text.contains ("its EQ") && f.altersRecording);
        }
        check (found.size() == 3 && eqInput && loop && loopEq,
               "Record path: input EQ/Low Cut (recorded only with EQ+D for Record), Loopback, and the looped output's EQ; the clean mono input says nothing");

        // zero-latency monitoring
        rme::DirectMonitor dm;
        rme::DirectMonitor::Options o;
        o.mainOut = true;
        o.phones[0] = true;
        o.phones[1] = true;       // not assigned in TotalMix: no route
        fake.clear();
        dm.update (client, { 1 }, o);
        check (dm.routes().size() == 2 && waitFor (client, [&] { return fake.received ("/mix/in/0/0/fader", 0.0f) && fake.received ("/mix/in/0/6/fader", 0.0f); }),
               "Armed input 2 (right of the MADI 1/2 pair) is raised to 0 dB in Main Out and Phones 1, not in the unassigned Phones 2");
        o.levelDb = 3.0;
        dm.update (client, { 1 }, o);
        check (waitFor (client, [&] { return fake.received ("/mix/in/0/0/fader", 3.0f) && fake.received ("/mix/in/0/6/fader", 3.0f); }),
               "A new monitoring level goes to every route");
        dm.update (client, { 1, 4 }, o);
        dm.update (client, {}, o);
        check (! dm.isActive() && waitFor (client, [&] { return fake.received ("/mix/in/0/0/fader", -300.0f) && fake.received ("/mix/in/0/6/fader", -12.0f)
                                                                && fake.received ("/mix/in/4/0/faderlin", 0.25f); }),
               "Disarmed: every send goes back to exactly what it was (-300 dB off, -12 dB, position 0.25)");
        check (client.model().nodeDb ("in", 0, 6) == -12.0 && std::abs (client.model().number ("/mix/in/4/0/faderlin", 0) - 0.25) < 1.0e-6,
               "The client's picture of the mixer follows what it sent (TotalMix does not echo)");

        // a second client on the same port
        rme::Client other;
        check (! other.start ({ "127.0.0.1", tmIn, tmOut }) && other.getState() == rme::Client::State::portBusy
                 && other.stateText().contains (juce::String (tmOut)),
               "A taken port is reported, by number");

        // the bit-exact plan, sent and put back
        juce::String why;
        const auto plan = rme::bitexact::plan (client.model(), 5, why);
        auto has = [&plan] (const juce::String& a, double v, double prev)
        {
            for (auto& c : plan) if (c.address == a) return std::abs ((double) c.value - v) < 1.0e-9 && std::abs ((double) c.previous - prev) < 1.0e-6;
            return false;
        };
        auto touches = [&plan] (const juce::String& a) { for (auto& c : plan) if (c.address == a) return true; return false; };
        check (why.isEmpty() && has ("/output/4/loopback", 1, 0) && has ("/output/4/volume", 0, -10) && has ("/output/4/mute", 0, 1)
                 && has ("/output/4/eq/enable", 0, 1) && has ("/output/5/phase", 0, 1) && has ("/mix/pb/4/4/fader", 0, -300)
                 && has ("/mix/pb/0/4/fader", -300, -6) && has ("/mix/in/0/4/faderlin", 0, 0.5) && has ("/fadergroup/1", 0, 1)
                 && ! touches ("/output/4/balpan") && ! touches ("/globalsolo") && ! touches ("/output/0/volume"),
               "Bit-exact plan for output 6 (the MADI 5/6 pair): Loopback on, unity, unmuted, EQ and phase off, only its playback in, group released; nothing else touched");

        rme::Model copy = client.model();
        for (auto& c : plan) copy.set (c.address, c.value);
        for (auto it = plan.rbegin(); it != plan.rend(); ++it) copy.set (it->address, it->previous);
        bool same = true;
        for (auto& c : plan) same = same && copy.get (c.address).toString() == client.model().get (c.address).toString();
        check (same, "The plan's way back restores every value it changes");

        fake.clear();
        for (auto& c : plan) client.send (c.address, c.value);
        check (waitFor (client, [&] { return fake.received ("/output/4/loopback", 1.0f) && fake.received ("/mix/in/0/4/faderlin", 0.0f); }),
               "The test's settings reach TotalMix");
        for (auto it = plan.rbegin(); it != plan.rend(); ++it) client.send (it->address, it->previous);
        check (waitFor (client, [&] { return fake.received ("/output/4/loopback", 0.0f) && fake.received ("/output/4/volume", -10.0f)
                                             && fake.received ("/mix/in/0/4/faderlin", 0.5f); })
                 && client.model().number ("/output/4/volume", 0) == -10.0,
               "And go back");

        rme::Model empty;
        const bool noState = rme::bitexact::plan (empty, 0, why).empty() && why.contains ("hasn't reported");
        check (noState, "No plan without TotalMix's state: " + why);
        const bool noSend = rme::bitexact::plan (client.model(), 2, why).empty() && why.contains ("send from playback 3");
        check (noSend, "No plan when a send it must put back was never reported: " + why);

        client.stop();
        check (client.getState() == rme::Client::State::off && ! client.send ("/controlroom/dim", 1.0), "Stopped: nothing goes out");
    }

    static void bitExactTests()
    {
        using namespace rme::bitexact;
        using Result = rme::bitexact::Result;
        const auto seq = makeSequence (24000);
        int lo = 0, hi = 0;
        for (int v : seq) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        check (lo >= -(1 << 22) && hi < (1 << 22) && lo < -(1 << 21) && hi > (1 << 21), "Test signal: 24-bit words within half of full scale");

        std::vector<float> rx (500 + seq.size() + 4000, 0.0f);
        for (size_t i = 0; i < seq.size(); ++i) rx[500 + i] = toFloat (seq[i]);
        auto r = analyse (seq, rx, 4500);
        check (r.kind == Result::Kind::exact && r.lag == 500 && r.compared == 24000, "Identical after 500 samples: bit-exact, round trip 500");

        auto one = rx;
        one[500 + 1000] = toFloat (seq[1000] + 1);
        r = analyse (seq, one, 4500);
        check (r.kind == Result::Kind::changed && r.differing == 1 && r.maxErrorLsb == 1 && r.lag == 500, "One sample 1 LSB off: found, not bit-exact");

        auto half = rx;
        for (auto& x : half) x *= 0.5f;
        r = analyse (seq, half, 4500);
        check (r.kind == Result::Kind::levelDiffers && std::abs (r.gainDb - -6.0206) < 0.001 && r.lag == 500, "Half the level: -6.02 dB, found by correlation");

        auto smooth = rx;
        for (size_t i = 1; i < smooth.size(); ++i) smooth[i] = 0.5f * (rx[i] + rx[i - 1]);
        r = analyse (seq, smooth, 4500);
        check (r.kind == Result::Kind::changed, "Filtered (as an EQ or resampling would): changed");

        std::vector<float> silence (rx.size(), 0.0f);
        check (analyse (seq, silence, 4500).kind == Result::Kind::silent, "Nothing back: silent");
        check (describe (analyse (seq, rx, 4500), 48000.0, 480).contains ("+20"), "The report compares the round trip with the driver's");

        // the device callback, through a 300-sample delay line in 256-sample blocks
        Run run (1, 0, seq, 4000);
        std::vector<float> line (300, 0.0f);
        size_t w = 0;
        std::vector<float> in (256), o0 (256), o1 (256);
        int guard = 0;
        while (! run.isDone() && ++guard < 1000)
        {
            for (size_t i = 0; i < 256; ++i) in[i] = line[(w + i) % 300];
            const float* ins[] = { in.data() };
            float* outs[] = { o0.data(), o1.data() };
            run.audioDeviceIOCallbackWithContext (ins, 1, outs, 2, 256, {});
            for (size_t i = 0; i < 256; ++i) line[(w + i) % 300] = o1[i];
            w = (w + 256) % 300;
        }
        r = run.result();
        bool clearOthers = true;
        for (auto x : o0) clearOthers = clearOthers && x == 0.0f;
        check (r.kind == Result::Kind::exact && r.lag == 300 && clearOthers, "Through the device callback (256-sample blocks, 300-sample loop): bit-exact, lag 300");

        juce::BigInteger active;
        active.setBit (0); active.setBit (1); active.setBit (4); active.setBit (5);
        check (activeIndex (active, 4) == 2 && activeIndex (active, 5) == 3 && activeIndex (active, 2) == -1,
               "Hardware channel to the device's active-channel index (channel 5 is the third active)");
    }
}

// Engine precision: 64-bit float summing on the buses, and the best sinc resampler for audio clips.
namespace precisiontest
{
    static juce::File renderEdit (te::Engine& engine, te::Edit& edit, const juce::File& out, double rate, double seconds)
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        p.ditheringEnabled = false;
        return te::Renderer::renderToFile ("precision", p);
    }

    /** 0.5 + 1e-8 - 0.5 on three tracks: summed in 32-bit float the 1e-8 is lost (below half an
        LSB of 0.5); summed in 64-bit it comes out exactly. */
    static void summingTests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const int n = 4800;
        const float values[] = { 0.5f, 1.0e-8f, -0.5f };
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("sum64.tracktionedit"));
        edit->ensureNumberOfAudioTracks (3);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        for (int t = 0; t < 3; ++t)
        {
            juce::AudioBuffer<float> b (2, n);
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), values[t], n);
            auto f = dir.getChildFile ("dc" + juce::String (t) + ".wav");
            writeWav (f, b, rate, 32);
            te::getAudioTracks (*edit)[t]->insertWaveClip ("dc", f, { { 0_tp, te::TimePosition::fromSeconds (n / rate) }, {} }, false);
        }

        auto middle = [&] (bool wide)
        {
            engine.getPropertyStorage().setProperty (te::SettingID::use64Bit, wide);
            double r = 0;
            auto out = readAll (renderEdit (engine, *edit, dir.getChildFile (wide ? "sum64.wav" : "sum32.wav"), rate, n / rate), r);
            return out.getNumSamples() > n / 2 ? out.getSample (0, n / 2) : -1.0f;
        };
        const float s32 = middle (false), s64 = middle (true);
        tonkori::EngineProfile::applyToEngine (engine);
        check (s64 == 1.0e-8f && tonkori::EngineProfile::sums64Bit (engine),
               "64-bit float summing: 0.5 + 0.00000001 - 0.5 over three tracks comes out exactly 1e-8 (32-bit summing gives "
               + juce::String (s32, 12) + ")");
    }

    /** Residual after removing the best-fitting sine at f, relative to the signal (dB). */
    static double residualDb (const juce::AudioBuffer<float>& b, double rate, double f, int from, int to)
    {
        double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0, xx = 0;
        const double w = 2.0 * juce::MathConstants<double>::pi * f / rate;
        for (int i = from; i < to; ++i)
        {
            const double s = std::sin (w * i), c = std::cos (w * i), x = b.getSample (0, i);
            ss += s * s; cc += c * c; sc += s * c; xs += x * s; xc += x * c; xx += x * x;
        }
        const double det = ss * cc - sc * sc;
        const double a = (xs * cc - xc * sc) / det, k = (xc * ss - xs * sc) / det;
        double res = 0;
        for (int i = from; i < to; ++i)
        {
            const double e = b.getSample (0, i) - a * std::sin (w * i) - k * std::cos (w * i);
            res += e * e;
        }
        return 10.0 * std::log10 (juce::jmax (1.0e-30, res / juce::jmax (1.0e-30, xx)));
    }

    /** A 15 kHz tone recorded at 44.1 kHz, played in a 96 kHz session: as Tracktion plays it
        (live 4-point Lagrange), converted on import (the 140 dB SRC), and on the real-time player
        (tempo-synced, warped or pitched clips) with the best sinc. */
    static void resamplingTests (te::Engine& engine, const juce::File& dir)
    {
        const double fileRate = 44100.0, playRate = 96000.0, f = 15000.0, seconds = 1.0;
        const int n = (int) (fileRate * seconds);
        juce::AudioBuffer<float> b (2, n);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) b.setSample (c, i, (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * f * i / fileRate)));
        auto src = dir.getChildFile ("tone441.wav");
        writeWav (src, b, fileRate, 32);
        auto converted = dir.getChildFile ("tone441to96.wav");
        const bool convertedOk = tonkori::src::resampleFile (src, converted, (int) playRate, engine.getAudioFileFormatManager().readFormatManager);

        enum class Way { live, converted, realtimeLagrange, realtimeBest };
        auto measure = [&] (Way way, juce::String& quality)
        {
            const auto name = juce::String ("rs_") + juce::String ((int) way);
            auto edit = te::createEmptyEdit (engine, dir.getChildFile (name + ".tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            tonkori::EngineProfile::applyToEdit (*edit);
            std::unique_ptr<tonkori::BestResampling> guard;
            if (way == Way::realtimeBest || way == Way::converted) guard = std::make_unique<tonkori::BestResampling> (*edit);   // as the app does
            te::EditFileOperations (*edit).save (true, true, false);
            auto clip = te::getAudioTracks (*edit)[0]->insertWaveClip ("tone", way == Way::converted ? converted : src,
                                                                         { { 0_tp, te::TimePosition::fromSeconds (seconds) }, {} }, false);
            if (clip == nullptr) return 0.0;
            if (way == Way::realtimeLagrange || way == Way::realtimeBest) clip->setUsesProxy (false);
            quality = juce::VariantConverter<te::ResamplingQuality>::toVar (clip->getResamplingQuality()).toString();
            double r = 0;
            auto out = readAll (renderEdit (engine, *edit, dir.getChildFile (name + ".wav"), playRate, seconds), r);
            const int m = out.getNumSamples();
            return m > 20000 ? residualDb (out, playRate, f, 4000, m - 4000) : 0.0;
        };
        juce::String q0, q1, q2, q3;
        const double live = measure (Way::live, q0), conv = measure (Way::converted, q1);
        const double rtPlain = measure (Way::realtimeLagrange, q2), rtBest = measure (Way::realtimeBest, q3);
        check (convertedOk && conv < -100.0 && live > -40.0,
               "15 kHz at 44.1 kHz in a 96 kHz session: converted on import, everything but the tone " + juce::String (conv, 1)
               + " dB; played live with Lagrange " + juce::String (live, 1) + " dB");
        check (q3 == "sincBest" && q2 == "lagrange" && rtBest < -80.0 && rtBest < rtPlain - 20.0,
               "Tempo-synced, warped or pitched clips (the real-time player): best sinc " + juce::String (rtBest, 1)
               + " dB, Tracktion's default Lagrange " + juce::String (rtPlain, 1) + " dB");

        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("rs_keep.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*edit).save (true, true, false);
        auto clip = te::getAudioTracks (*edit)[0]->insertWaveClip ("tone", src, { { 0_tp, te::TimePosition::fromSeconds (seconds) }, {} }, false);
        if (clip != nullptr) clip->setResamplingQuality (te::ResamplingQuality::sincFast);
        tonkori::BestResampling guard (*edit);
        check (clip != nullptr && clip->getResamplingQuality() == te::ResamplingQuality::sincFast, "A clip given another quality on purpose keeps it (session opened later)");
    }
}
