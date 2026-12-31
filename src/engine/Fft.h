#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_core/juce_core.h>
#endif
#include <complex>
#include <vector>

/*  The Fourier transform in 64-bit, for what measures (engine/Acoustics.h) and for the note editor, whose plug-in has no
    sound card in it. Real signals, any power of two. */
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
            // the turns of each step of the work, one after the other as they are used
            for (int len = 2; len <= m; len <<= 1)
                for (int j = 0; j < len / 2; ++j)
                {
                    const int t = j * (m / len);
                    steps.push_back (t <= m / 2 ? twiddle[(size_t) t] : -std::conj (twiddle[(size_t) (m - t)]));
                }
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
                const double er = 0.5 * (a.real() + b.real()), ei = 0.5 * (a.imag() + b.imag()), or_ = 0.5 * (a.imag() - b.imag()), oi = -0.5 * (a.real() - b.real());
                const double pr = post[(size_t) k].real(), pi_ = post[(size_t) k].imag();
                out[k] = cd (er + (pr * or_ - pi_ * oi), ei + (pr * oi + pi_ * or_));
            }
        }

        /** n/2 + 1 bins -> n real samples, scaled by 1/n (forward then inverse is the identity). */
        void inverse (const cd* in, double* out)
        {
            for (int k = 0; k < m; ++k)
            {
                const cd a = in[k], b = std::conj (in[m - k]);
                const double er = 0.5 * (a.real() + b.real()), ei = 0.5 * (a.imag() + b.imag()), dr = 0.5 * (a.real() - b.real()), di = 0.5 * (a.imag() - b.imag());
                const double pr = post[(size_t) k].real(), pi_ = -post[(size_t) k].imag();
                const double or_ = dr * pr - di * pi_, oi = dr * pi_ + di * pr;
                work[(size_t) rev[(size_t) k]] = cd (er - oi, ei + or_);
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
        std::vector<cd> twiddle, post, work, steps;
        std::vector<int> rev;

        /** In-place radix-2 on 'work' (already bit-reversed). */
        void transform (bool inverse)
        {
            auto* x = reinterpret_cast<double*> (work.data());               // (re, im, re, im ...)
            const double turn = inverse ? -1.0 : 1.0;
            const double* w = reinterpret_cast<const double*> (steps.data());
            for (int len = 2; len <= m; len <<= 1)
            {
                const int half = len / 2;
                for (int i = 0; i < m; i += len)
                {
                    double* a = x + 2 * i;
                    double* b = a + 2 * half;
                    for (int j = 0; j < half; ++j)
                    {
                        const double wr = w[2 * j], wi = turn * w[2 * j + 1], br = b[2 * j], bi = b[2 * j + 1], ar = a[2 * j], ai = a[2 * j + 1];
                        const double vr = br * wr - bi * wi, vi = br * wi + bi * wr;
                        a[2 * j] = ar + vr; a[2 * j + 1] = ai + vi;
                        b[2 * j] = ar - vr; b[2 * j + 1] = ai - vi;
                    }
                }
                w += 2 * half;
            }
        }
    };

    inline int nextPow2 (int x) { int p = 4; while (p < x) p <<= 1; return p; }
}
