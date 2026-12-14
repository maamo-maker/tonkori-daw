// Included by EngineSelfTest.cpp, after MiniaturesTests.inc. Groups 151 to 156: each Tonkori Miniature measured
// against what its description states (docs/prompts/BUILD64-MINIATURES.md; the figures are in each DSP header).
// 151 Earthshine, 152 Permeance, 153 Springtide, 154 Escapement, 155 Noctiluca, 156 Palimpsest.

#include "fx/EarthshineDsp.h"
#include "fx/PermeanceDsp.h"
#include "fx/SpringtideDsp.h"

namespace minieffects
{
    using namespace minitest;
    constexpr double piD = juce::MathConstants<double>::pi;

    /** The amplitude of a sine at f in x[from, to) (a lock-in over a whole number of cycles where it can). */
    inline double amplitudeAt (const std::vector<double>& x, double f, size_t from, size_t to, double sr = rate)
    {
        to = std::min (to, x.size());
        const double cycles = std::floor ((double) (to - from) * f / sr);
        if (cycles >= 1.0) to = from + (size_t) std::llround (cycles * sr / f);
        double c = 0, s = 0;
        for (size_t i = from; i < to; ++i)
        {
            const double ph = 2.0 * piD * f * (double) i / sr;
            c += x[i] * std::cos (ph);
            s += x[i] * std::sin (ph);
        }
        return 2.0 * std::sqrt (c * c + s * s) / (double) (to - from);
    }

    /** The lag (in samples, between samples by a parabola) where y best matches x, searched in [lo, hi]. */
    inline double bestLag (const std::vector<double>& x, const std::vector<double>& y, int lo, int hi, size_t from = 0, size_t len = 48000)
    {
        double best = -1e300;
        int at = lo;
        std::vector<double> c ((size_t) (hi - lo + 1));
        for (int L = lo; L <= hi; ++L)
        {
            double s = 0;
            for (size_t i = from; i < from + len && i + (size_t) L < y.size(); ++i) s += x[i] * y[i + (size_t) L];
            c[(size_t) (L - lo)] = s;
            if (s > best) { best = s; at = L; }
        }
        const int k = at - lo;
        if (k <= 0 || k >= (int) c.size() - 1) return at;
        const double a = c[(size_t) k - 1], b = c[(size_t) k], d = c[(size_t) k + 1];
        const double den = a - 2.0 * b + d;
        return at + (std::abs (den) > 1e-300 ? 0.5 * (a - d) / den : 0.0);
    }

    /** Where a delayed, filtered copy of x sits in y: the centre of the cross-correlation's energy in [lo, hi] (robust
        for band-limited sound, whose correlation rings at its centre frequency). */
    inline double centreLag (const std::vector<double>& x, const std::vector<double>& y, int lo, int hi, size_t from, size_t len)
    {
        double sw = 0, swl = 0;
        for (int L = lo; L <= hi; ++L)
        {
            double s = 0;
            for (size_t i = from; i < from + len && i + (size_t) L < y.size(); ++i) s += x[i] * y[i + (size_t) L];
            sw += s * s; swl += s * s * L;
        }
        return sw > 0 ? swl / sw : 0.0;
    }

    //==============================================================================
    inline void earthshine()
    {
        namespace es = tonkori::fx::earthshine;
        const juce::String E = "Earthshine";
        const int n = (int) rate * 4;
        const auto xl = source (n, 41), xr = source (n, 42);

        // ===== 1 m: the input itself, bit for bit, whatever Weather and Return
        {
            auto p = make ("fx.earthshine");
            if (p == nullptr) { check (false, "Earthshine is built"); return; }
            set (*p, "dist", 1.0f); set (*p, "weather", 60.0f); set (*p, "return", 80.0f); set (*p, "mix", 100.0f);
            auto l = xl, r = xr;
            run (*p, l, r);
            check (l == xl && r == xr, E + ": at 1 m the output is the input, bit for bit (Weather 60 %, Return 80 %)");
        }

        // ===== arrival: (d - 1 m) / 343.2 m/s, within one sample, at 10, 100 and 343.2 m (the air filter's delay taken out)
        {
            juce::StringArray got;
            bool ok = true;
            for (double d : { 10.0, 100.0, 343.2 })
            {
                auto p = make ("fx.earthshine");
                set (*p, "dist", (float) d);
                auto l = xl, r = xr;
                run (*p, l, r);
                const double want = (d - 1.0) / es::soundSpeed * rate;
                const double lag = bestLag (xl, l, (int) want - 20, (int) want + 20, 1000, 24000);
                ok = ok && std::abs (lag - want) <= 1.0;
                got.add (juce::String (d, 1) + " m: " + juce::String (lag, 2) + " for " + juce::String (want, 2));
            }
            check (ok, E + ": arrival within one sample of (d - 1 m) / 343.2 m/s (" + got.joinIntoString ("; ") + ")");
        }

        // ===== the air's top-end loss at 1 km: within 0.5 dB of ISO 9613-1 (20 °C, 50 % relative humidity) at 1, 2, 4 kHz
        {
            juce::StringArray got;
            bool ok = true;
            for (double f : { 1000.0, 2000.0, 4000.0 })
            {
                auto p = make ("fx.earthshine");
                set (*p, "dist", 1000.0f);
                auto l = tone ((int) rate * 5, f, 0.5), r = l;
                run (*p, l, r);
                const double db = 20.0 * std::log10 (amplitudeAt (l, f, (size_t) (rate * 3.5), (size_t) (rate * 4.9)) / 0.5);
                const double want = -tonkori::fx::room::airDbPerMetre (f, 20.0, 50.0) * 999.0;
                ok = ok && std::abs (db - want) <= 0.5;
                got.add (juce::String (f / 1000.0, 0) + " kHz " + juce::String (db, 2) + " dB for " + juce::String (want, 2));
            }
            check (ok, E + ": at 1 km the air takes the top end within 0.5 dB of ISO 9613-1 (" + got.joinIntoString ("; ") + ")");
        }

        // ===== the telephone line: -3 dB at 300 and 3,400 Hz within 10 % (Exact: the stated band)
        {
            auto levelAt = [&] (double f)
            {
                auto p = make ("fx.earthshine");
                set (*p, "dist", 10000.0f); set (*p, "exact", 1.0f);
                auto l = tone ((int) (rate * 0.6), f, 0.5), r = l;
                run (*p, l, r);
                return 20.0 * std::log10 (std::max (1e-12, amplitudeAt (l, f, (size_t) (rate * 0.2), (size_t) (rate * 0.6)) / 0.5));
            };
            const double ref = levelAt (1000.0);
            auto edge = [&] (double lo, double hi, bool rising)
            {
                for (int k = 0; k < 18; ++k)
                {
                    const double mid = std::sqrt (lo * hi);
                    const bool above = levelAt (mid) - ref > -3.0;
                    if (above == rising) hi = mid; else lo = mid;
                }
                return std::sqrt (lo * hi);
            };
            const double low = edge (100.0, 1000.0, true), high = edge (1500.0, 3990.0, false);
            check (std::abs (low / 300.0 - 1.0) <= 0.10 && std::abs (high / 3400.0 - 1.0) <= 0.10,
                   E + ": on the line, -3 dB at " + juce::String (low, 0) + " Hz and " + juce::String (high, 0) + " Hz (300 and 3,400 within 10 %)");
        }

        // ===== the Moon: the return 2.5644 s later, within 1 ms; the far end hears it 1.2822 s later
        {
            auto p = make ("fx.earthshine");
            set (*p, "dist", (float) es::moon); set (*p, "return", 100.0f); set (*p, "mix", 100.0f);
            const int m = (int) (rate * 3.2);
            auto burst = source (m, 51);
            for (size_t i = (size_t) (rate * 0.4); i < burst.size(); ++i) burst[i] = 0.0;
            auto l = burst, r = burst;
            run (*p, l, r);
            const double back = centreLag (burst, l, (int) (rate * 2.554), (int) (rate * 2.575), 0, (size_t) (rate * 0.4)) / rate;
            const double there = centreLag (burst, l, (int) (rate * 1.272), (int) (rate * 1.293), 0, (size_t) (rate * 0.4)) / rate;
            check (std::abs (back - 2.0 * es::moon / es::light) <= 0.001 && std::abs (there - es::moon / es::light) <= 0.001,
                   E + ": at the Moon the far end hears it " + juce::String (there, 5) + " s later and the reply comes back " + juce::String (back, 5)
                       + " s later (1.2822 and 2.5644, within 1 ms)");
        }

        // ===== static only when Weather is above zero: silence in, silence out on the line, shortwave and the Moon
        {
            bool silentAtZero = true, staticAbove = true;
            for (float d : { 10000.0f, 2.0e6f, (float) es::moon })
            {
                for (float w : { 0.0f, 50.0f })
                {
                    auto p = make ("fx.earthshine");
                    set (*p, "dist", d); set (*p, "weather", w);
                    std::vector<double> l ((size_t) rate * 2, 0.0), r = l;
                    run (*p, l, r);
                    double peak = 0;
                    for (auto v : l) peak = std::max (peak, std::abs (v));
                    if (w == 0.0f) silentAtZero = silentAtZero && peak == 0.0;
                    else staticAbove = staticAbove && peak > 1.0e-4;
                }
            }
            check (silentAtZero && staticAbove, E + ": no static at Weather zero (silence in, silence out on the line, shortwave and the Moon); static above zero");
        }
    }


    /** A tone's frequency from the advance of its phase between two windows (lock-in at f0; the windows' distance
        apart must keep the advance within half a cycle of f0's). */
    inline double frequencyBetween (const std::vector<double>& y, double f0, size_t a, size_t b, size_t win, double sr = rate)
    {
        auto phaseAt = [&] (size_t at)
        {
            double c = 0, s = 0;
            for (size_t i = at; i < at + win; ++i) { const double ph = 2.0 * piD * f0 * (double) i / sr; c += y[i] * std::cos (ph); s += y[i] * std::sin (ph); }
            return std::atan2 (-s, c);
        };
        double d = phaseAt (b) - phaseAt (a);
        while (d > piD) d -= 2.0 * piD;
        while (d < -piD) d += 2.0 * piD;
        return f0 + d / (2.0 * piD * (double) (b - a) / sr);
    }

    inline double correlation (const std::vector<double>& a, const std::vector<double>& b)
    {
        double ab = 0, aa = 0, bb = 0;
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
        return aa > 0 && bb > 0 ? ab / std::sqrt (aa * bb) : 0.0;
    }

    //==============================================================================
    inline void permeance()
    {
        namespace pm = tonkori::fx::permeance;
        const juce::String P = "Permeance";
        auto machine = [&] (float speed, float wear)
        {
            auto p = make ("fx.permeance");
            set (*p, "exact", 1.0f); set (*p, "speed", speed); set (*p, "wear", wear); set (*p, "level", -12.0f); set (*p, "mix", 100.0f);
            return p;
        };
        if (fx::create ("fx.permeance") == nullptr) { check (false, "Permeance is built"); return; }

        // ===== Half: one octave down, exactly (the windows two wow cycles apart, so the wow cancels)
        {
            auto p = machine (19.05f, 0.0f);
            auto l = tone ((int) (rate * 5.6), 1000.0, 0.3), r = l;
            const int pressB = (int) (rate * 1.0 / block);
            run (*p, l, r, [&] (int b) { if (b == pressB) asMini (p.get())->hold ("half", true); });
            const size_t a = (size_t) (rate * 1.5), b = a + (size_t) std::llround (2.0 / pm::wowHz * rate);
            const double f = frequencyBetween (l, 500.0, a, b, (size_t) (rate * 0.05));
            const double cents = 1200.0 * std::log2 (f / 500.0);
            check (std::abs (cents) < 0.1, P + ": Half plays a 1 kHz tone at " + juce::String (f, 4) + " Hz, " + juce::String (cents, 3) + " cents from an octave down (within 0.1)");
        }

        // ===== Reverse: what the tape played, backwards (correlation above 0.99)
        {
            const int n = (int) (rate * 3.0);
            auto x = source (n, 61);
            {
                // band-limited to 2 kHz, so a fraction of a sample between the heads does not count
                std::array<tonkori::fx::mini::Biquad, 2> lp;
                for (int k = 0; k < 2; ++k) lp[(size_t) k].lowpass (2000.0, tonkori::fx::mini::butterQ (4, k), rate);
                for (auto& v : x) v = lp[1].process (lp[0].process (v));
            }
            auto ref = machine (38.1f, 0.0f), rev = machine (38.1f, 0.0f);
            auto la = x, ra = x, lb = x, rb = x;
            const int pressB = 188;
            const size_t P0 = (size_t) pressB * block;
            run (*ref, la, ra);
            run (*rev, lb, rb, [&] (int b) { if (b == pressB) asMini (rev.get())->hold ("reverse", true); });
            // in 25 ms pieces, each matched within 10 samples (the wow moves the two heads apart by a few samples)
            double sum = 0;
            int pieces = 0;
            for (size_t k0 = (size_t) (rate * 0.05); k0 + 1200 < (size_t) (rate * 0.6); k0 += 1200, ++pieces)
            {
                double best = -1;
                for (int lag = -10; lag <= 10; ++lag)
                {
                    std::vector<double> back, played;
                    for (size_t k = k0; k < k0 + 1200; ++k) { back.push_back (lb[P0 + k]); played.push_back (la[(size_t) ((long) P0 - (long) k + lag)]); }
                    best = std::max (best, correlation (back, played));
                }
                sum += best;
            }
            const double c = sum / std::max (1, pieces);
            check (c > 0.99, P + ": Reverse plays the tape backwards from where it was (correlation " + juce::String (c, 4) + " with what it played, reversed, in 25 ms pieces)");
        }

        // ===== the head bump: its frequency doubles when Speed doubles
        {
            auto bumpAt = [&] (float speed)
            {
                double bestF = 0, best = -1e9;
                std::vector<std::pair<double, double>> pts;
                for (int k = 0; k <= 48; ++k)
                {
                    const double f = 6.0 * std::pow (250.0 / 6.0, k / 48.0);
                    auto p = machine (speed, 0.0f);
                    auto l = tone ((int) (rate * 1.2), f, 0.1), r = l;
                    run (*p, l, r);
                    const double db = 20.0 * std::log10 (amplitudeAt (l, f, (size_t) (rate * 0.6), (size_t) (rate * 1.2)) / 0.1);
                    pts.push_back ({ f, db });
                    if (db > best) { best = db; bestF = f; }
                }
                for (size_t k = 1; k + 1 < pts.size(); ++k)
                    if (pts[k].first == bestF)
                    {
                        const double a = pts[k - 1].second, b = pts[k].second, c = pts[k + 1].second;
                        const double den = a - 2 * b + c;
                        const double off = std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
                        return bestF * std::pow (250.0 / 6.0, off / 48.0);
                    }
                return bestF;
            };
            const double f1 = bumpAt (9.525f), f2 = bumpAt (19.05f);
            check (std::abs (f2 / f1 - 2.0) < 0.1, P + ": the head bump at " + juce::String (f1, 1) + " Hz at 9.53 cm/s and " + juce::String (f2, 1)
                                                    + " Hz at 19.05 cm/s (it doubles, within 5 %)");
        }

        // ===== wow and flutter on a 3,150 Hz tone: the unweighted RMS each Wear states, within 10 %
        {
            juce::StringArray got;
            bool ok = true;
            for (float wear : { 0.0f, 50.0f, 100.0f })
            {
                auto p = machine (19.05f, wear);
                set (*p, "level", -6.0f);
                const int n = (int) (rate * 22.0);
                auto l = tone (n, 3150.0, 0.3), r = l;
                run (*p, l, r);
                // the tone's phase each millisecond, from a lock-in smoothed over 4 ms
                std::vector<double> ph;
                const int hop = 48;
                double prev = 0, unwrapped = 0;
                for (int i = (int) (rate * 2.0); i + 192 < n; i += hop)
                {
                    double c = 0, s = 0;
                    for (int k = 0; k < 192; ++k)
                    {
                        const double w = 0.5 - 0.5 * std::cos (2.0 * piD * (k + 0.5) / 192.0);
                        const double a = 2.0 * piD * 3150.0 * (double) (i + k) / rate;
                        c += w * l[(size_t) (i + k)] * std::cos (a); s += w * l[(size_t) (i + k)] * std::sin (a);
                    }
                    const double phi = std::atan2 (-s, c);
                    if (! ph.empty()) { double d = phi - prev; while (d > piD) d -= 2 * piD; while (d < -piD) d += 2 * piD; unwrapped += d; }
                    prev = phi;
                    ph.push_back (unwrapped);
                }
                double sum = 0, sum2 = 0;
                const int m = (int) ph.size() - 1;
                for (int k = 0; k < m; ++k)
                {
                    const double dev = (ph[(size_t) k + 1] - ph[(size_t) k]) / (2.0 * piD * hop / rate) / 3150.0;     // fraction of the tone's frequency
                    sum += dev; sum2 += dev * dev;
                }
                const double mean = sum / m, rms = std::sqrt (std::max (0.0, sum2 / m - mean * mean));
                const double want = pm::wowFlutterRms (wear * 0.01);
                ok = ok && std::abs (rms / want - 1.0) <= 0.10;
                got.add ("Wear " + juce::String ((int) wear) + " %: " + juce::String (rms * 100.0, 4) + " % for " + juce::String (want * 100.0, 4));
            }
            check (ok, P + ": wow and flutter on a 3,150 Hz tone, unweighted RMS, as stated within 10 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== Brake: the reels coast to a stop in 0.8 s (a tone falls below 15 % of its pitch 0.68 s after, within 10 %)
        {
            auto p = machine (19.05f, 0.0f);
            const int n = (int) (rate * 3.0);
            auto l = tone (n, 1000.0, 0.3), r = l;
            const int pressB = 94;
            const size_t press = (size_t) pressB * block;
            run (*p, l, r, [&] (int b) { if (b == pressB) asMini (p.get())->hold ("brake", true); });
            double when = -1;
            const size_t win = (size_t) (rate * 0.02);
            for (size_t at = press; at + win < (size_t) n; at += (size_t) (rate * 0.002))
            {
                int crossings = 0;
                for (size_t i = at + 1; i < at + win; ++i) if ((l[i - 1] < 0) != (l[i] < 0)) ++crossings;
                if (crossings / 2.0 / 0.02 < 150.0) { when = (double) (at + win / 2 - press) / rate; break; }
            }
            const double want = (1.0 - 0.15) * pm::brakeSeconds;
            check (when > 0 && std::abs (when / want - 1.0) <= 0.10, P + ": Brake: the tone falls below 15 % of its pitch " + juce::String (when, 3) + " s after (" + juce::String (want, 3) + " for a stop in 0.8 s, within 10 %)");
        }
    }

    /** A band of x (a bandpass at f, Q 3, run forwards and backwards so it delays nothing), its energy envelope
        smoothed to `hz` (forwards and backwards too). */
    inline std::vector<double> bandEnvelope (const std::vector<double>& x, double f, double hz, double sr = rate)
    {
        std::vector<double> y = x;
        for (int pass = 0; pass < 2; ++pass)
        {
            tonkori::fx::mini::Biquad a;
            a.bandpass (f, 3.0, sr);
            for (auto& v : y) v = a.process (v);
            std::reverse (y.begin(), y.end());
        }
        for (auto& v : y) v = v * v;
        for (int pass = 0; pass < 2; ++pass)
        {
            tonkori::fx::mini::Pole p1;
            p1.set (hz, sr);
            for (auto& v : y) v = p1.lowpass (v);
            std::reverse (y.begin(), y.end());
        }
        return y;
    }
    /** Where e peaks in [from, to) (between samples by a parabola). */
    inline double peakIn (const std::vector<double>& e, size_t from, size_t to)
    {
        to = std::min (to, e.size() - 1);
        size_t at = from;
        for (size_t i = from; i < to; ++i) if (e[i] > e[at]) at = i;
        if (at == 0 || at + 1 >= e.size()) return (double) at;
        const double a = e[at - 1], b = e[at], c = e[at + 1], den = a - 2 * b + c;
        return (double) at + (std::abs (den) > 1e-300 ? 0.5 * (a - c) / den : 0.0);
    }
    /** The lag in [lo, hi] where e best matches itself (its mean taken out). */
    inline double selfLag (const std::vector<double>& e, int lo, int hi, size_t from, size_t to)
    {
        double mean = 0;
        for (size_t i = from; i < to; ++i) mean += e[i];
        mean /= (double) (to - from);
        std::vector<double> c ((size_t) (hi - lo + 1));
        for (int L = lo; L <= hi; ++L)
        {
            double s = 0;
            for (size_t i = from; i + (size_t) L < to; ++i) s += (e[i] - mean) * (e[i + (size_t) L] - mean);
            c[(size_t) (L - lo)] = s;
        }
        size_t k = 0;
        for (size_t i = 0; i < c.size(); ++i) if (c[i] > c[k]) k = i;
        if (k == 0 || k + 1 >= c.size()) return lo + (double) k;
        const double a = c[k - 1], b = c[k], d = c[k + 1], den = a - 2 * b + d;
        return lo + (double) k + (std::abs (den) > 1e-300 ? 0.5 * (a - d) / den : 0.0);
    }

    //==============================================================================
    inline void springtide()
    {
        namespace st = tonkori::fx::springtide;
        const juce::String S = "Springtide";
        if (fx::create ("fx.springtide") == nullptr) { check (false, "Springtide is built"); return; }
        auto response = [&] (int spring, float tension, double seconds)
        {
            auto p = make ("fx.springtide");
            set (*p, "exact", 1.0f); set (*p, "tension", tension); set (*p, "drive", 0.0f); set (*p, "mix", 100.0f);
            fx::springtideSoloForTest (*p, spring);
            std::vector<double> l ((size_t) (rate * seconds), 0.0);
            l[1000] = 0.01;
            auto r = l;
            run (*p, l, r);
            return l;
        };

        // ===== each spring's echoes, 2L / v apart (at 200 Hz, within 3 %)
        {
            juce::StringArray got;
            bool ok = true;
            for (int s = 0; s < 3; ++s)
            {
                const auto ir = response (s, 50.0f, 1.2);
                const auto e = bandEnvelope (ir, 200.0, 60.0);
                const double want = st::spacing (st::lengths[(size_t) s], 0.5) * rate;
                const double lag = selfLag (e, (int) (want * 0.6), (int) (want * 1.4), 1000, e.size());
                ok = ok && std::abs (lag / want - 1.0) <= 0.03;
                got.add (juce::String (st::lengths[(size_t) s] * 100.0, 0) + " cm: " + juce::String (lag / rate * 1000.0, 2) + " ms for " + juce::String (want / rate * 1000.0, 2));
            }
            check (ok, S + ": each spring's echoes come 2L / v apart, at Tension 50 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== later echoes are longer chirps: the third's highs-to-lows spread is three times the first's (within 15 %)
        {
            const auto ir = response (1, 50.0f, 1.0);
            const auto lo = bandEnvelope (ir, 200.0, 80.0), hi = bandEnvelope (ir, 4000.0, 80.0);   // 4 kHz: where the spring's delay hardly changes across the band
            const double T = st::spacing (st::lengths[1], 0.5) * rate;
            const double Th = selfLag (hi, (int) (T * 0.3), (int) (T * 1.1), 1000, hi.size());
            auto spread = [&] (int k)
            {
                const double tl = peakIn (lo, (size_t) (1000 + k * T - 0.3 * T), (size_t) (1000 + k * T + 0.3 * T));
                const double th = peakIn (hi, (size_t) (1000 + k * Th - 0.3 * Th), (size_t) (1000 + k * Th + 0.3 * Th));
                return tl - th;
            };
            const double s1 = spread (1), s3 = spread (3);
            check (s1 > 0 && std::abs (s3 / s1 / 3.0 - 1.0) <= 0.15,
                   S + ": each echo is a chirp, the highs first: " + juce::String (s1 / rate * 1000.0, 1) + " ms from highs to lows in the first, "
                       + juce::String (s3 / rate * 1000.0, 1) + " ms in the third (three times, within 15 %)");
        }

        // ===== how long it rings: 1.2 s + 3.3 s x Tension to fall 60 dB at 200 Hz (within 10 %)
        {
            juce::StringArray got;
            bool ok = true;
            for (float tension : { 0.0f, 50.0f, 100.0f })
            {
                const double want = st::t60At (tension * 0.01);
                const auto ir = response (1, tension, want * 1.3 + 0.5);
                tonkori::fx::mini::Biquad a, b;
                a.bandpass (200.0, 2.0, rate); b.bandpass (200.0, 2.0, rate);
                std::vector<double> energy (ir.size());
                for (size_t i = 0; i < ir.size(); ++i) { const double y = b.process (a.process (ir[i])); energy[i] = y * y; }
                std::vector<double> sch (ir.size() + 1, 0.0);
                for (size_t i = ir.size(); i-- > 0;) sch[i] = sch[i + 1] + energy[i];
                const double total = sch[1000];
                auto when = [&] (double db) { for (size_t i = 1000; i < ir.size(); ++i) if (10.0 * std::log10 (sch[i] / total + 1e-300) <= db) return (double) i; return (double) ir.size(); };
                const double t60 = 3.0 * (when (-25.0) - when (-5.0)) / rate;
                ok = ok && std::abs (t60 / want - 1.0) <= 0.10;
                got.add ("Tension " + juce::String ((int) tension) + " %: " + juce::String (t60, 2) + " s for " + juce::String (want, 2));
            }
            check (ok, S + ": it rings to -60 dB in the time Tension states, within 10 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== Kick, with nothing playing: it sounds, and stays under 0 dBFS
        {
            auto p = make ("fx.springtide");
            set (*p, "mix", 100.0f);
            std::vector<double> l ((size_t) (rate * 4.0), 0.0), r = l;
            run (*p, l, r, [&] (int b) { if (b == 10) asMini (p.get())->hold ("kick", true); if (b == 10 + (int) (rate / block)) asMini (p.get())->hold ("kick", false); });
            double peak = 0;
            for (size_t i = 0; i < l.size(); ++i) peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            check (peak > 0.01 && peak < 1.0, S + ": Kick with nothing playing sounds, and stays under 0 dBFS (peak " + juce::String (20.0 * std::log10 (peak), 1) + " dBFS)");
        }
    }

    inline void tests (int group)
    {
        if (group == 151) earthshine();
        if (group == 152) permeance();
        if (group == 153) springtide();
    }
}
