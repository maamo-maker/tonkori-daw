#pragma once
/*  Nodaline's DSP (Tonkori Miniatures, stage 2): modal synthesis. A struck or bowed object is a bank of resonators, one
    per mode, at the ratios its shape gives (NodalineShapes.h, generated with its sources). A strike sets each mode
    ringing as strongly as the mode moves where it lands: on a mode's node, not at all. Material sets how each mode dies
    away: wood loses the same share of each mode per cycle, so a high mode dies as much faster as it is higher; bronze
    keeps its high modes ringing nearly as long as the first.

    Each mode is a complex one-pole resonator, z <- p z + u with p = r e^(i w): the real part is the surface's velocity
    (what radiates), so a strike's sound starts at its own sample. The bow keeps each mode at a level its force sets,
    the note's own mode most: rubbing locks a bowl onto its lowest mode (Terwagne and Bush, Tibetan singing bowls,
    Nonlinearity 24, 2011). Each mode is pumped toward that level and no further (a limit cycle, bounded by
    construction), from a little rosin noise, the same every time. */

#include "NodalineShapes.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace tonkori::fx::nodaline
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double referenceHz = 261.6255653005986;   // C4: Ring is how long the note's own mode rings here
    constexpr double releaseSeconds = 0.25;             // a key lifted: the damper on
    constexpr double bowRiseSeconds = 0.03, bowRestSeconds = 0.05;   // the bow's force: on, and off (linear, to rest exactly)
    constexpr double bowLevel = 0.25;                                 // the note's own mode, bowed at full force
    constexpr double bowGrowSeconds = 0.08;                           // how fast a bowed mode reaches its level
    constexpr double rosin = 2.0e-4;                                  // the noise the bow starts from

    /** How fast the higher modes die against the note's own: T60 goes as (f_note / f_mode)^alpha. */
    inline double alphaFor (double material01) { return 1.0 - 0.8 * std::clamp (material01, 0.0, 1.0); }

    /** A mode's ring time: Ring at C4 for the note's own mode, shorter up the keyboard (as the square root of the
        pitch), and for the other modes by Material. */
    inline double t60For (double ring, double noteHz, double modeHz, double material01)
    {
        return ring * std::sqrt (referenceHz / std::max (20.0, noteHz)) * std::pow (noteHz / std::max (1.0, modeHz), alphaFor (material01));
    }

    /** A mallet's contact time: from 4 ms (soft yarn) to 0.4 ms (hard), shorter when it hits harder. */
    inline double contactTime (double hardness01, double velocity01)
    {
        return (4.0e-3 - 3.6e-3 * std::clamp (hardness01, 0.0, 1.0)) * (1.3 - 0.5 * std::clamp (velocity01, 0.0, 1.0));
    }
    /** What a contact that long passes at f (a smooth low-pass, Tonkori's mallet: no nulls of its own). */
    inline double malletPasses (double hz, double contact) { const double x = 1.6 * hz * contact; return 1.0 / std::sqrt (1.0 + x * x * x * x); }

    /** A mode's shape at Strike (0 to 1 along the shape's path), from the table. */
    inline double shapeAt (const ShapeTable& s, int mode, double strike01)
    {
        const double u = std::clamp (strike01, 0.0, 1.0) * (points - 1);
        const int i = std::min (points - 2, (int) std::floor (u));
        const double f = u - i;
        return s.shape[(size_t) mode][(size_t) i] * (1.0 - f) + s.shape[(size_t) mode][(size_t) i + 1] * f;
    }

    /** How much of the bow each mode takes: the note's own mode all of it, the others less the further they are from
        it in order (the lock-in). */
    inline double lockFor (int k, int tonic) { const double d = std::abs (k - tonic); return 1.0 / (1.0 + 3.0 * d * d); }

    /** One struck or bowed object: up to maxModes resonators. */
    struct Voice
    {
        std::array<std::complex<double>, maxModes> z {}, p {};
        std::array<double, maxModes> at {}, hz {}, ratio {};
        std::array<double, maxModes> lock {};
        int modes = 0;
        double bow = 0.0;          // the bow's force now (0 to 1), ramped toward its target
        double bowTarget = 0.0;
        std::uint32_t noise = 1;   // the rosin's noise: seeded per note, so the same note bowed sounds the same

        void clear() noexcept { z.fill ({}); bow = bowTarget = 0.0; }

        /** Sets the modes for a note: `tonicHz` the note's own mode, `detune[k]` each mode's serial offset (a share:
            0.005 is 0.5 %), the strike point, and the ring times. Modes above 0.45 fs are left out. */
        void set (const ShapeTable& s, double fs, double tonicHz, const std::array<double, maxModes>& detune, double strike01,
                  double ring, double material01) noexcept
        {
            modes = s.modes;
            for (int k = 0; k < maxModes; ++k) lock[(size_t) k] = lockFor (k, s.tonic);
            for (int k = 0; k < maxModes; ++k)
            {
                if (k >= modes) { p[(size_t) k] = {}; at[(size_t) k] = 0.0; hz[(size_t) k] = 0.0; continue; }
                ratio[(size_t) k] = s.ratio[(size_t) k] / s.ratio[(size_t) s.tonic] * (1.0 + detune[(size_t) k]);
                hz[(size_t) k] = tonicHz * ratio[(size_t) k];
                at[(size_t) k] = hz[(size_t) k] < 0.45 * fs ? shapeAt (s, k, strike01) : 0.0;
                setPole (k, fs, t60For (ring, tonicHz, hz[(size_t) k], material01));
            }
        }
        void setPole (int k, double fs, double t60) noexcept
        {
            if (hz[(size_t) k] >= 0.45 * fs) { p[(size_t) k] = {}; return; }
            const double r = std::pow (10.0, -3.0 / (std::max (0.005, t60) * fs));
            p[(size_t) k] = std::polar (r, 2.0 * pi * hz[(size_t) k] / fs);
        }
        /** New ring times, the pitch kept (a key lifted, Material or Ring moved). */
        void setDecays (double fs, double tonicHz, double ring, double material01) noexcept
        {
            for (int k = 0; k < modes; ++k) setPole (k, fs, t60For (ring, tonicHz, hz[(size_t) k], material01));
        }
        void setDecayAll (double fs, double t60) noexcept
        {
            for (int k = 0; k < modes; ++k) setPole (k, fs, t60);
        }
        /** A new pitch for the note (a bend), each mode in its ratio, its ring kept. */
        void retune (double fs, double tonicHz) noexcept
        {
            for (int k = 0; k < modes; ++k)
            {
                hz[(size_t) k] = tonicHz * ratio[(size_t) k];
                const double r = std::abs (p[(size_t) k]);
                p[(size_t) k] = hz[(size_t) k] < 0.45 * fs && r > 0.0 ? std::polar (r, 2.0 * pi * hz[(size_t) k] / fs) : std::complex<double> {};
            }
        }

        /** A strike: each mode set moving as much as it moves where the mallet lands, and as the mallet passes it. */
        void strike (double amp, double contact) noexcept
        {
            for (int k = 0; k < modes; ++k)
                z[(size_t) k] += amp * at[(size_t) k] * malletPasses (hz[(size_t) k], contact);
        }

        /** One sample: the velocity the object radiates. `stepUp` and `stepDown` are the bow's ramp per sample (1 over
            its rise or rest in samples); `grow` how much of the way to its level a bowed mode goes per sample. */
        inline double tick (double stepUp, double stepDown, double grow) noexcept
        {
            double out = 0.0;
            bow = bowTarget > bow ? std::min (bowTarget, bow + stepUp) : std::max (bowTarget, bow - stepDown);
            const bool bowing = bow > 0.0;
            double hiss = 0.0;
            if (bowing)
            {
                noise = noise * 1664525u + 1013904223u;
                hiss = rosin * bow * ((double) (noise >> 8) / 8388608.0 - 1.0);
            }
            for (int k = 0; k < modes; ++k)
            {
                auto& s = z[(size_t) k];
                s = p[(size_t) k] * s;
                if (bowing)
                {
                    const double want = bowLevel * bow * std::abs (at[(size_t) k]) * lock[(size_t) k];
                    const double now = std::abs (s);
                    // the way still to go, as a share of the larger of the two: each step between 1 - grow and
                    // 1 + grow, so a mode ringing above a bow's level (a strike, the bow just set down) is taken down
                    // toward it, and one below grows to it without passing it (x + grow x (1 - x) <= 1 for x <= 1)
                    const double larger = std::max (want, now);
                    if (larger > 0.0) s *= 1.0 + grow * (want - now) / larger;
                    s += hiss * at[(size_t) k];
                }
                out += s.real();
            }
            return out;
        }

        double level (int k) const noexcept { return std::abs (z[(size_t) k]); }
        double energy() const noexcept
        {
            double e = 0.0;
            for (int k = 0; k < modes; ++k) e += std::norm (z[(size_t) k]);
            return e;
        }
    };
}
