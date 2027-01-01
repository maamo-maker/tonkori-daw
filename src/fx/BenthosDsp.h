#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

/*  Rumbling in the Benthos (64-bit throughout): a piece of sea bed, and who lives in it.

    The sound that comes in strikes the sea bed. The ground carries it outwards, slowly, as a wave along its surface. Nine burrows lie
    about; in each one somebody feels the ground move, and answers with a low rumble, two to four times over. The answers go through the
    ground as well, to the two ears that stand on it, and to the other burrows, who may answer those. Where a burrow lies is when one
    hears it: its distance, over the speed of the ground.

    What is true of it, and from where:

      the rumbles     Hemisquilla californiensis, the California mantis shrimp. In groups of two to four, each group's first one longer than
                      the next by 92 thousandths of a second and louder by 5.1 dB; 0.06 to 0.6 s long, 0.20 in the mean; a quarter of
                      a second apart at the most; 53 to 257 Hz in the sea, 20 to 60 in a tank, falling by about a fifth on the way; a strong
                      second harmonic. Each has a voice of its own. Neighbours take turns, or speak together.
      the day         Loud from half past six to half past eight and from five to half past seven in the evening; some in the later morning;
                      silence at noon, when boats pass; few and single at night.
      the colony      One burrow in twelve square metres, one and a half to two metres long: nine on twelve metres by nine.
      (Patek and Caldwell 2006; Staaterman and others 2011)

      the ground      The wave is a Scholte wave: it runs along the border of mud and water at nine tenths of the mud's own shear speed, some
                      tens of metres a second. Mud is stiffer further down, and low sounds reach further down, so they run faster: what
                      was a knock arrives as a sweep. It spreads in a ring (by the root of the distance), and the ground eats high sounds first.
                      Every grain goes round in an ellipse. Away from the border it fades within a wavelength, upwards and downwards;
                      a seventh of a wavelength down, its sideways part turns over: left becomes right.

    Nothing is fed back: a rumble sets off others by chance, with odds that fall each time, so it comes to an end. With the ground and
    the rumbles off, what leaves is what came in, to the bit. No latency.

    Standard C++ only. Tested by group 285 (tests/BenthosTests.inc). */

namespace tonkori::fx::benthos
{
    static constexpr int burrows = 9, partials = 5;
    static constexpr double pi = 3.141592653589793238462643383279502884;
    static constexpr double wide = 12.0, deep = 9.0;             // the piece of sea bed, metres
    static constexpr int patience = 5;                           // how often one that wants to speak waits for its turn
    static constexpr double ring = 2.0;                          // in the song's time, one ring: so many metres from the source by the burrow to the ears

    struct Controls
    {
        double own = 1.0, ground = 0.5, voices = 0.5;            // how loud: what came in, its wave through the ground, the rumbles
        double shake = 1.0;                                      // how hard the sound strikes the ground (an amplitude)
        double soil = 0.35;                                      // 0 mud, a half sand, 1 rock
        double unit = 0.0;                                       // in the song's time: seconds to a ring. 0: the ground's own speed
        double sourceX = -3.0, sourceY = 1.0, earsX = 2.5, earsY = -2.5, apart = 1.2;       // metres, from the middle of the bed
        double height = 0.0;                                     // the ears above the ground, or (below 0) in it; metres
        double monoUnder = 90.0;                                 // below this both ears hear the same, hertz
        double eager = 1.0, chorus = 0.25, turns = 0.5, unasked = 0.0, giveWay = 0.5;
        double hour = 18.25;
        double pitch = 55.0, fall = 2.0, length = 0.20, gap = 0.12;      // hertz; semitones; seconds; seconds from one to the next
        bool gapInTime = false;                                  // the gap is from one's beginning to the next one's, and not from its end
        int count = 0;                                           // rumbles in a group. 0: each has its own number
        double tube = 0.5, rattle = 0.15;
        int colony = 1;
        std::array<double, burrows> x {}, y {}, voice {};        // metres; semitones from the pitch
        std::array<bool, burrows> home {};                       // somebody lives there
    };

    /** What the window and the tests can see. */
    struct State
    {
        std::array<double, burrows> sounding {};                 // how loud each is at its burrow now
        std::array<int, burrows> groups {}, rumbles {};          // how many of each it has made
        int hits = 0; double waiting = 0.0;
    };

    inline double clamp (double x, double a, double b) noexcept { return std::max (a, std::min (b, x)); }
    inline double smooth (double a, double b, double x) noexcept { const double t = clamp ((x - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

    /** How lively the colony is at an hour of the day (0 to 24). */
    inline double liveliness (double hour) noexcept
    {
        hour -= 24.0 * std::floor (hour / 24.0);
        auto between = [hour] (double from, double to, double edge) { return smooth (from - edge, from + edge, hour) * (1.0 - smooth (to - edge, to + edge, hour)); };
        const double night = 0.06 * (1.0 - smooth (4.5, 6.2, hour) + smooth (19.5, 21.0, hour));
        return std::min (1.0, night + 0.90 * between (6.5, 8.6, 0.5) + 0.55 * between (9.0, 11.3, 0.5) + 0.004 * between (8.6, 17.0, 0.6) + between (17.0, 19.6, 0.5));
    }

    /** The ground: how fast a wave of a frequency runs along it, and what is left of it on the way. */
    struct Soil
    {
        double c60 = 45.0, bend = 0.25, eats = 0.011;            // metres a second at 60 Hz; how much slower the high ones are; nepers a metre at 1 Hz... times f
        static Soil of (double soil)
        {
            soil = clamp (soil, 0.0, 1.0); Soil s;
            s.c60 = 18.0 * std::pow (400.0 / 18.0, soil); s.bend = 0.42 * (1.0 - soil) * (1.0 - 0.3 * soil); s.eats = 0.0052 * std::pow (0.03, soil); return s;
        }
        double phase (double f) const noexcept { return c60 * std::pow (std::max (5.0, f) / 60.0, -bend); }           // the speed of its crests
        double group (double f) const noexcept { return phase (f) / (1.0 + bend); }                                     // the speed of a knock
        double left (double metres, double f) const noexcept { return std::exp (-eats * f * metres) / std::sqrt (std::max (1.0, metres)); }
        /** Up and down, and to and fro, at a height: 1 and 0.6 or so at the border. A wave in a soft solid, and in the water over it. */
        void at (double height, double f, double& upright, double& level) const noexcept
        {
            const double k = 2.0 * pi * f / phase (f), s = 0.435889894354;        // (the wave at 0.9 of the shear speed)
            if (height >= 0.0) { const double e = std::exp (-k * height); upright = e; level = 0.62 * e; return; }
            const double a = std::exp (k * height), b = std::exp (s * k * height), m = 0.5 * (1.0 + s * s);
            upright = (b / m - a) / (1.0 / m - 1.0); level = 0.62 * (a - m * b) / (1.0 - m);
            upright = std::min (upright, 2.0);
        }
    };

    // ---- when one hears whom
    /** What a ring can be in the song's time: so many of them to a whole note. 0: no ring, the ground's own speed. */
    static constexpr int times = 7;
    static constexpr int ofWhole[times] { 0, 32, 24, 16, 12, 8, 4 };
    static constexpr const char* const timeName[times] { "The ground's own", "1/32", "1/16 T", "1/16", "1/8 T", "1/8", "1/4" };
    /** Seconds to a ring at a tempo. */
    inline double secondsToRing (int time, double bpm) noexcept { const int n = ofWhole[std::max (0, std::min (times - 1, time))]; return n == 0 ? 0.0 : 240.0 / bpm / n; }
    /** So many rings as a length of note: "3/16", "1/4", "5 x 1/8 T"; with "about" when it lies between two. */
    inline std::string inNotes (double rings, int time)
    {
        const int n = ofWhole[std::max (0, std::min (times - 1, time))]; if (n == 0) return {}; const int whole = (int) std::lround (rings); const std::string about = std::abs (rings - whole) > 0.02 ? "about " : "";
        if (whole == 0) return about + "0"; if (n % 3 == 0 && whole % 3 != 0) return about + std::to_string (whole) + " x " + timeName[time];
        int a = whole, b = n, x = a, y = b; while (y != 0) { const int z = x % y; x = y; y = z; } a /= x; b /= x; return about + std::to_string (a) + (b == 1 ? std::string() : "/" + std::to_string (b));
    }
    /** From the source by a burrow to between the ears, metres. */
    inline double way (double sx, double sy, double ex, double ey, double x, double y) noexcept { return std::hypot (x - sx, y - sy) + std::hypot (x - ex, y - ey); }
    /** Moves a burrow the shortest way on to a ring. */
    inline void toRing (double sx, double sy, double ex, double ey, double& x, double& y, double rings) noexcept
    {
        for (int i = 0; i < 24; ++i)
        {
            const double a = std::max (1.0e-6, std::hypot (x - sx, y - sy)), b = std::max (1.0e-6, std::hypot (x - ex, y - ey)), off = rings * ring - a - b; if (std::abs (off) < 1.0e-9) return;
            double gx = (x - sx) / a + (x - ex) / b, gy = (y - sy) / a + (y - ey) / b, g = gx * gx + gy * gy;
            if (g < 0.02) { const double l = std::max (1.0e-6, std::hypot (ex - sx, ey - sy)); gx = -(ey - sy) / l; gy = (ex - sx) / l; if (l < 1.0e-5) gx = 1.0; g = 2.0; }          // (between the two it does not matter which way: aside)
            const double by = clamp (off / g, -1.0, 1.0); x += gx * by; y += gy * by;
        }
    }
    /** The ring nearest to where it is that goes through there and lies inside the bed: it is put on it. False: none does, and it stays. */
    inline bool toNearestRing (double sx, double sy, double ex, double ey, double& x, double& y) noexcept
    {
        const double here = way (sx, sy, ex, ey, x, y) / ring, least = std::floor (std::hypot (ex - sx, ey - sy) / ring) + 1.0; const int first = (int) std::max (least, std::round (here));
        for (int k : { first, first - 1, first + 1, first - 2 }) { if (k < least) continue; double u = x, v = y; toRing (sx, sy, ex, ey, u, v, k); if (std::abs (u) <= 0.5 * wide && std::abs (v) <= 0.5 * deep && std::abs (way (sx, sy, ex, ey, u, v) / ring - k) < 1.0e-6) { x = u; y = v; return true; } }
        return false;
    }

    //==============================================================================
    class Engine
    {
    public:
        void prepare (double r, int channels)
        {
            rate = r; ch = std::max (1, channels); grid = 64; while (grid < 64.0 * r / 50000.0) grid *= 2;
            down = 1; while (r / down > 7000.0) down *= 2; slowRate = r / down; isCarved = false; firMask = 1; while (firMask < (int) (1.4 * slowRate)) firMask *= 2; firSize = firMask; history.assign ((size_t) (2 * firSize), 0.0); --firMask;
            for (auto& e : ear) { for (auto& f : e.fir) f.assign ((size_t) firSize, 0.0); }
            spectrum.assign ((size_t) firSize, {}); twiddle.resize ((size_t) firSize / 2); for (size_t i = 0; i < twiddle.size(); ++i) twiddle[i] = std::polar (1.0, 2.0 * pi * (double) i / firSize);
            const auto fall = [r] (double s) { return 1.0 - std::exp (-1.0 / (s * r)); };
            fastUp = fall (0.0007); fastDown = fall (0.030); slowUp = fall (0.045); slowDown = fall (0.140);
            glide = 1.0 - std::exp (-grid / (0.060 * r)); gathers = std::max (1, (int) (0.003 * r));
            for (int s = 0; s < 5; ++s) { lowIn[(size_t) s].set (1800.0 / r, 1.0 / (2.0 * std::cos (pi * (2 * s + 1) / 20.0))); lowOut[0][(size_t) s] = lowOut[1][(size_t) s] = lowIn[(size_t) s]; }
            left.assign ((size_t) grid, 0.0); right = left; noise = left; reset();
        }

        void reset()
        {
            now = 0; std::fill (history.begin(), history.end(), 0.0); histAt = 0; for (auto& f : lowIn) f.clear(); for (auto& e : lowOut) for (auto& f : e) f.clear();
            for (auto& w : waves) w = {}; for (auto& e : events) e = {}; fast = slow = 0.0; open = true; gather = 0; best = 0.0; seed = 0x9E3779B97F4A7C15ull ^ (std::uint64_t) (to.colony * 7919);
            hits = 0; firFade = 0; cut.on = false; fresh = true; saids = 0; for (auto& o : one) { const auto keep = o.nature; o = {}; o.nature = keep; } natures (to.colony); lastRoll[0] = lastRoll[1] = 0.0; anyRoll = 0; nextUnasked = -1;
        }

        void set (const Controls& c)
        {
            const int was = to.colony; to = c; to.length = clamp (c.length, 0.03, 4.0); to.gap = clamp (c.gap, 0.01, 4.0); to.pitch = clamp (c.pitch, 15.0, 400.0); to.unit = c.unit <= 0.0 ? 0.0 : clamp (c.unit, 0.01, 4.0);
            if (was != to.colony) natures (to.colony);
        }
        /** A knock by hand on the ground at one burrow: that one answers. */
        void knock (int b) { if (b >= 0 && b < burrows) knocked |= 1u << b; }

        void process (double* const* io, int channels, int n)
        {
            channels = std::min (channels, ch);
            for (int at = 0; at < n;)
            {
                const int into = (int) (now % grid), len = std::min (grid - into, n - at);
                if (into == 0) plan();
                piece (io, channels, at, len, into); at += len; now += len;
            }
        }

        State state() const { State s; for (size_t k = 0; k < burrows; ++k) { s.sounding[k] = one[k].loud; s.groups[k] = one[k].groups; s.rumbles[k] = one[k].rumbles; } s.hits = hits; return s; }

        /** When one hears a burrow's answer to a knock at the source, seconds after it (without the moment it takes to answer). */
        double heardAfter (int b) const { const auto& o = one[(size_t) b]; return (o.fromSource + 0.5 * (o.toEar[0] + o.toEar[1])) / speedOf (o.hz); }
        double hertz (int b) const { return one[(size_t) b].hz; }
        /** What has begun since it was last emptied: a hit (who is -1), or a rumble. When, in samples since the start; for how long, seconds. */
        struct Said { int who; double at, lasts, loud; };
        std::array<Said, 48> said {}; int saids = 0;
        std::int64_t time() const { return now; }
        double speedOf (double f) const { return to.unit > 0.0 ? ring / to.unit : soil.group (f); }

    private:
        void tell (int who, double at, double lasts, double loud) noexcept { if (saids < (int) said.size()) said[(size_t) saids++] = { who, at, lasts, loud }; }
        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void set (double f, double q) { const double w = 2.0 * pi * f, c = std::cos (w), a = std::sin (w) / (2.0 * q), n = 1.0 / (1.0 + a); b0 = b2 = 0.5 * (1.0 - c) * n; b1 = 2.0 * b0; a1 = -2.0 * c * n; a2 = (1.0 - a) * n; }
            void clear() { z1 = z2 = 0.0; }
            double tick (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        };
        /** A band-pass that keeps its state whole while it is moved. */
        struct Band { double g = 0, k = 1, a = 0, s1 = 0, s2 = 0; void set (double f, double q) { g = std::tan (pi * std::min (0.45, f)); k = 1.0 / q; a = 1.0 / (1.0 + g * (g + k)); } double tick (double x) noexcept { const double b = a * (s1 + g * (x - s2)), l = s2 + g * b; s1 = 2 * b - s1; s2 = 2 * l - s2; return k * b; } };

        /** What one of them is like, by nature. */
        struct Nature { int count = 3; double length = 1.0, gap = 1.0, loud = 1.0, slowness = 0.0, bold = 0.0, rest = 1.0, shake = 0.0, quaver = 6.0; };
        struct One
        {
            Nature nature; double hz = 55.0, fromSource = 1.0; std::array<double, 2> toEar { 1, 1 };
            std::array<std::array<double, 2>, partials> delay {}, gain {}, turn {}; std::array<double, partials> mix {};
            std::array<Band, 2> wall; Band listen1, listen2; double busy = 0.0, way = 1.0, wayWas = 1.0, loud = 0.0;
            std::int64_t restUntil = 0, until = 0; int groups = 0, rumbles = 0; bool known = false;
        };
        struct Wave { bool on = false; int who = 0; double start = 0.0, lasts = 0.2, amp = 0.0, phase = 0.0, a = 0.0; };
        struct Event { bool on = false; std::int64_t when = 0; int who = 0, generation = 0, waited = 0; double strength = 0.0, odds = 1.0; bool sure = false; };
        struct Ear { std::array<std::vector<double>, 2> fir; int length[2] = { 0, 0 }; };

        double chance() noexcept { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (double) (seed >> 11) * (1.0 / 9007199254740992.0); }

        void natures (int colony)
        {
            std::uint64_t s = 0xD1B54A32D192ED03ull * (std::uint64_t) (colony + 11); auto r = [&s] { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (double) (s >> 11) * (1.0 / 9007199254740992.0); }; for (int i = 0; i < 9; ++i) r();
            for (auto& o : one) { auto& n = o.nature; const double c = r(); n.count = c < 0.28 ? 2 : c < 0.8 ? 3 : 4; n.length = 0.7 + 0.75 * r(); n.gap = 0.8 + 0.5 * r(); n.loud = std::pow (10.0, (r() * 5.0 - 2.5) / 20.0); n.slowness = 0.008 + 0.05 * r(); n.bold = r(); n.rest = 0.25 + 0.9 * r(); n.shake = 0.004 + 0.012 * r(); n.quaver = 4.5 + 4.0 * r(); }
        }

        void put (std::int64_t when, int who, int generation, double strength, double odds, bool sure, int waited = 0)
        {
            for (auto& e : events) if (! e.on) { e = { true, when, who, generation, waited, strength, odds, sure }; return; }
        }

        /** Every grid: where everything stands, what begins, and how each sounding rumble goes on. */
        void plan()
        {
            auto go = [this] (double& x, double target) { x = fresh ? target : x + (target - x) * glide; if (std::abs (x - target) < 1.0e-9) x = target; };
            go (own, to.own); go (ground, to.ground); go (voices, to.voices);
            const auto before = place; go (place.sx, to.sourceX); go (place.sy, to.sourceY); go (place.ex, to.earsX); go (place.ey, to.earsY); go (place.apart, to.apart); go (place.height, to.height); go (place.soil, to.soil); go (place.mono, to.monoUnder); go (place.tube, to.tube); go (place.unit, to.unit);
            soil = Soil::of (place.soil); const bool moved = fresh || ! (before == place);
            for (size_t b = 0; b < burrows; ++b)
            {
                auto& o = one[b]; const double hzTo = to.pitch * std::exp2 (to.voice[b] / 12.0); const double wx = spot[b].x, wy = spot[b].y, wh = o.hz;
                go (spot[b].x, to.x[b]); go (spot[b].y, to.y[b]); o.hz = fresh || ! o.known ? hzTo : o.hz * std::pow (hzTo / o.hz, glide); if (std::abs (o.hz / hzTo - 1.0) < 1.0e-9) o.hz = hzTo;
                if (moved || ! o.known || wx != spot[b].x || wy != spot[b].y || wh != o.hz) { survey ((int) b); o.known = true; }
            }
            if (ground > 0.0)
            {
                if (fresh && isCarved && carved == place) cut.on = false;                          // (it is there already)
                else if (fresh) carve (true);
                else if (cut.on) chip();
                else if (firFade <= 0 && ! (isCarved && carved == place)) carve (false);
            }
            lively = liveliness (to.hour);

            if (const auto k = knocked; k != 0) { knocked = 0; for (int b = 0; b < burrows; ++b) if (k & (1u << b)) put (now, b, 0, 0.8, 1.0, true); }
            if (to.unasked > 0.0)
            {
                const double every = rate / (to.unasked * lively * 2.5 + 1.0e-6);
                if (nextUnasked < 0) nextUnasked = now + (std::int64_t) (every * -std::log (1.0 - 0.999 * chance()));
                if (now >= nextUnasked) { put (now, (int) (chance() * burrows) % burrows, 0, 0.35 + 0.4 * chance(), 1.0, true); nextUnasked = now + (std::int64_t) (every * -std::log (1.0 - 0.999 * chance())); }
            }
            else nextUnasked = -1;
            for (auto& e : events) if (e.on && e.when < now + grid) { e.on = false; answer (e); }
            for (auto& o : one) { o.wayWas = o.way; const double heard = std::sqrt (o.busy) * 3.2; o.way += ((1.0 - to.giveWay * smooth (0.02, 0.20, heard)) - o.way) * (1.0 - std::exp (-grid / (rate * 0.012))); o.loud = 0.0; }
            fresh = false;
        }

        /** What lies between one burrow, the source and the ears. */
        void survey (int b)
        {
            auto& o = one[(size_t) b]; const double x = spot[(size_t) b].x, y = spot[(size_t) b].y;
            o.fromSource = std::hypot (x - place.sx, y - place.sy);
            const double middle = std::hypot (x - place.ex, y - place.ey); const double across = middle > 1.0e-6 ? (x - place.ex) / middle : 0.0;
            o.toEar = { std::hypot (x - (place.ex - 0.5 * place.apart), y - place.ey), std::hypot (x - (place.ex + 0.5 * place.apart), y - place.ey) };
            for (int p = 0; p < partials; ++p)
            {
                const double f = o.hz * (p + 1), wideHere = smooth (place.mono * 0.75, place.mono * 1.5, f); double up, side; soil.at (place.height, f, up, side); side *= across * wideHere;
                // (in the song's time the nearer ear hears it on the ring itself, and the other one later by as much as the ground takes from ear to ear)
                const bool inTime = place.unit > 0.0; const double v = inTime ? ring / place.unit : soil.group (f), nearer = std::min (o.toEar[0], o.toEar[1]);
                for (int e = 0; e < 2; ++e)
                {
                    const double d = middle + (o.toEar[(size_t) e] - middle) * wideHere, s = e == 0 ? -side : side;
                    o.delay[(size_t) p][(size_t) e] = inTime ? middle / v + wideHere * (o.toEar[(size_t) e] - nearer) / soil.group (f) : d / v; o.gain[(size_t) p][(size_t) e] = soil.left (d, f) * std::hypot (up, s); o.turn[(size_t) p][(size_t) e] = std::atan2 (s, up);
                }
                // the burrow: a tube closed at its end, between one and a half and two metres, and longer for a lower voice
                static constexpr double tone[partials] = { 1.0, 0.60, 0.20, 0.09, 0.04 };
                const double metres = clamp (1500.0 / (4.0 * std::max (o.hz * 2.0, 150.0)), 1.2, 2.5), f0 = 1500.0 / (4.0 * metres), q = 3.5, r = f / f0;
                const double tubeGain = 1.0 / std::sqrt ((1.0 - r * r) * (1.0 - r * r) + r * r / (q * q)); o.mix[(size_t) p] = tone[p] * (1.0 + place.tube * (std::min (q, tubeGain) - 1.0));
            }
            double all = 0.0; for (double m : o.mix) all += m * m; for (double& m : o.mix) m *= 0.62 / std::sqrt (all);          // (the tube changes the tone, and not how loud it is)
            for (int e = 0; e < 2; ++e) o.wall[(size_t) e].set (clamp (o.hz * 14.0, 500.0, 2600.0) / rate, 1.1);
            o.listen1.set (o.hz / slowRate, 1.4); o.listen2.set (2.0 * o.hz / slowRate, 1.4);
        }

        /** Somebody has felt the ground move: does it answer, and how. */
        void answer (const Event& e)
        {
            auto& o = one[(size_t) e.who]; if (! to.home[(size_t) e.who]) return;
            if (! e.sure)
            {
                if (now < o.restUntil && e.waited == 0) return;
                if (e.waited == 0 && chance() > lively * e.odds * 1.0001) return;
            }
            // taking turns: while a neighbour speaks it waits, in the song's time by rings
            if (to.turns > 0.0)
            {
                std::int64_t busyUntil = 0; for (int b = 0; b < burrows; ++b) if (b != e.who) busyUntil = std::max (busyUntil, one[(size_t) b].until);
                if (busyUntil > e.when && (e.waited > 0 || chance() < to.turns))
                {
                    const double unit = to.unit > 0.0 ? to.unit * rate : 0.0; auto next = busyUntil + (std::int64_t) (0.03 * rate);
                    if (unit > 0.0) next = e.when + (std::int64_t) std::llround (std::ceil ((double) (busyUntil - e.when) / unit - 0.02) * unit);
                    if (e.waited < patience) put (std::max (next, e.when + 1), e.who, e.generation, e.strength, 1.0, false, e.waited + 1);          // (after that it lets it be)
                    return;
                }
            }
            const int n = to.count > 0 ? to.count : o.nature.count; double at = (double) e.when + (to.unit > 0.0 ? 0.0 : o.nature.slowness * rate);
            const double first = to.length * o.nature.length * 1.23, later = first * (0.154 / 0.246); double level = o.nature.loud * (0.35 + 0.65 * std::min (1.0, e.strength)), end = at;
            for (int k = 0; k < n; ++k)
            {
                const double lasts = k == 0 ? first : later * (1.0 - 0.06 * (k - 1));
                if (k > 0) level *= k == 1 ? 0.5559 : 0.80;                                                  // (5.1 dB, and then about two)
                begin (e.who, at, lasts, level, to.fall); end = at + lasts * rate; ++o.rumbles;
                at += to.gapInTime ? std::max (to.gap, 0.01) * rate : (lasts + std::min (0.25, to.gap * o.nature.gap)) * rate;
            }
            ++o.groups; o.until = std::max (o.until, (std::int64_t) end); o.restUntil = (std::int64_t) end + (std::int64_t) (o.nature.rest * 0.4 * rate);
            // and the ground carries it to the others. What each hears goes by how near it is; how many answer, in the mean, by Chorus: fewer each time
            if (to.chorus > 0.0 && e.generation < 24)
            {
                std::array<double, burrows> heard {}; double all = 0.0;
                for (size_t b = 0; b < burrows; ++b) if ((int) b != e.who && to.home[b]) all += heard[b] = soil.left (std::hypot (spot[b].x - spot[(size_t) e.who].x, spot[b].y - spot[(size_t) e.who].y), o.hz) + 1.0e-9;
                for (size_t b = 0; b < burrows; ++b) if (heard[b] > 0.0)
                {
                    const double d = std::hypot (spot[b].x - spot[(size_t) e.who].x, spot[b].y - spot[(size_t) e.who].y); double later_ = d / speedOf (one[b].hz);
                    if (to.unit > 0.0) later_ = std::max (1.0, std::round (later_ / to.unit)) * to.unit;
                    put (e.when + (std::int64_t) std::llround (later_ * rate), (int) b, e.generation + 1, 0.9 * e.strength, std::min (0.95, 1.7 * to.chorus * std::pow (0.9, e.generation) * heard[b] / all), false);
                }
            }
        }

        void begin (int who, double at, double lasts, double amp, double semis)
        {
            Wave* w = nullptr; for (auto& q : waves) if (! q.on) { w = &q; break; }
            if (w == nullptr) return; w->on = true; w->who = who; w->start = at; w->lasts = std::max (0.03, lasts); w->amp = amp; w->a = 1.0 - std::exp2 (-semis / 12.0); w->phase = chance(); tell (who, at, w->lasts, std::min (1.0, amp));
        }

        static double shape (double u, double lasts) noexcept
        {
            if (u <= 0.0 || u >= lasts) return 0.0; const double up = std::max (0.010, 0.16 * lasts), off = std::max (0.016, 0.42 * lasts);
            double e = 1.0; if (u < up) { const double s = std::sin (0.5 * pi * u / up); e = s * s; } if (u > lasts - off) { const double s = std::sin (0.5 * pi * (lasts - u) / off); e *= s * s; } return e;
        }
        /** Its pitch falls on the way, and quavers a little, as a muscle does. Turns since it began. */
        double turns_ (const Wave& w, const One& o, double u) const noexcept { return o.hz * (u * (1.0 + 0.5 * w.a) - 0.5 * w.a * u * u / w.lasts) + o.hz * o.nature.shake / (2.0 * pi * o.nature.quaver) * (std::sin (2.0 * pi * (o.nature.quaver * u + w.phase)) - std::sin (2.0 * pi * w.phase)); }

        void piece (double* const* io, int channels, int at, int len, int into)
        {
            auto* l = left.data() + into; auto* r = right.data() + into;
            if (into == 0) speak();

            for (int i = 0; i < len; ++i)
            {
                double x = 0.0; for (int c = 0; c < channels; ++c) x += io[c][at + i]; if (channels > 1) x *= 1.0 / std::min (2, channels);
                feel (x, now + i);
                // the ground's own sound, at the slow rate
                double lo = x * to.shake; for (auto& f : lowIn) lo = f.tick (lo);
                if (((now + i) % down) == 0) slowStep (lo);
                double roll[2] = { 0, 0 };
                if (anyRoll > 0) { for (int e = 0; e < 2; ++e) { double y = ((now + i) % down) == 0 ? lastRoll[e] * down : 0.0; for (auto& f : lowOut[(size_t) e]) y = f.tick (y); roll[e] = y; } --anyRoll; }
                const double L = ground * roll[0] + voices * l[i], R = ground * roll[1] + voices * r[i];
                const double o = own;
                if (channels == 1) { io[0][at + i] = (o == 1.0 ? io[0][at + i] : o * io[0][at + i]) + 0.5 * (L + R); }
                else for (int c = 0; c < channels; ++c) { const double d = o == 1.0 ? io[c][at + i] : o * io[c][at + i]; io[c][at + i] = c == 0 ? d + L : c == 1 ? d + R : d; }
            }
        }

        /** A hit is found where the sound rises out of itself. */
        void feel (double x, std::int64_t t)
        {
            const double a = std::abs (x); fast += (a - fast) * (a > fast ? fastUp : fastDown); slow += (a - slow) * (a > slow ? slowUp : slowDown);
            if (gather > 0) { best = std::max (best, a); if (--gather == 0) strike (best, t); }
            else if (open && fast > 0.004 && fast > 1.9 * slow + 0.002) { open = false; gather = gathers; best = a; }
            if (! open && fast < 1.25 * slow + 0.001) open = true;
        }
        void strike (double peak, std::int64_t t)
        {
            ++hits; const double s = peak * to.shake; const auto when = t - gathers - (std::int64_t) (0.0005 * rate); tell (-1, (double) when, 0.1, std::min (1.0, 0.25 + 1.2 * s));
            for (int b = 0; b < burrows; ++b) if (to.home[(size_t) b])
            {
                const auto& o = one[(size_t) b]; const double felt = s * soil.left (o.fromSource, 60.0) * 2.0, needs = 0.03 + 0.10 * (1.0 - o.nature.bold); if (felt < needs) continue;
                put (when + (std::int64_t) std::llround (o.fromSource / speedOf (o.hz) * rate), b, 0, std::min (1.0, 0.25 + felt), to.eager, false);
            }
        }

        /** All that rumble now, for one grid, into both ears. */
        void speak()
        {
            std::fill (left.begin(), left.end(), 0.0); std::fill (right.begin(), right.end(), 0.0); bool any = false; const double sec = 1.0 / rate;
            for (auto& w : waves) if (w.on)
            {
                auto& o = one[(size_t) w.who]; const double u0 = ((double) now - w.start) * sec, u1 = u0 + grid * sec; double longest = 0.0;
                o.loud = std::max (o.loud, w.amp * shape (u0, w.lasts));
                for (int p = 0; p < partials; ++p) for (int e = 0; e < 2; ++e) longest = std::max (longest, o.delay[(size_t) p][(size_t) e]);
                if (u0 > longest + w.lasts) { w.on = false; continue; }
                any = true;
                for (int e = 0; e < 2; ++e)
                {
                    double* out = e == 0 ? left.data() : right.data();
                    for (int p = 0; p < partials; ++p)
                    {
                        const double d = o.delay[(size_t) p][(size_t) e], a0 = shape (u0 - d, w.lasts), a1 = shape (u1 - d, w.lasts); if (a0 <= 0.0 && a1 <= 0.0) continue;
                        const double g = w.amp * o.mix[(size_t) p] * o.gain[(size_t) p][(size_t) e]; if (g < 1.0e-6) continue;
                        const double t0 = 2.0 * pi * (p + 1) * turns_ (w, o, u0 - d) + o.turn[(size_t) p][(size_t) e], t1 = 2.0 * pi * (p + 1) * turns_ (w, o, u1 - d) + o.turn[(size_t) p][(size_t) e];
                        double s = std::sin (t0), c = std::cos (t0), amp = g * a0 * o.wayWas; const double by = (t1 - t0) / grid, cs = std::cos (by), sn = std::sin (by), step = g * (a1 * o.way - a0 * o.wayWas) / grid;
                        const bool rattles = p == 0 && to.rattle > 0.0; const double rough = to.rattle * 2.4 * (1.0 + std::max (0.0, place.height));
                        if (! rattles) for (int i = 0; i < grid; ++i) { out[i] += amp * s; amp += step; const double n = s * cs + c * sn; c = c * cs - s * sn; s = n; }
                        else
                        {
                            auto& wall = o.wall[(size_t) e];
                            for (int i = 0; i < grid; ++i)
                            {
                                double q = std::max (0.0, c); q *= q; q *= q; q *= q; q *= q;                                  // once in every turn it strikes the wall
                                out[i] += amp * s + amp * rough * wall.tick (q * (2.0 * chance() - 1.0)); amp += step; const double n = s * cs + c * sn; c = c * cs - s * sn; s = n;
                            }
                        }
                    }
                }
            }
            sounding = any;
        }

        /** One step of the ground at the slow rate: the wave of what came in, and how busy it is where each one speaks. */
        void slowStep (double x)
        {
            histAt = (histAt - 1) & firMask; history[(size_t) histAt] = history[(size_t) (histAt + firSize)] = x;
            if (to.giveWay > 0.0) for (auto& o : one) { const double a = o.listen1.tick (x), b = o.listen2.tick (x), e = a * a + 0.5 * b * b; o.busy += (e - o.busy) * (e > o.busy ? 0.06 : 0.0022); }
            if (ground <= 0.0) { lastRoll[0] = lastRoll[1] = 0.0; return; }
            const double* h = history.data() + histAt; anyRoll = down * 64;
            for (int e = 0; e < 2; ++e)
            {
                auto run = [h] (const std::vector<double>& f, int n) { double a = 0, b = 0, c = 0, d = 0; int i = 0; for (; i + 3 < n; i += 4) { a += f[(size_t) i] * h[i]; b += f[(size_t) i + 1] * h[i + 1]; c += f[(size_t) i + 2] * h[i + 2]; d += f[(size_t) i + 3] * h[i + 3]; } for (; i < n; ++i) a += f[(size_t) i] * h[i]; return a + b + c + d; };
                double y = run (ear[(size_t) e].fir[(size_t) newest], ear[(size_t) e].length[newest]);
                if (firFade > 0) { const double t = 1.0 - (double) firFade / firFades, k = 0.5 - 0.5 * std::cos (pi * t); y = k * y + (1.0 - k) * run (ear[(size_t) e].fir[(size_t) (1 - newest)], ear[(size_t) e].length[1 - newest]); }
                lastRoll[e] = y;
            }
            if (firFade > 0) --firFade;
        }

        /** The wave from the source to each ear, as the answer to one knock: every frequency at its own speed. It is a long piece of
            arithmetic, so while sound goes on it is done a little in every grid; at the start, at once. */
        void carve (bool atOnce)
        {
            cut = { true, 0, 0, 0, place, soil }; if (! atOnce) return; while (cut.on) chip(); firFade = 0;
        }
        void chip()
        {
            auto& c = cut; const int n = firSize, half = n / 2, next = 1 - newest, e = c.ear; const auto& q = c.at;
            if (c.step * 256 <= half)
            {
                const double middle = std::hypot (q.ex - q.sx, q.ey - q.sy), across = middle > 1.0e-6 ? (q.sx - q.ex) / middle : 0.0, itself = std::hypot (q.ex + (e == 0 ? -0.5 : 0.5) * q.apart - q.sx, q.ey - q.sy), nearer = std::min (itself, std::hypot (q.ex - (e == 0 ? -0.5 : 0.5) * q.apart - q.sx, q.ey - q.sy));
                for (int k = c.step * 256; k <= half && k < (c.step + 1) * 256; ++k)
                {
                    const double f = k * slowRate / n; std::complex<double> h;
                    if (k > 0 && k < half && f <= 1500.0)
                    {
                        const double w = smooth (q.mono * 0.75, q.mono * 1.5, f), d = middle + (itself - middle) * w; double up, side; c.soil.at (q.height, f, up, side); side *= across * w * (e == 0 ? -1.0 : 1.0);
                        const double v = q.unit > 0.0 ? ring / q.unit * (1.0 + c.soil.bend) * std::pow (std::max (5.0, f) / 60.0, -c.soil.bend) : c.soil.phase (f);
                        const double edge = smooth (12.0, 26.0, f) * (1.0 - smooth (900.0, 1500.0, f)), a = edge * c.soil.left (d, f), turn = -2.0 * pi * f * (q.unit > 0.0 ? middle / v + w * (itself - nearer) / c.soil.phase (f) : d / v);
                        h = std::polar (a, turn) * std::complex<double> (up, side);
                    }
                    spectrum[(size_t) k] = h; if (k > 0 && k < half) spectrum[(size_t) (n - k)] = std::conj (h);
                }
                ++c.step; return;
            }
            if (c.len == 0) { for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (spectrum[(size_t) i], spectrum[(size_t) j]); } c.len = 2; return; }
            if (c.len <= n)
            {
                const int len = c.len, step = n / len; for (int i = 0; i < n; i += len) for (int k = 0; k < len / 2; ++k) { const auto u = spectrum[(size_t) (i + k)], v = spectrum[(size_t) (i + k + len / 2)] * twiddle[(size_t) (k * step)]; spectrum[(size_t) (i + k)] = u + v; spectrum[(size_t) (i + k + len / 2)] = u - v; }
                c.len *= 2; return;
            }
            auto& f = ear[(size_t) e].fir[(size_t) next]; double top = 0.0; const int tail = n / 16; for (int i = 0; i < n; ++i) { double v = spectrum[(size_t) i].real() / n; if (i >= n - tail) v *= 0.5 + 0.5 * std::cos (pi * (i - (n - tail)) / tail); f[(size_t) i] = v; top = std::max (top, std::abs (v)); }
            int last = n; while (last > 16 && std::abs (f[(size_t) last - 1]) < 2.0e-5 * top) --last; ear[(size_t) e].length[next] = last;
            c.step = c.len = 0; if (++c.ear < 2) return;
            c.on = false; carved = c.at; isCarved = true; newest = next; firFades = std::max (1, (int) (0.045 * slowRate)); firFade = firFades;
        }

        struct Place { double sx = 0, sy = 0, ex = 0, ey = 0, apart = 1, height = 0, soil = 0.3, mono = 90, tube = 0.5, unit = 0; bool operator== (const Place&) const = default; };
        /** The ground's answer being cut: for which ear, how far, and for which place. */
        struct Cut { bool on = false; int ear = 0, step = 0, len = 0; Place at; Soil soil; };
        struct Spot { double x = 0, y = 0; };

        double rate = 48000.0, slowRate = 6000.0, glide = 1.0, own = 1.0, ground = 0.0, voices = 0.0, lively = 1.0;
        int ch = 2, grid = 64, down = 8, firSize = 0, firMask = 0, histAt = 0, newest = 0, firFade = 0, firFades = 1, gathers = 1, anyRoll = 0;
        std::int64_t now = 0, nextUnasked = -1; std::uint64_t seed = 1; std::uint32_t knocked = 0;
        Controls to; Place place; Soil soil; std::array<Spot, burrows> spot {}; std::array<One, burrows> one {}; std::array<Wave, 128> waves {}; std::array<Event, 192> events {};
        std::array<Ear, 2> ear; std::vector<double> history, left, right, noise; std::vector<std::complex<double>> spectrum, twiddle;
        std::array<Biquad, 5> lowIn; std::array<std::array<Biquad, 5>, 2> lowOut; double lastRoll[2] = { 0, 0 };
        double fastUp = 0, fastDown = 0, slowUp = 0, slowDown = 0, fast = 0, slow = 0, best = 0; bool open = true, fresh = true, sounding = false, isCarved = false; Cut cut; Place carved; int gather = 0, hits = 0;
    };
}
