#pragma once

#include <JuceHeader.h>

/*  Professional meter ballistics, computed sample by sample on the audio thread.

    VU (IEC 60268-17 / ANSI C16.5): full-wave rectified average through a second-order
        "needle" (damping 0.813, natural frequency 13.51 rad/s): a sine step reaches 99 % in
        300 ms and overshoots by 1.25 %. Reads as the sine-peak equivalent, so a sine at the
        reference level (e.g. -18 dBFS) shows 0 VU.
    PPM Type I (DIN 45406, Nordic N9) and Type II (BBC, EBU): quasi-peak. The rectified signal
        charges a hold stage and a short smoothing stage, fitted to the published tone-burst
        figures (5 kHz bursts: Type I reads about -1 dB at 10 ms, -2 at 5 ms, -4 at 3 ms;
        Type II about -2 dB at 10 ms, -4 at 5 ms, -9 at 1.5 ms); return 20 dB in 1.7 s
        (Type I) or 24 dB in 2.8 s (Type II).
    Digital peak (IEC 60268-18 style): sample peak, held 1.5 s, then returns 20 dB in 1.7 s.
    True peak: 4x oversampled (BS.1770 interpolator), opt-in per meter.
    RMS / K-System (Katz K-20, K-14, K-12): mean square with a 300 ms time constant, sine
        calibrated (AES17: a sine reads its peak level).
    Correlation: normalised L.R product averaged over 300 ms (+1 mono, 0 unrelated, -1 out of phase).

    The UI reads the results at display rate from atomics; nothing here allocates or locks. */

namespace tonkori::meters
{
    enum class Scale { digitalPeak, truePeak, vu, ppmTypeI, ppmNordic, ppmBbc, ppmEbu, k20, k14, k12, rms };

    inline juce::StringArray scaleNames()
    {
        return { "Digital peak (dBFS)", "True peak (dBTP)", "VU (IEC 60268-17)", "PPM Type I (DIN)", "PPM Nordic (N9)",
                 "PPM BBC (IIa)", "PPM EBU (IIb)", "K-20", "K-14", "K-12", "RMS (AES17)" };
    }

    struct Constants
    {
        static constexpr double vuZeta = 0.8127169864286775, vuOmega = 13.512362974624697;
        static constexpr double ppmIAttack = 0.0013, ppmISmooth = 0.0031, ppmIReturnDbPerSec = 20.0 / 1.7;
        static constexpr double ppmIIAttack = 0.0021, ppmIISmooth = 0.0040, ppmIIReturnDbPerSec = 24.0 / 2.8;
        static constexpr double rmsTau = 0.3, corrTau = 0.3;
        static constexpr double peakHoldSec = 1.5, peakReturnDbPerSec = 20.0 / 1.7;
    };

    //==============================================================================
    /** One channel's ballistics. */
    class ChannelMeter
    {
    public:
        void prepare (double sampleRate)
        {
            fs = sampleRate;
            // VU needle: bilinear transform of wn^2 / (s^2 + 2 zeta wn s + wn^2)
            {
                const double wn = Constants::vuOmega, z = Constants::vuZeta, k = 2.0 * fs;
                const double a0 = k * k + 2.0 * z * wn * k + wn * wn;
                vb0 = wn * wn / a0; vb1 = 2.0 * vb0; vb2 = vb0;
                va1 = (2.0 * wn * wn - 2.0 * k * k) / a0;
                va2 = (k * k - 2.0 * z * wn * k + wn * wn) / a0;
            }
            auto coeff = [this] (double tau) { return 1.0 - std::exp (-1.0 / (tau * fs)); };
            kIa = coeff (Constants::ppmIAttack);  kIs = coeff (Constants::ppmISmooth);
            kIIa = coeff (Constants::ppmIIAttack); kIIs = coeff (Constants::ppmIISmooth);
            decI  = std::pow (10.0, -Constants::ppmIReturnDbPerSec / 20.0 / fs);
            decII = std::pow (10.0, -Constants::ppmIIReturnDbPerSec / 20.0 / fs);
            kRms = coeff (Constants::rmsTau);
            reset();
            // PPM calibration: a steady 5 kHz sine of amplitude 1 must read 1.
            calI = calII = 1.0;
            ChannelMeter probe = *this;
            const double w = juce::MathConstants<double>::twoPi * 5000.0 / fs;
            double mI = 0, mII = 0;
            const int n = (int) (0.2 * fs);
            for (int i = 0; i < n; ++i)
            {
                probe.tick ((float) std::sin (w * i));
                if (i > n / 2) { mI = juce::jmax (mI, probe.yIs); mII = juce::jmax (mII, probe.yIIs); }
            }
            calI = mI > 0 ? 1.0 / mI : 1.0;
            calII = mII > 0 ? 1.0 / mII : 1.0;
            reset();
        }

        void reset()
        {
            vx1 = vx2 = vy1 = vy2 = 0;
            yIh = yIs = yIIh = yIIs = 0;
            ms = 0;
        }

        /** One sample. Returns |x| for the caller's peak tracking. */
        inline float tick (float xf) noexcept
        {
            const double x = std::abs ((double) xf);
            // VU
            const double v = vb0 * x + vb1 * vx1 + vb2 * vx2 - va1 * vy1 - va2 * vy2;
            vx2 = vx1; vx1 = x; vy2 = vy1; vy1 = v;
            // PPM Type I and II
            if (x > yIh) yIh += (x - yIh) * kIa; else yIh *= decI;
            yIs += (yIh - yIs) * kIs;
            if (x > yIIh) yIIh += (x - yIIh) * kIIa; else yIIh *= decII;
            yIIs += (yIIh - yIIs) * kIIs;
            // RMS
            ms += (x * x - ms) * kRms;
            return (float) x;
        }

        /** Sine-peak-equivalent linear values (a sine of amplitude A reads A on every scale). */
        double vu() const noexcept       { return juce::jmax (0.0, vy1) * juce::MathConstants<double>::halfPi; }
        double ppmI() const noexcept     { return yIs * calI; }
        double ppmII() const noexcept    { return yIIs * calII; }
        double rms() const noexcept      { return std::sqrt (juce::jmax (0.0, ms)) * juce::MathConstants<double>::sqrt2; }

        double fs = 48000;

    private:
        double vb0 = 0, vb1 = 0, vb2 = 0, va1 = 0, va2 = 0, vx1 = 0, vx2 = 0, vy1 = 0, vy2 = 0;
        double kIa = 0, kIs = 0, kIIa = 0, kIIs = 0, decI = 1, decII = 1, kRms = 0;
        double yIh = 0, yIs = 0, yIIh = 0, yIIs = 0, ms = 0, calI = 1, calII = 1;
    };

    //==============================================================================
    /** 4x true-peak interpolator (polyphase, Kaiser-windowed sinc). */
    class TruePeak
    {
    public:
        void prepare()
        {
            constexpr int factor = 4, taps = 12;
            phases.fill (0.0);
            const double beta = 6.0;
            auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
            const int len = factor * taps;
            for (int p = 0; p < factor; ++p)
                for (int t = 0; t < taps; ++t)
                {
                    const int n = t * factor + p;
                    const double m = n - (len - 1) / 2.0;
                    const double x = m / factor;
                    const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                    const double r = 2.0 * n / (len - 1) - 1.0;
                    const double w = bessel (beta * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / bessel (beta);
                    phases[(size_t) (p * taps + t)] = sinc * w;
                }
            hist.fill (0.0);
            pos = 0;
        }

        inline float tick (float x) noexcept
        {
            constexpr int factor = 4, taps = 12;
            hist[(size_t) pos] = x;
            double peak = 0;
            for (int p = 0; p < factor; ++p)
            {
                double acc = 0;
                const double* c = phases.data() + p * taps;
                for (int t = 0; t < taps; ++t) acc += c[t] * hist[(size_t) ((pos - t + 16) & 15)];
                peak = juce::jmax (peak, std::abs (acc));
            }
            pos = (pos + 1) & 15;
            return (float) peak;
        }

    private:
        std::array<double, 48> phases {};     // 64-bit coefficients and state (precision policy, group 128)
        std::array<double, 16> hist {};
        int pos = 0;
    };

    //==============================================================================
    /** Everything a stereo (or mono) meter shows. Fed on the audio thread, read by the UI. */
    class MeterCore
    {
    public:
        static constexpr int maxChannels = 2;

        void prepare (double sampleRate)
        {
            for (auto& c : ch) c.prepare (sampleRate);
            for (auto& t : tp) t.prepare();
            kCorr = 1.0 - std::exp (-1.0 / (Constants::corrTau * sampleRate));
            lr = ll = rr = 0;
            preparedRate.store (sampleRate);
        }

        std::atomic<bool> wantTruePeak { false }, wantScope { false };

        /** Audio thread. Takes the engine's 64-bit block (main line, 16 Dec) or a 32-bit one; the
            correlation sums run in 64-bit either way, the ballistics on the display's 32-bit values. */
        template<typename SampleType>
        void process (const juce::AudioBuffer<SampleType>& b, int start, int n) noexcept
        {
            const int nch = juce::jmin (maxChannels, b.getNumChannels());
            if (nch == 0 || n <= 0) return;
            const bool doTp = wantTruePeak.load (std::memory_order_relaxed);
            const bool doScope = wantScope.load (std::memory_order_relaxed);
            const SampleType* L = b.getReadPointer (0, start);
            const SampleType* R = nch > 1 ? b.getReadPointer (1, start) : L;

            float pk[2] = { 0, 0 }, tpk[2] = { 0, 0 };
            for (int i = 0; i < n; ++i)
            {
                const double ld = (double) L[i], rd = (double) R[i];
                const float l = (float) ld, r = (float) rd;
                pk[0] = juce::jmax (pk[0], ch[0].tick (l));
                pk[1] = juce::jmax (pk[1], ch[1].tick (r));
                if (doTp) { tpk[0] = juce::jmax (tpk[0], tp[0].tick (l)); tpk[1] = juce::jmax (tpk[1], tp[1].tick (r)); }
                lr += (ld * rd - lr) * kCorr;
                ll += (ld * ld - ll) * kCorr;
                rr += (rd * rd - rr) * kCorr;
                if (doScope)
                {
                    const int w = scopeWrite.load (std::memory_order_relaxed);
                    scopeL[(size_t) w].store (l, std::memory_order_relaxed); scopeR[(size_t) w].store (r, std::memory_order_relaxed);
                    scopeWrite.store ((w + 1) & (scopeSize - 1), std::memory_order_release);
                }
            }
            channels.store (nch);
            for (int c = 0; c < 2; ++c)
            {
                atomicMax (samplePeak[c], pk[c]);
                if (doTp) atomicMax (truePeak[c], tpk[c]);
                vu[c].store ((float) ch[c].vu());
                ppmI[c].store ((float) ch[c].ppmI());
                ppmII[c].store ((float) ch[c].ppmII());
                rms[c].store ((float) ch[c].rms());
            }
            const double den = std::sqrt (ll * rr);
            correlation.store (den > 1e-12 ? (float) juce::jlimit (-1.0, 1.0, lr / den) : 0.0f);
        }

        //==============================================================================
        // UI side
        std::atomic<float> samplePeak[2] {}, truePeak[2] {}, vu[2] {}, ppmI[2] {}, ppmII[2] {}, rms[2] {};
        std::atomic<float> correlation { 0 };
        std::atomic<int> channels { 2 };
        std::atomic<double> preparedRate { 0 };

        /** Peak since the last call (and resets it). */
        float takeSamplePeak (int c) { return samplePeak[c].exchange (0.0f); }
        float takeTruePeak (int c)   { return truePeak[c].exchange (0.0f); }

        /** Message thread: one owner calls publish() at display rate; every display reads the
            published values, so several meters on one core all see every peak. */
        void publish()
        {
            for (int c = 0; c < 2; ++c) { publishedPeak[c] = takeSamplePeak (c); publishedTrue[c] = takeTruePeak (c); }
        }
        float publishedPeak[2] {}, publishedTrue[2] {};

        static constexpr int scopeSize = 4096;
        // read by the displays while the audio thread writes: atomic samples (relaxed; the same plain loads and stores
        // on arm64 and x86-64), so a display may see a sample a block older or newer, and never a torn or undefined one
        std::array<std::atomic<float>, scopeSize> scopeL {}, scopeR {};
        std::atomic<int> scopeWrite { 0 };

    private:
        std::array<ChannelMeter, 2> ch;
        std::array<TruePeak, 2> tp;
        double kCorr = 0, lr = 0, ll = 0, rr = 0;

        static void atomicMax (std::atomic<float>& a, float v) noexcept
        {
            float cur = a.load (std::memory_order_relaxed);
            while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
        }
    };

    //==============================================================================
    /** Display ballistics for the peak scales (hold, then IEC 60268-18 return) and dB mapping. */
    struct PeakDisplay
    {
        float db = -120.0f, holdDb = -120.0f;
        double holdUntil = 0;
        bool over = false;

        void update (float linearPeak, double nowSeconds, double dtSeconds)
        {
            const float in = juce::Decibels::gainToDecibels (linearPeak, -120.0f);
            const float fallen = db - (float) (Constants::peakReturnDbPerSec * dtSeconds);
            db = juce::jmax (in, fallen);
            if (in >= holdDb || nowSeconds > holdUntil) { holdDb = in; holdUntil = nowSeconds + Constants::peakHoldSec; }
            holdDb = juce::jmax (holdDb, db);
            if (linearPeak >= 1.0f) over = true;
        }
    };

    /** Reading in dB for a scale, relative to full scale (sine-peak equivalent). */
    inline float readingDb (const MeterCore& m, Scale s, int c)
    {
        auto toDb = [] (float v) { return juce::Decibels::gainToDecibels (v, -120.0f); };
        switch (s)
        {
            case Scale::vu:                                return toDb (m.vu[c].load());
            case Scale::ppmTypeI: case Scale::ppmNordic:   return toDb (m.ppmI[c].load());
            case Scale::ppmBbc: case Scale::ppmEbu:        return toDb (m.ppmII[c].load());
            case Scale::k20: case Scale::k14: case Scale::k12: case Scale::rms: return toDb (m.rms[c].load());
            default:                                       return -120.0f;
        }
    }

    /** dB offset of the scale's 0 mark relative to dBFS, for a given alignment reference. */
    inline float scaleZeroDbfs (Scale s, float referenceDbfs)
    {
        switch (s)
        {
            case Scale::k20: return -20.0f;
            case Scale::k14: return -14.0f;
            case Scale::k12: return -12.0f;
            case Scale::vu: case Scale::ppmNordic: case Scale::ppmEbu: case Scale::ppmBbc: return referenceDbfs;
            case Scale::ppmTypeI: return referenceDbfs + 9.0f;   // DIN: alignment level sits at -9
            default: return 0.0f;
        }
    }
}
