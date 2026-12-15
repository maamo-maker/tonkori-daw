#pragma once

#include "Ambisonics.h"
#include <complex>

/*  Tonkori Immersive, phase 9 extras (after Build 55): near-field compensation (NFC) for higher-order ambisonics.

    A source encoded at a reference distance r1 (an ADM HOA pack's nfcRefDist) and played on speakers at distance r2 is
    filtered per order n by H_n = F_n (k r1) / F_n (k r2), F_n (kr) = i^-n h_n (kr) / h_0 (kr) (h_n the spherical Hankel
    function j_n - i y_n, k the wavenumber at 340 m/s). As EAR does, the filter is phase only (H / |H|) and made as a
    1024-tap impulse response: the response sampled at 16385 frequencies (1 Hz, then 1 Hz to half the rate), an inverse
    real FFT of 32768 points, centred, and its middle 1024 taps kept. So the filter is centred on tap 512: 512 samples of
    latency, reported to the engine's delay compensation.

    Ported from EAR's ear/core/hoa.py (HankSph, F, H, FreqRespH, WindowMethod, MultipleImpResp; BSD-3-Clause-Clear,
    Copyright (c) 2018 British Broadcasting Corporation and EBU). EAR has the filters and does not apply them; Tonkori
    applies them when the decoder is asked to (off by default), every component of order n through order n's filter.

    The filter is designed off the audio thread (it allocates); NearField::process never allocates. */

namespace tonkori::immersive::ambi::nfc
{
    constexpr int taps = 1024;
    constexpr int fftSize = 1 << 15;
    constexpr double speedOfSound = 340.0;          // EAR's

    namespace detail
    {
        /** Spherical Bessel functions j_n and y_n, n = 0 to 3, for x > 0 (closed forms; y by upward recurrence). */
        inline void bessel (int n, double x, double& j, double& y)
        {
            const double s = std::sin (x), c = std::cos (x);
            const double j0 = s / x, y0 = -c / x;
            const double j1 = s / (x * x) - c / x, y1 = -c / (x * x) - s / x;
            if (n == 0) { j = j0; y = y0; return; }
            if (n == 1) { j = j1; y = y1; return; }
            double ja = j0, jb = j1, ya = y0, yb = y1;
            for (int k = 1; k < n; ++k)
            {
                const double jc = (2.0 * k + 1.0) / x * jb - ja, yc = (2.0 * k + 1.0) / x * yb - ya;
                ja = jb; jb = jc; ya = yb; yb = yc;
            }
            j = jb; y = yb;
        }

        inline std::complex<double> hankel (int n, double x)
        {
            double j, y;
            bessel (n, x, j, y);
            return { j, -y };
        }

        /** In-place radix-2 complex FFT; `inverse` without the 1/N. */
        inline void fft (std::vector<std::complex<double>>& a, bool inverse)
        {
            const size_t n = a.size();
            for (size_t i = 1, j = 0; i < n; ++i)
            {
                size_t bit = n >> 1;
                for (; (j & bit) != 0; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (a[i], a[j]);
            }
            for (size_t len = 2; len <= n; len <<= 1)
            {
                const double ang = 2.0 * juce::MathConstants<double>::pi / (double) len * (inverse ? 1.0 : -1.0);
                const std::complex<double> wl (std::cos (ang), std::sin (ang));
                for (size_t i = 0; i < n; i += len)
                {
                    std::complex<double> w (1.0, 0.0);
                    for (size_t k = 0; k < len / 2; ++k)
                    {
                        const auto u = a[i + k], v = a[i + k + len / 2] * w;
                        a[i + k] = u + v;
                        a[i + k + len / 2] = u - v;
                        w *= wl;
                    }
                }
            }
        }
    }

    /** EAR's MultipleImpResp for orders 0 to maxOrder: one 1024-tap filter per order (double precision). */
    inline std::vector<std::vector<double>> filters (int maxOrder, double r1, double r2, double rate)
    {
        const int half = fftSize / 2;
        std::vector<std::vector<double>> out ((size_t) maxOrder + 1, std::vector<double> ((size_t) taps, 0.0));
        std::vector<std::complex<double>> spectrum ((size_t) fftSize);
        for (int order = 0; order <= maxOrder; ++order)
        {
            // EAR's frequencies: 1 Hz, then 16384 points from 1 Hz to half the rate
            for (int b = 0; b <= half; ++b)
            {
                const double f = b == 0 ? 1.0 : 1.0 + (rate / 2.0 - 1.0) * (double) (b - 1) / (double) (half - 1);
                const double k = 2.0 * juce::MathConstants<double>::pi * f / speedOfSound;
                const auto h = (detail::hankel (order, k * r1) / detail::hankel (0, k * r1)) / (detail::hankel (order, k * r2) / detail::hankel (0, k * r2));
                const double mag = std::abs (h);
                spectrum[(size_t) b] = mag > 0 ? h / mag : std::complex<double> (1.0, 0.0);
            }
            // numpy's irfft: the DC and Nyquist bins' imaginary parts are discarded, the rest mirrored (Hermitian)
            spectrum[0] = { spectrum[0].real(), 0.0 };
            spectrum[(size_t) half] = { spectrum[(size_t) half].real(), 0.0 };
            for (int b = 1; b < half; ++b) spectrum[(size_t) (fftSize - b)] = std::conj (spectrum[(size_t) b]);
            auto time = spectrum;
            detail::fft (time, true);
            // fftshift, then the middle 1024: tap t is the impulse response at (t - 512) modulo the FFT size
            for (int t = 0; t < taps; ++t)
            {
                const int i = (t - taps / 2 + fftSize) % fftSize;
                out[(size_t) order][(size_t) t] = time[(size_t) i].real() / fftSize;
            }
        }
        return out;
    }

    //==============================================================================
    /** The filters in real time on a set of components (each through its order's filter), in place. Zero-latency
        convolution (JUCE's), so the latency is the filter's own centre: 512 samples. */
    class NearField
    {
    public:
        int latency() const { return taps / 2; }
        bool active() const { return ! engines.empty(); }

        /** Off the audio thread. Returns when every filter is in place (JUCE loads them on a thread of its own). */
        void prepare (const std::vector<int>& acn, double r1, double r2, double rate, int maxBlock)
        {
            engines.clear();
            int top = 0;
            for (int a : acn) { int n, m; acnToDegree (a, n, m); top = std::max (top, n); }
            const auto f = filters (top, r1, r2, rate);
            const juce::dsp::ProcessSpec spec { rate, (juce::uint32) std::max (1, maxBlock), 1 };
            for (int a : acn)
            {
                int n, m;
                acnToDegree (a, n, m);
                auto e = std::make_unique<juce::dsp::Convolution>();
                e->prepare (spec);
                juce::AudioBuffer<float> ir (1, taps);
                for (int t = 0; t < taps; ++t) ir.setSample (0, t, (float) f[(size_t) n][(size_t) t]);
                e->loadImpulseResponse (std::move (ir), rate, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
                engines.push_back (std::move (e));
            }
            // let every engine take its filter in (it does so in process), then start from silence
            juce::AudioBuffer<float> scratch (1, std::max (1, maxBlock));
            const auto until = juce::Time::getMillisecondCounterHiRes() + 10000.0;
            auto loaded = [this] { for (auto& e : engines) if (e->getCurrentIRSize() != taps) return false; return true; };
            while (! loaded() && juce::Time::getMillisecondCounterHiRes() < until)
            {
                for (auto& e : engines)
                {
                    scratch.clear();
                    juce::dsp::AudioBlock<float> block (scratch);
                    e->process (juce::dsp::ProcessContextReplacing<float> (block));
                }
                juce::Thread::sleep (1);
            }
            // past any crossfade from the empty filter, then cleared
            for (int i = 0; i < 64; ++i)
                for (auto& e : engines)
                {
                    scratch.clear();
                    juce::dsp::AudioBlock<float> block (scratch);
                    e->process (juce::dsp::ProcessContextReplacing<float> (block));
                }
            for (auto& e : engines) e->reset();
        }

        /** `channels[i]` is the i-th component given to prepare. No allocation. */
        void process (float* const* channels, int numChannels, int numSamples)
        {
            const int n = std::min (numChannels, (int) engines.size());
            for (int c = 0; c < n; ++c)
            {
                juce::dsp::AudioBlock<float> block (channels + c, 1, (size_t) numSamples);
                engines[(size_t) c]->process (juce::dsp::ProcessContextReplacing<float> (block));
            }
        }

        void reset() { for (auto& e : engines) e->reset(); }

    private:
        std::vector<std::unique_ptr<juce::dsp::Convolution>> engines;
    };
}
