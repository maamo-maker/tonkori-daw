#pragma once
/*  Drumlin's DSP (Tonkori Miniatures, stage 2): eight drums from one membrane. Each hit is a bank of resonators at the
    ideal membrane's ratios (DrumlinMembrane.h, generated), each set ringing as strongly as its mode moves where the
    stick lands: at the centre only the modes without nodal diameters, nearer the rim more of the higher ones (as
    Fletcher and Bassett measured on the bass drum, JASA 64, 1978).

    A harder hit stretches the skin: the tension rises with the vibration's energy, so the pitch starts high and falls
    as the drum dies away (tension modulation: Marogna, Avanzini and Bank, Energy Based Synthesis of Tension
    Modulation in Membranes, DAFx 2010). Here every mode is raised by 2^(B e / 12), e the fundamental's energy against
    a full-velocity hit's, B the drum's Bend in semitones: a hit at full velocity starts B semitones high, one at half
    velocity a quarter of that, and the pitch falls back as the square of the fundamental's amplitude.

    Rattle: snares under the head, which buzz only while it moves enough to lift them (filtered noise, gated by the
    fundamental's amplitude). The sound is the head's velocity, so a hit sounds from its own sample. */

#include "DrumlinMembrane.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace tonkori::fx::drumlin
{
    constexpr double pi = 3.14159265358979323846;
    constexpr int drums = 8, firstNote = 36;              // MIDI C1 to G1 play the eight drums (and every octave after)
    constexpr int segment = 16;                           // the pitch glide moves every 16 samples
    constexpr double hzPerInch = 1500.0;                  // a drum's fundamental: 1500 Hz over its diameter in inches
    constexpr double snareFrom = 0.002;                   // the fundamental's amplitude that lifts the snares
    constexpr double hitAmp = 0.12;                      // a full-velocity hit near the rim peaks a little under 1

    inline double sizeToHz (double inches) { return hzPerInch / std::max (1.0, inches); }
    /** A mode's ring time: the fundamental's Damp, the higher modes shorter (as the square root of their ratio). */
    inline double t60For (double damp, double ratio) { return damp / std::sqrt (std::max (1.0, ratio)); }
    /** A stick's contact: 1.6 ms at a touch to 0.5 ms at full velocity, so a harder hit is brighter as well as louder. */
    inline double contactTime (double velocity01) { return 1.6e-3 - 1.1e-3 * std::clamp (velocity01, 0.0, 1.0); }
    inline double stickPasses (double hz, double contact) { const double x = 1.6 * hz * contact; return 1.0 / std::sqrt (1.0 + x * x * x * x); }
    /** A mode's shape at the hit point (0 the centre, 1 the rim). */
    inline double shapeAt (int mode, double r01)
    {
        const auto& m = membrane()[(size_t) mode];
        const double u = std::clamp (r01, 0.0, 1.0) * (membranePoints - 1);
        const int i = std::min (membranePoints - 2, (int) std::floor (u));
        const double f = u - i;
        return m.shape[(size_t) i] * (1.0 - f) + m.shape[(size_t) i + 1] * f;
    }

    struct Hit
    {
        std::array<std::complex<double>, membraneModes> z {}, rot {};
        std::array<double, membraneModes> w {}, r {};
        int modes = 0, count = 0;
        double bendSt = 0.0, a0 = 0.0, rattle = 0.0;
        double hp = 0.0, lpA = 0.0, lpB = 0.0, lastNoise = 0.0;
        std::uint32_t noise = 1;
        double glideNow = 1.0;          // the pitch now against the drum's own (for the picture and the test)
        double pitchFactor = 1.0;       // the pitch wheel's (and the self-test's nudge), on top of the glide

        void clear() noexcept { z.fill ({}); count = 0; a0 = 0.0; glideNow = 1.0; hp = lpA = lpB = lastNoise = 0.0; }

        /** A hit: the drum's fundamental, its mode spread (a share: 0.01 is 1 %), where it is hit, how hard, its
            Bend (semitones at full velocity), Damp (the fundamental's ring time) and Rattle (0 to 1). */
        void start (double fs, double hz, double spread, double at01, double velocity01, double bendSemitones, double damp, double rattle01,
                    std::uint32_t seed, double pitch = 1.0) noexcept
        {
            clear();
            pitchFactor = pitch;
            modes = 0;
            const double contact = contactTime (velocity01);
            for (int k = 0; k < membraneModes; ++k)
            {
                const double ratio = 1.0 + (membrane()[(size_t) k].ratio - 1.0) * (1.0 + spread);
                const double f = hz * ratio;
                if (f > 0.45 * fs) break;
                w[(size_t) k] = 2.0 * pi * f / fs;
                r[(size_t) k] = std::pow (10.0, -3.0 / (std::max (0.01, t60For (damp, ratio)) * fs));
                z[(size_t) k] = hitAmp * velocity01 * shapeAt (k, at01) * stickPasses (f, contact);
                modes = k + 1;
            }
            const double v2 = velocity01 * velocity01;
            bendSt = bendSemitones * v2;
            a0 = std::abs (z[0]);
            rattle = rattle01;
            noise = seed | 1u;
            setGlide();
        }

        void setGlide() noexcept
        {
            const double e = a0 > 0.0 ? std::norm (z[0]) / (a0 * a0) : 0.0;
            glideNow = std::exp2 (bendSt * std::min (1.0, e) / 12.0);
            for (int k = 0; k < modes; ++k) rot[(size_t) k] = std::polar (r[(size_t) k], w[(size_t) k] * glideNow * pitchFactor);
        }

        /** Its ring times again (the key's damper, or Damp moved). */
        void setDamp (double fs, double damp) noexcept
        {
            for (int k = 0; k < modes; ++k)
                r[(size_t) k] = std::pow (10.0, -3.0 / (std::max (0.01, t60For (damp, membrane()[(size_t) k].ratio)) * fs));
            setGlide();
        }

        inline double tick() noexcept
        {
            if (++count >= segment) { count = 0; setGlide(); }
            double out = 0.0;
            for (int k = 0; k < modes; ++k)
            {
                auto& s = z[(size_t) k];
                s *= rot[(size_t) k];
                out += s.real();
            }
            if (rattle > 0.0)
            {
                const double lift = std::abs (z[0]) - snareFrom;
                noise = noise * 1664525u + 1013904223u;
                const double n = (double) (noise >> 8) / 8388608.0 - 1.0;
                // the snares' band: a first-order high-pass near 1.5 kHz, then two low-pass stages near 8 kHz
                hp = 0.82 * (hp + n - lastNoise); lastNoise = n;
                lpA += 0.62 * (hp - lpA); lpB += 0.62 * (lpA - lpB);
                if (lift > 0.0) out += rattle * 3.0 * lift * lpB;
            }
            return out;
        }

        double level (int k) const noexcept { return std::abs (z[(size_t) k]); }
    };
}
