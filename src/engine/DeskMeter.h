#pragma once

#include <JuceHeader.h>

namespace te = tracktion;

/*  The mixer's strip meters (Build 67).

    Each strip meter measures, sample by sample on the audio thread:

    Sample peak   the largest |x| since the screen last looked, exactly.
    True peak     the largest value between the samples, found by oversampling with a polyphase windowed-sinc
                  interpolator in 64-bit (coefficients, history and sums). The factor follows the rate: the smallest
                  power of two whose own sampling grid loses at most 0.05 dB below 26 kHz (or below Nyquist, if lower).
                  That is 16x at 44.1, 48 and 88.2 kHz, 8x at 96 and 176.4 kHz, 4x from 192 kHz up. (8x at 88.2 and
                  4x at 176.4 would lose 0.058 dB at 26 kHz: cos(pi f / (L fs)).)
    RMS           the exact mean square over the last 300 ms: a running sum of 1 ms bins, in 64-bit. Read plain (a
                  sine reads 3.01 dB under its peak) or with the +3 dB alignment (a sine reads its peak, AES17).
    Overs         N full-scale samples in a row (N from 1 to 10; full scale is the largest 24-bit code), carried from
                  one block to the next.

    The audio thread writes atomics; the screen takes them once a frame (take() resets the peaks). Nothing here
    allocates or locks once prepared. */

namespace tonkori::deskmeter
{
    /** The largest 24-bit code, as a float: an over is counted from here. */
    inline constexpr float fullScale = 8388607.0f / 8388608.0f;

    struct Design { int factor = 16; int tapsPerPhase = 32; };

    /** The oversampling for a rate: the smallest power of two (4 at least) whose grid alone loses at most 0.0495 dB
        at min(26 kHz, Nyquist); taps a phase so the filter adds under 0.005 dB. */
    inline Design designFor (double rate)
    {
        const double fmax = std::min (26000.0, rate * 0.5);
        const double floorGain = std::pow (10.0, -0.0495 / 20.0);
        int factor = 4;
        while (factor < 32 && std::cos (juce::MathConstants<double>::pi * fmax / (factor * rate)) < floorGain) factor *= 2;
        const int taps = rate < 60000.0 ? 32 : rate < 120000.0 ? 16 : 12;
        return { factor, taps };
    }

    //==============================================================================
    class TruePeak
    {
    public:
        using Sample = double;

        /** The interpolator's coefficients, phase by phase ([p * taps + t] multiplies x[n - t]): a Kaiser-windowed sinc
            (beta 8) cut at the input's Nyquist, each phase scaled so the phases pass DC at unity on average. */
        static std::vector<double> coefficientsFor (double rate)
        {
            const auto d = designFor (rate);
            const int L = d.factor, T = d.tapsPerPhase, N = L * T;
            const double beta = 8.0;
            auto bessel = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
            std::vector<double> h ((size_t) N);
            for (int n = 0; n < N; ++n)
            {
                const double m = n - (N - 1) / 2.0;
                const double x = m / L;
                const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                const double r = 2.0 * n / (N - 1) - 1.0;
                h[(size_t) n] = sinc * bessel (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel (beta);
            }
            std::vector<double> c ((size_t) N);
            double sum = 0.0;
            for (int p = 0; p < L; ++p)
                for (int t = 0; t < T; ++t)
                {
                    c[(size_t) (p * T + t)] = h[(size_t) (t * L + p)];
                    sum += h[(size_t) (t * L + p)];
                }
            const double norm = L / sum;             // the phases' mean DC gain is 1
            for (auto& v : c) v *= norm;
            return c;
        }

        void prepare (double rate)
        {
            const auto d = designFor (rate);
            L = d.factor;
            T = d.tapsPerPhase;
            const auto c = coefficientsFor (rate);
            // each phase reversed, so it runs along the history oldest first
            reversed.assign ((size_t) (L * T), 0.0);
            for (int p = 0; p < L; ++p)
                for (int t = 0; t < T; ++t)
                    reversed[(size_t) (p * T + (T - 1 - t))] = c[(size_t) (p * T + t)];
            history.assign ((size_t) (2 * T), 0.0);
            pos = 0;
        }

        void reset() noexcept { std::fill (history.begin(), history.end(), 0.0); pos = 0; }

        int length() const noexcept { return T; }
        int factor() const noexcept { return L; }

        /** One input sample; returns the largest |value| of its L interpolated points and the sample itself. */
        inline double tick (float xf) noexcept
        {
            const double x = (double) xf;
            history[(size_t) pos] = x;
            history[(size_t) (pos + T)] = x;
            const double* w = history.data() + pos + 1;         // the last T samples, oldest first
            double peak = std::abs (x);                         // never under the sample itself
            for (int p = 0; p < L; ++p)
            {
                const double* c = reversed.data() + p * T;
                double acc = 0.0;
                for (int t = 0; t < T; ++t) acc += c[t] * w[t];
                peak = std::max (peak, std::abs (acc));
            }
            if (++pos == T) pos = 0;
            return peak;
        }

    private:
        int L = 16, T = 32, pos = 0;
        std::vector<double> reversed, history;
    };

    //==============================================================================
    struct Reading
    {
        int channels = 0;
        float peak[2] {};           // sample peak since the last take (linear)
        float truePeak[2] {};       // true peak since the last take (linear; 0 when true peak is off)
        double meanSquare[2] {};    // over the last 300 ms
        bool over[2] {};            // an over since the last take
    };

    /** RMS in dB from a mean square; with the +3 dB alignment a sine reads its peak level. */
    inline double rmsDb (double meanSquare, bool plus3)
    {
        const double db = 10.0 * std::log10 (std::max (meanSquare, 1e-30));
        return plus3 ? db + 20.0 * std::log10 (juce::MathConstants<double>::sqrt2) : db;
    }

    //==============================================================================
    class Core
    {
    public:
        static constexpr int maxChannels = 2;
        static constexpr int rmsBins = 300;          // 300 ms in 1 ms bins

        void prepare (double rate)
        {
            fs = rate;
            binLength = std::max (1, (int) std::lround (rate / 1000.0));
            for (auto& c : ch)
            {
                c.tp.prepare (rate);
                c.bins.assign ((size_t) rmsBins, 0.0);
                c.binSum = 0.0; c.total = 0.0; c.binFill = 0; c.binIndex = 0; c.binsFilled = 0; c.run = 0;
            }
            for (int i = 0; i < maxChannels; ++i) { peak[i] = 0.0f; tpeak[i] = 0.0f; ms[i] = 0.0; overSeen[i] = false; }
        }

        void setTruePeak (bool on) noexcept         { truePeakWanted.store (on, std::memory_order_relaxed); }
        bool truePeakOn() const noexcept            { return truePeakWanted.load (std::memory_order_relaxed); }
        void setOverSamples (int n) noexcept        { overRun.store (juce::jlimit (1, 10, n), std::memory_order_relaxed); }
        int overSamples() const noexcept            { return overRun.load (std::memory_order_relaxed); }
        double sampleRate() const noexcept          { return fs; }

        /** Audio thread. A mono buffer is measured as both sides. One thread at a time: a second caller (a graph
            being rebuilt beside the one playing) leaves at once instead of sharing the history. */
        template<typename SampleType>   // the engine's 64-bit block (main line, 16 Dec), or a 32-bit one
        void process (const juce::AudioBuffer<SampleType>& b, int start, int n) noexcept
        {
            const int nch = std::min (maxChannels, b.getNumChannels());
            if (nch <= 0 || n <= 0) return;
            if (busy.test_and_set (std::memory_order_acquire)) return;
            struct Release { std::atomic_flag& f; ~Release() { f.clear (std::memory_order_release); } } release { busy };
            channelsSeen.store (nch, std::memory_order_relaxed);
            const bool doTp = truePeakWanted.load (std::memory_order_relaxed);
            const int needed = overRun.load (std::memory_order_relaxed);
            for (int c = 0; c < maxChannels; ++c)
            {
                const SampleType* x = b.getReadPointer (std::min (c, nch - 1), start);
                auto& s = ch[(size_t) c];
                float pk = 0.0f;
                double tpk = 0.0;
                bool over = false;
                for (int i = 0; i < n; ++i)
                {
                    const double vd = (double) x[i];
                    const float v = (float) vd;
                    const float a = std::abs (v);
                    pk = std::max (pk, a);
                    if (doTp) tpk = std::max (tpk, s.tp.tick (v));
                    if (a >= fullScale) { if (++s.run >= needed) over = true; }
                    else s.run = 0;
                    s.binSum += vd * vd;          // the RMS sums in 64-bit
                    if (++s.binFill == binLength) closeBin (s);
                }
                atomicMax (peak[c], pk);
                if (doTp) atomicMax (tpeak[c], (float) tpk);
                if (over) overSeen[c].store (true, std::memory_order_relaxed);
                const int bins = std::max (1, s.binsFilled);
                ms[c].store (s.total / ((double) bins * binLength), std::memory_order_relaxed);
            }
        }

        /** Message thread, once a frame: the peaks and overs since the last take, and the RMS now. */
        Reading take() noexcept
        {
            Reading r;
            r.channels = channelsSeen.load (std::memory_order_relaxed);
            for (int c = 0; c < maxChannels; ++c)
            {
                r.peak[c] = peak[c].exchange (0.0f, std::memory_order_relaxed);
                r.truePeak[c] = tpeak[c].exchange (0.0f, std::memory_order_relaxed);
                r.meanSquare[c] = ms[c].load (std::memory_order_relaxed);
                r.over[c] = overSeen[c].exchange (false, std::memory_order_relaxed);
            }
            return r;
        }

    private:
        struct Channel
        {
            TruePeak tp;
            std::vector<double> bins;
            double binSum = 0.0, total = 0.0;
            int binFill = 0, binIndex = 0, binsFilled = 0, run = 0;
        };

        void closeBin (Channel& s) noexcept
        {
            auto& slot = s.bins[(size_t) s.binIndex];
            s.total += s.binSum - slot;
            slot = s.binSum;
            s.binSum = 0.0;
            s.binFill = 0;
            if (s.binsFilled < rmsBins) ++s.binsFilled;
            if (++s.binIndex == rmsBins)
            {
                // once round the ring, the total is summed afresh: no drift from adding and taking away
                s.binIndex = 0;
                double t = 0.0;
                for (double v : s.bins) t += v;
                s.total = t;
            }
        }

        static void atomicMax (std::atomic<float>& a, float v) noexcept
        {
            float cur = a.load (std::memory_order_relaxed);
            while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
        }

        double fs = 48000.0;
        int binLength = 48;
        std::array<Channel, maxChannels> ch;
        std::atomic<float> peak[maxChannels] {}, tpeak[maxChannels] {};
        std::atomic<double> ms[maxChannels] {};
        std::atomic<bool> overSeen[maxChannels] {};
        std::atomic<bool> truePeakWanted { false };
        std::atomic<int> overRun { 3 }, channelsSeen { 2 };
        std::atomic_flag busy = ATOMIC_FLAG_INIT;
    };

    //==============================================================================
    /** Feeds a core from an engine tap (the volume plug-in's pre- or post-fader tap, patch 0030). */
    struct Tap : te::LevelMeasurer::AudioTap
    {
        explicit Tap (Core& c) : core (c) {}
        void tapAudio (const juce::AudioBuffer<float>& b, int start, int n) noexcept override  { core.process (b, start, n); }
        void tapAudio (const juce::AudioBuffer<double>& b, int start, int n) noexcept override { core.process (b, start, n); }
        Core& core;
    };
}
