#pragma once

#include "PreampModels.h"
#include <functional>
#include <string>

/*  Measurements of a preamp Channel against its figures: the same code for the engine self-test (group 194) and the
    bench (tools/preamps/bench.cpp). Standard C++ only. Levels: dBu at the unit's output; "Recorded at" set equal to the
    gain, so the input's full scale and the output's are the same calibration (cal dBu = a 0 dBFS sine). */

namespace tonkori::fx::preamps::checks
{
    struct Rig
    {
        double rate = 48000.0;
        Phase phase = Phase::linear;
        bool offline = false;
        double cal = 24.0;
        int model = 0;
        Controls c;

        std::unique_ptr<Channel> make (int maxBlock = 512, uint64_t seed = 1) const
        {
            auto ch = std::make_unique<Channel>();
            Channel::Setup s; s.rate = rate; s.maxBlock = maxBlock; s.phase = phase; s.offline = offline; s.seed = seed;
            ch->prepare (s, model);
            ch->configure (c, cal, c.gainDb);
            ch->configure (c, cal, ch->model().gainNow());     // recorded at the unit's own stepped gain
            return ch;
        }
    };

    inline void run (Channel& ch, std::vector<double>& x, int block = 512)
    {
        for (size_t i = 0; i < x.size(); i += (size_t) block)
            ch.process (x.data() + i, (int) std::min<size_t> ((size_t) block, x.size() - i));
    }

    /** A sine through the rig; returns the settled output, n samples (a whole number of cycles). */
    inline std::vector<double> sine (const Rig& r, double hz, double peak, int n, double& fr, uint64_t seed = 1)
    {
        auto ch = r.make (512, seed);
        fr = std::round (hz * n / r.rate) * r.rate / n;
        const int settle = std::max (n, (int) (r.rate * 0.5));
        std::vector<double> x ((size_t) (settle + n));
        for (size_t i = 0; i < x.size(); ++i) x[i] = peak * std::sin (2.0 * pi * fr * (double) i / r.rate);
        run (*ch, x);
        return std::vector<double> (x.end() - n, x.end());
    }

    inline std::vector<double> blackmanHarris (int n)
    {
        std::vector<double> w ((size_t) n);
        for (int i = 0; i < n; ++i)
            w[(size_t) i] = 0.35875 - 0.48829 * std::cos (2 * pi * i / n) + 0.14128 * std::cos (4 * pi * i / n) - 0.01168 * std::cos (6 * pi * i / n);
        return w;
    }

    struct Spectrum
    {
        std::vector<std::complex<double>> c;
        double rate = 48000;
        int n = 0;
        double power (double hz, int halfWidth = 6) const
        {
            const int k = (int) std::round (hz * n / rate);
            double s = 0;
            for (int j = std::max (1, k - halfWidth); j <= std::min (n / 2 - 1, k + halfWidth); ++j) s += std::norm (c[(size_t) j]);
            return s;
        }
        double band (double lo, double hi) const
        {
            double s = 0;
            for (int k = (int) std::ceil (lo * n / rate); k <= (int) std::floor (hi * n / rate) && k < n / 2; ++k) s += std::norm (c[(size_t) k]);
            return s;
        }
    };

    inline Spectrum spectrum (const std::vector<double>& y, double rate)
    {
        Spectrum s; s.n = (int) y.size(); s.rate = rate; s.c.resize (y.size());
        const auto w = blackmanHarris (s.n);
        for (int i = 0; i < s.n; ++i) s.c[(size_t) i] = y[(size_t) i] * w[(size_t) i];
        fft (s.c, false);
        return s;
    }

    /** Gain (dB) at hz for a small signal, input terminals to output, with the rig's source. */
    inline double gainAt (const Rig& r, double hz, double peak = 0.01)
    {
        double fr = 0;
        const int n = hz < 200.0 ? 262144 : 16384;                    // fine bins at low frequencies
        auto y = sine (r, hz, peak, n, fr);
        const auto s = spectrum (y, r.rate);
        // the window's power gain for a bin-centred sine: sum w^2 / 2 ... use the ratio against an ideal sine instead
        std::vector<double> ref ((size_t) n);
        for (int i = 0; i < n; ++i) ref[(size_t) i] = peak * std::sin (2.0 * pi * fr * i / r.rate);
        const auto sr = spectrum (ref, r.rate);
        return 10.0 * std::log10 (s.power (fr) / sr.power (fr));
    }

    struct Thd { double thd = 0, h2 = 0, h3 = 0, thdN = 0, alias = -400; };

    /** Distortion of a sine at hz whose output is outDbu (set from a first, quiet pass). With noise on, thdN covers
        22 Hz to 22 kHz (the published measurements' band). */
    inline Thd distortion (Rig r, double hz, double outDbu, uint64_t seed = 1)
    {
        const bool noise = r.c.noise;
        r.c.noise = false;
        const double g = gainAt (r, hz);                               // the rig's gain at hz, dB
        r.c.noise = noise;
        auto ch = r.make();
        const double peakIn = dBuPeak (outDbu) / ch->fullScaleVolts() / dbToGain (g);
        double fr = 0;
        const int n = 65536;
        auto y = sine (r, hz, peakIn, n, fr, seed);
        const auto s = spectrum (y, r.rate);
        Thd t;
        const double f1 = s.power (fr);
        double h = 0;
        for (int m = 2; m <= 9; ++m) if (fr * m < r.rate * 0.5) h += s.power (fr * m);
        t.thd = std::sqrt (h / f1) * 100.0;
        t.h2 = std::sqrt (s.power (fr * 2) / f1) * 100.0;
        t.h3 = fr * 3 < r.rate * 0.5 ? std::sqrt (s.power (fr * 3) / f1) * 100.0 : 0.0;
        const double total = s.band (22.0, std::min (22000.0, r.rate * 0.5 - 1));
        t.thdN = std::sqrt (std::max (0.0, total - f1) / f1) * 100.0;
        double worst = 0;
        for (int k = (int) (100.0 * n / r.rate); k < (int) (std::min (20000.0, r.rate * 0.45) * n / r.rate); ++k)
        {
            const double f = k * r.rate / n;
            const double ratio = f / fr;
            if (std::abs (ratio - std::round (ratio)) * fr < 40.0) continue;
            worst = std::max (worst, std::norm (s.c[(size_t) k]));
        }
        t.alias = 10.0 * std::log10 (worst / std::norm (s.c[(size_t) std::lround (fr * n / r.rate)]) + 1.0e-40);
        return t;
    }

    /** The output level (dBu) where hz reaches 1 % THD, by bisection between lo and hi. */
    inline double clipPoint (const Rig& r, double hz = 1000.0, double lo = 10.0, double hi = 40.0)
    {
        for (int it = 0; it < 14; ++it)
        {
            const double mid = 0.5 * (lo + hi);
            if (distortion (r, hz, mid).thd < 1.0) lo = mid; else hi = mid;
        }
        return 0.5 * (lo + hi);
    }

    /** Equivalent input noise (dBu, over the model's published band): the unit's own noise with the input silent,
        referred to the input by the gain measured with the same source, plus the source's thermal noise. */
    inline double ein (Rig r, double sourceOhms)
    {
        r.c.noise = false;
        r.c.source = sourceOhms == 50.0 ? (int) Source::none : (int) Source::flat150;
        // a 50 ohm source: the unit sees it as a resistance in series; modelled as 'none' plus the published figure
        const double g = gainAt (r, 1000.0);
        r.c.noise = true;
        auto ch = r.make (512, 99);
        const int n = 1 << 17;
        std::vector<double> x ((size_t) n * 2, 0.0);
        run (*ch, x);
        std::vector<double> y (x.end() - n, x.end());
        const auto s = spectrum (y, r.rate);
        const auto& pub = models()[(size_t) r.model].pub;
        const double lo = pub.einBandwidth > 20000.0 ? 22.0 : 20.0, hi = std::min (pub.einBandwidth > 20000.0 ? 22000.0 : 20000.0, r.rate * 0.5 - 1);
        // the window's noise power gain: sum w^2
        const auto w = blackmanHarris (n);
        double w2 = 0; for (double v : w) w2 += v * v;
        const double rmsOut = std::sqrt (2.0 * s.band (lo, hi) / ((double) n * w2)) * ch->fullScaleVolts();
        const double rmsIn = rmsOut / dbToGain (g + ch->model().gainNow());
        const double thermal = std::pow (dBuVolts * dbToGain (thermalDbu (sourceOhms, hi - lo)), 2.0);
        return gainToDb (std::sqrt (rmsIn * rmsIn + thermal) / dBuVolts);
    }

    /** The small-signal response (dB) at each frequency, from an impulse of n samples by a direct transform at exactly
        those frequencies (for corners far below a bin of any practical FFT). */
    inline std::vector<double> responseDb (const Rig& r, const std::vector<double>& hz, int n);

    /** Impulse through the rig: returns the response (n samples), for latency and the linear response. */
    inline std::vector<double> impulse (const Rig& r, int n, double amp = 1.0e-3)
    {
        auto ch = r.make();
        std::vector<double> x ((size_t) n, 0.0);
        x[0] = amp;
        run (*ch, x);
        for (auto& v : x) v /= amp;
        return x;
    }

    inline std::vector<double> responseDb (const Rig& r, const std::vector<double>& hz, int n)
    {
        const auto h = impulse (r, n);
        std::vector<double> out;
        for (double f : hz)
        {
            std::complex<double> acc = 0.0, w = 1.0;
            const auto step = std::polar (1.0, -2.0 * pi * f / r.rate);
            for (int i = 0; i < n; ++i)
            {
                acc += h[(size_t) i] * w;
                w *= step;
                if ((i & 1023) == 0) w /= std::abs (w);
            }
            out.push_back (gainToDb (std::abs (acc)));
        }
        return out;
    }
}
