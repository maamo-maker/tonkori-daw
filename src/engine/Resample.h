#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_audio_basics/juce_audio_basics.h>
 #include <juce_audio_formats/juce_audio_formats.h>
#endif
#include <numeric>

/*  Sample-rate conversion for exports (a 48 or 96 kHz session to a 44.1 kHz CD master, and so on).

    Rational polyphase filter: output sample n sits exactly at input position n * M / L (in / out
    reduced by their GCD), so there is no interpolation of the filter, no drift and no delay. The
    filter is a Kaiser-windowed sinc, flat to 0.4535 x the lower rate (20 kHz at 44.1 kHz) and down
    by the chosen stop-band attenuation (140 dB by default) at the lower rate's Nyquist frequency:
    nothing aliases. Each phase is normalised to unity gain at DC. Accumulation is in double. */

namespace tonkori::src
{
    class Resampler
    {
    public:
        /** Returns false for rates it can't do (non-positive, or a ratio needing over 16384 phases). */
        bool prepare (int inRate, int outRate, int numChannels, double stopbandDb = 140.0)
        {
            if (inRate <= 0 || outRate <= 0 || numChannels <= 0) return false;
            const int g = std::gcd (inRate, outRate);
            L = outRate / g;
            M = inRate / g;
            channels = numChannels;
            if (L > 16384) return false;

            const double base = juce::jmin (inRate, outRate);
            const double pass = 0.4535 * base, stop = 0.5 * base;
            const double cutoff = 0.5 * (pass + stop) / inRate;                 // cycles per input sample
            const double width = (stop - pass) / inRate;
            const double beta = stopbandDb > 50 ? 0.1102 * (stopbandDb - 8.7) : 0.5842 * std::pow (stopbandDb - 21, 0.4) + 0.07886 * (stopbandDb - 21);
            const int length = (int) std::ceil ((stopbandDb - 7.95) / (14.36 * width)) + 1;
            half = L == M ? 1 : juce::jmax (4, (length + 1) / 2);
            taps = 2 * half;

            coeffs.assign ((size_t) L * (size_t) taps, 0.0);
            if (L == M) coeffs[0] = 1.0;                     // a plain copy
            else
            {
                const double i0b = besselI0 (beta);
                for (int p = 0; p < L; ++p)
                {
                    const double frac = (double) p / L;
                    double sum = 0;
                    std::vector<double> h ((size_t) taps);
                    for (int k = 0; k < taps; ++k)
                    {
                        const double t = frac + half - 1 - k;                     // distance from the output position
                        const double r = t / half;
                        const double w = std::abs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / i0b;
                        const double x = 2.0 * cutoff * t;
                        const double s = std::abs (x) < 1e-12 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                        h[(size_t) k] = 2.0 * cutoff * s * w;
                        sum += h[(size_t) k];
                    }
                    for (int k = 0; k < taps; ++k) coeffs[(size_t) p * (size_t) taps + (size_t) k] = h[(size_t) k] / sum;
                }
            }
            reset();
            return true;
        }

        void reset()
        {
            history.assign ((size_t) channels, std::vector<float> ((size_t) half, 0.0f));
            base = -(juce::int64) history[0].size();      // input index of history[c][0]: zeros before the start
            nextOut = 0;
            received = 0;
        }

        /** Output samples for a given number of input samples (rounded up). */
        juce::int64 outputLength (juce::int64 inputLength) const { return (inputLength * L + M - 1) / M; }
        juce::int64 outputsSoFar() const { return nextOut; }
        /** An output sample is made of the input this many samples each way, no more. */
        int reach() const { return half; }

        /** Feeds input and appends whatever output is ready to `out` (one vector per channel). */
        void process (const float* const* in, int n, std::vector<std::vector<float>>& out)
        {
            for (int c = 0; c < channels; ++c) history[(size_t) c].insert (history[(size_t) c].end(), in[c], in[c] + n);
            received += n;
            produce (false, out);
        }

        /** Ends the input: produces the remaining output (outputLength (input) samples in all). */
        void finish (std::vector<std::vector<float>>& out)
        {
            for (auto& h : history) h.insert (h.end(), (size_t) (2 * half + 2), 0.0f);
            produce (true, out);
        }

    private:
        int L = 1, M = 1, half = 0, taps = 1, channels = 0;
        std::vector<double> coeffs;     // 64-bit coefficients (precision policy, group 128); the history holds the float input as is
        std::vector<std::vector<float>> history;
        juce::int64 base = 0, nextOut = 0, received = 0;

        static double besselI0 (double x)
        {
            double sum = 1, term = 1;
            for (int k = 1; k < 64; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
                if (term < sum * 1e-17) break;
            }
            return sum;
        }

        void produce (bool flushing, std::vector<std::vector<float>>& out)
        {
            if ((int) out.size() < channels) out.resize ((size_t) channels);
            const auto avail = (juce::int64) history[0].size();
            const auto total = outputLength (received);
            for (;;)
            {
                if (flushing && nextOut >= total) break;
                const juce::int64 num = nextOut * M;
                const juce::int64 i0 = num / L;
                const int phase = (int) (num % L);
                const juce::int64 first = i0 - half + 1 - base;     // index into history
                if (first + taps > avail) break;                    // needs input not yet here
                const double* cf = coeffs.data() + (size_t) phase * (size_t) taps;
                for (int c = 0; c < channels; ++c)
                {
                    const float* x = history[(size_t) c].data() + first;
                    double a0 = 0, a1 = 0, a2 = 0, a3 = 0;
                    int k = 0;
                    for (; k + 3 < taps; k += 4)
                    {
                        a0 += (double) cf[k] * x[k];
                        a1 += (double) cf[k + 1] * x[k + 1];
                        a2 += (double) cf[k + 2] * x[k + 2];
                        a3 += (double) cf[k + 3] * x[k + 3];
                    }
                    for (; k < taps; ++k) a0 += (double) cf[k] * x[k];
                    out[(size_t) c].push_back ((float) ((a0 + a1) + (a2 + a3)));
                }
                ++nextOut;
            }
            // drop input no later output will need
            const juce::int64 keepFrom = (nextOut * M) / L - half + 1;
            const auto drop = juce::jlimit ((juce::int64) 0, avail, keepFrom - base);
            if (drop > 0)
            {
                for (auto& h : history) h.erase (h.begin(), h.begin() + (std::ptrdiff_t) drop);
                base += drop;
            }
        }
    };

    /** Resamples a whole file (any format JUCE reads) into a 32-bit float WAV. */
    inline bool resampleFile (const juce::File& in, const juce::File& out, int outRate, juce::AudioFormatManager& fm,
                              std::function<bool (double)> progress = {})
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (in));
        if (r == nullptr) return false;
        Resampler rs;
        const int ch = (int) r->numChannels;
        if (! rs.prepare ((int) std::lround (r->sampleRate), outRate, ch)) return false;
        out.deleteFile();
        auto os = out.createOutputStream();
        if (os == nullptr) return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), outRate, (unsigned int) ch, 32, {}, 0));
        if (w == nullptr) return false;
        os.release();

        const int block = 32768;
        juce::AudioBuffer<float> buf (ch, block);
        std::vector<std::vector<float>> o ((size_t) ch);
        auto flush = [&]
        {
            const int n = (int) o[0].size();
            if (n == 0) return true;
            std::vector<const float*> ptrs;
            for (auto& v : o) ptrs.push_back (v.data());
            const bool ok = w->writeFromFloatArrays (ptrs.data(), ch, n);
            for (auto& v : o) v.clear();
            return ok;
        };
        for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block)
        {
            const int n = (int) juce::jmin ((juce::int64) block, r->lengthInSamples - pos);
            r->read (&buf, 0, n, pos, true, true);
            rs.process (buf.getArrayOfReadPointers(), n, o);
            if (! flush()) return false;
            if (progress && ! progress ((double) (pos + n) / (double) juce::jmax ((juce::int64) 1, r->lengthInSamples))) return false;
        }
        rs.finish (o);
        return flush();
    }
}
