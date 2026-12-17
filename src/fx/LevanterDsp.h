#pragma once
/*  Levanter's DSP (Tonkori Miniatures, stage 2): one breath in one pipe. A reed against a bore, after J. O. Smith's
    reed-bore model (Efficient simulation of the reed-bore and bow-string mechanisms, ICMC 1986): the bore a delay line
    closed by the reed at one end and open at the bell, the reed a valve whose opening follows the pressure across it.
    Below a threshold of breath the reed's valve cannot overcome the bore's losses and there is no tone, only the air.

    A straight bore, closed at the reed and open at the bell, resonates at the odd harmonics only (a quarter-wave
    pipe: the wave comes back inverted, so the period is two trips). A cone resonates as a pipe open at both ends would,
    at every harmonic (the wave comes back the right way up, one trip a period). Bore crossfades the two pipes, both
    blown by the same breath and tuned to the same note. The bell's loss is linear in phase (one sample's delay at
    every frequency), so the bore's resonances stay exact multiples of the note and the reed's harmonics fall on them:
    the tone stays in tune however hard it is blown. The fraction of a sample is an allpass solved for the note. */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tonkori::fx::levanter
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double lowestHz = 40.0;
    constexpr double reedOffset = 0.7;          // the reed's reflection when closed against nothing (Smith's table)
    constexpr double reedSlope = -0.3;          // how fast it opens with the pressure across it
    constexpr double boreLoss = 0.95;
    constexpr double coneCorner = 16.0;         // the cone's blocker: its corner the note over this
    constexpr double coneTrimCents = 4.1;       // the cone cut this much short, as a maker trims a bore to play in tune at
                                                // a middling breath (blown, it settles that much flat of its own length)

    /** The phase delay (samples) of a first-order allpass y = a x + x1 - a y1 at w. */
    inline double allpassDelay (double a, double w)
    {
        const double phase = -w + 2.0 * std::atan2 (a * std::sin (w), 1.0 + a * std::cos (w));
        return -phase / w;
    }
    inline double allpassFor (double d, double w)
    {
        double lo = -0.999, hi = 0.999;
        for (int i = 0; i < 60; ++i)
        {
            const double mid = 0.5 * (lo + hi);
            (allpassDelay (mid, w) > d ? lo : hi) = mid;
        }
        return 0.5 * (lo + hi);
    }
    /** The phase delay of a DC blocker y = x - x1 + R y1 at w (negative: it leads). */
    inline double blockerDelay (double R, double w)
    {
        const double num = std::atan2 (std::sin (w), 1.0 - std::cos (w));       // the zero at DC
        const double den = std::atan2 (R * std::sin (w), 1.0 - R * std::cos (w)); // the pole near DC
        return -(num - den) / w;
    }

    /** Breath (0 to 1) as mouth pressure: the reed speaks at about 0.55 (straight) to 0.59 (cone), so near 40 % of
        Breath; at full Breath it is well past that without choking the reed shut. */
    inline double mouthFor (double breath01) { return 0.3367 + 0.5833 * std::clamp (breath01, 0.0, 1.0); }
    /** Bite (0 to 1): the lip's pressure on the reed sets how far it stands open at rest (Smith's table's offset). */
    inline double offsetFor (double bite01) { return 0.66 + 0.08 * std::clamp (bite01, 0.0, 1.0); }

    /** The reed: how much of the pressure difference it reflects (Smith's table, clipped to a valve's range). */
    inline double reed (double dp, double offset, double slope)
    {
        return std::clamp (offset + slope * dp, -1.0, 1.0);
    }

    struct Pipe
    {
        std::vector<double> line;
        int length = 64, pos = 0;
        double sign = -1.0;              // -1 straight (the wave comes back inverted), +1 cone
        double ap = 0.0, apx = 0.0, apy = 0.0;
        double c = 0.1, f1 = 0.0, f2 = 0.0;   // the bell: a symmetric three-tap low-pass, one sample's delay at all frequencies
        double loss = boreLoss;               // its gain: the note itself loses boreLoss a trip, whatever the note
        double R = 0.999, bx = 0.0, by = 0.0; // the cone's DC blocker, its corner a twelfth of the note (a cone's loop would hold DC)
        double last = 0.0;

        void prepare (double fs) { line.assign ((size_t) (fs / lowestHz) + 8, 0.0); clear(); }
        void clear() noexcept { std::fill (line.begin(), line.end(), 0.0); apx = apy = f1 = f2 = bx = by = last = 0.0; pos = 0; }

        /** Tunes the pipe so its first resonance is at hz exactly. bell01: 0 dark, 1 bright. */
        void tune (double fs, double hz, double bell01) noexcept
        {
            c = 0.24 - 0.2 * std::clamp (bell01, 0.0, 1.0);
            const double w = 2.0 * pi * hz / fs;
            const double period = fs / hz;
            const double trip = sign < 0.0 ? period * 0.5 : period * std::exp2 (-coneTrimCents / 1200.0);   // a straight pipe: the period is two trips
            R = 1.0 - 2.0 * pi * (hz / coneCorner) / fs;
            const double rest = trip - 1.0 - (sign > 0.0 ? blockerDelay (R, w) : 0.0);   // the bell's one sample, the blocker's lead
            loss = boreLoss / std::max (0.2, std::abs (1.0 - 2.0 * c + 2.0 * c * std::cos (w)));
            int L = (int) std::floor (rest - 0.5);
            L = std::clamp (L, 2, (int) line.size() - 1);
            ap = allpassFor (std::clamp (rest - L, 0.5, 1.5), w);
            if (L != length) { length = L; pos %= length; }
        }

        /** One sample: mouth pressure in, the bell's pressure out. */
        inline double tick (double mouth, double offset, double slope) noexcept
        {
            const double back = line[(size_t) pos];
            const double bell = loss * (c * back + (1.0 - 2.0 * c) * f1 + c * f2);   // the bell's loss
            f2 = f1; f1 = back;
            double arriving = -bell;
            if (sign > 0.0) { const double b = bell - bx + R * by; bx = bell; by = b; arriving = b; }
            const double dp = arriving - mouth;
            const double into = mouth + dp * reed (dp, offset, slope);
            const double y = ap * into + apx - ap * apy; apx = into; apy = y;    // the fraction of a sample
            line[(size_t) pos] = y;
            if (++pos >= length) pos = 0;
            last = bell;
            return bell;
        }
    };
}
