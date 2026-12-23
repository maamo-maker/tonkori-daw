#pragma once
/*  Cantoria's DSP (Tonkori Miniatures, stage 2): up to six singers who share out the chord you hold.

    Each singer is a voiced source (a band-limited sawtooth: the glottis's fall of 12 dB an octave and the lips' rise of
    6) and breath noise, through five formant resonances in cascade (the vocal tract) at their vowel's frequencies and
    bandwidths. The table is Csound's (Appendix D, Formant Values: soprano, alto, countertenor, tenor and bass, the
    vowels a, e, i, o, u); the baritone is Tonkori's own mean of the bass and the tenor. A hum (mouths closed) is
    Tonkori's own approximation of a nasal murmur: a low first formant, the higher ones faint.

    Each singer keeps to a range (Wikipedia, Vocal range and Voice type: bass E2 to E4, baritone A2 to A4, tenor C3
    to C5, countertenor E3 to E5, alto F3 to F5, soprano C4 to C6). Hold a chord and the singers share its notes, each
    in an octave within their range, as many different notes as there are singers to sing them; change the chord and
    they move so that their total movement, in semitones, is the least possible. A singer's best move to a given note
    of the chord is that note's nearest octave in range, so the search runs over which note each sings, every note
    sung when there are singers enough. */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tonkori::fx::cantoria
{
    constexpr double pi = 3.14159265358979323846;
    constexpr int singers = 6, vowels = 5, formants = 5;
    enum Voice { bass, baritone, tenor, countertenor, alto, soprano };

    struct Formant { double hz, db, bw; };
    using VowelSet = std::array<Formant, formants>;

    inline const char* voiceName (int v)
    {
        static const char* names[singers] { "Bass", "Baritone", "Tenor", "Countertenor", "Alto", "Soprano" };
        return names[std::clamp (v, 0, singers - 1)];
    }
    inline const char* vowelName (int v)
    {
        static const char* names[vowels] { "a", "e", "i", "o", "u" };
        return names[std::clamp (v, 0, vowels - 1)];
    }

    /** The range each voice keeps to, as MIDI notes. */
    inline std::array<int, 2> range (int v)
    {
        static const int r[singers][2] { { 40, 64 }, { 45, 69 }, { 48, 72 }, { 52, 76 }, { 53, 77 }, { 60, 84 } };
        const int i = std::clamp (v, 0, singers - 1);
        return { r[i][0], r[i][1] };
    }

    /** The formants: Csound's table for five voices, the baritone between the bass and the tenor. */
    inline const VowelSet& table (int voice, int vowel)
    {
        static const std::array<std::array<VowelSet, vowels>, singers> t = []
        {
            std::array<std::array<VowelSet, vowels>, singers> s {};
            auto set = [&] (int v, int w, std::array<double, 5> f, std::array<double, 5> a, std::array<double, 5> b)
            {
                for (int k = 0; k < formants; ++k) s[(size_t) v][(size_t) w][(size_t) k] = { f[(size_t) k], a[(size_t) k], b[(size_t) k] };
            };
            set (soprano, 0, { 800, 1150, 2900, 3900, 4950 }, { 0, -6, -32, -20, -50 }, { 80, 90, 120, 130, 140 });
            set (soprano, 1, { 350, 2000, 2800, 3600, 4950 }, { 0, -20, -15, -40, -56 }, { 60, 100, 120, 150, 200 });
            set (soprano, 2, { 270, 2140, 2950, 3900, 4950 }, { 0, -12, -26, -26, -44 }, { 60, 90, 100, 120, 120 });
            set (soprano, 3, { 450, 800, 2830, 3800, 4950 }, { 0, -11, -22, -22, -50 }, { 70, 80, 100, 130, 135 });
            set (soprano, 4, { 325, 700, 2700, 3800, 4950 }, { 0, -16, -35, -40, -60 }, { 50, 60, 170, 180, 200 });
            set (alto, 0, { 800, 1150, 2800, 3500, 4950 }, { 0, -4, -20, -36, -60 }, { 80, 90, 120, 130, 140 });
            set (alto, 1, { 400, 1600, 2700, 3300, 4950 }, { 0, -24, -30, -35, -60 }, { 60, 80, 120, 150, 200 });
            set (alto, 2, { 350, 1700, 2700, 3700, 4950 }, { 0, -20, -30, -36, -60 }, { 50, 100, 120, 150, 200 });
            set (alto, 3, { 450, 800, 2830, 3500, 4950 }, { 0, -9, -16, -28, -55 }, { 70, 80, 100, 130, 135 });
            set (alto, 4, { 325, 700, 2530, 3500, 4950 }, { 0, -12, -30, -40, -64 }, { 50, 60, 170, 180, 200 });
            set (countertenor, 0, { 660, 1120, 2750, 3000, 3350 }, { 0, -6, -23, -24, -38 }, { 80, 90, 120, 130, 140 });
            set (countertenor, 1, { 440, 1800, 2700, 3000, 3300 }, { 0, -14, -18, -20, -20 }, { 70, 80, 100, 120, 120 });
            set (countertenor, 2, { 270, 1850, 2900, 3350, 3590 }, { 0, -24, -24, -36, -36 }, { 40, 90, 100, 120, 120 });
            set (countertenor, 3, { 430, 820, 2700, 3000, 3300 }, { 0, -10, -26, -22, -34 }, { 40, 80, 100, 120, 120 });
            set (countertenor, 4, { 370, 630, 2750, 3000, 3400 }, { 0, -20, -23, -30, -34 }, { 40, 60, 100, 120, 120 });
            set (tenor, 0, { 650, 1080, 2650, 2900, 3250 }, { 0, -6, -7, -8, -22 }, { 80, 90, 120, 130, 140 });
            set (tenor, 1, { 400, 1700, 2600, 3200, 3580 }, { 0, -14, -12, -14, -20 }, { 70, 80, 100, 120, 120 });
            set (tenor, 2, { 290, 1870, 2800, 3250, 3540 }, { 0, -15, -18, -20, -30 }, { 40, 90, 100, 120, 120 });
            set (tenor, 3, { 400, 800, 2600, 2800, 3000 }, { 0, -10, -12, -12, -26 }, { 40, 80, 100, 120, 120 });
            set (tenor, 4, { 350, 600, 2700, 2900, 3300 }, { 0, -20, -17, -14, -26 }, { 40, 60, 100, 120, 120 });
            set (bass, 0, { 600, 1040, 2250, 2450, 2750 }, { 0, -7, -9, -9, -20 }, { 60, 70, 110, 120, 130 });
            set (bass, 1, { 400, 1620, 2400, 2800, 3100 }, { 0, -12, -9, -12, -18 }, { 40, 80, 100, 120, 120 });
            set (bass, 2, { 250, 1750, 2600, 3050, 3340 }, { 0, -30, -16, -22, -28 }, { 60, 90, 100, 120, 120 });
            set (bass, 3, { 400, 750, 2400, 2600, 2900 }, { 0, -11, -21, -20, -40 }, { 40, 80, 100, 120, 120 });
            set (bass, 4, { 350, 600, 2400, 2675, 2950 }, { 0, -20, -32, -28, -36 }, { 40, 80, 100, 120, 120 });
            for (int w = 0; w < vowels; ++w)
                for (int k = 0; k < formants; ++k)
                {
                    const auto& b = s[bass][(size_t) w][(size_t) k];
                    const auto& t2 = s[tenor][(size_t) w][(size_t) k];
                    s[baritone][(size_t) w][(size_t) k] = { 0.5 * (b.hz + t2.hz), 0.5 * (b.db + t2.db), 0.5 * (b.bw + t2.bw) };
                }
            return s;
        }();
        return t[(size_t) std::clamp (voice, 0, singers - 1)][(size_t) std::clamp (vowel, 0, vowels - 1)];
    }

    /** A closed mouth (Tonkori's approximation of a nasal murmur): a low first formant, the rest faint. */
    inline const VowelSet& hum()
    {
        static const VowelSet h { { { 250.0, 0.0, 60.0 }, { 1000.0, -22.0, 120.0 }, { 2300.0, -36.0, 160.0 }, { 3300.0, -50.0, 200.0 }, { 4300.0, -60.0, 250.0 } } };
        return h;
    }

    /** A vowel between the five (0 a, 1 e, 2 i, 3 o, 4 u), each formant interpolated, mixed toward the hum by `closed`. */
    inline VowelSet vowelAt (int voice, double vowel, double closed)
    {
        const double v = std::clamp (vowel, 0.0, (double) vowels - 1.0);
        const int i = std::min (vowels - 2, (int) std::floor (v));
        const double f = v - i;
        const auto& a = table (voice, i);
        const auto& b = table (voice, i + 1);
        const auto& h = hum();
        VowelSet out {};
        for (int k = 0; k < formants; ++k)
        {
            Formant m { a[(size_t) k].hz + (b[(size_t) k].hz - a[(size_t) k].hz) * f, a[(size_t) k].db + (b[(size_t) k].db - a[(size_t) k].db) * f,
                        a[(size_t) k].bw + (b[(size_t) k].bw - a[(size_t) k].bw) * f };
            const double c = std::clamp (closed, 0.0, 1.0);
            out[(size_t) k] = { m.hz + (h[(size_t) k].hz - m.hz) * c, m.db + (h[(size_t) k].db - m.db) * c, m.bw + (h[(size_t) k].bw - m.bw) * c };
        }
        return out;
    }

    /** Which voices sing, for 1 to 6 singers. */
    inline int voiceOf (int singerCount, int index)
    {
        static const int order[singers][singers] {
            { tenor },
            { bass, soprano },
            { bass, tenor, soprano },
            { bass, tenor, alto, soprano },
            { bass, baritone, tenor, alto, soprano },
            { bass, baritone, tenor, countertenor, alto, soprano } };
        const int n = std::clamp (singerCount, 1, singers);
        return index < n ? order[n - 1][index] : -1;
    }

    /** The nearest octave of pitch class `pc` to `from`, within [lo, hi]; -1 if none fits. */
    inline int nearestIn (int pc, int from, int lo, int hi)
    {
        int best = -1, dist = 1 << 20;
        for (int n = lo; n <= hi; ++n)
            if (((n % 12) + 12) % 12 == pc && std::abs (n - from) < dist) { dist = std::abs (n - from); best = n; }
        return best;
    }

    /** Shares the chord out: for each singer (its voice, and where it is now), the note it moves to. Every pitch class
        of the chord is sung when there are singers enough; the total movement is the least possible; ties go to the
        first found. `pcs` the chord's pitch classes (lowest held note first), `count` how many (at most 12). A depth-
        first search, pruned: it allocates nothing and is quick enough to run on the audio thread as a chord changes. */
    inline void voiceLead (const int* voicesSinging, const int* now, int singerCount, const int* pcs, int count, int* out)
    {
        if (count <= 0 || singerCount <= 0) { for (int s = 0; s < singerCount; ++s) out[s] = -1; return; }
        // each singer's candidates: the nearest octave of each pitch class in its range
        int cand[singers][12];
        for (int s = 0; s < singerCount; ++s)
        {
            const auto r = range (voicesSinging[s]);
            const int from = now[s] >= 0 ? now[s] : (r[0] + r[1]) / 2;
            for (int c = 0; c < count; ++c) cand[s][c] = nearestIn (pcs[c], from, r[0], r[1]);
        }
        const int need = std::min (singerCount, count);
        int from[singers] {};
        for (int s = 0; s < singerCount; ++s) { const auto r = range (voicesSinging[s]); from[s] = now[s] >= 0 ? now[s] : (r[0] + r[1]) / 2; }
        int choice[singers] {}, best[singers] {}, uses[12] {};
        long bestCost = -1;
        // depth first, singer by singer: a branch ends once it costs more than the best so far, or once the singers
        // left could not sing the pitch classes still unsung
        struct Search
        {
            int n, count, need; const int (*cand)[12]; const int* from; int* choice; int* best; int* uses; long* bestCost;
            void go (int s, long cost, int distinct)
            {
                if (*bestCost >= 0 && cost >= *bestCost) return;
                if (need - distinct > n - s) return;
                if (s == n) { *bestCost = cost; std::copy (choice, choice + n, best); return; }
                for (int c = 0; c < count; ++c)
                {
                    const int note = cand[s][c];
                    if (note < 0) continue;
                    choice[s] = c;
                    const bool fresh = uses[c]++ == 0;
                    go (s + 1, cost + std::abs (note - from[s]), distinct + (fresh ? 1 : 0));
                    --uses[c];
                }
            }
        } search { singerCount, count, need, cand, from, choice, best, uses, &bestCost };
        search.go (0, 0, 0);
        for (int s = 0; s < singerCount; ++s) out[s] = bestCost < 0 ? -1 : cand[s][best[s]];
    }

    /** One formant of the vocal tract: an all-pole resonance, unity at DC (Klatt's cascade form). Five in a row make
        the tract (Fant's source-filter theory): each formant a peak of its own, their levels following from where they
        are, as in a voice. The table's levels are not imposed; its frequencies and bandwidths are. */
    struct Resonator
    {
        double a1 = 0.0, a2 = 0.0, g = 1.0, y1 = 0.0, y2 = 0.0;
        void set (double fs, double hz, double bw) noexcept
        {
            const double r = std::exp (-pi * std::max (10.0, bw) / fs);
            const double w = 2.0 * pi * std::clamp (hz, 20.0, 0.45 * fs) / fs;
            a1 = 2.0 * r * std::cos (w); a2 = -r * r; g = 1.0 - a1 - a2;
        }
        void clear() noexcept { y1 = y2 = 0.0; }
        inline double tick (double x) noexcept
        {
            const double y = g * x + a1 * y1 + a2 * y2;
            y2 = y1; y1 = y;
            return y;
        }
    };

    /** A band-limited sawtooth step (PolyBLEP). */
    inline double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
}
