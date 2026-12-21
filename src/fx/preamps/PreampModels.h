#pragma once

#include "PreampDsp.h"
#include <cstring>
#include <memory>
#include <string>

/*  The preamps of Build 70 (phase 1 of docs/PREAMPS.md): Boulder, Saul, Rupert and Front Range. Each is a chain of
    the stages in PreampDsp.h, set from what its maker published; where nothing is published, the value is a stated
    assumption (marked "assumed" below and listed in docs/PREAMPS.md). Signals here are volts: the input is the
    source's EMF, the output the unit's output terminals.

    Order rule: models are only ever added at the end of models() (a saved session keeps its model by its place). */

namespace tonkori::fx::preamps
{
    enum class Tier { circuit, reference, original };

    /** What feeds the input. Generic sources, none of them a particular product. */
    enum class Source { none = 0, flat150, flat200, dynamic, ribbon };

    /** The plug-in's controls as the units read them (after smoothing). */
    struct Controls
    {
        double gainDb = 40.0;      // as asked; each unit steps and limits it
        int source = (int) Source::flat150;
        bool pad = false, phantom = false, ribbon = false, lowZ = false, line = false, tap = false;
        double loadOhms = 8100.0;  // Front Range
        bool eqIn = false;
        double hfDb = 0.0, midDb = 0.0, lfDb = 0.0;
        int midFreq = 2, lfFreq = 1, hpf = 0;
        // Build 71: the same three as frequencies (Hz), and EQ in as an amount (0 out, 1 in), so the plug-in can glide
        // them instead of stepping: a filter whose coefficients jump while it rings makes a spike. Below 0: taken from
        // the steps above (midFreq, lfFreq, hpf, eqIn). A high-pass frequency of 0 is off.
        double midHz = -1.0, lfHz = -1.0, hpfHz = -1.0, eqAmount = -1.0;
        bool noise = false;
        bool gainFinal = false;    // the gain is already stepped (and smoothed) by the caller: use it as it is
    };

    /** A model's figures that the tests hold it to. */
    struct Published
    {
        double gainMin = 0, gainMax = 0, gainStep = 0;      // dB (step 0: continuous)
        double inputOhms = 0;
        double maxOutDbu = 0;                               // where 1 kHz reaches 1 % THD
        double einDbu = 0, einSourceOhms = 0, einBandwidth = 19980.0;
    };

    struct ModelInfo
    {
        const char* id;            // stable, saved
        const char* name;          // shown
        const char* family;        // shown
        const char* character;     // shown: one line
        const char* builtFrom;     // never shown: docs and tests only
        Tier tier;
        Published pub;
    };

    inline const std::vector<ModelInfo>& models()
    {
        static const std::vector<ModelInfo> list {
            { "boulder", "Boulder", "Transparent", "Transformerless, fully differential, current feedback", "Grace Design m801mk2",
              Tier::reference, { 18, 64, 2, 8100, 28, -130, 50, 21978 } },
            { "saul", "Saul", "American", "Iron in, discrete op-amp, iron out", "API 312",
              Tier::circuit, { 34, 69, 0, 1500, 31, -127.5, 150, 19980 } },
            { "rupert", "Rupert", "British", "Class A, iron in and out, 1970", "Neve 1073",
              Tier::circuit, { 20, 80, 5, 1200, 26, -125, 150, 21978 } },
            { "front-range", "Front Range", "Original", "Transformerless, two current-feedback stages, any load", "(original, in the Grace tradition)",
              Tier::original, { 14, 70, 1, 8100, 30, -133, 50, 19980 } },
        };
        return list;
    }

    inline int indexOf (const std::string& id)
    {
        for (size_t i = 0; i < models().size(); ++i) if (std::strcmp (id.c_str(), models()[i].id) == 0) return (int) i;
        return -1;
    }

    inline const char* sourceName (int s)
    {
        static const char* names[] { "None (as recorded)", "Flat, 150 ohm", "Flat, 200 ohm", "Dynamic mic", "Ribbon mic" };
        return names[std::clamp (s, 0, 4)];
    }

    /** Rupert's equalizer positions, as built. */
    inline const std::array<double, 6>& rupertMidFreqs() { static const std::array<double, 6> f { 360, 700, 1600, 3200, 4800, 7200 }; return f; }
    inline const std::array<double, 4>& rupertLowFreqs() { static const std::array<double, 4> f { 35, 60, 110, 220 }; return f; }
    inline const std::array<double, 5>& rupertHpfFreqs() { static const std::array<double, 5> f { 0, 50, 80, 160, 300 }; return f; }

    //==============================================================================
    /** The source's resistance and, for a mic model, how its impedance against the unit's input shapes the response
        beyond a plain resistance (Zin / (Zs + Zin) over Zin / (R0 + Zin)). Generic models: a dynamic capsule's
        impedance rises with frequency (300 ohm and 4.8 mH, assumed); a ribbon's peaks at its resonance (300 ohm plus a
        600 ohm peak at 40 Hz, Q 1.5, assumed). */
    struct SourceNetwork
    {
        double R0 = 150.0;
        Biquad excess;
        bool active = false;

        void configure (int source, double zin, double rate) noexcept
        {
            active = false;
            excess.identity();
            switch ((Source) source)
            {
                case Source::none:    R0 = 0.0; break;
                case Source::flat150: R0 = 150.0; break;
                case Source::flat200: R0 = 200.0; break;
                case Source::dynamic:
                {
                    R0 = 300.0;
                    const double Rt = R0 + zin, L = 4.8e-3;
                    excess.analog (Rt, 0, 0, Rt, L, 0, Rt / (2 * pi * L), rate);
                    active = true;
                    break;
                }
                case Source::ribbon:
                {
                    R0 = 300.0;
                    const double Rt = R0 + zin, Rr = 600.0, w0 = 2 * pi * 40.0, Q = 1.5;
                    excess.analog (Rt * Q, Rt / w0, Rt * Q / (w0 * w0), Rt * Q, (Rt + Rr) / w0, Rt * Q / (w0 * w0), 40.0, rate);
                    active = true;
                    break;
                }
            }
        }
        inline double process (double x) noexcept { return active ? excess.process (x) : x; }
        void reset() noexcept { excess.reset(); }
    };

    /** White noise at the running rate with a given density (V^2/Hz), or a given rms in a 20 kHz band. */
    struct NoiseSource
    {
        Noise rng;
        double sigma = 0.0;
        void setDensity (double v2PerHz, double rate) noexcept { sigma = std::sqrt (std::max (0.0, v2PerHz) * rate * 0.5); }
        void setBandRms (double rms, double rate) noexcept { setDensity (rms * rms / 19980.0, rate); }
        inline double next() noexcept { return sigma > 0.0 ? sigma * rng.gaussian() : 0.0; }
    };

    //==============================================================================
    /** A unit: its chain at the running (oversampled) rate. */
    class Unit
    {
    public:
        virtual ~Unit() = default;
        virtual void prepare (double rate, uint64_t seed) = 0;
        virtual void reset() = 0;
        /** Cheap and allocation-free: called every few milliseconds with smoothed controls. */
        virtual void configure (const Controls& c) = 0;
        /** In: the source's EMF (volts); out: the output (volts). In place. */
        virtual void process (double* v, int n) noexcept = 0;
        /** The gain the unit is set to (after its steps and limits), dB. */
        virtual double gainNow() const = 0;
        /** Up to four stages and how hard each is working (0 rest, 1 at its limit), for the window. */
        struct Stage { const char* name; double drive; };
        virtual int stages (std::array<Stage, 4>& out) const = 0;
        /** At the base rate (zero latency), the rails' clippers use antiderivative anti-aliasing. */
        void setAntiderivative (bool on) noexcept { adaa = on; }
        /** Becomes a copy of another unit of the same model and rate, its filter and transformer states included
            (Build 71: a circuit switch carries on from where the sound is). Allocation-free. */
        virtual void copyStateFrom (const Unit& other) noexcept = 0;

    protected:
        bool adaa = false;
        bool finalGain = false;
        double stepGain (double asked, const Published& p, double offset = 0.0) const
        {
            double g = std::clamp (asked, p.gainMin + offset, p.gainMax + offset);
            if (p.gainStep > 0 && ! finalGain) g = p.gainMin + offset + std::round ((g - p.gainMin - offset) / p.gainStep) * p.gainStep;
            return g;
        }
        void takeControls (const Controls& c) noexcept { finalGain = c.gainFinal; }
    };

    //==============================================================================
    /** Boulder: the Reference tier. Defined by its gain law, its input impedance, its two first-order corners (both
        fit the published -0.2 dB and -3 dB points exactly), a distortion set from the published THD+N (split evenly
        between second and third harmonic: assumed), its rails and its noise. */
    class Boulder final : public Unit
    {
    public:
        void copyStateFrom (const Unit& o) noexcept override { if (auto* u = dynamic_cast<const Boulder*> (&o)) *this = *u; }
        void prepare (double r, uint64_t seed) override { rate = r; nIn.rng.seed (seed); nOut.rng.seed (seed * 7 + 3); reset(); }
        void reset() override { src.reset(); hp.reset(); lp.reset(); kneeAa.reset(); }

        void configure (const Controls& c) override
        {
            takeControls (c);
            const auto& p = models()[0].pub;
            g = stepGain (c.gainDb, p, c.ribbon ? 10.0 : 0.0);
            zin = c.pad ? 1300.0 : c.ribbon ? 20000.0 : 8100.0;
            src.configure (c.source, zin, rate);
            divider = zin / (src.R0 + zin);
            padGain = c.pad ? dbToGain (-20.0) : 1.0;                  // assumed: -20 dB
            // corners: 3.2 Hz (ribbon mode bypasses the coupling capacitors: 1 Hz, assumed); 530 kHz at 20 dB to
            // 500 kHz at 40 dB, held beyond
            hp.highpass (c.ribbon ? 1.0 : 3.2, rate);
            const double fHi = std::clamp (530000.0 - (g - 20.0) * 1500.0, 500000.0, 530000.0);
            lp.lowpassMatched (fHi, rate);
            // distortion at +20 dBu out, as a fraction: 2.5e-6 at 20 dB, 4e-6 at 40 dB, 1e-5 at 60 dB (under the
            // published THD+N of 0.0004, 0.0008 and 0.007 %, with the noise added)
            const double t = std::clamp ((g - 20.0) / 20.0, 0.0, 2.0);
            const double thd = t <= 1.0 ? 2.5e-6 * std::pow (4.0e-6 / 2.5e-6, t) : 4.0e-6 * std::pow (1.0e-5 / 4.0e-6, t - 1.0);
            const double w = dBuPeak (20.0) / clip;
            a2 = 2.0 * (thd / std::sqrt (2.0)) / w;
            a3 = 4.0 * (thd / std::sqrt (2.0)) / (w * w);
            knee.set (clip * 1.02, clip * 0.92);
            kneeAa.k = knee;
            gl = dbToGain (g);
            noise = c.noise;
            // EIN -130 dBu at 60 dB, 50 ohm, 22 Hz to 22 kHz: 1.38 nV/rtHz; output floor -100 dBu (assumed, from the
            // published THD+N at 20 dB gain)
            nIn.setDensity (en * en, rate);
            nOut.setBandRms (dBuVolts * dbToGain (-100.0), rate);
        }

        void process (double* v, int n) noexcept override
        {
            for (int i = 0; i < n; ++i)
            {
                double x = src.process (v[i]) * divider;
                if (noise) x += nIn.next();
                x *= padGain * gl / clip;
                double y = clip * (x + a2 * x * x + a3 * x * x * x);
                y = adaa ? kneeAa.process (y) : knee.f (y);
                y = lp.process (hp.process (y));
                if (noise) y += nOut.next();
                v[i] = y;
                peak = std::max (peak * 0.99995, std::abs (y));
            }
        }

        double gainNow() const override { return g; }
        int stages (std::array<Stage, 4>& s) const override
        {
            s[0] = { "Input stage", peak / clip * 0.5 };
            s[1] = { "Output driver", peak / clip };
            return 2;
        }

        static constexpr double en = 1.38e-9;                      // V/rtHz, from the published EIN
        static constexpr double clip = 27.6;                       // +28 dBu, peak volts

    private:
        SourceNetwork src;
        OnePole hp, lp;
        Knee knee;
        KneeAdaa kneeAa;
        NoiseSource nIn, nOut;
        double rate = 384000, g = 40, gl = 100, zin = 8100, divider = 1, padGain = 1, a2 = 0, a3 = 0, peak = 0;
        bool noise = false;
    };

    //==============================================================================
    /** Saul: iron in (1:7), a discrete op-amp with a class AB output, iron out (1:3, or 1:1 on the 3:1 tap, about
        9.5 dB down). Gain continuous, +34 to +69 dB; -20 dB pad. Rails of a 500-series rack (+/-16 V). */
    class Saul final : public Unit
    {
    public:
        void copyStateFrom (const Unit& o) noexcept override { if (auto* u = dynamic_cast<const Saul*> (&o)) *this = *u; }
        void prepare (double r, uint64_t seed) override
        {
            rate = r; nIn.rng.seed (seed); nOut.rng.seed (seed * 7 + 3);
            Transformer::Core in;   in.n = 7.0;  in.Lm = 7.2;  in.fluxScale = 0.030; in.eta = 0.15; in.width = 0.35; in.winding = 50.0;
            Transformer::Core out;  out.n = 3.0; out.Lm = 3.0; out.fluxScale = 0.060; out.eta = 0.20; out.width = 0.35; out.winding = 22.0;
            xin.setCore (in); outCore = out; xout.setCore (out);
            resIn.analog (1, 0, 0, 1, 1.0 / (0.7 * 2 * pi * 120000.0), 1.0 / std::pow (2 * pi * 120000.0, 2), 120000.0, rate);
            resOut.analog (1, 0, 0, 1, 1.0 / (0.7 * 2 * pi * 100000.0), 1.0 / std::pow (2 * pi * 100000.0, 2), 100000.0, rate);
            reset();
        }
        void reset() override { src.reset(); xin.reset(); xout.reset(); resIn.reset(); resOut.reset(); amp.reset(); }

        void configure (const Controls& c) override
        {
            takeControls (c);
            const auto& p = models()[1].pub;
            g = stepGain (c.gainDb, p);
            src.configure (c.source, 1500.0, rate);
            padGain = c.pad ? dbToGain (-20.0) : 1.0;
            if (c.tap != tapNow)
            {
                tapNow = c.tap;
                auto o = outCore; o.n = c.tap ? 1.0 : 3.0;
                o.Lm = c.tap ? outCore.Lm / 9.0 : outCore.Lm;          // the 1:1 tap: a third of the turns
                o.fluxScale = c.tap ? outCore.fluxScale / 3.0 : outCore.fluxScale;
                xout.setCore (o);
            }
            xin.setCircuit (src.R0, 1500.0 * 49.0, rate);
            xout.setCircuit (2.0, loadOhms, rate);
            // the op-amp's gain: the rest, against the transformers' gain from the input terminals
            Transformer probeIn = xin; probeIn.setCircuit (0.0, 1500.0 * 49.0, rate);
            const double passive = gainToDb (probeIn.midGain()) + gainToDb (xout.midGain());
            const double ga = g - passive;            // Build 71: the pad's 20 dB is not made up (it was, so the pad did nothing)
            amp.set (dbToGain (ga), dbToGain (80.0), 0.8, 0.12, rail, 6.0e6, rate);
            noise = c.noise;
            nIn.setDensity (en * en, rate);
            nOut.setBandRms (dBuVolts * dbToGain (-95.0), rate);
        }

        void process (double* v, int n) noexcept override
        {
            for (int i = 0; i < n; ++i)
            {
                double x = src.process (v[i]);
                if (noise) x += nIn.next();
                x *= padGain;
                x = resIn.process (xin.process (x));
                double y = amp.process (x);
                y = resOut.process (xout.process (y));
                if (noise) y += nOut.next();
                v[i] = y;
            }
        }

        double gainNow() const override { return g; }
        int stages (std::array<Stage, 4>& s) const override
        {
            s[0] = { "Input transformer", xin.drive() };
            s[1] = { "Op-amp", amp.drive (rail) };
            s[2] = { "Output transformer", xout.drive() };
            return 3;
        }

        static constexpr double en = 1.69e-9;    // V/rtHz at the input, from EIN -127.5 dB (150 ohm, 20 Hz to 20 kHz)
        static constexpr double rail = 13.24;    // the op-amp's swing on +/-16 V (peak volts), set for +31 dBu
        static constexpr double loadOhms = 10000.0;

    private:
        SourceNetwork src;
        Transformer xin, xout;
        Transformer::Core outCore;
        Biquad resIn, resOut;
        OpAmp amp;
        NoiseSource nIn, nOut;
        double rate = 384000, g = 50, padGain = 1;
        bool noise = false, tapNow = false;
    };

    //==============================================================================
    /** Rupert: mic transformer (1:2, or 1:4 re-strapped for 300 ohm), the extra class A stage from +50 dB, the class A
        preamp, the 18 dB/octave high-pass, the equalizer, the class A output stage into the gapped output transformer
        (1:1.5), which carries the stage's standing current. Line input through its own step-down transformer. */
    class Rupert final : public Unit
    {
    public:
        void copyStateFrom (const Unit& o) noexcept override { if (auto* u = dynamic_cast<const Rupert*> (&o)) *this = *u; }
        void prepare (double r, uint64_t seed) override
        {
            rate = r; nIn.rng.seed (seed); nOut.rng.seed (seed * 7 + 3);
            micCore.n = 2.0; micCore.Lm = 6.0; micCore.fluxScale = 0.0102; micCore.eta = 0.10; micCore.width = 0.35; micCore.winding = 40.0;
            lineCore.n = 0.245; lineCore.Lm = 60.0; lineCore.fluxScale = 0.08; lineCore.eta = 0.10; lineCore.width = 0.35; lineCore.winding = 200.0;
            Transformer::Core oc; oc.n = 1.5; oc.Lm = 2.0; oc.fluxScale = 0.10; oc.eta = 0.05; oc.width = 0.3; oc.dc = 0.20; oc.winding = 10.0;
            xout.setCore (oc);
            xin.setCore (micCore);
            resIn.analog (1, 0, 0, 1, 1.0 / (0.7 * 2 * pi * 150000.0), 1.0 / std::pow (2 * pi * 150000.0, 2), 150000.0, rate);
            resOut.analog (1, 0, 0, 1, 1.0 / (0.7071 * 2 * pi * 41000.0), 1.0 / std::pow (2 * pi * 41000.0, 2), 41000.0, rate);
            coupling.highpass (3.0, rate);
            reset();
        }
        void reset() override
        {
            src.reset(); xin.reset(); xout.reset(); resIn.reset(); resOut.reset(); coupling.reset();
            ba284.reset(); pre.reset(); out.reset(); hpA.reset(); hpB.reset(); lfB.reset(); midB.reset(); hfB.reset();
        }

        void configure (const Controls& c) override
        {
            takeControls (c);
            line = c.line;
            const Published p = line ? Published { -10, 20, 5 } : models()[2].pub;
            g = stepGain (c.gainDb, p);
            // the input transformer, strapped as switched
            auto core = line ? lineCore : micCore;
            if (! line && c.lowZ) { core.n = 4.0; core.Lm = micCore.Lm / 4.0; core.fluxScale = micCore.fluxScale / 2.0; }
            const double zin = line ? 10000.0 : c.lowZ ? 300.0 : 1200.0;
            if (core.n != xin.coreData().n || core.Lm != xin.coreData().Lm) xin.setCore (core);
            const double secLoad = line ? 10000.0 * core.n * core.n : 4800.0;
            src.configure (c.source, zin, rate);
            xin.setCircuit (src.R0, secLoad, rate);
            xout.setCircuit (5.0, loadOhms, rate);
            Transformer probe = xin; probe.setCircuit (0.0, secLoad, rate);
            const double passive = gainToDb (probe.midGain()) + gainToDb (xout.midGain());
            // the gain law: the extra stage (+25 dB, assumed) from +50 dB; the output stage +10 dB (assumed); the
            // preamp stage the rest
            use284 = ! line && g >= 47.5;
            const double outDb = 10.0;
            double preDb = g - passive - outDb - (use284 ? 25.0 : 0.0);
            preAtten = preDb < 0.0 ? dbToGain (preDb) : 1.0;
            preDb = std::max (0.0, preDb);
            ba284.set (dbToGain (25.0), dbToGain (62.0), 6.0, 9.0, false);
            pre.set (dbToGain (preDb), dbToGain (70.0), 5.0, 9.0, true);
            out.set (dbToGain (outDb), dbToGain (64.0), 14.8, 21.0, false);
            // high-pass, 18 dB/octave (third-order Butterworth)
            const double fh = c.hpfHz >= 0.0 ? c.hpfHz : rupertHpfFreqs()[(size_t) std::clamp (c.hpf, 0, 4)];
            const bool hpWas = hpOn;
            hpOn = fh > 0.0;
            if (hpOn)
            {
                // s^2 / (s^2 + w s + w^2) times s / (s + w), written over w^2 (analog() takes the polynomials as
                // given). Build 71: the numerator was not divided by w^2 and the first-order part had its arguments
                // swapped, which together gave the passband a gain of w (+50 dB at the 50 Hz setting)
                const double w = 2 * pi * fh;
                hpA.analog (0, 0, 1.0 / (w * w), 1, 1.0 / w, 1.0 / (w * w), fh, rate);
                hpB.highpass (fh, rate);
                if (! hpWas) { hpA.reset(); hpB.reset(); }
            }
            const double eqAmt = c.eqAmount >= 0.0 ? std::clamp (c.eqAmount, 0.0, 1.0) : (c.eqIn ? 1.0 : 0.0);
            const bool eqWas = eq;
            eq = eqAmt > 0.0;
            if (eq && ! eqWas) { lfB.reset(); midB.reset(); hfB.reset(); }
            if (eq)
            {
                // high shelf at 12 kHz (first order), mid bell (Q widening with gain), low shelf (second order,
                // a little resonant): the shapes are the circuit types'; to be checked against the published curves
                const double A = dbToGain (c.hfDb * eqAmt), w = 2 * pi * 12000.0;
                hfB.analog (w * std::sqrt (A), A, 0, w * std::sqrt (A), 1, 0, 12000.0, rate);
                const double fm = c.midHz > 0.0 ? c.midHz : rupertMidFreqs()[(size_t) std::clamp (c.midFreq, 0, 5)];
                const double midDb = c.midDb * eqAmt;
                const double Am = dbToGain (midDb * 0.5), Q = 0.6 + 0.05 * std::abs (midDb), wm = 2 * pi * fm;
                midB.analog (1, Am / (Q * wm), 1 / (wm * wm), 1, 1 / (Am * Q * wm), 1 / (wm * wm), fm, rate);
                const double fl = c.lfHz > 0.0 ? c.lfHz : rupertLowFreqs()[(size_t) std::clamp (c.lfFreq, 0, 3)];
                const double Al = dbToGain (c.lfDb * eqAmt * 0.5), Ql = 0.9, wl = 2 * pi * fl;
                // A (s^2 + (sqrt A / Q) s + A) / (A s^2 + (sqrt A / Q) s + 1), s normalised by wl
                lfB.analog (Al * Al, Al * std::sqrt (Al) / (Ql * wl), Al / (wl * wl), 1, std::sqrt (Al) / (Ql * wl), Al / (wl * wl), fl, rate);
            }
            noise = c.noise;
            nIn.setDensity (en * en, rate);
            nOut.setBandRms (dBuVolts * dbToGain (-84.0), rate);
        }

        void process (double* v, int n) noexcept override
        {
            for (int i = 0; i < n; ++i)
            {
                double x = src.process (v[i]);
                if (noise) x += nIn.next();
                x = resIn.process (xin.process (x));
                if (use284) x = ba284.process (x);
                x = pre.process (x * preAtten);
                x = coupling.process (x);
                if (hpOn) x = hpB.process (hpA.process (x));
                if (eq) x = hfB.process (midB.process (lfB.process (x)));
                x = out.process (x);
                x = resOut.process (xout.process (x));
                if (noise) x += nOut.next();
                v[i] = x;
            }
        }

        double gainNow() const override { return g; }
        int stages (std::array<Stage, 4>& s) const override
        {
            s[0] = { "Input transformer", xin.drive() };
            s[1] = { use284 ? "First two stages" : "Preamp stage", std::max (ba284.drive(), pre.drive()) };
            s[2] = { "Output stage", out.drive() };
            s[3] = { "Output transformer", xout.drive() };
            return 4;
        }

        static constexpr double en = 2.48e-9;      // V/rtHz, from EIN -125 dBu at 60 dB (150 ohm assumed, 22 Hz to 22 kHz)
        static constexpr double loadOhms = 10000.0;

    private:
        SourceNetwork src;
        Transformer xin, xout;
        Transformer::Core micCore, lineCore;
        Biquad resIn, resOut, hpA, lfB, midB, hfB;
        OnePole hpB, coupling;
        ClassA ba284, pre, out;
        NoiseSource nIn, nOut;
        double rate = 384000, g = 40, preAtten = 1;
        bool line = false, use284 = false, hpOn = false, eq = false, noise = false;
    };

    //==============================================================================
    /** Front Range: the original. Transformerless and fully differential; the load is a control (1.2 to 40 k ohm); the
        phantom-blocking capacitors (47 uF polypropylene each leg) are in circuit only with phantom on; DC servos at
        0.15 Hz; stage A takes up to 40 dB, stage B the rest; a constant-load pad; rails for +30 dBu. Its figures are
        design targets. */
    class FrontRange final : public Unit
    {
    public:
        void copyStateFrom (const Unit& o) noexcept override { if (auto* u = dynamic_cast<const FrontRange*> (&o)) *this = *u; }
        void prepare (double r, uint64_t seed) override { rate = r; nIn.rng.seed (seed); nOut.rng.seed (seed * 7 + 3); servo.highpass (0.15, rate); lp.lowpassMatched (1.0e6, rate); reset(); }
        void reset() override { src.reset(); cap.reset(); servo.reset(); lp.reset(); kneeAa.reset(); }

        void configure (const Controls& c) override
        {
            takeControls (c);
            const auto& p = models()[3].pub;
            g = stepGain (c.gainDb, p, c.ribbon ? 10.0 : 0.0);
            load = c.ribbon ? 20000.0 : std::clamp (c.loadOhms, 1200.0, 40000.0);
            src.configure (c.source, load, rate);
            divider = load / (src.R0 + load);
            padGain = c.pad ? dbToGain (-20.0) : 1.0;
            capsIn = c.phantom && ! c.ribbon;
            if (capsIn) cap.highpass (1.0 / (2 * pi * 23.5e-6 * (src.R0 + load)), rate);
            const double ga = std::min (g, 40.0), gb = g - ga;
            gA = dbToGain (ga); gB = dbToGain (gb);
            knee.set (clip * 1.02, clip * 0.92);
            kneeAa.k = knee;
            // harmonic distortion alone 0.00015 % at +20 dBu out (target 0.0002 % or less), second and third alike
            const double w = dBuPeak (20.0) / clip, thd = 1.5e-6;
            a2 = 2.0 * (thd / std::sqrt (2.0)) / w;
            a3 = 4.0 * (thd / std::sqrt (2.0)) / (w * w);
            noise = c.noise;
            nIn.setDensity (en * en, rate);
            nOut.setBandRms (dBuVolts * dbToGain (-110.0), rate);
        }

        void process (double* v, int n) noexcept override
        {
            for (int i = 0; i < n; ++i)
            {
                double x = src.process (v[i]) * divider * padGain;
                if (capsIn) x = cap.process (x);
                if (noise) x += nIn.next();
                x = (x * gA * gB) / clip;
                double y = clip * (x + a2 * x * x + a3 * x * x * x);
                y = adaa ? kneeAa.process (y) : knee.f (y);
                y = lp.process (servo.process (y));
                if (noise) y += nOut.next();
                v[i] = y;
                peak = std::max (peak * 0.99995, std::abs (y));
            }
        }

        double gainNow() const override { return g; }
        int stages (std::array<Stage, 4>& s) const override
        {
            const double share = gB > 1.0 ? 1.0 : 0.6;
            s[0] = { "Stage A", peak / clip * share / std::max (1.0, gB) };
            s[1] = { "Stage B", peak / clip * (gB > 1.0 ? 1.0 : 0.0) };
            s[2] = { "Output driver", peak / clip };
            return 3;
        }

        static constexpr double en = 0.822e-9;     // V/rtHz: EIN -133 dBu at 50 ohm, 20 Hz to 20 kHz
        static constexpr double clip = 34.64;      // +30 dBu, peak volts

    private:
        SourceNetwork src;
        OnePole cap, servo, lp;
        Knee knee;
        KneeAdaa kneeAa;
        NoiseSource nIn, nOut;
        double rate = 384000, g = 40, load = 8100, divider = 1, padGain = 1, gA = 1, gB = 1, a2 = 0, a3 = 0, peak = 0;
        bool capsIn = false, noise = false;
    };

    /** The gain a model is set to for the controls (its range, its steps, the ribbon and pad offsets). */
    inline double steppedGain (int model, const Controls& c)
    {
        const auto& m = models()[(size_t) std::clamp (model, 0, (int) models().size() - 1)];
        Published p = m.pub;
        double offset = 0.0;
        auto is = [&m] (const char* id) { return std::strcmp (m.id, id) == 0; };
        if (is ("boulder") || is ("front-range")) offset = c.ribbon ? 10.0 : 0.0;
        if (is ("rupert") && c.line) p = Published { -10, 20, 5 };
        double g = std::clamp (c.gainDb, p.gainMin + offset, p.gainMax + offset);
        if (p.gainStep > 0) g = p.gainMin + offset + std::round ((g - p.gainMin - offset) / p.gainStep) * p.gainStep;
        return g;
    }

    /** Which controls a model has (the rest are dimmed in the window and ignored by the model). Build 71: 48 V is
        a control only where it changes the circuit (Front Range's blocking capacitors), and the equalizer's knobs
        are live only while EQ in is on. */
    inline bool modelHas (int model, const std::string& id)
    {
        const std::string m = models()[(size_t) std::clamp (model, 0, (int) models().size() - 1)].id;
        auto starts = [&id] (const char* p) { return id.rfind (p, 0) == 0; };
        if (id == "lowZ" || id == "line" || starts ("eq") || id == "hf" || id == "mid" || id == "midFreq"
            || id == "lf" || id == "lfFreq" || id == "hpf") return m == "rupert";
        if (id == "tap") return m == "saul";
        if (id == "load") return m == "front-range";
        if (id == "phantom") return m == "front-range";
        if (id == "ribbon") return m == "boulder" || m == "front-range";
        if (id == "pad") return m != "rupert";
        return true;
    }
    inline bool controlLive (int model, bool eqIn, const std::string& id)
    {
        if (! modelHas (model, id)) return false;
        if (id == "hf" || id == "mid" || id == "midFreq" || id == "lf" || id == "lfFreq") return eqIn;
        return true;
    }

    inline std::unique_ptr<Unit> makeUnit (int model)
    {
        switch (model)
        {
            case 0: return std::make_unique<Boulder>();
            case 1: return std::make_unique<Saul>();
            case 2: return std::make_unique<Rupert>();
            default: return std::make_unique<FrontRange>();
        }
    }

    //==============================================================================
    /** One channel: level conversion, oversampling and the unit, with every model and mode built at prepare so a change
        is a switch on the audio thread (no allocation), crossfaded over 10 ms from the old path to the new. */
    class Channel
    {
    public:
        struct Setup { double rate = 48000; int maxBlock = 512; Phase phase = Phase::linear; bool offline = false; uint64_t seed = 1; };

        /** How many 2x stages a rate gets: at least 352.8 kHz inside live, twice that when rendering. */
        static int stagesFor (double rate, bool offline)
        {
            int s = 0;
            while (rate * (1 << s) < 352800.0 - 1.0 && s < 3) ++s;
            return std::min (4, s + (offline ? 1 : 0));
        }
        /** The latency reported: in linear phase the same live and rendering. */
        static int latencyFor (double rate, Phase ph)
        {
            if (ph == Phase::zeroLatency) return 0;
            if (ph == Phase::minimum) return (int) std::lround (Oversampler::minimumLatency (stagesFor (rate, false)));
            const double a = Oversampler::linearLatencyExact (stagesFor (rate, false));
            const double b = Oversampler::linearLatencyExact (stagesFor (rate, true));
            return (int) std::ceil (std::max (a, b) - 1.0e-9);
        }

        void prepare (const Setup& s, int model)
        {
            setup = s;
            const int nm = (int) models().size();
            for (int slot = 0; slot < 2; ++slot)
            {
                for (int ph = 0; ph < 3; ++ph)
                    paths[slot].os[ph].prepare (stagesFor (s.rate, s.offline), (Phase) ph, s.maxBlock, latencyFor (s.rate, (Phase) ph));
                paths[slot].fast.clear(); paths[slot].base.clear();
                for (int m = 0; m < nm; ++m)
                {
                    paths[slot].fast.push_back (makeUnit (m));
                    paths[slot].fast.back()->prepare (s.rate * paths[slot].os[0].factor(), s.seed + (uint64_t) (31 * m + 7 * slot));
                    paths[slot].base.push_back (makeUnit (m));
                    paths[slot].base.back()->prepare (s.rate, s.seed + (uint64_t) (31 * m + 7 * slot + 3));
                    paths[slot].base.back()->setAntiderivative (true);
                }
            }
            scratch.assign ((size_t) s.maxBlock, 0.0);
            cur = 0;
            sel[0] = { std::clamp (model, 0, nm - 1), s.phase };
            sel[1] = sel[0];
            wanted = sel[0];
            fadeLeft = 0;
            fadeLength = std::max (1, (int) (s.rate * 0.01));
            warmLength = std::max (1, (int) (s.rate * 0.02));
            reset();
        }

        void reset()
        {
            for (auto& p : paths)
            {
                for (auto& o : p.os) o.reset();
                for (auto& u : p.fast) u->reset();
                for (auto& u : p.base) u->reset();
            }
            fadeLeft = 0;
            warmLeft = 0;
            primed = false;
        }

        /** Picks the model and mode. A change starts a transition (Build 71: see configure()). */
        void select (int model, Phase ph) noexcept
        {
            wanted = { std::clamp (model, 0, (int) models().size() - 1), ph };
        }

        /** Build 71: every change that would otherwise jump (a model, an oversampling mode, a circuit switch, a stepped
            frequency or the high-pass) is a transition. The second path takes the new setting, starting as a copy of the
            first (the same model and mode: filters, transformers and oversampler carry on) or from rest (another model),
            rings out its change for 20 ms while the first still plays, then takes over in a 10 ms crossfade. The first
            path keeps exactly the setting it had until it has faded out. One transition at a time; a change asked for
            meanwhile starts when it ends. */
        static uint32_t circuitKey (const Controls& c) noexcept
        {
            return (uint32_t) std::clamp (c.source, 0, 7) | (c.pad ? 8u : 0u) | (c.phantom ? 16u : 0u) | (c.ribbon ? 32u : 0u)
                 | (c.lowZ ? 64u : 0u) | (c.line ? 128u : 0u) | (c.tap ? 256u : 0u)
                 | ((uint32_t) std::clamp (c.midFreq, 0, 7) << 9) | ((uint32_t) std::clamp (c.lfFreq, 0, 7) << 12) | ((uint32_t) std::clamp (c.hpf, 0, 7) << 15);
        }

        void configure (const Controls& c, double calDbu, double recordedAtDb)
        {
            const uint32_t key = circuitKey (c);
            if (! primed) { primed = true; keyNow = key; frozen = c; }
            const bool idle = warmLeft == 0 && fadeLeft == 0;
            if (idle && (key != keyNow || wanted.model != sel[cur].model || wanted.phase != sel[cur].phase))
            {
                const int next = 1 - cur;
                const bool same = wanted.model == sel[cur].model && wanted.phase == sel[cur].phase;
                sel[next] = wanted;
                if (same)
                {
                    paths[next].os[(int) wanted.phase].copyStateFrom (paths[cur].os[(int) wanted.phase]);
                    unitOf (next).copyStateFrom (unitOf (cur));
                }
                else
                {
                    paths[next].os[(int) wanted.phase].reset();
                    unitOf (next).reset();
                }
                frozen = controls;                                          // the first path stays as it was
                warming = next;
                warmLeft = warmLength;
                keyNow = key;
            }
            controls = c;
            if (warmLeft > 0) unitOf (warming).configure (c);              // the first path is left as it was
            else unitOf (cur).configure (c);                                // (and while it fades out, too)
            voltsFs = dBuVolts * std::sqrt (2.0) * dbToGain (calDbu);
            inScale = voltsFs / dbToGain (recordedAtDb);
        }

        /** In place, n <= maxBlock base-rate samples (full scale 1.0). */
        void process (double* io, int n) noexcept
        {
            for (int i = 0; i < n; ++i) io[i] *= inScale;
            if (warmLeft > 0)
            {
                std::copy (io, io + n, scratch.data());
                run (cur, io, n);
                run (warming, scratch.data(), n);
                warmLeft = std::max (0, warmLeft - n);
                if (warmLeft == 0) { cur = warming; fadeLeft = fadeLength; }
            }
            else
            {
                if (fadeLeft > 0) std::copy (io, io + n, scratch.data());
                run (cur, io, n);
                if (fadeLeft > 0)
                {
                    run (1 - cur, scratch.data(), n);
                    for (int i = 0; i < n; ++i)
                    {
                        const double t = fadeLeft > 0 ? (double) fadeLeft / fadeLength : 0.0;      // the old path's share
                        io[i] = io[i] * (1.0 - t) + scratch[(size_t) i] * t;
                        if (fadeLeft > 0) --fadeLeft;
                    }
                }
            }
            const double k = 1.0 / voltsFs;
            for (int i = 0; i < n; ++i) io[i] *= k;
        }

        int latency() const noexcept { return paths[cur].os[(int) sel[cur].phase].latency(); }
        int factor() const noexcept { return paths[cur].os[(int) sel[cur].phase].factor(); }
        Unit& model() noexcept { return unitOf (cur); }
        const Unit& model() const noexcept { return const_cast<Channel*> (this)->unitOf (cur); }
        int modelIndexNow() const noexcept { return sel[cur].model; }
        double fullScaleVolts() const noexcept { return voltsFs; }

    private:
        struct Path
        {
            std::array<Oversampler, 3> os;
            std::vector<std::unique_ptr<Unit>> fast, base;      // per model: at the oversampled rate, at the base rate
        };
        struct Selection { int model = 0; Phase phase = Phase::linear; };

        Unit& unitOf (int slot) noexcept
        {
            const auto& s = sel[slot];
            return s.phase == Phase::zeroLatency ? *paths[slot].base[(size_t) s.model] : *paths[slot].fast[(size_t) s.model];
        }

        void run (int slot, double* io, int n) noexcept
        {
            auto& o = paths[slot].os[(int) sel[slot].phase];
            auto& u = unitOf (slot);
            if (o.factor() == 1) u.process (io, n);
            else
            {
                double* v = o.up (io, n);
                u.process (v, n * o.factor());
                o.down (io, n);
            }
        }

        Setup setup;
        std::array<Path, 2> paths;
        std::array<Selection, 2> sel;
        std::vector<double> scratch;
        Controls controls, frozen;
        Selection wanted;
        int cur = 0, fadeLeft = 0, fadeLength = 480, warmLeft = 0, warmLength = 960, warming = 1;
        uint32_t keyNow = 0;
        bool primed = false;
        double voltsFs = 1, inScale = 1;
    };
}
