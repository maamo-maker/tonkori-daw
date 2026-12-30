#pragma once
/*  Nomos: the waves. 120 wavetables in ten families, each a formula in two directions: phase (along one cycle, 0 to 1)
    and frame (through the table, 0 to 1). Nothing is stored, so any of them can be asked for at once on the audio
    thread, and a memory key can change wave between two notes. Standard C++ doubles, no JUCE. All original shapes.

    A wave that was imported (a WAV of 2,048-sample cycles, as wavetable synthesizers write them) is a UserWave. */

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tonkori::fx::nomos
{
    inline constexpr double tau = 6.283185307179586476925286766559;

    inline std::uint64_t mix (std::uint64_t x) noexcept
    {
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }
    inline std::uint64_t hash (std::uint64_t a, std::uint64_t b, std::uint64_t c = 0, std::uint64_t d = 0) noexcept { return mix (mix (mix (mix (a) ^ b) ^ c) ^ d); }
    /** 0 to 1 (1 not included). */
    inline double unit (std::uint64_t h) noexcept { return (double) (h >> 11) * 0x1.0p-53; }
    inline double wrap01 (double p) noexcept { p -= std::floor (p); return p >= 1.0 ? 0.0 : p; }

    /** An imported table: `frames` cycles of `points` values, -1 to 1. */
    struct UserWave
    {
        static constexpr int points = 512, maxFrames = 128;
        std::string name;
        int frames = 0;
        std::vector<double> data;           // frames * points

        double at (double frame, double phase) const noexcept
        {
            if (frames <= 0) return 0.0;
            const double f = std::clamp (frame, 0.0, 1.0) * (frames - 1), x = wrap01 (phase) * points;
            const int f0 = std::min ((int) f, frames - 1), f1 = std::min (f0 + 1, frames - 1), i = (int) x % points, j = (i + 1) % points;
            const double a = f - f0, b = x - std::floor (x);
            auto v = [&] (int fr, int k) { return data[(size_t) fr * points + (size_t) k]; };
            return (v (f0, i) * (1 - b) + v (f0, j) * b) * (1 - a) + (v (f1, i) * (1 - b) + v (f1, j) * b) * a;
        }
    };

    inline constexpr int wavesPerFamily = 12;
    inline constexpr const char* waveFamilies[] = { "Classic", "Partials", "Folded", "Bent", "Carried", "Voiced", "Steps", "Terrain", "Arches", "Tides" };
    inline constexpr int numWaveFamilies = 10, numWaves = numWaveFamilies * wavesPerFamily;

    inline constexpr const char* waveNames[numWaves] = {
        "Sine to Triangle", "Triangle to Saw", "Saw to Square", "Square to Needle", "Rise to Fall", "Half Moon", "Full Moon", "Plateau", "Shark Fin", "Leaning Sine", "Two Summits", "Slow Exponential",
        "All of Them", "Only Odd", "Only Even", "Primes", "Fibonacci", "Octaves", "Fifths", "One Harmonic Rising", "Two Harmonics Crossing", "Comb", "Bright Drawbars", "Missing Fundamental",
        "Fold One", "Fold Twice", "Fold with a Lean", "Folded Triangle", "Folded Third", "Folded Fifth", "Origami", "Pleats", "Crease", "Paper Boat", "Fan", "Lantern",
        "Early Peak", "Late Peak", "Knee", "Sync Two", "Sync Three", "Sync Five", "Slipping Sync", "Squeezed", "Resonant Sweep", "Bow", "Whip", "Hinge",
        "One to One", "One to Two", "One to Three", "Two to One", "Three to Two", "Two to Five", "Feedback", "Bell", "Glass", "Growl", "Slow Carrier", "Crossed Carriers",
        "Ah", "Ee", "Oh", "Ah to Ee", "Oh to Ah", "Low Hum", "Whistle", "Throat", "Two Mouths", "Breathing", "Nasal", "Yawn",
        "Three Steps", "Four Steps", "Five Steps", "Six Steps", "Seven Steps", "Eight Steps", "Nine Steps", "Twelve Steps", "Thirteen Steps", "Sixteen Steps", "Stairs Up", "Stairs Down",
        "Low Hills", "Rolling", "Foothills", "Ridge Line", "Badlands", "Dunes", "Escarpment", "Karst", "Glacier", "Moraine", "Fjord", "Archipelago",
        "Arch", "Valley", "Long Rise", "Long Fall", "Question and Answer", "Three Sighs", "Climbing Arcs", "Falling Terraces", "Pendulum", "Narrowing", "Leap and Descend", "Spiral",
        "Fundy", "Twice a Day", "Once a Day", "Mixed Tide", "Spring to Neap", "Double High Water", "River Bore", "Estuary", "Swell", "Storm Surge", "Seiche", "Slack Water" };

    //==============================================================================
    namespace shape
    {
        inline double lerp (double a, double b, double x) noexcept { return a + (b - a) * x; }
        inline double sine (double p) noexcept { return std::sin (tau * p); }
        inline double tri (double p) noexcept { p = wrap01 (p + 0.25); return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
        inline double saw (double p) noexcept { return 2.0 * wrap01 (p) - 1.0; }
        inline double pulse (double p, double w) noexcept { return wrap01 (p) < w ? 1.0 : -1.0; }
        inline double smooth (double x) noexcept { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

        inline double classic (int v, double f, double p) noexcept
        {
            switch (v)
            {
                case 0:  return lerp (sine (p), tri (p), f);
                case 1:  return lerp (tri (p), saw (p + 0.5), f);
                case 2:  return lerp (saw (p + 0.5), pulse (p, 0.5), f);
                case 3:  return pulse (p, lerp (0.5, 0.0625, f));
                case 4:  return lerp (saw (p), -saw (p), f);
                case 5:  return lerp (sine (p), std::max (0.0, sine (p)) * 2.0 - 1.0, f);
                case 6:  return lerp (sine (p), std::abs (sine (p * 0.5)) * 2.0 - 1.0, f);
                case 7:  return std::clamp (tri (p) * lerp (1.0, 6.0, f), -1.0, 1.0);
                case 8:  { const double k = lerp (1.0, 9.0, f); return p < 0.5 ? 1.0 - 2.0 * std::pow (1.0 - 2.0 * p, k) : 1.0 - 2.0 * (1.0 - std::pow (1.0 - (2.0 * p - 1.0), k)); }
                case 9:  { const double c = lerp (0.5, 0.06, f), q = p < c ? 0.5 * p / c : 0.5 + 0.5 * (p - c) / (1.0 - c); return -std::cos (tau * q); }
                case 10: return lerp (-std::cos (tau * p), -std::cos (tau * 2.0 * p) * (0.7 + 0.3 * sine (p)), f);
                default: return 2.0 * (std::exp (lerp (0.2, 5.0, f) * p) - 1.0) / (std::exp (lerp (0.2, 5.0, f)) - 1.0) - 1.0;
            }
        }

        inline double partials (int v, double f, double p) noexcept
        {
            static constexpr int primes[] { 2, 3, 5, 7, 11, 13 }, fib[] { 1, 2, 3, 5, 8, 13 };
            double s = 0.0;
            auto h = [&] (int n, double a, double ph = 0.0) { s += a * std::sin (tau * (n * p + ph)); };
            const double many = 1.0 + f * 11.0;              // how many are in; the last one fades in
            auto in = [&] (int k) { return std::clamp (many - k, 0.0, 1.0); };
            switch (v)
            {
                case 0:  for (int n = 1; n <= 12; ++n) h (n, in (n - 1) / n); break;
                case 1:  for (int n = 0; n < 12; ++n) h (2 * n + 1, in (n) / (2 * n + 1)); break;
                case 2:  for (int n = 0; n < 12; ++n) h (n == 0 ? 1 : 2 * n, in (n) / (n + 1)); break;
                case 3:  h (1, 1.0); for (int k = 0; k < 6; ++k) h (primes[k], in (2 * k + 1) / (1.0 + 0.6 * k)); break;
                case 4:  for (int k = 0; k < 6; ++k) h (fib[k], in (2 * k) / (1.0 + 0.45 * k)); break;
                case 5:  for (int k = 0; k < 4; ++k) h (1 << k, in (3 * k) / (1.0 + 0.5 * k)); break;
                case 6:  h (1, 1.0); h (3, in (3) * 0.8); h (9, in (8) * 0.5); break;
                case 7:  { const double c = 1.0 + f * 12.0; h (1, 0.6); for (int n = 1; n <= 14; ++n) h (n, std::exp (-2.4 * (n - c) * (n - c))); break; }
                case 8:  h (2, 1.0 - f); h (7, f); h (3, 0.5 * f); h (5, 0.5 * (1.0 - f)); h (1, 0.4); break;
                case 9:  for (int n = 1; n <= 10; ++n) h (n, 0.5 + 0.5 * std::cos (tau * n * (0.12 + 0.3 * f)), 0.1 * n); break;
                case 10: h (1, 1.0); h (3, 0.7); h (2, 0.8 * (1.0 - f)); h (4, 0.6 * f); h (6, 0.5 * f); h (8, 0.4 * f); break;
                default: for (int n = 2; n <= 8; ++n) h (n, (n <= 2.0 + f * 6.0 ? 1.0 : 0.0) / std::sqrt ((double) n), 0.07 * n); h (1, 0.15 * (1.0 - f)); break;
            }
            return s;
        }

        inline double folded (int v, double f, double p) noexcept
        {
            const double a = lerp (0.25, 1.75, f);
            switch (v)
            {
                case 0:  return std::sin (0.5 * tau * a * 0.5 * sine (p) * 2.0);
                case 1:  return std::sin (tau * a * sine (p));
                case 2:  return std::sin (0.5 * tau * a * (sine (p) + 0.35));
                case 3:  return std::sin (0.5 * tau * a * tri (p));
                case 4:  return std::sin (0.5 * tau * a * (0.7 * sine (p) + 0.3 * sine (3.0 * p)));
                case 5:  return std::sin (0.5 * tau * a * (0.75 * sine (p) + 0.25 * sine (5.0 * p)));
                case 6:  return tri (0.5 * a * sine (p) + 0.25 * a * sine (2.0 * p));
                case 7:  return tri (lerp (0.25, 2.0, f) * tri (p));
                case 8:  { const double x = sine (p) * (1.0 + 2.0 * f); return x > 1.0 ? 2.0 - x : (x < -1.0 ? -2.0 - x : x); }
                case 9:  return std::sin (0.5 * tau * a * std::abs (tri (p)) ) * (p < 0.5 ? 1.0 : 0.6);
                case 10: return std::sin (tau * p + tau * 0.4 * a * sine (2.0 * p));
                default: return std::cos (0.5 * tau * a * (1.0 + sine (p)) * 0.5);
            }
        }

        inline double bent (int v, double f, double p) noexcept
        {
            auto sync = [&] (double ratio) { const double w = 1.0 - smooth ((p - 0.85) / 0.15); return std::sin (tau * p * ratio) * w; };
            switch (v)
            {
                case 0:  return -std::cos (tau * std::pow (p, lerp (1.0, 0.25, f)));
                case 1:  return -std::cos (tau * std::pow (p, lerp (1.0, 4.0, f)));
                case 2:  { const double k = lerp (0.5, 0.08, f), q = p < k ? 0.5 * p / k : 0.5 + 0.5 * (p - k) / (1.0 - k); return sine (q); }
                case 3:  return sync (lerp (1.0, 2.0, f));
                case 4:  return sync (lerp (1.0, 3.0, f));
                case 5:  return sync (lerp (2.0, 5.0, f));
                case 6:  return sync (lerp (1.5, 8.0, f * f));
                case 7:  { const double q = 0.5 + 0.5 * std::copysign (std::pow (std::abs (2.0 * p - 1.0), lerp (1.0, 5.0, f)), 2.0 * p - 1.0); return sine (q); }
                case 8:  return (1.0 - p) * std::cos (tau * p * std::floor (lerp (1.0, 9.0, f))) ;
                case 9:  return std::sin (0.5 * tau * p) * (1.0 - f) * 2.0 - (1.0 - f) + f * sine (2.0 * p) * std::sin (0.5 * tau * p);
                case 10: return std::exp (-lerp (0.5, 5.0, f) * p) * std::cos (tau * (p * 3.0 + f)) ;
                default: { const double c = lerp (0.1, 0.9, f); return p < c ? lerp (-1.0, 1.0, p / c) : lerp (1.0, -1.0, std::sqrt ((p - c) / (1.0 - c))); }
            }
        }

        inline double carried (int v, double f, double p) noexcept
        {
            const double i = 4.5 * f;
            auto fm = [&] (double c, double m, double k) { return std::sin (tau * c * p + k * std::sin (tau * m * p)); };
            switch (v)
            {
                case 0:  return fm (1, 1, i);
                case 1:  return fm (1, 2, i);
                case 2:  return fm (1, 3, i);
                case 3:  return fm (2, 1, i);
                case 4:  return fm (3, 2, i);
                case 5:  return fm (2, 5, i);
                case 6:  { double y = 0.0; for (int k = 0; k < 5; ++k) y = std::sin (tau * p + 1.4 * f * y); return y; }
                case 7:  return 0.6 * fm (1, 3, i) * (1.0 - 0.6 * p) + 0.4 * fm (2, 7, i * 0.5) * (1.0 - p);
                case 8:  return fm (3, 7, i * 0.6) * (0.4 + 0.6 * (1.0 - p));
                case 9:  return std::sin (tau * p + i * std::sin (tau * p + i * 0.5 * std::sin (tau * 2.0 * p)));
                case 10: return 0.7 * sine (p) + 0.3 * fm (4, 1, i);
                default: return 0.5 * fm (1, 2, i) + 0.5 * fm (3, 1, 4.5 - i);
            }
        }

        inline double voiced (int v, double f, double p) noexcept
        {
            // a mouth is a few resonances ringing after each puff of the voice
            auto ring = [&] (double hz, double decay) { return std::exp (-decay * p) * std::sin (tau * hz * p); };
            const double fade = 1.0 - smooth ((p - 0.9) / 0.1);
            switch (v)
            {
                case 0:  return fade * (ring (4.0 + 2.0 * f, 3.0) + 0.6 * ring (7.0 + f, 4.0));
                case 1:  return fade * (ring (2.0 + f, 2.0) + 0.6 * ring (12.0 - 2.0 * f, 4.0));
                case 2:  return fade * (ring (3.0 - f, 2.5) + 0.5 * ring (5.0 - f, 3.0));
                case 3:  return fade * (ring (lerp (5.0, 2.0, f), 2.6) + 0.6 * ring (lerp (7.0, 13.0, f), 4.0));
                case 4:  return fade * (ring (lerp (3.0, 5.0, f), 2.6) + 0.5 * ring (lerp (4.0, 8.0, f), 3.4));
                case 5:  return fade * (ring (1.5 + 0.5 * f, 1.2) + 0.2 * ring (6.0, 5.0));
                case 6:  return 0.7 * sine (p) + 0.5 * std::sin (tau * p * std::floor (6.0 + 7.0 * f));
                case 7:  { const double n = 6.0 + 6.0 * f, a = n - std::floor (n); return 0.45 * sine (p) + (1.0 - a) * std::sin (tau * p * std::floor (n)) * 0.6 + a * std::sin (tau * p * (std::floor (n) + 1.0)) * 0.6; }
                case 8:  return fade * (ring (3.0, 2.0) * (1.0 - f) + ring (8.0, 2.0) * f + 0.4 * sine (p));
                case 9:  return sine (p) * (0.4 + 0.6 * std::abs (std::sin (0.5 * tau * (p + f)))) + 0.2 * std::sin (tau * p * 9.0) * f;
                case 10: return fade * (ring (2.0, 2.2) - 0.7 * ring (3.0 + 2.0 * f, 2.2) + 0.5 * ring (10.0, 4.0));
                default: { const double q = std::pow (p, lerp (0.5, 2.0, f)); return -std::cos (tau * q) * (0.6 + 0.4 * std::sin (0.5 * tau * p)); }
            }
        }

        inline double stepped (int v, double f, double p) noexcept
        {
            static constexpr int counts[] { 3, 4, 5, 6, 7, 8, 9, 12, 13, 16 };
            if (v < 10)
            {
                // five sets of heights through the table, each step gliding from one set to the next as the frame turns
                const int n = counts[v], k = std::min (n - 1, (int) (p * n));
                const double x = f * 4.0; const int a = std::min (3, (int) x);
                auto h = [&] (int set) { return 2.0 * unit (hash (0x57E9, (std::uint64_t) v, (std::uint64_t) set, (std::uint64_t) k)) - 1.0; };
                return lerp (h (a), h (a + 1), smooth (x - a));
            }
            const int n = 2 + (int) std::floor (f * 14.0);
            const double s = 2.0 * std::floor (p * n) / std::max (1, n - 1) - 1.0;
            return v == 10 ? s : -s;
        }

        /** Smooth noise that meets itself at the cycle's end; the frame is its second direction. */
        inline double ground (std::uint64_t seed, int n, double f, double p) noexcept
        {
            const double x = p * n, y = f * 3.0;
            const int i = (int) x % n, j = std::min (2, (int) y);
            auto g = [&] (int a, int b) { return 2.0 * unit (hash (seed, (std::uint64_t) n, (std::uint64_t) (a % n), (std::uint64_t) b)) - 1.0; };
            const double u = smooth (x - std::floor (x)), w = smooth (y - j);
            return lerp (lerp (g (i, j), g (i + 1, j), u), lerp (g (i, j + 1), g (i + 1, j + 1), u), w);
        }

        inline double terrain (int v, double f, double p) noexcept
        {
            const auto s = (std::uint64_t) (0x7E44 + v);
            switch (v)
            {
                case 0:  return ground (s, 3, f, p);
                case 1:  return ground (s, 4, f, p) + 0.3 * ground (s, 8, f, p);
                case 2:  return ground (s, 5, f, p) + 0.45 * ground (s, 10, f, p) + 0.2 * ground (s, 20, f, p);
                case 3:  return 1.0 - 2.0 * std::abs (ground (s, 5, f, p) + 0.4 * ground (s, 11, f, p));
                case 4:  { const double g = ground (s, 6, f, p) + 0.5 * ground (s, 13, f, p); return std::round (g * 3.0) / 3.0; }
                case 5:  { const double x = wrap01 (p * 3.0); return (x < 0.75 ? x / 0.75 : (1.0 - x) / 0.25) * (0.6 + 0.4 * ground (s, 3, f, p)) * 2.0 - 1.0; }
                case 6:  return std::tanh (3.0 * ground (s, 3, f, p)) + 0.15 * ground (s, 14, f, p);
                case 7:  { const double g = ground (s, 9, f, p); return g > 0.2 ? 1.0 - 0.2 * p : -0.6 + 0.3 * ground (s, 4, f, p); }
                case 8:  return -std::pow (p, 0.7) * 1.6 + 0.8 + 0.3 * ground (s, 6, f, p);
                case 9:  return 0.7 * ground (s, 4, f, p) + 0.6 * std::max (0.0, ground (s, 12, f, p));
                case 10: { const double g = ground (s, 4, f, p); return std::copysign (std::pow (std::abs (g), 0.4), g); }
                default: return std::max (-0.4, ground (s, 8, f, p)) * 1.4 - 0.4;
            }
        }

        inline double arches (int v, double f, double p) noexcept
        {
            auto arc = [] (double x) { return std::sin (0.5 * tau * std::clamp (x, 0.0, 1.0)); };
            switch (v)
            {
                case 0:  { const double c = lerp (0.25, 0.8, f); return 2.0 * (p < c ? smooth (p / c) : smooth ((1.0 - p) / (1.0 - c))) - 1.0; }
                case 1:  { const double c = lerp (0.25, 0.8, f); return 1.0 - 2.0 * (p < c ? smooth (p / c) : smooth ((1.0 - p) / (1.0 - c))); }
                case 2:  return 2.0 * std::pow (p, lerp (0.5, 2.2, f)) - 1.0;
                case 3:  return 1.0 - 2.0 * std::pow (p, lerp (0.5, 2.2, f));
                case 4:  { const double a = lerp (0.2, 1.0, f); return p < 0.5 ? -0.6 + 1.6 * smooth (p * 2.0) * a : -0.6 + 1.6 * a * (1.0 - smooth (p * 2.0 - 1.0)) - 0.4 * (p * 2.0 - 1.0); }
                case 5:  { const double x = wrap01 (p * 3.0), k = std::floor (p * 3.0); return 1.0 - 0.45 * k - lerp (0.6, 1.1, f) * smooth (x); }
                case 6:  { const int n = 2 + (int) (f * 4.0); const double x = wrap01 (p * n), k = std::floor (p * n); return -1.0 + 1.3 * k / n + 0.7 * arc (x); }
                case 7:  { const int n = 3 + (int) (f * 5.0); const double x = wrap01 (p * n), k = std::floor (p * n); return 1.0 - 1.6 * k / n - 0.4 * smooth (x * 2.0 - 1.0); }
                case 8:  return std::cos (tau * p * (2.0 + std::floor (f * 5.0)));
                case 9:  return (1.0 - p) * std::cos (tau * p * (3.0 + std::floor (f * 5.0)));
                case 10: { const double c = lerp (0.06, 0.4, f); return p < c ? -1.0 + 2.0 * smooth (p / c) : 1.0 - 2.0 * (p - c) / (1.0 - c); }
                default: return -1.0 + 1.2 * p + 0.8 * (0.3 + 0.7 * p) * std::sin (tau * p * (2.0 + std::floor (f * 4.0)));
            }
        }

        /** Two days of tide: the moon's pull twice a day (4 cycles here), the sun's, and the once-a-day parts (2). */
        inline double tides (int v, double f, double p) noexcept
        {
            auto c = [&] (double n, double a, double ph = 0.0) { return a * std::cos (tau * (n * p - ph)); };
            const double age = f * 0.5;            // where the sun's tide is against the moon's: springs to neaps
            switch (v)
            {
                case 0:  return c (4, 1.0) + c (4, 0.16, age) + c (4, 0.2, 2.0 * age) + c (2, 0.08);
                case 1:  return c (4, 1.0) + c (4, 0.46, age) + c (2, 0.12);
                case 2:  return c (2, 1.0) + c (2, 0.8, age) + c (4, 0.12);
                case 3:  return c (4, 0.6) + c (4, 0.25, age) + c (2, 0.6, 0.1 + 0.3 * f);
                case 4:  return c (4, 1.0 - 0.7 * f) + c (2, 0.2) + c (1, 0.15);
                case 5:  return c (4, 1.0) + c (8, 0.25 + 0.5 * f, 0.5);
                case 6:  { const double x = wrap01 (p * 4.0), r = lerp (0.4, 0.06, f); return x < r ? -1.0 + 2.0 * smooth (x / r) : 1.0 - 2.0 * std::pow ((x - r) / (1.0 - r), 0.7); }
                case 7:  { const double x = wrap01 (p * 2.0), r = lerp (0.5, 0.2, f); return x < r ? -std::cos (0.5 * tau * x / r) : std::cos (0.5 * tau * (x - r) / (1.0 - r)); }
                case 8:  { double s = 0.0; for (int n = 5; n <= 9; ++n) s += c (n, 1.0 / (1.0 + std::abs (n - 7.0)), f * n * 0.37); return s; }
                case 9:  return c (4, 0.6) + 1.2 * std::exp (-60.0 * (p - lerp (0.2, 0.8, f)) * (p - lerp (0.2, 0.8, f)));
                case 10: return std::cos (tau * p * 2.0) * (1.0 - f) + f * std::cos (tau * p * 5.0) * std::exp (-2.0 * p) + 0.3 * c (1, 1.0);
                default: { const double s = c (4, 1.0); return std::copysign (std::pow (std::abs (s), lerp (1.0, 0.25, f)), s); }
            }
        }
    }

    inline double rawWave (int index, double f, double p) noexcept
    {
        const int v = index % wavesPerFamily;
        switch (index / wavesPerFamily)
        {
            case 0:  return shape::classic (v, f, p);
            case 1:  return shape::partials (v, f, p);
            case 2:  return shape::folded (v, f, p);
            case 3:  return shape::bent (v, f, p);
            case 4:  return shape::carried (v, f, p);
            case 5:  return shape::voiced (v, f, p);
            case 6:  return shape::stepped (v, f, p);
            case 7:  return shape::terrain (v, f, p);
            case 8:  return shape::arches (v, f, p);
            default: return shape::tides (v, f, p);
        }
    }

    /** Each wave's reach at 17 places through its table, so that every one fills the note range. Made once. */
    struct WaveReach
    {
        static constexpr int places = 17;
        std::array<std::array<double, places>, numWaves> middle {}, half {};
        WaveReach() noexcept
        {
            for (int w = 0; w < numWaves; ++w)
                for (int k = 0; k < places; ++k)
                {
                    double lo = 1e9, hi = -1e9;
                    for (int i = 0; i < 128; ++i) { const double y = rawWave (w, (double) k / (places - 1), i / 128.0); lo = std::min (lo, y); hi = std::max (hi, y); }
                    middle[(size_t) w][(size_t) k] = 0.5 * (lo + hi); half[(size_t) w][(size_t) k] = std::max (0.05, 0.5 * (hi - lo));
                }
        }
        static const WaveReach& get() { static const WaveReach r; return r; }
    };

    /** A factory wave's height, -1 to 1: frame 0 to 1 through the table, phase 0 to 1 along the cycle. */
    inline double waveAt (int index, double frame, double phase) noexcept
    {
        index = std::clamp (index, 0, numWaves - 1);
        const double f = std::clamp (frame, 0.0, 1.0), p = wrap01 (phase), x = f * (WaveReach::places - 1);
        const auto& r = WaveReach::get();
        const int a = std::min (WaveReach::places - 2, (int) x); const double t = x - a;
        const auto& m = r.middle[(size_t) index]; const auto& h = r.half[(size_t) index];
        return std::clamp ((rawWave (index, f, p) - shape::lerp (m[(size_t) a], m[(size_t) a + 1], t)) / shape::lerp (h[(size_t) a], h[(size_t) a + 1], t), -1.0, 1.0);
    }
}
