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
            for (size_t k = i; k < std::min (all.size(), i + 16); ++k)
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

// Acoustic measurement, room correction, listening-level noise and the clock watch.
#include "../src/engine/Acoustics.h"
#include "../src/hw/RoomCorrection.h"
#include "../src/engine/ClockWatch.h"

namespace roomtest
{
    using namespace tonkori;
    using acoustics::cd;

    static std::vector<double> convolve (const std::vector<double>& a, const std::vector<double>& b)
    {
        const int N = acoustics::nextPow2 ((int) (a.size() + b.size()));
        acoustics::Fft fft (N);
        std::vector<double> x ((size_t) N, 0.0), y ((size_t) N, 0.0);
        std::copy (a.begin(), a.end(), x.begin());
        std::copy (b.begin(), b.end(), y.begin());
        std::vector<cd> X ((size_t) N / 2 + 1), Y ((size_t) N / 2 + 1);
        fft.forward (x.data(), X.data());
        fft.forward (y.data(), Y.data());
        for (size_t k = 0; k < X.size(); ++k) X[k] *= Y[k];
        fft.inverse (X.data(), x.data());
        x.resize (a.size() + b.size() - 1);
        return x;
    }

    static void fftTests()
    {
        juce::Random rng (77);
        const int n = 1024;
        std::vector<double> x ((size_t) n);
        for (auto& v : x) v = rng.nextDouble() * 2 - 1;
        acoustics::Fft fft (n);
        std::vector<cd> X ((size_t) n / 2 + 1);
        fft.forward (x.data(), X.data());
        double worst = 0;
        for (int k = 0; k <= n / 2; k += 37)
        {
            cd d;
            for (int i = 0; i < n; ++i) d += x[(size_t) i] * std::polar (1.0, -2.0 * acoustics::pi * k * i / n);
            worst = juce::jmax (worst, std::abs (d - X[(size_t) k]));
        }
        std::vector<double> back ((size_t) n);
        fft.inverse (X.data(), back.data());
        double rt = 0;
        for (int i = 0; i < n; ++i) rt = juce::jmax (rt, std::abs (back[(size_t) i] - x[(size_t) i]));
        check (worst < 1e-9 && rt < 1e-12, "Double FFT: matches the direct DFT (" + juce::String (worst, 15) + ") and inverts exactly (" + juce::String (rt, 15) + ")");
    }

    /** A synthetic room: direct sound 300 samples late, a weak reflection, and four modes. */
    static std::vector<double> roomIr (double rate, const std::vector<acoustics::Peak>& modes)
    {
        std::vector<double> ir ((size_t) (rate * 1.5), 0.0);
        ir[300] = 0.5;
        ir[300 + 480] = 0.05;
        acoustics::filter (ir, modes, rate);
        return ir;
    }

    static void roomTests()
    {
        const double rate = 48000.0;
        const auto sweep = acoustics::makeSweep (rate, 3.0, 0.25, 10.0);     // as the Room page measures

        // deconvolution of a plain delay: the impulse where it is, flat across the swept band,
        // nothing far from it (harmonics and noise would show there)
        {
            std::vector<double> d (2000, 0.0);
            d[500] = 1.0;
            auto rec = convolve (sweep.signal, d);
            std::vector<float> recF (rec.begin(), rec.end());
            auto ir = acoustics::deconvolve (sweep, recF, (int) recF.size());
            const auto resp = acoustics::Spectrum::of (ir, rate, 500, 400, (int) rate, 24.0);    // a 1 s window: 40 Hz well resolved
            double flat = 0, flatAt = 0;
            for (size_t i = 0; i < resp.freq.size(); ++i)
                if (resp.freq[i] >= 40 && resp.freq[i] <= 15000 && std::abs (resp.db[i] - resp.at (1000.0)) > flat) { flat = std::abs (resp.db[i] - resp.at (1000.0)); flatAt = resp.freq[i]; }
            double far = 0;
            for (size_t i = 0; i < ir.size(); ++i) if (i > 500 + 60000) far = juce::jmax (far, std::abs (ir[i]));
            check (std::abs (acoustics::peakPosition (ir) - 500.0) < 0.1 && flat < 0.1 && 20 * std::log10 (far / std::abs (ir[500])) < -80.0,
                   "Sweep deconvolution: a 500-sample delay at 500, flat within " + juce::String (flat, 3) + " dB from 40 Hz to 15 kHz (worst at " + juce::String (flatAt, 0) + " Hz), "
                   + juce::String (20 * std::log10 (far / std::abs (ir[500])), 1) + " dB after 1.25 s");
        }

        const std::vector<acoustics::Peak> modes { { 45, 9, 5 }, { 72, -7, 6 }, { 110, 6, 4 }, { 180, 5, 3 } };
        auto ir = roomIr (rate, modes);
        auto rec = convolve (sweep.signal, ir);
        rec.resize (sweep.signal.size() + (size_t) (rate * 1.5));
        std::vector<float> recF (rec.begin(), rec.end());
        auto sp = room::analyse (sweep, recF);
        check (std::abs (sp.arrivalMs - 300.0 / rate * 1000.0) < 0.05, "Arrival time: " + juce::String (sp.arrivalMs, 3) + " ms (300 samples = 6.250 ms)");

        // through the sweep, the response is the room's own (smoothed the same way)
        const auto truth = acoustics::Spectrum::of (ir, rate, 300, (int) (rate * 0.002), (int) (rate * 0.3), 6.0);
        double dev = 0, devAt = 0;
        for (size_t i = 0; i < truth.freq.size(); ++i)
            if (truth.freq[i] >= 25 && truth.freq[i] <= 15000)
            {
                const double dd = std::abs ((sp.response.db[i] - sp.response.at (1000.0)) - (truth.db[i] - truth.at (1000.0)));
                if (dd > dev) { dev = dd; devAt = truth.freq[i]; }
            }
        const double at45 = sp.response.at (45.0) - sp.response.at (1000.0);
        check (dev < 0.5 && at45 > 5.0,
               "Measured response = the room's own within " + juce::String (dev, 2) + " dB (25 Hz - 15 kHz, worst at " + juce::String (devAt, 0) + " Hz); the 45 Hz mode shows +" + juce::String (at45, 1) + " dB at 1/6 octave");

        room::Target t;
        t.houseCurve = false;
        t.highFreq = 500;
        t.maxBoostDb = 3;
        const auto f = room::fit (sp.response, t, rate);
        double worstPeak = 0, worstDip = 0;
        for (size_t i = 0; i < sp.response.freq.size(); ++i)
        {
            const double fr = sp.response.freq[i];
            if (fr < t.lowFreq || fr > t.highFreq) continue;
            const double r = room::predictedDb (sp.response, f, fr, rate) - f.offsetDb;
            worstPeak = juce::jmax (worstPeak, r);
            worstDip = juce::jmin (worstDip, r);
        }
        bool inRange = (int) f.peaks.size() <= 6;
        for (auto& k : f.peaks) inRange = inRange && k.gainDb <= 3.0 + 1e-9 && k.gainDb >= -12.0 && k.q >= 0.4 && k.q <= 9.9;
        check (worstPeak < 1.5 && f.rmsAfter < 0.5 * f.rmsBefore && inRange,
               "Room fit (4 modes, up to 500 Hz): " + juce::String ((int) f.peaks.size()) + " bands, peaks left " + juce::String (worstPeak, 1)
               + " dB, RMS " + juce::String (f.rmsBefore, 1) + " -> " + juce::String (f.rmsAfter, 1) + " dB, the -7 dB null filled by at most 3 dB (left "
               + juce::String (worstDip, 1) + " dB)");

        // the correction, applied to the room and measured again
        auto corrected = ir;
        acoustics::filter (corrected, f.peaks, rate);
        auto rec2 = convolve (sweep.signal, corrected);
        rec2.resize (recF.size());
        std::vector<float> rec2F (rec2.begin(), rec2.end());
        auto after = room::analyse (sweep, rec2F);
        double maxAfter = 0;
        for (size_t i = 0; i < after.response.freq.size(); ++i)
            if (after.response.freq[i] >= 20 && after.response.freq[i] <= 500)
                maxAfter = juce::jmax (maxAfter, after.response.db[i] - f.offsetDb);
        check (maxAfter < 1.8, "Measured again through the correction: the highest peak below 500 Hz is " + juce::String (maxAfter, 1) + " dB");

        // alignment
        room::Speaker l, r;
        l.arrivalMs = 6.25; r.arrivalMs = 6.75; l.levelDb = -20; r.levelDb = -21;
        const auto a = room::align (l, r);
        check (std::abs (a.delayMs[0] - 0.5) < 1e-9 && a.delayMs[1] == 0 && std::abs (a.trimDb[0] - -1.0) < 1e-9 && a.trimDb[1] == 0,
               "Alignment: the nearer speaker waits 0.50 ms, the louder one comes down 1.0 dB");

        // writing into TotalMix's Room EQ, and what goes back
        rme::Model m;
        for (int ch : { 0, 1 })
        {
            m.set (room::roomEq (ch, "enable"), 0.0);
            for (int b = 1; b <= 9; ++b)
            {
                m.set (room::band (ch, b, "freq"), 100.0 * b);
                m.set (room::band (ch, b, "gain"), b == 1 ? 2.0 : 0.0);
                m.set (room::band (ch, b, "q"), 1.0);
            }
            m.set (rme::Model::channel ("output", ch) + "delay", 0.0);
            m.set (rme::Model::channel ("output", ch) + "gain", 0.0);
        }
        juce::String why;
        const auto plan = room::plan (m, 0, f, a.delayMs[0], a.trimDb[0], why);
        auto value = [&plan] (const juce::String& addr, double& v) { for (auto& c : plan) if (c.address == addr) { v = (double) c.value; return true; } return false; };
        double v = 0;
        bool bands = true;
        for (size_t i = 0; i < f.peaks.size(); ++i)
            bands = bands && value (room::band (0, (int) i + 2, "gain"), v) && std::abs (v - std::round (f.peaks[i].gainDb * 10) / 10) < 1e-9;
        const bool untouched = ! value (room::band (0, 1, "gain"), v) && ! value (room::band (0, 8, "freq"), v) && ! value (room::band (0, 9, "freq"), v);
        const bool rest = value (room::roomEq (0, "enable"), v) && v == 1.0 && value ("/output/0/delay", v) && std::abs (v - 0.5) < 1e-9
                          && value ("/output/0/gain", v) && std::abs (v - -1.0) < 1e-9;
        check (why.isEmpty() && bands && untouched && rest,
               "Room EQ plan: the fitted peaks on bands 2-" + juce::String ((int) f.peaks.size() + 1) + ", bands 1, 8, 9 untouched, delay 0.5 ms, trim -1 dB, Room EQ on");
        rme::Model copy = m;
        for (auto& c : plan) copy.set (c.address, c.value);
        for (auto it = plan.rbegin(); it != plan.rend(); ++it) copy.set (it->address, it->previous);
        bool back = true;
        for (auto& c : plan) back = back && copy.get (c.address).toString() == m.get (c.address).toString();
        check (back, "And every value it writes can go back");
        rme::Model none;
        check (room::plan (none, 0, f, 0, 0, why).empty() && why.contains ("no Room EQ"), "An interface without Room EQ: nothing written, and why");
    }

    static void noiseTests()
    {
        const double rate = 48000.0;
        auto x = acoustics::pinkNoise (1 << 17, rate, 500.0, 2000.0, -20.0);
        double ss = 0;
        for (auto v : x) ss += (double) v * v;
        const double rmsDb = 10.0 * std::log10 (ss / (double) x.size());
        std::vector<double> d (x.begin(), x.end());
        acoustics::Fft fft ((int) d.size());
        std::vector<cd> X (d.size() / 2 + 1);
        fft.forward (d.data(), X.data());
        auto band = [&] (double lo, double hi)
        {
            double p = 0;
            for (size_t k = 0; k < X.size(); ++k) { const double fr = k * rate / (double) d.size(); if (fr >= lo && fr < hi) p += std::norm (X[k]); }
            return 10.0 * std::log10 (juce::jmax (1e-30, p));
        };
        const double o1 = band (500, 1000), o2 = band (1000, 2000), outside = band (20, 450) - o1;
        check (std::abs (rmsDb - -20.0) < 0.01 && std::abs (o1 - o2) < 0.5 && outside < -100.0,
               "Calibration noise: " + juce::String (rmsDb, 3) + " dBFS RMS, equal power per octave (" + juce::String (o1 - o2, 2)
               + " dB), nothing outside 500 Hz - 2 kHz");
    }

    static void clockTests()
    {
        auto run = [] (double actualRate, double seconds, int dropoutAt = -1)
        {
            audio::ClockWatch w;
            w.start (48000.0, 256);
            double t = 0;
            for (int i = 0; t < seconds; ++i)
            {
                if (i == dropoutAt) t += 0.05;              // a buffer's time passes with no audio: lost lock
                w.feed ((juce::uint64) (t * 1.0e9), 256);
                t += 256.0 / actualRate;
            }
            return w.analyse();
        };
        using K = audio::ClockWatch::Status::Kind;
        const auto ok = run (48000.0 * (1 + 20e-6), 30), slow = run (48000.0 * (1 + 300e-6), 30), wrong = run (44100.0, 30);
        const auto lost = run (48000.0, 30, 3000), early = run (48000.0, 5);
        check (ok.kind == K::ok && std::abs (ok.ppm - 20.0) < 0.5, "Clock watch: a crystal 20 ppm apart is steady (" + juce::String (ok.ppm, 2) + " ppm)");
        check (slow.kind == K::offSpeed && std::abs (slow.ppm - 300.0) < 0.5, "300 ppm: off speed (" + juce::String (slow.ppm, 1) + " ppm)");
        check (wrong.kind == K::wrongRate && std::abs (wrong.measured - 44100.0) < 1.0, "Set to 48 kHz, clocked at 44.1 kHz: wrong rate (" + juce::String (wrong.measured, 1) + " Hz)");
        check (lost.kind == K::unstable && lost.jumps == 1, "A 50 ms interruption: unstable, 1 interruption");
        check (early.kind == K::measuring, "Under 10 s: still measuring");
    }
}

// The 64-bit plug-in path and the space processors (Reverb, Space, Parhelion, formerly Halo).
#include "../src/fx/SpaceDsp.h"

namespace spacetest
{
    using namespace tonkori;

    static void setParam (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** Runs a processor over a stereo signal in blocks (in double, as the host does for these). */
    static std::vector<std::vector<double>> run (fx::Processor& p, const std::vector<std::vector<double>>& in, int block = 512)
    {
        auto out = in;
        juce::MidiBuffer midi;
        const int n = (int) in[0].size();
        for (int i = 0; i < n; i += block)
        {
            const int m = juce::jmin (block, n - i);
            double* ptr[2] { out[0].data() + i, out[1].data() + i };
            juce::AudioBuffer<double> b (ptr, 2, m);
            p.processBlock (b, midi);
        }
        return out;
    }

    static std::unique_ptr<fx::Processor> make (const char* id, double rate)
    {
        auto p = fx::create (id);
        p->setPlayConfigDetails (2, 2, rate, 512);
        p->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        p->prepareToPlay (rate, 512);
        return p;
    }

    /** T30-based RT60 of a signal (Schroeder backward integration, -5 to -35 dB). */
    static double rt60 (const std::vector<double>& x, double rate)
    {
        std::vector<double> e (x.size() + 1, 0.0);
        for (size_t i = x.size(); i-- > 0;) e[i] = e[i + 1] + x[i] * x[i];
        if (e[0] <= 0) return 0;
        size_t i5 = 0, i35 = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double db = 10 * std::log10 (e[i] / e[0] + 1e-300);
            if (i5 == 0 && db <= -5) i5 = i;
            if (db <= -35) { i35 = i; break; }
        }
        return i35 > i5 ? 2.0 * (double) (i35 - i5) / rate : 0.0;
    }

    static std::vector<double> band (const std::vector<double>& x, double lo, double hi, double rate)
    {
        fx::space::Biquad a, b, c, d;
        a.set (fx::space::Biquad::Kind::highPass, lo, 0.7071, 0, rate); b.set (fx::space::Biquad::Kind::highPass, lo, 0.7071, 0, rate);
        c.set (fx::space::Biquad::Kind::lowPass, hi, 0.7071, 0, rate);  d.set (fx::space::Biquad::Kind::lowPass, hi, 0.7071, 0, rate);
        std::vector<double> y (x.size());
        for (size_t i = 0; i < x.size(); ++i) y[i] = d.process (c.process (b.process (a.process (x[i]))));
        return y;
    }

    static void convolverTests()
    {
        juce::Random rng (5);
        std::vector<double> ir (30000), x (60000);
        for (size_t i = 0; i < ir.size(); ++i) ir[i] = (rng.nextDouble() * 2 - 1) * std::exp (-(double) i / 6000.0);
        for (auto& v : x) v = rng.nextDouble() * 2 - 1;
        fx::space::Convolver c;
        c.prepare (ir);
        std::vector<double> y (x.size());
        size_t pos = 0;
        while (pos < x.size())
        {
            const int n = juce::jmin ((int) (x.size() - pos), 1 + rng.nextInt (700));     // ragged blocks, as a host may give
            c.process (x.data() + pos, y.data() + pos, n);
            pos += (size_t) n;
        }
        double worst = 0, scale = 0;
        for (size_t t = 0; t < x.size(); t += 97)
        {
            double ref = 0;
            for (size_t k = 0; k < ir.size() && k <= t; ++k) ref += ir[k] * x[t - k];
            worst = juce::jmax (worst, std::abs (ref - y[t]));
            scale = juce::jmax (scale, std::abs (ref));
        }
        check (worst / scale < 1e-12, "Convolution (30 000 taps, ragged blocks): equal to direct convolution, error "
                                      + juce::String (20 * std::log10 (worst / scale + 1e-300), 1) + " dB, zero latency");
    }

    static void reverbTests()
    {
        const double rate = 48000.0;
        auto rv = make ("fx.reverb", rate);
        setParam (*rv, "mix", 100); setParam (*rv, "decay", 2.0f); setParam (*rv, "lowMult", 1.5f); setParam (*rv, "highMult", 0.5f);
        setParam (*rv, "early", -60); setParam (*rv, "predelay", 0); setParam (*rv, "lowCut", 10); setParam (*rv, "highCut", 22000);
        rv->reset();
        std::vector<std::vector<double>> in (2, std::vector<double> ((size_t) (rate * 6), 0.0));
        in[0][0] = in[1][0] = 1.0;
        auto out = run (*rv, in);
        const double mid = rt60 (band (out[0], 700, 1400, rate), rate);
        const double low = rt60 (band (out[0], 90, 180, rate), rate);
        const double high = rt60 (band (out[0], 7000, 12000, rate), rate);
        check (std::abs (mid - 2.0) < 0.2 && std::abs (low / mid - 1.5) < 0.25 && std::abs (high / mid - 0.5) < 0.12,
               "Reverb: RT60 " + juce::String (mid, 2) + " s at 1 kHz (set 2.0), lows x" + juce::String (low / mid, 2) + " (set 1.5), highs x"
               + juce::String (high / mid, 2) + " (set 0.5)");
        double c = 0, el = 0, er = 0;
        for (size_t i = (size_t) (rate * 0.2); i < (size_t) (rate * 1.0); ++i) { c += out[0][i] * out[1][i]; el += out[0][i] * out[0][i]; er += out[1][i] * out[1][i]; }
        check (std::abs (c / std::sqrt (el * er)) < 0.3, "Reverb: left and right tails decorrelated (" + juce::String (c / std::sqrt (el * er), 2) + ")");

        // the most extreme settings, on noise: stays finite and bounded
        auto wild = make ("fx.reverb", rate);
        setParam (*wild, "mix", 100); setParam (*wild, "decay", 30); setParam (*wild, "lowMult", 3); setParam (*wild, "highMult", 1.5f);
        setParam (*wild, "size", 20); setParam (*wild, "diffusion", 100); setParam (*wild, "modulation", 100);
        wild->reset();
        juce::Random rng (3);
        std::vector<std::vector<double>> noise (2, std::vector<double> ((size_t) (rate * 8)));
        for (auto& ch : noise) for (size_t i = 0; i < ch.size(); ++i) ch[i] = i < (size_t) (rate * 2) ? (rng.nextDouble() * 2 - 1) * 0.5 : 0.0;
        auto w = run (*wild, noise);
        double peak = 0; bool finite = true;
        for (auto& ch : w) for (auto v : ch) { finite = finite && std::isfinite (v); peak = juce::jmax (peak, std::abs (v)); }
        check (finite && peak < 20.0, "Reverb at its extremes (30 s, lows x3, highs x1.5, smallest size): stable, peak " + juce::String (peak, 2));

        // freeze: the tail holds
        auto fr = make ("fx.reverb", rate);
        setParam (*fr, "mix", 100); setParam (*fr, "decay", 3);
        fr->reset();
        std::vector<std::vector<double>> burst (2, std::vector<double> ((size_t) (rate * 5), 0.0));
        for (auto& ch : burst) for (size_t i = 0; i < (size_t) (rate * 0.5); ++i) ch[i] = (rng.nextDouble() * 2 - 1) * 0.3;
        auto part1 = run (*fr, { std::vector<double> (burst[0].begin(), burst[0].begin() + (long) (rate * 1.0)), std::vector<double> (burst[1].begin(), burst[1].begin() + (long) (rate * 1.0)) });
        setParam (*fr, "freeze", 1);
        std::vector<std::vector<double>> silence (2, std::vector<double> ((size_t) (rate * 4), 0.0));
        auto held = run (*fr, silence);
        auto rms = [] (const std::vector<double>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-300); };
        const double drop = rms (held[0], (size_t) (rate * 0.5), (size_t) (rate * 1.0)) - rms (held[0], (size_t) (rate * 3.5), (size_t) (rate * 4.0));
        check (std::abs (drop) < 1.0, "Reverb freeze: the tail holds (" + juce::String (drop, 2) + " dB over 3 s)");
        check (rv->getTailLengthSeconds() > 2.0 && rv->supportsDoublePrecisionProcessing(), "Reverb: reports its tail, and runs in 64-bit");
    }

    static void hostTests (te::Engine& engine, const juce::File& dir)
    {
        // hosted in a session: every Tonkori processor runs in 64-bit (main line, 16 Dec: the Parametric EQ was 32-bit
        // until then, and this check said so)
        auto src = writeNoise (dir, "sp_src", 48000.0, 1.0, 4, 0.2f);
        auto e = newEdit (engine, dir, "sphost", 1);
        auto t = te::getAudioTracks (*e)[0];
        t->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto addTonkori = [&] (const char* id)
        {
            auto proc = fx::create (id);
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto plug = e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            t->pluginList.insertPlugin (plug, 0, nullptr);
            return dynamic_cast<te::ExternalPlugin*> (plug.get());
        };
        auto* rev = addTonkori ("fx.reverb");
        auto* eq = addTonkori ("eq.parametric");
        renderTracks (engine, *e, { t }, dir.getChildFile ("sphost.wav"), 48000.0, 1.0);
        check (rev != nullptr && rev->isProcessingInDoublePrecision() && eq != nullptr && eq->isProcessingInDoublePrecision(),
               "Hosted: Tonkori's processors run in 64-bit (Reverb, Parametric EQ)");

        // an instance running in 32-bit (as a plug-in without 64-bit support does) is given 32-bit blocks, and is heard:
        // the host's 64-bit option off for one session makes one
        {
            auto& wide = te::ExternalPlugin::useDoublePrecisionWhenSupported();
            const bool was = wide;
            wide = false;
            auto e2 = newEdit (engine, dir, "sphost32", 1);
            auto t2 = te::getAudioTracks (*e2)[0];
            t2->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (1.0) }, {} }, false);
            auto proc = fx::create ("fx.reverb");
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto plug = e2->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            t2->pluginList.insertPlugin (plug, 0, nullptr);
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
            auto out = renderTracks (engine, *e2, { t2 }, dir.getChildFile ("sphost32.wav"), 48000.0, 1.0);
            wide = was;
            auto* inner = ext != nullptr ? dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
            const float level = out.getNumSamples() > 0 ? out.getMagnitude (0, out.getNumSamples()) : 0.0f;
            check (ext != nullptr && ! ext->isProcessingInDoublePrecision() && inner != nullptr && inner->blocks32.load() > 0
                       && inner->blocks64.load() == 0 && level > 0.01f,
                   "Hosted: an instance running in 32-bit is given 32-bit blocks and is heard (peak " + juce::String (level, 3) + ")");
        }
    }

    static void spaceTests (const juce::File& dir)
    {
        const double rate = 48000.0;
        // an IR file: left an impulse at 100 samples with a decaying tail, right one at 200
        juce::AudioBuffer<float> irb (2, 9600);
        irb.clear();
        juce::Random rng (8);
        for (int i = 100; i < 9600; ++i) irb.setSample (0, i, (i == 100 ? 1.0f : 0.0f) + (float) ((rng.nextDouble() * 2 - 1) * 0.1 * std::exp (-(i - 100) / 1500.0)));
        irb.setSample (1, 200, 1.0f);
        auto irFile = dir.getChildFile ("space_ir.wav");
        writeWav (irFile, irb, rate, 32);

        auto sp = make ("fx.space", rate);
        setParam (*sp, "mix", 100); setParam (*sp, "lowCut", 10); setParam (*sp, "highCut", 22000);
        fx::spaceLoadForTest (*sp, irFile);
        std::vector<std::vector<double>> in (2, std::vector<double> (24000, 0.0));
        in[0][0] = in[1][0] = 1.0;
        std::vector<std::vector<double>> out;
        for (int attempt = 0; attempt < 400; ++attempt)
        {
            juce::Thread::sleep (10);
            out = run (*sp, std::vector<std::vector<double>> (2, std::vector<double> (512, 0.0)));     // lets it take the new engine
            if (fx::spaceWaitForTest (*sp, 1)) break;
        }
        sp->reset();
        out = run (*sp, in);
        auto peakAt = [] (const std::vector<double>& v) { size_t b = 0; for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i]) > std::abs (v[b])) b = i; return b; };
        // leading silence trimmed to 1 ms before the earliest onset (100 - 48 = 52 samples off both)
        check (peakAt (out[0]) == 48 && peakAt (out[1]) == 148,
               "Space: an IR file loaded, its silence trimmed to 1 ms, both channels in step (peaks at " + juce::String ((int) peakAt (out[0])) + " and "
               + juce::String ((int) peakAt (out[1])) + ", expected 48 and 148), zero latency");

        auto builtIn = make ("fx.space", rate);
        setParam (*builtIn, "mix", 100);
        bool ready = false;
        for (int attempt = 0; attempt < 400 && ! ready; ++attempt)
        {
            juce::Thread::sleep (10);
            run (*builtIn, std::vector<std::vector<double>> (2, std::vector<double> (512, 0.0)));
            ready = fx::spaceWaitForTest (*builtIn, 1);
        }
        builtIn->reset();
        auto o2 = run (*builtIn, in, 256);
        double e = 0;
        for (auto v : o2[0]) e += v * v;
        check (ready && e > 1e-6 && builtIn->getTailLengthSeconds() > 1.0, "Space: the built-in Concert Hall (true stereo) plays, tail " + juce::String (builtIn->getTailLengthSeconds(), 1) + " s");
    }

    static void haloTests()
    {
        const double rate = 48000.0;
        auto h = make ("fx.halo", rate);
        setParam (*h, "mix", 100); setParam (*h, "detune", 0); setParam (*h, "low", 60); setParam (*h, "high", 72);
        setParam (*h, "courses", 8); setParam (*h, "sustain", 3); setParam (*h, "brightness", 70); setParam (*h, "stiffness", 0);
        h->reset();
        std::vector<std::vector<double>> in (2, std::vector<double> ((size_t) (rate * 4), 0.0));
        in[0][0] = in[1][0] = 1.0;
        auto out = run (*h, in);
        const auto notes = fx::haloNotesForTest (*h);
        const std::vector<double> cMajor { 60, 62, 64, 65, 67, 69, 71, 72 };
        // pitch of each string: the spectrum's peak near it (zero-padded, interpolated)
        const int N = 1 << 20;
        std::vector<double> x ((size_t) N, 0.0);
        for (size_t i = 0; i < out[0].size(); ++i) x[i] = out[0][i] + out[1][i];
        acoustics::Fft fft (N);
        std::vector<acoustics::cd> X ((size_t) N / 2 + 1);
        fft.forward (x.data(), X.data());
        double worstCents = 0;
        for (double n : cMajor)
        {
            const double f = fx::space::midiHz (n), bin = f * N / rate;
            int best = (int) bin;
            for (int k = (int) (bin * 0.985); k <= (int) (bin * 1.015); ++k) if (std::abs (X[(size_t) k]) > std::abs (X[(size_t) best])) best = k;
            const double a = std::log (std::abs (X[(size_t) best - 1])), b = std::log (std::abs (X[(size_t) best])), c = std::log (std::abs (X[(size_t) best + 1]));
            const double peak = best + 0.5 * (a - c) / (a - 2 * b + c);
            worstCents = juce::jmax (worstCents, std::abs (1200.0 * std::log2 (peak * rate / N / f)));
        }
        check (notes == cMajor && worstCents < 1.0, "Parhelion: C major from C4 to C5 on 8 strings, each in tune within " + juce::String (worstCents, 2) + " cents");

        // sustain: one string (A4), its fundamental's decay
        auto a = make ("fx.halo", rate);
        setParam (*a, "mix", 100); setParam (*a, "mode", 2); setParam (*a, "detune", 0); setParam (*a, "low", 69); setParam (*a, "high", 69);
        for (int i = 0; i < 12; ++i) setParam (*a, "n" + juce::String (i), i == 9 ? 1.0f : 0.0f);
        setParam (*a, "sustain", 2.0f); setParam (*a, "brightness", 40);
        a->reset();
        auto ao = run (*a, in);
        const double rt = rt60 (band (ao[0], 400, 480, rate), rate);
        check (std::abs (rt - 2.0) < 0.2, "Parhelion: a string's fundamental decays in " + juce::String (rt, 2) + " s (sustain 2 s)");

        // listen: a C-E-G chord retunes the strings to it
        auto l = make ("fx.halo", rate);
        setParam (*l, "mode", 1); setParam (*l, "mix", 100); setParam (*l, "memory", 2);
        l->reset();
        std::vector<std::vector<double>> chord (2, std::vector<double> ((size_t) (rate * 3)));
        for (size_t i = 0; i < chord[0].size(); ++i)
        {
            double v = 0;
            for (double m : { 62.0, 66.0, 69.0 }) v += 0.1 * std::sin (2 * fx::space::pi * fx::space::midiHz (m) * (double) i / rate);   // D major: D, F#, A
            chord[0][i] = chord[1][i] = v;
        }
        run (*l, chord);
        run (*l, std::vector<std::vector<double>> (2, std::vector<double> (512, 0.0)));          // applies the retune
        const int heard = fx::haloHeardForTest (*l);
        bool inKey = true;
        for (double n : fx::haloNotesForTest (*l)) { const int pc = ((int) std::lround (n)) % 12; inKey = inKey && (pc == 2 || pc == 6 || pc == 9); }
        check ((heard & (1 << 2)) && (heard & (1 << 6)) && (heard & (1 << 9)) && inKey && ! fx::haloNotesForTest (*l).empty(),
               "Parhelion listening: hears D, F# and A in a D major chord and tunes its strings to them");

        // the extremes on noise: stable
        auto w = make ("fx.halo", rate);
        setParam (*w, "mix", 100); setParam (*w, "sustain", 30); setParam (*w, "brightness", 100); setParam (*w, "stiffness", 100);
        setParam (*w, "courses", 24); setParam (*w, "excite", 12); setParam (*w, "low", 24); setParam (*w, "high", 108); setParam (*w, "scale", 8);
        w->reset();
        juce::Random rng (11);
        std::vector<std::vector<double>> noise (2, std::vector<double> ((size_t) (rate * 4)));
        for (auto& ch : noise) for (size_t i = 0; i < ch.size(); ++i) ch[i] = i < (size_t) (rate * 2) ? (rng.nextDouble() * 2 - 1) * 0.5 : 0.0;
        auto wo = run (*w, noise);
        double peak = 0; bool finite = true;
        for (auto& ch : wo) for (auto v : ch) { finite = finite && std::isfinite (v); peak = juce::jmax (peak, std::abs (v)); }
        check (finite && peak < 20.0, "Parhelion at its extremes (24 strings, 30 s sustain, full stiffness): stable, peak " + juce::String (peak, 2));
    }

    /** The processor base's two paths: the same processor, the same signal, in 32-bit and 64-bit. */
    static void precisionPathTests()
    {
        const double rate = 48000.0;
        auto f = fx::create ("fx.reverb"), d = fx::create ("fx.reverb");
        for (auto* p : { f.get(), d.get() }) { p->setPlayConfigDetails (2, 2, rate, 512); setParam (*p, "mix", 50); setParam (*p, "in", 3); }
        f->setProcessingPrecision (juce::AudioProcessor::singlePrecision); f->prepareToPlay (rate, 512);
        d->setProcessingPrecision (juce::AudioProcessor::doublePrecision); d->prepareToPlay (rate, 512);
        juce::Random rng (2);
        juce::AudioBuffer<float> bf (2, 512);
        juce::AudioBuffer<double> bd (2, 512);
        double worst = 0, scale = 0;
        juce::MidiBuffer midi;
        for (int blk = 0; blk < 40; ++blk)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = (float) (rng.nextDouble() * 2 - 1) * 0.3f; bf.setSample (c, i, v); bd.setSample (c, i, v); }
            f->processBlock (bf, midi);
            d->processBlock (bd, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { worst = juce::jmax (worst, std::abs ((double) bf.getSample (c, i) - bd.getSample (c, i))); scale = juce::jmax (scale, std::abs (bd.getSample (c, i))); }
        }
        check (worst / scale < 1e-6, "Processor base: the 64-bit path matches the 32-bit one to float precision (" + juce::String (20 * std::log10 (worst / scale + 1e-300), 1) + " dB)");
    }
}

//==============================================================================
// [41] Appearance: the eight schemes, their measured contrast, the record colour's uniqueness,
//      old names, Auto by the hour, the Modulor ladders and the bundled faces.
#include "ui/Themes.h"
namespace themetest
{
    using namespace tonkori;

    /** sRGB to CIELAB (D65). */
    static std::array<float, 3> lab (juce::Colour c)
    {
        auto lin = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        const float r = lin (c.getFloatRed()), g = lin (c.getFloatGreen()), b = lin (c.getFloatBlue());
        const float x = (0.4124564f * r + 0.3575761f * g + 0.1804375f * b) / 0.95047f, y = 0.2126729f * r + 0.7151522f * g + 0.0721750f * b,
                    z = (0.0193339f * r + 0.1191920f * g + 0.9503041f * b) / 1.08883f;
        auto f = [] (float t) { return t > 216.0f / 24389.0f ? std::cbrt (t) : (24389.0f / 27.0f * t + 16.0f) / 116.0f; };
        return { 116.0f * f (y) - 16.0f, 500.0f * (f (x) - f (y)), 200.0f * (f (y) - f (z)) };
    }
    static float deltaE (const std::array<float, 3>& a, const std::array<float, 3>& b) { return std::hypot (a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

    static void schemeTests()
    {
        const auto& all = ui::palettes();
        check (all.size() == 8, "eight schemes (" + juce::String ((int) all.size()) + ")");
        juce::StringArray names;
        for (auto& p : all)
        {
            names.add (p.name);
            const juce::Colour bg (p.bg), plate (p.panel), floor (p.lane), rec (p.record);
            auto worst = [&] (juce::uint32 c) { const juce::Colour t (c); return juce::jmin (ui::contrastRatio (t, bg), ui::contrastRatio (t, plate), ui::contrastRatio (t, floor)); };
            const double a = worst (p.text), b = worst (p.textDim), c = worst (p.textFaint), w = worst (p.warn), ok = worst (p.play);
            check (a >= 7.0 && b >= 7.0 && c >= 4.5, juce::String (p.name) + ": ink " + juce::String (a, 1) + ", ink 2 " + juce::String (b, 1) + ", ink 3 " + juce::String (c, 1) + " (needs 7 / 7 / 4.5)");
            check (w >= 4.5 && ok >= 4.5, juce::String (p.name) + ": warning and ok colours readable as text (" + juce::String (w, 1) + ", " + juce::String (ok, 1) + ")");
            check (ui::contrastRatio (rec, bg) >= 3.0, juce::String (p.name) + ": record colour stands off the ground (" + juce::String (ui::contrastRatio (rec, bg), 1) + ":1)");
            // vermilion is reserved; tracks are told apart by hue at one lightness (CIELAB)
            float toRec = 1.0e9f, pairMin = 1.0e9f, lMin = 100, lMax = 0;
            for (size_t i = 0; i < p.tracks.size(); ++i)
            {
                const auto li = lab (juce::Colour (p.tracks[i]));
                toRec = juce::jmin (toRec, deltaE (li, lab (rec)));
                lMin = juce::jmin (lMin, li[0]); lMax = juce::jmax (lMax, li[0]);
                for (size_t j = i + 1; j < p.tracks.size(); ++j) pairMin = juce::jmin (pairMin, deltaE (li, lab (juce::Colour (p.tracks[j]))));
            }
            const bool sable = juce::String (p.clavier) == "Sable";
            check (toRec >= 25.0f, juce::String (p.name) + ": every track colour stays clear of the record vermilion (nearest dE " + juce::String (toRec, 1) + ")");
            check (pairMin >= (sable ? 7.5f : 10.0f), juce::String (p.name) + ": clavier " + p.clavier + " colours distinct (closest pair dE " + juce::String (pairMin, 1) + ")");
            check (lMax - lMin <= (sable ? 15.0f : 1.5f), juce::String (p.name) + ": clavier " + p.clavier + " lightness L* " + juce::String (lMin, 1) + " to " + juce::String (lMax, 1)
                   + (sable ? " (two steps by design)" : " (equal)"));

            // build 49: notes inside a MIDI clip read against the clip, for every track colour (they were pale on pale,
            // and a converted clip looked empty). Full velocity must read at 4.5:1 and the softest note at 3:1.
            double inkMin = 1.0e9, softMin = 1.0e9;
            for (auto t : p.tracks)
            {
                const auto base = juce::Colour (t), floor = juce::Colour (p.lane);
                const auto body = ui::colours::clipBody (base, floor);
                inkMin = juce::jmin (inkMin, ui::contrastRatio (ui::colours::midiNoteColour (base, floor, 1.0f), body));
                softMin = juce::jmin (softMin, ui::contrastRatio (ui::colours::midiNoteColour (base, floor, 0.0f), body));
            }
            check (inkMin >= 4.5 && softMin >= 3.0, juce::String (p.name) + ": MIDI notes in a clip read against it (" + juce::String (inkMin, 1) + ":1, softest note "
                   + juce::String (softMin, 1) + ":1; need 4.5 / 3)");
        }
        check (names.joinIntoString (",") == "Paper,Concrete,Glass,Dusk,Larch,Ink,Slate,Signal", "scheme order: " + names.joinIntoString (", "));
        // Concrete is exactly neutral
        if (auto* c = ui::findPalette ("Concrete"))
        {
            const juce::Colour bg (c->bg), pl (c->panel), tx (c->text);
            check (bg.getRed() == bg.getGreen() && bg.getGreen() == bg.getBlue() && pl.getRed() == pl.getBlue() && tx.getRed() == tx.getBlue(), "Concrete: grounds and ink are exactly neutral");
        }
    }

    static void choiceTests()
    {
        check (ui::migrateSchemeName ("Tonkori Night") == "Ink" && ui::findPalette ("Fog") != nullptr && juce::String (ui::findPalette ("Fog")->name) == "Glass",
               "old scheme names map to the new ones (Tonkori Night = Ink, Fog = Glass)");
        check (juce::String (ui::schemeForTime (6, 59)) == "Ink" && juce::String (ui::schemeForTime (7, 0)) == "Paper" && juce::String (ui::schemeForTime (16, 59)) == "Paper"
               && juce::String (ui::schemeForTime (17, 0)) == "Dusk" && juce::String (ui::schemeForTime (21, 29)) == "Dusk" && juce::String (ui::schemeForTime (21, 30)) == "Ink",
               "Auto by the hour: Paper 07:00, Dusk 17:00, Ink 21:30");
        const auto& r = ui::themes::resolve ("Auto: by the hour");
        const auto now = juce::Time::getCurrentTime();
        check (juce::String (r.name) == ui::schemeForTime (now.getHours(), now.getMinutes()), "Auto by the hour resolves to " + juce::String (r.name) + " now");
        check (juce::String (ui::themes::resolve ("nonsense").name) == "Ink", "an unknown choice falls back to Ink");
        ui::applyPalette (*ui::findPalette ("Paper"));
        check (ui::colours::lightTheme && ui::colours::schemeName == "Paper" && ui::colours::trackColour (0) == juce::Colour (ui::findPalette ("Paper")->tracks[0]), "applying Paper sets the light flag, name and clavier");
        check (ui::colours::forLevel (-30.0f) == ui::colours::meterLo && ui::colours::forLevel (-10.0f) == ui::colours::meterRef && ui::colours::forLevel (-1.0f) == ui::colours::record,
               "meter zones: ink to -18, ochre to -3, vermilion above");
        ui::applyPalette (*ui::findPalette ("Ink"));
    }

    static void measureAndTypeTests()
    {
        bool fib = true;
        for (int i = 4; i < 9; ++i) fib = fib && std::abs (ui::measure::red[i] - (ui::measure::red[i - 1] + ui::measure::red[i - 2])) <= 1;
        check (fib && ui::measure::blue[7] == 226 && ui::measure::red[8] == 183, "Modulor ladders: red grows by sums (27 43 70 113 183), blue reaches 226");
        check (ui::measure::nearest (50) == 53 && ui::measure::nearest (90) == 86 && ui::measure::toolbarTop + ui::measure::toolbarBottom == 86, "sizes snap to the ladders (50 to 53, 90 to 86; toolbar 53 + 33 = 86)");
        auto& t = ui::Typefaces::get();
        check (t.loaded() && t.medium != nullptr && t.semibold != nullptr && t.condensed != nullptr && t.monoMedium != nullptr, "bundled faces load (Instrument Sans x4, Geist Mono x2)");
        if (t.loaded())
        {
            check (t.regular->getName() == "Instrument Sans" && t.mono->getName() == "Geist Mono", "faces: " + t.regular->getName() + ", " + t.mono->getName());
            const juce::Font m (juce::FontOptions (t.mono).withHeight (14.0f));
            const float zero = juce::GlyphArrangement::getStringWidth (m, "0"), tc = juce::GlyphArrangement::getStringWidth (m, "00:01:47:12"), ones = juce::GlyphArrangement::getStringWidth (m, "11:11:11:11");
            check (zero > 0 && std::abs (tc - ones) < 0.01f, "Geist Mono figures are tabular (" + juce::String (tc, 2) + " = " + juce::String (ones, 2) + ")");
            ui::LookAndFeel laf;
            const auto sans = laf.getTypefaceForFont (ui::font (13.0f)), bold = laf.getTypefaceForFont (ui::font (13.0f, true)), mono = laf.getTypefaceForFont (ui::mono (12.0f));
            check (sans == t.regular && bold == t.semibold && mono == t.mono, "the look-and-feel gives the interface Instrument Sans (bold = SemiBold) and Geist Mono");
        }
    }
}
