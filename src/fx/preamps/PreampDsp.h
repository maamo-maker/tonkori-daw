#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <cstdint>
#include <vector>

/*  The preamp plug-in's DSP core (Build 70). 64-bit throughout, standard C++ only, so the same code runs in the app,
    in the engine self-test and in the bench (tools/preamps/bench.cpp).

    - Oversampler: a cascade of 2x stages, three modes. Linear phase: Kaiser half-band FIRs (130 dB), polyphase, with a
      fixed whole-sample latency that is the same live (8x at 44.1/48 kHz) and when rendering (16x). Minimum phase: the
      same filters made minimum phase by the real cepstrum. Zero latency: no oversampling; the clippers use
      antiderivative anti-aliasing instead.
    - Linear sections: one-pole and biquad sections from analog prototypes by the bilinear transform.
    - Nonlinear stages, each solved per sample by Newton's method on its own device equation:
        ClassA     a single-ended stage, collector current exponential in the base voltage (Ebers-Moll), inside its
                   feedback loop: even harmonics, a hard cut-off on one side and a softer limit on the other
        OpAmp      a discrete op-amp inside its feedback loop, with a class AB crossover region, rails and slew rate
        Transformer the core's magnetizing branch: an anhysteretic saturation curve (DC-biased where the core is gapped
                   and carries the stage's current) plus a Prandtl-Ishlinskii hysteresis operator, which gives the
                   Rayleigh law at low flux; flux is the integral of voltage, so distortion rises as frequency falls,
                   and the magnetizing current flows through the source impedance, so a higher source impedance
                   distorts more
    - Knee: a smooth limiter with a closed-form antiderivative (used with ADAA in zero-latency mode).
    - Noise: Gaussian, from a published input noise figure. */

namespace tonkori::fx::preamps
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double dBuVolts = 0.77459666924148;          // 0 dBu, rms
    constexpr double boltzmann = 1.380649e-23;
    constexpr double kelvin = 300.0;                        // the temperature input noise figures are referred to

    inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
    inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (g, 1.0e-30)); }
    /** Peak volts of a sine at a level in dBu. */
    inline double dBuPeak (double dbu) { return dBuVolts * std::sqrt (2.0) * dbToGain (dbu); }
    /** Thermal noise of a resistance over a bandwidth, in dBu. */
    inline double thermalDbu (double ohms, double bandwidthHz)
    {
        return gainToDb (std::sqrt (4.0 * boltzmann * kelvin * ohms * bandwidthHz) / dBuVolts);
    }

    //==============================================================================
    /** Radix-2 FFT in place; the inverse is scaled by 1/n. */
    inline void fft (std::vector<std::complex<double>>& a, bool inverse)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = 2.0 * pi / (double) len * (inverse ? 1.0 : -1.0);
            const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w (1.0, 0.0);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
        if (inverse) for (auto& x : a) x /= (double) n;
    }

    inline size_t nextPow2 (size_t n) { size_t p = 1; while (p < n) p <<= 1; return p; }

    /** The minimum-phase version of an FIR (same magnitude), by the real cepstrum on a long FFT. */
    inline std::vector<double> minimumPhaseOf (const std::vector<double>& h)
    {
        const size_t n = nextPow2 (h.size() * 64);
        std::vector<std::complex<double>> c (n);
        for (size_t i = 0; i < h.size(); ++i) c[i] = h[i];
        fft (c, false);
        for (auto& x : c) x = std::log (std::max (std::abs (x), 1.0e-10));
        fft (c, true);                                                  // the real cepstrum
        for (size_t i = 1; i < n / 2; ++i) c[i] *= 2.0;
        for (size_t i = n / 2 + 1; i < n; ++i) c[i] = 0.0;
        fft (c, false);
        for (auto& x : c) x = std::exp (x);
        fft (c, true);
        std::vector<double> out (h.size());
        double sum = 0.0;
        for (size_t i = 0; i < h.size(); ++i) { out[i] = c[i].real(); sum += out[i]; }
        for (auto& x : out) x /= sum;                                   // unity at DC
        return out;
    }

    //==============================================================================
    /** A direct-form FIR on a mirrored history (no modulo in the inner loop). */
    class Fir
    {
    public:
        void setTaps (const std::vector<double>& h)
        {
            len = (int) h.size();
            rev.assign (h.rbegin(), h.rend());
            buf.assign ((size_t) len * 2, 0.0);
            pos = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }
        inline double push (double x) noexcept
        {
            buf[(size_t) pos] = buf[(size_t) (pos + len)] = x;
            if (++pos == len) pos = 0;
            const double* w = buf.data() + pos;                         // oldest .. newest
            const double* t = rev.data();
            double s = 0.0;
            for (int i = 0; i < len; ++i) s += w[i] * t[i];
            return s;
        }
        int length() const noexcept { return len; }
        /** Takes another FIR's history (same taps, so the same length): nothing is allocated. */
        void copyStateFrom (const Fir& o) noexcept
        {
            if (o.buf.size() == buf.size()) std::copy (o.buf.begin(), o.buf.end(), buf.begin());
            pos = o.pos;
        }

    private:
        std::vector<double> rev, buf;
        int len = 0, pos = 0;
    };

    /** A whole-sample delay. */
    class Delay
    {
    public:
        void setLength (int n) { d = std::max (0, n); buf.assign ((size_t) d + 1, 0.0); pos = 0; }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0); pos = 0; }
        inline double push (double x) noexcept
        {
            if (d == 0) return x;
            buf[(size_t) pos] = x;
            if (++pos > d) pos = 0;
            return buf[(size_t) pos];
        }
        int length() const noexcept { return d; }
        void copyStateFrom (const Delay& o) noexcept
        {
            if (o.buf.size() == buf.size()) std::copy (o.buf.begin(), o.buf.end(), buf.begin());
            pos = o.pos;
        }
    private:
        std::vector<double> buf;
        int d = 0, pos = 0;
    };

    //==============================================================================
    /** Kaiser-windowed half-band lowpass (cutoff a quarter of the rate), N = 4k + 3 taps, exactly half-band, unity
        at DC. The transition is centred on a quarter of the rate; its width is a fraction of the rate. */
    inline std::vector<double> halfband (double transition, double attenuationDb)
    {
        const double beta = 0.1102 * (attenuationDb - 8.7);
        int n = (int) std::ceil ((attenuationDb - 7.95) / (2.285 * 2.0 * pi * transition)) + 1;
        while ((n - 3) % 4 != 0) ++n;
        const int m = (n - 1) / 2;
        auto i0 = [] (double x)
        {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 64; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; if (t < 1.0e-20 * s) break; }
            return s;
        };
        std::vector<double> h ((size_t) n, 0.0);
        double even = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const int k = i - m;
            if (k == 0) { h[(size_t) i] = 0.5; continue; }
            if (k % 2 == 0) continue;                                   // exact zeros
            const double r = (double) k / m;
            const double w = i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (beta);
            h[(size_t) i] = std::sin (pi * k / 2.0) / (pi * k) * w;
            even += h[(size_t) i];
        }
        for (int i = 0; i < n; ++i) if (i != m && h[(size_t) i] != 0.0) h[(size_t) i] *= 0.5 / even;
        return h;
    }

    /** One 2x stage: interpolate (gain 2) and decimate, polyphase. A half-band's odd phase is a pure delay. */
    class Stage2x
    {
    public:
        void prepare (const std::vector<double>& h, bool isHalfband)
        {
            half = isHalfband;
            std::vector<double> e0, e1;
            for (size_t i = 0; i < h.size(); ++i) (i % 2 == 0 ? e0 : e1).push_back (h[i]);
            if (half)
            {
                const int m = (int) (h.size() - 1) / 2;                 // odd: the centre is an odd tap
                centreLag = (m - 1) / 2;                                // in samples of the lower rate
                upEven.setTaps (scaled (e0, 2.0));
                upOdd.setLength (centreLag);
                downEven.setTaps (e0);
                downOdd.setLength (centreLag + 1);
                centre = 0.5;
            }
            else
            {
                upEven.setTaps (scaled (e0, 2.0));
                upOddFir.setTaps (scaled (e1, 2.0));
                downEven.setTaps (e0);
                downOddFir.setTaps (e1);
                downOdd.setLength (1);
            }
            taps = h;
        }

        void reset()
        {
            upEven.reset(); upOdd.reset(); upOddFir.reset();
            downEven.reset(); downOdd.reset(); downOddFir.reset();
        }

        /** n samples in, 2n out. */
        void up (const double* in, int n, double* out) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = in[i];
                out[2 * i]     = upEven.push (x);
                out[2 * i + 1] = half ? upOdd.push (x) : upOddFir.push (x);
            }
        }

        /** 2n samples in, n out. */
        void down (const double* in, int n, double* out) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                const double e = in[2 * i], o = in[2 * i + 1];
                const double a = downEven.push (e);
                double b;
                if (half) b = centre * downOdd.push (o);
                else      b = downOddFir.push (downOdd.push (o));
                out[i] = a + b;
            }
        }

        const std::vector<double>& coefficients() const noexcept { return taps; }

        /** Takes another stage's filter histories (the same design): nothing is allocated. */
        void copyStateFrom (const Stage2x& o) noexcept
        {
            upEven.copyStateFrom (o.upEven); upOddFir.copyStateFrom (o.upOddFir);
            downEven.copyStateFrom (o.downEven); downOddFir.copyStateFrom (o.downOddFir);
            upOdd.copyStateFrom (o.upOdd); downOdd.copyStateFrom (o.downOdd);
        }

    private:
        static std::vector<double> scaled (std::vector<double> v, double k) { for (auto& x : v) x *= k; return v; }
        Fir upEven, upOddFir, downEven, downOddFir;
        Delay upOdd, downOdd;
        std::vector<double> taps;
        double centre = 0.5;
        int centreLag = 0;
        bool half = true;
    };

    enum class Phase { linear = 0, minimum = 1, zeroLatency = 2 };

    /** The filters of each stage, designed once per process and shared. Stage 1 keeps 0 to 0.4535 fs (20 kHz at
        44.1 kHz); later stages protect 0 to 0.5465 fs. Stop band 130 dB. */
    struct StageFilters
    {
        std::array<std::vector<double>, 4> linear, minimum;

        static const StageFilters& get()
        {
            static const StageFilters f = []
            {
                StageFilters s;
                for (int k = 0; k < 4; ++k)
                {
                    const int stage = k + 1;
                    const double pass = stage == 1 ? 0.4535 / 2.0 : 0.5465 / std::pow (2.0, stage);
                    const double width = 0.5 - 2.0 * pass;
                    s.linear[(size_t) k] = halfband (width, 130.0);
                    s.minimum[(size_t) k] = minimumPhaseOf (s.linear[(size_t) k]);
                }
                return s;
            }();
            return f;
        }
    };

    /** 2^stages oversampling, up then down, in any of the three modes. In linear phase the round trip is padded to a
        whole number of samples, the same for both factors a session can ask for. */
    class Oversampler
    {
    public:
        /** stages: 0 to 4. targetLatency: in linear phase, the whole-sample latency to pad to (at least
            linearLatency (stages)). */
        void prepare (int numStages, Phase ph, int maxBlock, int targetLatency)
        {
            mode = ph;
            nStages = ph == Phase::zeroLatency ? 0 : std::clamp (numStages, 0, 4);
            const auto& f = StageFilters::get();
            for (int k = 0; k < nStages; ++k)
                stages[(size_t) k].prepare (ph == Phase::linear ? f.linear[(size_t) k] : f.minimum[(size_t) k], ph == Phase::linear);
            buffers.assign ((size_t) nStages + 1, {});
            for (int k = 0; k <= nStages; ++k) buffers[(size_t) k].assign ((size_t) maxBlock << k, 0.0);
            pad = 0;
            if (ph == Phase::linear && nStages > 0)
            {
                const double exact = linearLatencyExact (nStages);
                const double extra = std::max (0.0, (double) targetLatency - exact);
                pad = (int) std::llround (extra * (double) (1 << nStages));
            }
            padDelay.setLength (pad);
            reported = ph == Phase::linear ? (nStages > 0 ? targetLatency : 0)
                     : ph == Phase::minimum ? (int) std::lround (minimumLatency (nStages)) : 0;
        }

        void reset()
        {
            for (int k = 0; k < nStages; ++k) stages[(size_t) k].reset();
            padDelay.reset();
        }

        /** Takes another oversampler's state (prepared the same way): nothing is allocated. Used when a circuit
            switch moves the sound to a second path that must carry on where the first one is. */
        void copyStateFrom (const Oversampler& o) noexcept
        {
            if (o.nStages != nStages || o.mode != mode) return;
            for (int k = 0; k < nStages; ++k) stages[(size_t) k].copyStateFrom (o.stages[(size_t) k]);
            padDelay.copyStateFrom (o.padDelay);
        }

        int factor() const noexcept { return 1 << nStages; }
        int numStages() const noexcept { return nStages; }
        int latency() const noexcept { return reported; }

        /** Upsamples n samples; returns the oversampled block (n * factor samples). */
        double* up (const double* in, int n) noexcept
        {
            std::copy (in, in + n, buffers[0].data());
            int len = n;
            for (int k = 0; k < nStages; ++k)
            {
                stages[(size_t) k].up (buffers[(size_t) k].data(), len, buffers[(size_t) k + 1].data());
                len *= 2;
            }
            if (pad > 0) { auto* b = buffers[(size_t) nStages].data(); for (int i = 0; i < len; ++i) b[i] = padDelay.push (b[i]); }
            return buffers[(size_t) nStages].data();
        }

        /** Downsamples the oversampled block (as returned by up(), processed in place) to n samples. */
        void down (double* out, int n) noexcept
        {
            int len = n << nStages;
            for (int k = nStages - 1; k >= 0; --k)
            {
                len /= 2;
                stages[(size_t) k].down (buffers[(size_t) k + 1].data(), len, buffers[(size_t) k].data());
            }
            std::copy (buffers[0].data(), buffers[0].data() + n, out);
        }

        /** The round trip's exact latency in linear phase, in samples of the base rate. */
        static double linearLatencyExact (int numStages)
        {
            const auto& f = StageFilters::get();
            double d = 0.0;
            for (int k = 0; k < numStages; ++k)
                d += (double) (f.linear[(size_t) k].size() - 1) / std::pow (2.0, k + 1);
            return d;
        }

        /** The round trip's delay at low frequency in minimum phase (centre of mass of each filter), base samples. */
        static double minimumLatency (int numStages)
        {
            const auto& f = StageFilters::get();
            double d = 0.0;
            for (int k = 0; k < numStages; ++k)
            {
                const auto& h = f.minimum[(size_t) k];
                double s = 0.0, m = 0.0;
                for (size_t i = 0; i < h.size(); ++i) { s += h[i]; m += h[i] * (double) i; }
                d += 2.0 * (m / s) / std::pow (2.0, k + 1);
            }
            return d;
        }

    private:
        std::array<Stage2x, 4> stages;
        std::vector<std::vector<double>> buffers;
        Delay padDelay;
        Phase mode = Phase::linear;
        int nStages = 0, pad = 0, reported = 0;
    };

    //==============================================================================
    /** A biquad, transposed direct form II, coefficients normalised (a0 = 1). */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() noexcept { z1 = z2 = 0.0; }
        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        /** From the analog (n0 + n1 s + n2 s^2) / (d0 + d1 s + d2 s^2), bilinear, prewarped at fw (Hz). (Not B0, A0: the
            Mac's termios.h defines B0 as a macro.) */
        void analog (double n0, double n1, double n2, double d0, double d1, double d2, double fw, double rate) noexcept
        {
            const double w = 2.0 * pi * std::min (fw, rate * 0.49);
            const double k = w / std::tan (w / (2.0 * rate));
            const double k2 = k * k;
            const double a0 = d0 + d1 * k + d2 * k2;
            b0 = (n0 + n1 * k + n2 * k2) / a0;
            b1 = (2.0 * n0 - 2.0 * n2 * k2) / a0;
            b2 = (n0 - n1 * k + n2 * k2) / a0;
            a1 = (2.0 * d0 - 2.0 * d2 * k2) / a0;
            a2 = (d0 - d1 * k + d2 * k2) / a0;
        }
        void identity() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }
        /** Its response at f (Hz). */
        std::complex<double> at (double f, double rate) const
        {
            const auto z = std::polar (1.0, -2.0 * pi * f / rate);
            return (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
        }
    };

    /** A first-order section, same conventions. */
    struct OnePole
    {
        double b0 = 1, b1 = 0, a1 = 0, z1 = 0;
        void reset() noexcept { z1 = 0.0; }
        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y;
            return y;
        }
        /** From the analog (n0 + n1 s) / (d0 + d1 s), bilinear, prewarped at fw. */
        void analog (double n0, double n1, double d0, double d1, double fw, double rate) noexcept
        {
            const double w = 2.0 * pi * std::min (fw, rate * 0.49);
            const double k = w / std::tan (w / (2.0 * rate));
            const double a0 = d0 + d1 * k;
            b0 = (n0 + n1 * k) / a0;
            b1 = (n0 - n1 * k) / a0;
            a1 = (d0 - d1 * k) / a0;
        }
        void highpass (double fc, double rate) noexcept { analog (0, 1, 2 * pi * fc, 1, fc, rate); }
        void lowpass (double fc, double rate) noexcept  { analog (2 * pi * fc, 0, 2 * pi * fc, 1, fc, rate); }
        /** A first-order lowpass above or near the Nyquist frequency: the pole matched, the zero placed so the gain at
            Nyquist is the analog filter's (accurate in band for a corner far above it). */
        void lowpassMatched (double fc, double rate) noexcept
        {
            const double p = std::exp (-2.0 * pi * fc / rate);
            const double gNyq = 1.0 / std::sqrt (1.0 + (rate * 0.5 / fc) * (rate * 0.5 / fc));
            // H(z) = g (1 + q z^-1) / (1 - p z^-1): H(1) = 1, |H(-1)| = gNyq
            const double r = gNyq * (1.0 + p) / (1.0 - p);              // (1 - q) / (1 + q)
            const double q = (1.0 - r) / (1.0 + r);
            const double g = (1.0 - p) / (1.0 + q);
            b0 = g; b1 = g * q; a1 = -p;
        }
        void identity() noexcept { b0 = 1; b1 = a1 = 0; }
        std::complex<double> at (double f, double rate) const
        {
            const auto z = std::polar (1.0, -2.0 * pi * f / rate);
            return (b0 + b1 * z) / (1.0 + a1 * z);
        }
    };

    //==============================================================================
    /** A smooth limiter: linear to a, then an exponential approach to the limit L (first derivative continuous).
        F is its antiderivative, for first-order antiderivative anti-aliasing. */
    struct Knee
    {
        double a = 1.0, L = 1.2;
        void set (double limit, double kneeStart) noexcept { L = limit; a = std::min (kneeStart, limit * 0.999); }
        inline double f (double x) const noexcept
        {
            const double ax = std::abs (x);
            if (ax <= a) return x;
            const double s = L - a;
            return std::copysign (L - s * std::exp (-(ax - a) / s), x);
        }
        inline double slope (double x) const noexcept
        {
            const double ax = std::abs (x);
            if (ax <= a) return 1.0;
            return std::exp (-(ax - a) / (L - a));
        }
        inline double F (double x) const noexcept
        {
            const double ax = std::abs (x);
            if (ax <= a) return 0.5 * x * x;
            const double s = L - a;
            return 0.5 * a * a + L * (ax - a) + s * s * (std::exp (-(ax - a) / s) - 1.0);
        }
    };

    /** First-order ADAA around a Knee, used only where the knee bends: a pair of samples that both lie on the straight
        part passes exactly (so the band below the knee keeps its full response, with no half-sample averaging). */
    struct KneeAdaa
    {
        Knee k;
        double x1 = 0.0, F1 = 0.0;
        void reset() noexcept { x1 = 0.0; F1 = 0.0; }
        inline double process (double x) noexcept
        {
            const double Fx = k.F (x);
            double y;
            if (std::abs (x) <= k.a && std::abs (x1) <= k.a) y = x;
            else
            {
                const double d = x - x1;
                y = std::abs (d) > 1.0e-9 * (1.0 + std::abs (x)) ? (Fx - F1) / d : k.f (0.5 * (x + x1));
            }
            x1 = x; F1 = Fx;
            return y;
        }
    };

    //==============================================================================
    /** A single-ended class A stage inside a feedback loop. The device: y_raw = Yc (e^u - 1), u = vbe / Vt, so the
        output cuts off hard at -Yc (the quiescent current times the load) and is limited softly at +Ysat on the other
        side (the collector reaching its rail). The loop: u = kappa (x - beta y). Closed-loop gain G and loop gain T
        set kappa and beta. Solved for u by Newton each sample, starting from the last solution. */
    class ClassA
    {
    public:
        /** gain: closed loop (linear); openLoop: K, the loop's gain without feedback (linear, >= gain);
            cut: Yc (volts, the hard side); sat: the soft side's limit (volts); invert: which side is which. */
        void set (double gain, double openLoop, double cut, double sat, bool invert) noexcept
        {
            G = gain;
            K = std::max (openLoop, gain * 1.0001);
            Yc = cut;
            knee.set (sat, sat * 0.75);
            sign = invert ? -1.0 : 1.0;
            beta = (K / G - 1.0) / K;
            kappa = K / Yc;
        }
        void reset() noexcept { u = 0.0; uPrev = 0.0; }

        inline double process (double xin) noexcept
        {
            const double x = sign * xin;
            // g (u) = u - kappa (x - beta y (u)) rises with u; y lies in (-Yc, L), so the root lies in [lo, hi]
            double lo = kappa * (x - beta * knee.L), hi = kappa * (x + beta * Yc);
            const double predicted = 2.0 * u - uPrev;                    // the last two solutions, extrapolated
            uPrev = u;
            u = std::clamp (predicted, lo, hi);
            for (int it = 0; it < 40; ++it)
            {
                const double e = std::exp (std::min (u, 40.0));
                const double raw = Yc * (e - 1.0);
                const double y = knee.f (raw);
                const double g = u - kappa * (x - beta * y);
                if (std::abs (g) < 1.0e-10) break;                             // u is within 1e-10 (the slope is >= 1)
                if (g > 0.0) hi = u; else lo = u;
                const double dg = 1.0 + kappa * beta * knee.slope (raw) * Yc * e;
                double next = u - g / dg;
                if (! (next > lo && next < hi)) next = 0.5 * (lo + hi);       // Newton left the bracket: bisect
                const double step = next - u;
                u = next;
                if (std::abs (step) < 1.0e-11 * (1.0 + std::abs (u)) || hi - lo < 1.0e-14 * (1.0 + std::abs (u))) break;
            }
            return sign * knee.f (Yc * (std::exp (std::min (u, 40.0)) - 1.0));
        }

        double gain() const noexcept { return G; }
        /** The loop gain T at this setting. */
        double loopGain() const noexcept { return K / G - 1.0; }
        /** How far into its swing the stage is (|u| scaled to the cut-off): for the window's "where it is working". */
        double drive() const noexcept { return std::abs (std::exp (std::min (u, 40.0)) - 1.0); }

    private:
        Knee knee;
        double G = 1, K = 10, Yc = 1, beta = 0, kappa = 1, sign = 1, u = 0, uPrev = 0;
    };

    //==============================================================================
    /** A discrete op-amp inside its feedback loop: open-loop gain A with a class AB crossover region (the gain dips by
        `dip` for |v| below `width` volts), rails (smooth), and a slew-rate limit on the output. Newton on the internal
        node v: v = A (x - beta y(v)). */
    class OpAmp
    {
    public:
        void set (double gain, double openLoop, double dip, double width, double rail, double slewVoltsPerSecond, double rate) noexcept
        {
            G = gain; A = std::max (openLoop, gain * 1.0001);
            beta = 1.0 / G - 1.0 / A;
            d = dip; w = width;
            knee.set (rail, rail * 0.85);
            slewStep = slewVoltsPerSecond / rate;
        }
        void reset() noexcept { v = 0.0; vPrev = 0.0; y1 = 0.0; }

        inline double process (double x) noexcept
        {
            // g (v) = v - A (x - beta y (v)) rises with v; |y| < L, so the root lies in [lo, hi]
            double lo = A * (x - beta * knee.L), hi = A * (x + beta * knee.L);
            const double predicted = 2.0 * v - vPrev;
            vPrev = v;
            v = std::clamp (predicted, lo, hi);
            for (int it = 0; it < 60; ++it)
            {
                const double t = (v / w) * (v / w);
                const double ex = d * std::exp (-t);
                const double f = v * (1.0 - ex);
                const double df = 1.0 - ex * (1.0 - 2.0 * t);
                const double y = knee.f (f);
                const double g = v - A * (x - beta * y);
                if (std::abs (g) < 1.0e-10) break;                             // v is within 1e-10 V (the slope is >= 1)
                if (g > 0.0) hi = v; else lo = v;
                const double dg = 1.0 + A * beta * knee.slope (f) * df;
                double next = v - g / dg;
                if (! (next > lo && next < hi)) next = 0.5 * (lo + hi);
                const double step = next - v;
                v = next;
                if (std::abs (step) < 1.0e-11 * (1.0 + std::abs (v)) || hi - lo < 1.0e-13 * (1.0 + std::abs (v))) break;
            }
            const double t = (v / w) * (v / w);
            double y = knee.f (v * (1.0 - d * std::exp (-t)));
            y = std::clamp (y, y1 - slewStep, y1 + slewStep);
            y1 = y;
            return y;
        }

        double gain() const noexcept { return G; }
        double drive (double rail) const noexcept { return std::abs (y1) / rail; }

    private:
        Knee knee;
        double G = 1, A = 1e5, beta = 1, d = 0, w = 1e-3, slewStep = 1e9, v = 0, vPrev = 0, y1 = 0;
    };

    //==============================================================================
    /** A transformer's low-frequency behaviour, referred to the primary: a source (EMF e behind Rs) drives the
        magnetizing branch, in parallel with the secondary's load reflected (RL' = Rload / n^2). The branch's current is
        a function of the flux linkage lambda (the integral of the primary voltage):

            i_m = (ls / Lm) [ (1 - eta) a(phi) + eta PI(phi) ],   phi = lambda / ls
            a(phi) = (sinh (phi + phiDc) - sinh (phiDc)) / cosh (phiDc)            the anhysteretic curve (DC-biased)
            PI(phi) = (1/K) sum_k clamp (phi - q_k, -r_k, r_k)                      Prandtl-Ishlinskii hysteresis

        Both parts have slope 1 at rest, so at a low level the branch is the inductance Lm exactly and the low corner is
        (Rs || RL') / (2 pi Lm). Each sample: the trapezoidal rule ties lambda to v, then Newton on lambda. The secondary
        voltage is n v. */
    class Transformer
    {
    public:
        static constexpr int plays = 8;

        struct Core
        {
            double n = 1.0;           // turns ratio, secondary / primary
            double Lm = 10.0;         // magnetizing inductance at rest (H, primary)
            double fluxScale = 0.05;  // ls: where the curve bends (V s)
            double eta = 0.2;         // the hysteretic share of the magnetizing current
            double width = 0.4;       // r_max of the hysteresis operator (in phi)
            double dc = 0.0;          // phiDc: the gapped core's bias by the stage's standing current (in phi)
            double winding = 30.0;    // the windings' resistance, referred to the primary (ohms)
        };

        void setCore (const Core& c) noexcept
        {
            // Build 71: a re-strapped core (a tap, a 300 ohm strap) keeps its flux where it sits on the curve, not in
            // volt-seconds: the new core bends at a different flux, and the old value read on the new curve was deep
            // saturation, which the solver answered with a voltage spike (Saul's tap: +53 dBFS)
            if (core.fluxScale > 0.0 && c.fluxScale > 0.0 && c.fluxScale != core.fluxScale)
            {
                const double k = c.fluxScale / core.fluxScale;
                lam *= k; lamPrev *= k;
            }
            core = c;
            coshDc = std::cosh (c.dc);
            sinhDc = std::sinh (c.dc);
            for (int k = 0; k < plays; ++k) r[(size_t) k] = c.width * (double) (k + 1) / plays;
        }

        /** sourceOhms: the source's resistance (not counting the windings); loadOhms: on the secondary. */
        void setCircuit (double sourceOhms, double loadOhms, double rate) noexcept
        {
            Rs = std::max (1.0e-3, sourceOhms + core.winding);
            RLp = loadOhms / (core.n * core.n);
            c2T = 2.0 * rate;
        }

        void reset() noexcept { lam = 0.0; lamPrev = 0.0; vp = 0.0; q.fill (0.0); }

        inline double magnetizing (double phi, double& slope) const noexcept
        {
            const double p = std::clamp (phi, -30.0, 30.0);
            const double ex = std::exp (p + core.dc), inv = 1.0 / ex;
            const double sh = 0.5 * (ex - inv), ch = 0.5 * (ex + inv);
            const double a = (sh - sinhDc) / coshDc;
            double h = 0.0, hs = 0.0;
            for (int k = 0; k < plays; ++k)
            {
                const double dlt = p - q[(size_t) k];
                const double rk = r[(size_t) k];
                if (dlt > rk) h += rk; else if (dlt < -rk) h -= rk; else { h += dlt; hs += 1.0; }
            }
            h /= plays; hs /= plays;
            const double scale = core.fluxScale / core.Lm;
            slope = scale / core.fluxScale * ((1.0 - core.eta) * ch / coshDc + core.eta * hs);
            return scale * ((1.0 - core.eta) * a + core.eta * h);
        }

        /** e: the source EMF referred to the primary; returns the secondary voltage. */
        inline double process (double e) noexcept
        {
            const double g = 1.0 / Rs + 1.0 / RLp;
            double l = 2.0 * lam - lamPrev;                               // the last two, extrapolated
            lamPrev = lam;
            // F falls as lambda rises (its slope is -c2T g - dIm/dlambda, always negative), so it has one root. Build 71:
            // Newton inside a bracket that every step narrows, halving when a step would leave it. Deep in saturation
            // (a hard-driven tapped core) twelve unbracketed Newton steps could stop far from the root, and the output
            // ran away (+53 dBFS).
            double lo = -std::numeric_limits<double>::infinity(), hi = std::numeric_limits<double>::infinity();
            for (int it = 0; it < 60; ++it)
            {
                const double v = c2T * (l - lam) - vp;
                double slope = 0.0;
                const double im = magnetizing (l / core.fluxScale, slope);
                const double F = e / Rs - v * g - im;
                if (std::abs (F) * Rs < 1.0e-11) break;                        // within 1e-11 V at the primary
                if (F > 0.0) lo = l; else hi = l;
                const double dF = -c2T * g - slope;
                double next = l - F / dF;
                if (! (next > lo && next < hi) || ! std::isfinite (next))
                {
                    if (std::isfinite (lo) && std::isfinite (hi)) next = 0.5 * (lo + hi);
                    else if (std::isfinite (lo)) next = lo + 2.0 * (std::abs (l - lo) + core.fluxScale);
                    else next = hi - 2.0 * (std::abs (hi - l) + core.fluxScale);
                }
                const double step = next - l;
                l = next;
                if (std::abs (step) < 1.0e-16 + 1.0e-11 * std::abs (l)) break;
            }
            const double v = c2T * (l - lam) - vp;
            lam = l; vp = v;
            const double p = std::clamp (lam / core.fluxScale, -30.0, 30.0);
            for (int k = 0; k < plays; ++k) q[(size_t) k] = p - std::clamp (p - q[(size_t) k], -r[(size_t) k], r[(size_t) k]);
            return core.n * v;
        }

        /** The low corner with this source and load (Hz). */
        double lowCorner() const noexcept { return (Rs * RLp / (Rs + RLp)) / (2.0 * pi * core.Lm); }
        /** The voltage gain at mid band: n RL' / (Rs + RL'). */
        double midGain() const noexcept { return core.n * RLp / (Rs + RLp); }
        /** Flux as a fraction of the bend (for the window). */
        double drive() const noexcept { return std::abs (lam / core.fluxScale); }
        const Core& coreData() const noexcept { return core; }

    private:
        Core core;
        std::array<double, plays> r {}, q {};
        double Rs = 150.0, RLp = 1200.0, c2T = 96000.0, lam = 0.0, lamPrev = 0.0, vp = 0.0, coshDc = 1.0, sinhDc = 0.0;
    };

    //==============================================================================
    /** Gaussian noise (xorshift128+, Box-Muller), deterministic per seed. */
    class Noise
    {
    public:
        void seed (uint64_t s) noexcept
        {
            a = s ^ 0x9e3779b97f4a7c15ULL; b = (s * 0xbf58476d1ce4e5b9ULL) ^ 0x94d049bb133111ebULL;
            if (a == 0 && b == 0) b = 1;
            has = false;
            for (int i = 0; i < 8; ++i) next();
        }
        inline double gaussian() noexcept
        {
            if (has) { has = false; return spare; }
            double u1 = uniform(), u2 = uniform();
            if (u1 < 1.0e-300) u1 = 1.0e-300;
            const double m = std::sqrt (-2.0 * std::log (u1));
            spare = m * std::sin (2.0 * pi * u2);
            has = true;
            return m * std::cos (2.0 * pi * u2);
        }
    private:
        inline uint64_t next() noexcept
        {
            uint64_t s1 = a; const uint64_t s0 = b;
            a = s0; s1 ^= s1 << 23; b = s1 ^ s0 ^ (s1 >> 17) ^ (s0 >> 26);
            return b + s0;
        }
        inline double uniform() noexcept { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }
        uint64_t a = 1, b = 2;
        double spare = 0.0;
        bool has = false;
    };

    /** Flushes denormals to zero on the current thread (x86 and ARM), restoring on destruction. */
    struct FlushDenormals
    {
#if defined(__aarch64__)
        uint64_t saved = 0;
        FlushDenormals() noexcept { asm volatile ("mrs %0, fpcr" : "=r"(saved)); uint64_t v = saved | (1ULL << 24); asm volatile ("msr fpcr, %0" :: "r"(v)); }
        ~FlushDenormals() noexcept { asm volatile ("msr fpcr, %0" :: "r"(saved)); }
#elif defined(__SSE__) || defined(__x86_64__)
        unsigned int saved = 0;
        FlushDenormals() noexcept { unsigned int v; asm volatile ("stmxcsr %0" : "=m"(v)); saved = v; v |= 0x8040; asm volatile ("ldmxcsr %0" :: "m"(v)); }
        ~FlushDenormals() noexcept { asm volatile ("ldmxcsr %0" :: "m"(saved)); }
#else
        FlushDenormals() noexcept {}
#endif
    };
}
