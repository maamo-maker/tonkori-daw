#pragma once
// A stroke that finds its tone: painted roughly along a sound, it takes the line of the partial that runs beneath it, where one stands out.
#include "SpectralEdit.h"
#include "../notes/NotesCore.h"

namespace tonkori::spectral
{
    /** Power of each bin of a frame and the frequency that is really in it (in bins): its phase says how far beside the bin's middle it lies.
        `win` and `slope`: a Hann window and its slope. */
    struct SharpFrame
    {
        explicit SharpFrame (int size) : N (size), fft (size), win ((size_t) size), slope ((size_t) size), x ((size_t) size), a ((size_t) size / 2 + 1), b ((size_t) size / 2 + 1), power ((size_t) size / 2 + 1), at ((size_t) size / 2 + 1)
        {
            for (int i = 0; i < N; ++i)
            {
                const double p = 2.0 * acoustics::pi * i / N;
                sum += win[(size_t) i] = 0.5 - 0.5 * std::cos (p);
                slope[(size_t) i] = acoustics::pi / N * std::sin (p);
            }
        }
        void take (const float* s)
        {
            for (int i = 0; i < N; ++i) x[(size_t) i] = win[(size_t) i] * (double) s[i];
            fft.forward (x.data(), a.data());
            for (int i = 0; i < N; ++i) x[(size_t) i] = slope[(size_t) i] * (double) s[i];
            fft.forward (x.data(), b.data());
            const double k = N / (2.0 * acoustics::pi);
            for (size_t i = 0; i < power.size(); ++i)
            {
                power[i] = std::norm (a[i]);
                const double off = power[i] > 1.0e-20 ? -(b[i] * std::conj (a[i])).imag() / power[i] * k : 0.0;
                at[i] = std::abs (off) < 2.0 ? (double) i + off : -1.0;                      // (further away than that it is the foot of another tone, no tone itself)
            }
        }
        /** Of a full-scale tone 0 dB. */
        double level (size_t bin) const { return 10.0 * std::log10 (4.0 * power[bin] / (sum * sum) + 1.0e-14); }

        int N;
        acoustics::Fft fft;
        std::vector<double> win, slope, x;
        std::vector<acoustics::cd> a, b;
        std::vector<double> power, at;
        double sum = 0;
    };

    /** A region along a note's line (time and Hz), a semitone each way, with its harmonics: the note taken hold of by its sound. */
    inline Region alongNote (const std::vector<std::pair<double, double>>& line)
    {
        Region r;
        r.stroke = line; r.width = 0.02; r.octaves = 1.0 / 12.0; r.harmonics = 24; r.gainDb = 0.0;
        r.measure();
        return r;
    }

    /** The drawn line moved onto the partial it was drawn along, up to `reach` octaves away from it: the way through the tones near it that is
        loud and does not jump. As it was drawn when nothing there stands out, when it goes back in time, or crosses the pitches rather than
        following one. */
    inline std::vector<std::pair<double, double>> attract (const std::vector<std::pair<double, double>>& drawn, double reach, juce::AudioFormatReader& in, int window)
    {
        if (drawn.size() < 2 || in.sampleRate <= 0) return drawn;
        auto line = drawn;
        if (line.front().first > line.back().first) std::reverse (line.begin(), line.end());
        double most = line.front().first, steep = 0;
        for (size_t i = 1; i < line.size(); ++i)
        {
            if (line[i].first < most - 0.02) return drawn;
            line[i].first = most = juce::jmax (most, line[i].first);
            steep += std::abs (std::log2 (line[i].second / line[i - 1].second));
        }
        const double from = line.front().first, long_ = line.back().first - from;
        if (long_ < 0.03 || steep > 12.0 * long_ + 0.5) return drawn;

        const int columns = juce::jlimit (4, 1500, (int) std::ceil (long_ / 0.01) + 1), N = windowFor (in.sampleRate, window), half = juce::jlimit (4, 60, (int) std::ceil (reach * 60.0)), rows = 2 * half + 1;
        SharpFrame frame (N);
        const int channels = (int) in.numChannels;
        juce::AudioBuffer<float> b (juce::jmax (1, channels), N);
        std::vector<std::vector<float>> level ((size_t) columns, std::vector<float> ((size_t) rows, -140.0f)), exact ((size_t) columns, std::vector<float> ((size_t) rows, 0.0f));
        std::vector<double> times ((size_t) columns), middle ((size_t) columns), clear;
        size_t j = 0;
        for (int c = 0; c < columns; ++c)
        {
            const double t = from + long_ * c / (columns - 1);
            while (j + 2 < line.size() && line[j + 1].first < t) ++j;
            const auto [ta, fa] = line[j]; const auto [tb, fb] = line[j + 1];
            const double w = tb > ta ? juce::jlimit (0.0, 1.0, (t - ta) / (tb - ta)) : 1.0;
            times[(size_t) c] = t; middle[(size_t) c] = std::log2 (fa) + w * (std::log2 (fb) - std::log2 (fa));
            b.clear();
            in.read (&b, 0, N, (juce::int64) std::llround (t * in.sampleRate) - N / 2, true, true);
            for (int ch = 0; ch < channels; ++ch)
            {
                if (b.getMagnitude (ch, 0, N) <= 0.0f) continue;
                frame.take (b.getReadPointer (ch));
                const auto bin = [&] (double octave) { return std::exp2 (octave) * N / in.sampleRate; };
                const int lo = juce::jmax (1, (int) std::floor (bin (middle[(size_t) c] - reach)) - 1), hi = juce::jmin (N / 2 - 1, (int) std::ceil (bin (middle[(size_t) c] + reach)) + 1);
                for (int k = lo; k <= hi; ++k)
                {
                    if (frame.at[(size_t) k] < 0.5) continue;
                    const double at = std::log2 (frame.at[(size_t) k] * in.sampleRate / N) - middle[(size_t) c];
                    const int row = (int) std::lround (at * 60.0) + half;
                    if (row < 0 || row >= rows) continue;
                    if (const float dB = (float) frame.level ((size_t) k); dB > level[(size_t) c][(size_t) row]) { level[(size_t) c][(size_t) row] = dB; exact[(size_t) c][(size_t) row] = (float) at; }
                }
            }
        }
        // the best way through: loud, near where it was drawn, a step of a row costs a little and a jump much
        std::vector<std::vector<float>> best = level;
        std::vector<std::vector<int>> came ((size_t) columns, std::vector<int> ((size_t) rows, 0));
        const auto own = [&] (int c, int r) { return juce::jmax (-110.0f, level[(size_t) c][(size_t) r]) - 6.0f * (float) std::abs (r - half) / (float) half; };
        for (int r = 0; r < rows; ++r) best[0][(size_t) r] = own (0, r);
        for (int c = 1; c < columns; ++c)
            for (int r = 0; r < rows; ++r)
            {
                float top = -1.0e30f;
                for (int q = juce::jmax (0, r - 8); q <= juce::jmin (rows - 1, r + 8); ++q)
                    if (const float v = best[(size_t) c - 1][(size_t) q] - 0.6f * (float) std::abs (q - r) - 0.12f * (float) ((q - r) * (q - r)); v > top) { top = v; came[(size_t) c][(size_t) r] = q; }
                best[(size_t) c][(size_t) r] = top + own (c, r);
            }
        std::vector<int> way ((size_t) columns);
        way.back() = (int) (std::max_element (best.back().begin(), best.back().end()) - best.back().begin());
        for (int c = columns; --c > 0;) way[(size_t) c - 1] = came[(size_t) c][(size_t) way[(size_t) c]];
        // does it stand out? against what else is within reach: of a tone most of the rows hold nothing, or its foot
        std::vector<std::pair<double, double>> found;
        int stands = 0;
        for (int c = 0; c < columns; ++c)
        {
            const float mine = level[(size_t) c][(size_t) way[(size_t) c]];
            double power = 0, near_ = 0;
            for (int r = 0; r < rows; ++r) { const double p = std::pow (10.0, 0.1 * level[(size_t) c][(size_t) r]); power += p; if (std::abs (r - way[(size_t) c]) <= 3) near_ += p; }
            const bool is = mine > -95.0f && near_ > 0.6 * power;
            stands += is;
            if (is) found.push_back ({ times[(size_t) c], 12.0 * (middle[(size_t) c] + exact[(size_t) c][(size_t) way[(size_t) c]]) });
        }
        if (stands < 0.6 * columns || found.size() < 2) return drawn;
        found.front().first = from; found.back().first = from + long_;
        std::vector<std::pair<double, double>> out;
        for (auto& [t, s] : notes::simplified (found, 0.06)) out.push_back ({ t, std::exp2 (s / 12.0) });
        return out;
    }
}
