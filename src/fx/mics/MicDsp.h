#pragma once

#include "MicData.h"
#include <atomic>
#include <complex>
#include <memory>
#include <random>

/*  Lapidary's DSP, 64-bit throughout (filter design, filter state, the electronics, the counters).

    The path for each channel:
      1. The response filter: one minimum-phase FIR made from the model's published on-axis curve, the off-axis
         colour at the angle (calculated where no polar response is published), and the inverse of the microphone
         the track was recorded with ("Recorded with"), its boost limited to +12 dB. Minimum phase: no latency, the
         energy at the start. Run by zero-latency partitioned convolution; a change of model, pattern, angle or
         "Recorded with" designs a new filter and crossfades to it over 1,024 samples.
      2. The first-order acoustics, exact and smooth under automation: a pressure-gradient capsule's angle and
         proximity effect for a point source at a distance, relative to the far field where curves are measured
         (1 m). For p(theta) = a + (1 - a) cos theta the response relative to on-axis at 1 m is
             H(s) = (A s + B) / (s + C),  A = a + (1 - a) cos theta,  B = (1 - a) c cos theta / d,  C = (1 - a) c / d0,
         one first-order section (bilinear transform), coefficients in double, the angle and distance smoothed.
         An omni has no gradient part: H = 1.
      3. Self-noise, when asked for: white noise at the published A-weighted level, set against the level at the
         capsule.
      4. The electronics: tube, FET and transformer, at four times the sample rate (linear-phase polyphase FIR,
         stopband 120 dB, flat to 19.3 kHz at 44.1 kHz; the whole path delays by exactly 96 samples, reported as
         latency), set by
         the published maximum SPL: at that level a 1 kHz tone has 0.5 % THD. With the electronics off, or a model
         without them, the same delay and nothing else.

    At the Reference model, 0 degrees, the measured distance and the electronics off, the output is the input,
    bit for bit, the reported latency later. */

namespace tonkori::fx::mics
{
    constexpr double speedOfSound = 343.0;           // m/s at 20 degrees C
    constexpr double measuredAt = 1.0;               // m: where the published curves are taken (far field)
    constexpr double pi = 3.14159265358979323846;
    constexpr int oversample = 4;
    constexpr int osTaps = 4 * 96 + 1;               // 385 taps at 4x: up and down delay exactly 96 samples at the base rate
    constexpr int latency = (osTaps - 1) / oversample;
    constexpr double maxInverseBoostDb = 12.0;
    constexpr int crossfadeLength = 1024;

    //==============================================================================
    /** A radix-2 complex FFT in double (design time only). */
    inline void fft (std::vector<std::complex<double>>& a, bool inverse)
    {
        const int n = (int) a.size();
        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[(size_t) i], a[(size_t) j]);
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const double ang = 2.0 * pi / len * (inverse ? 1.0 : -1.0);
            const std::complex<double> w (std::cos (ang), std::sin (ang));
            for (int i = 0; i < n; i += len)
            {
                std::complex<double> wk (1.0, 0.0);
                for (int k = 0; k < len / 2; ++k)
                {
                    const auto u = a[(size_t) (i + k)], v = a[(size_t) (i + k + len / 2)] * wk;
                    a[(size_t) (i + k)] = u + v;
                    a[(size_t) (i + k + len / 2)] = u - v;
                    wk *= w;
                }
            }
        }
        if (inverse) for (auto& x : a) x /= (double) n;
    }

    /** The FFT size for a rate: bins no wider than 3 Hz. */
    inline int designSize (double rate)
    {
        int n = 1024;
        while (rate / n > 3.0) n <<= 1;
        return n;
    }

    /** The minimum-phase impulse response with the given magnitude (n / 2 + 1 bins, linear), by the real cepstrum.
        Truncated to taps, the last quarter faded with a half Hann window. */
    inline std::vector<double> minimumPhase (const std::vector<double>& magnitude, int taps)
    {
        const int n = (int) (magnitude.size() - 1) * 2;
        std::vector<std::complex<double>> c ((size_t) n);
        for (int k = 0; k <= n / 2; ++k) c[(size_t) k] = std::log (std::max (magnitude[(size_t) k], 1.0e-9));
        for (int k = n / 2 + 1; k < n; ++k) c[(size_t) k] = c[(size_t) (n - k)];
        fft (c, true);                                                   // the real cepstrum
        for (int i = 1; i < n / 2; ++i) c[(size_t) i] *= 2.0;            // fold onto the causal half
        for (int i = n / 2 + 1; i < n; ++i) c[(size_t) i] = 0.0;
        fft (c, false);
        for (auto& x : c) x = std::exp (x);
        fft (c, true);
        taps = std::min (taps, n);
        std::vector<double> h ((size_t) taps);
        const int fadeFrom = taps - taps / 4;
        for (int i = 0; i < taps; ++i)
        {
            double w = 1.0;
            if (i >= fadeFrom) w = 0.5 + 0.5 * std::cos (pi * (i - fadeFrom) / (double) (taps - fadeFrom));
            h[(size_t) i] = c[(size_t) i].real() * w;
        }
        return h;
    }

    //==============================================================================
    /** The off-axis colour beyond the first-order pattern, at frequency f and angle theta (radians), as a linear
        gain (at most 1). Calculated: the capsule narrows once its wavelength nears the diaphragm (the envelope of a
        piston's directivity, 2 J1(x) / x, without its nulls, for x = k a sin theta), and a side-address body shades
        the rear above about 2 kHz (the same envelope, from the body's radius, growing toward the back). */
    inline double pistonEnvelope (double x)
    {
        return std::pow (1.0 + 0.225 * x * x, -0.75);                  // -3 dB at x = 1.616, as the piston; falls as x^-1.5
    }

    inline double offAxisColour (const Model& m, double f, double theta)
    {
        if (m.diaphragmMm <= 0.0 || theta == 0.0) return 1.0;
        const double k = 2.0 * pi * f / speedOfSound;
        const double a = m.diaphragmMm * 0.0005;                         // radius, m
        double g = pistonEnvelope (k * a * std::abs (std::sin (theta)));
        if (m.sideAddress && m.bodyMm > 0.0)
        {
            const double b = m.bodyMm * 0.0005;
            g *= pistonEnvelope (k * b * 0.5 * (1.0 - std::cos (theta)));
        }
        return g;
    }

    /** The angle's gain from a pattern's published 0, 90 and 180 degree lines at f (linear), or 1 without them. */
    inline double publishedAngleGain (const PatternCurve& pc, double f, double theta)
    {
        if (! pc.publishedAngles() || theta == 0.0) return 1.0;
        const double on = curveDb (*pc.curve, f);
        const double r90 = std::pow (10.0, (curveDb (*pc.at90, f) - on) / 20.0);
        const double r180 = std::pow (10.0, (curveDb (*pc.at180, f) - on) / 20.0);
        return directivity (r90, r180, rearSign (pc.pattern), theta);
    }

    /** The far-field angle response at f (linear): from the published lines where the sheet prints them, otherwise the
        first-order pattern and the calculated colour. For the window; the processor splits the same between its filter
        and FirstOrder. */
    inline double angleGain (const Model& m, Pattern p, double f, double theta)
    {
        const auto& pc = m.patternOr (p);
        if (pc.publishedAngles()) return publishedAngleGain (pc, f, theta);
        const double a = firstOrderA (pc.pattern);
        return std::abs (a + (1.0 - a) * std::cos (theta)) * offAxisColour (m, f, theta);
    }

    /** What a response filter is made from. */
    struct Target
    {
        int model = 0, withModel = 0, voicing = 0;
        Pattern pattern = Pattern::cardioid, withPattern = Pattern::cardioid;
        double angleDeg = 0.0;                                           // quantized to 0.5 degree
        double rate = 48000.0;

        bool operator== (const Target& o) const
        {
            return model == o.model && withModel == o.withModel && voicing == o.voicing && pattern == o.pattern && withPattern == o.withPattern
                && angleDeg == o.angleDeg && rate == o.rate;
        }
        bool operator!= (const Target& o) const { return ! (*this == o); }

        /** True when the filter is a unit impulse: the reference through the reference. */
        bool isFlat() const
        {
            return models()[(size_t) model].isReference() && models()[(size_t) withModel].isReference();
        }
    };

    /** The response the filter makes, in dB, at f: the model's curve and its switch setting, the angle, minus the
        recorded-with microphone's curve (its boost limited). Where the sheet prints the 90 and 180 degree lines the whole
        angle is here and FirstOrder adds proximity only; otherwise only the calculated colour is here and FirstOrder
        adds the first-order angle and proximity. */
    inline double targetDb (const Target& t, double f)
    {
        const auto& m = models()[(size_t) t.model];
        const auto& w = models()[(size_t) t.withModel];
        const auto& pc = m.patternOr (t.pattern);
        const double theta = t.angleDeg * pi / 180.0;
        const double on = curveDb (*pc.curve, f) + voicingDb (m, t.voicing, f);
        const double off = 20.0 * std::log10 (std::max (1.0e-6, pc.publishedAngles() ? publishedAngleGain (pc, f, theta)
                                                                                         : offAxisColour (m, f, theta)));
        const double inv = std::min (maxInverseBoostDb, -curveDb (*w.patternOr (t.withPattern).curve, f));
        return on + off + inv;
    }

    /** The response filter for a target: a minimum-phase FIR (a unit impulse when flat). */
    inline std::vector<double> designFilter (const Target& t)
    {
        if (t.isFlat()) return { 1.0 };
        const int n = designSize (t.rate);
        std::vector<double> mag ((size_t) n / 2 + 1);
        for (int k = 0; k <= n / 2; ++k)
        {
            const double f = std::max (1.0, k * t.rate / n);
            mag[(size_t) k] = std::pow (10.0, targetDb (t, f) / 20.0);
        }
        return minimumPhase (mag, n / 4);
    }

    //==============================================================================
    /** The first-order acoustics: angle and proximity. Coefficients in double; angle and distance glide (20 ms). */
    struct FirstOrder
    {
        void prepare (double r) { rate = r; reset(); }
        void reset() { x1 = y1 = 0.0; primed = false; }

        /** Sets the targets; call once per block. proximityOnly: the angle's far-field response is in the response
            filter (published lines), so this adds only the change of proximity from the measured distance at this angle. */
        void set (double a, double thetaRad, double distanceM, bool proximityOnlyMode = false)
        {
            const bool modeChanged = proximityOnlyMode != proximityOnly || a != aShape;
            proximityOnly = proximityOnlyMode;
            aShape = a; thetaTarget = thetaRad; distTarget = std::max (0.02, distanceM);
            if (! primed) { theta = thetaTarget; dist = distTarget; primed = true; update(); }
            else if (modeChanged) update();
        }

        /** True when it passes the input unchanged: an omni, or on axis at the measured distance and staying there (at
            any angle when it adds proximity only). */
        bool isIdentity() const
        {
            const bool atMeasured = dist == measuredAt && distTarget == measuredAt;
            return aShape >= 1.0 || (proximityOnly ? atMeasured : (theta == 0.0 && thetaTarget == 0.0 && atMeasured));
        }

        void process (double* d, int n)
        {
            const double glide = 1.0 - std::exp (-1.0 / (0.02 * rate));
            for (int i = 0; i < n; ++i)
            {
                if ((i & 15) == 0 && (theta != thetaTarget || dist != distTarget))
                {
                    const int left = 16;
                    theta += (thetaTarget - theta) * (1.0 - std::pow (1.0 - glide, left));
                    dist += (distTarget - dist) * (1.0 - std::pow (1.0 - glide, left));
                    if (std::abs (theta - thetaTarget) < 1.0e-7) theta = thetaTarget;
                    if (std::abs (dist - distTarget) < 1.0e-7) dist = distTarget;
                    update();
                }
                const double x = d[i];
                const double y = b0 * x + b1 * x1 - a1 * y1;
                x1 = x; y1 = y;
                d[i] = y;
            }
        }

        double gainAt (double f) const       // |H| at f, for the window and the tests (the analog prototype)
        {
            if (aShape >= 1.0) return 1.0;
            if (proximityOnly)
            {
                const double w = 2.0 * pi * f, g = (1.0 - aShape) * speedOfSound, c = std::abs (std::cos (theta));
                const double ae = std::max (proximityFloor, std::abs (aShape + (1.0 - aShape) * std::cos (theta)));
                return std::hypot (ae * w, g * c / dist) / std::hypot (ae * w, g * c / measuredAt);
            }
            const std::complex<double> s (0.0, 2.0 * pi * f);
            const double g = (1.0 - aShape) * speedOfSound, A = aShape + (1.0 - aShape) * std::cos (theta);
            return std::abs ((A * s + g * std::cos (theta) / dist) / (s + g / measuredAt));
        }

        double rate = 48000.0, aShape = 1.0, theta = 0.0, dist = measuredAt, thetaTarget = 0.0, distTarget = measuredAt;
        double b0 = 1.0, b1 = 0.0, a1 = 0.0, x1 = 0.0, y1 = 0.0;
        bool primed = false, proximityOnly = false;

        /** In proximity-only mode, the pressure part is held at least this far from zero (-26 dB): near a first-order
            null the published rear lobe, not the gradient's near field, decides the top, so the near-field rise stays
            below about 550 Hz there. */
        static constexpr double proximityFloor = 0.05;

    private:
        void update()
        {
            if (aShape >= 1.0) { b0 = 1.0; b1 = 0.0; a1 = 0.0; return; }
            if (proximityOnly)
            {
                // H(s) = (ae s + g |cos| / d) / (ae s + g |cos| / d0): the ratio of the near field at d to that at the
                // measured distance, at this angle; magnitudes only (|cos|), so its zero and pole stay in the left half
                const double K = 2.0 * rate, g = (1.0 - aShape) * speedOfSound, c = std::abs (std::cos (theta));
                const double ae = std::max (proximityFloor, std::abs (aShape + (1.0 - aShape) * std::cos (theta)));
                const double B = g * c / dist, C = g * c / measuredAt, norm = 1.0 / (ae * K + C);
                b0 = (ae * K + B) * norm;
                b1 = (B - ae * K) * norm;
                a1 = (C - ae * K) * norm;
                return;
            }
            const double K = 2.0 * rate;
            const double g = (1.0 - aShape) * speedOfSound;
            const double ct = std::cos (theta);
            const double A = aShape + (1.0 - aShape) * ct;
            const double B = g * ct / dist;
            const double C = g / measuredAt;
            const double norm = 1.0 / (K + C);
            b0 = (A * K + B) * norm;
            b1 = (B - A * K) * norm;
            a1 = (C - K) * norm;
        }
    };

    //==============================================================================
    /** Four-times oversampling with linear-phase polyphase FIRs: up and down together delay by exactly `latency`
        base-rate samples. A Kaiser-windowed sinc (beta 12, about 120 dB), centred at 0.955 of the base rate's Nyquist:
        flat to 19.3 kHz at 44.1 kHz (20.9 kHz at 48 kHz), and what folds back on the way down lands above 21 kHz. */
    struct Oversampler
    {
        static const std::vector<double>& kernel()
        {
            static const std::vector<double> h = []
            {
                std::vector<double> k ((size_t) osTaps);
                const double beta = 12.0, mid = (osTaps - 1) * 0.5;
                auto i0 = [] (double x) { double s = 1.0, t = 1.0; for (int j = 1; j < 40; ++j) { t *= (x / (2.0 * j)) * (x / (2.0 * j)); s += t; } return s; };
                const double fc = 0.5 / oversample * 0.955;
                double sum = 0;
                for (int i = 0; i < osTaps; ++i)
                {
                    const double x = i - mid;
                    const double sinc = x == 0.0 ? 2.0 * fc : std::sin (2.0 * pi * fc * x) / (pi * x);
                    const double r = (i - mid) / mid;
                    k[(size_t) i] = sinc * i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (beta);
                    sum += k[(size_t) i];
                }
                for (auto& v : k) v /= sum;
                return k;
            }();
            return h;
        }

        void prepare (int)
        {
            hist.assign ((size_t) osTaps, 0.0);
            dhist.assign ((size_t) osTaps, 0.0);
            hpos = dpos = 0;
        }
        void reset() { std::fill (hist.begin(), hist.end(), 0.0); std::fill (dhist.begin(), dhist.end(), 0.0); hpos = dpos = 0; out = 0.0; }

        /** Runs fn on each oversampled sample of d (in place): zero-stuffed and filtered up, fn, filtered down. The
            down filter's output is taken at the phase that makes the whole path an exact delay of `latency`. */
        template <typename Fn>
        void process (double* d, int n, Fn&& fn)
        {
            const auto& h = kernel();
            for (int i = 0; i < n; ++i)
            {
                for (int p = 0; p < oversample; ++p)
                {
                    hist[(size_t) hpos] = p == 0 ? d[i] * oversample : 0.0;      // zero-stuffed (x4 keeps the level)
                    double y = 0.0;
                    int idx = hpos - p; if (idx < 0) idx += osTaps;
                    for (int t = p; t < osTaps; t += oversample)                 // only these taps meet a sample
                    {
                        y += h[(size_t) t] * hist[(size_t) idx];
                        idx -= oversample; if (idx < 0) idx += osTaps;
                    }
                    hpos = hpos + 1 == osTaps ? 0 : hpos + 1;
                    dhist[(size_t) dpos] = fn (y);
                    if (p == 0)                                                  // the output phase
                    {
                        double acc = 0.0;
                        int j = dpos;
                        for (int t = 0; t < osTaps; ++t)
                        {
                            acc += h[(size_t) t] * dhist[(size_t) j];
                            j = j == 0 ? osTaps - 1 : j - 1;
                        }
                        out = acc;
                    }
                    dpos = dpos + 1 == osTaps ? 0 : dpos + 1;
                }
                d[i] = out;
            }
        }

        double out = 0.0;
        std::vector<double> hist, dhist;
        int hpos = 0, dpos = 0;
    };

    /** A delay of exactly `latency` samples (the path with no electronics). */
    struct Delay
    {
        void reset() { buf.fill (0.0); pos = 0; }
        void process (double* d, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const double x = d[i];
                d[i] = buf[(size_t) pos];
                buf[(size_t) pos] = x;
                pos = pos + 1 == latency ? 0 : pos + 1;
            }
        }
        std::array<double, (size_t) latency> buf {};
        int pos = 0;
    };

    //==============================================================================
    /** The electronics' transfer curve, scaled so a 1 kHz tone at the model's maximum SPL has 0.5 % THD (tube:
        second harmonic 0.4 %, third 0.3 %; FET: 0.45 % and 0.15 %), bounded beyond it (the odd part is a tanh, the even
        part saturates with it). The transformer adds third harmonic that grows toward the low end (its core): about
        1 % at 50 Hz at the maximum SPL. */
    struct Electronics
    {
        void prepare (double r) { rate = r; reset(); }
        void reset() { dc = dcIn = 0.0; flux = 0.0; }

        /** u: the amplitude (in full scale) of the model's maximum SPL at the current level-at-the-capsule. */
        void set (Circuit c, bool transformer, double maxSplAmplitude)
        {
            circuit = c;
            const double u = std::max (1.0e-6, maxSplAmplitude);
            double hd2 = 0.0, hd3 = 0.0;
            if (c == Circuit::tube) { hd2 = 0.004; hd3 = 0.003; }
            else if (c == Circuit::fet) { hd2 = 0.0045; hd3 = 0.0015; }
            k2 = 2.0 * hd2 / u;                                            // x + k2 x^2: HD2 = k2 u / 2
            const double k3 = 4.0 * hd3 / (u * u);                         // x - k3 x^3: HD3 = k3 u^2 / 4
            lim = k3 > 0.0 ? 1.0 / std::sqrt (3.0 * k3) : 0.0;             // tanh (x / lim) lim ~ x - x^3 / (3 lim^2)
            // transformer: about 1 % third harmonic at 50 Hz at the maximum SPL (the core's flux there is 0.707 of the
            // signal, behind a 50 Hz pole), falling as 1 / f^2 above; Tonkori's voicing where the maker gives no figure
            tk = transformer ? 0.08 / (u * u) : 0.0;
            const double fc = 50.0;
            fluxCoef = 1.0 - std::exp (-2.0 * pi * fc / (rate * oversample));
            active = k2 > 0.0 || lim > 0.0 || tk > 0.0;
        }

        /** One oversampled sample. */
        double operator() (double x)
        {
            double y = x;
            if (lim > 0.0) y = lim * std::tanh (x / lim);
            if (k2 > 0.0) y += k2 * x * x / (1.0 + (lim > 0.0 ? (x / lim) * (x / lim) : 0.0));
            if (tk > 0.0)
            {
                flux += fluxCoef * (x - flux);                             // the low-frequency content the core carries
                y -= tk * flux * flux * y;
            }
            return y;
        }

        /** Removes the even part's offset (5 Hz high-pass at the base rate). */
        void dcBlock (double* d, int n)
        {
            const double r = 1.0 - 2.0 * pi * 5.0 / rate;
            for (int i = 0; i < n; ++i)
            {
                const double x = d[i];
                const double y = x - dcIn + r * dc;
                dcIn = x; dc = y;
                d[i] = y;
            }
        }

        Circuit circuit = Circuit::none;
        double rate = 48000.0, k2 = 0.0, lim = 0.0, tk = 0.0, flux = 0.0, fluxCoef = 0.0, dc = 0.0, dcIn = 0.0;
        bool active = false;
    };
}
