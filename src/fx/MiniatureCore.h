#pragma once
/*  The Tonkori Miniatures' shared parts that need no JUCE (Build 64, item 64.2): the serial and the tolerances it
    sets, a seeded random source, and the small 64-bit building blocks the six effects share (biquads, one-pole and
    state-variable filters, a delay ring read between samples, a smoother).

    The serial is a 64-bit number. Everything an instance does differently from its siblings comes from it through
    hash (serial, salt): the same serial gives the same numbers on any machine, because the arithmetic is integer
    (SplitMix64) up to one exact conversion to a double. */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace tonkori::fx::mini
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double twoPi = 2.0 * pi;

    //==============================================================================
    /** SplitMix64 (Steele, Lea and Flood, 2014): one step of the sequence, and a hash of a serial with a salt. */
    inline std::uint64_t splitmix (std::uint64_t& s) noexcept
    {
        std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    inline std::uint64_t hash (std::uint64_t serial, std::uint64_t salt) noexcept
    {
        std::uint64_t s = serial ^ (salt * 0xD1B54A32D192ED03ull);
        splitmix (s);
        return splitmix (s);
    }
    /** [0, 1), from the top 53 bits: exact in a double. */
    inline double unit (std::uint64_t h) noexcept { return (double) (h >> 11) * (1.0 / 9007199254740992.0); }
    /** [-1, 1). */
    inline double bipolar (std::uint64_t h) noexcept { return unit (h) * 2.0 - 1.0; }

    /** A seeded random source for the DSP (the same seed, the same sequence, on any machine). */
    struct Rng
    {
        std::uint64_t s = 1;
        void seed (std::uint64_t v) noexcept { s = v; }
        double next() noexcept { return unit (splitmix (s)); }            // [0, 1)
        double bi() noexcept   { return bipolar (splitmix (s)); }         // [-1, 1)
        /** A sample of noise shaped like a Gaussian (the sum of four uniforms, unit variance). */
        double gauss() noexcept { return (next() + next() + next() + next() - 2.0) * 1.7320508075688772; }
    };

    //==============================================================================
    /** One of an instance's tolerances: a stated value and the band the serial keeps it in.
        relative: nominal × (1 ± band); otherwise nominal ± band (in the unit). */
    struct Tolerance
    {
        const char* name;
        const char* unit;
        double nominal, band;
        bool relative;
    };

    inline double toleranceValue (const Tolerance& t, std::uint64_t serial, int index) noexcept
    {
        const double u = bipolar (hash (serial, 0x70A0ull + (std::uint64_t) index));
        return t.relative ? t.nominal * (1.0 + t.band * u) : t.nominal + t.band * u;
    }
    inline bool insideBand (const Tolerance& t, double v) noexcept
    {
        const double lo = t.relative ? t.nominal * (1.0 - t.band) : t.nominal - t.band;
        const double hi = t.relative ? t.nominal * (1.0 + t.band) : t.nominal + t.band;
        return v >= std::min (lo, hi) - 1e-12 && v <= std::max (lo, hi) + 1e-12;
    }

    /** The serial as the plate shows it: sixteen hex digits in fours. */
    inline std::string serialText (std::uint64_t s)
    {
        char b[24];
        std::snprintf (b, sizeof b, "%04X-%04X-%04X-%04X", (unsigned) ((s >> 48) & 0xffff), (unsigned) ((s >> 32) & 0xffff),
                       (unsigned) ((s >> 16) & 0xffff), (unsigned) (s & 0xffff));
        return b;
    }
    /** Reads one back: sixteen hex digits, with or without dashes and spaces, either case. */
    inline bool parseSerial (const std::string& text, std::uint64_t& out)
    {
        std::uint64_t v = 0;
        int digits = 0;
        for (char c : text)
        {
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else if (c == '-' || c == ' ' || c == '\t') continue;
            else return false;
            if (++digits > 16) return false;
            v = (v << 4) | (std::uint64_t) d;
        }
        if (digits != 16) return false;
        out = v;
        return true;
    }

    //==============================================================================
    /** A biquad, transposed direct form II, in double. Designs after R. Bristow-Johnson's cookbook. */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() noexcept { z1 = z2 = 0; }
        /** (n for the numerator, d for the denominator: B0 and the like are <termios.h> macros on the Mac.) */
        void set (double n0, double n1, double n2, double d0, double d1, double d2) noexcept
        {
            b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
        }
        void lowpass (double f, double q, double rate) noexcept
        {
            const double w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void highpass (double f, double q, double rate) noexcept
        {
            const double w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void bandpass (double f, double q, double rate) noexcept      // 0 dB at the centre
        {
            const double w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set (al, 0, -al, 1 + al, -2 * c, 1 - al);
        }
        void peak (double f, double q, double db, double rate) noexcept
        {
            const double A = std::pow (10.0, db / 40.0), w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), al = std::sin (w) / (2.0 * q);
            set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
        void highShelf (double f, double db, double rate) noexcept    // shelf slope 1
        {
            const double A = std::pow (10.0, db / 40.0), w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), s = std::sin (w);
            const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
            set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                 (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
        }
        void lowShelf (double f, double db, double rate) noexcept
        {
            const double A = std::pow (10.0, db / 40.0), w = twoPi * std::min (f, 0.49 * rate) / rate, c = std::cos (w), s = std::sin (w);
            const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
            set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                 (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
        }
        /** |H| at f, as a ratio. */
        double magnitude (double f, double rate) const noexcept
        {
            const double w = twoPi * f / rate;
            const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
            const double nr = b0 + b1 * cr + b2 * c2r, ni = b1 * ci + b2 * c2i;
            const double dr = 1 + a1 * cr + a2 * c2r, di = a1 * ci + a2 * c2i;
            return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
        }
    };

    /** Butterworth Q for the k-th of n/2 sections of an n-th order filter (n even). */
    inline double butterQ (int n, int k) noexcept { return 1.0 / (2.0 * std::cos (pi * (2.0 * k + 1.0) / (2.0 * n))); }

    /** A first-order lowpass (bilinear, exact cutoff), double. */
    struct Pole
    {
        double a = 0, b = 1, z = 0;     // y = b (x + x1) - a y1, written in TPT form
        double g = 1;
        void set (double f, double rate) noexcept { g = std::tan (pi * std::min (f, 0.49 * rate) / rate); }
        inline double lowpass (double x) noexcept
        {
            const double v = (x - z) * g / (1.0 + g);
            const double y = v + z;
            z = y + v;
            return y;
        }
        void reset (double v = 0) noexcept { z = v; }
    };

    /** A state-variable filter (Zavalishin's topology-preserving form), double: safe to retune every sample, and far
        quieter than a biquad at low frequencies (a biquad's rounding is amplified as its poles near z = 1; this one's
        is not), so it is the one used below a few hundred hertz. */
    struct Svf
    {
        double ic1 = 0, ic2 = 0, g = 0.1, k = 1, a1 = 0, a2 = 0, a3 = 0, m1 = 0;
        /** A bell: db at f, bandwidth from q (Simper's form). */
        void bell (double f, double q, double db, double rate) noexcept
        {
            const double A = std::pow (10.0, db / 40.0);
            set (f, q * A, rate);
            m1 = k * (A * A - 1.0);
        }
        inline double processBell (double x) noexcept { return x + m1 * process (x).band; }
        void set (double f, double q, double rate) noexcept
        {
            g = std::tan (pi * std::clamp (f, 5.0, 0.49 * rate) / rate);
            k = 1.0 / std::max (q, 0.05);
            a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        struct Out { double low, band, high; };
        inline Out process (double x) noexcept
        {
            const double v3 = x - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            return { v2, v1, x - k * v1 - v2 };
        }
        void reset() noexcept { ic1 = ic2 = 0; }
    };

    /** A delay ring in double, a power of two long: whole-sample taps and Hermite reads between samples. */
    struct DelayRing
    {
        std::vector<double> buf;
        std::uint32_t mask = 0, pos = 0;

        void prepare (std::size_t atLeast)
        {
            std::size_t n = 4;
            while (n < atLeast + 4) n <<= 1;
            buf.assign (n, 0.0);
            mask = (std::uint32_t) (n - 1);
            pos = 0;
        }
        void clear() noexcept { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }   // the write position too, as prepare() leaves it: a reset line reads as a fresh one, bit for bit
        std::size_t size() const noexcept { return buf.size(); }
        inline void push (double x) noexcept { pos = (pos + 1) & mask; buf[pos] = x; }
        /** d samples ago (0 = the newest). */
        inline double tap (std::uint32_t d) const noexcept { return buf[(pos - d) & mask]; }
        /** d samples ago, d fractional (d >= 1 for a read that never reaches past the newest sample). */
        inline double read (double d) const noexcept
        {
            const double fl = std::floor (d);
            const double t = d - fl;
            const std::uint32_t i = (std::uint32_t) (std::int64_t) fl;
            const double y0 = buf[(pos - i + 1) & mask], y1 = buf[(pos - i) & mask], y2 = buf[(pos - i - 1) & mask], y3 = buf[(pos - i - 2) & mask];
            // Hermite between y1 (d = i) and y2 (d = i + 1)
            const double c0 = y1, c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + c0;
        }
    };

    /** A value that glides to its target in about the time given (a one-pole, double). */
    struct Slew
    {
        double v = 0, target = 0, coef = 0;
        void prepare (double seconds, double rate) noexcept { coef = std::exp (-1.0 / std::max (1.0, seconds * rate)); }
        void jump (double x) noexcept { v = target = x; }
        inline double next() noexcept
        {
            v = target + (v - target) * coef;
            if (std::abs (v - target) < 1e-15 * std::max (1.0, std::abs (target))) v = target;
            return v;
        }
        bool settled() const noexcept { return v == target; }
    };

    /** A linear ramp from where it is to a target over a set number of samples (crossfades, hands). */
    struct Ramp
    {
        double v = 0, step = 0, goal = 0;
        int left = 0;
        void to (double target, int samples) noexcept
        {
            goal = target;
            if (samples <= 0) { v = target; left = 0; step = 0; return; }
            step = (target - v) / samples;
            left = samples;
        }
        inline double next() noexcept
        {
            if (left > 0) { v += step; if (--left == 0) v = goal; }     // lands on the target exactly
            return v;
        }
        bool moving() const noexcept { return left > 0; }
    };

    /** Equal-power crossfade weights for t in [0, 1]. */
    inline void equalPower (double t, double& a, double& b) noexcept
    {
        t = std::clamp (t, 0.0, 1.0);
        a = std::cos (0.5 * pi * t);
        b = std::sin (0.5 * pi * t);
    }

    /** A soft clip that is the identity's slope at zero and never exceeds 1 (tanh, in double). */
    inline double soft (double x) noexcept { return std::tanh (x); }
}
