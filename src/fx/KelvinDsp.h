#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

/*  Kelvin: one temperature, from absolute zero to a million kelvin, applied to sound. In 64-bit float from the
    first sample in to the last sample out: every filter, delay line, comb, shaper, oscillator, noise source,
    matrix, detector and gain is double; no stage narrows to 32 bits. Standard C++ only (no JUCE), so the self-test
    can hold it to that rule and the same code can be checked anywhere.

    The temperature sets everything by the physics it borrows (a mapping, not a simulation):
      0 K               all motion stops: the last 2.5 s loop forever (an echo with feedback exactly 1)
      below 273.15 K    solid: four ice modes ring (feedback combs at the modes of a free bar), sound is slow so
                        echoes stretch and sustain, the image narrows, the spectrum darkens like a cooler blackbody
      273.15-293.15 K   transparent: every stage is out of the path; the output is the input, bit for bit, 32
                        samples later (the constant latency of the oversampler, reported to the host)
      above 293.15 K    gas: Brownian drift, width and a diffuse room grow, the spectrum brightens
      above 373.15 K    the waveform saturates (4x oversampled)
      above 10,000 K    plasma: it folds, ring-modulation sidebands appear, the room crackles
      above 100,000 K   the corona: bit depth collapses toward 4 bits
    Thermal noise (power proportional to T, as Johnson noise is) is added only when its control is above zero.

    Every control is smoothed sample by sample. The derived settings (filter coefficients, decay times) follow
    every 16 samples; every gain between them is smoothed per sample. Nothing here allocates once prepared. */

namespace tonkori::fx::kelvin
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double melt = 273.15, room = 293.15, boil = 373.15, maxK = 1.0e6;
    /** The triple point of water (specially prepared ocean water, VSMOW): ice, liquid and vapor in equilibrium.
        A landmark only: the DSP's boundary stays at melt, and 273.16 K is inside the transparent band. */
    constexpr double triple = 273.16;
    /** Exactly at the triple point: as a double, or as the float the temperature parameter carries. */
    inline bool atTriplePoint (double T) { return T == triple || (float) T == (float) triple; }
    constexpr double logLo = -2.0, logSpan = 8.0;          // the scale: 0.01 K to 1,000,000 K (position 0 is 0 K)
    constexpr int latency = 32;                            // samples: the oversampler's two filters, 16 each
    constexpr int controlPeriod = 16;

    inline double clamp (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

    /** Position on the scale (0..1) to kelvin, and back. Position 0 is absolute zero. */
    inline double kelvinAt (double pos) { return pos <= 0.0 ? 0.0 : std::pow (10.0, logLo + logSpan * clamp (pos, 0.0, 1.0)); }
    inline double positionOf (double T) { return T <= 0.0 ? 0.0 : clamp ((std::log10 (T) - logLo) / logSpan, 0.0, 1.0); }

    /** 0 at a, 1 at b, on a log axis. */
    inline double seg (double T, double a, double b)
    {
        if (T <= 0.0) return 0.0;
        return clamp ((std::log10 (T) - std::log10 (a)) / (std::log10 (b) - std::log10 (a)), 0.0, 1.0);
    }
    /** How far below the melting point: 0 at 273.15 K, 1 at 0.01 K and below. */
    inline double coldOf (double T)
    {
        if (T <= 0.0) return 1.0;
        return clamp ((std::log10 (melt) - std::log10 (T)) / (std::log10 (melt) - logLo), 0.0, 1.0);
    }

    struct Phase { const char* name; double from, to; const char* what; };
    inline const std::array<Phase, 6>& phases()
    {
        static const std::array<Phase, 6> p {{
            { "Absolute zero", 0.0, 0.0, "All motion stops. The last 2.5 seconds hold forever as a frozen loop." },
            { "Solid", 0.01, melt, "Ice modes ring. Sound travels slowly, so echoes stretch out and sustain; the image narrows and darkens." },
            { "Liquid", melt, boil, "From 273.15 K to 293.15 K the signal passes bit for bit. Above it, drift and space begin." },
            { "Gas", boil, 1.0e4, "Molecules scatter: drift, width and a diffuse room grow, and heat saturates the signal." },
            { "Plasma", 1.0e4, 1.0e5, "Atoms ionize: the waveform folds, ring sidebands appear and the room crackles." },
            { "Corona", 1.0e5, maxK, "Million-degree corona: bit depth collapses, hiss rises, the spectrum blows open." } }};
        return p;
    }
    inline const Phase& phaseOf (double T)
    {
        const auto& p = phases();
        if (T <= 0.0) return p[0];
        if (T < melt) return p[1];
        if (T < boil) return p[2];
        if (T < 1.0e4) return p[3];
        if (T < 1.0e5) return p[4];
        return p[5];
    }

    struct Landmark { const char* name; double kelvin; };
    inline const std::array<Landmark, 11>& landmarks()
    {
        static const std::array<Landmark, 11> l {{
            { "Absolute zero", 0.0 }, { "Cosmic background", 2.725 }, { "Liquid nitrogen", 77.0 }, { "Triple point", triple },
            { "Room", room }, { "Water boils", boil }, { "Candle flame", 1900.0 }, { "Tungsten lamp", 3200.0 },
            { "Sun's surface", 5772.0 }, { "Plasma", 1.0e4 }, { "Solar corona", maxK } }};
        return l;
    }

    /** What the temperature sets. Every amount is exactly zero (width exactly one) from 273.15 K to 293.15 K. */
    struct Amounts
    {
        double T = room;
        bool freeze = false;
        double tiltDb = 0;                         // + brighter, - darker (two shelves, half each)
        double drive = 1, sat = 0, fold = 0, bits = 16;
        bool crush = false;
        double motion = 0, depthS = 0, rateHz = 0;  // Brownian drift: mix, swing (s), wander rate
        double width = 1;
        double crystal = 0, combFb = 0;
        double echoS = 0.09, echoAmt = 0, echoFb = 0, absorbHz = 18000;
        double rev = 0, decayS = 1.4, revBrightHz = 6000;
        double ring = 0, ringHz = 20;
        double noise = 0;                          // thermal noise amplitude (peak of a uniform source)
        double soundMs = 0;                        // speed of sound in an ideal gas (air), m/s

        bool shaping() const { return sat > 0.0 || fold > 0.0 || crush; }
        bool neutral() const
        {
            return ! freeze && tiltDb == 0.0 && ! shaping() && motion == 0.0 && width == 1.0 && crystal == 0.0
                   && echoAmt == 0.0 && rev == 0.0 && ring == 0.0 && noise == 0.0;
        }
    };

    inline Amounts amountsAt (double T, double noise01)
    {
        Amounts a;
        a.T = T;
        a.freeze = T <= 0.0;
        const double cr = coldOf (T), hot = seg (T, room, maxK), boiling = seg (T, boil, 1.0e4), corona = seg (T, 1.0e5, maxK);
        a.tiltDb = T <= 0.0 ? -14.0 : (T < melt ? clamp (5.0 * std::log10 (T / melt), -14.0, 0.0) : (T > room ? clamp (5.0 * std::log10 (T / room), 0.0, 12.0) : 0.0));
        a.drive = 1.0 + 9.0 * std::pow (boiling, 1.2);
        a.sat = seg (T, boil, 2000.0);
        a.fold = seg (T, 1.0e4, maxK);
        a.crush = T > 1.0e5;
        a.bits = 16.0 - 12.0 * corona;
        a.motion = 0.6 * std::pow (hot, 0.7);
        a.depthS = 0.0003 + 0.0055 * hot;
        a.rateHz = 0.15 + 10.0 * std::pow (hot, 1.5);
        a.width = clamp (1.0 - 0.65 * cr + 1.3 * hot, 0.3, 2.3);
        a.crystal = std::pow (cr, 1.3);
        a.combFb = 0.86 + 0.12 * cr;
        a.echoS = T <= 0.0 ? 2.5 : clamp (0.09 * std::sqrt (room / T), 0.035, 2.5);
        a.echoAmt = 0.55 * std::pow (cr, 0.8) + 0.3 * seg (T, 1000.0, maxK);
        a.echoFb = clamp (0.25 + 0.65 * cr + 0.35 * corona, 0.0, 0.93);
        a.absorbHz = 4000.0 + 14000.0 * std::max (cr, seg (T, boil, 1.0e5));
        a.rev = 0.6 * std::pow (cr, 0.7) + 0.04 * std::sqrt (hot) + 0.55 * seg (T, 600.0, maxK);
        a.decayS = 1.4 + 3.6 * cr + 5.0 * seg (T, boil, maxK);
        a.revBrightHz = 1500.0 + 16000.0 * std::min (0.95, 0.22 + 0.6 * cr + 0.7 * seg (T, boil, 1.0e5));
        a.ring = 0.45 * seg (T, 2.0e4, maxK);
        a.ringHz = 20.0 * std::pow (std::max (1.0, T / 1.0e4), 0.6);
        a.noise = noise01 > 0.0 ? noise01 * 0.06 * std::sqrt (std::max (0.0, T) / maxK) + noise01 * 1.0e-7 : 0.0;
        a.soundMs = 20.05 * std::sqrt (std::max (0.0, T));
        return a;
    }

    //==============================================================================
    /** A gain smoothed every sample, landing exactly on its target (so zero is zero and one is one). */
    struct Glide
    {
        double cur = 0, target = 0, k = 0.001;
        void setTime (double seconds, double rate) { k = 1.0 - std::exp (-1.0 / (std::max (1.0e-4, seconds) * rate)); }
        void snap (double v) { cur = target = v; }
        inline double next()
        {
            if (cur != target)
            {
                cur += (target - cur) * k;
                if (std::abs (target - cur) <= 1.0e-12 * std::max (1.0, std::abs (target))) cur = target;
            }
            return cur;
        }
        bool settled() const { return cur == target; }
    };

    struct Rng
    {
        std::uint64_t s = 0x9E3779B97F4A7C15ull;
        void seed (std::uint64_t v) { s = v ? v : 0x9E3779B97F4A7C15ull; }
        inline double uniform()      // [-1, 1), 53 bits
        {
            s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
            const std::uint64_t r = s * 0x2545F4914F6CDD1Dull;
            return (double) (r >> 11) * (1.0 / 9007199254740992.0) * 2.0 - 1.0;
        }
    };

    /** A delay line, read at whole or fractional delays (4-point Hermite; exact at whole delays). */
    struct Line
    {
        std::vector<double> buf;
        int mask = 0, pos = 0;
        void prepare (int maxDelay)
        {
            int n = 16;
            while (n < maxDelay + 8) n <<= 1;
            buf.assign ((size_t) n, 0.0);
            mask = n - 1;
            pos = 0;
        }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }   // the write position too, as prepare() leaves it: a reset line reads as a fresh one, bit for bit
        inline void push (double x) { pos = (pos + 1) & mask; buf[(size_t) pos] = x; }
        inline double at (int d) const { return buf[(size_t) ((pos - d) & mask)]; }
        /** d samples back from the last push (d >= 1 reads before it; d = 0 is the last push). */
        inline double read (double d) const
        {
            const int i = (int) std::floor (d);
            const double f = d - (double) i;
            if (f == 0.0) return at (i);
            const double ym1 = at (i - 1), y0 = at (i), y1 = at (i + 1), y2 = at (i + 2);
            const double c1 = 0.5 * (y1 - ym1), c2 = ym1 - 2.5 * y0 + 2.0 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym1) + 1.5 * (y0 - y1);
            return ((c3 * f + c2) * f + c1) * f + y0;
        }
    };

    /** RBJ shelf, transposed direct form II. */
    /* (no B0, B1... names: macOS and Linux define those as macros in <termios.h>) */
    struct Shelf
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set (bool high, double f, double gainDb, double rate)
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * f / rate, c = std::cos (w), s = std::sin (w);
            const double al = s / (2.0 * 0.7071067811865476), sq = 2.0 * std::sqrt (A) * al;
            double nb0, nb1, nb2, na0, na1, na2;
            if (high)
            {
                nb0 = A * ((A + 1) + (A - 1) * c + sq); nb1 = -2 * A * ((A - 1) + (A + 1) * c); nb2 = A * ((A + 1) + (A - 1) * c - sq);
                na0 = (A + 1) - (A - 1) * c + sq; na1 = 2 * ((A - 1) - (A + 1) * c); na2 = (A + 1) - (A - 1) * c - sq;
            }
            else
            {
                nb0 = A * ((A + 1) - (A - 1) * c + sq); nb1 = 2 * A * ((A - 1) - (A + 1) * c); nb2 = A * ((A + 1) - (A - 1) * c - sq);
                na0 = (A + 1) + (A - 1) * c + sq; na1 = -2 * ((A - 1) + (A + 1) * c); na2 = (A + 1) + (A - 1) * c - sq;
            }
            b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0; a1 = na1 / na0; a2 = na2 / na0;
        }
        inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        bool quiet() const { return std::abs (z1) < 1.0e-25 && std::abs (z2) < 1.0e-25; }
        void reset() { z1 = z2 = 0; }
    };

    struct OnePole
    {
        double a = 0, z = 0;
        void setCutoff (double hz, double rate) { a = std::exp (-2.0 * pi * clamp (hz, 1.0, rate * 0.49) / rate); }
        inline double lp (double x) { z = x * (1.0 - a) + z * a; return z; }
        void reset() { z = 0; }
    };

    //==============================================================================
    /** 4x oversampling around the shaper: a 129-tap Kaiser-windowed lowpass at the 4x rate, polyphase going up,
        decimating coming down. 64 taps of delay at 4x each way: 32 samples at the base rate, a whole number, so
        the path that skips it (an integer delay) lines up with it exactly. */
    struct Oversampler
    {
        static constexpr int factor = 4, taps = 129, histUp = (taps + factor - 1) / factor;
        std::array<double, taps> h {};
        std::array<double, 64> xUp {};      // base-rate input history (ring of histUp)
        std::array<double, 256> sDown {};   // 4x-rate shaped history (ring of taps)
        int upPos = 0, downPos = 0;

        void design()
        {
            const double fc = 0.5 / factor * 0.9, beta = 8.6;     // passband to 0.45 of the base rate, about -85 dB stop
            auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 60; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; } return sum; };
            double sum = 0.0;
            for (int i = 0; i < taps; ++i)
            {
                const double m = i - (taps - 1) * 0.5, u = m / ((taps - 1) * 0.5);
                const double sinc = m == 0.0 ? 2.0 * fc : std::sin (2.0 * pi * fc * m) / (pi * m);
                h[(size_t) i] = sinc * bessel (beta * std::sqrt (std::max (0.0, 1.0 - u * u))) / bessel (beta);
                sum += h[(size_t) i];
            }
            for (auto& v : h) v /= sum;
        }
        void reset() { xUp.fill (0.0); sDown.fill (0.0); upPos = downPos = 0; }

        template <typename Shape>
        inline double process (double x, Shape&& shape)
        {
            upPos = (upPos + 1) % histUp;
            xUp[(size_t) upPos] = x;
            double y = 0.0;
            for (int k = 0; k < factor; ++k)
            {
                double u = 0.0;
                for (int j = 0, i = k; i < taps; ++j, i += factor)
                    u += h[(size_t) i] * xUp[(size_t) ((upPos - j + histUp) % histUp)];
                downPos = (downPos + 1) % taps;
                sDown[(size_t) downPos] = shape (u * factor);
                if (k == 0)      // decimate on the phase that lines up with the input sample: 64 + 64 taps = 32 samples exactly
                    for (int i = 0; i < taps; ++i) y += h[(size_t) i] * sDown[(size_t) ((downPos - i + taps) % taps)];
            }
            return y;
        }
    };

    //==============================================================================
    /** An 8-line feedback delay network (Hadamard), damped per line; stable for any decay (every loop gain < 1). */
    struct Room
    {
        static constexpr int N = 8;
        std::array<Line, N> lines;
        std::array<double, N> len {}, g {};
        std::array<OnePole, N> damp;
        std::array<std::array<Line, 2>, 2> diff;   // two all-passes per input side
        std::array<std::array<int, 2>, 2> diffLen {};
        double rate = 48000;

        void prepare (double r)
        {
            rate = r;
            static const double ms[N] { 31.7, 37.1, 41.1, 43.7, 47.3, 53.9, 59.3, 67.1 };
            for (int i = 0; i < N; ++i) { len[(size_t) i] = std::round (ms[i] * 0.001 * rate); lines[(size_t) i].prepare ((int) len[(size_t) i] + 4); }
            static const double ap[2][2] { { 4.7, 8.9 }, { 5.3, 10.1 } };
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 2; ++k) { diffLen[(size_t) c][(size_t) k] = std::max (1, (int) std::round (ap[c][k] * 0.001 * rate)); diff[(size_t) c][(size_t) k].prepare (diffLen[(size_t) c][(size_t) k] + 4); }
            reset();
        }
        void reset() { for (auto& l : lines) l.clear(); for (auto& d : damp) d.reset(); for (auto& s : diff) for (auto& l : s) l.clear(); }

        void set (double decayS, double brightHz)
        {
            for (int i = 0; i < N; ++i)
            {
                g[(size_t) i] = std::pow (10.0, -3.0 * len[(size_t) i] / (std::max (0.1, decayS) * rate));
                damp[(size_t) i].setCutoff (brightHz, rate);
            }
        }

        inline double allpass (Line& l, int d, double x)
        {
            const double z = l.at (d - 1), v = x + 0.6 * z;
            l.push (v);
            return z - 0.6 * v;
        }

        /** Stereo in, stereo wet out. */
        inline void process (double inL, double inR, double& outL, double& outR)
        {
            for (int k = 0; k < 2; ++k) { inL = allpass (diff[0][(size_t) k], diffLen[0][(size_t) k], inL); inR = allpass (diff[1][(size_t) k], diffLen[1][(size_t) k], inR); }
            std::array<double, N> v {};
            for (int i = 0; i < N; ++i) v[(size_t) i] = damp[(size_t) i].lp (lines[(size_t) i].at ((int) len[(size_t) i] - 1)) * g[(size_t) i];
            outL = (v[0] - v[2] + v[4] - v[6]) * 0.5;
            outR = (v[1] - v[3] + v[5] - v[7]) * 0.5;
            for (int h = 1; h < N; h <<= 1)                        // Hadamard, then scaled to stay orthonormal
                for (int i = 0; i < N; i += h << 1)
                    for (int j = i; j < i + h; ++j) { const double a = v[(size_t) j], b = v[(size_t) (j + h)]; v[(size_t) j] = a + b; v[(size_t) (j + h)] = a - b; }
            const double s = 1.0 / std::sqrt ((double) N);
            for (int i = 0; i < N; ++i) lines[(size_t) i].push (v[(size_t) i] * s + (i < N / 2 ? inL : inR) * 0.5);
        }

        double energy() const
        {
            double e = 0;
            for (auto& l : lines) e = std::max (e, std::abs (l.at (0)));
            return e;
        }
    };

    //==============================================================================
    class Engine
    {
    public:
        struct Controls { double position = 0.0; double exactKelvin = -1.0; double noise = 0.0, mix = 1.0; bool autoGain = true; };

        void prepare (double sampleRate)
        {
            rate = sampleRate;
            os[0].design(); os[1].design();
            os[0].reset(); os[1].reset();
            for (auto& l : lat) l.prepare (latency + 4);
            for (auto& l : dryLat) l.prepare (latency + 4);
            for (auto& l : drift) l.prepare ((int) (0.05 * rate) + 8);
            for (auto& c : combs) for (auto& l : c) l.prepare ((int) (rate / 400.0) + 8);
            for (auto& l : echo) l.prepare ((int) (2.6 * rate) + 8);
            room.prepare (rate);
            static const double modes[4] { 1.0, 2.756, 5.404, 8.933 };          // a free bar's first four modes
            for (int k = 0; k < 4; ++k) combDelay[(size_t) k] = rate / (523.25 * modes[k]);
            rng[0].seed (0x51ED2701ull); rng[1].seed (0xC0FFEE11ull); rng[2].seed (0xA5A5F00Dull); rng[3].seed (0x1234ABCDull); crackleRng.seed (0x7E57u);
            for (auto* gl : { &mixG, &motionG, &crystalG, &echoInG, &revG, &ringG, &noiseG, &widthG, &directG, &freezeG, &shapeFade })
                gl->setTime (0.02, rate);
            freezeG.setTime (0.03, rate);
            shapeFade.setTime (0.005, rate);
            posGlide.setTime (0.04, rate);
            gainGlide = 1.0;
            gainK = 1.0 - std::exp (-1.0 / (0.5 * rate));
            powK = 1.0 - std::exp (-1.0 / (0.3 * rate));
            gainFastK = powFastK = 1.0 - std::exp (-1.0 / (0.01 * rate));
            movingLeft = 0;
            echoGlideK = 1.0 - std::exp (-1.0 / (0.08 * rate));
            reset();
        }

        void reset()
        {
            os[0].reset(); os[1].reset();
            for (auto* ls : { &lat, &dryLat, &drift, &echo }) for (auto& l : *ls) l.clear();
            for (auto& c : combs) for (auto& l : c) l.clear();
            room.reset();
            for (auto& s : lowShelf) s.reset();
            for (auto& s : highShelf) s.reset();
            for (auto& o : absorb) o.reset();
            first = true;
            tailEcho = tailComb = tailRoom = false;
            pd = pw = 0.0;
            gainGlide = 1.0;
            ringPhase = 0.0;
            for (int c = 0; c < 2; ++c) { wander[(size_t) c] = { 0.0, 0.0, 0.0 }; }
            countdown = 0;
        }

        /** Every block, from the parameters. exactKelvin >= 0 overrides position (a temperature set exactly). */
        void setControls (const Controls& c) { ctl = c; }

        /** In place, one or two channels. */
        void process (double* L, double* R, int n)
        {
            const bool stereo = R != nullptr;
            const double targetPos = ctl.exactKelvin >= 0.0 ? positionOf (ctl.exactKelvin) : clamp (ctl.position, 0.0, 1.0);
            if (first)
            {
                posGlide.snap (targetPos);
                travelPos = targetPos;
                exactNow = ctl.exactKelvin;
                update (true);
                first = false;
            }
            // Build 71: with auto-gain on, the temperature travels at most the whole range in half a second (a turn of the
            // knob still answers at once). A jump to the corona reached full heat in 20 ms, faster than the auto-gain can
            // measure, and ran 5 dB loud for a moment; while it travels, and 0.3 s after, the measurement and the gain
            // follow in 10 ms instead of 0.3 and 0.5 s (settled, they are slow again, so the program does not pump).
            const double maxStep = ctl.autoGain ? 2.0 / rate : 1.0;
            mixG.target = clamp (ctl.mix, 0.0, 1.0);

            for (int i = 0; i < n; ++i)
            {
                if (travelPos != targetPos) travelPos += clamp (targetPos - travelPos, -maxStep, maxStep);
                posGlide.target = travelPos;
                if (travelPos != targetPos || ! posGlide.settled()) movingLeft = (int) (0.3 * rate);
                else if (movingLeft > 0) --movingLeft;
                if (--countdown <= 0)
                {
                    posGlide.next();
                    exactNow = (posGlide.settled() && ctl.exactKelvin >= 0.0) ? ctl.exactKelvin : -1.0;
                    update (false);
                    countdown = controlPeriod;
                }
                else posGlide.next();

                const double xl = L[i], xr = stereo ? R[i] : L[i];
                dryLat[0].push (xl); dryLat[1].push (xr);
                const double dl = dryLat[0].at (latency), dr = dryLat[1].at (latency);
                const double mix = mixG.next();

                // the whole path out of circuit: the delayed input, untouched
                if (identity())
                {
                    lat[0].push (xl); lat[1].push (xr);
                    drift[0].push (dl); drift[1].push (dr);
                    L[i] = dl;                                  // wet equals dry here, so the mix changes nothing
                    if (stereo) R[i] = dr;
                    trackPower (dl, dr, dl, dr);
                    continue;
                }

                double y[2] { xl, xr };

                // 1. spectral tilt: two shelves, like a blackbody cooling or heating
                if (tiltOn)
                {
                    for (int c = 0; c < 2; ++c) y[c] = highShelf[(size_t) c].process (lowShelf[(size_t) c].process (y[c]));
                    if (amt.tiltDb == 0.0 && lowShelf[0].quiet() && lowShelf[1].quiet() && highShelf[0].quiet() && highShelf[1].quiet())
                    { tiltOn = false; for (auto& s : lowShelf) s.reset(); for (auto& s : highShelf) s.reset(); }
                }

                // 2. thermal noise: power in proportion to T
                const double nz = noiseG.next();
                if (nz != 0.0) { y[0] += nz * rng[2].uniform(); y[1] += nz * rng[3].uniform(); }

                // 3. heat: oversampled saturation, folding, bit collapse; or the same delay without it
                lat[0].push (y[0]); lat[1].push (y[1]);
                const double sf = shapeFade.next();
                const double drive = amt.drive, tdrive = shapeTanh, sat = amt.sat, fold = amt.fold, q = shapeQ;
                const bool crush = amt.crush;
                auto shape = [&] (double u)
                {
                    double s = sat > 0.0 ? u + (std::tanh (drive * u) / tdrive - u) * sat : u;
                    if (fold > 0.0) s = s * (1.0 - 0.7 * fold) + 0.7 * fold * std::sin (u * pi * 0.5 * (1.0 + 5.0 * fold));
                    if (crush) s = std::round (s * q) / q;
                    return s;
                };
                for (int c = 0; c < 2; ++c)
                {
                    const double straight = lat[(size_t) c].at (latency);
                    if (sf > 0.0 || amt.shaping())
                    {
                        const double shaped = os[(size_t) c].process (y[c], shape);
                        y[c] = sf == 1.0 ? shaped : straight + (shaped - straight) * sf;
                    }
                    else y[c] = straight;
                }

                // ring modulation (ionized)
                const double rg = ringG.next();
                ringPhase += amt.ringHz / rate;
                if (ringPhase >= 1.0) ringPhase -= 1.0;
                if (rg != 0.0)
                {
                    const double m = std::sin (2.0 * pi * ringPhase);
                    for (auto& v : y) v = v * (1.0 - rg) + v * m * rg;
                }

                // 4. Brownian drift (written always, so it starts with history)
                drift[0].push (y[0]); drift[1].push (y[1]);
                const double mo = motionG.next();
                for (int c = 0; c < 2; ++c)
                {
                    auto& w = wander[(size_t) c];
                    w[2] += amt.rateHz * 0.5 / rate;
                    if (w[2] >= 1.0) { w[2] -= 1.0; w[0] = w[1]; w[1] = rng[(size_t) c].uniform(); }
                    if (mo != 0.0)
                    {
                        const double v = w[0] + (w[1] - w[0]) * (1.0 - std::cos (pi * w[2])) * 0.5;
                        const double d = clamp ((0.008 + amt.depthS * v) * rate, 1.0, 0.049 * rate);
                        y[c] = y[c] * (1.0 - 0.5 * mo) + drift[(size_t) c].read (d) * mo;
                    }
                }

                // 5. ice: four feedback combs at a free bar's modes, in parallel
                const double cg = crystalG.next();
                if (cg != 0.0 || tailComb)
                {
                    double sum[2] { 0, 0 }, peak = 0;
                    for (int c = 0; c < 2; ++c)
                        for (int k = 0; k < 4; ++k)
                        {
                            auto& l = combs[(size_t) c][(size_t) k];
                            const double out = l.read (combDelay[(size_t) k] - 1.0);
                            l.push (y[c] + amt.combFb * out);
                            sum[c] += out;
                            peak = std::max (peak, std::abs (out));
                        }
                    const double g = cg * (1.0 - amt.combFb) * 2.0;
                    if (g != 0.0) { y[0] += sum[0] * g; y[1] += sum[1] * g; }
                    tailComb = cg != 0.0 || peak > 1.0e-20;
                    if (! tailComb) for (auto& c : combs) for (auto& l : c) l.clear();
                }

                // 6. width (mid and side)
                const double wd = widthG.next();
                if (wd != 1.0 && stereo)
                {
                    const double m = 0.5 * (y[0] + y[1]), s = 0.5 * (y[0] - y[1]) * wd;
                    y[0] = m + s; y[1] = m - s;
                }

                // 7. the slow medium: echo at the speed of sound; at 0 K a loop with feedback exactly 1
                const double fz = freezeG.next(), ein = echoInG.next();
                double eret[2] { 0, 0 };
                if (ein != 0.0 || fz != 0.0 || tailEcho)
                {
                    echoD += (echoTarget - echoD) * echoGlideK;
                    if (fz == 1.0) echoD = std::round (echoTarget);
                    double peak = 0;
                    for (int c = 0; c < 2; ++c)
                    {
                        const double r = echo[(size_t) c].read (echoD - 1.0);
                        const double damped = absorb[(size_t) c].lp (r);
                        const double back = fz == 1.0 ? r : (fz == 0.0 ? damped : damped + (r - damped) * fz);
                        const double fb = fz == 1.0 ? 1.0 : amt.echoFb * (1.0 - fz) + fz;
                        echo[(size_t) c].push (y[c] * ein * (1.0 - fz) + back * fb);
                        eret[c] = back;
                        peak = std::max (peak, std::abs (back));
                    }
                    tailEcho = ein != 0.0 || fz != 0.0 || peak > 1.0e-20;
                    if (! tailEcho) { for (auto& l : echo) l.clear(); for (auto& a : absorb) a.reset(); }
                }

                // 8. the room: an FDN whose decay and brightness follow the phase; plasma crackles in it
                const double rv = revG.next();
                double rret[2] { 0, 0 };
                if (rv != 0.0 || fz != 0.0 || tailRoom)
                {
                    double inL = y[0] * rv * (1.0 - fz) + eret[0] * 0.5 * fz, inR = y[1] * rv * (1.0 - fz) + eret[1] * 0.5 * fz;
                    if (amt.fold > 0.0 && crackleRng.uniform() * 0.5 + 0.5 < amt.fold * 0.003)
                    {
                        const double k = crackleRng.uniform() * 0.8 * std::sqrt (pd) * rv;
                        inL += k; inR -= k;
                    }
                    room.process (inL, inR, rret[0], rret[1]);
                    tailRoom = rv != 0.0 || fz != 0.0 || room.energy() > 1.0e-20 || std::abs (rret[0]) + std::abs (rret[1]) > 1.0e-20;
                    if (! tailRoom) room.reset();
                }

                // the wet sum: the direct path (muted by the freeze) and the tails
                const double dg = directG.next();
                double wet[2];
                for (int c = 0; c < 2; ++c)
                {
                    wet[c] = dg == 1.0 ? y[c] : y[c] * dg;
                    if (eret[c] != 0.0) wet[c] += eret[c];
                    if (rret[c] != 0.0) wet[c] += rret[c];
                }

                // 9. auto-gain: the wet matched to the dry's power
                // (with nothing in the path but dying tails, it settles back to exactly 1)
                trackPower (dl, dr, wet[0], wet[1]);
                const bool quiet = amt.neutral() && ! tailEcho && ! tailComb && ! tailRoom;
                double want = 1.0;
                if (ctl.autoGain && ! quiet && pd > 1.0e-8 && pw > 1.0e-10)
                    want = clamp (std::sqrt (pd / pw), 0.0630957344480193, 3.981071705534972);   // -24 to +12 dB
                const double kNow = (want == 1.0 && (quiet || ! ctl.autoGain)) || movingLeft > 0 ? gainFastK : gainK;
                gainGlide += (want - gainGlide) * kNow;
                if (std::abs (gainGlide - 1.0) < 1.0e-9) gainGlide = 1.0;
                if (gainGlide != 1.0) { wet[0] *= gainGlide; wet[1] *= gainGlide; }

                // 10. mix (the wet path carries the direct sound, so a straight crossfade keeps the level)
                const double o0 = mix == 1.0 ? wet[0] : (mix == 0.0 ? dl : dl + (wet[0] - dl) * mix);
                const double o1 = mix == 1.0 ? wet[1] : (mix == 0.0 ? dr : dr + (wet[1] - dr) * mix);
                L[i] = stereo ? o0 : 0.5 * (o0 + o1);
                if (stereo) R[i] = o1;
            }
        }

        //==============================================================================
        double kelvinNow() const { return exactNow >= 0.0 ? exactNow : kelvinAt (posGlide.cur); }
        const Amounts& amounts() const { return amt; }
        double autoGainDb() const { return 20.0 * std::log10 (std::max (1.0e-12, gainGlide)); }
        bool frozen() const { return freezeG.cur == 1.0; }
        double tailSeconds() const { return amt.freeze ? 30.0 : std::max (amt.decayS * 1.2, amt.echoAmt > 0.0 ? amt.echoS * 30.0 : 0.0); }
        /** True when nothing is in the path: the output is the input, 32 samples later. */
        bool identity() const
        {
            return amt.neutral() && ! tiltOn && ! tailComb && ! tailEcho && ! tailRoom && shapeFade.cur == 0.0
                   && motionG.cur == 0.0 && crystalG.cur == 0.0 && echoInG.cur == 0.0 && revG.cur == 0.0 && ringG.cur == 0.0
                   && noiseG.cur == 0.0 && widthG.cur == 1.0 && directG.cur == 1.0 && freezeG.cur == 0.0 && gainGlide == 1.0;
        }

    private:
        double rate = 48000;
        Controls ctl;
        Amounts amt;
        Glide posGlide, mixG, motionG, crystalG, echoInG, revG, ringG, noiseG, widthG, directG, freezeG, shapeFade;
        double exactNow = -1.0;
        int countdown = 0;
        bool first = true, tiltOn = false, tailEcho = false, tailComb = false, tailRoom = false;
        std::array<Oversampler, 2> os;
        std::array<Line, 2> lat, dryLat, drift, echo;
        std::array<std::array<Line, 4>, 2> combs;
        std::array<double, 4> combDelay {};
        std::array<Shelf, 2> lowShelf, highShelf;
        std::array<OnePole, 2> absorb;
        Room room;
        std::array<Rng, 4> rng;
        Rng crackleRng;
        std::array<std::array<double, 3>, 2> wander {};
        double shapeTanh = 1.0, shapeQ = 32768.0;
        double ringPhase = 0, echoD = 0, echoTarget = 0, echoGlideK = 0.001;
        double pd = 0, pw = 0, powK = 0.001, gainGlide = 1.0, gainK = 0.001, powFastK = 0.001, gainFastK = 0.001, travelPos = 0.0;
        int movingLeft = 0;

        inline void trackPower (double dl, double dr, double wl, double wr)
        {
            const double k = movingLeft > 0 ? powFastK : powK;
            pd += (0.5 * (dl * dl + dr * dr) - pd) * k;
            pw += (0.5 * (wl * wl + wr * wr) - pw) * k;
            if (pd < 1.0e-30) pd = 0.0;
            if (pw < 1.0e-30) pw = 0.0;
        }

        void update (bool snapAll)
        {
            const double T = exactNow >= 0.0 ? exactNow : kelvinAt (posGlide.cur);
            amt = amountsAt (T, ctl.noise);
            if (amt.tiltDb != 0.0)
            {
                tiltOn = true;
                for (int c = 0; c < 2; ++c) { lowShelf[(size_t) c].set (false, 300.0, -0.5 * amt.tiltDb, rate); highShelf[(size_t) c].set (true, 2500.0, 0.5 * amt.tiltDb, rate); }
            }
            else
                for (int c = 0; c < 2; ++c) { lowShelf[(size_t) c].set (false, 300.0, 0.0, rate); highShelf[(size_t) c].set (true, 2500.0, 0.0, rate); }
            for (auto& a : absorb) a.setCutoff (amt.absorbHz, rate);
            room.set (amt.decayS, amt.revBrightHz);
            echoTarget = clamp (amt.echoS * rate, 2.0, 2.55 * rate);
            if (snapAll || echoD <= 0.0) echoD = echoTarget;

            const double crystal = amt.crystal;
            struct { Glide* g; double v; } t[] {
                { &motionG, amt.motion }, { &crystalG, crystal }, { &echoInG, amt.echoAmt }, { &revG, amt.rev }, { &ringG, amt.ring },
                { &noiseG, amt.noise }, { &widthG, amt.width }, { &directG, amt.freeze ? 0.0 : 1.0 }, { &freezeG, amt.freeze ? 1.0 : 0.0 },
                { &shapeFade, amt.shaping() ? 1.0 : 0.0 } };
            for (auto& x : t) { x.g->target = x.v; if (snapAll) x.g->snap (x.v); }
            if (snapAll) mixG.snap (clamp (ctl.mix, 0.0, 1.0));
            shapeTanh = std::tanh (amt.drive);
            shapeQ = std::pow (2.0, amt.bits - 1.0);
        }
    };
}
