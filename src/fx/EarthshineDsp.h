#pragma once
/*  Earthshine (Tonkori Miniatures, Build 64): how far away the sound is, from 1 m to the Moon, on one control.
    The DSP, in 64-bit float throughout, with no JUCE.

    The path the sound takes changes with the distance, and so does what it does to the sound:
    - Air, 1 m to about 1 km. The sound arrives (d - 1 m) / 343.2 m/s late (the speed of sound at 20 °C; distances
      count from 1 m, so 1 m is the input itself, bit for bit). The air takes the top end by ISO 9613-1 (the pure-tone
      attenuation of RoomSim.h, at 20 °C, one atmosphere and the humidity Weather gives: 50 % at zero, 20 % at full),
      through a linear-phase filter designed from that curve for the distance (frequency sampling, 257 taps at
      48 kHz, a 10 % Tukey taper; within 0.05 dB of the standard from 125 Hz to 4 kHz at 1 km), its delay taken out of
      the propagation delay so the arrival time stays exact. Weather also stirs the air: turbulence that moves the
      arrival and the level a little, in proportion to the distance.
    - A telephone line, about 1 to 100 km. The voice band of 300 to 3,400 Hz (-3 dB points), sampled at 8 kHz and
      coded in 8 bits with G.711's mu-law (mu = 255, the continuous law), then reconstructed. The line delays by its
      length over 2e8 m/s, plus its own 1 ms (the 8 kHz filters).
    - Shortwave, about 100 to 10,000 km. An AM channel of 150 to 4,500 Hz arriving by two paths off the ionosphere
      (hops off a layer 250 km up): the second path's extra delay drifts between 0.3 and 1.8 ms, which sweeps a comb
      through the sound, and each path fades by its own slow random amplitude (Rayleigh-like, about 0.3 Hz). Static,
      crackle and hiss, only when Weather is above zero.
    - Space, about 10,000 km to the Moon, 384,400 km: a narrow channel of 300 to 2,400 Hz at the speed of light
      (1.2822 s to the Moon), fluttering as a signal reflected off the turning Moon does (amplitude flutter about
      12 Hz wide and a little Doppler spread). At the Moon the reply comes back 2.5644 s later.
    Each path sounds alone up to its boundary (1 km, 100 km, 10,000 km) and hands over to the next, equal power, over
    the following quarter of a decade (to 1.74 km, 174 km, 17,400 km).

    Return is the echo from the far end: what arrived, sent back over the same path (twice the delay, the path's
    filtering twice). Call, held, is the far end answering: the echo comes back again and again (0.7 each round trip),
    and stops within 20 ms of letting go. Level follows distance (under the lid) makes the air's spreading audible:
    1/d from 1 m, 60 dB down at 1 km; the electrical paths carry the level they are given.

    Where it stops being a simulation: the line is the channel's band and coding, not a network; shortwave's two paths
    stand for many; the Moon's channel is a filter and a flutter, not a radio. */

#include "MiniatureCore.h"
#include "RoomSim.h"

namespace tonkori::fx::earthshine
{
    using namespace tonkori::fx::mini;

    constexpr double soundSpeed = 343.2;            // m/s at 20 °C
    constexpr double light = 299792458.0;           // m/s
    constexpr double lineSpeed = 2.0e8;             // m/s, a signal in a cable or a fibre
    constexpr double moon = 384.4e6;                // m, the Moon's mean distance
    constexpr double minD = 1.0, maxD = moon;
    constexpr double airEnd = 1000.0, lineEnd = 1.0e5, radioEnd = 1.0e7;   // where each path hands over
    constexpr double blend = 0.12;                  // half the width of a hand-over, in decades (it spans 0.24 above the boundary)
    constexpr double layerHeight = 250.0e3;         // m, the ionospheric layer shortwave reflects from
    constexpr double humidityAt (double weather) { return 50.0 - 30.0 * weather; }
    inline double airCapMetres() { return airEnd * std::pow (10.0, 2.0 * blend); }    // beyond this (1,738 m) the air path is silent
    inline double airDelayCap() { return (airCapMetres() - 1.0) / soundSpeed; }

    /** The control's position (0 to 1) to a distance and back: logarithmic, exact at both ends. */
    inline double distanceAt (double pos)
    {
        if (pos <= 0.0) return minD;
        if (pos >= 1.0) return maxD;
        return std::exp (std::log (minD) + pos * (std::log (maxD) - std::log (minD)));
    }
    inline double positionOf (double d)
    {
        if (d <= minD) return 0.0;
        if (d >= maxD) return 1.0;
        return (std::log (d) - std::log (minD)) / (std::log (maxD) - std::log (minD));
    }

    /** How much each path sounds at a distance: air, line, shortwave, space (equal power across a hand-over). */
    inline std::array<double, 4> weightsAt (double d)
    {
        const double ld = std::log10 (std::max (d, 1.0));
        auto edge = [&] (double at)          // 0 below the hand-over, 1 above, equal-power between
        {
            const double t = (ld - std::log10 (at)) / (2.0 * blend);       // the hand-over starts at the boundary
            return std::clamp (t, 0.0, 1.0);
        };
        double a0, a1, b0, b1, c0, c1;
        equalPower (edge (airEnd), a0, a1);
        equalPower (edge (lineEnd), b0, b1);
        equalPower (edge (radioEnd), c0, c1);
        return { a0, a1 * b0, b1 * c0, c1 };
    }

    /** One-way delay of each path at a distance, in seconds. */
    inline double airDelay (double d)   { return std::min (std::max (d - 1.0, 0.0), airCapMetres() - 1.0) / soundSpeed; }
    inline double lineDelay (double d)  { return d / lineSpeed; }
    inline double radioPath (double d)
    {
        const int hops = std::max (1, (int) std::ceil (d / 4.0e6));
        const double leg = 0.5 * d / hops;
        return 2.0 * hops * std::sqrt (leg * leg + layerHeight * layerHeight);
    }
    inline double radioDelay (double d) { return radioPath (d) / light; }
    inline double spaceDelay (double d) { return d / light; }

    /** mu-law, mu = 255, coded in 8 bits (sign and 7 bits of the companded magnitude), and decoded. */
    inline double muLaw8 (double x)
    {
        constexpr double mu = 255.0;
        const double m = std::min (std::abs (x), 1.0);
        const double y = std::log1p (mu * m) / std::log1p (mu);
        const double q = std::round (y * 127.0) / 127.0;
        const double back = (std::pow (1.0 + mu, q) - 1.0) / mu;
        return x < 0.0 ? -back : back;
    }

    //==============================================================================
    /** The air's absorption over a path, as a linear-phase FIR designed for the distance (see the header). One design
        serves every stream (both channels, there and back); each stream keeps its own history. */
    struct AirDesign
    {
        int taps = 257, half = 128;
        std::vector<double> cosTab, alphaDb, H, h, hOld;
        double rateNow = 48000.0;

        void prepare (double rate)
        {
            rateNow = rate;
            taps = (rate > 60000.0 ? 512 : 256) + 1;
            half = taps / 2;
            cosTab.resize ((size_t) taps);
            for (int m = 0; m < taps; ++m) cosTab[(size_t) m] = std::cos (twoPi * m / taps);
            alphaDb.assign ((size_t) half + 1, 0.0);
            H.assign ((size_t) half + 1, 1.0);
            h.assign ((size_t) taps, 0.0);
            hOld.assign ((size_t) taps, 0.0);
            h[(size_t) half] = hOld[(size_t) half] = 1.0;
        }
        /** The air's attenuation in dB per metre at each design frequency, for a humidity. */
        void setAir (double rh)
        {
            for (int k = 0; k <= half; ++k) alphaDb[(size_t) k] = room::airDbPerMetre (k * rateNow / taps, 20.0, rh);
        }
        /** Designs the filter for a path of `metres`, keeping the previous design for a crossfade. */
        void design (double metres)
        {
            hOld.swap (h);
            int top = half;
            for (int k = 1; k <= half; ++k)
            {
                H[(size_t) k] = std::pow (10.0, -alphaDb[(size_t) k] * metres / 20.0);
                if (H[(size_t) k] < 1e-9) { top = k - 1; break; }      // the rest is more than 180 dB down
            }
            for (int n = 0; n < taps; ++n)
            {
                double s = 1.0;                                            // H0: nothing taken at 0 Hz
                const int m = n - half;
                int idx = 0;
                const int step = ((m % taps) + taps) % taps;
                for (int k = 1; k <= top; ++k)
                {
                    idx += step; if (idx >= taps) idx -= taps;
                    s += 2.0 * H[(size_t) k] * cosTab[(size_t) idx];
                }
                const double x = (double) n / (taps - 1);
                const double w = x < 0.1 ? 0.5 - 0.5 * std::cos (pi * x / 0.1) : (x > 0.9 ? 0.5 - 0.5 * std::cos (pi * (1.0 - x) / 0.1) : 1.0);
                h[(size_t) n] = s / taps * w;
            }
        }
    };

    /** One stream's history for the air filter. */
    struct AirStream
    {
        std::vector<double> hist;
        int pos = 0, taps = 257;
        void prepare (int t) { taps = t; hist.assign ((size_t) taps * 2, 0.0); pos = 0; }
        void reset() { std::fill (hist.begin(), hist.end(), 0.0); pos = 0; }
        inline void push (double x) noexcept
        {
            pos = pos == 0 ? taps - 1 : pos - 1;
            hist[(size_t) pos] = hist[(size_t) (pos + taps)] = x;
        }
        inline double out (const std::vector<double>& c) const noexcept
        {
            const double* p = hist.data() + pos;
            double s = 0.0;
            for (int i = 0; i < taps; ++i) s += c[(size_t) i] * p[i];
            return s;
        }
    };

    /** A read `d` samples back that is safe for any d >= 0 (linear inside the newest sample, Hermite beyond). */
    inline double readBack (const DelayRing& r, double d) noexcept
    {
        if (d <= 0.0) return r.tap (0);
        if (d < 1.0) { const double a = r.tap (0), b = r.tap (1); return a + d * (b - a); }
        return r.read (d);
    }

    /** The telephone line: anti-alias filter, 8 kHz sampling, mu-law, reconstruction, the voice band. */
    struct Line
    {
        std::array<Biquad, 2> aa, lp;
        Biquad hp;
        double ratio = 8000.0 / 48000.0, ph = 0.0;
        std::array<double, 4> host {};
        std::array<double, 32> lo {};       // the 8 kHz samples, newest first
        int loCount = 0;
        std::vector<double> kernel;          // windowed sinc over [-8, 8], 4096 points
        static constexpr int kTaps = 16, kPoints = 4096;
        double lowEdge = 300.0, highEdge = 3400.0, rate = 48000.0;

        void prepare (double r)
        {
            rate = r;
            ratio = 8000.0 / r;
            kernel.resize (kPoints + 1);
            for (int i = 0; i <= kPoints; ++i)
            {
                const double x = -8.0 + 16.0 * i / kPoints;
                const double c = 0.92;                                  // cutoff, as a fraction of 4 kHz
                const double s = std::abs (x) < 1e-12 ? c : std::sin (pi * c * x) / (pi * x);
                const double u = x / 8.0;
                const double beta = 7.0;
                auto i0 = [] (double v) { double sum = 1.0, term = 1.0; for (int k = 1; k < 40; ++k) { term *= (v / (2.0 * k)) * (v / (2.0 * k)); sum += term; } return sum; };
                kernel[(size_t) i] = s * i0 (beta * std::sqrt (std::max (0.0, 1.0 - u * u))) / i0 (beta);
            }
            setEdges (300.0, 3400.0);
            reset();
        }
        void setEdges (double low, double high)
        {
            lowEdge = low; highEdge = high;
            // two 4th-order Butterworths at the same corner: together -3 dB where 1 / (1 + x^8)^2 = 1/2 (x = 0.8956);
            // the reconstruction's own fall near 3.4 kHz is in the corner's figure (measured, group 151)
            const double corner = high / 0.8956 * 1.085;
            for (int k = 0; k < 2; ++k) { aa[(size_t) k].lowpass (corner, butterQ (4, k), rate); lp[(size_t) k].lowpass (corner, butterQ (4, k), rate); }
            hp.highpass (low, butterQ (2, 0), rate);
        }
        void reset()
        {
            for (auto& b : aa) b.reset();
            for (auto& b : lp) b.reset();
            hp.reset();
            host.fill (0.0); lo.fill (0.0); ph = 0.0;
        }
        inline double k (double x) const noexcept
        {
            if (x <= -8.0 || x >= 8.0) return 0.0;
            const double p = (x + 8.0) * (kPoints / 16.0);
            const int i = (int) p;
            const double t = p - i;
            return kernel[(size_t) i] + t * (kernel[(size_t) i + 1] - kernel[(size_t) i]);
        }
        inline double process (double x) noexcept
        {
            double a = x;
            for (auto& b : aa) a = b.process (a);
            host[3] = host[2]; host[2] = host[1]; host[1] = host[0]; host[0] = a;
            ph += ratio;
            if (ph >= 1.0)
            {
                ph -= 1.0;
                // the 8 kHz instant lies ph / ratio host samples before now; read one host sample later (Hermite)
                const double t = 1.0 - ph / ratio;            // between host[2] (t = 0) and host[1] (t = 1)
                const double y0 = host[3], y1 = host[2], y2 = host[1], y3 = host[0];
                const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
                const double s = ((c3 * t + c2) * t + c1) * t + y1;
                for (int i = (int) lo.size() - 1; i > 0; --i) lo[(size_t) i] = lo[(size_t) i - 1];
                lo[0] = muLaw8 (s);
            }
            // back to the host rate: windowed sinc over the newest 16 samples, centred 8 samples back
            double y = 0.0;
            for (int j = 0; j < kTaps; ++j) y += lo[(size_t) j] * k (ph + j - 8.0);
            for (auto& b : lp) y = b.process (y);
            return hp.process (y);
        }
    };

    /** A slow random quantity: a complex Gaussian lowpassed (two poles) to `hz`, about 1 RMS in each part. */
    struct Fader
    {
        Pole re1, re2, im1, im2;
        Rng rng;
        double norm = 1.0;
        void prepare (double hz, double rate, std::uint64_t seed)
        {
            rng.seed (seed);
            for (auto* p : { &re1, &re2, &im1, &im2 }) p->set (hz, rate);
            // two identical poles keep pi fc / (2 fs) of white noise's unit variance
            const double sd = std::sqrt (pi * hz / (2.0 * rate));
            norm = 1.0 / sd;
            // started where it would be after a long run, not from zero
            re1.reset (rng.gauss() * sd * 1.414); re2.reset (rng.gauss() * sd);
            im1.reset (rng.gauss() * sd * 1.414); im2.reset (rng.gauss() * sd);
        }
        inline std::pair<double, double> next() noexcept
        {
            const double r = re2.lowpass (re1.lowpass (rng.gauss())), i = im2.lowpass (im1.lowpass (rng.gauss()));
            return { r * norm, i * norm };
        }
    };

    //==============================================================================
    struct Controls
    {
        double distance = 1.0;    // m
        double weather = 0.0;     // 0..1
        double returnLevel = 0.0; // 0..1
        double mix = 1.0;         // 0..1
        bool call = false;
        bool levelFollows = false;
        double lowEdge = 300.0, highEdge = 3400.0;   // the line's band (the serial's tolerances)
        std::uint64_t seed = 1;
    };

    class Engine
    {
    public:
        static constexpr int channels = 2;

        void prepare (double r)
        {
            rate = r;
            air.prepare (rate);
            const auto most = (std::size_t) std::ceil ((airDelayCap() + 0.01) * rate) + (std::size_t) air.taps + 64;
            for (int c = 0; c < channels; ++c)
            {
                in[c].prepare (most); farRing[c].prepare (most); chain[c].prepare (2 * most);
                airOut[c].prepare (most); airROut[c].prepare (most);
                airF[c].prepare (air.taps); airR[c].prepare (air.taps);
                line[c].prepare (rate); lineR[c].prepare (rate);
                radioHp[c].highpass (150.0, butterQ (2, 0), rate);
                radioHpR[c].highpass (150.0, butterQ (2, 0), rate);
                spaceHp[c].highpass (300.0, butterQ (2, 0), rate);
                spaceHpR[c].highpass (300.0, butterQ (2, 0), rate);
                for (int k = 0; k < 2; ++k)
                {
                    radioLp[c][(size_t) k].lowpass (4500.0, butterQ (4, k), rate);
                    radioLpR[c][(size_t) k].lowpass (4500.0, butterQ (4, k), rate);
                    spaceLp[c][(size_t) k].lowpass (2400.0, butterQ (4, k), rate);
                    spaceLpR[c][(size_t) k].lowpass (2400.0, butterQ (4, k), rate);
                }
                callTone[c].set (2500.0, rate);
            }
            dist.prepare (0.05, rate);
            designedFor = -1.0; humidityFor = -1.0;
            seededWith = ~ctl.seed;
            reset();
        }

        void reset()
        {
            for (int c = 0; c < channels; ++c)
            {
                for (auto* rg : { &in[c], &farRing[c], &chain[c], &airOut[c], &airROut[c] }) rg->clear();
                airF[c].reset(); airR[c].reset(); line[c].reset(); lineR[c].reset();
                for (auto* b : { &radioHp[c], &radioHpR[c], &spaceHp[c], &spaceHpR[c] }) b->reset();
                for (int k = 0; k < 2; ++k) for (auto* b : { &radioLp[c][(size_t) k], &radioLpR[c][(size_t) k], &spaceLp[c][(size_t) k], &spaceLpR[c][(size_t) k] }) b->reset();
                callTone[c].reset();
            }
            callGain.to (0.0, 0);
            chainLive = 0;
            fresh = true;
            seededWith = ~ctl.seed;
        }

        void setControls (const Controls& c) { ctl = c; }

        /** Processes up to two channels in place (r may be null for one). */
        void process (double* l, double* r, int n)
        {
            if (fresh) { dist.jump (ctl.distance); fresh = false; }
            if (ctl.seed != seededWith) reseed();
            if (ctl.lowEdge != line[0].lowEdge || ctl.highEdge != line[0].highEdge)
                for (int c = 0; c < channels; ++c) { line[c].setEdges (ctl.lowEdge, ctl.highEdge); lineR[c].setEdges (ctl.lowEdge, ctl.highEdge); }
            const double rh = humidityAt (ctl.weather);
            if (rh != humidityFor) { air.setAir (rh); humidityFor = rh; designedFor = -1.0; }
            dist.target = ctl.distance;
            const double callTarget = ctl.call ? 1.0 : 0.0;
            if (callGain.v != callTarget && (! callGain.moving() || callGain.goal != callTarget))
                callGain.to (callTarget, (int) ((ctl.call ? 0.005 : 0.02) * rate));

            // the air filter is designed for where the distance is at the block's end, crossfaded across the block
            double dEnd = dist.v;
            { Slew g = dist; for (int i = 0; i < n; ++i) dEnd = g.next(); }
            const double dLo = std::min (dist.v, dEnd);
            const double airMetres = std::max (0.0, std::min (dEnd, airCapMetres()) - 1.0);
            const int half = air.half;
            const bool firNeeded = weightsAt (dLo)[0] > 0.0 && (std::max (dist.v, dEnd) - 1.0) / soundSpeed * rate > half - 4;
            bool crossfade = false;
            if (firNeeded && std::abs (airMetres - designedFor) > 1e-12 * std::max (1.0, airMetres))
            {
                air.design (airMetres);
                crossfade = designedFor >= 0.0;
                designedFor = airMetres;
            }
            const double w = ctl.weather;
            double* io[2] { l, r };
            const int chs = r != nullptr ? 2 : 1;

            for (int i = 0; i < n; ++i)
            {
                const double d = dist.next();
                const auto wz = weightsAt (d);
                const double xf = crossfade ? (double) (i + 1) / n : 1.0;
                // turbulence (Weather above zero), in proportion to the air path
                const double turbScale = w * std::min (1.0, std::max (0.0, d - 1.0) / 200.0);
                double turbGain = 1.0, turbDelay = 0.0;
                if (turbScale > 0.0)
                {
                    const auto tz = turb.next();
                    turbGain = std::max (0.2, 1.0 + 0.25 * turbScale * tz.first);
                    turbDelay = 0.0003 * w * std::min (1.0, std::max (0.0, d - 1.0) / 1000.0) * tz.second * rate;
                }
                const double tAir = airDelay (d) * rate, tLine = lineDelay (d) * rate, tRadio = radioDelay (d) * rate, tSpace = spaceDelay (d) * rate;
                const double tEff = wz[0] * wz[0] * tAir + wz[1] * wz[1] * tLine + wz[2] * wz[2] * tRadio + wz[3] * wz[3] * tSpace;
                const double rt = 2.0 * tEff;
                const double retOpen = std::clamp (rt / (0.005 * rate), 0.0, 1.0);      // nothing returns inside 5 ms (1 m is the input)
                const double call = callGain.next();
                const double retGain = std::max (ctl.returnLevel, call) * retOpen;
                const bool backNeeded = retGain > 0.0 || call > 0.0 || chainLive > 0;

                // shortwave's moving parts, once a sample for both channels
                double fa1 = 0, fa2 = 0, dTau = 0;
                if (wz[2] > 0.0)
                {
                    const auto f1 = fade1.next(), f2 = fade2.next();
                    const double depth = 0.6 + 0.4 * w;
                    const double re = 0.8 + depth * 0.5 * f1.first, im = depth * 0.5 * f1.second;
                    fa1 = std::sqrt (re * re + im * im);
                    fa2 = 0.75 * depth * std::sqrt (0.5 * (f2.first * f2.first + f2.second * f2.second));
                    dTau = (0.3e-3 + 1.5e-3 * (0.5 + 0.5 * std::sin (combPhase))) * rate;
                    combPhase += twoPi / (combPeriod * rate);
                    if (combPhase > twoPi) combPhase -= twoPi;
                }
                double flutterGain = 1.0, flutterDelay = 0.0;
                if (wz[3] > 0.0)
                {
                    const auto fl = flutter.next();
                    flutterGain = std::max (0.05, 0.6 + 0.4 * fl.first);
                    flutterDelay = 0.00008 * std::clamp (fl.second, -3.0, 3.0) * rate;
                }
                double staticNoise = 0.0;
                if (w > 0.0 && (wz[1] > 0.0 || wz[2] > 0.0 || wz[3] > 0.0))
                {
                    // crackle (a burst every so often) and hiss: only with Weather above zero
                    if (noise.next() < (2.0 + 30.0 * w) / rate) crackle = (0.05 + 0.25 * noise.next()) * w;
                    staticNoise = crackle * noise.bi() + 0.004 * w * noise.gauss();
                    crackle *= crackleDecay;
                }
                bool sounding = false;

                for (int c = 0; c < chs; ++c)
                {
                    const double x = io[c][i];
                    in[c].push (x);

                    // the air path: the FIR's output (the input filtered, `half` samples late) kept in its own ring
                    airF[c].push (x);                    // always: its history is ready the moment it is needed
                    if (firNeeded)
                    {
                        airOut[c].push (xf < 1.0 ? xf * airF[c].out (air.h) + (1.0 - xf) * airF[c].out (air.hOld) : airF[c].out (air.h));
                    }
                    else airOut[c].push (in[c].tap ((std::uint32_t) half));

                    double far = 0.0;
                    if (wz[0] > 0.0)
                    {
                        double a;
                        if (d <= 1.0) a = x;
                        else
                        {
                            const double plain = std::max (0.0, tAir + turbDelay);
                            const double filt = std::clamp ((plain - (half + 1.0)) / 2.0, 0.0, 1.0);    // filtered from half + 3 samples on
                            a = 0.0;
                            if (filt < 1.0) a += (1.0 - filt) * readBack (in[c], plain);
                            if (filt > 0.0) a += filt * readBack (airOut[c], plain - half);
                        }
                        a *= turbGain;
                        if (ctl.levelFollows) a /= std::max (1.0, d);
                        far += wz[0] * a;
                    }
                    if (wz[1] > 0.0) far += wz[1] * (line[c].process (readBack (in[c], tLine)) + 0.02 * staticNoise);
                    if (wz[2] > 0.0)
                    {
                        double s = fa1 * readBack (in[c], tRadio) + fa2 * readBack (in[c], tRadio + dTau);
                        s = radioHp[c].process (s);
                        for (auto& b : radioLp[c]) s = b.process (s);
                        far += wz[2] * (s + staticNoise);
                    }
                    if (wz[3] > 0.0)
                    {
                        double s = flutterGain * readBack (in[c], tSpace + flutterDelay);
                        s = spaceHp[c].process (s);
                        for (auto& b : spaceLp[c]) s = b.process (s);
                        far += wz[3] * (s + 0.3 * staticNoise);
                    }
                    farRing[c].push (far);
                    airR[c].push (far);

                    // the return: what arrived, sent back over the path
                    double back = 0.0, echoes = 0.0;
                    if (backNeeded)
                    {
                        if (firNeeded) airROut[c].push (airR[c].out (air.h));
                        else airROut[c].push (farRing[c].tap ((std::uint32_t) half));
                        if (wz[0] > 0.0)
                        {
                            double a = tAir >= half + 3.0 ? readBack (airROut[c], tAir - half) : readBack (farRing[c], tAir);
                            if (ctl.levelFollows) a /= std::max (1.0, d);
                            back += wz[0] * a;
                        }
                        if (wz[1] > 0.0) back += wz[1] * lineR[c].process (readBack (farRing[c], tLine));
                        if (wz[2] > 0.0)
                        {
                            double s = readBack (farRing[c], tRadio);
                            s = radioHpR[c].process (s);
                            for (auto& b : radioLpR[c]) s = b.process (s);
                            back += wz[2] * s;
                        }
                        if (wz[3] > 0.0)
                        {
                            double s = flutterGain * readBack (farRing[c], tSpace + flutterDelay);
                            s = spaceHpR[c].process (s);
                            for (auto& b : spaceLpR[c]) s = b.process (s);
                            back += wz[3] * s;
                        }
                        // Call: the far end answering, again and again (0.7 a round trip)
                        echoes = 0.7 * callTone[c].lowpass (readBack (chain[c], std::max (2.0, rt)));
                        chain[c].push (back + echoes);
                        if (std::abs (back) + std::abs (echoes) > 1e-12) sounding = true;
                    }
                    else
                    {
                        airROut[c].push (0.0);
                        chain[c].push (0.0);
                    }

                    const double wet = far + retGain * back + call * echoes;
                    io[c][i] = x + ctl.mix * (wet - x);

                    if (c == 0)
                    {
                        farLevel = std::max (farLevel * levelFall, std::abs (far));
                        backLevel = std::max (backLevel * levelFall, std::abs (retGain * back + call * echoes));
                    }
                }
                // the return keeps being computed while anything rings in it (two round trips after the last sound)
                if (sounding) chainLive = (int) std::min (2.0 * rt + rate, 1.0e9);
                else if (chainLive > 0) --chainLive;
                lastFa1 = fa1; lastFa2 = fa2; lastTau = dTau / rate;
            }
            lastD = dist.v;
            lastW = weightsAt (lastD);
            lastCall = callGain.v;
        }

        // What the picture shows (copied out by the processor after each block)
        double lastD = 1.0, lastFa1 = 0, lastFa2 = 0, lastTau = 0, lastCall = 0;
        std::array<double, 4> lastW { 1, 0, 0, 0 };
        double farLevel = 0, backLevel = 0;

        /** The one-way delay the sound takes at a distance (the paths weighted as they sound), seconds. */
        static double oneWay (double d)
        {
            const auto wz = weightsAt (d);
            return wz[0] * wz[0] * airDelay (d) + wz[1] * wz[1] * lineDelay (d) + wz[2] * wz[2] * radioDelay (d) + wz[3] * wz[3] * spaceDelay (d);
        }

    private:
        double rate = 48000.0;
        Controls ctl;
        AirDesign air;
        std::array<DelayRing, channels> in, farRing, chain, airOut, airROut;
        std::array<AirStream, channels> airF, airR;
        std::array<Line, channels> line, lineR;
        std::array<Biquad, channels> radioHp, radioHpR, spaceHp, spaceHpR;
        std::array<std::array<Biquad, 2>, channels> radioLp, radioLpR, spaceLp, spaceLpR;
        std::array<Pole, channels> callTone;
        Slew dist;
        Ramp callGain;
        double designedFor = -1.0, humidityFor = -1.0;
        bool fresh = true;
        std::uint64_t seededWith = 0;
        Fader fade1, fade2, flutter, turb;
        Rng noise;
        double combPhase = 0.0, combPeriod = 11.0, crackle = 0.0, crackleDecay = 0.99;
        int chainLive = 0;
        static constexpr double levelFall = 0.9995;

        void reseed()
        {
            seededWith = ctl.seed;
            fade1.prepare (0.3, rate, hash (ctl.seed, 1));
            fade2.prepare (0.3, rate, hash (ctl.seed, 2));
            flutter.prepare (6.0, rate, hash (ctl.seed, 3));
            turb.prepare (1.5, rate, hash (ctl.seed, 4));
            noise.seed (hash (ctl.seed, 5));
            combPhase = twoPi * unit (hash (ctl.seed, 6));
            combPeriod = 7.0 + 12.0 * unit (hash (ctl.seed, 7));
            crackle = 0.0;
            crackleDecay = std::exp (-1.0 / (0.002 * rate));
        }
    };
}
