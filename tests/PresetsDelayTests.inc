// Included by EngineSelfTest.cpp after PresetsDynamicsTests.inc: the delays' presets do what they say (group 116, the
// dynamics-and-delays family). Written before the presets. Each factory preset of fx.delay, fx.echo and fx.flanger
// (resources/presets/<id>.json, as the app loads it) has an intent in tests/presets/delay-intents.json; both files come
// from one table, scripts/presets/delays.py. Measured at 48 kHz, with no host: synced times are at 120 BPM.
//
//   lag     [samples]            a pure delay: the output is the input moved by exactly so many samples, at unity gain
//   first   [ms, tol]            the first echo (an impulse in both sides) arrives at ms, within tol ms
//   firstR  [ms, tol]            the right side's first echo, when it differs (unlinked times, or ping-pong's second side)
//   next    [lo, hi]             the second echo against the first, in dB (each one's level at 1 kHz, within 4 ms of its peak)
//   single  [hi]                 no later echo louder than hi dB against the first, at 1 kHz (a slap: one repeat)
//   pingpong []                  the first echo on the left alone, the second on the right alone (20 dB apart or more)
//   darker  [db]                 the second echo's share above 3 kHz is db or more under the first echo's
//   comb    [hz, tolPct]         the strongest resonance near hz, within tolPct percent
//   flat    [db]                 an all-pass: the magnitude within db of 0 dB from 30 Hz to 18 kHz
//   cycle   [seconds, tolPct]    a flanger's sweep: a 3 kHz tone's level repeats every so many seconds, within tolPct percent
//   notch   [db]                 a flanger's comb: a 3 kHz tone's level swings by db or more over the sweep
//
// Each plug-in has its minimum count (fx.delay and fx.echo 30, fx.flanger 24) and no two presets are near-duplicates
// (each knob as a fraction of its travel: 0.05 apart or more in all). Measuring found one fault, tested here first: the
// delay's all-pass read between samples inside its loop, so at most times it was not flat (allPassTests).

namespace presetsdelaytest
{
    namespace pd = presetdyn;
    using presetsdynamicstest::Values;

    inline pd::Buffer silence (double seconds) { return pd::Buffer (2, std::vector<double> ((size_t) (seconds * pd::rate), 0.0)); }

    inline pd::Buffer impulse (double seconds)
    {
        auto b = silence (seconds);
        b[0][0] = b[1][0] = 1.0;
        return b;
    }

    inline pd::Buffer tone (double hz, double seconds)
    {
        auto b = silence (seconds);
        for (size_t i = 0; i < b[0].size(); ++i) b[0][i] = b[1][i] = 0.25 * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) i / pd::rate);
        return b;
    }

    struct Echo { int at = 0; double level = 0.0; int side = 0; };

    /** The echoes of an impulse response: local peaks of either side above -70 dB, 2 ms apart or more, from 0.5 ms on.
        A peak is the largest sample within a 2 ms window around it. */
    inline std::vector<Echo> echoes (const pd::Buffer& ir)
    {
        std::vector<Echo> r;
        const int n = (int) ir[0].size(), from = (int) (0.0005 * pd::rate), win = (int) (0.002 * pd::rate);
        auto mag = [&] (int i) { return std::max (std::abs (ir[0][(size_t) i]), std::abs (ir[1][(size_t) i])); };
        for (int i = from; i < n; ++i)
        {
            const double m = mag (i);
            if (m < 3.2e-4) continue;
            bool peak = true;
            for (int k = std::max (from, i - win); k <= std::min (n - 1, i + win) && peak; ++k) peak = mag (k) <= m && ! (mag (k) == m && k < i);
            if (! peak) continue;
            // the echo's level: its 1 kHz content within 4 ms of the peak, on the louder side (where a voice or an
            // instrument is heard; a damped or filtered repeat keeps it while its top and bottom go)
            double lv[2] { 0, 0 };
            const double w = 2.0 * juce::MathConstants<double>::pi * 1000.0 / pd::rate;
            for (int c = 0; c < 2; ++c)
            {
                double re = 0, im = 0;
                for (int k = std::max (0, i - 192); k <= std::min (n - 1, i + 192); ++k)
                {
                    re += ir[(size_t) c][(size_t) k] * std::cos (w * k);
                    im -= ir[(size_t) c][(size_t) k] * std::sin (w * k);
                }
                lv[c] = std::sqrt (re * re + im * im);
            }
            r.push_back ({ i, std::max (lv[0], lv[1]), lv[0] >= lv[1] ? 0 : 1 });
            i += win;
        }
        return r;
    }

    inline double db (double v) { return 20.0 * std::log10 (std::max (1.0e-15, v)); }

    /** |H(f)| of a response, by its DFT at f. */
    inline double gainAt (const std::vector<double>& h, double hz)
    {
        double re = 0, im = 0;
        const double w = 2.0 * juce::MathConstants<double>::pi * hz / pd::rate;
        for (size_t i = 0; i < h.size(); ++i) { re += h[i] * std::cos (w * (double) i); im -= h[i] * std::sin (w * (double) i); }
        return std::sqrt (re * re + im * im);
    }

    /** The share of a stretch's energy above 3 kHz, in dB (a one-pole split, run over the stretch alone). */
    inline double highShare (const std::vector<double>& x, int from, int to)
    {
        const double a = std::exp (-2.0 * juce::MathConstants<double>::pi * 3000.0 / pd::rate);
        double lp = 0, all = 0, high = 0;
        for (int i = std::max (0, from); i < std::min ((int) x.size(), to); ++i)
        {
            lp = (1.0 - a) * x[(size_t) i] + a * lp;
            const double hp = x[(size_t) i] - lp;
            all += x[(size_t) i] * x[(size_t) i];
            high += hp * hp;
        }
        return 10.0 * std::log10 (std::max (1.0e-30, high) / std::max (1.0e-30, all));
    }

    /** A tone's level every 5 ms, on the left side. */
    inline std::vector<double> envelope (const pd::Buffer& y, int skip)
    {
        std::vector<double> e;
        const int hop = (int) (0.005 * pd::rate);
        for (int i = skip; i + hop <= (int) y[0].size(); i += hop)
        {
            double s = 0;
            for (int k = 0; k < hop; ++k) s += y[0][(size_t) (i + k)] * y[0][(size_t) (i + k)];
            e.push_back (std::sqrt (s / hop));
        }
        return e;
    }

    /** How often an envelope repeats: the lag (in seconds) of the strongest correlation within 30 % of 'expected', and
        how strong it is (1 = the same shape each time). */
    inline std::pair<double, double> period (const std::vector<double>& e, double expected)
    {
        const double hop = 0.005;
        double mean = 0;
        for (auto v : e) mean += v;
        mean /= (double) std::max<size_t> (1, e.size());
        std::vector<double> d (e.size());
        for (size_t i = 0; i < e.size(); ++i) d[i] = e[i] - mean;
        double best = -2.0, bestLag = 0.0;
        const int lo = (int) (expected * 0.7 / hop), hi = (int) (expected * 1.3 / hop);
        for (int lag = std::max (1, lo); lag <= hi && lag < (int) d.size() / 2; ++lag)
        {
            double sxy = 0, sxx = 0, syy = 0;
            for (size_t i = 0; i + (size_t) lag < d.size(); ++i)
            {
                sxy += d[i] * d[i + (size_t) lag];
                sxx += d[i] * d[i];
                syy += d[i + (size_t) lag] * d[i + (size_t) lag];
            }
            const double c = sxy / std::sqrt (std::max (1.0e-30, sxx * syy));
            if (c > best) { best = c; bestLag = lag * hop; }
        }
        return { bestLag, best };
    }

    /** Measures one intent key; says what it measured and whether it holds. */
    inline bool measure (const juce::String& id, const Values& values, const juce::String& key, const juce::var& a, juce::String& said)
    {
        juce::String problem;
        auto p = presetsdynamicstest::withPreset (id, values, problem);
        if (p == nullptr) { said = problem; return false; }
        const auto num = [&a] (int i) { return (double) a[i]; };

        if (key == "lag")
        {
            const int want = (int) num (0);
            auto in = tone (997.0, 0.5);
            const auto out = pd::run (*p, in);
            double worst = 0;
            for (int c = 0; c < 2; ++c)
                for (int i = want; i < (int) out[0].size(); ++i)
                    worst = std::max (worst, std::abs (out[(size_t) c][(size_t) i] - in[(size_t) c][(size_t) (i - want)]));
            said = "moved by " + juce::String (want) + " samples: residue " + juce::String (db (worst), 1) + " dB";
            return worst < 1.0e-6;
        }

        if (key == "cycle" || key == "notch")
        {
            const double expected = key == "cycle" ? num (0) : 2.0;
            const double secs = std::min (40.0, std::max (6.0, expected * 2.6 + 1.0));
            const auto out = pd::run (*p, tone (3000.0, secs));
            const auto e = envelope (out, (int) (0.5 * pd::rate));
            if (key == "notch")
            {
                double lo = 1.0e9, hi = 0;
                for (auto v : e) { lo = std::min (lo, v); hi = std::max (hi, v); }
                const double swing = db (hi) - db (lo);
                said = "a 3 kHz tone swings " + juce::String (swing, 1) + " dB (at least " + a[0].toString() + ")";
                return swing >= num (0);
            }
            const auto [lag, strength] = period (e, expected);
            said = "the sweep repeats every " + juce::String (lag, 3) + " s (" + a[0].toString() + " +- " + a[1].toString() + " %), likeness " + juce::String (strength, 2);
            return strength > 0.5 && std::abs (lag - expected) <= expected * num (1) * 0.01;
        }

        // impulse responses
        const double longest = 3.2;
        const auto ir = pd::run (*p, impulse (longest));
        if (key == "comb" || key == "flat")
        {
            std::vector<double> h (ir[0].begin(), ir[0].begin() + (int) (0.5 * pd::rate));
            if (key == "flat")
            {
                double worst = 0;
                for (int k = 0; k <= 200; ++k)
                {
                    const double hz = 30.0 * std::pow (600.0, k / 200.0);
                    worst = std::max (worst, std::abs (db (gainAt (h, hz))));
                }
                said = "magnitude within " + juce::String (worst, 2) + " dB of flat (at most " + a[0].toString() + ")";
                return worst <= num (0);
            }
            const double want = num (0);
            double bestHz = 0, bestG = -1;
            for (double hz = want * 0.6; hz <= want * 1.4; hz *= 1.0005)
                if (const double g = gainAt (h, hz); g > bestG) { bestG = g; bestHz = hz; }
            said = "resonance at " + juce::String (bestHz, 1) + " Hz (" + a[0].toString() + " +- " + a[1].toString() + " %)";
            return std::abs (bestHz - want) <= want * num (1) * 0.01;
        }

        const auto e = echoes (ir);
        if (e.empty()) { said = "no echo"; return false; }
        const double firstMs = e[0].at * 1000.0 / pd::rate;
        if (key == "first")
        {
            said = "first echo at " + juce::String (firstMs, 2) + " ms (" + a[0].toString() + " +- " + a[1].toString() + ")";
            return std::abs (firstMs - num (0)) <= num (1);
        }
        if (key == "firstR")
        {
            pd::Buffer right { std::vector<double> (ir[1].size(), 0.0), ir[1] };
            const auto er = echoes (right);
            const double ms = er.empty() ? -1.0 : er[0].at * 1000.0 / pd::rate;
            said = "the right side's first echo at " + juce::String (ms, 2) + " ms (" + a[0].toString() + " +- " + a[1].toString() + ")";
            return ms >= 0.0 && std::abs (ms - num (0)) <= num (1);
        }
        if (key == "next" || key == "single")
        {
            double second = 0;
            for (size_t k = 1; k < e.size(); ++k) second = std::max (second, k == 1 ? e[k].level : 0.0);
            const double rel = e.size() > 1 ? db (second) - db (e[0].level) : -200.0;
            if (key == "single")
            {
                double loudest = 0;
                for (size_t k = 1; k < e.size(); ++k) loudest = std::max (loudest, e[k].level);
                const double r = db (loudest) - db (e[0].level);
                said = "later echoes " + juce::String (r, 1) + " dB under the first (at most " + a[0].toString() + ")";
                return e.size() == 1 || r <= num (0);
            }
            said = "second echo " + juce::String (rel, 1) + " dB against the first [" + a[0].toString() + ", " + a[1].toString() + "]";
            return rel >= num (0) && rel <= num (1);
        }
        if (key == "pingpong")
        {
            if (e.size() < 2) { said = "fewer than two echoes"; return false; }
            auto apart = [&ir] (const Echo& x)
            {
                double l = 0, r = 0;
                for (int k = x.at - 48; k <= x.at + 48; ++k)
                    if (k >= 0 && k < (int) ir[0].size()) { l = std::max (l, std::abs (ir[0][(size_t) k])); r = std::max (r, std::abs (ir[1][(size_t) k])); }
                return db (l) - db (r);
            };
            const double a1 = apart (e[0]), a2 = apart (e[1]);
            said = "first echo left by " + juce::String (a1, 1) + " dB, second right by " + juce::String (-a2, 1) + " dB";
            return a1 >= 20.0 && a2 <= -20.0;
        }
        if (key == "darker")
        {
            if (e.size() < 2) { said = "fewer than two echoes"; return false; }
            const int half = (int) (0.004 * pd::rate);
            const auto& side = ir[(size_t) e[0].side];
            const double h1 = highShare (side, e[0].at - half, e[0].at + half);
            const auto& side2 = ir[(size_t) e[1].side];
            const double h2 = highShare (side2, e[1].at - half, e[1].at + half);
            said = "second echo's highs " + juce::String (h1 - h2, 1) + " dB darker than the first's (at least " + a[0].toString() + ")";
            return h1 - h2 >= num (0);
        }
        said = "unknown intent " + key;
        return false;
    }

    /** The delay's all-pass at times between samples: flat to 18 kHz. Reading between samples inside its loop coloured
        it (the All-Pass Diffuser preset, 7.3 ms at 48 kHz: 8.3 dB off flat at the top); it now reads whole samples. */
    inline void allPassTests()
    {
        for (const float ms : { 1.3f, 7.3f, 11.1f })
        {
            juce::String said;
            const Values v { { "mode", 3.0f }, { "time", ms }, { "gain", 0.6f } };
            const bool ok = measure ("fx.delay", v, "flat", juce::var (juce::Array<juce::var> { 0.1 }), said);
            check (ok, "116: fx.delay's all-pass at " + juce::String (ms, 1) + " ms (" + juce::String (ms * 48.0f, 1) + " samples at 48 kHz) is flat from 30 Hz to 18 kHz: " + said);
        }
    }

    inline void tests()
    {
        allPassTests();

        const juce::File root (TONKORI_SOURCE_DIR);
        const auto intents = presetsdynamicstest::readJson (root.getChildFile ("tests/presets/delay-intents.json"));
        check (intents.isObject(), "116: tests/presets/delay-intents.json reads");

        const std::pair<const char*, int> plugins[] { { "fx.delay", 30 }, { "fx.echo", 30 }, { "fx.flanger", 24 } };
        for (auto [id, least] : plugins)
        {
            auto proto = tonkori::fx::create (id);
            if (proto == nullptr) { check (false, juce::String ("116: no plug-in ") + id); continue; }
            const auto presets = proto->factoryPresets();
            const int count = (int) presets.size();
            check (count >= least, juce::String ("116: ") + id + " has " + juce::String (count) + " factory presets (at least " + juce::String (least) + ")");

            juce::StringArray close;
            for (size_t x = 0; x < presets.size(); ++x)
                for (size_t y = x + 1; y < presets.size(); ++y)
                    if (const double d = presetsdynamicstest::distance (*proto, presets[x].values, presets[y].values); d < 0.05)
                        close.add ("\"" + presets[x].name + "\" and \"" + presets[y].name + "\" (" + juce::String (d, 3) + ")");
            check (close.isEmpty(), juce::String ("116: ") + id + ": no two presets within 0.05 of a knob's travel of each other"
                                        + (close.isEmpty() ? juce::String() : ": " + close.joinIntoString ("; ")));

            const auto mine = intents[juce::Identifier (id)];
            int held = 0;
            juce::StringArray failed, names;
            for (auto& pr : presets)
            {
                names.add (pr.name);
                auto* keys = mine[juce::Identifier (pr.name)].getDynamicObject();
                if (keys == nullptr || keys->getProperties().isEmpty()) { failed.add (pr.name + ": no intent"); continue; }
                bool all = true;
                juce::String line;
                for (auto& kv : keys->getProperties())
                {
                    juce::String said;
                    const bool ok = measure (id, pr.values, kv.name.toString(), kv.value, said);
                    all = all && ok;
                    line << (line.isEmpty() ? "" : "; ") << said << (ok ? "" : " FAILS");
                }
                std::cout << "        " << id << " | " << pr.name << " | " << line << std::endl;
                if (all) ++held; else failed.add (pr.name + ": " + line);
            }
            if (auto* o = mine.getDynamicObject())
                for (auto& kv : o->getProperties())
                    if (! names.contains (kv.name.toString())) failed.add (kv.name.toString() + ": an intent with no preset");
            check (failed.isEmpty(), juce::String ("116: ") + id + ": " + juce::String (held) + " of " + juce::String (count) + " presets do what they say"
                                         + (failed.isEmpty() ? juce::String() : ": " + failed.joinIntoString (" | ")));
        }
    }
}
