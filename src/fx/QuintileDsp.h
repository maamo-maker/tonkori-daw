#pragma once
/*  Quintile's DSP (Tonkori Miniatures, stage 2): plucked strings over one hollow body, with five open strings that
    ring in sympathy. Standard C++ doubles, no JUCE.

    The physics borrowed, and where the mapping stops:
    - Each string is a digital waveguide (one loop: a delay line, a loss filter, a stiffness allpass and a tuning
      allpass). A wave on a string returns to where it started once a period, a little weaker and, at high partials,
      a little faster; the loop does the same. The loop's delay at the fundamental is set to the period exactly (the
      phase delay of each filter at the fundamental is computed and the tuning allpass carries the rest), so a string
      plays in tune to well under a cent.
    - The loss filter is [c, 1 - 2c, c]: linear phase (one sample of delay at every frequency, so it never detunes),
      losing more at high partials than at low, as a real string does. Its gain is set so the fundamental falls 60 dB
      in the decay time asked for.
    - The pluck sets the string's first shape: a triangle with its apex where the string is plucked. A pluck at the
      point 1/n along the string leaves out every n-th harmonic (a pluck at the middle has no even harmonics). A
      thumb rounds the apex (fewer high harmonics); a nail keeps it sharp.
    - The open strings are the same waveguides, lightly damped, driven by what the played strings put into the
      bridge. A driven string rings where the drive has energy at its own partials: a played note that shares a
      partial with an open string sets it ringing; one that shares none hardly moves it.
    - The body is a bank of resonances (an air mode and the top's modes) the strings sound through. It is not a model
      of any one instrument: the resonances are placed as a small hollow body's are, and the serial moves the air
      mode a little, as two bodies of one design differ.
    - Where it stops: the strings move in one plane, the bridge drives the open strings and not back, there is no
      fret or finger noise, and the body does not radiate. */

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace tonkori::fx::quintile
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double lowestHz = 25.0;            // the longest string the delay lines allow for (below C1)
    constexpr int openStrings = 5;

    /** Phase delay, in samples, of the first-order allpass (a + z^-1) / (1 + a z^-1) at w radians a sample. */
    inline double allpassDelay (double a, double w)
    {
        const std::complex<double> z1 = std::polar (1.0, -w);
        const auto h = (a + z1) / (1.0 + a * z1);
        double ph = -std::arg (h);
        while (ph < 0.0) ph += 2.0 * pi;
        return ph / w;
    }

    /** The allpass coefficient whose phase delay at w is d samples (d in [0.5, 1.5)); bisection, to 1e-12 samples. */
    inline double allpassFor (double d, double w)
    {
        double lo = -0.999999, hi = 0.999999;             // the delay falls as the coefficient rises
        for (int i = 0; i < 60; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            if (allpassDelay (mid, w) > d) lo = mid; else hi = mid;
        }
        return 0.5 * (lo + hi);
    }

    struct Allpass
    {
        double a = 0.0, x1 = 0.0, y1 = 0.0;
        double tick (double x) noexcept { const double y = a * x + x1 - a * y1; x1 = x; y1 = y; return y; }
        void clear() noexcept { x1 = y1 = 0.0; }
    };

    /** One waveguide string. */
    struct String
    {
        std::vector<double> line;                           // made in prepare, never on the audio thread
        int length = 64, pos = 0;
        double c = 0.15, gain = 0.999, f1 = 0.0, f2 = 0.0;
        Allpass stiff, tuning;
        double hz = 110.0, last = 0.0, periodNow = 64.0;

        void prepare (double fs)
        {
            line.assign ((size_t) (fs / lowestHz) + 8, 0.0);
            clear();
        }
        void clear() noexcept
        {
            std::fill (line.begin(), line.end(), 0.0);
            f1 = f2 = last = 0.0;
            stiff.clear(); tuning.clear();
            pos = 0;
        }

        /** Tunes the loop to hz exactly at its fundamental. stiffness 0 to 1 (inharmonicity), c the loss filter's
            outer tap (0 to 0.25: more is darker), t60 the fundamental's decay time in seconds. */
        void tune (double fs, double frequency, double stiffness, double lossC, double t60) noexcept
        {
            hz = std::clamp (frequency, lowestHz, fs * 0.45);
            c = std::clamp (lossC, 0.0, 0.25);
            const double w = 2.0 * pi * hz / fs;
            stiff.a = -0.6 * std::clamp (stiffness, 0.0, 1.0);          // a negative coefficient: highs go round faster
            const double period = fs / hz;
            periodNow = period;
            const double rest = period - 1.0 - allpassDelay (stiff.a, w);  // what the line and the tuning allpass carry
            int L = (int) std::floor (rest - 0.5);
            L = std::clamp (L, 2, (int) line.size() - 1);
            const double d = rest - L;
            tuning.a = allpassFor (std::clamp (d, 0.5, 1.5), w);
            if (L != length) { length = L; pos %= length; }
            const double fir = std::abs (1.0 - 2.0 * c + 2.0 * c * std::cos (w));
            const double rho = std::pow (10.0, -3.0 / (hz * std::max (0.005, t60)));
            gain = std::min (0.999999, rho / std::max (1e-9, fir));
        }

        /** Its decay only (the pitch kept): the key lifted, a damper on it. */
        void setDecay (double fs, double t60) noexcept
        {
            const double w = 2.0 * pi * hz / fs;
            const double fir = std::abs (1.0 - 2.0 * c + 2.0 * c * std::cos (w));
            const double rho = std::pow (10.0, -3.0 / (hz * std::max (0.005, t60)));
            gain = std::min (0.999999, rho / std::max (1e-9, fir));
        }

        /** Writes the first shape: a triangle with its apex at `at` (0 to 1 along the string), `amp` high, rounded by
            a moving average `round` of the period wide (0: a sharp nail), without its mean (no DC in the loop). It is
            laid over the loop's whole period (the line and what its filters hold), and the filters are primed as if
            it had already been going round, so the first period is the shape and nothing else: plucked at the middle,
            no even harmonic from the first sample. The loop is linear, so on a sounding string the pluck adds. */
        void pluck (double at, double amp, double round) noexcept
        {
            const double beta = std::clamp (at, 0.02, 0.98);
            const double width = std::clamp (round, 0.0, 0.45);
            // the zero-mean triangle's running integral (periodic, zero at 0, beta and 1): a box average from it exactly
            auto integral = [beta, amp] (double ph)
            {
                ph -= std::floor (ph);
                if (ph <= beta) return amp * ph * ph / (2.0 * beta) - amp * ph * 0.5;
                const double up = (ph - ph * ph * 0.5) - (beta - beta * beta * 0.5);
                return amp / (1.0 - beta) * up - amp * 0.5 * (ph - beta);
            };
            auto shapeAt = [&] (double ph)
            {
                if (width < 1.0e-6)
                {
                    ph -= std::floor (ph);
                    return (ph <= beta ? amp * ph / beta : amp * (1.0 - ph) / (1.0 - beta)) - amp * 0.5;
                }
                return (integral (ph + width) - integral (ph - width)) / (2.0 * width);
            };
            const double period = periodNow;
            // prime the filters: the shape's last stretch of a period through them, from rest (their response to it adds)
            double g1 = 0, g2 = 0;
            Allpass s2 { stiff.a }, t2 { tuning.a };
            const int pre = 96;
            for (int n = -pre; n < 0; ++n)
            {
                const double x = shapeAt ((n + 0.5) / period);
                const double lossy = gain * (c * x + (1.0 - 2.0 * c) * g1 + c * g2);
                g2 = g1; g1 = x;
                t2.tick (s2.tick (lossy));
            }
            f1 += g1; f2 += g2;
            stiff.x1 += s2.x1; stiff.y1 += s2.y1;
            tuning.x1 += t2.x1; tuning.y1 += t2.y1;
            for (int i = 0; i < length; ++i) line[(size_t) ((pos + i) % length)] += shapeAt ((i + 0.5) / period);
        }

        /** One sample: what reaches the bridge now; `drive` is added into the loop (the bridge's push). */
        inline double tick (double drive) noexcept
        {
            const double x = line[(size_t) pos];
            const double lossy = gain * (c * x + (1.0 - 2.0 * c) * f1 + c * f2);
            f2 = f1; f1 = x;
            const double y = tuning.tick (stiff.tick (lossy));
            line[(size_t) pos] = y + drive;
            if (++pos >= length) pos = 0;
            last = x;
            return x;
        }

        /** The string's shape now (the line from its oldest sample), `points` values, for the picture. */
        template <typename Out>
        void shape (Out&& out, int points) const
        {
            for (int i = 0; i < points; ++i) out (i, line[(size_t) ((pos + (int) ((double) i * length / points)) % length)]);
        }
    };

    /** A two-pole resonance (the body's modes): a band-pass with zeros at DC and Nyquist, its peak gain g. */
    struct Mode
    {
        double b0 = 0.0, a1 = 0.0, a2 = 0.0, x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        void set (double fs, double hz, double q, double g) noexcept
        {
            const double w = 2.0 * pi * hz / fs, r = std::exp (-w / (2.0 * q));
            a1 = -2.0 * r * std::cos (w); a2 = r * r;
            b0 = g * (1.0 - r * r) * 0.5;
        }
        double tick (double x) noexcept
        {
            const double y = b0 * (x - x2) - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
        void clear() noexcept { x1 = x2 = y1 = y2 = 0.0; }
    };

    /** The hollow body: the air mode and the top's modes, as ratios of the air mode, with their widths and levels. */
    struct BodyMode { double ratio, q, gain; };
    inline const std::array<BodyMode, 8>& bodyModes()
    {
        static const std::array<BodyMode, 8> m { { { 1.00, 14.0, 1.00 }, { 2.05, 22.0, 0.80 }, { 2.62, 25.0, 0.60 }, { 3.90, 28.0, 0.45 },
                                                    { 5.40, 30.0, 0.35 }, { 7.10, 32.0, 0.25 }, { 11.5, 30.0, 0.18 }, { 23.0, 25.0, 0.12 } } };
        return m;
    }
    constexpr double airModeHz = 102.0;

    /** The open strings' tunings: five notes each (MIDI), from sources (docs/MINIATURES-STAGE2.md has them). */
    struct Tuning { const char* name; std::array<int, openStrings> notes; };
    inline const std::array<Tuning, 4>& tunings()
    {
        // the five-string banjo's tunings, low string to high, the short fifth string (g4 or a4) last
        static const std::array<Tuning, 4> t { { { "Open G (g D G B D)", { 50, 55, 59, 62, 67 } },
                                                 { "C (g C G B D)", { 48, 55, 59, 62, 67 } },
                                                 { "Sawmill (g D G C D)", { 50, 55, 60, 62, 67 } },
                                                 { "Open D (a D F# A D)", { 50, 54, 57, 62, 69 } } } };
        return t;
    }

    /** The settings, read once a block. */
    struct Controls
    {
        double pluck = 0.3;         // 0: a thumb at the middle; 1: a nail by the bridge
        double body = 0.5;          // 0: the strings alone; 1: through the body in full
        double sympathy = 0.3;      // how much the open strings are driven and heard
        double decay = 4.0;         // seconds: C3's fundamental falls 60 dB
        int tuning = 0, key = 0;    // the open strings' tuning, transposed by key semitones
        bool strum = false;
        double stiffness = 0.15;    // the strings' inharmonicity (set by the serial within its band)
        std::array<double, openStrings> openCents {};    // each open string's fine tuning (the serial)
        double airScale = 1.0;      // the body's air mode, as the serial places it
    };

    constexpr double referenceHz = 130.8127826502993;   // C3: the note Decay is stated for
    /** The decay a note at hz has when C3's is t60: higher notes ring for less, as on a real string. */
    inline double decayAt (double t60, double hz) { return t60 * std::sqrt (referenceHz / std::max (20.0, hz)); }
    constexpr double releaseSeconds = 0.12;            // a lifted key's damper: the fundamental falls 60 dB in this
    constexpr double openT60 = 9.0;                    // the open strings, ringing free
    constexpr double strumGapSeconds = 0.014;          // between one open string and the next in a strum
    constexpr double strumRestSeconds = 0.30;          // the open strings damped again after a strum is let go

    /** The pluck's position along the string and its roundness, from the Pluck control. */
    inline double pluckPosition (double p) { return 0.5 - 0.44 * std::clamp (p, 0.0, 1.0); }    // the middle to near the bridge
    inline double pluckRound (double p)    { return 0.08 * (1.0 - std::clamp (p, 0.0, 1.0)); }   // a thumb rounds; a nail does not
    inline double lossFor (double p)       { return 0.22 - 0.12 * std::clamp (p, 0.0, 1.0); }   // a nail leaves more highs
}
