#pragma once
/*  Tonkori's room simulator (Space > Room Simulator, and the Tonkori room library).

    A rectangular room described by its size, its surfaces and where the sources and microphones
    stand, rendered as a true-stereo impulse response (LL, LR, RL, RR: left source to left
    microphone, left source to right microphone, and so on).

    - Early part: image sources (Allen and Berkley, 1979). Each reflection takes its surface's
      octave-band absorption, the air's absorption over its path (ISO 9613-1) and the microphone's
      pattern toward it.
    - Late part: noise in each octave band, decaying at that band's Eyring time (air included),
      at the diffuse field's statistical level (4 pi c / V of energy per second for a source whose
      direct sound is 1 at 1 m), or at the images' own level over the handover where the room's
      shape keeps them stronger or weaker (within 6 dB). The two microphones' tails are as alike as a diffuse field makes
      them (sin kd / kd for a spaced pair, the patterns' own figure for coincident ones).
    - The early part fades out as the late part fades in, energy for energy, around the room's
      mixing time.
    - Bands are split and summed with zero-phase fourth-order Butterworth pairs, which add back
      exactly to 1.

    No JUCE: the self-tests and the room library use it as is. Deterministic: the same room gives
    the same response, sample for sample.
*/
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tonkori::fx::room
{
    constexpr int bands = 8;
    inline constexpr double bandHz[bands] { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    inline constexpr double piR = 3.14159265358979323846;

    /** A surface finish: random-incidence absorption coefficients per octave, 125 Hz to 16 kHz.
        Published tables stop at 4 or 8 kHz; the top bands repeat the last published value. */
    struct Material { const char* name; std::array<double, bands> a; };

    inline const std::vector<Material>& materials()
    {
        // Values: the absorption-coefficient database of the open-source room-acoustics library
        // pyroomacoustics (MIT licence), docs/presets/RESEARCH-time-space.md section 15.
        static const std::vector<Material> m {
            { "Smooth concrete",        { 0.01, 0.01, 0.02, 0.02, 0.02, 0.05, 0.05, 0.05 } },
            { "Rough concrete",         { 0.02, 0.03, 0.03, 0.03, 0.04, 0.07, 0.07, 0.07 } },
            { "Brick",                  { 0.01, 0.02, 0.02, 0.03, 0.03, 0.04, 0.04, 0.04 } },
            { "Plaster on masonry",     { 0.02, 0.02, 0.03, 0.03, 0.04, 0.05, 0.05, 0.05 } },
            { "Marble or stone",        { 0.01, 0.01, 0.01, 0.02, 0.02, 0.02, 0.02, 0.02 } },
            { "Plasterboard",           { 0.15, 0.10, 0.06, 0.04, 0.04, 0.05, 0.05, 0.05 } },
            { "Wood panelling",         { 0.27, 0.23, 0.22, 0.15, 0.10, 0.07, 0.06, 0.06 } },
            { "Wood floor",             { 0.18, 0.12, 0.10, 0.09, 0.08, 0.07, 0.07, 0.07 } },
            { "Stage floor",            { 0.10, 0.07, 0.06, 0.06, 0.06, 0.06, 0.06, 0.06 } },
            { "Linoleum on concrete",   { 0.02, 0.03, 0.03, 0.03, 0.03, 0.02, 0.02, 0.02 } },
            { "Glass",                  { 0.10, 0.05, 0.04, 0.03, 0.03, 0.03, 0.03, 0.03 } },
            { "Thin carpet",            { 0.02, 0.04, 0.08, 0.20, 0.35, 0.40, 0.40, 0.40 } },
            { "Thick carpet",           { 0.08, 0.24, 0.57, 0.69, 0.71, 0.73, 0.73, 0.73 } },
            { "Heavy curtains",         { 0.12, 0.60, 0.98, 1.00, 1.00, 1.00, 1.00, 1.00 } },
            { "Acoustic ceiling tile",  { 0.49, 0.53, 0.53, 0.75, 0.92, 0.99, 0.99, 0.99 } },
            { "Mineral wool panels",    { 0.22, 0.60, 0.92, 0.90, 0.88, 0.88, 0.88, 0.88 } },
            { "Wooden chairs or pews",  { 0.05, 0.08, 0.10, 0.12, 0.12, 0.12, 0.12, 0.12 } },
            { "Empty upholstered seats",{ 0.49, 0.66, 0.80, 0.88, 0.82, 0.70, 0.70, 0.70 } },
            { "Seated audience",        { 0.72, 0.82, 0.91, 0.93, 0.94, 0.87, 0.87, 0.87 } },
            { "Standing audience",      { 0.26, 0.46, 0.87, 0.99, 0.99, 0.99, 0.99, 0.99 } },
            { "Open doorways or arches",{ 1.00, 1.00, 1.00, 1.00, 1.00, 1.00, 1.00, 1.00 } },   // sound that leaves comes back no more
        };
        return m;
    }

    inline const std::vector<std::string>& micNames()
    {
        static const std::vector<std::string> n { "Spaced omnis, 50 cm", "Near-coincident cardioids", "Crossed figure-eights" };
        return n;
    }

    struct Room
    {
        // defaults: the library's Chamber Music Hall
        double length = 24, width = 14, height = 10;     // metres; the sources stand toward the front, the microphones face them
        int floor = 7, ceiling = 3, walls = 6;            // indices into materials()
        int floorCover = 18, wallCover = 6;               // what covers part of the floor (seats, audience, rugs) and of the walls (windows, panels, curtains, openings)
        double floorCoverage = 62, wallCoverage = 0;      // per cent of each that the cover takes
        double distance = 10;                             // sources to microphones, metres
        double sourceWidth = 4;                           // between the left and right sources, metres
        int mics = 0;                                     // micNames()
        double humidity = 50, temperature = 20;           // per cent, degrees C
    };

    inline double soundSpeed (double tempC) { return 331.3 * std::sqrt (1.0 + tempC / 273.15); }

    /** ISO 9613-1 pure-tone attenuation by the air, dB per metre, at one atmosphere. */
    inline double airDbPerMetre (double f, double tempC, double rhPercent)
    {
        const double T = tempC + 273.15, T0 = 293.15, T01 = 273.16, pr = 1.0;    // pressure ratio pa/pr = 1
        const double C = -6.8346 * std::pow (T01 / T, 1.261) + 4.6151;
        const double h = rhPercent * std::pow (10.0, C) / pr;                    // molar concentration of water vapour, %
        const double frO = pr * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
        const double frN = pr * std::pow (T / T0, -0.5) * (9.0 + 280.0 * h * std::exp (-4.170 * (std::pow (T / T0, -1.0 / 3.0) - 1.0)));
        const double f2 = f * f;
        return 8.686 * f2 * (1.84e-11 / pr * std::sqrt (T / T0)
                             + std::pow (T / T0, -2.5) * (0.01275 * std::exp (-2239.1 / T) / (frO + f2 / frO)
                                                         + 0.1068 * std::exp (-3352.0 / T) / (frN + f2 / frN)));
    }

    /** The air's energy attenuation m, per metre, as in Sabine's and Eyring's 4mV. */
    inline double airM (double f, double tempC, double rh) { return airDbPerMetre (f, tempC, rh) / (10.0 * std::log10 (std::exp (1.0))); }

    using Bands = std::array<double, bands>;

    /** The six surfaces: 0 back wall (x = 0), 1 front wall (x = length), 2 right wall (y = 0),
        3 left wall (y = width), 4 floor, 5 ceiling. Each cover takes its share of the floor or the
        walls; a reflection off a part-covered surface takes the area-weighted mean. */
    struct Surfaces { std::array<double, 6> area {}; std::array<Bands, 6> alpha {}; };

    inline Room clamped (Room r)
    {
        const auto n = (int) materials().size();
        r.length = std::clamp (r.length, 1.5, 120.0);
        r.width = std::clamp (r.width, 1.2, 80.0);
        r.height = std::clamp (r.height, 2.0, 50.0);
        for (int* m : { &r.floor, &r.ceiling, &r.walls, &r.floorCover, &r.wallCover }) *m = std::clamp (*m, 0, n - 1);
        r.floorCoverage = std::clamp (r.floorCoverage, 0.0, 100.0);
        r.wallCoverage = std::clamp (r.wallCoverage, 0.0, 100.0);
        r.distance = std::clamp (r.distance, 0.3, r.length - 0.6);
        r.sourceWidth = std::clamp (r.sourceWidth, 0.0, r.width - 0.6);
        r.mics = std::clamp (r.mics, 0, (int) micNames().size() - 1);
        r.humidity = std::clamp (r.humidity, 10.0, 100.0);
        r.temperature = std::clamp (r.temperature, -20.0, 50.0);
        return r;
    }

    /** uniformAlpha >= 0 (the self-tests): every surface absorbs that much in every band. */
    inline Surfaces surfaces (const Room& in, double uniformAlpha = -1.0)
    {
        const auto r = clamped (in);
        const auto& m = materials();
        Surfaces s;
        s.area = { r.width * r.height, r.width * r.height, r.length * r.height, r.length * r.height, r.length * r.width, r.length * r.width };
        const double fc = r.floorCoverage * 0.01, wc = r.wallCoverage * 0.01;
        for (int b = 0; b < bands; ++b)
        {
            const auto i = (size_t) b;
            for (int w = 0; w < 4; ++w)
                s.alpha[(size_t) w][i] = uniformAlpha >= 0 ? uniformAlpha : (1.0 - wc) * m[(size_t) r.walls].a[i] + wc * m[(size_t) r.wallCover].a[i];
            s.alpha[4][i] = uniformAlpha >= 0 ? uniformAlpha : (1.0 - fc) * m[(size_t) r.floor].a[i] + fc * m[(size_t) r.floorCover].a[i];
            s.alpha[5][i] = uniformAlpha >= 0 ? uniformAlpha : m[(size_t) r.ceiling].a[i];
        }
        return s;
    }

    inline double volume (const Room& in) { const auto r = clamped (in); return r.length * r.width * r.height; }

    /** Reverberation time per band, s: Eyring (eyring = true) or Sabine, the air included. */
    inline Bands decayTimes (const Room& in, bool eyring = true, bool air = true, double uniformAlpha = -1.0)
    {
        const auto r = clamped (in);
        const auto s = surfaces (r, uniformAlpha);
        const double V = volume (r), c = soundSpeed (r.temperature);
        double S = 0;
        for (auto a : s.area) S += a;
        Bands t {};
        for (int b = 0; b < bands; ++b)
        {
            double A = 0;
            for (int w = 0; w < 6; ++w) A += s.area[(size_t) w] * s.alpha[(size_t) w][(size_t) b];
            const double mean = std::min (0.999, A / S);
            const double absorb = eyring ? -S * std::log (1.0 - mean) : A;
            const double m = air ? airM (bandHz[b], r.temperature, r.humidity) : 0.0;
            t[(size_t) b] = 24.0 * std::log (10.0) * V / (c * (absorb + 4.0 * m * V));
        }
        return t;
    }

    /** The mid-frequency figure: the mean of the 500 Hz and 1 kHz bands. */
    inline double midOf (const Bands& t) { return 0.5 * (t[2] + t[3]); }

    using Vec = std::array<double, 3>;

    struct Geometry
    {
        Vec source[2];          // left, right
        Vec mic[2];             // left, right
        Vec axis[2];            // each microphone's pointing direction (unit)
        double order = 0;       // pattern: 0 omni, 0.5 cardioid, 1 figure-eight (gain = 1 - order + order cos)
    };

    /** Where everything stands: the microphones face the sources down the room's length, a little
        off the centre lines so the room's symmetries don't stack reflections. +y is the
        microphones' left. */
    inline Geometry geometry (const Room& in)
    {
        const auto r = clamped (in);
        Geometry g;
        const double spare = r.length - r.distance;
        const double xm = 0.42 * spare, xs = xm + r.distance;
        const double yc = 0.5 * r.width;
        const double zs = std::min (1.6, 0.62 * r.height), zm = std::min (1.35, 0.52 * r.height);
        g.source[0] = { xs, yc + 0.5 * r.sourceWidth, zs };
        g.source[1] = { xs, yc - 0.5 * r.sourceWidth, zs };
        double spacing = 0.5, angle = 0.0;
        if (r.mics == 1) { spacing = 0.17; angle = 55.0; g.order = 0.5; }
        if (r.mics == 2) { spacing = 0.0;  angle = 45.0; g.order = 1.0; }
        g.mic[0] = { xm, yc + 0.5 * spacing, zm };
        g.mic[1] = { xm, yc - 0.5 * spacing, zm };
        const double a = angle * piR / 180.0;
        g.axis[0] = { std::cos (a), std::sin (a), 0.0 };
        g.axis[1] = { std::cos (a), -std::sin (a), 0.0 };
        return g;
    }

    struct Options
    {
        bool early = true, late = true, air = true;
        double maxSeconds = 12.0;
        double earlyEndSeconds = -1.0;     // where the early part has handed over; < 0: from the room's volume
        bool split = true;                 // false: no band filters (every surface must then be flat)
        bool crossfade = true;             // false (self-tests): images up to earlyEnd at full level, the late part from the start
        double uniformAlpha = -1.0;        // >= 0 (self-tests): every surface absorbs that much in every band
        bool match = true;                 // the late part's level matched to the images' over the handover (else the diffuse field's)
    };

    /** When the image sources hand over to the late part: twice the mixing time (sqrt V ms),
        30 to 150 ms, and never before 10 ms after the direct sound. */
    inline double earlyEnd (const Room& in, const Options& o = {})
    {
        const auto r = clamped (in);
        if (o.earlyEndSeconds >= 0) return o.earlyEndSeconds;
        const double direct = (r.distance + 0.6) / soundSpeed (r.temperature);
        return std::max (direct + 0.010, std::clamp (2.0 * std::sqrt (volume (r)) * 0.001, 0.030, 0.150));
    }

    /** The response's length: the longest band's decay plus a tenth, at most maxSeconds. */
    inline double lengthSeconds (const Room& in, const Options& o = {})
    {
        const auto t = decayTimes (in, true, o.air, o.uniformAlpha);
        double m = 0;
        for (auto v : t) m = std::max (m, v);
        return std::min (o.maxSeconds, std::max (0.25, 1.1 * m + earlyEnd (in, o)));
    }

    namespace detail
    {
        struct Rng
        {
            uint64_t s;
            explicit Rng (uint64_t seed) : s (seed ? seed : 0x9E3779B97F4A7C15ull) {}
            double uniform() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return (double) ((s * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0); }
            double unit() { return (uniform() * 2.0 - 1.0) * 1.7320508075688772; }   // variance 1
        };

        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
            static Biquad butter (double fc, double rate, bool high, double Q = 0.7071067811865476)
            {
                const double w = 2.0 * piR * std::min (fc, 0.45 * rate) / rate, cw = std::cos (w), al = std::sin (w) / (2.0 * Q);
                const double a0 = 1.0 + al;
                Biquad q;
                if (high) { q.b0 = (1.0 + cw) * 0.5; q.b1 = -(1.0 + cw); q.b2 = q.b0; }
                else      { q.b0 = (1.0 - cw) * 0.5; q.b1 = 1.0 - cw;    q.b2 = q.b0; }
                q.b0 /= a0; q.b1 /= a0; q.b2 /= a0; q.a1 = -2.0 * cw / a0; q.a2 = (1.0 - al) / a0;
                return q;
            }
            /** Forward, then backward: zero phase, magnitude squared. */
            void zeroPhase (std::vector<double>& x) const
            {
                auto pass = [this] (auto first, auto last)
                {
                    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                    for (auto it = first; it != last; ++it)
                    {
                        const double in = *it, y = b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                        x2 = x1; x1 = in; y2 = y1; y1 = y; *it = y;
                    }
                };
                pass (x.begin(), x.end());
                pass (x.rbegin(), x.rend());
            }
        };

        /** A fourth-order Butterworth low- or high-pass, run forward and backward: zero phase, and
            the low and high halves of a crossover add back to exactly 1 (|LP|^2 + |HP|^2 = 1). */
        inline void butter4ZeroPhase (std::vector<double>& x, double fc, double rate, bool high)
        {
            Biquad::butter (fc, rate, high, 0.5411961001461970).zeroPhase (x);
            Biquad::butter (fc, rate, high, 1.3065629648763766).zeroPhase (x);
        }

        /** Sums the bands: low band + HP(next ...), LP and HP at each crossover, zero phase. */
        inline std::vector<double> sumBands (std::vector<std::vector<double>>& b, double rate)
        {
            auto acc = std::move (b[(size_t) bands - 1]);
            for (int k = bands - 2; k >= 0; --k)
            {
                const double fc = std::sqrt (bandHz[k] * bandHz[k + 1]);
                if (fc >= 0.45 * rate) { for (size_t i = 0; i < acc.size(); ++i) acc[i] += b[(size_t) k][i]; continue; }
                butter4ZeroPhase (acc, fc, rate, true);
                butter4ZeroPhase (b[(size_t) k], fc, rate, false);
                for (size_t i = 0; i < acc.size(); ++i) acc[i] += b[(size_t) k][i];
            }
            return acc;
        }

        inline double dot (const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    }

    using Ir = std::vector<std::vector<double>>;    // LL, LR, RL, RR

    /** What a render decided, for the status line and the self-tests. */
    struct RenderInfo
    {
        double handoverFrom = 0, handoverTo = 0;    // s: the early part fades out as the late part fades in
        Bands lateMatch {};                         // the late part's level against the diffuse field's (1 = equal), per band, per source mean
        Bands decay {};                             // Eyring, s
        double seconds = 0;
    };

    /** Renders the room. Sample i is i / rate seconds after the sources sound. */
    inline Ir render (const Room& in, double rate, const Options& o = {}, RenderInfo* info = nullptr)
    {
        using namespace detail;
        const auto r = clamped (in);
        const auto g = geometry (r);
        const auto surf = surfaces (r, o.uniformAlpha);
        const auto T = decayTimes (r, true, o.air, o.uniformAlpha);
        const double c = soundSpeed (r.temperature), V = volume (r);
        const double tEnd = earlyEnd (r, o), tStart = std::max (0.5 * tEnd, tEnd - 0.06);
        const size_t pad = 4096;
        const size_t n = (size_t) std::ceil (lengthSeconds (r, o) * rate);
        const size_t total = n + pad;

        Bands m {}, beta[6] {};
        for (int b = 0; b < bands; ++b)
        {
            m[(size_t) b] = o.air ? airM (bandHz[b], r.temperature, r.humidity) : 0.0;
            for (int w = 0; w < 6; ++w) beta[w][(size_t) b] = std::sqrt (std::max (0.0, 1.0 - surf.alpha[(size_t) w][(size_t) b]));
        }
        const double L[3] { r.length, r.width, r.height };
        auto pattern = [&] (int mic, const Vec& u) { return (1.0 - g.order) + g.order * dot (g.axis[mic], u); };
        auto fadeOut = [&] (double t) { if (! o.crossfade) return t <= tEnd ? 1.0 : 0.0; const double x = std::clamp ((t - tStart) / (tEnd - tStart), 0.0, 1.0); return std::cos (0.5 * piR * x); };
        auto fadeIn = [&] (double t) { if (! o.crossfade) return 1.0; const double x = std::clamp ((t - tStart) / (tEnd - tStart), 0.0, 1.0); return std::sin (0.5 * piR * x); };

        // the diffuse field's level, and how alike the two microphones' tails are, per band
        const double diffuse = std::sqrt ((1.0 - g.order) * (1.0 - g.order) + g.order * g.order / 3.0);
        Bands rho {};
        {
            const double d = std::sqrt (std::pow (g.mic[0][1] - g.mic[1][1], 2.0));
            const double a = 1.0 - g.order, b1 = g.order, cosAng = detail::dot (g.axis[0], g.axis[1]);
            const double coincident = (a * a + b1 * b1 * cosAng / 3.0) / (a * a + b1 * b1 / 3.0);
            for (int b = 0; b < bands; ++b)
            {
                const double kd = 2.0 * piR * bandHz[b] * d / c;
                rho[(size_t) b] = coincident * (kd > 1e-9 ? std::sin (kd) / kd : 1.0);
            }
        }

        Ir out (4);
        if (info != nullptr)
        {
            *info = {};
            info->handoverFrom = tStart; info->handoverTo = tEnd; info->decay = T; info->seconds = (double) n / rate;
        }
        for (int src = 0; src < 2; ++src)
        {
            std::vector<std::vector<double>> pair[2];
            for (int mic = 0; mic < 2; ++mic)
                pair[mic].assign ((size_t) bands, std::vector<double> (total, 0.0));

            // every image of this source within tReach of the microphone, with its band amplitudes
            auto walk = [&] (int mic, double tReach, auto&& use)
            {
                const Vec& sp = g.source[src];
                const Vec& mp = g.mic[mic];
                const double reach = c * tReach;
                int N[3];
                for (int k = 0; k < 3; ++k) N[k] = (int) std::ceil (reach / (2.0 * L[k])) + 1;
                const int most = 2 * std::max ({ N[0], N[1], N[2] }) + 2;
                std::vector<Bands> pw[6];          // beta^count, per surface
                for (int w = 0; w < 6; ++w)
                {
                    pw[w].resize ((size_t) most + 1);
                    for (int b = 0; b < bands; ++b)
                    {
                        double v = 1.0;
                        for (int k = 0; k <= most; ++k) { pw[w][(size_t) k][(size_t) b] = v; v *= beta[w][(size_t) b]; }
                    }
                }
                Bands amp {};
                for (int px = 0; px < 2; ++px) for (int nx = -N[0]; nx <= N[0]; ++nx)
                {
                    const double ix = (1 - 2 * px) * sp[0] + 2.0 * nx * L[0], dx = ix - mp[0];
                    if (std::abs (dx) > reach) continue;
                    const int rx0 = std::abs (nx - px), rx1 = std::abs (nx);
                    for (int py = 0; py < 2; ++py) for (int ny = -N[1]; ny <= N[1]; ++ny)
                    {
                        const double iy = (1 - 2 * py) * sp[1] + 2.0 * ny * L[1], dy = iy - mp[1];
                        if (dx * dx + dy * dy > reach * reach) continue;
                        const int ry0 = std::abs (ny - py), ry1 = std::abs (ny);
                        for (int pz = 0; pz < 2; ++pz) for (int nz = -N[2]; nz <= N[2]; ++nz)
                        {
                            const double iz = (1 - 2 * pz) * sp[2] + 2.0 * nz * L[2], dz = iz - mp[2];
                            const double d2 = dx * dx + dy * dy + dz * dz;
                            if (d2 > reach * reach) continue;
                            const double d = std::max (0.05, std::sqrt (d2)), t = d / c;
                            const int rz0 = std::abs (nz - pz), rz1 = std::abs (nz);
                            const Vec u { dx / d, dy / d, dz / d };
                            const double gain = pattern (mic, u) / d;
                            for (int b = 0; b < bands; ++b)
                                amp[(size_t) b] = gain * std::exp (-0.5 * m[(size_t) b] * d)
                                                * pw[0][(size_t) rx0][(size_t) b] * pw[1][(size_t) rx1][(size_t) b]
                                                * pw[2][(size_t) ry0][(size_t) b] * pw[3][(size_t) ry1][(size_t) b]
                                                * pw[4][(size_t) rz0][(size_t) b] * pw[5][(size_t) rz1][(size_t) b];
                            use (t, amp);
                        }
                    }
                }
            };

            if (o.early)
                for (int mic = 0; mic < 2; ++mic)
                {
                    auto& dest = pair[mic];
                    walk (mic, tEnd, [&] (double t, const Bands& amp)
                    {
                        const size_t at = pad + (size_t) std::llround (t * rate);
                        const double f = fadeOut (t);
                        if (at >= total || f == 0.0) return;
                        for (int b = 0; b < bands; ++b) dest[(size_t) b][at] += amp[(size_t) b] * f;
                    });
                }

            // The late part's level: the diffuse field's, unless the images themselves carry more or
            // less energy over the handover and a little after it (a low, flat room keeps its sideways
            // reflections longer than a diffuse field would); then the images' own, within 6 dB.
            Bands match;
            match.fill (1.0);
            if (o.late && o.match)
            {
                const double tB = std::max (2.0 * tEnd, tEnd + 0.05);
                Bands found {};
                for (int mic = 0; mic < 2; ++mic)
                    walk (mic, tB, [&] (double t, const Bands& amp)
                    {
                        if (t < tStart) return;
                        for (int b = 0; b < bands; ++b) found[(size_t) b] += amp[(size_t) b] * amp[(size_t) b];
                    });
                const double perSecond = 4.0 * piR * c / V * diffuse * diffuse;
                for (int b = 0; b < bands; ++b)
                {
                    const double k2 = -6.0 * std::log (10.0) / T[(size_t) b];        // energy decay rate
                    const double expected = 2.0 * perSecond * (std::exp (k2 * tB) - std::exp (k2 * tStart)) / k2;
                    if (expected > 0 && found[(size_t) b] > 0)
                        match[(size_t) b] = std::sqrt (std::clamp (found[(size_t) b] / expected, 0.25, 4.0));
                }
            }
            if (info != nullptr)
                for (int b = 0; b < bands; ++b) info->lateMatch[(size_t) b] += 0.5 * match[(size_t) b];

            if (o.late)
            {
                const double level = std::sqrt (4.0 * piR * c / (V * rate)) * diffuse;
                const size_t from = o.crossfade ? (size_t) std::floor (tStart * rate) : 0;
                for (int b = 0; b < bands; ++b)
                {
                    Rng ra (0xA5A5u + (uint64_t) src * 7919u + (uint64_t) b * 104729u), rb (0x5A5Au + (uint64_t) src * 15485863u + (uint64_t) b * 32452843u);
                    const double k = -3.0 * std::log (10.0) / T[(size_t) b], p = rho[(size_t) b], q = std::sqrt (std::max (0.0, 1.0 - p * p));
                    const double lb = level * match[(size_t) b];
                    for (size_t i = from; i < n; ++i)
                    {
                        const double t = (double) i / rate;
                        const double e = lb * std::exp (k * t) * fadeIn (t);
                        const double na = ra.unit(), nb = rb.unit();
                        pair[0][(size_t) b][pad + i] += e * na;
                        pair[1][(size_t) b][pad + i] += e * (p * na + q * nb);
                    }
                }
            }

            for (int mic = 0; mic < 2; ++mic)
            {
                std::vector<double> sum;
                if (o.split) sum = sumBands (pair[mic], rate);
                else { sum = std::move (pair[mic][3]); }       // flat surfaces: every band is the same
                std::vector<double> ch (sum.begin() + (long) pad, sum.end());
                const size_t fade = std::min (ch.size(), (size_t) (0.05 * (double) ch.size()) + 1);
                for (size_t i = 0; i < fade; ++i) ch[ch.size() - 1 - i] *= 0.5 - 0.5 * std::cos (piR * (double) i / (double) fade);
                out[(size_t) (src * 2 + mic)] = std::move (ch);
            }
        }
        return out;
    }

    /** The Tonkori room library: rooms whose decay sits inside what is published for their kind
        (docs/presets/RESEARCH-time-space.md, sections 2 and 15). Each is also a Space preset of the
        same name; group 120 checks they agree and measures each. */
    struct LibraryRoom
    {
        const char* name;
        const char* category;
        double publishedLow, publishedHigh;     // s, mid frequencies
        const char* published;
        Room room;
    };

    inline const std::vector<LibraryRoom>& library()
    {
        auto make = [] (double L, double W, double H, int floor, int ceiling, int walls, int floorCover, double floorCoverage,
                        int wallCover, double wallCoverage, double distance, double sources, int mics)
        {
            Room r;
            r.length = L; r.width = W; r.height = H;
            r.floor = floor; r.ceiling = ceiling; r.walls = walls;
            r.floorCover = floorCover; r.floorCoverage = floorCoverage;
            r.wallCover = wallCover; r.wallCoverage = wallCoverage;
            r.distance = distance; r.sourceWidth = sources; r.mics = mics;
            return r;
        };
        static const std::vector<LibraryRoom> rooms {
            { "Vocal Booth", "Vocals", 0.10, 0.30, "Studios and booths: under 0.3 s; very soft rooms 0.2 to 0.25 s",
              make (2.0, 1.6, 2.4, 7, 14, 6, 12, 0, 15, 3, 0.6, 0, 1) },
            { "Mixing Room", "Recording & Mics", 0.30, 0.45, "Critical listening rooms: shorter than a home's; about 0.4 s for a typical one",
              make (6, 4.5, 2.8, 7, 5, 5, 12, 40, 15, 30, 2.0, 1.6, 1) },
            { "Living Room", "Post & Dialogue", 0.29, 0.50, "Furnished living rooms: about 0.5 s; 0.29 s on average in one survey",
              make (5.5, 4, 2.5, 7, 5, 5, 17, 25, 13, 20, 2.5, 1.5, 0) },
            { "School Classroom", "Post & Dialogue", 0.30, 0.60, "Classrooms: no more than 0.6 s unoccupied",
              make (9, 7, 3, 9, 14, 5, 16, 50, 10, 15, 4, 2, 0) },
            { "Meeting Room", "Post & Dialogue", 0.50, 0.70, "Meeting rooms: 0.5 to 0.7 s",
              make (7, 5, 2.8, 11, 5, 5, 16, 20, 13, 22, 3, 1.5, 0) },
            { "Open-Plan Office", "Post & Dialogue", 0.90, 1.10, "Offices, libraries, flats: 0.9 to 1.1 s",
              make (20, 14, 3, 11, 5, 5, 16, 10, 15, 34, 6, 3, 0) },
            { "Lecture Hall", "Post & Dialogue", 0.70, 1.00, "Lecture halls: 0.7 to 1.0 s",
              make (18, 14, 6, 9, 5, 3, 17, 60, 15, 26, 8, 3, 0) },
            { "Cinema Auditorium", "Post & Dialogue", 0.80, 1.20, "Cinemas: 0.8 to 1.2 s",
              make (22, 15, 8, 12, 5, 6, 17, 70, 13, 0, 10, 6, 0) },
            { "Drama Theatre", "Post & Dialogue", 0.90, 1.10, "Live theatre: about 1.0 s",
              make (20, 18, 10, 7, 3, 6, 18, 70, 18, 14, 9, 4, 0) },
            { "Chamber Music Hall", "Strings & Orchestral", 1.00, 1.50, "Chamber music: 1.0 to 1.5 s",
              make (24, 14, 10, 7, 3, 6, 18, 62, 6, 0, 10, 4, 0) },
            { "Opera House", "Strings & Orchestral", 1.30, 1.60, "Opera: 1.3 to 1.6 s",
              make (30, 26, 18, 7, 3, 6, 18, 80, 18, 17, 14, 8, 0) },
            { "Full Concert Hall", "Strings & Orchestral", 1.70, 2.00, "Concert halls, occupied: 1.7 to 2.0 s",
              make (40, 26, 17, 8, 3, 6, 18, 71, 18, 5, 16, 8, 0) },
            { "Music Church", "Strings & Orchestral", 1.50, 1.80, "Churches for music: 1.5 to 1.8 s at 500 Hz",
              make (30, 14, 14, 4, 3, 3, 18, 60, 20, 17, 12, 4, 0) },
            { "School Gymnasium", "Post & Dialogue", 1.50, 1.80, "Gymnasiums: 1.5 to 1.8 s at 500 Hz",
              make (34, 20, 8, 7, 5, 2, 16, 0, 15, 44, 12, 4, 0) },
            { "Small Arena", "Post & Dialogue", 1.80, 2.20, "Small arenas: about 2.0 s",
              make (60, 45, 18, 0, 5, 1, 18, 60, 18, 39, 20, 8, 0) },
            { "Large Arena", "Post & Dialogue", 2.50, 3.00, "Large arenas: about 2.75 s",
              make (100, 75, 30, 0, 5, 1, 18, 60, 18, 53, 30, 12, 0) },
            { "Stone Church", "Strings & Orchestral", 2.50, 4.50, "Large churches, very hard rooms: 2.5 to 4.5 s",
              make (40, 18, 18, 4, 3, 4, 16, 50, 20, 20, 14, 4, 0) },
            { "Stone Cathedral", "Strings & Orchestral", 6.00, 9.00, "Cathedrals: past 6 s",
              make (100, 35, 30, 4, 4, 4, 16, 20, 20, 19, 20, 6, 0) },
        };
        return rooms;
    }
}
