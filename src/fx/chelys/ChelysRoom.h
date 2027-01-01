#pragma once

#include "ChelysBank.h"

/*  Where Chelys is played: four places that were never built, worked out from their walls, each heard by four pairs of microphones.

    The first reflections are the player's own image in each wall, and the images of those (Allen and Berkley, 1979), to the
    moment where they are too many to tell apart; each arrives from where it does, when it does, dulled by every wall it met. From
    there on a room is a matter of statistics: a field that is the same everywhere, dying away in each octave as the walls take
    it, as loud as the volume and the walls say it is. So a place is a dozen numbers, made once at the session's own rate. */

namespace tonkori::chelys
{
    struct Room
    {
        const char* name; double size[3], player[3];          // metres: across, deep, high
        double decay[8];                                       // seconds to fall by 60 dB, at 125 Hz and each octave up to 16 kHz
        double seconds;                                        // how much of it is kept
    };
    inline constexpr Room rooms[] {
        { "Scoring stage", { 18.2, 28.5, 11.8 }, { 9.1, 9.5, 0.75 }, { 2.55, 2.40, 2.28, 2.20, 2.05, 1.72, 1.15, 0.62 }, 3.2 },
        { "Chamber hall",  { 13.5, 24.0,  9.2 }, { 6.75, 5.5, 0.95 }, { 1.85, 1.75, 1.65, 1.60, 1.50, 1.28, 0.92, 0.50 }, 2.4 },
        { "Wood studio",   {  7.4,  9.6,  4.1 }, { 3.6, 3.4, 0.70 }, { 0.62, 0.52, 0.46, 0.44, 0.42, 0.38, 0.33, 0.26 }, 0.9 },
        { "Stone chapel",  { 11.0, 27.0, 14.5 }, { 5.5, 6.0, 0.90 }, { 4.30, 4.40, 4.20, 3.80, 3.20, 2.40, 1.45, 0.70 }, 5.2 } };
    constexpr int numRooms = (int) std::size (rooms);
    enum Microphones { closePair, tree, widePair, farPair };

    class RoomMaker
    {
    public:
        static std::shared_ptr<const HallTaps> make (int which, double rate, int block)
        {
            auto h = std::make_shared<HallTaps>(); h->block = block; h->big = 16 * block;
            const auto sound = hear (which, rate);
            for (size_t m = 0; m < 4; ++m)
            {
                for (size_t p = 0; p < 4; ++p) { const auto& x = sound[m][p]; h->length = std::max (h->length, (int) x.size()); h->early[m][p] = Taps (x.data(), std::min ((int) x.size(), 2 * h->big), block); }
                // (the late part: see HallTaps::late. Each side's own, with the other's share of the energy as well)
                for (size_t o = 0; o < 2; ++o)
                {
                    auto x = sound[m][3 * o]; const auto& other = sound[m][o == 0 ? 2 : 1]; double a = 0.0, b = 0.0;
                    for (size_t i = (size_t) (2 * h->big); i < x.size(); ++i) { a += x[i] * x[i]; b += other[i] * other[i]; }
                    const double g = a > 0.0 ? std::sqrt ((a + b) / a) : 1.0; for (double& v : x) v *= g;
                    if ((int) x.size() > 2 * h->big) h->late[m][o] = Taps (x.data(), (int) x.size(), h->big, 2 * h->big);
                }
            }
            return h;
        }

        using Sound = std::vector<double>;
        /** What each microphone's two sides hear of an impulse on each side of the player: left to left, left to right, right to left, right to right. */
        static std::array<std::array<Sound, 4>, 4> hear (int which, double rate)
        {
            const Room& r = rooms[std::clamp (which, 0, numRooms - 1)]; const int length = (int) (r.seconds * rate);
            const double volume = r.size[0] * r.size[1] * r.size[2], walls = 2.0 * (r.size[0] * r.size[1] + r.size[1] * r.size[2] + r.size[0] * r.size[2]);
            double back[8]; for (int k = 0; k < 8; ++k) back[k] = std::exp (-0.5 * 0.161 * volume / (walls * r.decay[k]));      // what a wall gives back (Eyring)
            const int mixed = (int) (std::min (0.085, 0.0021 * std::sqrt (volume) + 0.012) * rate);
            std::array<std::array<Sound, 4>, 4> out; Chance chance; chance.s = 0xC4E1A5B0D9F27361ull ^ ((std::uint64_t) (which + 1) * 0x9E3779B97F4A7C15ull);
            for (int m = 0; m < 4; ++m)
            {
                double at[2][3], way[2][3]; const bool directed = place (r, m, at, way); double power = 0.0;
                for (int side = 0; side < 2; ++side)
                    for (int from = 0; from < 2; ++from)
                    {
                        const double source[3] { r.player[0] + (from == 0 ? -0.42 : 0.42), r.player[1], r.player[2] };
                        out[(size_t) m][(size_t) (2 * from + side)] = one (r, source, at[side], directed ? way[side] : nullptr, back, length, mixed, volume, rate, 11ull + (std::uint64_t) m, chance);
                    }
                for (int side = 0; side < 2; ++side) for (int i = 0; i < length; ++i) { const double v = out[(size_t) m][(size_t) side][(size_t) i] + out[(size_t) m][(size_t) (2 + side)][(size_t) i]; power += v * v; }
                const double even = 1.0 / std::sqrt (power / 2.0);                                                                // each pair as loud as the others, so that a fader says what it does
                for (auto& x : out[(size_t) m]) for (double& v : x) v *= even;
            }
            // time begins where the near pair first hears the player
            auto first = [] (const Sound& x) { double most = 0.0; for (double v : x) most = std::max (most, std::abs (v)); int i = 0; while (i < (int) x.size() && std::abs (x[(size_t) i]) <= 0.2 * most) ++i; return i; };
            const int lead = std::max (0, std::min (first (out[closePair][0]), first (out[closePair][3])) - (int) (0.0005 * rate));
            for (int m = 0; m < 4; ++m)
                for (auto& x : out[(size_t) m])
                {
                    x.erase (x.begin(), x.begin() + lead);
                    if (m == closePair) x.resize (std::min (x.size(), (size_t) (1.6 * rate)));       // (the rest of the near pair's is far below the others')
                    const int n = (int) x.size(), fade = (int) (0.15 * rate); for (int i = 0; i < fade; ++i) x[(size_t) (n - 1 - i)] *= 0.5 - 0.5 * std::cos (acoustics::pi * i / fade);
                    for (double& v : x) { if (std::abs (v) > 1.0e-7) break; v = 0.0; }               // (nothing until the sound has come this far)
                }
            return out;
        }

    private:
        /** Where a pair hangs. True when its two are turned to the player (cardioid), false when they hear all round. */
        static bool place (const Room& r, int m, double (&at)[2][3], double (&way)[2][3])
        {
            const double x = r.player[0], y = r.player[1], z = r.player[2], f = std::min (1.0, r.size[1] / 26.0), g = std::max (f, 0.6), w = r.size[0], d = r.size[1], h = r.size[2];
            double aside = 0.0, ahead = 0.0, high = 0.0;
            switch (m)
            {
                case closePair: aside = 0.33; ahead = 0.80; high = z + 0.55; break;
                case tree:      aside = 0.95 * g; ahead = 2.7 * g; high = std::min (3.0, h * 0.62); break;
                case widePair:  aside = 4.2 * f; ahead = 2.9 * f; high = std::min (3.2, h * 0.66); break;
                default:        aside = 2.4 * f; ahead = std::min (d - 0.9 - y, 11.5 * f); high = std::min (5.5, h * 0.72); break;
            }
            for (int s = 0; s < 2; ++s)
            {
                at[s][0] = x + (s == 0 ? -aside : aside); at[s][1] = y + ahead; at[s][2] = high;
                if (m == widePair) at[s][0] = s == 0 ? std::max (0.7, at[s][0]) : std::min (w - 0.7, at[s][0]);
                way[s][0] = s == 0 ? 0.25 : -0.25; way[s][1] = -0.9; way[s][2] = -0.3;
            }
            return m == closePair;
        }

        static Sound one (const Room& r, const double* s, const double* mic, const double* way, const double* back, int length, int mixed, double volume, double rate, std::uint64_t seed, Chance& chance)
        {
            Sound out ((size_t) length, 0.0);

            // ---- the images, an octave at a time
            const int size = acoustics::nextPow2 (2 * (mixed + 16)), half = size / 2; std::array<std::vector<double>, 8> octave; for (auto& o : octave) o.assign ((size_t) size, 0.0);
            Chance uneven; uneven.s = seed * 0x9E3779B97F4A7C15ull; constexpr double speed = 343.0;
            int reach[3]; for (int i = 0; i < 3; ++i) reach[i] = (int) std::ceil (speed * mixed / rate / (2.0 * r.size[i])) + 1;
            for (int a = -reach[0]; a <= reach[0]; ++a) for (int b = -reach[1]; b <= reach[1]; ++b) for (int c = -reach[2]; c <= reach[2]; ++c)
                for (int q = 0; q < 8; ++q)
                {
                    const int u = q & 1, v = q >> 1 & 1, w = q >> 2 & 1;
                    const double dx = (1 - 2 * u) * s[0] + 2.0 * a * r.size[0] - mic[0], dy = (1 - 2 * v) * s[1] + 2.0 * b * r.size[1] - mic[1], dz = (1 - 2 * w) * s[2] + 2.0 * c * r.size[2] - mic[2];
                    const double away = std::sqrt (dx * dx + dy * dy + dz * dz); const int met = std::abs (2 * a - u) + std::abs (2 * b - v) + std::abs (2 * c - w);
                    const double rough = met == 0 ? 0.0 : (uneven.unit() - 0.5) * std::min (0.6, 0.09 * met), t = (away + rough) / speed * rate;    // (no wall is a perfect mirror)
                    if (t >= mixed || t < 1.0) continue;
                    // the instrument sends its high notes forward and up; the near microphones hear best what they are turned to
                    const double forward = (-dy * (1 - 2 * v) * 0.92 - dz * (1 - 2 * w) * 0.39) / std::max (away, 1.0e-6);
                    const double turned = way != nullptr ? 0.5 + 0.5 * (way[0] * dx + way[1] * dy + way[2] * dz) / std::max (away, 1.0e-6) : 1.0;
                    double lost[8]; for (int k = 0; k < 8; ++k) lost[k] = std::max (0.25, 1.0 - 0.06 * std::max (0, k - 1) * (1.0 - forward)) * turned * std::pow (back[k], met) / std::max (away, 0.3);
                    const int i0 = (int) t; const double f = t - i0;
                    for (int j = -7; j < 9; ++j)
                    {
                        const int n = i0 + j; if (n < 0) continue; const double x = j - f;
                        const double tap = (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (acoustics::pi * x) / (acoustics::pi * x)) * (0.5 + 0.5 * std::cos (acoustics::pi * x / 8.5));
                        for (size_t k = 0; k < 8; ++k) octave[k][(size_t) n] += lost[k] * tap;
                    }
                }
            static constexpr double dull[8] { 0.0, 0.0, 0.0, -0.3, -1.2, -2.6, -4.6, -7.0 };      // dB: what the further pairs lose of the top
            {
                Fft fft (size); std::vector<cd> sum ((size_t) half + 1), bins ((size_t) half + 1); std::vector<double> x ((size_t) size);
                for (size_t k = 0; k < 8; ++k)
                {
                    for (int n = 0; n < size; ++n) octave[k][(size_t) n] *= n < mixed * 0.8 ? 1.0 : clamp (1.0 - (n - mixed * 0.8) / (mixed * 0.2), 0.0, 1.0);
                    fft.forward (octave[k].data(), bins.data());
                    for (int i = 0; i <= half; ++i) sum[(size_t) i] += bins[(size_t) i] * (share ((int) k, i * rate / size) * (way != nullptr ? 1.0 : toGain (dull[k])));
                }
                fft.inverse (sum.data(), x.data());
                // (a filter with no delay of its own answers a little before, too: what falls before time began is let go)
                for (int n = 0; n < std::min (length, half); ++n) out[(size_t) n] += x[(size_t) n];
            }

            // ---- and the field: noise, a fiftieth of a second at a time, each octave as loud as it is by then
            const int frame = acoustics::nextPow2 ((int) (0.021 * rate)), step = frame / 2; Fft fft (frame); std::vector<cd> bins ((size_t) step + 1); std::vector<double> x ((size_t) frame), tail ((size_t) (length + 2 * frame), 0.0), noise (tail.size());
            for (double& v : noise) v = chance.normal();
            std::array<std::vector<double>, 8> part; for (size_t k = 0; k < 8; ++k) { part[k].resize ((size_t) step + 1); for (int i = 0; i <= step; ++i) part[k][(size_t) i] = share ((int) k, i * rate / frame); }
            for (int at = -step; at < length; at += step)
            {
                double g[8]; const double now = std::max (0.0, at + 0.5 * frame) / rate;
                for (int k = 0; k < 8; ++k)
                    g[k] = std::exp (-6.908 * now / r.decay[k]) * std::sqrt (312.0 * 13.8 / (volume * rate)) * (way != nullptr ? 0.5 : toGain (dull[k])) * (1.0 - 0.03 * std::max (0, k - 1));
                for (int i = 0; i < frame; ++i) x[(size_t) i] = noise[(size_t) (at + step + i)] * std::sin (acoustics::pi * (i + 0.5) / frame);
                fft.forward (x.data(), bins.data());
                for (int i = 0; i <= step; ++i) { double v = 0.0; for (size_t k = 0; k < 8; ++k) v += part[k][(size_t) i] * g[k]; bins[(size_t) i] *= v; }
                fft.inverse (bins.data(), x.data());
                for (int i = 0; i < frame; ++i) tail[(size_t) (at + step + i)] += x[(size_t) i] * std::sin (acoustics::pi * (i + 0.5) / frame);
            }
            for (int n = 0; n < length; ++n) out[(size_t) n] += tail[(size_t) (n + step)] / (1.0 + std::exp (-(n - mixed * 0.72) / (mixed * 0.09)));
            return out;
        }
        /** An octave's share of a frequency: all of them together are one. */
        static double share (int k, double hz)
        {
            const double l = std::log2 (std::max (hz, 1.0) / 125.0);
            auto raw = [l] (int q) { const double lo = q > 0 ? clamp (l - (q - 1), 0.0, 1.0) : 1.0, hi = q < 7 ? clamp ((q + 1) - l, 0.0, 1.0) : 1.0, a = std::sin (lo * acoustics::pi / 2.0), b = std::sin (hi * acoustics::pi / 2.0); return a * a * b * b; };
            double all = 0.0; for (int q = 0; q < 8; ++q) all += raw (q);
            return raw (k) / all;
        }
    };
}
