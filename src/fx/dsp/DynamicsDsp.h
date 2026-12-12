#pragma once

#include "Filters.h"
#include <deque>

/*  Dynamics building blocks: the static curve (gate, expander, two compressors, limiter, with
    soft knees and the upward modes), gain ballistics in dB, a look-ahead brick-wall limiter that
    cannot overshoot, and a 4x true-peak estimator. Everything runs in double precision and
    allocates nothing on the audio thread. */

namespace tonkori::fx::dsp
{
    inline double coefFor (double ms, double rate) noexcept
    {
        return ms <= 0.0 ? 0.0 : std::exp (-1.0 / (0.001 * ms * rate));
    }

    /** Piecewise transfer curve, all levels in dB. Each stage can be switched off. */
    struct Curve
    {
        bool gateOn = false;      double gateThr = -60, gateRange = -80;
        bool expOn = false;       double expThr = -40, expRatio = 2;   bool expUpward = false;  double expMax = 12;
        bool c1On = true;         double c1Thr = -20, c1Ratio = 2;     bool c1Upward = false;   double upMax = 12;
        bool c2On = false;        double c2Thr = -10, c2Ratio = 4;
        bool limOn = false;       double limThr = -1;
        double knee = 0;          // soft-knee width (dB), applied to every corner

        /** Soft corner: blends slope s1 below and s2 above a corner at t (width k). */
        static double corner (double x, double t, double s1, double s2, double k) noexcept
        {
            // returns the change in output relative to the slope-1 line contributed by this corner
            if (k <= 0.0) return x <= t ? 0.0 : (s2 - s1) * (x - t);
            if (x <= t - k * 0.5) return 0.0;
            if (x >= t + k * 0.5) return (s2 - s1) * (x - t);
            const double d = x - t + k * 0.5;
            return (s2 - s1) * d * d / (2.0 * k);
        }

        /** Output level for an input level (without the gate, which has its own ballistics). */
        double output (double x) const noexcept
        {
            double y = x;

            // Downward expander below its threshold: slope expRatio.
            if (expOn && ! expUpward)
                y -= corner (-x, -expThr, 0.0, expRatio - 1.0, knee);   // mirrored: acts below the threshold
            // Upward expander above its threshold (more dynamics), capped.
            if (expOn && expUpward)
                y += juce::jmin (expMax, corner (x, expThr, 0.0, expRatio - 1.0, knee));

            if (c1On && ! c1Upward)
            {
                // compressor 1 from c1Thr (slope 1/r1), compressor 2 from c2Thr (slope 1/r2)
                y += corner (x, c1Thr, 1.0, 1.0 / c1Ratio, knee);
                if (c2On && c2Thr > c1Thr)
                    y += corner (x, c2Thr, 1.0 / c1Ratio, 1.0 / c2Ratio, knee);
            }
            else if (c2On)
                y += corner (x, c2Thr, 1.0, 1.0 / c2Ratio, knee);

            // Upward compressor: quiet signals below the threshold are lifted (slope 1/r), capped.
            if (c1On && c1Upward)
                y += juce::jmin (upMax, corner (-x, -c1Thr, 0.0, 1.0 - 1.0 / c1Ratio, knee));

            if (limOn)
            {
                // hard ceiling with a knee
                const double over = y - limThr;
                if (knee > 0 && over > -knee * 0.5 && over < knee * 0.5)
                {
                    const double d = over + knee * 0.5;
                    y -= d * d / (2.0 * knee);
                }
                else if (over >= knee * 0.5) y = limThr;
            }
            return y;
        }

        /** Gain (dB) for an input level, gate excluded. */
        double gain (double x) const noexcept { return output (x) - x; }

        /** The expander's part of the gain (dB) alone, for a level read by the gate's and the expander's own detector
            (lane B, Build 57: see GateLevel). */
        double expanderGain (double x) const noexcept
        {
            if (! expOn) return 0.0;
            if (! expUpward) return -corner (-x, -expThr, 0.0, expRatio - 1.0, knee);
            return juce::jmin (expMax, corner (x, expThr, 0.0, expRatio - 1.0, knee));
        }
    };

    /** Gain smoothing in dB: attack when the gain falls, release when it rises, with hold. */
    struct Ballistics
    {
        double att = 0, rel = 0;
        int holdSamples = 0, holdCount = 0;
        double g = 0;   // current gain dB

        void set (double attackMs, double releaseMs, double holdMs, double rate) noexcept
        {
            att = coefFor (attackMs, rate);
            rel = coefFor (releaseMs, rate);
            holdSamples = (int) (holdMs * 0.001 * rate);
        }

        inline double process (double target) noexcept
        {
            if (target < g)       { g = target + (g - target) * att; holdCount = holdSamples; }
            else if (holdCount > 0) --holdCount;
            else                  g = target + (g - target) * rel;
            return g;
        }
    };

    /** The level a gate or an expander acts on, in Peak mode (lane B, Build 57). The instant peak dips towards silence
        at every zero crossing, which a compressor never minds (a dip only lets it go) but which shut a gate on a held
        note and took an expander's gain down by tens of dB. So: an instant rise, held for 25 ms (a half cycle at 20 Hz:
        no zero crossing of an audible note reads as a dip), then a 10 ms fall. */
    struct GateLevel
    {
        double env = 0, fall = 0;
        int holdSamples = 0, holdCount = 0;

        void set (double rate) noexcept
        {
            fall = coefFor (10.0, rate);
            holdSamples = (int) (0.025 * rate);
        }

        inline double processDb (double x) noexcept
        {
            const double a = std::abs (x);
            if (a >= env)              { env = a; holdCount = holdSamples; }
            else if (holdCount > 0)    --holdCount;
            else                       env = a + (env - a) * fall;
            return gainToDb (env);
        }
    };

    /** A gate's ballistics (lane B, Build 57): it opens in its attack time, from its range to 0 dB in a straight line
        in dB; while the level stays over the threshold and for the hold time after, it stays open; then it closes to its
        range at its release speed. (The compressor's Ballistics, which the gate used, move down at the attack speed and
        up at the release speed: a gate on them closed at its attack speed and opened at its release speed, after its
        hold. And an attack that was a time constant in dB left a 0.5 ms gate 22 dB down 0.5 ms after the key crossed.) */
    struct GateBallistics
    {
        double attSamples = 1, rel = 0;
        int holdSamples = 0, holdCount = 0;
        double g = 0;   // current gain dB

        void set (double attackMs, double releaseMs, double holdMs, double rate) noexcept
        {
            attSamples = juce::jmax (1.0, attackMs * 0.001 * rate);
            rel = coefFor (releaseMs, rate);
            holdSamples = (int) (holdMs * 0.001 * rate);
        }

        inline double process (bool open, double rangeDb) noexcept
        {
            if (open)                  { g = juce::jmin (0.0, g + juce::jmax (1.0, -rangeDb) / attSamples); holdCount = holdSamples; }   // to 0 dB in the attack time
            else if (holdCount > 0)    --holdCount;
            else                       g = rangeDb + (g - rangeDb) * rel;
            return g;
        }
    };

    /** Level detector: peak (instant) or RMS over a window (one-pole on the square). */
    struct Detector
    {
        bool rms = false;
        double coef = 0, ms = 0;

        void set (bool useRms, double windowMs, double rate) noexcept
        {
            rms = useRms;
            coef = coefFor (windowMs, rate);
        }

        inline double processDb (double x) noexcept
        {
            if (! rms) return gainToDb (std::abs (x));
            ms = x * x + (ms - x * x) * coef;
            return 10.0 * std::log10 (juce::jmax (1e-30, ms)) + 3.0103;   // sine RMS reads as its peak
        }
    };

    /** Polyphase 4x interpolation of a channel for true-peak detection (ITU-R BS.1770 style).
        49-tap windowed sinc centred on a tap, so phase 0 is the original sample delayed by
        exactly 6 samples and phases 1-3 are the points 1/4, 1/2 and 3/4 of a sample later. */
    struct TruePeak4x
    {
        static constexpr int taps = 13;   // per phase (phase 0 has 13, the others 12 + a zero)
        std::array<std::array<double, taps>, 4> h {};
        std::vector<std::array<double, taps>> hist;

        void prepare (int channels)
        {
            constexpr int N = 49;
            for (auto& ph : h) ph.fill (0.0);
            for (int n = 0; n < N; ++n)
            {
                const double t = (n - 24) / 4.0;
                const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (pi * t) / (pi * t);
                const double w = 0.5 - 0.5 * std::cos (2.0 * pi * (n + 1) / (N + 1));
                h[(size_t) (n % 4)][(size_t) (n / 4)] = sinc * w;
            }
            hist.assign ((size_t) channels, {});
        }

        /** Push a sample and return the largest |value| among the 4 points (time: 6 samples ago). */
        inline double push (int ch, double x) noexcept
        {
            auto& hb = hist[(size_t) ch];
            for (int i = taps - 1; i > 0; --i) hb[(size_t) i] = hb[(size_t) i - 1];
            hb[0] = x;
            double m = 0;
            for (int p = 0; p < 4; ++p)
            {
                double acc = 0;
                for (int i = 0; i < taps; ++i) acc += h[(size_t) p][(size_t) i] * hb[(size_t) i];
                m = juce::jmax (m, std::abs (acc));
            }
            return m;
        }

        static constexpr int delay() { return 6; }
    };

    /** Sliding minimum over a fixed window (monotonic deque in a ring). */
    struct SlidingMin
    {
        std::vector<std::pair<juce::uint32, double>> q;   // (index, value), ring
        int head = 0, tail = 0, cap = 1, window = 1;
        juce::uint32 index = 0;                           // wraps (every 12 hours at 48 kHz); ages are compared modulo 2^32

        void prepare (int win)
        {
            window = juce::jmax (1, win);
            cap = juce::nextPowerOfTwo (window + 2);
            q.assign ((size_t) cap, {});
            head = tail = index = 0;
        }

        inline double push (double v) noexcept
        {
            while (tail != head && q[(size_t) ((tail - 1) & (cap - 1))].second >= v) tail = (tail - 1) & (cap - 1);
            q[(size_t) tail] = { index, v };
            tail = (tail + 1) & (cap - 1);
            while ((juce::uint32) (index - q[(size_t) head].first) >= (juce::uint32) window) head = (head + 1) & (cap - 1);
            ++index;
            return q[(size_t) head].second;
        }
    };

    /** Look-ahead brick-wall limiter, linked across channels.

        For each input sample the gain that would keep it under the ceiling is computed; a sliding
        minimum over the look-ahead window followed by a moving average of the same length gives a
        smooth gain that has already reached every peak's requirement when that peak leaves the
        delay line (no overshoot by construction). Release is program dependent: sustained limiting
        slows it down (less distortion), isolated peaks recover at the release offset. */
    struct LookaheadLimiter
    {
        int L = 64;                 // look-ahead samples
        double ceiling = 1.0;       // linear
        bool truePeak = false;
        double releaseMs = 100, offsetMs = 5, velocityMs = 200, curve = 1.0;
        double rate = 48000;

        DelayLine delay;
        SlidingMin smin;
        std::vector<double> avg;    // ring for the moving average
        double avgSum = 0;
        int avgPos = 0;
        double env = 1.0, grAvg = 0.0, velCoef = 0;
        TruePeak4x tp;
        int channels = 2;
        double lastGain = 1.0;

        void prepare (double sampleRate, int numChannels, int lookaheadSamples)
        {
            rate = sampleRate;
            channels = numChannels;
            L = juce::jmax (1, lookaheadSamples);
            const int tpDelay = TruePeak4x::delay();
            delay.prepare (numChannels, L + tpDelay + 4);
            smin.prepare (L + 1);
            avg.assign ((size_t) L, 1.0);
            avgSum = (double) L;
            avgPos = 0;
            env = 1.0; grAvg = 0; lastGain = 1.0;
            tp.prepare (numChannels);
            velCoef = coefFor (velocityMs, rate);
        }

        int latency() const noexcept { return L + (truePeak ? TruePeak4x::delay() : 0); }

        /** Process one frame (all channels) in place. Returns the gain applied (linear). */
        inline double processFrame (float* const* data, int i) noexcept
        {
            double peak = 0;
            for (int c = 0; c < channels; ++c)
            {
                const double x = data[c][i];
                peak = juce::jmax (peak, truePeak ? tp.push (c, x) : std::abs (x));
            }
            const double target = peak > ceiling ? ceiling / peak : 1.0;

            const double m = smin.push (target);
            avgSum += m - avg[(size_t) avgPos];
            avg[(size_t) avgPos] = m;
            avgPos = (avgPos + 1) % L;
            const double smooth = juce::jmin (1.0, avgSum / (double) L);

            // program-dependent release
            const double grDb = -gainToDb (smooth);
            grAvg = grDb + (grAvg - grDb) * velCoef;
            const double depth = juce::jlimit (0.0, 1.0, grAvg / 6.0);
            const double relMs = offsetMs + (releaseMs - offsetMs) * std::pow (depth, curve);
            const double rc = coefFor (juce::jmax (0.1, relMs), rate);
            if (smooth < env) env = smooth;
            else env = smooth + (env - smooth) * rc;

            const int d = latency();
            for (int c = 0; c < channels; ++c)
            {
                const float y = (float) (delay.push (c, data[c][i], d) * env);
                // safety: the scheme cannot overshoot on sample peaks; guard against rounding
                data[c][i] = juce::jlimit ((float) -ceiling, (float) ceiling, y);
            }
            delay.advance();
            lastGain = env;
            return env;
        }
    };
}
