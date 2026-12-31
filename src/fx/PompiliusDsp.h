#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

/*  Pompilius' sound (64-bit throughout): a chambered nautilus. Its shell is a row of rooms wound into a spiral, each larger than
    the last by the same ratio, about 4 to 3. This is a room of that shape: the sound enters the smallest chamber and winds
    outward, and every chamber answers after its own time. The small ones ring as notes, a fixed interval apart; the large
    ones are echoes.

    The parts:

      the chambers   Up to 32 in a row. Each is a delay with some of itself fed back, set between two crossings that lose
                     nothing (a normalised lattice section): what does not stay in a chamber goes on to the next, so the row
                     as a whole neither swells nor colours what passes. A chamber longer than two seconds is not grown.
      the liquid     A real one floats by the liquid in its chambers, which a thin tube slowly draws out or lets back. Here it
                     fills the row from the outermost in: a chamber with liquid in it is darker and shorter-lived. It moves as
                     slowly as the tube lets it.
      the depth      Pressure draws the walls in: every chamber shortens, and the room tightens and rises in pitch. At 800 m, where
                     a real shell gives way, it implodes.
      the collapse   From the outside in each chamber is crushed to nothing, what rings in it rising as it goes; all of it falls
                     together, and there is nothing. Then the shell grows again, from the inside out.
      the winding    Each chamber's voice stands where the spiral has turned to, so the sound goes round as it goes out.

    Standard C++ only. Tested by group 280 (tests/PompiliusTests.inc). */

namespace tonkori::fx::pompilius
{
    static constexpr int most = 32, taps = 16, phases = 512;
    static constexpr double pi = 3.141592653589793238462643383279502884, longest = 2.0;          // longest: a chamber, seconds

    struct Controls
    {
        double ratio = 4.0 / 3.0;                   // each chamber beside the one before it
        double first = 0.0004;                      // the smallest one, seconds
        int chambers = 24;
        double ring = 3.0;                          // how long a chamber rings, seconds (to -60 dB); the small ones less long
        double pearl = 0.7;                         // how bright its walls are
        double liquid = 0.0, tube = 4.0;            // how full; how many seconds the tube takes from empty to full
        double depth = 0.0;                         // metres, 0 to 800
        double drift = 0.1;                         // how much it bobs
        double wind = 0.8;                          // how far round the sound goes
        double tilt = 0.0;                          // -1 only the small chambers, 1 only the large
        double hood = 0.0;                          // how far it draws into its shell while the sound goes on
        double room = 0.5, body = 1.0;              // the shell; the sound itself
        double crush = 0.5, grow = 2.0;             // how long a collapse takes, and the growing after it, seconds
    };

    struct State
    {
        std::array<double, most> level {}, size {}, full {}, there {};      // each chamber: what sounds in it (a mean amplitude), its length in seconds, its liquid, and how far it stands
        int chambers = 0;                           // how many there are now
        double liquid = 0.0, squeezed = 1.0, hood = 0.0;
        double collapse = 0.0;                      // 0 none, to 1: how far it has gone
        double grown = 1.0;                         // after one: how much of it stands again
        int implosions = 0;
    };

    //==============================================================================
    /** A sinc in a Kaiser window, for reading a delay between its samples: flat to 0.42 of the rate, and never more than what went in. */
    struct Between
    {
        std::vector<double> t;
        Between() : t ((size_t) ((phases + 1) * taps))
        {
            auto bessel = [] (double x) { double s = 1.0, a = 1.0; for (int k = 1; k < 40; ++k) { a *= (x / (2.0 * k)) * (x / (2.0 * k)); s += a; } return s; };
            const double beta = 7.4, under = 1.0 / bessel (beta), cut = 0.93;
            for (int p = 0; p <= phases; ++p)
            {
                const double f = (double) p / phases; double sum = 0.0; double* row = &t[(size_t) (p * taps)];
                for (int k = 0; k < taps; ++k)
                {
                    // the point asked for lies f after the 8th of them
                    const double x = (double) (k - (taps / 2 - 1)) - f, r = x / (taps / 2), w = std::abs (r) < 1.0 ? bessel (beta * std::sqrt (1.0 - r * r)) * under : 0.0, y = pi * cut * x;
                    row[k] = (std::abs (y) < 1.0e-9 ? 1.0 : std::sin (y) / y) * w; sum += row[k];
                }
                for (int k = 0; k < taps; ++k) row[k] /= sum;
            }
        }
    };

    //==============================================================================
    class Engine
    {
    public:
        /** `channels`: each has a shell of its own; the even ones wind one way, the odd ones the other. */
        void prepare (double r, int channels)
        {
            static const Between kernel; table = kernel.t.data(); rate = r; chans = std::max (1, std::min (32, channels));
            // (with many channels the largest chambers are shorter, so the memory stays within bounds)
            limit = chans <= 2 ? longest : std::max (0.25, longest * 4.0 / (double) (chans + 2)); shells.assign ((size_t) chans, {});
            for (auto& s : shells) for (int k = 0; k < most; ++k) { const double room_ = std::min (limit, 0.0052 * std::pow (1.435, k)); std::int64_t n = 64; while (n < (std::int64_t) (room_ * 1.08 * rate) + 64) n <<= 1; s.c[(size_t) k].ring.assign ((size_t) n, 0.0); }
            reset();
        }
        /** Nothing is wiped: what was there before is counted as never written. */
        void reset() noexcept
        {
            for (auto& s : shells) { for (auto& c : s.c) { c.clear (false); c.at = 0; } s.env = s.top = 0.0; }
            liquid = q.liquid; squeezed = squeeze (q.depth); fresh = true; bob = 0.0; hood = 0.0; collapse = 0.0; growth = 1.0; implosions = 0; crushed = false; for (auto& g : here) g = 0.0; pan.fill (0.0); gain0.fill (0.0); gain1.fill (0.0); count = 0; hoodTo = 0.0; wet = q.room; dry = q.body; seed = 0x506F6D70696C69ull; now = 0;
        }
        void set (const Controls& to) noexcept
        {
            q = to; q.ratio = std::max (1.05, std::min (1.6, q.ratio)); q.first = std::max (12.0 / rate, std::min (0.005, q.first)); q.chambers = std::max (1, std::min (most, q.chambers));
            if (fresh) { liquid = q.liquid; squeezed = squeeze (q.depth); wet = q.room; dry = q.body; }
            // pressed too deep, it gives way; and only once until it has come up again
            if (q.depth >= 799.0) { if (! crushed && ! fresh) implode(); crushed = true; } else if (q.depth < 700.0) crushed = false;
        }
        void implode() noexcept { if (collapse <= 0.0 && growth >= 1.0) { collapse = 1.0e-9; ++implosions; } }

        /** At most 32 samples at a time, in place. */
        void process (double* const* io, int ch, int len) noexcept
        {
            ch = std::min (ch, chans); plan (len); std::array<double, 32> x, tapped; std::array<std::array<double, 32>, 2> out;
            for (int pair = 0; pair < ch; pair += 2)
            {
                const int sides = std::min (2, ch - pair); for (auto& o : out) std::fill_n (o.begin(), len, 0.0); double loud = 0.0, top = 0.0;
                for (int side = 0; side < sides; ++side)
                {
                    auto& s = shells[(size_t) (pair + side)]; const double* in = io[pair + side]; for (int i = 0; i < len; ++i) { x[(size_t) i] = in[i]; const double a = std::abs (in[i]); s.env = a > s.env ? s.env + (a - s.env) * envUp : s.env * envDown; s.top = std::max (a, s.top * topDown); loud = std::max (loud, s.env); } top = std::max (top, s.top);
                    for (int k = 0; k < count; ++k)
                    {
                        chamber (s.c[(size_t) k], (size_t) k, x.data(), tapped.data(), len);
                        // where the spiral has turned to: the left channel's shell winds one way, the right one's the other
                        const double way = side == 0 ? 1.0 : -1.0, p0 = way * pan0[(size_t) k], p1 = way * pan[(size_t) k], left = std::sqrt (0.5 * (1.0 - p0)), right = std::sqrt (0.5 * (1.0 + p0)), leftStep = (std::sqrt (0.5 * (1.0 - p1)) - left) / len, rightStep = (std::sqrt (0.5 * (1.0 + p1)) - right) / len; const double g0 = gain0[(size_t) k], g1 = gain1[(size_t) k], step = (g1 - g0) / len;
                        if (sides == 1) for (int i = 0; i < len; ++i) out[0][(size_t) i] += tapped[(size_t) i] * (g0 + step * i);
                        else for (int i = 0; i < len; ++i) { const double v = tapped[(size_t) i] * (g0 + step * i); out[0][(size_t) i] += v * (left + leftStep * i); out[1][(size_t) i] += v * (right + rightStep * i); }
                    }
                }
                const double want = q.hood * std::min (1.0, loud * 12.0); if (pair == 0) hoodTo = want;
                // (falling together it is loud, the most at the very end, but never louder than the loudest that came in)
                if (held > 0.0 && top > 0.0) { const double bound = top * closing; for (int side = 0; side < sides; ++side) for (int i = 0; i < len; ++i) { double& v = out[(size_t) side][(size_t) i]; v += (bound * std::tanh (v / bound) - v) * held; } }
                for (int side = 0; side < sides; ++side) { double* to = io[pair + side]; for (int i = 0; i < len; ++i) to[i] = to[i] * (dry0 + (dry1 - dry0) * i / len) + out[(size_t) side][(size_t) i] * (wet0 + (wet1 - wet0) * i / len); }
            }
            now += len;
        }

        State state() const noexcept
        {
            State s; s.chambers = count; s.liquid = liquid; s.squeezed = squeezed; s.hood = hood; s.collapse = collapse; s.grown = growth; s.implosions = implosions;
            for (int k = 0; k < count; ++k) { double p = 0.0; for (auto& h : shells) p = std::max (p, h.c[(size_t) k].level); s.level[(size_t) k] = std::sqrt (p) * gain1[(size_t) k] * std::sqrt ((double) count); s.size[(size_t) k] = shells[0].c[(size_t) k].size / rate; s.full[(size_t) k] = fill[(size_t) k]; s.there[(size_t) k] = here[(size_t) k]; } return s;
        }

    private:
        struct Chamber
        {
            std::vector<double> ring; std::int64_t at = 0, age = 0; double low = 0.0, size = 0.0, going = 0.0, level = 0.0; bool born = false;        // born: made while the sound went on, so it is let in gently
            void clear (bool gently) noexcept { age = 0; low = size = going = level = 0.0; born = gently; }
        };
        struct Shell { std::array<Chamber, most> c; double env = 0.0, top = 0.0; };          // env: how loud what comes in is; top: the loudest it has been lately
        std::vector<Shell> shells; const double* table = nullptr; double rate = 48000.0, limit = longest; int chans = 2, count = 0; Controls q; bool fresh = true, crushed = false;
        double liquid = 0.0, squeezed = 1.0, bob = 0.0, hood = 0.0, hoodTo = 0.0, collapse = 0.0, growth = 1.0, wet = 0.5, dry = 1.0, wet0 = 0, wet1 = 0, dry0 = 0, dry1 = 0, envUp = 0.1, envDown = 0.999, topDown = 0.99999, held = 0.0, closing = 1.0; int implosions = 0; std::int64_t now = 0; std::uint64_t seed = 1;
        std::array<double, most> target {}, stays {}, goes {}, stay0 {}, go0 {}, soft {}, gain0 {}, gain1 {}, share {}, voice {}, pan {}, pan0 {}, here {}, fill {}; double slew = 0.1, fastest = 0.35, bornStep = 0.002;                     // how a chamber goes to its length: no faster than this many samples a sample

        static double squeeze (double depth) noexcept { return std::exp2 (-1.0 * std::pow (std::max (0.0, std::min (1.0, depth / 800.0)), 1.15)); }        // (an octave at the bottom)
        static double smooth (double a, double b, double x) noexcept { const double t = std::max (0.0, std::min (1.0, (x - a) / (b - a))); return t * t * (3.0 - 2.0 * t); }

        /** What each chamber is for the next few samples. */
        void plan (int len) noexcept
        {
            const double each = len / rate; auto to = [&] (double& v, double at, double tau) { v += (at - v) * (1.0 - std::exp (-each / tau)); if (std::abs (at - v) < 1.0e-12) v = at; };
            envUp = std::min (1.0, 400.0 / rate); envDown = std::exp (-9.0 / rate); topDown = std::exp (-0.35 / rate);
            { const double by = each / std::max (0.02, q.tube), d = q.liquid - liquid; liquid += std::max (-by, std::min (by, d)); } to (squeezed, squeeze (q.depth), 0.12); to (hood, hoodTo, hoodTo > hood ? 0.015 : 0.25); bob += each;
            if (collapse > 0.0) { collapse += each / std::max (0.05, q.crush); if (collapse >= 1.0) { collapse = 0.0; growth = 0.0; for (auto& s : shells) for (auto& c : s.c) c.clear (true); for (auto& g : here) g = 0.0; } }
            else if (growth < 1.0) growth = std::min (1.0, growth + each / std::max (0.05, q.grow));

            // how many there are: as many as are asked for and are not longer than they may be
            int n = 0; double d = q.first; while (n < q.chambers && d <= limit) { ++n; d *= q.ratio; } const int was = count; count = std::max (n, was); double all = 0.0; const double large = q.first * std::pow (q.ratio, std::max (0, n - 1));
            const double begun = smooth (0.0, 1.0, collapse); held = smooth (0.0, 0.15, collapse); closing = 0.35 + 0.65 * begun * begun; d = q.first; gain0 = gain1; for (int k = was; k < count; ++k) { gain0[(size_t) k] = 0.0; if (! fresh) for (auto& s : shells) s.c[(size_t) k].born = true; }
            for (int k = 0; k < count; ++k, d *= q.ratio)
            {
                const auto i = (size_t) k; const double place = n > 1 ? (double) std::min (k, n - 1) / (n - 1) : 0.0;
                // the liquid comes in from the outermost
                fill[i] = std::max (0.0, std::min (1.0, liquid * n - (n - 1 - std::min (k, n - 1))));
                double size_ = std::min (limit, d) * squeezed * (1.0 + 0.004 * q.drift * std::sin (2.0 * pi * bob * (0.11 + 0.017 * k) + 1.9 * k) + 0.006 * q.drift * std::sin (2.0 * pi * bob * 0.31)) * (1.0 - 0.10 * fill[i]);
                // a collapse: from the outside in they begin to give way, and all are crushed at one moment
                double crush = 1.0; if (collapse > 0.0) { const double from = 0.70 * (1.0 - place), t = std::max (0.0, std::min (1.0, (collapse - from) / (1.0 - from))); crush = 1.0 - std::pow (t, 1.7); }
                target[i] = std::max (10.0, size_ * crush * rate);
                // how much of itself it keeps: as its ring asks, the small ones for less long; liquid shortens it
                const double lasts = std::max (0.02, q.ring * std::pow (std::min (1.0, std::max (0.02, d / std::max (large, 0.05))), 0.22) * std::pow (0.12, fill[i])), kept = std::exp (-6.907755 * (target[i] / rate) / lasts), g = std::min (0.9995, collapse > 0.0 ? kept + (0.995 - kept) * smooth (0.0, 0.12, collapse) : kept); stay0[i] = stays[i]; go0[i] = goes[i]; if (fresh || k >= was) { stays[i] = stay0[i] = g; go0[i] = std::sqrt (1.0 - g * g); } else to (stays[i], g, 0.025); goes[i] = std::sqrt (std::max (0.0, 1.0 - stays[i] * stays[i]));
                const double hz = (900.0 * std::pow (24.0, q.pearl)) * std::pow (0.10, fill[i]) * (1.0 - 0.7 * hood), once = std::exp (-2.0 * pi * std::min (0.49, hz / rate));
                // (its high end goes at a rate in time, the same in every chamber however short; and never more in one round than a wall takes)
                const double lost = std::exp (-6.907755 * (target[i] / rate) / (lasts * (0.02 + 0.98 * std::pow (q.pearl, 1.6)) * (1.0 - 0.8 * fill[i]))), sq = std::min (0.999999999, lost * lost), far_ = std::cos (2.0 * pi * std::min (0.4, 5000.0 / rate)), b = (1.0 - sq * far_) / (1.0 - sq), pole = b - std::sqrt (std::max (0.0, b * b - 1.0)); { const double s = std::min (once, pole); if (fresh || k >= was) soft[i] = s; else to (soft[i], s, 0.025); }
                // its voice in the whole. (A note that is a chamber's own rings far louder in it than noise does: the two are brought nearer)
                const double w = std::pow (10.0, 1.1 * q.tilt * (2.0 * place - 1.0)) * std::pow ((1.0 - g) / (1.0 + g), 0.22); all += w * w;
                // the spiral: eighteen chambers a turn, as a real one has
                pan0[i] = pan[i]; to (pan[i], q.wind * std::sin (2.0 * pi * k / 18.0 + 0.35), fresh || k >= was ? 1.0e-9 : 0.05); if (fresh || k >= was) pan0[i] = pan[i];
                const double there = k < n ? smooth (0.0, 1.0, (1.5 * growth - place) * 2.0) : 0.0; to (here[i], growth >= 1.0 && k < n ? 1.0 : there, fresh ? 1.0e-9 : 0.06); share[i] = w; gain1[i] = here[i] * std::min (14.0, std::pow (std::max (1.0e-4, crush), -0.45));
            }
            while (count > n && here[(size_t) count - 1] < 1.0e-5) { auto& gone = here[(size_t) --count]; gone = 0.0; for (auto& s : shells) s.c[(size_t) count].clear (true); }
            const double whole = 1.0 / std::sqrt (std::max (1.0e-12, all)); for (int k = 0; k < count; ++k) { const auto i = (size_t) k; if (fresh || k >= was) voice[i] = share[i] * whole; else to (voice[i], share[i] * whole, 0.030); gain1[i] *= voice[i] * (1.0 + 1.6 * begun); }
            if (fresh) gain0 = gain1;
            // (the end of a collapse is cut off where it is loudest, in a millisecond or so)
            const double end = collapse > 0.0 ? 1.0 - smooth (0.992, 1.0, collapse) : 1.0; to (wet, q.room, 0.02); to (dry, q.body, 0.02); wet0 = wet1; dry0 = dry1; wet1 = wet * (1.0 - 0.94 * hood) * end; dry1 = dry; if (fresh) { wet0 = wet1; dry0 = dry1; }
            bornStep = 1.0 / (0.020 * rate); slew = 1.0 - std::exp (-1.0 / ((collapse > 0.0 ? 0.002 : 0.030) * rate)); fastest = collapse > 0.0 ? 12.0 : 0.35; fresh = false;
        }

        /** Four sums side by side, so the machine can do them together. */
        static double sum (const double* z, const double* c) noexcept { double s[4] {}; for (int j = 0; j < taps; j += 4) for (int m = 0; m < 4; ++m) s[m] += z[j + m] * c[j + m]; return (s[0] + s[1]) + (s[2] + s[3]); }

        /** One chamber: what comes to it, x, becomes what goes on to the next; `tapped` is what is heard inside. */
        void chamber (Chamber& c, size_t k, double* x, double* tapped, int len) noexcept
        {
            const double gFrom = stay0[k], hFrom = go0[k], gStep = (stays[k] - gFrom) / len, hStep = (goes[k] - hFrom) / len, a = soft[k], longestHere = (double) c.ring.size() - 60.0, to = std::max (9.0, std::min (longestHere, target[k] - a / (1.0 - a))); const auto mask = (std::int64_t) c.ring.size() - 1; double* ring = c.ring.data(); if (c.size <= 0.0) c.size = c.going = to; double size_ = c.size, going = c.going, low = c.low, p = c.level;
            // what goes round once more, what goes on, what is heard
            auto step = [&] (int i, double v) { const double g = gFrom + gStep * i, h = hFrom + hStep * i; low = v + (low - v) * a; double in = x[i]; ring[c.at & mask] = h * (c.born ? in * std::min (1.0, (double) c.age * bornStep) : in) + g * low; ++c.at; x[i] = h * low - g * in; tapped[i] = low; };
            // so many samples ago, between the samples: a row of weights, itself between two rows
            auto weights = [&] (double at, std::int64_t& whole, double* w) { whole = (std::int64_t) at; if (at < (double) whole) --whole; const double f = (at - (double) whole) * phases; const int row = (int) f; const double part = f - row; const double *r0 = table + row * taps, *r1 = r0 + taps; for (int j = 0; j < taps; ++j) w[j] = r0[j] + (r1[j] - r0[j]) * part; };
            auto gather = [&] (std::int64_t from, const double* w) { const std::int64_t old = c.at - c.age; if (from >= old && (from & mask) + taps <= mask + 1) return sum (ring + (from & mask), w); double s = 0.0; for (int j = 0; j < taps; ++j) if (from + j >= old) s += ring[(from + j) & mask] * w[j]; return s; };

            // its length moves so little in so short a time that the weights at both ends of it, and between them a straight line, are exact enough
            const double left = std::pow (1.0 - slew, len), after = to + (going - to) * left; double end = std::abs (to - size_) + std::abs (to - going) < 1.0e-9 ? to : to + ((size_ - to) + (going - to) * slew * len) * left; const double way = end - size_; std::int64_t w0 = 0, w1 = 0; double c0[taps], c1[taps];
            if (std::abs (way) < 0.02) { weights ((double) c.at - size_, w0, c0); if (way != 0.0) weights ((double) c.at - end, w1, c1); else w1 = w0; } else w1 = w0 - 1;
            if (w0 == w1)
            {
                const std::int64_t shift = w0 - (taps / 2 - 1) - c.at;
                if (way == 0.0) for (int i = 0; i < len; ++i) { const double v = gather (c.at + shift, c0); step (i, v); if (c.age <= mask) ++c.age; }
                else { const double each = 1.0 / len; for (int j = 0; j < taps; ++j) c1[j] = (c1[j] - c0[j]) * each; for (int i = 0; i < len; ++i) { const std::int64_t from = c.at + shift; const double v = gather (from, c0) + gather (from, c1) * i; step (i, v); if (c.age <= mask) ++c.age; } }
                size_ = end; going = end == to ? to : after;
            }
            else
                for (int i = 0; i < len; ++i)
                {
                    const double d = (to - going) * slew; going += std::max (-fastest, std::min (fastest, d)); size_ += (going - size_) * slew; size_ = std::max (9.0, std::min (longestHere, size_));
                    weights ((double) c.at - size_, w0, c0); const double v = gather (w0 - (taps / 2 - 1), c0); step (i, v); if (c.age <= mask) ++c.age;
                }
            if (std::abs (low) < 1.0e-30) low = 0.0;
            double e = 0.0; for (int i = 0; i < len; ++i) e += tapped[i] * tapped[i]; p += (e / len - p) * (1.0 - std::exp (-0.0008 * len));
            if (c.born && (double) c.age * bornStep >= 1.0) c.born = false;
            c.size = size_; c.going = going; c.low = low; c.level = p;
        }
    };
}
