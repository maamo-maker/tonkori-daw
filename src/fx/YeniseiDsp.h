#pragma once
/*  Yenisei's DSP: a throat singer. One pressed, buzzing low note, and a melody made only of its overtones.

    What the singer does (Bergevin et al., "Overtone focusing in biphonic Tuvan throat singing", eLife 9:e50476, 2020,
    CC BY; Bloothooft et al., JASA 92:1827, 1992): the tongue and the pharynx bring the second and third resonances of
    the mouth together into one, very narrow, over a single harmonic of the voice. That harmonic is heard as a whistle
    of its own. Moving the resonance from harmonic to harmonic is the melody, so the melody's notes are those of the
    harmonic series: the 6th, 8th, 9th, 10th, 12th and 13th, most often.

    Here the voice is a sum of the harmonics themselves, each as loud as the throat makes it and the mouth lets it out.
    So the resonance falls exactly where it is put, nothing folds back, and every number is a double:
    - the source falls 6 dB an octave (a pressed voice, its closed phase long); at half its pitch a second set, for the
      false folds of kargyraa, which beat once for every two of the true ones
    - the mouth: a low resonance, the focus (two resonances as one), and the cluster near 3 kHz
    - Clenshaw's recurrence sums a hundred and more harmonics for one sine and one cosine a sample

    The effect is the same mouth as filters: your sound where the voice was. No JUCE here. */

#include "NomosWaves.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace tonkori::fx::yenisei
{
    constexpr double pi = 3.14159265358979323846, twoPi = 2.0 * pi;
    constexpr int maxPartials = 256, segment = 32, maxSingers = 3;

    enum Style { khoomei, sygyt, kargyraa, borbangnadyr, ezengileer, styles };
    inline constexpr const char* styleNames[] = { "Khoomei", "Sygyt", "Kargyraa", "Borbangnadyr", "Ezengileer" };

    /** What sets the styles apart. */
    struct Shape
    {
        double low;          // the low resonance, Hz, and
        double lowGain;      //   how much of it comes out (0 to 1)
        double width;        // the focus's width, Hz: the narrower, the more it whistles
        double focus;        // the focus's height over the rest, dB
        double top;          // the cluster near 3 kHz, dB under the focus
        double half;         // the half-pitch set (the false folds), 0 to 1
        double trill;        // how far it shakes to the next harmonic, 0 to 1
        double gallop;       // how deep the pulse of the ride is, 0 to 1
    };
    inline constexpr Shape shapes[styles] = {
        { 420.0, 0.75, 58.0, 26.0, 22.0, 0.00, 0.0, 0.0 },       // khoomei: soft, the drone and the whistle even
        { 300.0, 0.28, 26.0, 36.0, 16.0, 0.00, 0.0, 0.0 },       // sygyt: the drone held back, a clear flute over it
        { 520.0, 0.90, 80.0, 24.0, 26.0, 0.85, 0.0, 0.0 },       // kargyraa: an octave under, open vowels
        { 340.0, 0.45, 38.0, 32.0, 20.0, 0.00, 1.0, 0.0 },       // borbangnadyr: water over stones
        { 360.0, 0.55, 40.0, 30.0, 20.0, 0.15, 0.0, 1.0 },       // ezengileer: stirrups at a trot
    };

    /** The harmonics a melody is made of. */
    struct Ladder { const char* name; int count; int step[13]; };
    inline constexpr Ladder ladders[] = {
        { "6 8 9 10 12 13", 6, { 6, 8, 9, 10, 12, 13 } },
        { "6 8 9 10 12", 5, { 6, 8, 9, 10, 12 } },
        { "8 9 10 12 13 16", 6, { 8, 9, 10, 12, 13, 16 } },
        { "4 to 16, all", 13, { 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 } },
        { "8 to 16, all", 9, { 8, 9, 10, 11, 12, 13, 14, 15, 16 } },
    };
    inline constexpr int numLadders = 5;

    inline double noteHz (double note) noexcept { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

    /** The harmonic of f0 that a note asks for: the ladder's nearest in any octave (of two as near, the one nearer the note's own). */
    inline int harmonicFor (double hz, double f0, const Ladder& l) noexcept
    {
        const double own = std::log2 (std::max (1.0, hz) / std::max (1.0, f0));
        int best = l.step[0]; double d = 1e9;
        for (int i = 0; i < l.count; ++i)
        {
            const double e = std::log2 ((double) l.step[i]) - own, octaves = std::round (e), off = std::abs (e - octaves) + 0.002 * std::abs (octaves);
            if (off < d) { d = off; best = l.step[i]; }
        }
        return best;
    }

    //==============================================================================
    /** One resonance's loudness at f: 1 at its centre. */
    inline double resonance (double f, double centre, double width) noexcept
    {
        const double a = centre * centre - f * f, b = width * f;
        return (centre * width) / std::sqrt (a * a + b * b + 1.0e-30);
    }

    struct Mouth
    {
        double lowHz = 400.0, lowGain = 0.7, focusHz = 1000.0, width = 40.0, focusGain = 30.0, top = 20.0;
        /** What comes out of the mouth at f, for what goes in: the low resonance, the focus (two in one: the square) and the cluster. */
        double at (double f) const noexcept { return at (f, std::pow (10.0, focusGain / 20.0) * 0.1, std::pow (10.0, -top / 20.0)); }
        double at (double f, double g, double t) const noexcept
        {
            const double r = resonance (f, focusHz, width);
            return 0.12 * lowGain + lowGain * resonance (f, lowHz, 260.0) + g * (r * r + t * resonance (f, 3000.0, 240.0));
        }
    };

    //==============================================================================
    /** One singer: the harmonics of half the pitch, summed. The even ones are the voice's own; the odd ones the false folds'. */
    class Throat
    {
    public:
        void prepare (double rate, std::uint64_t seed) noexcept { fs = rate; noise = nomos::mix (seed); reset(); }
        void reset() noexcept { phase = 0.0; amp.fill (0.0); step.fill (0.0); left = 0; walk = 0.0; count = 0; level = 0.0; shimmer = 0.0; }

        /** The next segment's loudnesses, from the mouth and the source. */
        void aim (double f0, const Mouth& m, double half, double unsteady, double loud) noexcept
        {
            const double base = 0.5 * f0;
            const int n = std::min (maxPartials - 1, (int) (std::min (0.45 * fs, 11000.0) / std::max (20.0, base)));
            double power = 0.0; std::array<double, maxPartials> want;
            const double g0 = std::pow (10.0, m.focusGain / 20.0) * 0.1, t0 = std::pow (10.0, -m.top / 20.0);
            for (int k = 1; k <= n; ++k)
            {
                const double f = k * base, source = (k % 2 == 0 ? 2.0 / k : half * 1.4 / k);
                want[(size_t) k] = source * m.at (f, g0, t0); power += 0.5 * want[(size_t) k] * want[(size_t) k];
            }
            const double g = power > 0.0 ? loud / std::sqrt (power) : 0.0;
            for (int k = 1; k < maxPartials; ++k) step[(size_t) k] = ((k <= n ? want[(size_t) k] * g : 0.0) - amp[(size_t) k]) / segment;
            for (int k = n; k > 0; --k) if (amp[(size_t) k] != 0.0 || step[(size_t) k] != 0.0) { count = std::max (count, k); break; }
            for (int k = maxPartials - 1; k > n; --k) if (amp[(size_t) k] != 0.0) { count = std::max (count, k); break; }
            // the voice is never quite still: a slow walk, and a little roughness
            walk = 0.985 * walk + 0.015 * 3.0 * bipolar(); shimmer = bipolar();
            inc = twoPi * base * (1.0 + unsteady * (0.010 * walk + 0.0012 * shimmer)) / fs;
            left = segment;
        }

        bool due() const noexcept { return left <= 0; }

        double tick() noexcept
        {
            phase += inc; if (phase > twoPi) phase -= twoPi;
            // Clenshaw: the sum of amp[k] sin (k phase), from the highest down
            const double c = 2.0 * std::cos (phase); double b1 = 0.0, b2 = 0.0;
            for (int k = count; k >= 1; --k) { auto& a = amp[(size_t) k]; a += step[(size_t) k]; const double b = a + c * b1 - b2; b2 = b1; b1 = b; }
            if (--left <= 0) { for (int k = 1; k <= count; ++k) step[(size_t) k] = 0.0; }
            return b1 * std::sin (phase);
        }

        double bipolar() noexcept { noise = noise * 6364136223846793005ull + 1442695040888963407ull; return 2.0 * nomos::unit (nomos::mix (noise)) - 1.0; }
        double loudness (int partial) const noexcept { return partial > 0 && partial < maxPartials ? amp[(size_t) partial] : 0.0; }

    private:
        double fs = 48000.0, phase = 0.0, inc = 0.0, walk = 0.0, level = 0.0, shimmer = 0.0;
        std::array<double, maxPartials> amp {}, step {};
        int count = 0, left = 0; std::uint64_t noise = 1;
    };

    //==============================================================================
    /** The mouth as filters: a band-pass of unity at its centre (Zavalishin's, in double), its centre free to move each sample. */
    struct Band
    {
        double s1 = 0.0, s2 = 0.0, g = 0.1, r = 0.1, h = 1.0;
        void reset() noexcept { s1 = s2 = 0.0; }
        void set (double hz, double width, double fs) noexcept { hz = std::clamp (hz, 20.0, 0.45 * fs); g = std::tan (pi * hz / fs); r = 0.5 * width / hz; h = 1.0 / (1.0 + 2.0 * r * g + g * g); }
        double tick (double x) noexcept
        {
            const double hp = (x - (2.0 * r + g) * s1 - s2) * h, bp = g * hp + s1, lp = g * bp + s2;
            s1 = g * hp + bp; s2 = g * bp + lp;
            return 2.0 * r * bp;
        }
    };

    struct MouthFilter
    {
        Band low, f2, f3, top;
        void reset() noexcept { low.reset(); f2.reset(); f3.reset(); top.reset(); }
        void set (const Mouth& m, double fs) noexcept
        {
            low.set (m.lowHz, 260.0, fs); f2.set (m.focusHz, m.width, fs); f3.set (m.focusHz, m.width, fs); top.set (3000.0, 240.0, fs);
            gain = std::pow (10.0, m.focusGain / 20.0) * 0.1; topGain = gain * std::pow (10.0, -m.top / 20.0); lowGain = m.lowGain;
        }
        double tick (double x) noexcept { return 0.12 * lowGain * x + lowGain * low.tick (x) + gain * f3.tick (f2.tick (x)) + topGain * top.tick (x); }
        double gain = 1.0, topGain = 0.1, lowGain = 0.7;
    };
}
