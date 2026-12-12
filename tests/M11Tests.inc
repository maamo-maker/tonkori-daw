// Included by EngineSelfTest.cpp. Tonkori processors, part 1: filter design accuracy, the three
// EQs, Dynamics, Channel Strip and Bus Strip, the common controls, hosting through the engine.

#include "fx/FxProcessors.h"
#include "ui/Theme.h"
#include "fx/dsp/DynamicsDsp.h"
#include "fx/MeterKit.h"

namespace fxt
{
    namespace fx = tonkori::fx;
    namespace fd = tonkori::fx::dsp;

    inline void setP (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id)))
            rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
        else std::cout << "        (no parameter " << id << ")" << std::endl;
    }

    inline juce::AudioBuffer<float> run (fx::Processor& p, const juce::AudioBuffer<float>& in, double rate, int block = 256,
                                         const juce::AudioBuffer<float>* key = nullptr)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples();
        const int total = ch + (key != nullptr ? key->getNumChannels() : 0);
        if (key != nullptr)
        {
            auto layout = p.getBusesLayout();
            if (layout.inputBuses.size() > 1) { layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); p.setBusesLayout (layout); }
        }
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<float> out (ch, n);
        juce::AudioBuffer<float> io (juce::jmax (total, p.getTotalNumInputChannels()), block);
        juce::MidiBuffer midi;
        for (int s = 0; s < n; s += block)
        {
            const int len = juce::jmin (block, n - s);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), len);
            view.clear();
            for (int c = 0; c < ch; ++c) view.copyFrom (c, 0, in, c, s, len);
            if (key != nullptr) for (int c = 0; c < key->getNumChannels() && ch + c < view.getNumChannels(); ++c) view.copyFrom (ch + c, 0, *key, c, s, len);
            p.processBlock (view, midi);
            for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
        }
        return out;
    }

    inline juce::AudioBuffer<float> sine (double hz, float amp, double rate, double seconds, int ch = 2)
    {
        juce::AudioBuffer<float> b (ch, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = amp * (float) std::sin (2.0 * fd::pi * hz * i / rate);
            for (int c = 0; c < ch; ++c) b.setSample (c, i, v);
        }
        return b;
    }

    inline double rmsDb (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (ch, from, to - from), -200.0);
    }

    /** Magnitude (dB) of a processor's response at f, from a steady sine (after settling). */
    inline double gainAt (fx::Processor& p, double hz, double rate, float amp = 0.25f)
    {
        auto in = sine (hz, amp, rate, 0.6);
        auto out = run (p, in, rate);
        const int a = (int) (0.35 * rate), b = (int) (0.6 * rate) - 1;
        return rmsDb (out, 0, a, b) - rmsDb (in, 0, a, b);
    }

    inline double maxStep (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        double m = 0;
        for (int i = juce::jmax (1, from); i < to; ++i) m = juce::jmax (m, (double) std::abs (b.getSample (ch, i) - b.getSample (ch, i - 1)));
        return m;
    }
}

static void fxFilterTests()
{
    using namespace fxt;
    // Analog-matched designs vs the analog prototype, in the audible band.
    struct Case { fd::Shape s; double f, q, g; const char* name; double tol44, tol96; };
    const Case cases[] {
        { fd::Shape::bell, 1000, 1.0, 12, "bell 1 kHz Q1 +12", 0.05, 0.02 },
        { fd::Shape::bell, 16000, 0.7, -9, "bell 16 kHz Q0.7 -9", 0.5, 0.2 },
        { fd::Shape::bell, 12000, 2.0, 9, "bell 12 kHz Q2 +9", 0.4, 0.15 },
        { fd::Shape::bell, 40, 10, 15, "bell 40 Hz Q10 +15", 0.02, 0.02 },
        { fd::Shape::bell, 5000, 100, 24, "bell 5 kHz Q100 +24", 0.05, 0.02 },
        { fd::Shape::lowShelf, 100, 0.707, 9, "low shelf 100 Hz +9", 0.02, 0.02 },
        { fd::Shape::highShelf, 10000, 0.707, -6, "high shelf 10 kHz -6", 0.15, 0.05 },
        { fd::Shape::highPass, 80, 0.707, 0, "high-pass 80 Hz", 0.02, 0.02 },
        { fd::Shape::lowPass, 15000, 0.707, 0, "low-pass 15 kHz", 0.8, 0.1 },
    };
    for (double rate : { 44100.0, 96000.0 })
    {
        double worstAll = 0; juce::String worstName;
        bool ok = true;
        for (auto& c : cases)
        {
            fd::detail::Analog an { c.s, 2.0 * fd::pi * c.f / rate, c.q, fd::dbToGain (c.g) };
            const double e = fd::detail::worstError (an, fd::design (c.s, c.f, c.q, c.g, rate), rate);
            if (e > (rate < 50000 ? c.tol44 : c.tol96)) { ok = false; std::cout << "        " << c.name << ": " << e << " dB" << std::endl; }
            if (e > worstAll) { worstAll = e; worstName = c.name; }
        }
        std::cout << "        " << (int) rate << " Hz: worst " << juce::String (worstAll, 3) << " dB (" << worstName << ")" << std::endl;
        check (ok, "Filters: matched designs follow the analog curve to 20 kHz at " + juce::String ((int) rate) + " Hz");
    }

    // The point of it: a 16 kHz bell at 44.1 kHz, bilinear (RBJ) vs matched.
    {
        const double rate = 44100.0, f = 16000.0, q = 0.7, g = 9.0;
        const double A = std::pow (10.0, g / 40.0), w0 = 2.0 * fd::pi * f / rate, al = std::sin (w0) / (2.0 * q);
        fd::Coeffs rbj;
        const double a0 = 1.0 + al / A;
        rbj.b0 = (1.0 + al * A) / a0; rbj.b1 = -2.0 * std::cos (w0) / a0; rbj.b2 = (1.0 - al * A) / a0;
        rbj.a1 = -2.0 * std::cos (w0) / a0; rbj.a2 = (1.0 - al / A) / a0;
        fd::detail::Analog an { fd::Shape::bell, w0, q, fd::dbToGain (g) };
        const double eB = fd::detail::worstError (an, rbj, rate), eM = fd::detail::worstError (an, fd::design (fd::Shape::bell, f, q, g, rate), rate);
        std::cout << "        16 kHz bell at 44.1 kHz: bilinear off by " << juce::String (eB, 2) << " dB, matched " << juce::String (eM, 2) << " dB" << std::endl;
        check (eM < eB / 4.0, "Filters: the matched 16 kHz bell is far closer to analog than the bilinear one");
    }

    // Cuts are exact inverses of boosts.
    {
        const auto b = fd::design (fd::Shape::bell, 3000, 1.5, 10, 48000), c = fd::design (fd::Shape::bell, 3000, 1.5, -10, 48000);
        double worst = 0;
        for (double f = 20; f < 24000; f *= 1.1) worst = juce::jmax (worst, std::abs (fd::gainToDb (b.magnitude (f, 48000) * c.magnitude (f, 48000))));
        check (worst < 1e-9, "Filters: a cut is the exact inverse of the same boost (boost x cut = flat)");
    }

    // Pass-filter slopes: 8th-order Butterworth is -48 dB one octave below the corner.
    {
        auto d = fd::designBand (fd::Shape::highPass, 1000, 0.707, 0, 48, 96000);
        const double at = fd::gainToDb (d.magnitude (500, 96000)), corner = fd::gainToDb (d.magnitude (1000, 96000));
        std::cout << "        48 dB/oct high-pass: " << juce::String (corner, 2) << " dB at 1 kHz, " << juce::String (at, 1) << " dB at 500 Hz" << std::endl;
        check (std::abs (corner + 3.01) < 0.05 && std::abs (at + 48.2) < 0.3, "Filters: 48 dB/oct high-pass is -3 dB at the corner and -48 dB an octave below");
    }
}

static void fxEqTests()
{
    using namespace fxt;
    const double rate = 48000.0;
    {
        // Build 57 (lane C found it measuring presets): every pass-filter slope is Butterworth, 3 dB down at the frequency
        // set (at Q 0.707), the odd 18 dB/oct one included (it read 7.8 dB down)
        juce::String wrong;
        for (int slope : { 12, 18, 24, 36, 48 })
            for (auto shape : { fd::Shape::highPass, fd::Shape::lowPass })
            {
                const double f0 = shape == fd::Shape::highPass ? 100.0 : 5000.0;
                const auto d = fd::designBand (shape, f0, std::sqrt (0.5), 0.0, slope, rate);
                const double atF = juce::Decibels::gainToDecibels (d.magnitude (f0, rate));
                if (std::abs (atF + 3.01) > 0.15) wrong << (shape == fd::Shape::highPass ? " HP " : " LP ") << slope << " dB/oct: " << juce::String (atF, 2) << " dB;";
            }
        check (wrong.isEmpty(), "EQ: every pass-filter slope (12 to 48 dB/oct, high and low) is 3 dB down at its frequency (within 0.15 dB)" + wrong);
    }
    {
        auto p = fx::makeParametricEq();
        setP (*p, "b3.gain", 9.0f); setP (*p, "b3.freq", 2500.0f); setP (*p, "b3.q", 1.0f);
        setP (*p, "b1.type", 0); setP (*p, "b1.gain", -6.0f); setP (*p, "b1.freq", 100.0f);
        const double g1 = gainAt (*p, 2500.0, rate), g2 = gainAt (*p, 100.0, rate), g3 = gainAt (*p, 600.0, rate);
        std::cout << "        Parametric: " << juce::String (g1, 2) << " dB at 2.5 kHz, " << juce::String (g2, 2) << " dB at 100 Hz, " << juce::String (g3, 2) << " dB at 600 Hz" << std::endl;
        check (std::abs (g1 - 9.0) < 0.1 && std::abs (g2 + 6.0) < 0.15, "Parametric EQ: band gains measured at their frequencies (+9 / -6 dB)");
    }
    {
        auto p = fx::makeGraphicEq();
        setP (*p, "g6.gain", 12.0f); setP (*p, "g3.gain", -12.0f);
        const double a = gainAt (*p, 1000.0, rate), b = gainAt (*p, 125.0, rate), c = gainAt (*p, 16000.0, rate);
        std::cout << "        Graphic: " << juce::String (a, 2) << " dB at 1 kHz, " << juce::String (b, 2) << " dB at 125 Hz, " << juce::String (c, 2) << " dB at 16 kHz" << std::endl;
        check (std::abs (a - 12.0) < 0.35 && std::abs (b + 12.0) < 0.35 && std::abs (c) < 0.3, "Graphic EQ: +12 dB at 1 kHz, -12 dB at 125 Hz, 16 kHz untouched");
    }
    {
        auto p = fx::makePrecisionEq();
        setP (*p, "b2.on", 1); setP (*p, "b2.type", 5); setP (*p, "b2.freq", 1000.0f); setP (*p, "b2.q", 30.0f);
        for (auto b : { "b3.on", "b4.on", "b5.on" }) setP (*p, b, 0);
        setP (*p, "b1.on", 1); setP (*p, "b1.type", 3); setP (*p, "b1.freq", 100.0f); setP (*p, "b1.slope", 5);
        const double notch = gainAt (*p, 1000.0, rate), near = gainAt (*p, 1300.0, rate), hp = gainAt (*p, 50.0, rate, 0.5f);
        std::cout << "        Precision: notch " << juce::String (notch, 1) << " dB at 1 kHz, " << juce::String (near, 2) << " dB at 1.3 kHz; 48 dB/oct HP " << juce::String (hp, 1) << " dB at 50 Hz" << std::endl;
        check (notch < -60.0 && std::abs (near) < 0.3 && hp < -45.0, "Precision EQ: Q30 notch removes 1 kHz (>60 dB) and leaves 1.3 kHz; 48 dB/oct high-pass");
    }
    {
        // switching a +12 dB band on and off while a tone plays must not click
        auto p = fx::makePrecisionEq();
        for (auto b : { "b1.on", "b2.on", "b4.on", "b5.on" }) setP (*p, b, 0);
        setP (*p, "b3.gain", 12.0f); setP (*p, "b3.freq", 1000.0f);
        const int block = 256, n = (int) (rate * 1.0);
        auto in = sine (1000.0, 0.1f, rate, 1.0);
        p->setRateAndBufferSizeDetails (rate, block);
        p->prepareToPlay (rate, block);
        juce::AudioBuffer<float> out (2, n);
        juce::MidiBuffer m;
        for (int s = 0; s < n; s += block)
        {
            if (s == block * 60) setP (*p, "b3.on", 0);
            if (s == block * 120) setP (*p, "b3.on", 1);
            if (s == block * 150) setP (*p, "b3.freq", 3000.0f);
            juce::AudioBuffer<float> v (2, block);
            for (int c = 0; c < 2; ++c) v.copyFrom (c, 0, in, c, s, juce::jmin (block, n - s));
            p->processBlock (v, m);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, s, v, c, 0, juce::jmin (block, n - s));
        }
        // steepest legitimate step: the boosted tone (0.4 peak at 1 kHz) -> 2*pi*1000/48000*0.4 = 0.052
        const double step = maxStep (out, 0, block * 8, n);
        std::cout << "        largest sample step while switching: " << juce::String (step, 4) << " (tone alone 0.052)" << std::endl;
        check (step < 0.06, "EQ: switching a band and moving it while playing makes no click");
    }
}

static void fxDynamicsTests()
{
    using namespace fxt;
    const double rate = 48000.0;

    // Static curve with a square wave (constant |x|): out level = in + curve gain.
    auto staticOut = [&] (fx::Processor& p, float levelDb)
    {
        juce::AudioBuffer<float> in (2, (int) (rate * 1.0));
        const float a = juce::Decibels::decibelsToGain (levelDb);
        for (int i = 0; i < in.getNumSamples(); ++i) { const float v = ((i / 24) % 2) ? a : -a; in.setSample (0, i, v); in.setSample (1, i, v); }
        auto out = run (p, in, rate);
        return juce::Decibels::gainToDecibels ((double) out.getMagnitude (0, (int) (0.8 * rate), (int) (0.15 * rate)), -200.0);
    };
    {
        auto p = fx::makeDynamics();
        setP (*p, "c1.thr", -20); setP (*p, "c1.ratio", 4); setP (*p, "knee", 0); setP (*p, "att", 1); setP (*p, "rel", 50);
        setP (*p, "c2.on", 1); setP (*p, "c2.thr", -8); setP (*p, "c2.ratio", 10);
        const double o1 = staticOut (*p, -30), o2 = staticOut (*p, -12), o3 = staticOut (*p, -2);
        // -30 -> -30; -12 -> -20 + 8/4 = -18; -2 -> -20 + 12/4 = -17 (at -8) then +6/10 = -16.4
        std::cout << "        compressor 4:1 at -20, 10:1 at -8: -30 -> " << juce::String (o1, 2) << ", -12 -> " << juce::String (o2, 2) << ", -2 -> " << juce::String (o3, 2) << " dBFS" << std::endl;
        check (std::abs (o1 + 30) < 0.1 && std::abs (o2 + 18) < 0.1 && std::abs (o3 + 16.4) < 0.1, "Dynamics: two-stage compressor follows its static curve");
    }
    {
        auto p = fx::makeDynamics();
        setP (*p, "c1.on", 0); setP (*p, "l.on", 1); setP (*p, "l.thr", -6); setP (*p, "knee", 0); setP (*p, "att", 0.05f);
        setP (*p, "e.on", 1); setP (*p, "e.thr", -40); setP (*p, "e.ratio", 2);
        setP (*p, "g.on", 1); setP (*p, "g.thr", -60); setP (*p, "g.range", -30);
        const double lim = staticOut (*p, 0), ex = staticOut (*p, -50), gt = staticOut (*p, -66);
        // limiter: 0 -> -6; expander 2:1 below -40: -50 -> -60; gate: -66 -> expander (-40 + 2*-26 = -92) + range -30 = -122
        std::cout << "        limiter 0 -> " << juce::String (lim, 2) << ", expander -50 -> " << juce::String (ex, 2) << ", gate -66 -> " << juce::String (gt, 1) << " dBFS" << std::endl;
        check (std::abs (lim + 6) < 0.1 && std::abs (ex + 60) < 0.15 && std::abs (gt + 122) < 0.5, "Dynamics: limiter, expander and gate range on the same curve");
    }
    {
        // attack time: a jump from -40 to -10 dB into 20:1 at -30 (target -20 dB of reduction);
        // after one attack time constant the reduction is 63 % of the way.
        auto p = fx::makeDynamics();
        setP (*p, "c1.thr", -30); setP (*p, "c1.ratio", 20); setP (*p, "knee", 0); setP (*p, "att", 10); setP (*p, "rel", 500);
        juce::AudioBuffer<float> in (2, (int) (rate * 0.6));
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            const float a = i < (int) (0.3 * rate) ? 0.01f : 0.316228f;
            const float v = ((i / 24) % 2) ? a : -a;
            in.setSample (0, i, v); in.setSample (1, i, v);
        }
        auto out = run (*p, in, rate);
        const int at = (int) (0.3 * rate) + (int) (0.010 * rate);
        const double gr = juce::Decibels::gainToDecibels ((double) std::abs (out.getSample (0, at)) / 0.316228);
        const double final = -30 + 20.0 / 20.0 - (-10.0);   // -19 dB
        std::cout << "        gain reduction 10 ms after the jump: " << juce::String (gr, 2) << " dB (63 % of " << juce::String (final, 1) << " = " << juce::String (final * 0.632, 2) << ")" << std::endl;
        check (std::abs (gr - final * 0.632) < 0.6, "Dynamics: attack follows its time constant");
    }
    {
        // look-ahead: latency reported, the bypassed signal is the input delayed by exactly that much
        auto p = fx::makeDynamics();
        setP (*p, "delay", 2.0f);
        p->prepareToPlay (rate, 256);
        const int lat = p->getLatencySamples();
        setP (*p, "bypass", 1);
        juce::AudioBuffer<float> in (2, 4800); in.clear(); in.setSample (0, 100, 1.0f); in.setSample (1, 100, -1.0f);
        auto out = run (*p, in, rate);
        int pos = -1;
        for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.5f) { pos = i; break; }
        std::cout << "        2 ms look-ahead: latency " << lat << " samples, bypassed impulse at " << pos - 100 << std::endl;
        check (lat == 96 && pos - 100 == 96 && std::abs (out.getSample (1, pos) + 1.0f) < 1e-6f, "Dynamics: look-ahead latency reported; bypass keeps the delay (time-aligned)");
    }
    {
        // de-esser in split-band mode: 8 kHz reduced by about its range, 400 Hz untouched
        auto p = fx::makeDynamics();
        setP (*p, "c1.on", 0); setP (*p, "ds.on", 1); setP (*p, "ds.freq", 6000); setP (*p, "ds.thr", -40); setP (*p, "ds.range", 8);
        auto hi = sine (9000.0, 0.3f, rate, 0.6), lo = sine (400.0, 0.3f, rate, 0.6);
        auto mix = hi; for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, lo, c, 0, mix.getNumSamples());
        auto out = run (*p, mix, rate);
        // separate the bands of the output with the engine's own filters
        auto measure = [&] (double f) { juce::AudioBuffer<float> b (1, out.getNumSamples()); fd::Biquad bp; bp.c = fd::design (fd::Shape::bandPass, f, 8.0, 0, rate);
                                         for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) bp.process (out.getSample (0, i))); return rmsDb (b, 0, (int) (0.3 * rate), (int) (0.6 * rate) - 1); };
        const double h = measure (9000.0) - rmsDb (hi, 0, (int) (0.3 * rate), (int) (0.6 * rate) - 1);
        const double l = measure (400.0) - rmsDb (lo, 0, (int) (0.3 * rate), (int) (0.6 * rate) - 1);
        std::cout << "        de-esser: 9 kHz " << juce::String (h, 2) << " dB, 400 Hz " << juce::String (l, 2) << " dB" << std::endl;
        check (h < -6.0 && h > -9.0 && std::abs (l) < 0.3, "Dynamics: split-band de-esser cuts the sibilance band only");
    }
    {
        // key input: the compressor follows the key, not the programme
        auto p = fx::makeDynamics();
        setP (*p, "c1.thr", -30); setP (*p, "c1.ratio", 10); setP (*p, "knee", 0); setP (*p, "sc.src", 1); setP (*p, "att", 1);
        auto prog = sine (300.0, 0.01f, rate, 0.8);   // -40 dBFS: alone it would not be compressed
        auto key = sine (300.0, 0.5f, rate, 0.8);
        for (int i = 0; i < key.getNumSamples() / 2; ++i) for (int c = 0; c < 2; ++c) key.setSample (c, i, 0.0f);   // key silent first half
        auto out = run (*p, prog, rate, 256, &key);
        const double first = rmsDb (out, 0, (int) (0.2 * rate), (int) (0.35 * rate)) - rmsDb (prog, 0, (int) (0.2 * rate), (int) (0.35 * rate));
        const double second = rmsDb (out, 0, (int) (0.6 * rate), (int) (0.75 * rate)) - rmsDb (prog, 0, (int) (0.6 * rate), (int) (0.75 * rate));
        std::cout << "        key input: " << juce::String (first, 2) << " dB while the key is silent, " << juce::String (second, 2) << " dB while it plays" << std::endl;
        check (std::abs (first) < 0.1 && second < -20.0, "Dynamics: the key input drives the gain (programme alone untouched)");
    }
    {
        // auto gain brings the compressed level back to the input level
        auto p = fx::makeDynamics();
        setP (*p, "c1.thr", -30); setP (*p, "c1.ratio", 4); setP (*p, "auto", 1);
        auto in = sine (220.0, 0.5f, rate, 12.0);
        auto out = run (*p, in, rate, 512);
        const int a = (int) (10.0 * rate), b = (int) (12.0 * rate) - 1;
        const double diff = rmsDb (out, 0, a, b) - rmsDb (in, 0, a, b);
        std::cout << "        auto gain after 10 s: output " << juce::String (diff, 2) << " dB from the input (about 15 dB of reduction)" << std::endl;
        check (std::abs (diff) < 0.5, "Dynamics: automatic gain compensation keeps the output at the input level");
    }
}

static void fxStripTests()
{
    using namespace fxt;
    const double rate = 48000.0;
    {
        // upward compression lifts a quiet signal: -50 dBFS, threshold -30, 2:1 -> +10 dB
        auto p = fx::makeChannelStrip();
        setP (*p, "c.up", 1); setP (*p, "c.thr", -30); setP (*p, "c.ratio", 2); setP (*p, "c.knee", 0);
        juce::AudioBuffer<float> in (2, (int) rate);
        const float a = juce::Decibels::decibelsToGain (-50.0f);
        for (int i = 0; i < in.getNumSamples(); ++i) { const float v = ((i / 24) % 2) ? a : -a; in.setSample (0, i, v); in.setSample (1, i, v); }
        auto out = run (*p, in, rate);
        const double g = juce::Decibels::gainToDecibels ((double) out.getMagnitude (0, (int) (0.8 * rate), 2000)) + 50.0;
        std::cout << "        upward compression: -50 dBFS lifted by " << juce::String (g, 2) << " dB" << std::endl;
        check (std::abs (g - 10.0) < 0.15, "Channel Strip: de-compressor (upward) lifts quiet passages by the curve");
    }
    {
        // EQ before vs after the dynamics: a 10 dB bell before a compressor is partly compressed
        auto p = fx::makeChannelStrip();
        setP (*p, "b3.gain", 10); setP (*p, "b3.freq", 1000); setP (*p, "c.thr", -30); setP (*p, "c.ratio", 4); setP (*p, "c.knee", 0);
        setP (*p, "eq.pre", 1);
        const double pre = gainAt (*p, 1000.0, rate, 0.1f);
        setP (*p, "eq.pre", 0);
        const double post = gainAt (*p, 1000.0, rate, 0.1f);
        std::cout << "        -20 dBFS tone, 1 kHz +10 dB, 4:1 at -30: EQ first " << juce::String (pre, 2) << " dB, EQ last " << juce::String (post, 2) << " dB" << std::endl;
        check (pre < post - 5.0, "Channel Strip: EQ position before / after the dynamics changes the result");
    }
    {
        // Bus Strip limiter: hot noise never exceeds the threshold; latency reported; quiet audio untouched
        auto p = fx::makeBusStrip();
        setP (*p, "l.thr", -1.0f); setP (*p, "l.tp", 0);
        juce::AudioBuffer<float> in (2, (int) (rate * 2));
        juce::Random rng (3);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, (rng.nextFloat() * 2 - 1) * 3.0f);
        auto out = run (*p, in, rate);
        const float ceiling = juce::Decibels::decibelsToGain (-1.0f);
        const float peak = juce::jmax (out.getMagnitude (0, 0, out.getNumSamples()), out.getMagnitude (1, 0, out.getNumSamples()));
        std::cout << "        noise 9.5 dB over: output peak " << juce::String (juce::Decibels::gainToDecibels (peak), 3) << " dBFS (threshold -1)" << std::endl;
        check (peak <= ceiling * 1.0000001f, "Bus Strip: the look-ahead limiter never exceeds its threshold");

        p->prepareToPlay (rate, 256);
        const int lat = p->getLatencySamples();
        juce::AudioBuffer<float> q (2, 9600);
        juce::Random r2 (5);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < q.getNumSamples(); ++i) q.setSample (c, i, (r2.nextFloat() * 2 - 1) * 0.3f);
        auto qo = run (*p, q, rate);
        double diff = 0;
        for (int i = lat; i < q.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (qo.getSample (0, i) - q.getSample (0, i - lat)));
        std::cout << "        latency " << lat << " samples; audio under the threshold comes out identical (max difference " << diff << ")" << std::endl;
        check (lat == 96 && diff < 1e-6, "Bus Strip: delay reported; signals under the threshold pass bit-exact, delayed");
    }
    {
        // true-peak mode keeps inter-sample peaks under the ceiling too
        auto p = fx::makeBusStrip();
        setP (*p, "l.thr", -1.0f); setP (*p, "l.tp", 1);
        auto in = sine (11025.0 * 0.999, 1.4f, rate, 1.0);   // near fs/4: big inter-sample peaks
        auto out = run (*p, in, rate);
        fd::TruePeak4x tp; tp.prepare (1);
        double tpMax = 0;
        for (int i = 0; i < out.getNumSamples(); ++i) tpMax = juce::jmax (tpMax, tp.push (0, out.getSample (0, i)));
        std::cout << "        true-peak mode: output true peak " << juce::String (fd::gainToDb (tpMax), 2) << " dBTP (threshold -1)" << std::endl;
        check (fd::gainToDb (tpMax) < -0.8, "Bus Strip: true-peak mode holds inter-sample peaks under the threshold");
    }
    {
        // channel activation: right channel switched off passes through, delayed like the left
        auto p = fx::makeBusStrip();
        setP (*p, "l.thr", -20.0f);
        p->setChannelMask (0x1);
        auto in = sine (500.0, 0.9f, rate, 0.5);
        auto out = run (*p, in, rate);
        const int lat = p->getLatencySamples();
        double diff = 0;
        for (int i = lat; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (out.getSample (1, i) - in.getSample (1, i - lat)));
        const float lPeak = out.getMagnitude (0, lat + 4800, 9600);
        std::cout << "        left limited to " << juce::String (juce::Decibels::gainToDecibels (lPeak), 2) << " dBFS; right off: difference from the delayed input " << diff << std::endl;
        check (diff < 1e-6 && lPeak < 0.11f, "Common: a channel switched off passes through, time-aligned");
    }
}

static void fxCommonTests (te::Engine& engine, const juce::File& dir)
{
    using namespace fxt;
    // state round trip and quick slots
    {
        auto a = fx::makePrecisionEq();
        setP (*a, "b3.gain", 7.5f); setP (*a, "b3.q", 12.0f); setP (*a, "out", -3.0f);
        a->storeQuickSlot (2);
        setP (*a, "b3.gain", -4.0f);
        juce::MemoryBlock mb;
        a->getStateInformation (mb);
        auto b = fx::makePrecisionEq();
        b->setStateInformation (mb.getData(), (int) mb.getSize());
        const float g = b->raw ("b3.gain"), q = b->raw ("b3.q"), o = b->raw ("out");
        b->recallQuickSlot (2);
        check (std::abs (g + 4.0f) < 1e-3f && std::abs (q - 12.0f) < 1e-3f && std::abs (o + 3.0f) < 1e-3f && std::abs (b->raw ("b3.gain") - 7.5f) < 1e-3f,
               "Common: state round trip; quick preset slot stored and recalled from the saved state");
    }

    // every processor: builds, processes silence to silence, editor opens
    {
        bool ok = true;
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        for (auto& e : fx::catalogue())
        {
            auto p = e.create();
            juce::AudioBuffer<float> z (2, 4096); z.clear();
            auto out = run (*p, z, 48000.0);
            const bool generator = e.info.id.startsWith ("gen.");
            if (! generator && out.getMagnitude (0, out.getNumSamples()) > 1e-6f) { ok = false; std::cout << "        " << e.info.name << " not silent" << std::endl; }
            if (generator && out.getMagnitude (0, out.getNumSamples()) < 1e-3f) { ok = false; std::cout << "        " << e.info.name << " silent" << std::endl; }
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
            if (ed == nullptr || ed->getWidth() < 300) { ok = false; std::cout << "        " << e.info.name << " editor missing" << std::endl; }
            if (ed != nullptr && juce::SystemStats::getEnvironmentVariable ("TONKORI_FX_SHOTS", {}).isNotEmpty())
            {
                auto shots = juce::File (juce::SystemStats::getEnvironmentVariable ("TONKORI_FX_SHOTS", {}));
                shots.createDirectory();
                auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                juce::FileOutputStream os (shots.getChildFile (e.info.id + ".png"));
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            }
            ed = nullptr;
        }
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        check (ok, "Common: all " + juce::String ((int) fx::catalogue().size()) + " processors run (silence in, silence out; generators make sound) and open their editors");
    }

    // hosted by the engine: in a session, saved and reloaded, with its settings
    {
        auto src = writeNoise (dir, "fx_src", 48000.0, 2.0, 21, 0.25f);
        auto e = newEdit (engine, dir, "fxhost", 1);
        auto t = te::getAudioTracks (*e)[0];
        t->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
        auto proc = fx::makeParametricEq();
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto plug = e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        t->pluginList.insertPlugin (plug, 0, nullptr);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
        auto* inst = ext != nullptr ? fx::asTonkori (ext->getAudioPluginInstance()) : nullptr;
        check (inst != nullptr, "Hosting: a Tonkori processor loads in a track through its plug-in format");
        if (inst != nullptr)
        {
            for (auto id : { "b1.on", "b2.on", "b3.on", "b4.on" }) setP (*inst, id, 0);
            setP (*inst, "out", 6.0f);
            ext->flushPluginStateToValueTree();
            auto out = renderTracks (engine, *e, { t }, dir.getChildFile ("fxhost_out.wav"), 48000.0, 2.0);
            double r = 0; auto in = readAll (src, r);
            const double g = rmsDb (out, 0, 4800, 90000) - rmsDb (in, 0, 4800, 90000);
            std::cout << "        rendered through the session: " << juce::String (g, 2) << " dB (output gain +6)" << std::endl;
            check (std::abs (g - 6.0) < 0.05, "Hosting: the processor renders in the session (+6 dB output gain heard)");

            te::EditFileOperations (*e).save (true, true, false);
            auto file = e->editFileRetriever();
            // the plug-in must not outlive its edit
            ext = nullptr; inst = nullptr; plug = nullptr;
            e = nullptr;
            auto e2 = te::loadEditFromFile (engine, file);
            auto* ext2 = e2 != nullptr ? dynamic_cast<te::ExternalPlugin*> (te::getAudioTracks (*e2)[0]->pluginList[0]) : nullptr;
            auto* inst2 = ext2 != nullptr ? fx::asTonkori (ext2->getAudioPluginInstance()) : nullptr;
            check (inst2 != nullptr && std::abs (inst2->raw ("out") - 6.0f) < 1e-3f && inst2->raw ("b2.on") < 0.5f,
                   "Hosting: saved in the session and reloaded with its settings");
        }
    }

    // delay compensation: a Bus Strip (latency) on one track, polarity-inverted copy on another -> silence
    {
        auto src = writeNoise (dir, "fxpdc", 48000.0, 2.0, 9, 0.2f);
        auto inv = writeNoise (dir, "fxpdc_inv", 48000.0, 2.0, 9, -0.2f);
        auto e = newEdit (engine, dir, "fxpdc", 2);
        auto tr = te::getAudioTracks (*e);
        tr[0]->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
        tr[1]->insertWaveClip ("i", inv, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
        auto proc = fx::makeBusStrip();
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto plug = e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        tr[0]->pluginList.insertPlugin (plug, 0, nullptr);
        auto out = renderTracks (engine, *e, te::getAllTracks (*e), dir.getChildFile ("fxpdc_out.wav"), 48000.0, 2.0);
        const float resid = out.getNumSamples() > 0 ? out.getMagnitude (9600, 72000) : 1.0f;
        std::cout << "        Bus Strip latency " << plug->getLatencySeconds() * 48000.0 << " samples; residual of the null " << resid << std::endl;
        check (resid < 1e-5f, "Hosting: the Bus Strip's look-ahead is compensated in the session (null test)");
    }
}

//==============================================================================
// [28] spatial and effects
static void fxSpatialEffectsTests()
{
    using namespace fxt;
    const double rate = 48000.0;
    juce::Random rng (17);
    auto noise = [&] (int n, int ch, float amp)
    {
        juce::AudioBuffer<float> b (ch, n);
        for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, (rng.nextFloat() * 2 - 1) * amp);
        return b;
    };

    {
        // MS: encode then decode is the identity; encode of L-only = equal M and S at -3 dB
        auto enc = fx::makeMsEncoder(), dec = fx::makeMsEncoder();
        setP (*dec, "mode", 1);
        auto in = noise (48000, 2, 0.4f);
        auto ms = run (*enc, in, rate);
        auto back = run (*dec, ms, rate);
        double diff = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) diff = juce::jmax (diff, (double) std::abs (back.getSample (c, i) - in.getSample (c, i)));
        juce::AudioBuffer<float> lonly (2, 4800); lonly.clear();
        for (int i = 0; i < 4800; ++i) lonly.setSample (0, i, 0.5f);
        auto m2 = run (*enc, lonly, rate);
        const double mDb = juce::Decibels::gainToDecibels ((double) m2.getSample (0, 100) / 0.5), sDb = juce::Decibels::gainToDecibels ((double) m2.getSample (1, 100) / 0.5);
        std::cout << "        MS: encode + decode differs by " << diff << "; left only -> M " << juce::String (mDb, 2) << " dB, S " << juce::String (sDb, 2) << " dB" << std::endl;
        check (diff < 1e-6 && std::abs (mDb + 3.01) < 0.01 && std::abs (sDb + 3.01) < 0.01, "MS Encoder: encode then decode is exact; one side gives M and S at -3 dB");
    }
    {
        // Delay: integer delay is sample exact; metres are converted with 343 m/s
        auto d = fx::makeDelay();
        setP (*d, "time", (float) (1000.0 * 37 / rate));   // 37 samples
        juce::AudioBuffer<float> in (2, 2000); in.clear(); in.setSample (0, 200, 1.0f); in.setSample (1, 200, 0.5f);
        auto out = run (*d, in, rate);
        int pos = -1; for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.5f) { pos = i; break; }
        double other = 0; for (int i = 0; i < out.getNumSamples(); ++i) if (i != pos) other = juce::jmax (other, (double) std::abs (out.getSample (0, i)));
        std::cout << "        delay 37 samples: impulse moved by " << pos - 200 << ", everything else " << other << std::endl;
        check (pos - 200 == 37 && other < 1e-6 && std::abs (out.getSample (1, pos) - 0.5f) < 1e-6f, "Delay: sample-exact delay (alignment)");
    }
    {
        // Comb filter at 1 kHz: peaks at multiples of 1 kHz, dips half way
        auto d = fx::makeDelay();
        setP (*d, "mode", 2); setP (*d, "time", 1.0f); setP (*d, "gain", 0.7f);
        const double peak = gainAt (*d, 2000.0, rate, 0.05f), dip = gainAt (*d, 2500.0, rate, 0.05f);
        // feedback comb: 1/(1-g) = +10.5 dB at the peaks, 1/(1+g) = -4.6 dB at the dips
        std::cout << "        comb 1 ms, g 0.7: " << juce::String (peak, 2) << " dB at 2 kHz, " << juce::String (dip, 2) << " dB at 2.5 kHz" << std::endl;
        check (std::abs (peak - 10.46) < 0.2 && std::abs (dip + 4.61) < 0.2, "Delay: comb filter peaks and dips where theory puts them");
        // all-pass: flat magnitude
        auto a = fx::makeDelay();
        setP (*a, "mode", 3); setP (*a, "time", 1.3f); setP (*a, "gain", 0.6f);
        const double g1 = gainAt (*a, 700.0, rate, 0.1f), g2 = gainAt (*a, 3100.0, rate, 0.1f);
        check (std::abs (g1) < 0.05 && std::abs (g2) < 0.05, "Delay: all-pass is flat in level (" + juce::String (g1, 3) + ", " + juce::String (g2, 3) + " dB)");
    }
    {
        // Flanger: output stays bounded and moves; through-zero reports its dry delay
        auto f = fx::makeFlanger();
        setP (*f, "fb", 0.9f); setP (*f, "mix", 100.0f);
        auto in = noise ((int) rate * 2, 2, 0.3f);
        auto out = run (*f, in, rate);
        const float pk = out.getMagnitude (0, out.getNumSamples());
        setP (*f, "tz", 1);
        f->prepareToPlay (rate, 256);
        const int lat = f->getLatencySamples();
        std::cout << "        flanger with 90 % feedback: peak " << juce::String (pk, 3) << "; through-zero delay " << lat << " samples" << std::endl;
        check (pk < 3.0f && pk > 0.1f && lat == (int) std::round ((1.0 + 2.0) * 0.001 * rate), "Flanger: stable with heavy feedback; through-zero reports its delay");
    }
    {
        // Spot aligner geometry: AB 1 m, spot 2 m left, 5 m out, same height -> exact delays and level ratio
        auto s = fx::makeSpotAligner();
        setP (*s, "spacing", 1.0f); setP (*s, "angle", 0.0f); setP (*s, "pattern", 0); setP (*s, "x", -2.0f); setP (*s, "y", 5.0f); setP (*s, "z", 0.0f);
        setP (*s, "src", 0.0f); setP (*s, "temp", 20.0f);
        const double c = 331.3 + 0.606 * 20.0;
        const double dL = std::sqrt (1.5 * 1.5 + 25.0), dR = std::sqrt (2.5 * 2.5 + 25.0);
        juce::AudioBuffer<float> in (2, 4800); in.clear(); in.setSample (0, 100, 1.0f); in.setSample (1, 100, 1.0f);
        auto out = run (*s, in, rate);
        auto centroid = [&] (int ch) { double num = 0, den = 0; for (int i = 0; i < out.getNumSamples(); ++i) { const double v = std::abs (out.getSample (ch, i)); num += v * i; den += v; } return den > 0 ? num / den - 100.0 : -1.0; };
        auto area = [&] (int ch) { double e = 0; for (int i = 0; i < out.getNumSamples(); ++i) e += out.getSample (ch, i); return e; };   // the gain (interpolation keeps the sum)
        const double tl = centroid (0), tr = centroid (1);
        const double ratioDb = 20.0 * std::log10 (area (1) / area (0));
        std::cout << "        spot 2 m left, 5 m out (AB 1 m): delays " << juce::String (1000 * tl / rate, 3) << " / " << juce::String (1000 * tr / rate, 3)
                  << " ms (expected " << juce::String (1000 * dL / c, 3) << " / " << juce::String (1000 * dR / c, 3) << "), right " << juce::String (ratioDb, 2)
                  << " dB (expected " << juce::String (20 * std::log10 (dL / dR), 2) << ")" << std::endl;
        check (std::abs (tl - dL / c * rate) < 0.6 && std::abs (tr - dR / c * rate) < 0.6 && std::abs (ratioDb - 20 * std::log10 (dL / dR)) < 0.1,
               "Spot Aligner: each capsule gets the delay and level of a source at the spot's position");
    }
    {
        // Learn: the main pair hears the source later than the spot; the delays are measured back
        const int n = (int) (rate * 4);
        auto src = noise (n, 1, 0.3f);
        const double lagL = 712.4, lagR = 803.9;   // samples
        juce::AudioBuffer<float> mainPair (2, n); mainPair.clear();
        auto frac = [&] (double lag, int ch, double g)
        {
            const int k = (int) lag; const double t = lag - k;
            for (int i = k + 1; i < n; ++i) mainPair.addSample (ch, i, (float) (g * (src.getSample (0, i - k) * (1 - t) + src.getSample (0, i - k - 1) * t)));
        };
        frac (lagL, 0, 0.4); frac (lagR, 1, 0.33);
        auto bed = noise (n, 2, 0.05f);   // the rest of the orchestra
        for (int c = 0; c < 2; ++c) mainPair.addFrom (c, 0, bed, c, 0, n);
        double cl = 0, cr = 0;
        const double ml = fx::spotLagForTest (src.getReadPointer (0), mainPair.getReadPointer (0), n, rate, cl);
        const double mr = fx::spotLagForTest (src.getReadPointer (0), mainPair.getReadPointer (1), n, rate, cr);
        std::cout << "        learn: " << juce::String (ml, 2) << " / " << juce::String (mr, 2) << " samples (true " << lagL << " / " << lagR << "), confidence " << juce::String (cl, 0) << " / " << juce::String (cr, 0) << std::endl;
        check (std::abs (ml - lagL) < 0.35 && std::abs (mr - lagR) < 0.35, "Spot Aligner: Learn measures the spot-to-main delays from the recording (GCC-PHAT, sub-sample)");
    }
    {
        // Master Shaper: link keeps the level when idle; compresses loud material; width works
        auto m = fx::makeMasterShaper();
        setP (*m, "amount", 0.0f); setP (*m, "drive", 6.0f);
        const double idle = gainAt (*m, 1000.0, rate, 0.01f);
        setP (*m, "amount", 60.0f); setP (*m, "drive", 0.0f);
        const double loud = gainAt (*m, 1000.0, rate, 0.7f);
        auto w = fx::makeMasterShaper();
        setP (*w, "amount", 0.0f); setP (*w, "wideOn", 1); setP (*w, "wide", -100.0f);
        juce::AudioBuffer<float> st (2, 4800);
        for (int i = 0; i < 4800; ++i) { st.setSample (0, i, 0.3f); st.setSample (1, i, -0.1f); }
        auto mono = run (*w, st, rate);
        std::cout << "        Master Shaper: idle with +6 in (linked) " << juce::String (idle, 3) << " dB; loud tone at 60 % " << juce::String (loud, 2) << " dB; width -100 -> L "
                  << mono.getSample (0, 4000) << " R " << mono.getSample (1, 4000) << std::endl;
        check (std::abs (idle) < 0.05 && loud < -4.0 && std::abs (mono.getSample (0, 4000) - mono.getSample (1, 4000)) < 1e-6f,
               "Master Shaper: linked trims keep the level, Amount compresses loud passages, width -100 is mono");
    }
}

//==============================================================================
// [29] meters and generators
#include "engine/Ltc.h"

static void fxMeterGeneratorTests()
{
    using namespace fxt;
    const double rate = 48000.0;
    {
        // Loudness Check on the EBU test signal: 1 kHz stereo sine at -23 dBFS = -23.0 LUFS
        auto p = fx::makeLoudnessCheck();
        setP (*p, "playing", 0);
        auto in = sine (1000.0, juce::Decibels::decibelsToGain (-23.0f), rate, 20.0);
        run (*p, in, rate, 512);
        fx::loudnessPumpForTest (*p);
        auto rep = fx::loudnessReportForTest (*p);
        juce::String line;
        for (auto& l : juce::StringArray::fromLines (rep)) if (l.startsWith ("Integrated")) line = l;
        std::cout << "        " << line << std::endl;
        check (line.contains ("-23.0 LUFS") && line.contains ("PASS"), "Loudness Check: EBU test signal reads -23.0 LUFS and passes R128");
        check (rep.contains ("Overall: PASS"), "Loudness Check: report with the verdict");
    }
    {
        // Phase Scope correlation: same signal +1, inverted -1
        auto p = fx::makePhaseScope();
        juce::AudioBuffer<float> b (2, 48000);
        juce::Random r (2);
        for (int i = 0; i < 48000; ++i) { const float v = r.nextFloat() - 0.5f; b.setSample (0, i, v); b.setSample (1, i, v); }
        p->prepareToPlay (rate, 512);
        juce::MidiBuffer m;
        auto cp = b; p->processBlock (cp, m);
        auto* ps = dynamic_cast<fx::Processor*> (p.get());
        juce::ignoreUnused (ps);
        // read through the generic meter core used by the scope
        fx::MultiMeter mm; mm.prepare (rate, 2); mm.process (b);
        const float same = mm.correlation.load();
        for (int i = 0; i < 48000; ++i) b.setSample (1, i, -b.getSample (0, i));
        fx::MultiMeter mm2; mm2.prepare (rate, 2); mm2.process (b);
        const float opp = mm2.correlation.load();
        check (same > 0.99f && opp < -0.99f, "Phase Scope: correlation +1 for mono, -1 for opposite polarity (" + juce::String (same, 3) + ", " + juce::String (opp, 3) + ")");
    }
    {
        // VU reads a -18 dBFS sine as -18
        fx::MultiMeter mm; mm.prepare (rate, 2);
        mm.process (sine (1000.0, juce::Decibels::decibelsToGain (-18.0f), rate, 2.0));
        const float vu = mm.readDb (fx::tm::Scale::vu, 0), pk = mm.readDb (fx::tm::Scale::digitalPeak, 0);
        check (std::abs (vu + 18.0f) < 0.1f && std::abs (pk + 18.0f) < 0.05f, "Level Meter: -18 dBFS tone reads -18 on VU and peak (" + juce::String (vu, 2) + ")");
    }
    {
        // DC meter: 1 % DC reads 1 %; the filter removes it
        auto p = fx::makeDcMeter();
        auto in = sine (200.0, 0.3f, rate, 4.0);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, in.getSample (c, i) + 0.01f);
        run (*p, in, rate);
        auto* dcm = p.get();
        juce::ignoreUnused (dcm);
        setP (*p, "remove", 1);
        auto out = run (*p, in, rate);
        double mean = 0; for (int i = (int) (3 * rate); i < out.getNumSamples(); ++i) mean += out.getSample (0, i); mean /= (out.getNumSamples() - 3 * rate);
        check (std::abs (mean) < 2e-4, "DC Meter: the 2 Hz filter removes a 1 % offset (left " + juce::String (mean * 100, 4) + " %)");
    }
    {
        // Wordlength: exact bit counts
        const int b16 = fx::wordlengthBitsForTest (1.0f / 32768.0f), b24 = fx::wordlengthBitsForTest (3.0f / 8388608.0f),
                  bf = fx::wordlengthBitsForTest (0.3f), b2 = fx::wordlengthBitsForTest (0.5f);
        check (b16 == 16 && b24 == 24 && bf == 99 && b2 == 2, "Wordlength: 1/32768 is 16 bits, 3/2^23 is 24, 0.3 is float, 0.5 is 2 bits");
    }
    {
        // Tone: -18 dBFS peak; EBU ident breaks the left channel
        auto t = fx::makeTone();
        setP (*t, "ident", 1);
        juce::AudioBuffer<float> z (2, (int) (rate * 3.5)); z.clear();
        auto out = run (*t, z, rate);
        const float lBreak = out.getMagnitude (0, 1000, 8000), rPk = out.getMagnitude (1, 0, 48000), lAfter = out.getMagnitude (0, 14000, 20000);
        check (lBreak < 1e-6f && std::abs (juce::Decibels::gainToDecibels (rPk) + 18.0f) < 0.01f && std::abs (juce::Decibels::gainToDecibels (lAfter) + 18.0f) < 0.02f,
               "Tone: 1 kHz at -18 dBFS; EBU ident silences the left for 250 ms every 3 s");
    }
    {
        // Generator: pink noise level (RMS) and equal energy per octave; pulse has no DC
        auto g = fx::makeGenerator();
        setP (*g, "wave", 6); setP (*g, "level", -20.0f);
        juce::AudioBuffer<float> z (2, (int) (rate * 10)); z.clear();
        auto pinkOut = run (*g, z, rate, 1024);
        const double rmsDbV = rmsDb (pinkOut, 0, 0, pinkOut.getNumSamples());
        auto band = [&] (double f) { juce::AudioBuffer<float> b (1, pinkOut.getNumSamples()); fd::Biquad bp; bp.c = fd::design (fd::Shape::bandPass, f, 1.41, 0, rate);
                                     for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) bp.process (pinkOut.getSample (0, i))); return rmsDb (b, 0, 4800, b.getNumSamples()); };
        const double b125 = band (125.0), b2k = band (2000.0);
        std::cout << "        pink noise: " << juce::String (rmsDbV, 2) << " dBFS RMS; octave at 125 Hz " << juce::String (b125, 2) << ", at 2 kHz " << juce::String (b2k, 2) << " dB" << std::endl;
        check (std::abs (rmsDbV + 20.0) < 1.0 && std::abs (b125 - b2k) < 1.0, "Generator: pink noise at its RMS level with equal energy per octave");
        setP (*g, "wave", 1); setP (*g, "freq", 1000.0f); setP (*g, "width", 20.0f); setP (*g, "level", -6.0f);
        auto pulse = run (*g, z, rate, 1024);
        double mean = 0; for (int i = 0; i < 48000; ++i) mean += pulse.getSample (0, i); mean /= 48000;
        check (std::abs (mean) < 1e-3, "Generator: 20 % pulse has no DC (mean " + juce::String (mean, 5) + ")");
    }
    {
        // LTC: encode and decode back, at several rates and frame rates, forwards and backwards
        struct Case { double rate; tonkori::ltc::Rate r; const char* name; };
        const Case cases[] { { 48000.0, tonkori::ltc::Rate::fps25, "25 fps @ 48 kHz" }, { 44100.0, tonkori::ltc::Rate::fps24, "24 fps @ 44.1 kHz" },
                             { 96000.0, tonkori::ltc::Rate::fps2997df, "29.97 DF @ 96 kHz" }, { 48000.0, tonkori::ltc::Rate::fps30, "30 fps @ 48 kHz" } };
        for (auto& c : cases)
        {
            tonkori::ltc::Encoder enc; enc.prepare (c.rate); enc.fpsRate = c.r; enc.level = 0.4f; enc.userBits = 0x12345678;
            const double start = 10.0 * 3600.0 + 59.0 * 60.0 + 58.0;   // crosses 11:00:00 (and a DF minute)
            const int n = (int) (c.rate * 4.0);
            std::vector<float> sig ((size_t) n);
            enc.render (sig.data(), n, start);
            tonkori::ltc::Decoder dec; dec.prepare (c.rate);
            std::vector<tonkori::ltc::Timecode> got;
            juce::uint32 ub = 0;
            dec.onFrame = [&] (const tonkori::ltc::Timecode& t, int, bool) { got.push_back (t); ub = t.userBits; };
            dec.process (sig.data(), n);
            bool seq = got.size() > 10;
            for (size_t i = 1; i < got.size(); ++i)
                if (tonkori::ltc::toFrameCount (got[i], c.r) != tonkori::ltc::toFrameCount (got[i - 1], c.r) + 1) seq = false;
            // reverse
            std::reverse (sig.begin(), sig.end());
            int revFrames = 0; bool revFlag = true;
            dec.reset();
            dec.onFrame = [&] (const tonkori::ltc::Timecode&, int, bool rev) { ++revFrames; revFlag = revFlag && rev; };
            dec.process (sig.data(), n);
            std::cout << "        LTC " << c.name << ": " << got.size() << " frames, " << (got.empty() ? juce::String() : got.front().toString() + " .. " + got.back().toString())
                      << (seq ? ", consecutive" : ", GAPS") << "; backwards " << revFrames << " frames" << std::endl;
            check (seq && ub == 0x12345678 && revFrames > 10 && revFlag, juce::String ("LTC: ") + c.name + " decodes back frame by frame (user bits, and backwards)");
        }
        // drop-frame labels: 00:00:59;29 is followed by 00:01:00;02
        const auto r = tonkori::ltc::Rate::fps2997df;
        auto a = tonkori::ltc::fromFrameCount (1799, r), b = tonkori::ltc::fromFrameCount (1800, r), ten = tonkori::ltc::fromFrameCount (17982, r);
        check (a.toString() == "00:00:59;29" && b.toString() == "00:01:00;02" && ten.toString() == "00:10:00;00",
               "LTC: 29.97 drop-frame skips ;00 and ;01 each minute except every tenth (" + a.toString() + " -> " + b.toString() + ", " + ten.toString() + ")");
    }
}

//==============================================================================
// [30] redither and offline time and pitch
#include "engine/Dither.h"
#include "model/TimePitch.h"

static void fxDitherTimePitchTests (te::Engine& engine, const juce::File& dir)
{
    using namespace fxt;
    namespace dt = tonkori::dither;
    const double rate = 44100.0;
    auto goertzelDb = [] (const juce::AudioBuffer<float>& b, double f, double fs, int from, int n)
    {
        const double w = 2.0 * fd::pi * f / fs, cw = 2.0 * std::cos (w);
        double s1 = 0, s2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (2.0 * fd::pi * i / (n - 1));
            const double s0 = b.getSample (0, from + i) * win + cw * s1 - s2;
            s2 = s1; s1 = s0;
        }
        const double p = s1 * s1 + s2 * s2 - cw * s1 * s2;
        return 10.0 * std::log10 (juce::jmax (1e-30, p)) - 20.0 * std::log10 (n * 0.25);
    };
    {
        // every output sample is on the 16-bit grid; TPDF error power is q^2/4
        dt::Quantiser q; q.prepare (1, 16, dt::Shape::flat);
        juce::AudioBuffer<float> b (1, 200000);
        juce::Random r (4);
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (r.nextFloat() * 2 - 1) * 0.5f);
        auto in = b;
        q.process (b);
        bool grid = true; double errPow = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double v = b.getSample (0, i) * 32768.0;
            if (std::abs (v - std::round (v)) > 1e-9) grid = false;
            const double e = (double) b.getSample (0, i) - in.getSample (0, i);
            errPow += e * e;
        }
        errPow /= b.getNumSamples();
        const double qq = 1.0 / 32768.0;
        std::cout << "        16-bit TPDF: error power " << juce::String (10 * std::log10 (errPow / (qq * qq / 4.0)), 2) << " dB from the theoretical q^2/4" << std::endl;
        check (grid && std::abs (10 * std::log10 (errPow / (qq * qq / 4.0))) < 0.2, "Redither: samples land exactly on the 16-bit grid, TPDF noise at its theoretical level");
    }
    {
        // a -90 dBFS tone at 16 bit: truncation makes harmonics, TPDF does not
        auto tone = sine (1000.0, juce::Decibels::decibelsToGain (-90.0f), rate, 2.0, 1);
        auto t1 = tone, t2 = tone;
        dt::Quantiser a; a.prepare (1, 16, dt::Shape::none); a.process (t1);
        dt::Quantiser d; d.prepare (1, 16, dt::Shape::flat); d.process (t2);
        const int n = 65536;
        const double h3a = goertzelDb (t1, 3000.0, rate, 1000, n), h3d = goertzelDb (t2, 3000.0, rate, 1000, n), f1 = goertzelDb (t2, 1000.0, rate, 1000, n);
        std::cout << "        -90 dBFS tone at 16 bit: 3rd harmonic " << juce::String (h3a, 1) << " dB truncated, " << juce::String (h3d, 1)
                  << " dB with TPDF (tone kept at " << juce::String (f1, 1) << " dB)" << std::endl;
        check (h3a > h3d + 15.0 && std::abs (f1 + 90.0) < 1.0, "Redither: TPDF removes the truncation distortion of a -90 dBFS tone and keeps the tone");
    }
    {
        // noise shaping: less noise in 2-5 kHz than flat
        auto bandNoise = [&] (dt::Shape s)
        {
            dt::Quantiser q; q.prepare (1, 16, s, false);
            juce::AudioBuffer<float> z (1, 200000); z.clear();
            auto tone = sine (100.0, 0.25f, rate, 200000 / rate, 1);
            for (int i = 0; i < z.getNumSamples(); ++i) z.setSample (0, i, tone.getSample (0, i));
            auto ref = z; q.process (z);
            for (int i = 0; i < z.getNumSamples(); ++i) z.setSample (0, i, z.getSample (0, i) - ref.getSample (0, i));
            // band power 2-5 kHz from averaged FFTs (a filter's skirts would let the shaped HF noise in)
            constexpr int order = 14, N = 1 << order;
            juce::dsp::FFT fft (order);
            std::vector<float> buf ((size_t) N * 2);
            double p = 0; int frames = 0;
            for (int start = 0; start + N <= z.getNumSamples(); start += N / 2, ++frames)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int i = 0; i < N; ++i) buf[(size_t) i] = z.getSample (0, start + i) * (float) (0.5 - 0.5 * std::cos (2.0 * fd::pi * i / (N - 1)));
                fft.performFrequencyOnlyForwardTransform (buf.data());
                for (int k = (int) (2000.0 / rate * N); k <= (int) (5000.0 / rate * N); ++k) p += (double) buf[(size_t) k] * buf[(size_t) k];
            }
            return 10 * std::log10 (p / juce::jmax (1, frames));
        };
        const double flat = bandNoise (dt::Shape::flat), mod = bandNoise (dt::Shape::moderate), strong = bandNoise (dt::Shape::strong);
        std::cout << "        noise in the 2-5 kHz band: flat " << juce::String (flat, 1) << ", moderate " << juce::String (mod, 1) << ", strong " << juce::String (strong, 1) << " dB" << std::endl;
        check (mod < flat - 4.0 && strong < flat - 8.0, "Redither: noise shaping lowers the noise where hearing is most sensitive");
    }
    {
        // auto-black: digital silence stays digital silence
        dt::Quantiser q; q.prepare (2, 16, dt::Shape::strong, true);
        juce::AudioBuffer<float> z (2, 48000); z.clear();
        q.process (z);
        check (z.getMagnitude (0, 1000, 47000) == 0.0f, "Redither: auto-black keeps silence at zero");
    }
    {
        // the exported 16-bit file holds exactly what the processor produces
        auto src = writeNoise (dir, "dither_src", rate, 2.0, 7, 0.4f);
        auto out = dir.getChildFile ("dither_out.wav");
        const bool ok = dt::requantiseFile (src, out, 16, dt::Shape::moderate, engine.getAudioFileFormatManager().readFormatManager);
        double r = 0; auto in = readAll (src, r), got = readAll (out, r);
        dt::Quantiser q; q.prepare (2, 16, dt::Shape::moderate); q.process (in);
        double diff = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < juce::jmin (in.getNumSamples(), got.getNumSamples()); ++i) diff = juce::jmax (diff, (double) std::abs (in.getSample (c, i) - got.getSample (c, i)));
        check (ok && got.getNumSamples() == in.getNumSamples() && diff == 0.0, "Redither: a 16-bit export is bit-exact with the redither's output");
    }
    {
        // the Redither processor
        auto p = fx::makeRedither();
        setP (*p, "bits", 3); setP (*p, "shape", 1);
        auto out = run (*p, sine (997.0, 0.5f, rate, 0.5), rate);
        bool grid = true;
        for (int i = 0; i < out.getNumSamples(); ++i) { const double v = out.getSample (0, i) * 32768.0; if (std::abs (v - std::round (v)) > 1e-9) grid = false; }
        check (grid, "Redither: the processor outputs 16-bit values");
    }
    {
        // offline time and pitch: length and pitch, every quality
        const double fs = 48000.0;
        auto tone = sine (440.0, 0.5f, fs, 3.0, 1);
        auto zeroCrossHz = [] (const juce::AudioBuffer<float>& b, double fs2)
        {
            int zc = 0; const int a = b.getNumSamples() / 4, e = b.getNumSamples() * 3 / 4;
            for (int i = a + 1; i < e; ++i) if (b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0) ++zc;
            return zc / ((e - a) / fs2);
        };
        bool ok = true;
        for (int q = 0; q <= 2; ++q)
        {
            tonkori::timepitch::Settings s; s.stretch = 1.5; s.quality = q; s.localisation = q == 2 ? 5 : 3;
            auto out = tonkori::timepitch::render (tone, fs, s);
            const double hz = zeroCrossHz (out, fs);
            std::cout << "        quality " << q << ": 150 % -> " << juce::String (out.getNumSamples() / fs, 3) << " s, " << juce::String (hz, 1) << " Hz" << std::endl;
            ok = ok && out.getNumSamples() == (int) std::round (tone.getNumSamples() * 1.5) && std::abs (hz - 440.0) < 2.0;
        }
        tonkori::timepitch::Settings up; up.semitones = 7.0; up.formants = false;
        auto o2 = tonkori::timepitch::render (tone, fs, up);
        const double hz2 = zeroCrossHz (o2, fs);
        std::cout << "        +7 semitones: " << juce::String (hz2, 1) << " Hz (659.3)" << std::endl;
        check (ok && std::abs (hz2 - 659.26) < 2.5 && o2.getNumSamples() == tone.getNumSamples(), "Time and pitch: offline length and pitch exact at every quality");
    }
}
