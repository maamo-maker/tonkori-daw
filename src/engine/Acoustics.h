#pragma once

#include <JuceHeader.h>
#include <complex>
#include <vector>

/*  Acoustic measurement, in double precision: shared by room correction, the convolution
    reverb's space capture and the listening-level calibration.

      Fft          real FFT of any power-of-two size (radix-2, complex half-size packing)
      Sweep        exponential sine sweep (Farina), faded in and out
      deconvolve   impulse response from a recorded sweep: spectral division, regularised
                   outside the swept band; harmonic distortion lands at negative time and is
                   left out
      Spectrum     magnitude on a log-frequency grid, fractional-octave power smoothing
      Peak         an RBJ peaking filter: its response, and its coefficients
      pinkNoise    a seamless loop of pink noise (full band or 500 Hz - 2 kHz), exact RMS */

namespace tonkori::acoustics
{
    using cd = std::complex<double>;
    constexpr double pi = 3.14159265358979323846;

    //==============================================================================
    class Fft
    {
    public:
        explicit Fft (int sizePowerOfTwo) : n (sizePowerOfTwo), m (sizePowerOfTwo / 2)
        {
            jassert (n >= 4 && juce::isPowerOfTwo (n));
            twiddle.resize ((size_t) m / 2 + 1);
            for (int k = 0; k <= m / 2; ++k) twiddle[(size_t) k] = std::polar (1.0, -2.0 * pi * k / m);
            post.resize ((size_t) m + 1);
            for (int k = 0; k <= m; ++k) post[(size_t) k] = std::polar (1.0, -2.0 * pi * k / n);
            rev.resize ((size_t) m);
            int bits = 0;
            while ((1 << bits) < m) ++bits;
            for (int i = 0; i < m; ++i)
            {
                int r = 0;
                for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
                rev[(size_t) i] = r;
            }
            work.resize ((size_t) m);
        }

        int size() const noexcept { return n; }

        /** n real samples -> n/2 + 1 bins (unnormalised DFT). */
        void forward (const double* in, cd* out)
        {
            for (int k = 0; k < m; ++k) work[(size_t) rev[(size_t) k]] = cd (in[2 * k], in[2 * k + 1]);
            transform (false);
            const cd z0 = work[0];
            out[0] = cd (z0.real() + z0.imag(), 0.0);
            out[m] = cd (z0.real() - z0.imag(), 0.0);
            for (int k = 1; k < m; ++k)
            {
                const cd a = work[(size_t) k], b = std::conj (work[(size_t) (m - k)]);
                const cd e = 0.5 * (a + b), o = cd (0.0, -0.5) * (a - b);
                out[k] = e + post[(size_t) k] * o;
            }
        }

        /** n/2 + 1 bins -> n real samples, scaled by 1/n (forward then inverse is the identity). */
        void inverse (const cd* in, double* out)
        {
            for (int k = 0; k < m; ++k)
            {
                const cd a = in[k], b = std::conj (in[m - k]);
                const cd e = 0.5 * (a + b);
                const cd o = 0.5 * (a - b) * std::conj (post[(size_t) k]);
                work[(size_t) rev[(size_t) k]] = e + cd (0.0, 1.0) * o;
            }
            transform (true);
            const double s = 1.0 / m;
            for (int k = 0; k < m; ++k)
            {
                out[2 * k] = work[(size_t) k].real() * s;
                out[2 * k + 1] = work[(size_t) k].imag() * s;
            }
        }

    private:
        int n, m;
        std::vector<cd> twiddle, post, work;
        std::vector<int> rev;

        /** In-place radix-2 on 'work' (already bit-reversed). */
        void transform (bool inverse)
        {
            for (int len = 2; len <= m; len <<= 1)
            {
                const int half = len / 2, step = m / len;
                for (int i = 0; i < m; i += len)
                    for (int j = 0; j < half; ++j)
                    {
                        // twiddle for j*step over the full circle, from the quarter table by symmetry
                        const int t = j * step;
                        cd w = t <= m / 2 ? twiddle[(size_t) t] : -std::conj (twiddle[(size_t) (m - t)]);
                        if (inverse) w = std::conj (w);
                        const cd u = work[(size_t) (i + j)], v = work[(size_t) (i + j + half)] * w;
                        work[(size_t) (i + j)] = u + v;
                        work[(size_t) (i + j + half)] = u - v;
                    }
            }
        }
    };

    inline int nextPow2 (int x) { int p = 4; while (p < x) p <<= 1; return p; }

    //==============================================================================
    struct Sweep
    {
        std::vector<double> signal;
        double rate = 48000, f1 = 20, f2 = 20000, seconds = 3;
    };

    /** Exponential sweep from f1 to f2, 'level' peak, with short raised-cosine fades. */
    inline Sweep makeSweep (double rate, double seconds, double level = 0.25, double f1 = 20.0, double f2 = 0.0)
    {
        Sweep s;
        s.rate = rate; s.seconds = seconds; s.f1 = f1;
        s.f2 = f2 > 0 ? f2 : juce::jmin (20000.0, rate * 0.45);
        const int len = (int) (rate * seconds);
        s.signal.resize ((size_t) len);
        const double k = std::log (s.f2 / s.f1);
        const int fadeIn = (int) (rate * 0.05), fadeOut = (int) (rate * 0.01);
        for (int i = 0; i < len; ++i)
        {
            const double t = i / rate;
            const double phase = 2.0 * pi * s.f1 * seconds / k * (std::exp (t / seconds * k) - 1.0);
            double env = 1.0;
            if (i < fadeIn) env = 0.5 - 0.5 * std::cos (pi * i / fadeIn);
            if (i > len - fadeOut) env = 0.5 - 0.5 * std::cos (pi * (len - i) / fadeOut);
            s.signal[(size_t) i] = level * env * std::sin (phase);
        }
        return s;
    }

    /** The impulse response that, convolved with the sweep, gives 'recorded'; its first 'length'
        samples (length <= recorded size). Divided only within the swept band (outside it the
        result is rolled off rather than amplified). */
    inline std::vector<double> deconvolve (const Sweep& s, const std::vector<float>& recorded, int length)
    {
        const int N = nextPow2 ((int) (recorded.size() + s.signal.size()));
        Fft fft (N);
        std::vector<double> a ((size_t) N, 0.0), b ((size_t) N, 0.0);
        std::copy (s.signal.begin(), s.signal.end(), a.begin());
        for (size_t i = 0; i < recorded.size(); ++i) b[i] = recorded[i];
        std::vector<cd> S ((size_t) N / 2 + 1), Y ((size_t) N / 2 + 1);
        fft.forward (a.data(), S.data());
        fft.forward (b.data(), Y.data());

        double maxPow = 0;
        for (auto& x : S) maxPow = juce::jmax (maxPow, std::norm (x));
        const double eps = maxPow * 1.0e-8;
        const double binHz = s.rate / N;
        const double hi = s.f2 * 0.95, w0 = 2.0 * pi * s.f1;
        for (size_t k = 0; k < S.size(); ++k)
        {
            const double f = k * binHz;
            // below the sweep: a causal 2nd-order Butterworth high-pass at its first frequency (it
            // rings only after the impulse, so a window starting just before the direct sound
            // keeps everything above it exact); above: a half-octave zero-phase taper
            const cd jw (0.0, 2.0 * pi * f);
            cd w = (jw * jw) / (jw * jw + std::sqrt (2.0) * w0 * jw + w0 * w0);
            if (f > hi) w *= f >= hi * 1.4142 ? 0.0 : 0.5 + 0.5 * std::cos (pi * std::log2 (f / hi) / 0.5);
            Y[k] = w * Y[k] * std::conj (S[k]) / (std::norm (S[k]) + eps);
        }
        fft.inverse (Y.data(), b.data());
        b.resize ((size_t) juce::jlimit (1, N, length));
        return b;
    }

    /** Index of the largest magnitude (the direct sound), with sub-sample refinement. */
    inline double peakPosition (const std::vector<double>& ir)
    {
        size_t best = 0;
        for (size_t i = 1; i < ir.size(); ++i) if (std::abs (ir[i]) > std::abs (ir[best])) best = i;
        if (best == 0 || best + 1 >= ir.size()) return (double) best;
        const double y0 = std::abs (ir[best - 1]), y1 = std::abs (ir[best]), y2 = std::abs (ir[best + 1]);
        const double d = y0 - 2 * y1 + y2;
        return best + (std::abs (d) > 1e-30 ? 0.5 * (y0 - y2) / d : 0.0);
    }

    //==============================================================================
    /** Magnitude (dB) on a log grid of 'perOctave' points per octave from f1 to f2. */
    struct Spectrum
    {
        std::vector<double> freq, db;

        static std::vector<double> grid (double f1 = 20.0, double f2 = 20000.0, int perOctave = 48)
        {
            std::vector<double> g;
            for (double f = f1; f <= f2 * 1.0001; f *= std::pow (2.0, 1.0 / perOctave)) g.push_back (f);
            return g;
        }

        /** Of an impulse response, windowed from 'pre' samples before 'start' over 'length'
            samples (half-Hann fades), with power smoothing over 1/fraction of an octave. */
        static Spectrum of (const std::vector<double>& ir, double rate, int start, int pre, int length, double fraction = 6.0,
                            const std::vector<double>& freqs = grid())
        {
            const int from = juce::jmax (0, start - pre), to = juce::jmin ((int) ir.size(), start + length);
            const int N = nextPow2 (juce::jmax (to - from, (int) (rate / 2)) * 2);   // 1 Hz resolution or better at low end
            std::vector<double> x ((size_t) N, 0.0);
            const int fadeIn = juce::jmax (1, start - from), fadeOut = juce::jmax (1, (to - from) / 10);
            for (int i = from; i < to; ++i)
            {
                double w = 1.0;
                if (i < start) w = 0.5 - 0.5 * std::cos (pi * (i - from) / fadeIn);
                if (i > to - fadeOut) w = 0.5 - 0.5 * std::cos (pi * (to - i) / fadeOut);
                x[(size_t) (i - from)] = ir[(size_t) i] * w;
            }
            Fft fft (N);
            std::vector<cd> X ((size_t) N / 2 + 1);
            fft.forward (x.data(), X.data());
            std::vector<double> pw (X.size());
            for (size_t k = 0; k < X.size(); ++k) pw[k] = std::norm (X[k]);
            // cumulative power for fast band averages
            std::vector<double> cum (pw.size() + 1, 0.0);
            for (size_t k = 0; k < pw.size(); ++k) cum[k + 1] = cum[k] + pw[k];

            Spectrum s;
            s.freq = freqs;
            const double binHz = rate / N, half = std::pow (2.0, 0.5 / fraction);
            for (double f : freqs)
            {
                int k0 = (int) std::floor (f / half / binHz), k1 = (int) std::ceil (f * half / binHz);
                k0 = juce::jlimit (1, (int) pw.size() - 1, k0);
                k1 = juce::jlimit (k0 + 1, (int) pw.size(), k1 + 1);
                const double p = (cum[(size_t) k1] - cum[(size_t) k0]) / (k1 - k0);
                s.db.push_back (10.0 * std::log10 (juce::jmax (1.0e-30, p)));
            }
            return s;
        }

        /** Average level (dB) between two frequencies. */
        double average (double lo, double hi) const
        {
            double sum = 0; int n = 0;
            for (size_t i = 0; i < freq.size(); ++i) if (freq[i] >= lo && freq[i] <= hi) { sum += db[i]; ++n; }
            return n > 0 ? sum / n : 0.0;
        }

        double at (double f) const
        {
            if (freq.empty()) return 0.0;
            if (f <= freq.front()) return db.front();
            for (size_t i = 1; i < freq.size(); ++i)
                if (freq[i] >= f)
                {
                    const double t = std::log (f / freq[i - 1]) / std::log (freq[i] / freq[i - 1]);
                    return db[i - 1] + t * (db[i] - db[i - 1]);
                }
            return db.back();
        }
    };

    //==============================================================================
    /** An RBJ peaking (bell) filter. */
    struct Peak
    {
        double freq = 1000, gainDb = 0, q = 1;

        struct Coefs { double b0, b1, b2, a1, a2; };   // normalised by a0

        Coefs coefs (double rate) const
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * pi * freq / rate;
            const double alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
            const double a0 = 1.0 + alpha / A;
            return { (1.0 + alpha * A) / a0, (-2.0 * c) / a0, (1.0 - alpha * A) / a0, (-2.0 * c) / a0, (1.0 - alpha / A) / a0 };
        }

        /** Magnitude response (dB) at f. */
        double responseDb (double f, double rate) const
        {
            if (std::abs (gainDb) < 1e-9) return 0.0;
            const auto k = coefs (rate);
            const cd z = std::polar (1.0, -2.0 * pi * f / rate);
            const cd num = k.b0 + k.b1 * z + k.b2 * z * z, den = 1.0 + k.a1 * z + k.a2 * z * z;
            return 20.0 * std::log10 (std::abs (num / den));
        }
    };

    /** Runs a signal through peaks in series (tests and previews). */
    inline void filter (std::vector<double>& x, const std::vector<Peak>& peaks, double rate)
    {
        for (auto& p : peaks)
        {
            const auto k = p.coefs (rate);
            double z1 = 0, z2 = 0;
            for (auto& v : x)
            {
                const double y = k.b0 * v + z1;
                z1 = k.b1 * v - k.a1 * y + z2;
                z2 = k.b2 * v - k.a2 * y;
                v = y;
            }
        }
    }

    //==============================================================================
    /** A seamless loop of pink noise ('length' a power of two): random phases, 1/f power,
        band-limited to [lo, hi], scaled to an exact RMS (true RMS: a full-scale sine is -3 dBFS). */
    inline std::vector<float> pinkNoise (int length, double rate, double lo, double hi, double rmsDbfs, juce::uint32 seed = 0x5eed1234)
    {
        const int N = nextPow2 (length);
        Fft fft (N);
        std::vector<cd> X ((size_t) N / 2 + 1, cd());
        juce::Random rng ((juce::int64) seed);
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * rate / N;
            if (f < lo || f > hi) continue;
            X[(size_t) k] = std::polar (1.0 / std::sqrt (f), 2.0 * pi * rng.nextDouble());
        }
        std::vector<double> x ((size_t) N);
        fft.inverse (X.data(), x.data());
        double ss = 0;
        for (auto v : x) ss += v * v;
        const double rms = std::sqrt (ss / N), want = std::pow (10.0, rmsDbfs / 20.0);
        std::vector<float> out ((size_t) N);
        for (int i = 0; i < N; ++i) out[(size_t) i] = (float) (x[(size_t) i] * want / juce::jmax (1.0e-30, rms));
        return out;
    }

    //==============================================================================
    /** Plays a signal on one or more output channels (looped, or once) and records one input,
        as an extra callback of the audio device (its output is added to the engine's).
        Channel numbers are the device's active-channel indexes. */
    class PlayRecord : public juce::AudioIODeviceCallback
    {
    public:
        PlayRecord (std::vector<int> outs, std::vector<int> insActive, std::vector<float> signal, int recordLength, bool loopSignal)
            : outChannels (std::move (outs)), inChannels (std::move (insActive)), sig (std::move (signal)), loop (loopSignal)
        {
            recorded.assign (inChannels.size(), std::vector<float> ((size_t) juce::jmax (0, recordLength), 0.0f));
            length = (size_t) juce::jmax (0, recordLength);
        }
        PlayRecord (std::vector<int> outs, int inActive, std::vector<float> signal, int recordLength, bool loopSignal)
            : PlayRecord (std::move (outs), inActive >= 0 ? std::vector<int> { inActive } : std::vector<int>(), std::move (signal), recordLength, loopSignal) {}

        void audioDeviceAboutToStart (juce::AudioIODevice* d) override { if (d != nullptr) rate = d->getCurrentSampleRate(); }
        void audioDeviceStopped() override {}

        void audioDeviceIOCallbackWithContext (const float* const* ins, int numIns, float* const* outs, int numOuts,
                                               int n, const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < numOuts; ++c)
                if (outs[c] != nullptr) juce::FloatVectorOperations::clear (outs[c], n);
            if (done.load() || sig.empty()) return;

            float peak = inputPeak.load();
            size_t pos = position.load (std::memory_order_relaxed);
            for (int i = 0; i < n; ++i, ++pos)
            {
                const float v = loop ? sig[pos % sig.size()] : (pos < sig.size() ? sig[pos] : 0.0f);
                for (int c : outChannels)
                    if (c >= 0 && c < numOuts && outs[c] != nullptr) outs[c][i] = v;
                for (size_t k = 0; k < inChannels.size(); ++k)
                {
                    const int c = inChannels[k];
                    if (c < 0 || c >= numIns || ins[c] == nullptr) continue;
                    const float x = ins[c][i];
                    peak = juce::jmax (peak, std::abs (x));
                    if (pos < length) recorded[k][pos] = x;
                }
            }
            inputPeak = peak;
            position.store (pos, std::memory_order_relaxed);
            if (! loop && pos >= std::max (length, sig.size())) done.store (true, std::memory_order_release);   // the recording is whole before this
        }

        bool isDone() const                      { return done.load (std::memory_order_acquire); }
        double progress() const                  { const auto total = (double) std::max (length, sig.size()); return total > 0 ? juce::jmin (1.0, (double) position.load (std::memory_order_relaxed) / total) : 0.0; }
        /** The loudest input sample so far (and reset): for "is the microphone connected?". */
        float takeInputPeak()                    { return inputPeak.exchange (0.0f); }
        const std::vector<float>& recording (size_t which = 0) const { static const std::vector<float> none; return which < recorded.size() ? recorded[which] : none; }
        double rate = 48000.0;

    private:
        std::vector<int> outChannels, inChannels;
        std::vector<float> sig;
        std::vector<std::vector<float>> recorded;
        size_t length = 0;
        bool loop;
        std::atomic<size_t> position { 0 };       // the audio thread's; the window reads it for its progress
        std::atomic<bool> done { false };
        std::atomic<float> inputPeak { 0.0f };
    };

    /** A hardware channel's index among the device's active channels, -1 if it isn't on. */
    inline int activeIndex (const juce::BigInteger& active, int hardwareChannel)
    {
        if (hardwareChannel < 0 || ! active[hardwareChannel]) return -1;
        int n = 0;
        for (int i = 0; i < hardwareChannel; ++i) if (active[i]) ++n;
        return n;
    }
}

