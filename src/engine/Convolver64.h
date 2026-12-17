#pragma once

#include "Acoustics.h"
#include <memory>
#include <vector>

/*  A 64-bit FIR convolver that adds no latency (main line, 16 Dec: the 64-bit engine).

    JUCE's convolution engine runs only in 32-bit, so a filter run through it rounds every sample to 32-bit. This one
    keeps the whole path in 64-bit and, like JUCE's, adds no delay of its own: the filter's first `block` taps are
    convolved directly, sample by sample; the rest are split into partitions of `block` taps and run by uniformly
    partitioned overlap-save on the 64-bit real FFT (acoustics::Fft), one block ahead of when they are heard. Each
    partition starts at least `block` taps in, so its output is ready before the samples it lands on.

    prepare() allocates (off the audio thread); processSample() and process() never do. One channel per instance. */

namespace tonkori::acoustics
{
    class Convolver64
    {
    public:
        /** `ir`: the filter's taps. `blockSize`: a power of two, at least 4 (the direct part's length, the FFT's half). */
        void prepare (const std::vector<double>& ir, int blockSize = 64)
        {
            B = std::max (4, juce::nextPowerOfTwo (blockSize));
            const int n = (int) ir.size();
            head.assign (ir.begin(), ir.begin() + std::min (B, n));
            const int tailTaps = std::max (0, n - B);
            parts = (tailTaps + B - 1) / B;
            bins = B + 1;
            fft = std::make_unique<Fft> (2 * B);
            spectra.assign ((size_t) (parts * bins), cd());
            std::vector<double> t ((size_t) (2 * B), 0.0);
            for (int j = 0; j < parts; ++j)
            {
                std::fill (t.begin(), t.end(), 0.0);
                for (int k = 0; k < B; ++k)
                {
                    const int tap = (j + 1) * B + k;
                    if (tap < n) t[(size_t) k] = ir[(size_t) tap];
                }
                fft->forward (t.data(), spectra.data() + (size_t) (j * bins));
            }
            fdl.assign ((size_t) std::max (1, parts * bins), cd());
            acc.assign ((size_t) bins, cd());
            outTime.assign ((size_t) (2 * B), 0.0);
            input.assign ((size_t) (2 * B), 0.0);
            tail.assign ((size_t) B, 0.0);
            reset();
        }

        void reset()
        {
            std::fill (input.begin(), input.end(), 0.0);
            std::fill (tail.begin(), tail.end(), 0.0);
            std::fill (fdl.begin(), fdl.end(), cd());
            pos = 0;
            newest = 0;
        }

        bool prepared() const noexcept { return fft != nullptr; }

        inline double processSample (double x) noexcept
        {
            input[(size_t) (B + pos)] = x;
            double y = tail[(size_t) pos];
            const double* xp = input.data() + B + pos;     // x[n - k] is xp[-k]: the current block and the one before
            const double* h = head.data();
            const int hn = (int) head.size();
            for (int k = 0; k < hn; ++k) y += h[k] * xp[-k];
            if (++pos == B) { step(); pos = 0; }
            return y;
        }

        /** In place, on samples of either precision; the arithmetic is 64-bit either way. */
        template <typename SampleType>
        void process (SampleType* data, int numSamples) noexcept
        {
            for (int i = 0; i < numSamples; ++i) data[i] = (SampleType) processSample ((double) data[i]);
        }

    private:
        int B = 64, parts = 0, bins = 65, pos = 0, newest = 0;
        std::unique_ptr<Fft> fft;
        std::vector<double> head, input, tail, outTime;
        std::vector<cd> spectra, fdl, acc;

        /** A block is complete: its spectrum joins the delay line, and the tail partitions give the next block's share. */
        void step() noexcept
        {
            if (parts > 0)
            {
                newest = (newest + parts - 1) % parts;
                fft->forward (input.data(), fdl.data() + (size_t) (newest * bins));      // [previous block, this block]
                std::fill (acc.begin(), acc.end(), cd());
                for (int j = 0; j < parts; ++j)
                {
                    const cd* x = fdl.data() + (size_t) (((newest + j) % parts) * bins);   // the block j blocks back
                    const cd* h = spectra.data() + (size_t) (j * bins);                    // taps (j + 1) B to (j + 2) B
                    for (int b = 0; b < bins; ++b) acc[(size_t) b] += x[b] * h[b];
                }
                fft->inverse (acc.data(), outTime.data());
                std::copy (outTime.begin() + B, outTime.end(), tail.begin());          // overlap-save: the last B are valid
            }
            std::copy (input.begin() + B, input.end(), input.begin());                 // this block becomes the previous one
        }
    };
}
