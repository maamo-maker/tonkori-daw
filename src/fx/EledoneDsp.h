#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "PompiliusDsp.h"          // Between: reading a delay between its samples

/*  Eledone's sound (64-bit throughout): an octopus. Most of its nerve cells are in its arms, not in its brain, and each arm can
    act by itself. Here a sound is shared out among eight arms, by pitch or by hit, and each does its own thing with its share.

    The parts:

      the shares     By pitch: eight bands, whose sum is the sound with only its phase turned (eighth-order Linkwitz-Riley crossings,
                     the later ones' phase made good in the earlier bands). By hit: each hit goes to another arm, and to that
                     arm alone: the third one round from the last, which makes one loop through all eight.
      an arm         Holds its share at a level, a place, a pitch and a delay of its own.
      the will       What the arms do unasked. As in the animal most stirrings begin at the centre (84 of 100), and about a quarter
                     of those go out into the arms beside.
      the touch      A hit in one arm runs through the ring of nerves to the others, and each it reaches lets its own share be heard
                     again. The odds are those measured in the ring: 80, 33 and 13 of 100 for the next arm, the one after, and
                     the ones beyond; the delays 17 thousandths to the ring and 24 from arm to arm, stretched as far as asked.
      the cords      Each arm moves the third one round from it, and that one the third from it: one loop through all eight.
      the grip       An arm catches the beginning of a hit and holds it, going round and round, while the others go on.

    The arms sit in a ring in the order of their places, from the left to the right and round behind: that is what "the next arm" and
    "the third one round" go by, so what runs from arm to arm goes round where one sees and hears it.

    Nothing is fed back, so nothing can run away. With every arm where the sound lies, and nothing asked, what leaves is what
    came in, to the bit. No latency.

    Standard C++ only. Tested by group 281 (tests/EledoneTests.inc). */

namespace tonkori::fx::eledone
{
    static constexpr int arms = 8, grid = 32;
    static constexpr double pi = 3.141592653589793238462643383279502884;

    struct Controls
    {
        int share = 0;                              // 0 by pitch, 1 by hit
        double low = 150.0, high = 6000.0;          // the top of the first arm's band and the bottom of the last one's
        double reach = 1.0;                         // how far the arms go from where the sound lies
        double will = 0.0, stirs = 1.0;             // how much they do unasked, and how many times a second
        int moves = 1;                              // 0 their places, 1 their levels too, 2 their pitches too
        double touch = 0.0, run = 0.024;            // how far a hit spreads; from one arm to the next, seconds
        double cords = 0.0;
        double grip = 0.0, hold = 1.0, morsel = 0.12;       // how often an arm catches a hit, how long it holds it, and how much of it (seconds)
        std::array<double, arms> level {}, place {}, pitch {}, delay {};       // decibels (-60: off), -1 left to 1 right, semitones, seconds
    };

    struct State
    {
        std::array<double, arms> level {}, place {}, gain {}, pitch {}, grip {};        // what sounds in each arm (a mean amplitude); where it is; how loud it is held; how full its grip is
        std::array<int, arms> sparks {};            // how many times each has been set off
        std::array<int, arms> hits {};              // how many hits each has had
        int touched = -1;                           // the arm of the last hit
        int hitCount = 0;
    };

    inline double smooth (double a, double b, double x) noexcept { const double t = std::max (0.0, std::min (1.0, (x - a) / (b - a))); return t * t * (3.0 - 2.0 * t); }

    //==============================================================================
    class Engine
    {
    public:
        void prepare (double r, int channels)
        {
            rate = r; ch = std::max (1, channels); size.length = (std::int64_t) std::ceil (3.3 * r) + 64; whole.length = (std::int64_t) std::ceil (8.0 * r) + 64; base_.assign ((size_t) (0.06 * r) + 64, 0.0); range_.assign ((size_t) (0.16 * r) + 256, 0.0); bite = (int) std::ceil (0.52 * r) + 64;
            pairs.assign ((size_t) ((ch + 1) / 2), {});
            for (int p = 0; p < (int) pairs.size(); ++p)
            {
                auto& q = pairs[(size_t) p]; q.sides = std::min (2, ch - 2 * p);
                for (int s = 0; s < q.sides; ++s) { q.all[(size_t) s].assign ((size_t) (whole.length + pad), 0.0); for (auto& a : q.arm) { a.memory[(size_t) s].assign ((size_t) (size.length + pad), 0.0); a.held[(size_t) s].assign ((size_t) bite, 0.0); } }
            }
            const auto fall = [r] (double seconds) { return 1.0 - std::exp (-1.0 / (seconds * r)); };
            fastUp = fall (0.0007); fastDown = fall (0.030); slowUp = fall (0.045); slowDown = fall (0.140); meanBy = fall (0.030);
            reset();
        }

        void reset()
        {
            now = 0; born = 0; size.here = whole.here = 0; fresh = true; seed = 0x9E3779B97F4A7C15ull; apart = 0.0; mode = 0.0; holder = 0; gathering = 0; best = -1; bestScore = 0.0; quietFor = 0; nextStir = -1.0; hitCount = 0; touched = -1; events.fill ({});
            for (auto& q : pairs) { for (auto& s : q.split) s = {}; for (auto& a : q.arm) { a.voice = {}; a.grains.fill ({}); a.catchIt = {}; } }
            for (auto& a : one) { const auto keep = a.want; a = {}; a.want = keep; }
            all = {};
        }

        void set (const Controls& c)
        {
            to = c; to.share = std::max (0, std::min (1, c.share)); to.low = std::max (30.0, std::min (0.2 * rate, c.low)); to.high = std::max (to.low * 2.0, std::min (0.42 * rate, c.high));
            to.run = std::max (0.002, std::min (0.5, c.run)); to.morsel = std::max (0.012, std::min (0.5, c.morsel)); to.hold = std::max (0.03, std::min (30.0, c.hold)); to.stirs = std::max (0.01, std::min (30.0, c.stirs));
        }
        /** A touch by hand on one arm: it speaks, and the touch runs on. */
        void poke (int arm) { if (arm >= 0 && arm < arms) poked = arm; }

        void process (double* const* io, int channels, int n)
        {
            channels = std::min (channels, ch);
            for (int at = 0; at < n;)
            {
                const int into = (int) (now % grid), len = std::min (grid - into, n - at);
                if (into == 0) plan();
                piece (io, channels, at, len); at += len; now += len; size.here += len; if (size.here >= size.length) size.here -= size.length; whole.here += len; if (whole.here >= whole.length) whole.here -= whole.length;
            }
        }

        State state() const
        {
            State s; for (size_t k = 0; k < arms; ++k) { const auto& a = one[k]; s.level[k] = a.mean; s.place[k] = a.place; s.gain[k] = a.gain; s.pitch[k] = a.pitch; s.grip[k] = a.full; s.sparks[k] = a.sparks; s.hits[k] = a.hits; }
            s.touched = touched; s.hitCount = hitCount; return s;
        }
        /** Where the seven crossings are now, for the window and the tests. */
        double crossing (int k) const { return edge * std::exp (step * k); }

    private:
        static constexpr int pad = 16;
        struct Ring { std::int64_t length = 1, here = 0; };
        using Between = pompilius::Between;

        /** One pass of a filter that keeps its state whole while it is moved (trapezoidal), for several channels side by side. */
        template <int N> struct Pass { std::array<double, (size_t) N> a {}, b {}; };
        /** What a crossing is made of: a Butterworth filter of the fourth order, twice over. These are its two halves' dampings. */
        static constexpr double dampA = 1.8477590650225735, dampB = 0.7653668647301796;
        struct Split { Pass<2> first; std::array<Pass<2>, 3> down, up; std::array<Pass<2 * arms>, 2> turn; };

        using Row = std::array<std::array<double, 2 * arms>, grid>;           // sample by sample: each arm's left and right, side by side
        struct Voice { double at = 0.0, was = 0.0; int fade = 0, over = 1, with = -1; bool set = false; double alone = 0.0; int join = 0, joins = 1; };        // how far behind it reads; the place it leaves, while it changes over; whom it reads with, and where it was before it joined them
        struct Grain { bool on = false; bool whole = false; double at = 0.0; int age = 0, len = 0; double by = 1.0, loud = 0.0; };
        /** Between two samples, by a sinc of sixteen: its weights, once for both sides; `whole_` is the sample they start at. */
        struct Weights { std::array<double, pompilius::taps> w; std::int64_t from = 0; bool plain = false; };
        /** How one voice reads, sample by sample: worked out once for all arms that go together. */
        struct Track { std::array<Weights, grid> to, from; std::array<double, grid> share; };
        struct Catch { bool on = false; int age = 0, len = 0, join = 0, lasts = 0; };
        struct Hand { std::array<std::vector<double>, 2> memory, held; Voice voice; std::array<Grain, 3> grains {}; Catch catchIt; };
        struct Pair { int sides = 2; std::array<Split, arms - 1> split {}; std::array<Hand, arms> arm; std::array<std::vector<double>, 2> all; };
        struct Move { bool on = false; double t = 0.0, lasts = 1.0, place = 0.0, level = 0.0, pitch = 0.0; };
        struct Heard { double fast = 0.0, slow = 0.0; bool open = true; };
        /** What all channels of an arm share. */
        struct One
        {
            double level = 0.0, place = 0.0, pitch = 0.0, gain = 1.0, full = 0.0, mean = 0.0, own = 1.0;      // smoothed, as they are now
            double steadyPlace = 0.0, steadyLevel = 0.0, steadyPitch = 0.0;
            std::array<double, 4> mix { 1, 0, 0, 1 }, stepBy {};                                              // left from left and right, right from left and right; and by how much each moves a sample
            double ownBy = 0.0, ratio = 1.0; int delay = 0; double want = 0.0;
            std::array<Move, 6> moves {}; Heard heard; std::int64_t mark = -1, last = -1000000; double weight = 0.0; int sparks = 0, hits = 0;
        };
        enum class What { none, spark, flinch, stir, grab };
        struct Event { What what = What::none; std::int64_t at = 0; int arm = 0, hops = 0; double much = 0.0, way = 1.0; std::int64_t from = 0; int len = 0; };

        Controls to; std::vector<Pair> pairs; std::array<One, arms> one; Heard all; std::array<Event, 96> events {};
        double rate = 48000.0, fastUp = 1, fastDown = 1, slowUp = 1, slowDown = 1, meanBy = 1, apart = 0.0, apartBy = 0.0, mode = 0.0, modeBy = 0.0, edge = 150.0, step = 0.5, nextStir = -1.0, bestScore = 0.0, reachNow = 1.0; std::int64_t now = 0, born = 0, first = 0, quietFor = 0; Ring size, whole; std::vector<double> base_, range_; int bite = 1, ch = 2, holder = 0, gathering = 0, best = -1, hitCount = 0, touched = -1, poked = -1; bool fresh = true; std::uint64_t seed = 1;
        std::array<int, arms> lead {}, sits { 0, 1, 2, 3, 4, 5, 6, 7 }, seat { 0, 1, 2, 3, 4, 5, 6, 7 };       // sits: who is in each seat of the ring; seat: where each arm is
         std::array<Track, arms> track; std::array<double, arms - 1> g {}, dA {}, dB {}; std::array<double, arms> tilt {};
        std::array<std::array<std::array<double, grid>, 2>, arms> bands {}; Row row {}; std::array<std::array<double, grid>, arms> turned {};

        double chance() { std::uint64_t z = (seed += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return (double) ((z ^ (z >> 31)) >> 11) * (1.0 / 9007199254740992.0); }
        void tell (Event e) { for (auto& q : events) if (q.what == What::none) { q = e; return; } }
        static const Between& between() { static const Between b; return b; }

        //------------------------------------------------------------------ reading what was
        /** The slot of a sample in a ring, without a division: it is never farther from now than the ring is long. */
        size_t slot (const Ring& r, std::int64_t at) const noexcept { auto i = r.here + (at - now); if (i < 0) i += r.length; else if (i >= r.length) i -= r.length; return (size_t) i; }
        double read (const std::vector<double>& m, const Ring& r, std::int64_t at) const noexcept { return at < born || at >= now + grid || now - at >= r.length - grid ? 0.0 : m[slot (r, at)]; }
        static void weigh (double at, Weights& o) noexcept
        {
            const auto whole_ = (std::int64_t) std::floor (at); const double part = at - (double) whole_; if ((o.plain = part < 1.0e-9)) { o.from = whole_; return; }
            const double f = part * pompilius::phases; const int p = std::min (pompilius::phases - 1, (int) f); const double in = f - p; const double *a = &between().t[(size_t) (p * pompilius::taps)], *b = a + pompilius::taps; o.from = whole_ - (pompilius::taps / 2 - 1); for (int k = 0; k < pompilius::taps; ++k) o.w[(size_t) k] = a[k] + (b[k] - a[k]) * in;
        }
        double read (const std::vector<double>& m, const Ring& r, const Weights& o) const noexcept
        {
            if (o.plain) return read (m, r, o.from);
            double sum = 0.0;
            if (o.from < born || now - o.from >= r.length - grid) { for (int k = 0; k < pompilius::taps; ++k) sum += o.w[(size_t) k] * read (m, r, o.from + k); return sum; }
            const double* x = &m[slot (r, o.from)]; for (int k = 0; k < pompilius::taps; ++k) sum += o.w[(size_t) k] * x[k]; return sum;
        }
        void write (std::vector<double>& m, const Ring& r, std::int64_t at, double v) const noexcept { const auto i = slot (r, at); m[i] = v; if (i < (size_t) pad) m[i + (size_t) r.length] = v; }

        //------------------------------------------------------------------ once every 32 samples: what each arm is to do
        void plan()
        {
            const double dt = grid / rate; const auto near = [dt] (double v, double t, double seconds) { const double k = 1.0 - std::exp (-dt / seconds), n = v + (t - v) * k; return std::abs (t - n) < 1.0e-9 ? t : n; };
            // the crossings
            const double lo = std::log (to.low), wide = std::log (to.high / to.low) / (arms - 2); if (fresh) { edge = to.low; step = wide; } else { edge = std::exp (near (std::log (edge), lo, 0.030)); step = near (step, wide, 0.030); }
            for (int k = 0; k < arms - 1; ++k) { const double f = std::min (0.46 * rate, crossing (k)); const auto i = (size_t) k; g[i] = std::tan (pi * f / rate); dA[i] = 1.0 / (1.0 + g[i] * (dampA + g[i])); dB[i] = 1.0 / (1.0 + g[i] * (dampB + g[i])); }
            reachNow = fresh ? to.reach : near (reachNow, to.reach, 0.020);
            for (int k = 0; k < arms; ++k) tilt[(size_t) k] = std::exp (0.28 * step * k);
            { const double m = to.share == 1 ? 1.0 : 0.0; if (fresh) { mode = m; modeBy = 0.0; } else { const double q = near (mode, m, 0.020); modeBy = (q - mode) / grid; } }

            // how they sit: in the order of the places asked for
            for (int k = 0; k < arms; ++k) sits[(size_t) k] = k;
            std::stable_sort (sits.begin(), sits.end(), [&] (int a, int b) { return to.place[(size_t) a] < to.place[(size_t) b]; }); for (int k = 0; k < arms; ++k) seat[(size_t) sits[(size_t) k]] = k;

            // what falls due now
            for (auto& e : events) if (e.what != What::none && e.at < now + grid) { const auto q = e; e.what = What::none; act (q); }
            if (poked >= 0) { const int k = poked; poked = -1; auto& a = one[(size_t) k]; if (a.mark < now - (std::int64_t) (2.0 * rate) || a.mark < 0) a.mark = std::max (born, now - (std::int64_t) (to.morsel * rate)); spark (k, 1.0); hit (k, now, true); }
            // the will: a stirring now and then
            if (to.will > 0.0 && to.reach > 0.0)
            {
                if (nextStir < 0.0) nextStir = -std::log (1.0 - chance()) / to.stirs * 0.5;
                nextStir -= dt; if (nextStir < 0.0) { nextStir = -std::log (1.0 - 0.999 * chance()) / to.stirs; const bool centre = chance() < 0.84; const int k = std::min (arms - 1, (int) (chance() * arms)); const double way = chance() < 0.5 ? -1.0 : 1.0, much = to.will * (centre ? 0.55 + 0.25 * chance() : 0.80 + 0.20 * chance()); move (k, much, way, loopHops());
                    if (centre && chance() < 0.26) for (int side : { -1, 1 }) for (int far_ = 1; far_ <= 2; ++far_) tell ({ What::stir, now + (std::int64_t) ((0.7 + far_) * to.run * rate), round (k, side * far_), 0, much * (far_ == 1 ? 0.8 : 0.5), way, 0, 0 }); }
            }
            else nextStir = -1.0;

            // each arm: where it is asked to be, and where it moves to by itself
            bool any = to.grip > 0.0 && reachNow > 0.0;
            for (int k = 0; k < arms; ++k)
            {
                auto& a = one[(size_t) k]; const auto i = (size_t) k; double mp = 0.0, ml = 0.0, ms = 0.0; const double r_ = reachNow;
                for (auto& m : a.moves) if (m.on && r_ > 0.0) { const double u = m.t / m.lasts; if (u >= 1.0) { m.on = false; continue; } const double s = std::sin (pi * u), w = s * s; mp += m.place * w; ml += m.level * w; ms += m.pitch * w; m.t += dt; any = true; }
                const double r = reachNow, p = std::max (-1.0, std::min (1.0, to.place[i])), l = std::max (-60.0, std::min (24.0, to.level[i])), s = to.pitch[i];
                if (fresh) { a.steadyPlace = p; a.steadyLevel = l; a.steadyPitch = s; } else { a.steadyPlace = near (a.steadyPlace, p, 0.025); a.steadyLevel = near (a.steadyLevel, l, 0.020); a.steadyPitch = near (a.steadyPitch, s, 0.030); }
                a.place = std::max (-1.0, std::min (1.0, r * (a.steadyPlace + mp))); a.level = r * (a.steadyLevel + ml); a.pitch = r * (a.steadyPitch + ms);
                const double shut = a.steadyLevel > -59.5 ? 1.0 : smooth (-60.0, -59.5, a.steadyLevel), loud = std::pow (10.0, a.level / 20.0) * (1.0 - r * (1.0 - shut)); a.gain = loud;
                a.ratio = std::abs (a.pitch) < 0.0005 ? 1.0 : std::exp2 (a.pitch / 12.0); a.delay = (int) std::llround (std::max (0.0, std::min (2.0, to.delay[i])) * r * rate);
                any = any || a.place != 0.0 || a.level != 0.0 || a.ratio != 1.0 || a.delay != 0;
                // what the left and the right give to each side: a mono sound goes from one to the other at the same loudness, a wide one closes as it goes
                const double at = (a.place + 1.0) * pi * 0.25, cl = a.place == 0.0 ? 1.0 : std::cos (at) * 1.4142135623730951, cr = a.place == 0.0 ? 1.0 : std::sin (at) * 1.4142135623730951, w = 1.0 - std::abs (a.place); const std::array<double, 4> want { 0.5 * (cl + w) * loud, 0.5 * (cl - w) * loud, 0.5 * (cr - w) * loud, 0.5 * (cr + w) * loud };
                for (size_t q = 0; q < 4; ++q) { if (fresh) { a.mix[q] = want[q]; a.stepBy[q] = 0.0; } else a.stepBy[q] = (want[q] - a.mix[q]) / grid; }
                // its own share is let go of while its grip is full
                const bool holds = pairs[0].arm[i].catchIt.on; const double own = fresh ? 1.0 : near (a.own, holds ? 0.0 : 1.0, 0.003); a.ownBy = (own - a.own) / grid; a.full = 1.0 - a.own;
                if (fresh || (mode == 0.0 && modeBy == 0.0)) a.weight = k == holder ? 1.0 : 0.0;
            }
            // (arms at one pitch and one delay read as one: what lies between two of their bands stays whole)
            for (int k = 0; k < arms; ++k) { int with = k; for (int j = 0; j < k && with == k; ++j) if (one[(size_t) j].ratio == one[(size_t) k].ratio && one[(size_t) j].delay == one[(size_t) k].delay && one[(size_t) k].ratio != 1.0) with = j; lead[(size_t) k] = with; }
            quietFor = any ? 0 : quietFor + grid; const double aim = any || quietFor < (std::int64_t) (0.05 * rate) ? 1.0 : 0.0; if (fresh) { apart = any ? 1.0 : 0.0; apartBy = 0.0; if (! any) quietFor = (std::int64_t) rate; } else { double q = apart + std::max (-dt / 0.030, std::min (dt / 0.010, aim - apart)); apartBy = (q - apart) / grid; }
            fresh = false;
        }

        /** The arm so many seats round from this one. */
        int round (int k, int by) const noexcept { return sits[(size_t) (((seat[(size_t) k] + by) % arms + arms) % arms)]; }
        int loopHops() const { return to.cords > 0.0 ? arms - 1 : 0; }
        /** An arm makes a movement by itself, and the cords pass it on. */
        void move (int k, double much, double way, int hops)
        {
            auto& a = one[(size_t) k]; if (much < 0.01) return;
            for (auto& m : a.moves) if (! m.on)
            {
                m = { true, 0.0, 0.10 + 0.9 * chance() / std::sqrt (std::max (1.0, to.stirs)), 0, 0, 0 }; m.place = way * much * (0.5 + 0.5 * chance()) * (std::abs (a.steadyPlace) > 0.5 && way * a.steadyPlace > 0 ? -1.4 : 1.0);
                if (to.moves >= 1) m.level = much * (chance() < 0.65 ? -14.0 * chance() : 5.0 * chance());
                if (to.moves >= 2) m.pitch = way * much * (chance() < 0.7 ? 0.6 * chance() : 5.0 * chance());
                break;
            }
            if (hops > 0 && to.cords > 0.0) tell ({ What::flinch, now + (std::int64_t) (1.5 * to.run * rate), round (k, 3), hops - 1, much * (0.35 + 0.60 * to.cords) * (hops == arms - 1 ? to.cords : 1.0), -way, 0, 0 });
        }
        /** An arm lets its share be heard again, from the beginning of its last hit. */
        void spark (int k, double loud)
        {
            auto& a = one[(size_t) k]; if (now - a.last < (std::int64_t) (0.020 * rate)) return;
            a.last = now; ++a.sparks; if (a.mark < 0) return;                 // (it is reached, though it has nothing to say yet)
            const auto start = std::max (born, a.mark); const bool hits_ = mode > 0.5; if (now - start > (std::int64_t) ((hits_ ? 7.4 : 2.8) * rate)) return; const double by = a.ratio; int len = (int) (to.morsel * rate); if (by > 1.0) len = std::min (len, (int) ((double) (now - start - 40) / (by - 1.0))); if (len < (int) (0.008 * rate)) return;
            for (auto& q : pairs) for (auto& s : q.arm[(size_t) k].grains) if (! s.on) { s = { true, hits_, (double) start, 0, len, by, loud }; break; }
        }
        /** A hit: which arm it came to, and what follows from it. */
        void hit (int k, std::int64_t at, bool byHand)
        {
            touched = k; ++hitCount; ++one[(size_t) k].hits; if (to.reach <= 0.0) return;
            if (to.touch > 0.0 || byHand)
            {
                static constexpr std::array<double, 5> odds { 1.0, 0.80, 0.33, 0.13, 0.13 }; const double t = std::max (0.02, byHand ? std::max (0.5, to.touch) : to.touch), power = t >= 1.0 ? 0.0 : (1.0 - t) / t, loud = std::min (0.8, 1.2 * t) * to.reach;
                for (int far_ = 1; far_ <= 4; ++far_) for (int side : { 1, -1 }) { if (far_ == 4 && side < 0) continue; if (chance() < std::pow (odds[(size_t) far_], power)) tell ({ What::spark, at + (std::int64_t) ((17.0 / 24.0 + far_) * to.run * rate), round (k, side * far_), 0, loud * std::pow (0.80, far_ - 1), 1.0, 0, 0 }); }
            }
            if (to.cords > 0.0 && ! byHand) tell ({ What::flinch, at + (std::int64_t) (std::max (0.017, 0.7 * to.run) * rate), round (k, 3), arms - 2, 0.9 * to.cords, one[(size_t) k].steadyPlace >= 0.0 ? -1.0 : 1.0, 0, 0 });
            if (to.grip > 0.0) for (int j = 0; j < arms; ++j) { const bool its = j == k; if ((! its && mode > 0.5) || pairs[0].arm[(size_t) j].catchIt.on) continue; if (chance() < (its ? to.grip : to.grip * to.grip * 0.7)) { const int len = (int) (to.morsel * rate); const auto from = one[(size_t) j].mark; tell ({ What::grab, from + len + grid, j, 0, 1.0, 1.0, from, len }); } }
        }
        void act (const Event& e)
        {
            if (e.what == What::spark) spark (e.arm, e.much);
            else if (e.what == What::flinch || e.what == What::stir) move (e.arm, e.much, e.way, e.what == What::stir ? 0 : e.hops);
            else if (e.what == What::grab)
            {
                const int join = std::min (e.len / 3, (int) (0.012 * rate)), len = std::min (e.len, bite - 64 - join); const auto from = e.from - join;
                for (auto& q : pairs) { auto& h = q.arm[(size_t) e.arm]; for (int s = 0; s < q.sides; ++s) for (int i = 0; i < len + join; ++i) h.held[(size_t) s][(size_t) i] = read (h.memory[(size_t) s], size, from + i); h.catchIt = { true, (int) std::max ((std::int64_t) 0, now - (e.from + len)), len, join, std::max (len / 2, (int) (to.hold * rate)) }; }       // (it goes round from where its end was: so it stays in time)
            }
        }

        //------------------------------------------------------------------ the sound
        void piece (double* const* io, int channels, int at, int len)
        {
            // ---- 1. the shares
            if (mode != 0.0 || modeBy != 0.0) turns (io, channels, at, len);
            for (int p = 0; p < (int) pairs.size() && 2 * p < channels; ++p)
            {
                auto& q = pairs[(size_t) p]; const int sides = std::min (q.sides, channels - 2 * p);
                for (int s = 0; s < sides; ++s) { const double* in = io[2 * p + s] + at; for (int i = 0; i < len; ++i) write (q.all[(size_t) s], whole, now + i, in[i]); }
                part (q, io, 2 * p, sides, at, len);
                for (int s = 0; s < sides; ++s)
                {
                    const double* in = io[2 * p + s] + at;
                    for (int k = 0; k < arms; ++k)
                    {
                        auto& b = bands[(size_t) k][(size_t) s]; const auto l = (size_t) (2 * k + s); for (int i = 0; i < len; ++i) b[(size_t) i] = row[(size_t) i][l];
                        if (mode != 0.0 || modeBy != 0.0) for (int i = 0; i < len; ++i) { const double w = mode + modeBy * i; b[(size_t) i] = b[(size_t) i] * (1.0 - w) + in[i] * turned[(size_t) k][(size_t) i] * w; }
                        auto& m = q.arm[(size_t) k].memory[(size_t) s]; for (int i = 0; i < len; ++i) write (m, size, now + i, b[(size_t) i]);
                    }
                }
                if (p == 0) listen (len, sides); else for (int k = 0; k < arms; ++k) for (int s = 0; s < sides; ++s) for (int i = 0; i < len; ++i) { auto& h = one[(size_t) k].heard; const double v = std::abs (bands[(size_t) k][(size_t) s][(size_t) i]); if (v > h.fast) h.fast += (v - h.fast) * fastUp; }
                render (q, io, 2 * p, sides, at, len);
            }
            for (auto& a : one) { for (size_t m = 0; m < 4; ++m) a.mix[m] += a.stepBy[m] * len; a.own += a.ownBy * len; }
            apart += apartBy * len; mode += modeBy * len;
        }

        template <int N> static inline void pass (Pass<N>& f, int lanes, const double* x, double g, double damp, double d, double* lo, double* hi) noexcept
        {
            for (int l = 0; l < lanes; ++l) { const auto i = (size_t) l; const double h = (x[l] - (damp + g) * f.a[i] - f.b[i]) * d, v = g * h, band = v + f.a[i], w = g * band, low = w + f.b[i]; f.a[i] = band + v; f.b[i] = low + w; lo[l] = low; hi[l] = h; }
        }
        /** The eight bands, into `row`. */
        void part (Pair& q, double* const* io, int c, int sides, int at, int len) noexcept
        {
            for (int i = 0; i < len; ++i) { row[(size_t) i][2 * arms - 2] = io[c][at + i]; row[(size_t) i][2 * arms - 1] = sides > 1 ? io[c + 1][at + i] : 0.0; }
            for (int k = 0; k < arms - 1; ++k)
            {
                auto& f = q.split[(size_t) k]; const double gg = g[(size_t) k], da = dA[(size_t) k], db = dB[(size_t) k];
                for (int i = 0; i < len; ++i)
                {
                    double* x = row[(size_t) i].data(); double *rest = x + 2 * arms - 2, *mine = x + 2 * k; double lo[2], hi[2], other[2];
                    pass (f.first, 2, rest, gg, dampA, da, lo, hi); pass (f.down[0], 2, lo, gg, dampB, db, lo, other); pass (f.down[1], 2, lo, gg, dampA, da, lo, other); pass (f.down[2], 2, lo, gg, dampB, db, lo, other);
                    pass (f.up[0], 2, hi, gg, dampB, db, other, hi); pass (f.up[1], 2, hi, gg, dampA, da, other, hi); pass (f.up[2], 2, hi, gg, dampB, db, other, hi);
                    // (the bands below take on this crossing's phase, so that all of them together are flat)
                    if (k > 0)
                    {
                        const int lanes = 2 * k; double l1[2 * arms], h1[2 * arms], y[2 * arms]; pass (f.turn[0], lanes, x, gg, dampA, da, l1, h1); for (int l = 0; l < lanes; ++l) y[l] = 2.0 * (l1[l] + h1[l]) - x[l];
                        pass (f.turn[1], lanes, y, gg, dampB, db, l1, h1); for (int l = 0; l < lanes; ++l) x[l] = 2.0 * (l1[l] + h1[l]) - y[l];
                    }
                    mine[0] = lo[0]; mine[1] = lo[1]; rest[0] = hi[0]; rest[1] = hi[1];
                }
            }
        }

        static void follow (Heard& h, double v, double up, double down, double slowly, double slowlyDown) noexcept { h.fast += (v - h.fast) * (v > h.fast ? up : down); h.slow += (h.fast - h.slow) * (h.fast > h.slow ? slowly : slowlyDown); if (! h.open && h.fast < 1.35 * h.slow + 1.0e-5) h.open = true; }
        static bool begins (const Heard& h) noexcept { return h.open && h.fast > 2.0 * h.slow + 0.0008; }

        /** By hit: whose turn it is, sample by sample. Each arm's part of the sound, 0 or 1, and between the two for a moment. */
        void turns (double* const* io, int channels, int at, int len)
        {
            for (int i = 0; i < len; ++i)
            {
                double sum = 0.0; for (int c = 0; c < channels; ++c) sum = std::max (sum, std::abs (io[c][at + i])); follow (all, sum, fastUp, fastDown, slowUp, slowDown);
                if (mode > 0.5 && begins (all)) { all.open = false; const int k = holder = round (holder, 3); one[(size_t) k].mark = std::max (born, now + i - (std::int64_t) (0.0015 * rate)); hit (k, now + i, false); }
                for (int k = 0; k < arms; ++k) { auto& w = one[(size_t) k].weight; const double to_ = k == holder ? 1.0 : 0.0; w += std::max (-1.0 / grid, std::min (1.0 / grid, to_ - w)); turned[(size_t) k][(size_t) i] = w; }
            }
        }

        /** By pitch: which arm a hit comes to; and how loud each is. */
        void listen (int len, int sides)
        {
            for (int i = 0; i < len; ++i)
            {
                for (int k = 0; k < arms; ++k) { auto& a = one[(size_t) k]; double v = std::abs (bands[(size_t) k][0][(size_t) i]); if (sides > 1) v = std::max (v, std::abs (bands[(size_t) k][1][(size_t) i])); follow (a.heard, v, fastUp, fastDown, slowUp, slowDown); a.mean += (v - a.mean) * meanBy; }
                if (mode > 0.5) { gathering = 0; continue; }
                for (int k = 0; k < arms; ++k) { auto& a = one[(size_t) k]; if (begins (a.heard)) { a.heard.open = false; if (gathering == 0) { gathering = (int) (0.016 * rate); best = -1; bestScore = 0.0; first = now + i; } } if (gathering > 0) if (const double s = (a.heard.fast - a.heard.slow) * tilt[(size_t) k]; s > bestScore) { bestScore = s; best = k; } }
                // (a hit is in many bands at once: a moment later the one it is strongest in is the arm it touched)
                if (gathering > 0 && --gathering == 0 && best >= 0) { for (auto& a : one) a.mark = std::max (born, first - (std::int64_t) (0.002 * rate)); hit (best, first, false); }
            }
        }

        /** What each arm does with its share. */
        void render (Pair& q, double* const* io, int c, int sides, int at, int len)
        {
            std::array<std::array<double, grid>, 2> sum {}; const bool bandsOut = apart > 0.0 || apartBy != 0.0;
            for (int k = 0; k < arms; ++k)
            {
                auto& h = q.arm[(size_t) k]; auto& a = one[(size_t) k]; std::array<std::array<double, grid>, 2> v; bool any = false;
                if (bandsOut)
                {
                    any = true; auto& o = h.voice; const int with = lead[(size_t) k];
                    if (! o.set) { o = {}; o.at = a.delay + (a.ratio > 1.0 ? window (0) : 0.0); o.set = true; o.with = with; }
                    if (with != o.with) { if (with != k) { o.alone = o.at; o.join = o.joins = std::max (8, (int) (0.012 * rate)); } o.with = with; }
                    if (with == k && o.fade == 0 && o.at == (double) a.delay && a.ratio == 1.0) for (int s = 0; s < sides; ++s) { if (a.delay == 0) for (int i = 0; i < len; ++i) v[(size_t) s][(size_t) i] = bands[(size_t) k][(size_t) s][(size_t) i]; else for (int i = 0; i < len; ++i) v[(size_t) s][(size_t) i] = read (h.memory[(size_t) s], size, now + i - a.delay); }
                    else
                    {
                        auto& t = track[(size_t) with];
                        if (with == k)
                        {
                            const double wide = window (k), extra = a.ratio > 1.0 ? 10.0 : 0.0; const int over = std::max (8, (int) (wide * 0.40)); const double lo = a.delay + (a.ratio > 1.0 ? (a.ratio - 1.0) * over + extra : 0.0), hi = lo + wide;
                            for (int i = 0; i < len; ++i)
                            {
                                if (o.fade == 0)
                                {
                                    double next = -1.0; if (a.ratio == 1.0) { if (o.at != (double) a.delay) next = a.delay; } else if (a.ratio > 1.0) { if (o.at < lo || o.at > hi + wide) next = like (q, k, sides, now + i, o.at, hi, wide * 0.30, over, lo); } else if (o.at > hi || o.at < a.delay) next = like (q, k, sides, now + i, o.at, a.delay + wide * 0.30, wide * 0.30, over, (double) a.delay);
                                    if (next >= 0.0) { o.was = o.at; o.at = next; o.fade = o.over = over; }
                                }
                                weigh ((double) (now + i) - std::max (o.at, o.at == std::floor (o.at) ? 0.0 : 8.0), t.to[(size_t) i]); t.share[(size_t) i] = 1.0;
                                if (o.fade > 0) { weigh ((double) (now + i) - std::max (o.was, o.was == std::floor (o.was) ? 0.0 : 8.0), t.from[(size_t) i]); t.share[(size_t) i] = smooth (0.0, 1.0, 1.0 - (double) o.fade / o.over); --o.fade; o.was += 1.0 - a.ratio; }
                                if (a.ratio != 1.0) o.at += 1.0 - a.ratio;
                            }
                        }
                        else { const auto& l = q.arm[(size_t) with].voice; o.at = l.at; o.was = l.was; o.fade = l.fade; o.over = l.over; }
                        for (int s = 0; s < sides; ++s) { const auto& m = h.memory[(size_t) s]; for (int i = 0; i < len; ++i) { double y = read (m, size, t.to[(size_t) i]); if (t.share[(size_t) i] < 1.0) { const double u = read (m, size, t.from[(size_t) i]); y = u + (y - u) * t.share[(size_t) i]; } v[(size_t) s][(size_t) i] = y; } }
                        // (joining the others, it leaves the place where it read alone)
                        if (o.join > 0) for (int i = 0; i < len && o.join > 0; ++i) { Weights x; weigh ((double) (now + i) - std::max (o.alone, o.alone == std::floor (o.alone) ? 0.0 : 8.0), x); const double u = smooth (0.0, 1.0, 1.0 - (double) o.join / o.joins); for (int s = 0; s < sides; ++s) { const double y = read (h.memory[(size_t) s], size, x); v[(size_t) s][(size_t) i] = y + (v[(size_t) s][(size_t) i] - y) * u; } o.alone += 1.0 - a.ratio; --o.join; }
                    }
                    // while its grip is full its own share is let go
                    if (a.own < 1.0 || a.ownBy != 0.0) for (int s = 0; s < sides; ++s) for (int i = 0; i < len; ++i) v[(size_t) s][(size_t) i] *= a.own + a.ownBy * i;
                    if (apart < 1.0 || apartBy != 0.0) for (int s = 0; s < sides; ++s) for (int i = 0; i < len; ++i) v[(size_t) s][(size_t) i] *= apart + apartBy * i;
                }
                else { for (auto& s : v) s.fill (0.0); h.voice.set = false; }
                // what it holds, going round
                if (auto& t = h.catchIt; t.on)
                {
                    any = true; const double fall = 1.0 / std::max (1, t.lasts), reach = std::min (1.0, to.reach);
                    for (int i = 0; i < len && t.on; ++i)
                    {
                        const int u = t.age % t.len; const double left = 1.0 - t.age * fall, e = std::min (1.0, (t.age + 1) / (0.0006 * rate)) * std::min (1.0, (t.lasts - t.age) / (0.020 * rate)) * (0.20 + 0.60 * left) * reach;
                        for (int s = 0; s < sides; ++s) { const auto& m = h.held[(size_t) s]; double y = m[(size_t) (u + t.join)]; if (u >= t.len - t.join) { const double w = (double) (u - (t.len - t.join) + 1) / (t.join + 1); y = y * std::cos (0.5 * pi * w) + m[(size_t) (u - (t.len - t.join))] * std::sin (0.5 * pi * w); } v[(size_t) s][(size_t) i] += y * e; }
                        if (++t.age >= t.lasts) t.on = false;
                    }
                }
                for (auto& w : h.grains) if (w.on)
                {
                    any = true; for (int i = 0; i < len && w.on; ++i)
                    {
                        const double e = std::min (1.0, w.age / (0.0015 * rate)) * smooth (w.len, w.len * 0.45, w.age) * w.loud; Weights x; weigh (w.at, x); for (int s = 0; s < sides; ++s) v[(size_t) s][(size_t) i] += e * read (w.whole ? q.all[(size_t) s] : h.memory[(size_t) s], w.whole ? whole : size, x);
                        w.at += w.by; if (++w.age >= w.len) w.on = false;
                    }
                }
                if (! any) continue;
                if (sides == 1) for (int i = 0; i < len; ++i) sum[0][(size_t) i] += v[0][(size_t) i] * (a.gain);
                else for (int i = 0; i < len; ++i) { const double l = v[0][(size_t) i], r = v[1][(size_t) i]; sum[0][(size_t) i] += l * (a.mix[0] + a.stepBy[0] * i) + r * (a.mix[1] + a.stepBy[1] * i); sum[1][(size_t) i] += l * (a.mix[2] + a.stepBy[2] * i) + r * (a.mix[3] + a.stepBy[3] * i); }
            }
            for (int s = 0; s < sides; ++s) { double* o = io[c + s] + at; for (int i = 0; i < len; ++i) { const double e = 1.0 - (apart + apartBy * i); o[i] = e == 1.0 ? o[i] + sum[(size_t) s][(size_t) i] : o[i] * e + sum[(size_t) s][(size_t) i]; } }
        }

        /** How long a stretch a shifted arm reads at a time: a few of its lowest waves. */
        double window (int k) const { const double f = k == 0 ? edge * 0.45 : crossing (k - 1), t = std::max (0.012, std::min (0.075, 7.0 / f)); return rate * (t + (0.045 - t) * mode); }
        /** Near `aim`, the place that looks most like the one it leaves, so that the two join: found roughly, then to the sample, then
            between two. The lower an arm's band, the coarser it looks: so it takes about as long for each. */
        double like (const Pair& q, int k, int sides, std::int64_t at, double from, double aim, double wide, int over, double least)
        {
            int highest = k; for (int j = k + 1; j < arms; ++j) if (lead[(size_t) j] == k) highest = j; const double top = highest == arms - 1 ? 0.4 * rate : crossing (highest); const int every = std::max (1, (int) (rate / std::min (16000.0, (10.0 * top) + (16000.0 - 10.0 * top) * mode))), step_ = std::max (1, every / 2);
            const auto base = (std::int64_t) std::floor ((double) at - from); const double part = ((double) at - from) - (double) base, middle = std::floor (aim); const int points = std::min ((int) base_.size(), std::min (over, 110 * step_)) / step_, reach = (int) (std::min (wide, 0.05 * rate) / every) * every, span = points * step_;
            // (both sides together, laid out in a row: what it leaves, and all it could go to; the newest first)
            const int edge_ = every + 2, all_ = std::min ((int) range_.size(), 2 * (reach + edge_) + span); std::fill_n (base_.begin(), points, 0.0); std::fill_n (range_.begin(), all_, 0.0); const auto newest = at - (std::int64_t) middle + reach + edge_;
            for (int a = k; a < arms; ++a) if (lead[(size_t) a] == k) for (int s = 0; s < sides; ++s) { const auto& m = q.arm[(size_t) a].memory[(size_t) s]; for (int i = 0; i < points; ++i) base_[(size_t) i] += read (m, size, base - (std::int64_t) i * step_); for (int i = (int) std::max ((std::int64_t) 0, newest - at); i < all_; ++i) range_[(size_t) i] += read (m, size, newest - i); }      // (what has not come yet is nothing)
            const auto score = [&] (int j) { const double* x = &range_[(size_t) (reach + edge_ + j)]; double xy = 0.0, yy = 1.0e-18; for (int i = 0; i < points; ++i) { const double b = x[i * step_]; xy += base_[(size_t) i] * b; yy += b * b; } return xy / std::sqrt (yy); };
            const auto may = [&] (int j) { return middle + j >= least && std::abs (j) <= reach + every; }; int best_ = 0; double is = -1.0e30;
            for (int j = -reach; j <= reach; j += every) if (may (j)) if (const double like_ = score (j); like_ > is) { is = like_; best_ = j; }
            for (int by = every; by > 1;) { by = std::max (1, by / 3); const int round = best_; for (int j = -3; j <= 3; ++j) if (may (round + j * by)) if (const double like_ = score (round + j * by); like_ > is) { is = like_; best_ = round + j * by; } }
            const double l = score (best_ - 1), c = score (best_), r = score (best_ + 1), bend = l - 2.0 * c + r, off = bend < 0.0 ? std::max (-0.5, std::min (0.5, 0.5 * (l - r) / bend)) : 0.0;
            return std::max (least, middle + best_ + off - part);
        }
    };
}
