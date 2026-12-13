#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

/*  DSD's own arithmetic, with no JUCE in it: the 1-bit modulator that turns PCM into DSD, the
    interpolators that bring PCM up to the DSD rate, and DSD over PCM (DoP), the way a DSD converter
    hands its bits to a Mac through Core Audio.

    Level convention (the same as the decoder, DsdDecoder.h): a fully modulated stream is +-1.0, so
    the SACD "0 dB" reference (50 % modulation) is -6.02 dBFS. The modulator holds its input to
    +-0.75 (75 % modulation, -2.5 dBFS): above that a 1-bit loop of this order can lose stability,
    and the SACD format itself allows peaks to about 71 %.

    Bit order everywhere in Tonkori's DSD code: one byte holds 8 one-bit samples, the most
    significant bit is the earliest (DSDIFF's order; DSF files are LSB-first and are turned round
    by the reader and the writer). */

namespace tonkori::dsd
{
    /** 44.1 kHz family only: DSD64 = 2.8224 MHz, DSD128 = 5.6448 MHz, DSD256 = 11.2896 MHz. */
    inline double rateForMultiple (int multiple) noexcept     { return 2822400.0 * multiple; }

    inline uint8_t reverseBitsInByte (uint8_t b) noexcept
    {
        b = (uint8_t) ((b & 0xF0) >> 4 | (b & 0x0F) << 4);
        b = (uint8_t) ((b & 0xCC) >> 2 | (b & 0x33) << 2);
        b = (uint8_t) ((b & 0xAA) >> 1 | (b & 0x55) << 1);
        return b;
    }

    constexpr uint8_t silenceByte = 0x69;      // DSD's idle pattern (decodes to 0)

    //==============================================================================
    /** 7th-order 1-bit delta-sigma modulator, error-feedback form in four monic second-order
        sections (numerically robust in double precision).

        Noise transfer function: zeros at the Legendre-optimal points across 0-20 kHz at DSD64
        (they scale with the rate: 0-40 kHz at DSD128, 0-80 kHz at DSD256), poles placed by
        Schreier's method for a peak noise gain of 1.25. Measured at DSD64 with a 1 kHz tone at
        -6 dBFS: about 105 dB signal-to-noise in 0-20 kHz; stable with sines up to 0.8. If the
        loop ever runs away (it should not with its input held to +-0.75), its state is cleared and
        the event counted. */
    class Modulator
    {
    public:
        static constexpr double inputLimit = 0.75;

        void reset() noexcept
        {
            std::fill (std::begin (s1), std::end (s1), 0.0);
            std::fill (std::begin (s2), std::end (s2), 0.0);
            acc = 0; bitsInAcc = 0;
        }

        /** n samples at the DSD rate in; n/8 bytes out (MSB = earliest). n must be a multiple of 8. */
        void process (const float* in, int n, uint8_t* out) noexcept
        {
            for (int i = 0; i < n; ++i)
            {
                double x = in[i];
                if (x > inputLimit)       { x = inputLimit;  ++limited; }
                else if (x < -inputLimit) { x = -inputLimit; ++limited; }

                double w = 0.0;
                for (int k = 0; k < numSections; ++k) w += s1[k];
                const double v = x + w;
                const bool one = v >= 0.0;
                const double q = one ? 1.0 : -1.0;

                if (std::abs (v) > runawayLevel)
                {
                    ++runaways;
                    std::fill (std::begin (s1), std::end (s1), 0.0);
                    std::fill (std::begin (s2), std::end (s2), 0.0);
                }
                else
                {
                    double e = q - v;
                    for (int k = 0; k < numSections; ++k)
                    {
                        const double* c = sections[k];
                        const double y = e + s1[k];
                        s1[k] = c[0] * e - c[2] * y + s2[k];
                        s2[k] = c[1] * e - c[3] * y;
                        e = y;
                    }
                }

                acc = (uint8_t) ((acc << 1) | (one ? 1 : 0));
                if (++bitsInAcc == 8) { *out++ = acc; acc = 0; bitsInAcc = 0; }
            }
        }

        int64_t limitedSamples() const noexcept     { return limited; }
        int64_t runawayCount() const noexcept       { return runaways; }

    private:
        static constexpr int numSections = 4;
        static constexpr double runawayLevel = 8.0;
        // b1, b2 (zeros), a1, a2 (poles) of each section: (1 + b1 z^-1 + b2 z^-2) / (1 + a1 z^-1 + a2 z^-2)
        static constexpr double sections[numSections][4] =
        {
            { -1.0,                 0.0, -0.90512222937531706, 0.0 },
            { -1.9996031319316019,  1.0, -1.8264445178207247,  0.83553536021830654 },
            { -1.9986751988816913,  1.0, -1.8736533169680654,  0.8829988003253777 },
            { -1.9978298366295812,  1.0, -1.9468117554910709,  0.95653862224883013 },
        };
        double s1[numSections] {}, s2[numSections] {};
        uint8_t acc = 0;
        int bitsInAcc = 0;
        int64_t limited = 0, runaways = 0;
    };

    //==============================================================================
    /** Integer-factor polyphase interpolator: a Kaiser-windowed sinc of T*L + 1 taps, cut off at
        the input's Nyquist frequency. Its delay is T*L/2 output samples, a whole number. */
    class Interpolator
    {
    public:
        Interpolator (int factor, int tapsPerPhase, double kaiserBeta)
            : L (std::max (1, factor)), T (std::max (2, tapsPerPhase))
        {
            const int N = T * L + 1;
            const double centre = (N - 1) * 0.5, fc = 0.5 / L;           // cycles per output sample
            std::vector<double> h ((size_t) N);
            double sum = 0.0;
            for (int n = 0; n < N; ++n)
            {
                const double t = n - centre;
                const double x = 2.0 * fc * t;
                const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
                const double r = t / (centre + 0.5);
                const double w = besselI0 (kaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / besselI0 (kaiserBeta);
                h[(size_t) n] = 2.0 * fc * sinc * w;
                sum += h[(size_t) n];
            }
            // phase p, tap k: h[p + k*L]; T + 1 taps a phase (the last ones zero where they run past N)
            phase.assign ((size_t) L * (size_t) (T + 1), 0.0);
            for (int p = 0; p < L; ++p)
                for (int k = 0; k <= T; ++k)
                    if (const int n = p + k * L; n < N)
                        phase[(size_t) (p * (T + 1) + k)] = h[(size_t) n] * L / sum;
            history.assign ((size_t) (2 * (T + 1)), 0.0);
        }

        int factor() const noexcept             { return L; }
        int delayInOutputSamples() const noexcept { return T * L / 2; }

        void reset() noexcept                   { std::fill (history.begin(), history.end(), 0.0); pos = 0; }

        /** n input samples in, n * factor() out. */
        void process (const float* in, int n, float* out) noexcept
        {
            const int H = T + 1;
            for (int i = 0; i < n; ++i)
            {
                // a doubled ring: the newest H samples are always contiguous at [pos, pos + H), newest first
                pos = (pos == 0) ? H - 1 : pos - 1;
                history[(size_t) pos] = history[(size_t) (pos + H)] = in[i];
                const double* x = history.data() + pos;
                for (int p = 0; p < L; ++p)
                {
                    const double* c = phase.data() + (size_t) p * (size_t) H;
                    double acc = 0.0;
                    for (int k = 0; k < H; ++k) acc += c[k] * x[k];
                    *out++ = (float) acc;
                }
            }
        }

    private:
        static constexpr double pi = 3.14159265358979323846;
        int L, T, pos = 0;
        std::vector<double> phase, history;     // 64-bit coefficients and state (precision policy, group 128)

        static double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 64; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
                if (term < sum * 1e-17) break;
            }
            return sum;
        }
    };

    //==============================================================================
    /** PCM to DSD for one channel, streaming: PCM at 44.1, 88.2, 176.4 or 352.8 kHz is brought to
        DXD (352.8 kHz) if it is below it (64 taps a phase, about 95 dB image rejection), then to the
        DSD rate (24 taps a phase), then modulated. The filters' delay is taken out, so DSD sample k
        lines up with PCM sample k * (DSD rate / PCM rate). finish() flushes the tail and trims the
        stream to exactly that many DSD samples. */
    class PcmToDsd
    {
    public:
        static bool canConvert (double pcmRate, double dsdRate) noexcept
        {
            const double ratio = dsdRate / pcmRate;
            const int r = (int) std::lround (ratio);
            if (std::abs (ratio - r) > 1e-9 || r < 8) return false;
            if (std::abs (dsdRate / 2822400.0 - std::round (dsdRate / 2822400.0)) > 1e-9) return false;   // 44.1 kHz family only
            return (r & (r - 1)) == 0;                                                                    // a power of two
        }

        PcmToDsd (double pcmRate, double dsdRate)
        {
            if (! canConvert (pcmRate, dsdRate)) return;
            const int total = (int) std::lround (dsdRate / pcmRate);
            const int toDxd = std::max (1, (int) std::lround (352800.0 / pcmRate));        // 1 when the PCM is DXD already
            l1 = toDxd;
            l2 = total / toDxd;                                                              // 8, 16 or 32
            if (l1 > 1) stage1 = std::make_unique<Interpolator> (l1, 64, 9.0);
            stage2 = std::make_unique<Interpolator> (l2, 24, 7.0);
            delayBits = (int64_t) (stage1 ? stage1->delayInOutputSamples() : 0) * l2 + stage2->delayInOutputSamples();
            ok = (delayBits % 8) == 0;
        }

        bool isValid() const noexcept           { return ok; }
        int bitsPerPcmSample() const noexcept   { return l1 * l2; }
        const Modulator& modulator() const noexcept { return mod; }

        /** n PCM samples in; appends the DSD bytes that are ready (the stream starts once the filters' delay is through). */
        void push (const float* in, int n, std::vector<uint8_t>& out)
        {
            if (! ok || n <= 0) return;
            pcmIn += n;
            mid.resize ((size_t) n * (size_t) l1);
            if (stage1) stage1->process (in, n, mid.data());
            else std::copy (in, in + n, mid.begin());
            hi.resize (mid.size() * (size_t) l2);
            stage2->process (mid.data(), (int) mid.size(), hi.data());
            bytes.resize (hi.size() / 8);
            mod.process (hi.data(), (int) hi.size(), bytes.data());
            emit (bytes.data(), (int64_t) bytes.size(), out);
        }

        /** Pushes silence through the filters until every PCM sample has come out, and stops the
            stream at exactly (PCM samples) x (DSD rate / PCM rate) DSD samples. */
        void finish (std::vector<uint8_t>& out)
        {
            if (! ok) return;
            cap = pcmIn * (int64_t) (l1 * l2) / 8;
            const std::vector<float> zeros (256, 0.0f);
            while (bytesOut < cap) push (zeros.data(), (int) zeros.size(), out);
        }

    private:
        bool ok = false;
        int l1 = 1, l2 = 8;
        std::unique_ptr<Interpolator> stage1, stage2;
        Modulator mod;
        int64_t delayBits = 0, skipped = 0, bytesOut = 0, pcmIn = 0, cap = INT64_MAX;
        std::vector<float> mid, hi;
        std::vector<uint8_t> bytes;

        void emit (const uint8_t* b, int64_t n, std::vector<uint8_t>& out)
        {
            const int64_t skipBytes = delayBits / 8;
            int64_t from = 0;
            if (skipped < skipBytes) { from = std::min (n, skipBytes - skipped); skipped += from; }
            const int64_t take = std::min (n - from, cap - bytesOut);
            if (take > 0) { out.insert (out.end(), b + from, b + from + take); bytesOut += take; }
        }
    };

    //==============================================================================
    /** DSD over PCM (DoP 1.1): each 24-bit PCM word carries a marker byte (0x05 and 0xFA by turns,
        frame by frame) above 16 DSD bits, earliest first. DoP runs at 176.4 kHz for DSD64,
        352.8 kHz for DSD128 and 705.6 kHz for DSD256. Core Audio hands the words over as floats
        (word / 2^23), which holds 24 bits exactly, so the bits come back unchanged. */
    namespace dop
    {
        constexpr uint8_t markerA = 0x05, markerB = 0xFA;

        inline double carrierRate (int multiple) noexcept    { return 176400.0 * multiple; }

        /** The float Core Audio would deliver for a DoP word. */
        inline float encode (uint8_t marker, uint8_t first, uint8_t second) noexcept
        {
            int32_t w = (int32_t) (((uint32_t) marker << 16) | ((uint32_t) first << 8) | second);
            if (w & 0x800000) w -= 0x1000000;                     // two's complement, 24 bits
            return (float) w / 8388608.0f;
        }

        inline uint32_t wordOf (float x) noexcept
        {
            const auto w = (int32_t) std::lrint ((double) x * 8388608.0);
            return (uint32_t) w & 0xFFFFFFu;
        }

        /** One channel's decoder. A frame without a valid, alternating marker gives DSD silence
            (two 0x69 bytes) and is counted. */
        struct Decoder
        {
            uint8_t lastMarker = 0;
            int64_t frames = 0, badFrames = 0;

            void process (const float* in, int n, uint8_t* out) noexcept
            {
                for (int i = 0; i < n; ++i)
                {
                    const auto w = wordOf (in[i]);
                    const auto m = (uint8_t) (w >> 16);
                    const bool valid = (m == markerA || m == markerB) && m != lastMarker;
                    if (valid) { *out++ = (uint8_t) (w >> 8); *out++ = (uint8_t) w; }
                    else       { *out++ = silenceByte; *out++ = silenceByte; ++badFrames; }
                    lastMarker = valid ? m : (lastMarker == markerA ? markerB : markerA);
                    ++frames;
                }
            }

            /** True when the last frames held DoP (a converter sending DSD). */
            bool looksLikeDop() const noexcept      { return frames > 0 && badFrames * 100 < frames; }
        };
    }
}
