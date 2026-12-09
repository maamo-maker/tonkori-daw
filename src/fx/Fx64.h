#pragma once

#include "FxCore.h"

/*  Helpers for processors that render in 64-bit float (build 40's dynamics, echo, vintage set):
    widening a 32-bit block and its key, a double-precision delay ring, small filters. */

namespace tonkori::fx
{
    /** Runs a double-precision render on a float block: widened, rendered, narrowed. Call
        prepare() from the processor's prepare so the audio thread allocates nothing. */
    struct Widen
    {
        void prepare (int channels, int keyChannels, int maxBlock)
        {
            main.assign ((size_t) juce::jmax (1, channels), std::vector<double> ((size_t) juce::jmax (16, maxBlock)));
            key.assign ((size_t) juce::jmax (1, keyChannels), std::vector<double> ((size_t) juce::jmax (16, maxBlock)));
            mainPtr.resize (main.size()); keyPtr.resize (key.size());
        }

        template <typename Fn>
        void run (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* k, Fn&& fn)
        {
            const int n = io.getNumSamples();
            const int ch = fill (main, mainPtr, io, n);
            juce::AudioBuffer<double> d (mainPtr.data(), ch, n);
            if (k != nullptr && k->getNumChannels() > 0)
            {
                const int kch = fill (key, keyPtr, *k, n);
                juce::AudioBuffer<double> kd (keyPtr.data(), kch, n);
                fn (d, &kd);
            }
            else fn (d, nullptr);
            for (int c = 0; c < ch; ++c)
            {
                float* t = io.getWritePointer (c);
                const double* s = main[(size_t) c].data();
                for (int i = 0; i < n; ++i) t[i] = (float) s[i];
            }
        }

    private:
        std::vector<std::vector<double>> main, key;
        std::vector<double*> mainPtr, keyPtr;

        static int fill (std::vector<std::vector<double>>& store, std::vector<double*>& ptrs, const juce::AudioBuffer<float>& src, int n)
        {
            const int ch = src.getNumChannels();
            if ((int) store.size() < ch) { store.resize ((size_t) ch); ptrs.resize ((size_t) ch); }      // (only if the layout grew)
            for (int c = 0; c < ch; ++c)
            {
                auto& v = store[(size_t) c];
                if ((int) v.size() < n) v.resize ((size_t) n);
                const float* s = src.getReadPointer (c);
                for (int i = 0; i < n; ++i) v[(size_t) i] = s[i];
                ptrs[(size_t) c] = v.data();
            }
            return ch;
        }
    };

    /** A delay ring in double precision: whole-sample and interpolated reads. */
    struct Ring
    {
        std::vector<std::vector<double>> buf;
        int size = 2, pos = 0;

        void prepare (int channels, int maxDelay)
        {
            size = juce::nextPowerOfTwo (juce::jmax (4, maxDelay + 4));
            buf.assign ((size_t) juce::jmax (1, channels), std::vector<double> ((size_t) size, 0.0));
            pos = 0;
        }
        void clear() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0); }

        inline void write (int ch, double x) noexcept { buf[(size_t) ch][(size_t) pos] = x; }
        inline double tap (int ch, int delay) const noexcept { return buf[(size_t) ch][(size_t) ((pos - delay) & (size - 1))]; }

        /** A read `delay` samples back, between samples (Hermite, 4 points). */
        inline double read (int ch, double delay) const noexcept
        {
            const auto& b = buf[(size_t) ch];
            const double rp = (double) pos - delay;
            const int i = (int) std::floor (rp);
            const double t = rp - (double) i;
            auto at = [&] (int k) { return b[(size_t) (k & (size - 1))]; };
            const double y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
            const double c0 = y1, c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + c0;
        }
        inline void advance() noexcept { pos = (pos + 1) & (size - 1); }
    };

    /** The peak between samples. The signal is read at 8 points per sample (4 above 50 kHz, 2
        above 100 kHz, where less happens between samples) through a windowed sinc 96 samples
        long: long enough to read the top of the band, where the largest peaks between samples
        come from. The value returned belongs to the sample delay() pushes ago. */
    struct TruePeak
    {
        static constexpr int taps = 96;
        static constexpr int delay() { return taps / 2; }

        void prepare (int channels, double rate)
        {
            phases = rate > 100000.0 ? 2 : (rate > 50000.0 ? 4 : 8);
            h.assign ((size_t) phases, {});
            auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 60; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; } return sum; };
            const double beta = 5.0, pi = juce::MathConstants<double>::pi;
            l1 = 1.0;
            for (int ph = 0; ph < phases; ++ph)
            {
                double sum = 0.0, mag = 0.0;
                for (int j = 0; j < taps; ++j)
                {
                    // the point read: delay() samples back, plus ph / phases of a sample; this tap's distance from it
                    const double t = (double) (taps - 1 - delay() - j) + (double) ph / phases;
                    const double u = juce::jlimit (-1.0, 1.0, t / (taps * 0.5));
                    const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (pi * t) / (pi * t);
                    h[(size_t) ph][(size_t) j] = sinc * bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta);
                    sum += h[(size_t) ph][(size_t) j];
                }
                for (auto& x : h[(size_t) ph]) { x /= sum; mag += std::abs (x); }          // unity at DC in every phase
                l1 = juce::jmax (l1, mag);
            }
            hist.assign ((size_t) juce::jmax (1, channels), {});
            hot.assign ((size_t) juce::jmax (1, channels), 0);
            pos = 0;
        }

        /** Push one sample of every channel in turn, then advance(). Returns the largest |value|
            among the points, or 0 while nothing in the window could reach `floor` (no point can
            exceed the window's largest sample times the kernel's absolute sum). */
        inline double push (int ch, double x, double floor) noexcept
        {
            auto& b = hist[(size_t) ch];
            b[(size_t) pos] = x; b[(size_t) (pos + taps)] = x;          // written twice: the window is always contiguous
            auto& live = hot[(size_t) ch];
            if (std::abs (x) * l1 > floor) live = taps; else if (live > 0) --live;
            if (live == 0) return 0.0;
            const double* w = b.data() + pos + 1;                       // oldest first
            double m = 0.0;
            for (int ph = 0; ph < phases; ++ph)
            {
                const double* k = h[(size_t) ph].data();
                double a0 = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;           // four sums side by side
                for (int j = 0; j < taps; j += 4)
                {
                    a0 += k[j] * w[j]; a1 += k[j + 1] * w[j + 1]; a2 += k[j + 2] * w[j + 2]; a3 += k[j + 3] * w[j + 3];
                }
                m = juce::jmax (m, std::abs ((a0 + a1) + (a2 + a3)));
            }
            return m;
        }
        inline void advance() noexcept { pos = (pos + 1) % taps; }

    private:
        int phases = 8, pos = 0;
        double l1 = 1.0;
        std::vector<std::array<double, taps>> h;
        std::vector<std::array<double, 2 * taps>> hist;
        std::vector<int> hot;
    };

    /** Gain reduction (dB, zero or negative) with a fixed recovery, or an automatic one in two
        parts: the quick part follows every peak; the slow part fills only while the program
        keeps asking for reduction and lets go at its own pace. A lone peak recovers at the
        quick rate, sustained level at the slow one. */
    struct Recovery
    {
        double fast = 0, slow = 0;
        void reset() noexcept { fast = slow = 0; }
        inline double run (double target, double attC, double relC, bool automatic, double slowRelC, double chargeC) noexcept
        {
            fast = target < fast ? target + (fast - target) * attC : target + (fast - target) * relC;
            if (! automatic) { slow = 0; return fast; }
            slow = (target < -0.05 && fast < slow) ? fast + (slow - fast) * chargeC : slow * slowRelC;
            return juce::jmin (fast, slow);
        }
    };

    /** One-pole low-pass (a = exp (-2 pi f / fs)); high-pass is the input less it. */
    struct OnePole
    {
        double z = 0;
        void reset() noexcept { z = 0; }
        inline double lp (double x, double a) noexcept { z = x + (z - x) * a; return z; }
        inline double hp (double x, double a) noexcept { z = x + (z - x) * a; return x - z; }
        static double coef (double hz, double rate) noexcept { return std::exp (-2.0 * juce::MathConstants<double>::pi * hz / rate); }
    };

    /** Soft-knee compression gain (dB, zero or negative) for a level, threshold, ratio and knee width (all dB). */
    inline double kneeGain (double level, double threshold, double ratio, double knee) noexcept
    {
        const double over = level - threshold, slope = 1.0 / ratio - 1.0;
        if (knee > 0.0)
        {
            if (2.0 * over < -knee) return 0.0;
            if (2.0 * std::abs (over) <= knee) { const double d = over + knee * 0.5; return slope * d * d / (2.0 * knee); }
        }
        return over > 0.0 ? slope * over : 0.0;
    }
}
