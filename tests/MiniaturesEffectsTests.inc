// Included by EngineSelfTest.cpp, after MiniaturesTests.inc. Groups 151 to 156: each Tonkori Miniature measured
// against what its description states (docs/prompts/BUILD64-MINIATURES.md; the figures are in each DSP header).
// 151 Earthshine, 152 Permeance, 153 Springtide, 154 Escapement, 155 Noctiluca, 156 Palimpsest.

#include "fx/EarthshineDsp.h"
#include "fx/PermeanceDsp.h"
#include "fx/SpringtideDsp.h"
#include "fx/EscapementDsp.h"
#include "model/LiftToTimeline.h"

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
    /** Every number in a Miniature's preset descriptions, accounted for: the one the family measures (`claim`, a
        word after which the number comes, as "arrives" or "rings"), checked by `measure` (an empty answer is a pass);
        any other is one of the preset's own settings (in the unit written, or a thousandth of it) or one of the
        figures the DSP's header states for that family (`constants`). */
    struct Claim { juce::String before, after; double scale = 1.0; };
    inline void presetClaims (const juce::String& id, const juce::String& who, std::vector<Claim> claims,
                              std::function<juce::String (const fx::Preset&, double claimed)> measure, std::vector<double> constants)
    {
        auto p0 = make (id);
        if (p0 == nullptr) return;
        const auto presets = p0->factoryPresets();
        juce::StringArray bad;
        int measured = 0;
        for (auto& pr : presets)
        {
            const auto d = pr.description;
            // the numbers in it, and where each one starts
            std::vector<std::pair<int, double>> nums;
            for (int i = 0; i < d.length();)
            {
                if (juce::CharacterFunctions::isDigit (d[i]) && (i == 0 || ! juce::CharacterFunctions::isLetter (d[i - 1])))
                {
                    int j = i;
                    juce::String t;
                    while (j < d.length() && (juce::CharacterFunctions::isDigit (d[j]) || ((d[j] == '.' || d[j] == ',') && j + 1 < d.length() && juce::CharacterFunctions::isDigit (d[j + 1]))))
                    { if (d[j] != ',') t << juce::String::charToString (d[j]); ++j; }
                    nums.push_back ({ i, t.getDoubleValue() });
                    i = j;
                }
                else ++i;
            }
            for (auto [at, v] : nums)
            {
                const auto after = d.substring (at).fromFirstOccurrenceOf (" ", false, false);
                const Claim* hit = nullptr;
                for (auto& c : claims)
                {
                    const auto before = d.substring (std::max (0, at - c.before.length() - 1), at).trim();
                    if ((c.before.isEmpty() || before.endsWith (c.before)) && after.startsWith (c.after)) hit = &c;
                }
                if (hit != nullptr)
                {
                    ++measured;
                    const auto why = measure (pr, v * hit->scale);
                    if (why.isNotEmpty()) bad.add (pr.name + ": " + why);
                    continue;
                }
                bool known = false;
                for (auto& [pid, pv] : pr.values)
                    for (double scale : { 1.0, 1000.0, 0.001 })
                        if (std::abs (v * scale - (double) pv) <= 0.002 * std::max (1.0, std::abs ((double) pv))) known = true;
                for (double c : constants) if (std::abs (v - c) < 1e-9) known = true;
                if (! known) bad.add (pr.name + ": " + juce::String (v) + " is neither measured nor a setting");
            }
        }
        check (bad.isEmpty() && measured > 0 && presets.size() >= 12,
               who + ": its " + juce::String ((int) presets.size()) + " presets' figures measured (" + juce::String (measured) + " figures; every other number is a setting)"
                   + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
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
            set (*p, "dist", (float) es::moon); set (*p, "return", 100.0f); set (*p, "mix", 100.0f); set (*p, "exact", 1.0f);
            const int m = (int) (rate * 3.2);
            auto burst = source (m, 51);
            for (size_t i = (size_t) (rate * 0.4); i < burst.size(); ++i) burst[i] = 0.0;
            auto l = burst, r = burst;
            run (*p, l, r);
            // the input through the space channel's own filters (once for the way there, twice for there and back), so
            // what is measured is the path's delay and not the filters'
            auto channel = [&] (std::vector<double> v, int passes)
            {
                namespace mc = tonkori::fx::mini;
                for (int k = 0; k < passes; ++k)
                {
                    mc::Biquad hp, lp1, lp2;
                    hp.highpass (300.0, mc::butterQ (2, 0), rate); lp1.lowpass (2400.0, mc::butterQ (4, 0), rate); lp2.lowpass (2400.0, mc::butterQ (4, 1), rate);
                    for (auto& x : v) x = lp2.process (lp1.process (hp.process (x)));
                }
                return v;
            };
            const auto once = channel (burst, 1), twice = channel (burst, 2);
            const double back = centreLag (twice, l, (int) (rate * 2.554), (int) (rate * 2.575), 0, (size_t) (rate * 0.45)) / rate;
            const double there = centreLag (once, l, (int) (rate * 1.272), (int) (rate * 1.293), 0, (size_t) (rate * 0.45)) / rate;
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

        // ===== the presets: each "arrives ... late" measured
        presetClaims ("fx.earthshine", E, { { "arrives", "ms late", 0.001 }, { "arrives", "s late", 1.0 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.earthshine");
            p->applyFactoryPreset (pr);
            set (*p, "return", 0.0f);
            const double want = claimed * rate;
            auto burst = source ((int) (want + rate * 1.0), 101);
            for (size_t i = (size_t) (rate * 0.3); i < burst.size(); ++i) burst[i] = 0.0;
            auto l = burst, r = burst;
            run (*p, l, r);
            const int span = std::max (40, (int) (want * 0.05));
            const double got = centreLag (burst, l, std::max (0, (int) want - span), (int) want + span, 0, (size_t) (rate * 0.3));
            return std::abs (got - want) <= std::max (2.0, 0.01 * want) ? juce::String() : "arrives " + juce::String (got / rate, 4) + " s, not " + juce::String (claimed, 4) + " s";
        }, { 8.0 });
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


    /** The unweighted RMS wow and flutter of a 3,150 Hz tone through p, as a fraction (22 s; the first 2 s left out). */
    inline double wowFlutterOf (fx::Processor& p)
    {
        const int n = (int) (rate * 22.0);
        auto l = tone (n, 3150.0, 0.3), r = l;
        run (p, l, r);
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
            const double dev = (ph[(size_t) k + 1] - ph[(size_t) k]) / (2.0 * piD * hop / rate) / 3150.0;
            sum += dev; sum2 += dev * dev;
        }
        const double mean = sum / m;
        return std::sqrt (std::max (0.0, sum2 / m - mean * mean));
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
                const double rms = wowFlutterOf (*p);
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

        // ===== the presets: each "... % wow and flutter" measured
        presetClaims ("fx.permeance", P, { { "", "% wow and flutter", 0.01 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.permeance");
            p->applyFactoryPreset (pr);
            set (*p, "exact", 1.0f); set (*p, "mix", 100.0f);
            const double got = wowFlutterOf (*p);
            return std::abs (got / claimed - 1.0) <= 0.10 ? juce::String() : juce::String (got * 100.0, 4) + " % measured";
        }, {});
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

        // ===== the presets: each "rings ... s" measured at 200 Hz
        presetClaims ("fx.springtide", S, { { "rings", "s", 1.0 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.springtide");
            p->applyFactoryPreset (pr);
            set (*p, "exact", 1.0f); set (*p, "mix", 100.0f);
            std::vector<double> l ((size_t) (rate * (claimed * 1.3 + 0.5)), 0.0);
            l[1000] = 0.01;
            auto r = l;
            run (*p, l, r);
            tonkori::fx::mini::Biquad a, b;
            a.bandpass (200.0, 2.0, rate); b.bandpass (200.0, 2.0, rate);
            std::vector<double> sch (l.size() + 1, 0.0);
            for (size_t i = 0; i < l.size(); ++i) { const double y = b.process (a.process (l[i])); l[i] = y * y; }
            for (size_t i = l.size(); i-- > 0;) sch[i] = sch[i + 1] + l[i];
            auto when = [&] (double db) { for (size_t i = 1000; i < l.size(); ++i) if (10.0 * std::log10 (sch[i] / sch[1000] + 1e-300) <= db) return (double) i; return (double) l.size(); };
            const double t60 = 3.0 * (when (-25.0) - when (-5.0)) / rate;
            return std::abs (t60 / claimed - 1.0) <= 0.10 ? juce::String() : "rings " + juce::String (t60, 2) + " s";
        }, {});
    }

    //==============================================================================
    inline void escapement()
    {
        namespace ep = tonkori::fx::escapement;
        const juce::String E = "Escapement";
        if (fx::create ("fx.escapement") == nullptr) { check (false, "Escapement is built"); return; }
        auto engineRun = [&] (ep::Controls c, double seconds, std::function<void (ep::Engine&, double)> each)
        {
            ep::Engine e;
            e.prepare (rate);
            e.setControls (c);
            std::vector<double> l (48, 0.0), r (48, 0.0);
            for (int b = 0; b < (int) (seconds * 1000.0); ++b)
            {
                std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0);
                e.process (l.data(), r.data(), 48);
                each (e, (b + 1) / 1000.0);
            }
        };

        // ===== a gentle swing takes 2 pi sqrt (L / g), within 1 % (1 m: 2.006 s; and 0.5 and 4 m)
        {
            juce::StringArray got;
            bool ok = true;
            for (double L : { 0.5, 1.0, 4.0 })
            {
                ep::Controls c;
                c.length = L; c.push = 0.04; c.friction = 0.0; c.depth = 0.0;
                std::vector<double> ups;
                double prev = 0.0, prevT = 0.0;
                engineRun (c, 60.0, [&] (ep::Engine& e, double t)
                {
                    const double now = e.state().t1;
                    if (prev < 0.0 && now >= 0.0) ups.push_back (prevT + (t - prevT) * (-prev) / (now - prev));
                    prev = now; prevT = t;
                });
                const double period = ups.size() > 2 ? (ups.back() - ups.front()) / (double) (ups.size() - 1) : 0.0;
                const double want = ep::periodOf (L);
                ok = ok && std::abs (period / want - 1.0) <= 0.01;
                got.add (juce::String (L, 1) + " m: " + juce::String (period, 4) + " s for " + juce::String (want, 4));
            }
            check (ok, E + ": a gentle swing takes 2 pi sqrt (L / g), within 1 % (" + got.joinIntoString ("; ") + ")");
        }

        // ===== no friction: the energy constant within 0.1 % over 60 s, gentle and chaotic
        {
            juce::StringArray got;
            bool ok = true;
            for (double push : { 0.1, 0.6, 0.9 })
            {
                ep::Controls c;
                c.length = 1.0; c.push = push; c.friction = 0.0;
                double e0 = -1, worst = 0;
                engineRun (c, 60.0, [&] (ep::Engine& e, double) { if (e0 < 0) e0 = e.energy(); worst = std::max (worst, std::abs (e.energy() / e0 - 1.0)); });
                ok = ok && worst <= 0.001;
                got.add ("Push " + juce::String ((int) (push * 100)) + " %: " + juce::String (worst * 100.0, 4) + " %");
            }
            check (ok, E + ": with no friction the swing's energy stays within 0.1 % over 60 s (" + got.joinIntoString ("; ") + ")");
        }

        // ===== the same start gives the same 60 s, sample for sample (a hard, chaotic Push)
        {
            const auto x = source ((int) (rate * 60.0), 71);
            auto play = [&]
            {
                auto p = make ("fx.escapement");
                asMini (p.get())->setSerial (0xC4A05ull);
                set (*p, "push", 85.0f); set (*p, "friction", 0.0f); set (*p, "depth", 100.0f);
                auto l = x, r = x;
                run (*p, l, r);
                return l;
            };
            const auto a = play(), b = play();
            check (a == b, E + ": from the same start, a chaotic minute is the same, sample for sample");
        }

        // ===== each filter's centre follows its arm: the output's peak, window by window, at the stated centre
        {
            juce::StringArray got;
            bool ok = true;
            for (int which = 0; which < 2; ++which)
            {
                auto p = make ("fx.escapement");
                set (*p, "length", 8.0f); set (*p, "push", 35.0f); set (*p, "friction", 0.0f); set (*p, "depth", 100.0f); set (*p, "resonance", 10.0f);
                fx::escapementSoloForTest (*p, which);
                auto* m = asMini (p.get());
                juce::Random rnd (3);
                const int win = 2048;
                std::vector<double> errs;
                std::vector<double> l ((size_t) win), r ((size_t) win);
                juce::MidiBuffer midi;
                for (int w = 0; w < 240; ++w)
                {
                    for (int i = 0; i < win; ++i) { l[(size_t) i] = rnd.nextDouble() * 2.0 - 1.0; r[(size_t) i] = l[(size_t) i]; }
                    const auto before = m->stageNumbers();
                    double* ch[2] { l.data(), r.data() };
                    juce::AudioBuffer<double> buf (ch, 2, win);
                    p->processBlock (buf, midi);
                    const auto after = m->stageNumbers();
                    if (w < 20) continue;                    // the filters settle
                    const double angle = 0.5 * (before[(size_t) which] + after[(size_t) which]);
                    const double want = which == 0 ? ep::centre1 (angle) : ep::centre2 (angle);
                    // the output's peak on a sixth-octave grid, refined by a parabola
                    const double lo = which == 0 ? 60.0 : 350.0, hi = which == 0 ? 2600.0 : 7000.0;
                    std::vector<double> fs, pw;
                    for (double f = lo; f <= hi; f *= std::pow (2.0, 1.0 / 24.0))
                    {
                        double c = 0, s = 0;
                        for (int i = 0; i < win; ++i)
                        {
                            const double hw = 0.5 - 0.5 * std::cos (2.0 * piD * (i + 0.5) / win);
                            const double ph = 2.0 * piD * f * i / rate;
                            c += hw * l[(size_t) i] * std::cos (ph); s += hw * l[(size_t) i] * std::sin (ph);
                        }
                        fs.push_back (f); pw.push_back (c * c + s * s);
                    }
                    std::vector<double> sm (pw.size());
                    for (size_t k = 0; k < pw.size(); ++k) { double a = 0; int nn = 0; for (int d = -2; d <= 2; ++d) if (k + d < pw.size()) { a += pw[k + (size_t) d]; ++nn; } sm[k] = a / nn; }
                    size_t best = 0;
                    for (size_t k = 0; k < sm.size(); ++k) if (sm[k] > sm[best]) best = k;
                    errs.push_back (std::abs (std::log2 (fs[best] / want)));
                }
                std::sort (errs.begin(), errs.end());
                const double median = errs.empty() ? 1.0 : errs[errs.size() / 2];
                ok = ok && median <= 1.0 / 6.0;
                got.add (juce::String (which == 0 ? "upper" : "lower") + " arm: median " + juce::String (median * 12.0, 2) + " semitones");
            }
            check (ok, E + ": each filter's centre follows its arm (the output's peak, window by window, within a sixth of an octave of the stated centre: "
                           + got.joinIntoString ("; ") + ")");
        }

        // ===== the presets: each "a swing every ... s" measured from the pendulum's upper arm
        presetClaims ("fx.escapement", E, { { "every", "s", 1.0 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.escapement");
            p->applyFactoryPreset (pr);
            auto* m = asMini (p.get());
            std::vector<double> ups;
            double prev = 0.0, prevT = 0.0;
            std::vector<double> l ((size_t) block, 0.0), r = l;
            juce::MidiBuffer midi;
            for (int b = 0; b < (int) (rate * 40.0 / block); ++b)
            {
                std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0);
                double* ch[2] { l.data(), r.data() };
                juce::AudioBuffer<double> buf (ch, 2, block);
                p->processBlock (buf, midi);
                const double t = (b + 1) * (double) block / rate, now = m->stageNumbers()[0];
                if (prev < 0.0 && now >= 0.0) ups.push_back (prevT + (t - prevT) * (-prev) / (now - prev));
                prev = now; prevT = t;
            }
            const double period = ups.size() > 3 ? (ups.back() - ups[1]) / (double) (ups.size() - 2) : 0.0;
            return std::abs (period / claimed - 1.0) <= 0.02 ? juce::String() : "swings every " + juce::String (period, 3) + " s";
        }, {});
    }

    //==============================================================================
    inline void noctiluca()
    {
        const juce::String N = "Noctiluca";
        if (fx::create ("fx.noctiluca") == nullptr) { check (false, "Noctiluca is built"); return; }
        const int n = (int) (rate * 4.0);
        const auto x = source (n, 81);

        // ===== nothing held: the input, bit for bit
        {
            auto p = make ("fx.noctiluca");
            set (*p, "tone", 60.0f); set (*p, "depth", 100.0f);
            auto l = x, r = x;
            run (*p, l, r);
            check (l == x && r == x, N + ": with nothing held the output is the input, bit for bit (Tone and Depth turned)");
        }

        // ===== Repeat at an eighth, 120 BPM: a loop of 250 ms, exactly
        {
            auto p = make ("fx.noctiluca");
            set (*p, "rate", 2.0f);
            auto l = x, r = x;
            const int pressB = 200;
            run (*p, l, r, [&] (int b) { if (b == pressB) asMini (p.get())->hold ("repeat", true); });
            const size_t from = (size_t) pressB * block + (size_t) (rate * 0.3);
            double worst = 0;
            for (size_t i = from; i + 12000 < (size_t) n; ++i) worst = std::max (worst, std::abs (l[i + 12000] - l[i]));
            double worstOther = 1e9;
            for (int L : { 11999, 12001 }) { double w = 0; for (size_t i = from; i + (size_t) L < (size_t) n; ++i) w = std::max (w, std::abs (l[i + (size_t) L] - l[i])); worstOther = std::min (worstOther, w); }
            check (worst == 0.0 && worstOther > 0.01, N + ": Repeat at an eighth at 120 BPM loops 250 ms exactly (the output repeats every 12,000 samples, to the bit, and at no neighbouring length)");
        }

        // ===== Half and the octaves: within 5 cents
        {
            juce::StringArray got;
            bool ok = true;
            for (auto [pad, ratio] : { std::pair<const char*, double> { "half", 0.5 }, { "octdown", 0.5 }, { "octup", 2.0 } })
            {
                auto p = make ("fx.noctiluca");
                auto l = tone ((int) (rate * 3.0), 1000.0, 0.3), r = l;
                run (*p, l, r, [&] (int b) { if (b == 20) asMini (p.get())->hold (pad, true); });
                const double want = 1000.0 * ratio;
                const double f = frequencyBetween (l, want, (size_t) (rate * 0.8), (size_t) (rate * 2.4), (size_t) (rate * 0.1));
                const double cents = 1200.0 * std::log2 (f / want);
                ok = ok && std::abs (cents) <= 5.0;
                got.add (juce::String (pad) + " " + juce::String (cents, 2) + " cents");
            }
            check (ok, N + ": Half, Oct Down and Oct Up within 5 cents of an octave (" + got.joinIntoString ("; ") + ")");
        }

        // ===== letting go: the input again within 5 ms, and no click on the way
        {
            juce::StringArray bad;
            for (auto pad : { "octup", "repeat", "reverse", "crush", "sweepdown" })
            {
                auto p = make ("fx.noctiluca");
                auto l = tone ((int) (rate * 2.0), 200.0, 0.5), r = l;
                const auto in = l;
                const int pressB = 40, releaseB = 90;
                run (*p, l, r, [&] (int b) { if (b == pressB) asMini (p.get())->hold (pad, true); if (b == releaseB) asMini (p.get())->hold (pad, false); });
                const size_t rel = (size_t) releaseB * block, back = rel + (size_t) std::ceil (0.005 * rate);
                double after = 0, jumpHeld = 0, jumpRelease = 0, jumpIn = 0;
                for (size_t i = back; i < l.size(); ++i) after = std::max (after, std::abs (l[i] - in[i]));
                for (size_t i = rel - (size_t) (rate * 0.1) + 1; i < rel; ++i) jumpHeld = std::max (jumpHeld, std::abs (l[i] - l[i - 1]));
                for (size_t i = rel; i < back + 10; ++i) jumpRelease = std::max (jumpRelease, std::abs (l[i] - l[i - 1]));
                for (size_t i = 1; i < l.size(); ++i) jumpIn = std::max (jumpIn, std::abs (in[i] - in[i - 1]));
                if (after != 0.0 || jumpRelease > 1.25 * std::max (jumpHeld, jumpIn))
                    bad.add (juce::String (pad) + " (after " + juce::String (after, 9) + ", step " + juce::String (jumpRelease, 4) + " against " + juce::String (std::max (jumpHeld, jumpIn), 4) + ")");
            }
            check (bad.isEmpty(), N + ": letting go returns to the input within 5 ms, bit for bit, with no step larger than the sound's own"
                                    + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString ("; ") + ")"));
        }

        // ===== the presets: each "... ms at 120 BPM" measured as Repeat's loop
        presetClaims ("fx.noctiluca", N, { { "", "ms at 120 BPM", 0.001 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.noctiluca");
            p->applyFactoryPreset (pr);
            set (*p, "mix", 100.0f); set (*p, "tone", 0.0f);
            auto l = x, r = x;
            run (*p, l, r, [&] (int b) { if (b == 200) asMini (p.get())->hold ("repeat", true); });
            const size_t L = (size_t) std::llround (claimed * rate), from = 200 * block + (size_t) (rate * 0.1);
            double worst = 0;
            for (size_t i = from; i + L < l.size(); ++i) worst = std::max (worst, std::abs (l[i + L] - l[i]));
            return worst == 0.0 ? juce::String() : "Repeat does not loop " + juce::String (claimed * 1000.0) + " ms exactly";
        }, { 120.0, 4.0 });
    }

    //==============================================================================
    inline void palimpsest (te::Engine& engine, const juce::File& dir)
    {
        const juce::String P = "Palimpsest";
        if (fx::create ("fx.palimpsest") == nullptr) { check (false, "Palimpsest is built"); return; }
        const int n = (int) (rate * 70.0);
        const auto x = source (n, 91), xr = source (n, 92);

        // ===== after 60 s of a known signal, Back 10 s nulls against the input 10 s earlier
        {
            auto p = make ("fx.palimpsest");
            set (*p, "back", 10.0f);
            auto l = x, r = xr;
            run (*p, l, r);
            double worst = 0;
            const size_t d = (size_t) (rate * 10.0);
            for (size_t i = (size_t) (rate * 60.0); i < (size_t) n; ++i) worst = std::max ({ worst, std::abs (l[i] - x[i - d]), std::abs (r[i] - xr[i - d]) });
            check (worst == 0.0, P + ": after 60 s, Back 10 s gives the input of 10 s before, sample for sample");
        }

        // ===== the memory it shows is the bytes it holds; a larger memory keeps what it had
        {
            auto p = make ("fx.palimpsest");
            auto* m = asMini (p.get());
            set (*p, "back", 10.0f);
            const double two = m->stageNumbers()[3];
            auto l = std::vector<double> (x.begin(), x.begin() + (int) (rate * 20.0)), r = l;
            run (*p, l, r);
            set (*p, "memory", 3.0f);
            // built on the message thread: wait until it is (a fixed 400 ms was not always enough on a busy build Mac,
            // after the 128-track stress session's groups), at most 10 s
            const double want3 = 2.0 * 3.0 * 60.0 * rate * 8.0;
            for (int k = 0; k < 100 && m->stageNumbers()[3] != want3; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            auto l2 = std::vector<double> (x.begin() + (int) (rate * 20.0), x.begin() + (int) (rate * 32.0)), r2 = l2;
            run (*p, l2, r2);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);       // the old one collected
            const double three = m->stageNumbers()[3];
            double worst = 0;
            for (size_t i = 0; i < l2.size(); ++i) worst = std::max (worst, std::abs (l2[i] - x[(size_t) (rate * 20.0) + i - (size_t) (rate * 10.0)]));
            check (two == 2.0 * 2.0 * 60.0 * rate * 8.0 && three == 2.0 * 3.0 * 60.0 * rate * 8.0 && worst == 0.0,
                   P + ": the memory shown is the bytes held (" + juce::String (two / 1.0e6, 2) + " MB for 2 min, " + juce::String (three / 1.0e6, 2)
                       + " MB for 3 min at 48 kHz), and growing it keeps what it held (Back 10 s still exact across the change)");
        }

        // ===== Lift to Timeline: the clip on the track is what passed, where it played
        {
            auto file = dir.getChildFile ("palimpsest lift.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->ensureNumberOfAudioTracks (1);
            tonkori::EngineProfile::applyToEdit (*edit);
            te::EditFileOperations (*edit).save (true, true, false);
            auto proc = fx::create ("fx.palimpsest");
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (plug, 0, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
            auto* pp = ext != nullptr ? dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
            auto* pm = asMini (pp);
            if (pp == nullptr || pm == nullptr) { check (false, P + ": Lift to Timeline (not in the session)"); return; }
            pp->setPlayConfigDetails (2, 2, rate, block);
            pp->prepareToPlay (rate, block);
            set (*pp, "back", 5.0f); set (*pp, "length", 2.0f);
            auto l = std::vector<double> (x.begin(), x.begin() + (int) (rate * 20.0)), r = std::vector<double> (xr.begin(), xr.begin() + (int) (rate * 20.0));
            run (*pp, l, r);
            juce::AudioBuffer<float> got;
            double where = 0.0;
            auto& hook = fx::liftToTimelineHook();
            auto keep = hook;
            te::WaveAudioClip* clip = nullptr;
            hook = [&] (fx::Processor& pr, const juce::AudioBuffer<float>& audio, double sr, double timeline, const juce::String& nm)
            {
                got = audio; where = timeline;
                juce::String said;
                clip = tonkori::lift::place (*edit, pr, audio, sr, timeline, nm, dir.getChildFile ("palimpsest audio"), te::TimePosition::fromSeconds (3.0), said);
                return said;
            };
            for (auto& a : pm->actions()) if (a.id == "lift") a.run();
            hook = keep;
            const size_t end = (size_t) (rate * 20.0) - (size_t) (rate * 5.0), from = end - (size_t) (rate * 2.0);
            double worst = got.getNumSamples() == (int) (rate * 2.0) ? 0.0 : 1.0;
            for (int i = 0; worst == 0.0 && i < got.getNumSamples(); ++i)
                worst = std::max ({ worst, std::abs ((double) got.getSample (0, i) - (double) (float) x[from + (size_t) i]), std::abs ((double) got.getSample (1, i) - (double) (float) xr[from + (size_t) i]) });
            double inClip = -1;
            if (clip != nullptr)
            {
                double sr2 = 0;
                const auto onDisk = readAll (clip->getOriginalFile(), sr2);
                inClip = onDisk.getNumSamples() == got.getNumSamples() ? 0.0 : 1.0;
                for (int i = 0; inClip == 0.0 && i < onDisk.getNumSamples(); ++i) inClip = std::max (inClip, (double) std::abs (onDisk.getSample (0, i) - got.getSample (0, i)));
            }
            check (worst == 0.0 && inClip == 0.0 && clip != nullptr && std::abs (clip->getPosition().getStart().inSeconds() - 3.0) < 1e-9 && where < 0.0,
                   P + ": Lift to Timeline puts on the track the 2 s that ended 5 s ago, sample for sample (as 32-bit float), at the insert marker when it did not play with the transport");
            edit->getUndoManager().undo();
            check (te::getAudioTracks (*edit)[0]->getClips().isEmpty(), P + ": Edit > Undo takes the lifted clip away");
        }

        // ===== the presets: each "... s back" measured
        presetClaims ("fx.palimpsest", P, { { "", "s back", 1.0 } }, [&] (const fx::Preset& pr, double claimed)
        {
            auto p = make ("fx.palimpsest");
            p->applyFactoryPreset (pr);
            set (*p, "mix", 100.0f);
            const int m = (int) ((claimed + 3.0) * rate);
            auto l = std::vector<double> (x.begin(), x.begin() + m), r = std::vector<double> (xr.begin(), xr.begin() + m);
            run (*p, l, r);
            const size_t d = (size_t) std::llround (claimed * rate);
            double worst = 0;
            for (size_t i = (size_t) m - (size_t) (rate * 2.0); i < (size_t) m; ++i) worst = std::max (worst, std::abs (l[i] - x[i - d]));
            return worst == 0.0 ? juce::String() : "does not play " + juce::String (claimed) + " s back exactly";
        }, { 120.0 });
    }

    inline void tests (int group, te::Engine& engine, const juce::File& dir)
    {
        if (group == 151) earthshine();
        if (group == 152) permeance();
        if (group == 153) springtide();
        if (group == 154) escapement();
        if (group == 155) noctiluca();
        if (group == 156) palimpsest (engine, dir);
    }
}
