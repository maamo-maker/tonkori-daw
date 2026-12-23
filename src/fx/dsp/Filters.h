#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <complex>

/*  Filters for the Tonkori processors.

    Every second-order section is designed in double precision with "matched" coefficients: the
    poles are placed by impulse invariance and the zeros are solved so the digital magnitude equals
    the analog prototype exactly at DC, at Nyquist and at the band's own frequency. The usual
    bilinear design squeezes everything above ~10 kHz towards Nyquist (a 16 kHz bell at 44.1 kHz
    comes out narrow and lopsided); these curves keep the analog shape up to the top of the band
    at any sample rate, which is what the precision EQ is about.

    (Square roots are guarded with max(0, ...): on Apple silicon the compiler fuses a*a + b into
    one rounding (FMA), so a difference that is exactly zero on paper can come out as -1e-17.)

    Identity used: any biquad's |H(e^jw)|^2 = (B0 p0 + B1 p1 + B2 p2) / (A0 p0 + A1 p1 + A2 p2)
    with p1 = sin^2(w/2), p0 = 1 - p1, p2 = 4 p0 p1, B0 = (b0+b1+b2)^2, B1 = (b0-b1+b2)^2,
    B2 = -4 b0 b2 (and likewise for a). */

namespace tonkori::fx::dsp
{
    inline double dbToGain (double db) noexcept   { return std::pow (10.0, db / 20.0); }
    inline double gainToDb (double g) noexcept    { return g > 1e-30 ? 20.0 * std::log10 (g) : -600.0; }
    constexpr double pi = 3.14159265358979323846;

    struct Coeffs
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // a0 = 1

        /** |H| at a frequency (Hz). */
        double magnitude (double hz, double rate) const noexcept
        {
            const double w = 2.0 * pi * hz / rate;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
            const auto num = b0 + b1 * z1 + b2 * z2;
            const auto den = 1.0 + a1 * z1 + a2 * z2;
            return std::abs (num / den);
        }
    };

    enum class Shape { bell, lowShelf, highShelf, highPass, lowPass, notch, bandPass, allPass };

    namespace detail
    {
        /** Analog |H(j W)|^2 of a normalised prototype; W and w0 in radians per sample. */
        struct Analog
        {
            Shape shape; double w0, q, g;   // g = linear gain (bell / shelves)

            double mag2 (double W) const noexcept
            {
                const double x = W / w0, x2 = x * x;
                const double re = 1.0 - x2;
                switch (shape)
                {
                    case Shape::bell:
                    {
                        const double A = std::sqrt (g);
                        const double nb = x * A / q, db = x / (A * q);
                        return (re * re + nb * nb) / (re * re + db * db);
                    }
                    case Shape::lowShelf:
                    {
                        // RBJ prototype: A (s^2 + sqrt(A)/Q s + A) / (A s^2 + sqrt(A)/Q s + 1)
                        const double A = std::sqrt (g), sA = std::sqrt (A);
                        const double nr = A - x2, ni = sA * x / q;
                        const double dr = 1.0 - A * x2, di = sA * x / q;
                        return A * A * (nr * nr + ni * ni) / (dr * dr + di * di);
                    }
                    case Shape::highShelf:
                    {
                        const double A = std::sqrt (g), sA = std::sqrt (A);
                        const double nr = 1.0 - A * x2, ni = sA * x / q;   // A (A s^2 + sqrt(A)/Q s + 1) / (s^2 + sqrt(A)/Q s + A)
                        const double dr = A - x2, di = sA * x / q;
                        return A * A * (nr * nr + ni * ni) / (dr * dr + di * di);
                    }
                    case Shape::highPass:  return (x2 * x2) / (re * re + x2 / (q * q));
                    case Shape::lowPass:   return 1.0 / (re * re + x2 / (q * q));
                    case Shape::bandPass:  return (x2 / (q * q)) / (re * re + x2 / (q * q));
                    case Shape::notch:     return (re * re) / (re * re + x2 / (q * q));
                    case Shape::allPass:   return 1.0;
                }
                return 1.0;
            }

            /** Pole frequency and Q of the prototype's denominator. */
            void poles (double& wp, double& qp) const noexcept
            {
                wp = w0; qp = q;
                if (shape == Shape::bell)           { qp = q * std::sqrt (g); }
                else if (shape == Shape::lowShelf)  { const double A = std::sqrt (g); wp = w0 / std::sqrt (A); qp = q; }
                else if (shape == Shape::highShelf) { const double A = std::sqrt (g); wp = w0 * std::sqrt (A); qp = q; }
            }
        };

        inline void matchedPoles (double wp, double qp, double& a1, double& a2) noexcept
        {
            const double zeta = 1.0 / (2.0 * qp);
            const double e = std::exp (-zeta * wp);
            if (zeta <= 1.0) a1 = -2.0 * e * std::cos (std::sqrt (1.0 - zeta * zeta) * wp);
            else             a1 = -2.0 * e * std::cosh (std::sqrt (zeta * zeta - 1.0) * wp);
            a2 = e * e;
        }
    }

    namespace detail
    {
        /** Five-point magnitude fit (poles free): |H|^2 equals the prototype at DC, Nyquist,
            the band frequency and two points either side. Returns false if the result is not
            a stable, realisable biquad. */
        inline bool fitFivePoint (const Analog& an, double w0, Coeffs& c, int variant)
        {
            static constexpr double lo[3] = { 0.5, 0.7, 0.3 }, hi[3] = { 0.5, 0.3, 0.7 };
            const double wm = juce::jmin (w0, 0.92 * pi);
            const double ws[5] = { 0.0, wm * lo[variant], wm, wm + hi[variant] * (pi - wm), pi };
            double M[5][6];
            for (int i = 0; i < 5; ++i)
            {
                const double p1 = std::pow (std::sin (ws[i] * 0.5), 2.0), p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;
                const double T = an.mag2 (ws[i]);
                M[i][0] = p0; M[i][1] = p1; M[i][2] = p2; M[i][3] = -T * p1; M[i][4] = -T * p2; M[i][5] = T * p0;
            }
            for (int col = 0; col < 5; ++col)
            {
                int piv = col;
                for (int r = col + 1; r < 5; ++r) if (std::abs (M[r][col]) > std::abs (M[piv][col])) piv = r;
                for (int k = 0; k < 6; ++k) std::swap (M[col][k], M[piv][k]);
                if (std::abs (M[col][col]) < 1e-300) return false;
                for (int r = 0; r < 5; ++r)
                    if (r != col)
                    {
                        const double f = M[r][col] / M[col][col];
                        for (int k = col; k < 6; ++k) M[r][k] -= f * M[col][k];
                    }
            }
            double x[5];
            for (int i = 0; i < 5; ++i) x[i] = M[i][5] / M[i][i];
            const double B0 = x[0], B1 = x[1], A1 = x[3], A2 = x[4];
            double B2 = x[2];
            if (A1 < 0 || B0 < 0 || B1 < 0) return false;
            const double u = 1.0, v = std::sqrt (A1);
            const double disc = 4.0 * (u + v) * (u + v) + 16.0 * A2;
            if (disc < 0) return false;
            const double sk = (2.0 * (u + v) + std::sqrt (disc)) / 8.0;
            const double a2 = (u + v) / (2.0 * sk) - 1.0, a1 = (u - v) / (2.0 * sk);
            if (! (std::abs (a2) < 0.99999 && std::abs (a1) < 1.0 + a2)) return false;
            const double sB0 = std::sqrt (B0) / sk, sB1 = std::sqrt (B1) / sk;
            B2 /= sk * sk;
            const double W = 0.5 * (sB0 + sB1);
            B2 = juce::jmax (B2, -W * W);
            c.b0 = 0.5 * (W + std::sqrt (juce::jmax (0.0, W * W + B2)));
            c.b1 = 0.5 * (sB0 - sB1);
            c.b2 = std::abs (c.b0) > 1e-300 ? -B2 / (4.0 * c.b0) : 0.0;
            c.a1 = a1; c.a2 = a2;
            return std::isfinite (c.b0) && std::isfinite (c.b1) && std::isfinite (c.b2);
        }

        /** Worst |dB| difference from the prototype over the audible band (where it is above -40 dB). */
        inline double worstError (const Analog& an, const Coeffs& c, double rate)
        {
            double worst = 0.0;
            const double top = juce::jmin (20000.0, rate * 0.49);
            for (int i = 0; i < 28; ++i)
            {
                const double f = 20.0 * std::pow (top / 20.0, i / 27.0);
                const double a = an.mag2 (2.0 * pi * f / rate);
                if (a < 1e-4) continue;
                const double m = c.magnitude (f, rate);
                worst = juce::jmax (worst, std::abs (20.0 * std::log10 (juce::jmax (1e-30, m)) - 10.0 * std::log10 (a)));
            }
            return worst;
        }
    }

    /** Matched second-order design. freq in Hz, q > 0, gainDb for bell and shelves. */
    inline Coeffs design (Shape shape, double freq, double q, double gainDb, double rate);

    inline Coeffs designMatched (Shape shape, double freq, double q, double gainDb, double rate)
    {
        Coeffs c;
        freq = juce::jlimit (1.0, rate * 0.4999, freq);
        q = juce::jlimit (0.025, 1000.0, q);
        const double w0 = 2.0 * pi * freq / rate;

        if (shape == Shape::allPass)
        {
            // Bilinear all-pass (its magnitude is exactly 1 everywhere; the phase is what matters).
            const double K = std::tan (w0 * 0.5), n = 1.0 / (1.0 + K / q + K * K);
            c.b0 = (1.0 - K / q + K * K) * n; c.b1 = 2.0 * (K * K - 1.0) * n; c.b2 = 1.0;
            c.a1 = c.b1; c.a2 = c.b0;
            return c;
        }

        detail::Analog an { shape, w0, q, dbToGain (gainDb) };
        double wp, qp;
        an.poles (wp, qp);
        detail::matchedPoles (wp, qp, c.a1, c.a2);

        if (shape == Shape::notch)
        {
            // Zeros exactly on the unit circle at f0, unity gain at DC.
            const double cw = std::cos (w0);
            const double dc = (1.0 + c.a1 + c.a2) / (2.0 - 2.0 * cw);
            c.b0 = dc; c.b1 = -2.0 * cw * dc; c.b2 = dc;
            return c;
        }

        const double A0 = (1.0 + c.a1 + c.a2) * (1.0 + c.a1 + c.a2);
        const double A1 = (1.0 - c.a1 + c.a2) * (1.0 - c.a1 + c.a2);
        const double A2 = -4.0 * c.a2;

        // Match at DC, at Nyquist and at f0 (for shelves and pass filters near Nyquist, at a
        // point inside the band so the three points stay distinct).
        const double wm = juce::jmin (w0, 0.9 * pi);
        const double p1 = std::pow (std::sin (wm * 0.5), 2.0), p0 = 1.0 - p1, p2 = 4.0 * p0 * p1;

        const double B0 = an.mag2 (0.0) * A0;
        const double B1 = an.mag2 (pi) * A1;
        const double target = an.mag2 (wm) * (A0 * p0 + A1 * p1 + A2 * p2);
        double B2 = (target - B0 * p0 - B1 * p1) / p2;

        const double sB0 = std::sqrt (juce::jmax (0.0, B0)), sB1 = std::sqrt (juce::jmax (0.0, B1));
        const double W = 0.5 * (sB0 + sB1);
        B2 = juce::jmax (B2, -W * W);   // keep the numerator realisable
        c.b0 = 0.5 * (W + std::sqrt (juce::jmax (0.0, W * W + B2)));
        c.b1 = 0.5 * (sB0 - sB1);
        c.b2 = (std::abs (c.b0) > 1e-300) ? -B2 / (4.0 * c.b0) : 0.0;
        return c;
    }

    /** Best of the matched design and the five-point fits, for bands in the top octaves
        (below rate/8 the matched design is already within a few hundredths of a dB). */
    inline Coeffs design (Shape shape, double freq, double q, double gainDb, double rate)
    {
        // Cuts are the exact inverse of the matching boost (true of these analog prototypes),
        // and a boost's poles are better behaved, so cuts are designed as inverted boosts.
        if (gainDb < 0.0 && (shape == Shape::bell || shape == Shape::lowShelf || shape == Shape::highShelf))
        {
            const auto b = design (shape, freq, q, -gainDb, rate);
            Coeffs c;
            const double n = 1.0 / b.b0;
            c.b0 = n; c.b1 = b.a1 * n; c.b2 = b.a2 * n;
            c.a1 = b.b1 * n; c.a2 = b.b2 * n;
            if (std::abs (c.a2) < 1.0 && std::abs (c.a1) < 1.0 + c.a2) return c;
            return designMatched (shape, freq, q, gainDb, rate);   // (never seen; kept as a guard)
        }

        auto c = designMatched (shape, freq, q, gainDb, rate);
        if (shape == Shape::notch || shape == Shape::allPass || freq < rate / 8.0) return c;

        const double f = juce::jlimit (1.0, rate * 0.4999, freq);
        detail::Analog an { shape, 2.0 * pi * f / rate, juce::jlimit (0.025, 1000.0, q), dbToGain (gainDb) };
        double best = detail::worstError (an, c, rate);
        for (int v = 0; v < 3 && best > 0.02; ++v)
        {
            Coeffs t;
            if (detail::fitFivePoint (an, an.w0, t, v))
            {
                const double e = detail::worstError (an, t, rate);
                if (e < best) { best = e; c = t; }
            }
        }
        return c;
    }

    /** First-order sections (6 dB/oct), matched pole, exact at DC and Nyquist. */
    inline Coeffs designFirstOrder (bool highPass, double freq, double rate)
    {
        Coeffs c;
        freq = juce::jlimit (1.0, rate * 0.4999, freq);
        const double w0 = 2.0 * pi * freq / rate;
        const double p = std::exp (-w0);
        c.a1 = -p; c.a2 = 0.0;
        // analog |H|^2 at Nyquist: LP 1/(1+(pi/w0)^2), HP (pi/w0)^2/(1+(pi/w0)^2)
        const double r = pi / w0, lpNyq = std::sqrt (1.0 / (1.0 + r * r)), hpNyq = std::sqrt (r * r / (1.0 + r * r));
        if (highPass)
        {
            // H(z) = (b0 + b1 z^-1)/(1 - p z^-1), zero at DC
            const double g = hpNyq * (1.0 + p) / 2.0;
            c.b0 = g; c.b1 = -g;
        }
        else
        {
            // DC gain 1, Nyquist gain lpNyq: b0 + b1 = 1 - p, b0 - b1 = lpNyq (1 + p)
            c.b0 = 0.5 * ((1.0 - p) + lpNyq * (1.0 + p));
            c.b1 = 0.5 * ((1.0 - p) - lpNyq * (1.0 + p));
        }
        return c;
    }

    /** Transposed direct form II in double precision. */
    struct Biquad
    {
        Coeffs c;
        double s1 = 0, s2 = 0;

        void reset() noexcept { s1 = s2 = 0; }

        inline double process (double x) noexcept
        {
            const double y = c.b0 * x + s1;
            s1 = c.b1 * x - c.a1 * y + s2;
            s2 = c.b2 * x - c.a2 * y;
            return y;
        }
    };

    /** Butterworth section Qs for an order (pairs; an odd order adds a first-order section). */
    /** The Q of each second-order section of an order-N Butterworth filter, lowest first. Each complex pole pair sits
        at an angle from the negative real axis of (2k + 1) pi / 2N for an even order, and (k + 1) pi / N for an odd
        order (whose real pole is the first-order section). Build 57: odd orders used the even formula, which gave the
        18 dB/oct filter a section Q of 0.577 instead of 1.0, so it was 7.8 dB down at its frequency instead of 3. */
    inline std::vector<double> butterworthQs (int order)
    {
        std::vector<double> qs;
        for (int k = 0; k < order / 2; ++k)
        {
            const double angle = order % 2 == 0 ? pi * (2.0 * k + 1.0) / (2.0 * order) : pi * (k + 1.0) / order;
            qs.push_back (1.0 / (2.0 * std::cos (angle)));
        }
        return qs;
    }

    /** One EQ band as designed sections (1 to 4 biquads, for steep pass filters). */
    struct BandDesign
    {
        std::array<Coeffs, 4> sections;
        int count = 0;

        double magnitude (double hz, double rate) const noexcept
        {
            double m = 1.0;
            for (int i = 0; i < count; ++i) m *= sections[(size_t) i].magnitude (hz, rate);
            return m;
        }
    };

    /** slopeDb 6/12/18/24/36/48 for the pass filters (q applies to the 12 dB section). */
    inline BandDesign designBand (Shape shape, double freq, double q, double gainDb, int slopeDb, double rate)
    {
        BandDesign d;
        if (shape == Shape::highPass || shape == Shape::lowPass)
        {
            const bool hp = shape == Shape::highPass;
            const int order = juce::jlimit (1, 8, slopeDb / 6);
            if (order == 2)
            {
                d.sections[0] = design (shape, freq, q, 0.0, rate);
                d.count = 1;
                return d;
            }
            auto qs = butterworthQs (order);
            // Resonance: scale the highest-Q section by q / 0.7071.
            if (! qs.empty()) qs.back() *= q / std::sqrt (0.5);
            for (auto sq : qs) d.sections[(size_t) d.count++] = design (shape, freq, sq, 0.0, rate);
            if (order % 2 == 1 && d.count < 4) d.sections[(size_t) d.count++] = designFirstOrder (hp, freq, rate);
            return d;
        }
        d.sections[0] = design (shape, freq, q, gainDb, rate);
        d.count = 1;
        return d;
    }

    /** A running band (per channel state for each section). */
    template <int MaxCh>
    struct BandRunner
    {
        std::array<std::array<Biquad, 4>, (size_t) MaxCh> f;
        int count = 0;

        void set (const BandDesign& d) noexcept
        {
            count = d.count;
            for (auto& ch : f)
                for (int i = 0; i < d.count; ++i) ch[(size_t) i].c = d.sections[(size_t) i];
        }

        void reset() noexcept { for (auto& ch : f) for (auto& b : ch) b.reset(); }

        inline double process (int ch, double x) noexcept
        {
            auto& s = f[(size_t) ch];
            for (int i = 0; i < count; ++i) x = s[(size_t) i].process (x);
            return x;
        }
    };

    /** Simple per-channel delay line (integer samples). */
    struct DelayLine
    {
        std::vector<std::vector<double>> buf;     // 64-bit: delay lines carry feedback (precision policy, group 128)
        int size = 1, pos = 0;

        void prepare (int channels, int maxDelay)
        {
            size = juce::nextPowerOfTwo (juce::jmax (2, maxDelay + 1));
            buf.assign ((size_t) channels, std::vector<double> ((size_t) size, 0.0));
            pos = 0;
        }

        void clear() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0); pos = 0; }   // the write position too, as prepare() leaves it: a reset line reads as a fresh one, bit for bit

        /** Writes x and returns the sample written `delay` samples ago (channel-wise; call
            advance() once per frame after all channels). */
        inline double push (int ch, double x, int delay) noexcept
        {
            auto& b = buf[(size_t) ch];
            b[(size_t) pos] = x;
            return b[(size_t) ((pos - delay) & (size - 1))];
        }

        inline double read (int ch, double delay) const noexcept
        {
            // fractional read (cubic), delay >= 1 recommended
            const auto& b = buf[(size_t) ch];
            const double rp = (double) pos - delay;
            const int i = (int) std::floor (rp);
            const double t = rp - i;
            auto at = [&] (int k) { return b[(size_t) (k & (size - 1))]; };
            if (delay < 2.0) return at (i) + (at (i + 1) - at (i)) * t;   // near the write point: linear (no unwritten samples)
            const double y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
            const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        }

        inline void advance() noexcept { pos = (pos + 1) & (size - 1); }
    };
}
