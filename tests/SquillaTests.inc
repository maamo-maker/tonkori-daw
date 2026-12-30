// Included by EngineSelfTest.cpp. Group 254: Squilla, a mantis shrimp's strike (stage 1 of four: the sound).
//
//   What is held, each against a number:
//     the null        Strike 0, Fluoresce 0, no layers, nothing over the ceiling: what leaves is what came in, to the bit
//     the saddle      a full spring raises a hit's attack; a spring that has had no time to load does not
//     the dactyl      a Smasher's blow starts with the hit and stays; a Spearer's is up before the hit and gone after it
//     cavitation      the second blow comes when asked, at Minnaert's pitch for the bubble and the depth, and only from a Smasher
//     the rumble      20 to 60 Hz with its second harmonic, in tune with a key, in groups a sixteenth apart
//     fluoresce       the top of the sound comes back an octave and two octaves lower; what is not in the top does not
//     the helicoid    twelve layers lower the peak and leave every partial at its level, within 0.01 dB
//     the telson      nothing leaves over the ceiling, between samples either
//     and             the latency reported, 32-bit against 64-bit, reset, block size, channels, every control moved on drums
//
// Written with the effect, before its first run; fxt and newfx are M11Tests.inc's and M22Tests.inc's helpers.

#include "../src/fx/SquillaDsp.h"

namespace squillatest
{
    using namespace fxt;
    namespace sq = tonkori::fx::squilla;
    static constexpr double rate = 48000.0;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("fx.squilla"); }

    /** Drum-like hits: a thump and some noise, loudest at once and dying away in 30 ms. */
    inline juce::AudioBuffer<float> drums (double seconds, double everyMs, float level, int channels = 2, double firstMs = 100.0)
    {
        juce::AudioBuffer<float> b (channels, (int) (rate * seconds));
        b.clear();
        juce::Random g (254);
        const int every = (int) std::lround (everyMs * 0.001 * rate), first = (int) std::lround (firstMs * 0.001 * rate);
        for (int at = first; at < b.getNumSamples(); at += every)
            for (int i = 0; i < every && at + i < b.getNumSamples(); ++i)
            {
                const double t = i / rate;
                const float v = level * (float) (std::exp (-t / 0.030) * (0.6 * std::cos (2.0 * fd::pi * 180.0 * t) + 0.4 * (g.nextDouble() * 2.0 - 1.0)));
                for (int c = 0; c < channels; ++c) b.setSample (c, at + i, v);
            }
        return b;
    }

    /** One short click at a moment: 2 ms of a 2 kHz burst, then nothing. */
    inline juce::AudioBuffer<float> click (double seconds, int at, float level, int channels = 2)
    {
        juce::AudioBuffer<float> b (channels, (int) (rate * seconds));
        b.clear();
        for (int i = 0; i < 96; ++i)
            for (int c = 0; c < channels; ++c) b.setSample (c, at + i, level * (float) (std::cos (2.0 * fd::pi * 2000.0 * i / rate) * std::exp (-i / 24.0)));
        return b;
    }

    inline double rmsOf (const juce::AudioBuffer<double>& b, int ch, int from, int to)
    {
        double s = 0.0;
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i) s += b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (s / juce::jmax (1, to - from));
    }
    inline double rmsOf (const juce::AudioBuffer<float>& b, int ch, int from, int to)
    {
        double s = 0.0;
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i) s += (double) b.getSample (ch, i) * b.getSample (ch, i);
        return std::sqrt (s / juce::jmax (1, to - from));
    }
    inline double peakOf (const juce::AudioBuffer<double>& b, int ch, int from, int to)
    {
        double m = 0.0;
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i) m = juce::jmax (m, std::abs (b.getSample (ch, i)));
        return m;
    }
    inline double db (double ratio) { return 20.0 * std::log10 (juce::jmax (1.0e-30, ratio)); }

    /** The amplitude of one frequency over a stretch (a sine of amplitude 1 reads 1). */
    inline double tone (const juce::AudioBuffer<double>& b, int ch, int from, int to, double hz)
    {
        double re = 0.0, im = 0.0;
        for (int i = from; i < to; ++i)
        {
            const double w = 2.0 * fd::pi * hz * i / rate, x = b.getSample (ch, i);
            re += x * std::cos (w); im += x * std::sin (w);
        }
        return 2.0 * std::sqrt (re * re + im * im) / juce::jmax (1, to - from);
    }

    /** The pitch of a stretch, from where it crosses zero going up (the crossings placed between samples). */
    inline double pitchOf (const juce::AudioBuffer<double>& b, int ch, int from, int to)
    {
        double first = -1.0, last = -1.0;
        int count = 0;
        for (int i = from + 1; i < to; ++i)
        {
            const double a = b.getSample (ch, i - 1), c = b.getSample (ch, i);
            if (a < 0.0 && c >= 0.0)
            {
                const double at = (double) (i - 1) + a / (a - c);
                if (first < 0.0) first = at; else ++count;
                last = at;
            }
        }
        return count > 0 ? (double) count * rate / (last - first) : 0.0;
    }

    /** The largest value between the samples as well as on them: 32 points a sample through a 128-tap windowed sinc
        (a tone at the very top of the band crests 0.01 dB over the nearest of them). Read where a sample is at least
        `from`: nothing that matters to a ceiling lies between two samples far under it. */
    inline double truePeak (const juce::AudioBuffer<double>& b, int ch, double from)
    {
        static constexpr int phases = 32, taps = 128;
        static std::vector<std::array<double, taps>> kernel;
        if (kernel.empty())
        {
            kernel.resize (phases);
            auto bessel = [] (double x) { double sum = 1.0, term = 1.0; for (int k = 1; k < 80; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; } return sum; };
            for (int ph = 0; ph < phases; ++ph)
            {
                double sum = 0.0;
                for (int j = 0; j < taps; ++j)
                {
                    const double t = (double) (j - taps / 2) - (double) ph / phases, u = juce::jlimit (-1.0, 1.0, t / (taps * 0.5));
                    const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (fd::pi * t) / (fd::pi * t);
                    kernel[(size_t) ph][(size_t) j] = sinc * bessel (10.0 * std::sqrt (1.0 - u * u)) / bessel (10.0);
                    sum += kernel[(size_t) ph][(size_t) j];
                }
                for (auto& k : kernel[(size_t) ph]) k /= sum;
            }
        }
        const double* x = b.getReadPointer (ch);
        double m = 0.0;
        for (int i = taps / 2; i < b.getNumSamples() - taps / 2; ++i)
        {
            if (std::abs (x[i]) < from && std::abs (x[i + 1]) < from) continue;
            for (int ph = 0; ph < phases; ++ph)
            {
                double s = 0.0;
                for (int j = 0; j < taps; ++j) s += kernel[(size_t) ph][(size_t) j] * x[i + j - taps / 2];
                m = juce::jmax (m, std::abs (s));
            }
        }
        return m;
    }

    /** Sets a processor up: every part off but what is named. */
    inline std::unique_ptr<fx::Processor> quiet()
    {
        auto p = make();
        setP (*p, "strike", 0.0f); setP (*p, "blowAt", 0.0f); setP (*p, "rumble", 0.0f); setP (*p, "fluoresce", 0.0f);
        setP (*p, "layers", 0.0f); setP (*p, "ceiling", 0.0f);
        return p;
    }

    /** What was added: the output less the input, the input moved by the latency. */
    inline juce::AudioBuffer<double> added (const juce::AudioBuffer<double>& out, const juce::AudioBuffer<float>& in, int latency)
    {
        juce::AudioBuffer<double> d (out.getNumChannels(), out.getNumSamples());
        d.clear();
        for (int c = 0; c < d.getNumChannels(); ++c)
            for (int i = latency; i < d.getNumSamples(); ++i) d.setSample (c, i, out.getSample (c, i) - (double) in.getSample (c, i - latency));
        return d;
    }

    inline void tests()
    {
        auto probe = make();
        if (probe == nullptr) { check (false, "Squilla: in the catalogue (fx.squilla)"); return; }
        probe->setRateAndBufferSizeDetails (rate, 256);
        probe->prepareToPlay (rate, 256);
        const int L = probe->getLatencySamples();
        const int look = (int) std::lround (0.003 * rate);

        // ===== it is there, with its controls
        {
            juce::StringArray missing;
            for (auto* id : { "strike", "load", "mode", "blowAt", "blowMs", "bubble", "depth", "rumble", "rumbleHz", "rumbleKey", "group", "fluoresce", "layers", "turn", "ceiling" })
                if (probe->apvts.getParameter (id) == nullptr) missing.add (id);
            check (probe->info.name == "Squilla" && probe->info.category == "Dynamics" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing(),
                   "Squilla: in the catalogue under Dynamics, a 64-bit processor with its 15 controls" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
        }

        // ===== the null: with nothing asked of it, what leaves is what came in, to the bit
        {
            auto in = drums (2.0, 250.0, 0.5f);
            auto p = quiet();
            auto out = newfx::runD (*p, in, rate);
            double worst = 0.0;
            for (int c = 0; c < 2; ++c)
                for (int i = L; i < out.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (out.getSample (c, i) - (double) in.getSample (c, i - L)));
            check (worst == 0.0, "Squilla: Strike 0, Fluoresce 0, no layers, nothing over the ceiling: the output is the input, to the bit, "
                                     + juce::String (L) + " samples later (the largest difference: " + juce::String (worst, 12) + ")");
        }

        // ===== the latency: the same in both modes, what the parts add up to at each rate, and where an impulse leaves
        {
            juce::StringArray wrong;
            for (double r : { 44100.0, 48000.0, 96000.0 })
                for (float mode : { 0.0f, 1.0f })
                {
                    auto p = make();
                    setP (*p, "mode", mode);
                    p->setRateAndBufferSizeDetails (r, 256);
                    p->prepareToPlay (r, 256);
                    const int want = (int) std::lround (0.003 * r) + (int) std::lround (0.002 * r) + 48 + 12;
                    if (p->getLatencySamples() != want) wrong.add (juce::String (r / 1000.0, 1) + " kHz mode " + juce::String ((int) mode) + ": " + juce::String (p->getLatencySamples()) + " for " + juce::String (want));
                }
            check (wrong.isEmpty(), "Squilla: the latency is the 3 ms it looks ahead, the ceiling's 2 ms and its 60 samples, the same in both modes"
                                        + (wrong.isEmpty() ? juce::String() : " (" + wrong.joinIntoString ("; ") + ")"));
        }
        newfx::common ({ "fx.squilla" }, "Squilla", 12);

        // ===== the saddle and the dactyl
        {
            // hits half a second apart at -20 dBFS; the ceiling out of reach. The attack is the hit's first 10 ms, the tail what it is 150 ms on
            auto in = drums (3.0, 500.0, 0.1f);
            const int first = (int) (0.1 * rate), every = (int) (0.5 * rate);
            auto rise = [&] (const juce::AudioBuffer<double>& out, int hit, int fromMs, int toMs)
            {
                const int a = first + hit * every + (int) (fromMs * 0.001 * rate), b = first + hit * every + (int) (toMs * 0.001 * rate);
                return db (rmsOf (out, 0, a + L, b + L) / rmsOf (in, 0, a, b));
            };
            auto p = quiet();
            setP (*p, "strike", 100.0f); setP (*p, "load", 100.0f);
            auto out = newfx::runD (*p, in, rate);
            const double attack = rise (out, 2, 0, 10), tail = rise (out, 2, 150, 350);
            check (attack > 8.0 && attack < 12.1 && std::abs (tail) < 0.1,
                   "Squilla: Strike 100 % from a full spring raises a hit's first 10 ms by " + juce::String (attack, 1) + " dB (8 to 12) and leaves it alone from 150 ms on (" + juce::String (tail, 2) + " dB)");

            auto half = quiet();
            setP (*half, "strike", 50.0f); setP (*half, "load", 100.0f);
            const double attackHalf = rise (newfx::runD (*half, in, rate), 2, 0, 10);
            check (attackHalf > attack * 0.4 && attackHalf < attack * 0.6, "Squilla: Strike 50 % raises it half as far in dB (" + juce::String (attackHalf, 1) + " of " + juce::String (attack, 1) + ")");

            // the spring: Load 2 s and hits a quarter of a second apart. The first hit finds it full; the rest find what 250 ms put back
            auto fastIn = drums (2.0, 250.0, 0.1f);
            auto riseFast = [&] (const juce::AudioBuffer<double>& o, int hit)
            {
                const int a = first + hit * (every / 2), b = a + (int) (0.010 * rate);
                return db (rmsOf (o, 0, a + L, b + L) / rmsOf (fastIn, 0, a, b));
            };
            auto slow = quiet();
            setP (*slow, "strike", 100.0f); setP (*slow, "load", 2000.0f);
            auto slowOut = newfx::runD (*slow, fastIn, rate);
            const double firstHit = riseFast (slowOut, 0), fourth = riseFast (slowOut, 3);
            const double wantFourth = attack * (1.0 - std::exp (-3.0 * 0.25 / 2.0));          // 95 % full after Load
            auto quick = quiet();
            setP (*quick, "strike", 100.0f); setP (*quick, "load", 5.0f);
            auto quickOut = newfx::runD (*quick, fastIn, rate);
            const double q1 = riseFast (quickOut, 0), q4 = riseFast (quickOut, 3);
            check (firstHit > 8.0 && std::abs (fourth - wantFourth) < 1.0 && std::abs (q4 - q1) < 0.5 && q4 > 8.0,
                   "Squilla: the spring. Load 2 s: the first hit is raised " + juce::String (firstHit, 1) + " dB, the fourth, 250 ms after the third, "
                       + juce::String (fourth, 1) + " dB (what 250 ms puts back: " + juce::String (wantFourth, 1) + "). Load 5 ms: every hit the same ("
                       + juce::String (q1, 1) + " and " + juce::String (q4, 1) + " dB)");

            // the two blows: the gain on the hit's first sample, and 20 ms into it
            auto gainAtMs = [&] (const juce::AudioBuffer<double>& o, double ms)
            {
                const int a = first + 2 * every + (int) std::lround (ms * 0.001 * rate);
                return db (rmsOf (o, 0, a + L, a + L + 48) / rmsOf (in, 0, a, a + 48));
            };
            auto spear = quiet();
            setP (*spear, "strike", 100.0f); setP (*spear, "load", 100.0f); setP (*spear, "mode", 1.0f);
            auto spearOut = newfx::runD (*spear, in, rate);
            const int hitAt = first + 2 * every;
            const double smashFirst = db (std::abs (out.getSample (0, hitAt + L)) / std::abs ((double) in.getSample (0, hitAt)));
            const double spearFirst = db (std::abs (spearOut.getSample (0, hitAt + L)) / std::abs ((double) in.getSample (0, hitAt)));
            const double smashLater = gainAtMs (out, 20.0), spearLater = gainAtMs (spearOut, 20.0);
            check (smashFirst < 1.5 && spearFirst > 10.0 && smashLater > 4.0 && spearLater < 1.0,
                   "Squilla: a Smasher's blow starts with the hit (its first sample +" + juce::String (smashFirst, 1) + " dB) and stays (+" + juce::String (smashLater, 1)
                       + " dB 20 ms in); a Spearer's is up before the hit (+" + juce::String (spearFirst, 1) + " dB) and gone 20 ms in (+" + juce::String (spearLater, 1) + " dB)");
        }

        // ===== the hits it finds
        {
            auto count = [] (const juce::AudioBuffer<float>& in)
            {
                auto p = make();
                run (*p, in, rate);
                return fx::squillaHitsForTest (*p);
            };
            juce::AudioBuffer<float> steady (2, (int) (rate * 4.0));
            juce::Random g (7);
            for (int i = 0; i < steady.getNumSamples(); ++i)
            {
                const double t = i / rate, tremolo = 1.0 + 0.3 * std::sin (2.0 * fd::pi * 4.0 * t);        // 5 dB of tremolo, four times a second
                const float v = (float) (tremolo * (0.1 * std::sin (2.0 * fd::pi * 100.0 * t) + 0.1 * std::sin (2.0 * fd::pi * 1000.0 * t)) + 0.003 * (g.nextDouble() * 2.0 - 1.0));
                steady.setSample (0, i, v); steady.setSample (1, i, v);
            }
            juce::AudioBuffer<float> none (2, 48000); none.clear();
            const int held = count (steady), loop = count (drums (2.05, 250.0, 0.3f)), roll = count (drums (0.59, 50.0, 0.3f)), silent = count (none);
            check (held == 1 && loop == 8 && roll == 10 && silent == 0,
                   "Squilla: a hit is where a sound starts. Two tones with tremolo for 4 s: " + juce::String (held) + " (their start); eight hits 250 ms apart: "
                       + juce::String (loop) + "; a roll of ten 50 ms apart: " + juce::String (roll) + "; silence: " + juce::String (silent));
        }

        // ===== cavitation: the second blow
        {
            check (std::abs (sq::bubbleHz (1.0, 0.0) - 3260.0) < 0.5 && std::abs (sq::bubbleHz (0.2, 0.0) - 16300.0) < 1.0 && std::abs (sq::bubbleHz (20.0, 0.0) - 163.0) < 0.1
                       && std::abs (sq::bubbleHz (1.0, 10.0) / sq::bubbleHz (1.0, 0.0) - std::sqrt (2.0)) < 1.0e-9
                       && std::abs (sq::bubbleHz (1.0, 100.0) / sq::bubbleHz (1.0, 0.0) - std::sqrt (11.0)) < 1.0e-9,
                   "Squilla: the bubble's pitch is 3.26 / radius in metres (1 mm: 3.26 kHz; 0.2 mm: 16.3 kHz; 20 mm: 163 Hz), 1.41 times higher at 10 m and 3.32 times at 100 m");

            const int at = 4800;
            auto in = click (0.5, at, 0.5f);
            struct Case { float mm, depth; double afterMs; };
            juce::StringArray off;
            juce::String heard;
            for (auto k : { Case { 1.0f, 0.0f, 30.0 }, Case { 1.0f, 10.0f, 30.0 }, Case { 5.0f, 0.0f, 12.0 }, Case { 20.0f, 30.0f, 0.5 } })
            {
                auto p = quiet();
                setP (*p, "strike", 100.0f); setP (*p, "blowAt", 1.0f); setP (*p, "blowMs", (float) k.afterMs); setP (*p, "bubble", k.mm); setP (*p, "depth", k.depth);
                auto none = quiet();
                setP (*none, "strike", 100.0f); setP (*none, "bubble", k.mm); setP (*none, "depth", k.depth);
                auto with = newfx::runD (*p, in, rate), without = newfx::runD (*none, in, rate);
                juce::AudioBuffer<double> blow (1, with.getNumSamples());
                for (int i = 0; i < blow.getNumSamples(); ++i) blow.setSample (0, i, with.getSample (0, i) - without.getSample (0, i));      // the second blow alone
                const double want = sq::bubbleHz (k.mm, k.depth), cycle = rate / want;
                const int begins = at + L + (int) std::lround (k.afterMs * 0.001 * rate);
                // the ring, once the crack that opens it has gone (3 ms), over twelve cycles or 4 ms
                const int from = begins + (int) (0.003 * rate), to = from + juce::jmax ((int) (0.004 * rate), (int) (12.0 * cycle));
                const double is = pitchOf (blow, 0, from, to);
                const double before = peakOf (blow, 0, 0, begins), onset = std::abs (blow.getSample (0, begins));
                heard += (heard.isEmpty() ? "" : "; ") + juce::String (k.mm, 1) + " mm at " + juce::String (k.depth, 1) + " m: " + juce::String (is, 1) + " Hz for " + juce::String (want, 1);
                if (std::abs (is / want - 1.0) > 0.01) off.add ("pitch " + juce::String (is, 1) + " for " + juce::String (want, 1));
                if (before > 1.0e-12) off.add ("something before it (" + juce::String (before, 9) + ")");
                if (onset < 0.15 || onset > 0.45) off.add ("its first sample " + juce::String (onset, 3) + " for a hit of 0.5");
            }
            check (off.isEmpty(), "Squilla: the second blow begins on the sample asked for, half the hit's size at Strike 100 %, and rings at the bubble's pitch within 1 % ("
                                      + heard + ")" + (off.isEmpty() ? juce::String() : " (not: " + off.joinIntoString ("; ") + ")"));

            // only a Smasher has one; Off is off; and it follows the tempo's notes when asked (no host here: 120 BPM, a 1/16 is 125 ms)
            auto alone = [&] (std::function<void (fx::Processor&)> set, int fromMs, int toMs)
            {
                auto p = quiet();
                setP (*p, "strike", 100.0f); setP (*p, "blowAt", 1.0f); setP (*p, "blowMs", 30.0f);
                set (*p);
                auto none = quiet();
                setP (*none, "strike", 100.0f);
                if (p->raw ("mode") > 0.5f) setP (*none, "mode", 1.0f);
                auto with = newfx::runD (*p, in, rate), without = newfx::runD (*none, in, rate);
                double m = 0.0;
                for (int i = at + L + (int) (fromMs * 0.001 * rate); i < at + L + (int) (toMs * 0.001 * rate); ++i) m = juce::jmax (m, std::abs (with.getSample (0, i) - without.getSample (0, i)));
                return m;
            };
            const double smasher = alone ([] (fx::Processor&) {}, 29, 40);
            const double spearer = alone ([] (fx::Processor& p) { setP (p, "mode", 1.0f); }, 0, 300);
            const double offIs = alone ([] (fx::Processor& p) { setP (p, "blowAt", 0.0f); }, 0, 300);
            const double early = alone ([] (fx::Processor& p) { setP (p, "blowAt", 4.0f); }, 0, 124), onTheNote = alone ([] (fx::Processor& p) { setP (p, "blowAt", 4.0f); }, 125, 130);
            check (smasher > 0.15 && spearer == 0.0 && offIs == 0.0 && early == 0.0 && onTheNote > 0.15,
                   "Squilla: a Smasher has a second blow (" + juce::String (smasher, 3) + "), a Spearer has none (" + juce::String (spearer, 9) + "), No second blow is none ("
                       + juce::String (offIs, 9) + "), and set to 1/16 it comes a sixteenth after the hit, 125 ms at 120 BPM (" + juce::String (early, 9) + " before, "
                       + juce::String (onTheNote, 3) + " then)");
        }

        // ===== depth dulls what the strike adds
        {
            auto in = drums (2.0, 500.0, 0.1f);
            auto band = [&] (float depth, double hz)
            {
                auto p = quiet();
                setP (*p, "strike", 100.0f); setP (*p, "load", 100.0f); setP (*p, "depth", depth);
                auto extra = added (newfx::runD (*p, in, rate), in, L);
                const int a = (int) (1.1 * rate) + L;
                return tone (extra, 0, a, a + 480, hz);                        // the hit's first 10 ms, at one frequency
            };
            const double top = db (band (100.0f, 12000.0) / band (0.0f, 12000.0)), bottom = db (band (100.0f, 200.0) / band (0.0f, 200.0));
            check (top < -10.0 && std::abs (bottom) < 1.0,
                   "Squilla: at 100 m what the strike adds is " + juce::String (-top, 1) + " dB down at 12 kHz (over 10) and as it was at 200 Hz (" + juce::String (bottom, 2) + " dB)");
        }

        // ===== the rumble
        {
            juce::StringArray keys;
            bool inRange = true;
            for (int k = 0; k < 12; ++k) inRange = inRange && sq::keyHz (k) >= 20.0 && sq::keyHz (k) <= 60.0;
            check (inRange && std::abs (sq::keyHz (9) - 27.5) < 0.001 && std::abs (sq::keyHz (4) - 20.602) < 0.001 && std::abs (sq::keyHz (0) - 32.703) < 0.001,
                   "Squilla: every key's note for the low voice lies from 20 to 60 Hz (A: 27.5 Hz, E: 20.6 Hz, C: 32.7 Hz)");

            const int at = 4800;
            auto in = click (1.5, at, 0.5f);
            auto voice = [&] (std::function<void (fx::Processor&)> set)
            {
                auto p = quiet();
                setP (*p, "strike", 100.0f); setP (*p, "rumble", 100.0f); setP (*p, "rumbleHz", 40.0f);
                set (*p);
                auto none = quiet();
                setP (*none, "strike", 100.0f);
                auto with = newfx::runD (*p, in, rate), without = newfx::runD (*none, in, rate);
                juce::AudioBuffer<double> d (1, with.getNumSamples());
                for (int i = 0; i < d.getNumSamples(); ++i) d.setSample (0, i, with.getSample (0, i) - without.getSample (0, i));
                return d;
            };
            const int a = at + L, b = a + (int) (0.25 * rate);                  // ten cycles of 40 Hz
            auto once = voice ([] (fx::Processor&) {});
            const double f1 = tone (once, 0, a, b, 40.0), f2 = tone (once, 0, a, b, 80.0), f3 = tone (once, 0, a, b, 120.0), far = tone (once, 0, a, b, 1000.0);
            const double before = peakOf (once, 0, 0, a), loudest = peakOf (once, 0, a, b);
            check (f1 > 0.02 && f2 / f1 > 0.45 && f2 / f1 < 0.75 && f3 < f1 * 0.2 && far < f1 * 0.01 && before == 0.0 && loudest < 0.5 * 0.71,
                   "Squilla: the low voice answers a hit at 40 Hz with its second harmonic " + juce::String (f2 / f1, 2) + " of the first (set: 0.6), little else (120 Hz: "
                       + juce::String (f3 / f1, 2) + "; 1 kHz: " + juce::String (far / f1, 4) + "), nothing before the hit, and no louder than 0.7 of it (" + juce::String (loudest / 0.5, 2) + ")");

            auto inA = voice ([] (fx::Processor& p) { setP (p, "rumbleKey", 10.0f); });      // A
            const double atA = tone (inA, 0, a, b, 27.5), at40 = tone (inA, 0, a, b, 40.0);
            const double freeA = tone (once, 0, a, b, 27.5);
            check (atA > 3.0 * at40 && atA > 3.0 * freeA, "Squilla: with its key set to A the low voice is at 27.5 Hz (" + juce::String (atA, 3) + " there, "
                                                               + juce::String (at40, 3) + " at 40 Hz; free at 40 Hz it has " + juce::String (freeA, 3) + " at 27.5)");

            // a group of three: three swells a sixteenth apart (125 ms at 120 BPM), and no fourth
            auto three = voice ([] (fx::Processor& p) { setP (p, "group", 3.0f); });
            auto swell = [&] (const juce::AudioBuffer<double>& d, double fromMs, double toMs) { return rmsOf (d, 0, a + (int) (fromMs * 0.001 * rate), a + (int) (toMs * 0.001 * rate)); };
            juce::String shape;
            bool groups = true;
            for (int k = 0; k < 3; ++k)
            {
                const double up = swell (three, k * 125.0 + 35.0, k * 125.0 + 85.0), down = swell (three, k * 125.0 + 110.0, k * 125.0 + 135.0);
                shape += juce::String (up, 3) + " " + juce::String (down, 3) + " ";
                if (k < 2) groups = groups && up > down * 1.25;
            }
            const double fourth = swell (three, 3 * 125.0 + 35.0, 3 * 125.0 + 85.0), third = swell (three, 2 * 125.0 + 35.0, 2 * 125.0 + 85.0);
            const double onceThird = swell (once, 2 * 125.0 + 35.0, 2 * 125.0 + 85.0);
            check (groups && fourth < third * 0.5 && third > onceThird * 4.0,
                   "Squilla: a group of three is three swells 125 ms apart and no fourth (each swell and the dip after it: " + shape.trim() + "; where a fourth would be: "
                       + juce::String (fourth, 3) + "; a single answer has " + juce::String (onceThird, 3) + " left where the third is)");
        }

        // ===== fluoresce
        {
            auto given = [&] (double hz, float amount, double readHz)
            {
                auto p = quiet();
                setP (*p, "fluoresce", amount);
                auto extra = added (newfx::runD (*p, sine (hz, 0.2f, rate, 1.0), rate), sine (hz, 0.2f, rate, 1.0), L);
                return tone (extra, 0, 24000, 43200, readHz);
            };
            const double octave = given (8000.0, 100.0f, 4000.0), two = given (8000.0, 100.0f, 2000.0), halfAmount = given (8000.0, 50.0f, 4000.0);
            const double offIs = given (8000.0, 0.0f, 4000.0), midrange = given (1000.0, 100.0f, 500.0);
            check (octave > 0.2 * 0.4 && two > 0.2 * 0.1 && std::abs (halfAmount / octave - 0.5) < 0.01 && offIs == 0.0 && midrange < octave * 0.06,
                   "Squilla: an 8 kHz tone at 0.2 comes back at 4 kHz (" + juce::String (octave, 3) + ") and at 2 kHz (" + juce::String (two, 3) + "), half as much at 50 % ("
                       + juce::String (halfAmount, 3) + "), not at all at 0 (" + juce::String (offIs, 9) + "); a 1 kHz tone, which is not the top of the sound, gives back "
                       + juce::String (db (midrange / octave), 1) + " dB less");
        }

        // ===== the helicoid
        {
            // forty partials of 100 Hz, all cresting together: as peaky as a sound gets
            juce::AudioBuffer<float> in (2, (int) (rate * 1.0));
            for (int i = 0; i < in.getNumSamples(); ++i)
            {
                double v = 0.0;
                for (int k = 1; k <= 40; ++k) v += std::cos (2.0 * fd::pi * 100.0 * k * i / rate);
                in.setSample (0, i, (float) (v * 0.5 / 40.0)); in.setSample (1, i, (float) (v * 0.5 / 40.0));
            }
            auto through = [&] (float layers, float turn)
            {
                auto p = quiet();
                setP (*p, "layers", layers); setP (*p, "turn", turn);
                return newfx::runD (*p, in, rate);
            };
            auto flat = through (0.0f, 50.0f), twelve = through (12.0f, 50.0f), four = through (4.0f, 50.0f), sharp = through (12.0f, 100.0f);
            const int a = 24000, b = 43200;                       // 0.4 s: forty periods
            double worst = 0.0;
            for (int k = 1; k <= 40; ++k) worst = juce::jmax (worst, std::abs (db (tone (twelve, 0, a, b, 100.0 * k) / tone (flat, 0, a, b, 100.0 * k))),
                                                              std::abs (db (tone (sharp, 0, a, b, 100.0 * k) / tone (flat, 0, a, b, 100.0 * k))));
            const double p0 = peakOf (flat, 0, a, b), p4 = peakOf (four, 0, a, b), p12 = peakOf (twelve, 0, a, b);
            check (worst < 0.01 && p12 < p0 * 0.6 && p4 < p0 * 0.85 && p12 < p4,
                   "Squilla: twelve layers bring the peak of forty partials cresting together from " + juce::String (p0, 3) + " to " + juce::String (p12, 3) + " (four layers: "
                       + juce::String (p4, 3) + ") and leave every partial at its level (the furthest out: " + juce::String (worst, 5) + " dB; 0.01 allowed)");
        }

        // ===== the telson
        {
            juce::StringArray over;
            juce::String read;
            for (float ceiling : { -1.0f, -6.0f, -12.0f })
            {
                auto p = make();
                setP (*p, "strike", 100.0f); setP (*p, "load", 30.0f); setP (*p, "blowMs", 0.5f); setP (*p, "bubble", 0.4f); setP (*p, "rumble", 100.0f);
                setP (*p, "fluoresce", 100.0f); setP (*p, "layers", 6.0f); setP (*p, "ceiling", ceiling);
                auto out = newfx::runD (*p, drums (3.0, 170.0, 0.9f), rate);
                const double tp = db (juce::jmax (truePeak (out, 0, 0.3 * fd::dbToGain (ceiling)), truePeak (out, 1, 0.3 * fd::dbToGain (ceiling))));
                read += (read.isEmpty() ? "" : ", ") + juce::String (tp, 2) + " for " + juce::String (ceiling, 1);
                if (tp > (double) ceiling) over.add (juce::String (ceiling, 1));
            }
            // and what a ceiling is for: tones whose samples never show their peaks. Near a quarter of the rate; and at the very top of the
            // band, where a peak can stand 0.17 dB over the nearest of the eight points a sample the ceiling reads
            for (double hz : { 11999.0, 23000.0, 23700.0 })
            {
                auto p = quiet();
                setP (*p, "ceiling", -1.0f);
                juce::AudioBuffer<float> in (2, 48000);
                for (int i = 0; i < in.getNumSamples(); ++i) { const float v = (float) std::sin (2.0 * fd::pi * hz * i / rate + 0.785); in.setSample (0, i, v); in.setSample (1, i, v); }
                auto out = newfx::runD (*p, in, rate);
                const double tp = db (truePeak (out, 0, 0.1));
                read += "; a full-scale tone at " + juce::String (hz / 1000.0, 3) + " kHz: " + juce::String (tp, 2);
                if (tp > -1.0) over.add ("the tone at " + juce::String (hz / 1000.0, 3) + " kHz");
            }
            check (over.isEmpty(), "Squilla: nothing leaves over the ceiling, between the samples either: drums at -1 dBFS with every part at its most, read at 32 points a sample ("
                                       + read + " dBTP)" + (over.isEmpty() ? juce::String() : " (over at: " + over.joinIntoString (", ") + ")"));
        }

        // ===== everything on: a reset one plays as a fresh one, and so does a fresh one again
        auto busy = [] ()
        {
            auto p = make();
            setP (*p, "strike", 80.0f); setP (*p, "load", 60.0f); setP (*p, "blowMs", 4.0f); setP (*p, "bubble", 3.0f); setP (*p, "depth", 20.0f); setP (*p, "rumble", 60.0f);
            setP (*p, "group", 3.0f); setP (*p, "fluoresce", 70.0f); setP (*p, "layers", 8.0f); setP (*p, "ceiling", -3.0f);
            return p;
        };
        {
            auto in = drums (2.0, 170.0, 0.7f);
            auto a = busy(), b = busy(), c = busy();
            auto first = run (*a, in, rate), again = run (*b, in, rate);
            run (*c, drums (1.0, 90.0, 0.9f), rate);
            c->reset();
            auto afterReset = run (*c, in, rate);
            bool same = true, carried = true;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < first.getNumSamples(); ++i)
                {
                    same = same && first.getSample (ch, i) == again.getSample (ch, i);
                    carried = carried && first.getSample (ch, i) == afterReset.getSample (ch, i);
                }
            check (same && carried, juce::String ("Squilla: with every part on, two fresh ones play alike to the bit") + (same ? "" : " (they do not)")
                                        + ", and one that played and was reset plays as a fresh one" + (carried ? "" : " (it does not)"));
        }

        // ===== the engine itself: the same whatever the block size, and a channel's hit stays on its channel
        {
            sq::Controls c;
            c.strike = 0.8; c.loadMs = 60.0; c.secondMs = 4.0; c.bubbleMm = 3.0; c.depthM = 20.0; c.rumble = 0.6; c.group = 3; c.fluoresce = 0.7; c.layers = 8; c.ceilingDb = -3.0;
            auto in = drums (1.5, 170.0, 0.7f, 1);
            auto play = [&] (int block)
            {
                sq::Engine e;
                e.prepare (rate, 1);
                e.set (c);
                std::vector<double> x ((size_t) in.getNumSamples());
                for (size_t i = 0; i < x.size(); ++i) x[i] = in.getSample (0, (int) i);
                for (size_t at = 0; at < x.size(); at += (size_t) block)
                {
                    double* ch[1] { x.data() + at };
                    e.process (ch, 1, (int) std::min<size_t> ((size_t) block, x.size() - at));
                }
                return x;
            };
            const auto whole = play (512);
            check (whole == play (64) && whole == play (333) && whole == play (1), "Squilla: the same to the bit in blocks of 512, 333, 64 and 1");

            // six channels, a hit on the first only: the others stay silent, to the bit
            auto p = busy();
            juce::AudioBuffer<float> six (6, (int) (rate * 1.0));
            six.clear();
            auto one = drums (1.0, 170.0, 0.7f, 1);
            six.copyFrom (0, 0, one, 0, 0, six.getNumSamples());
            p->setPlayConfigDetails (6, 6, rate, 256);
            auto out = run (*p, six, rate);
            float others = 0.0f;
            for (int ch = 1; ch < 6; ++ch) others = juce::jmax (others, out.getMagnitude (ch, 0, out.getNumSamples()));
            check (out.getNumChannels() == 6 && out.getMagnitude (0, 0, out.getNumSamples()) > 0.1f && others == 0.0f,
                   "Squilla: on six channels a hit on the first alone is struck there, and the other five stay silent (the loudest of them: " + juce::String (others, 9) + ")");
        }

        // ===== after the last hit it falls silent, with every part on
        {
            auto p = busy();
            juce::AudioBuffer<float> in (2, (int) (rate * 6.0));
            in.clear();
            auto one = drums (0.5, 170.0, 0.7f);
            for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, one, c, 0, one.getNumSamples());
            auto out = newfx::runD (*p, in, rate);
            const double tail = juce::jmax (peakOf (out, 0, (int) (rate * 4.0), out.getNumSamples()), peakOf (out, 1, (int) (rate * 4.0), out.getNumSamples()));
            bool finite = true;
            for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i));
            check (finite && tail < 1.0e-9, "Squilla: three and a half seconds after the last hit it is silent, with every part on (" + juce::String (db (tail), 1) + " dBFS)");
        }

        // ===== every control moved while drums play with every part on: finite, and still under the ceiling
        {
            juce::StringArray bad;
            int moved = 0;
            double highest = -200.0;
            auto in = drums (2.0, 170.0, 0.7f);
            auto ids = [] { juce::StringArray s; auto p = make(); for (auto* ap : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap)) if (rp->getParameterID() != "bypass") s.add (rp->getParameterID()); return s; }();
            for (auto& id : ids)
            {
                if (id == "ceiling" || id == "out" || id == "mix") continue;                    // these set the level itself
                auto p = busy();
                auto* rp = p->apvts.getParameter (id);
                if (rp == nullptr) continue;
                ++moved;
                const float farEnd = rp->getValue() < 0.5f ? 1.0f : 0.0f;
                p->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
                p->setRateAndBufferSizeDetails (rate, 256);
                p->prepareToPlay (rate, 256);
                juce::AudioBuffer<double> out (2, in.getNumSamples()), io (2, 256);
                juce::MidiBuffer midi;
                int block = 0;
                for (int s = 0; s + 256 <= in.getNumSamples(); s += 256, ++block)
                {
                    if (block % 40 == 20) rp->setValueNotifyingHost (farEnd);
                    if (block % 40 == 0 && block > 0) rp->setValueNotifyingHost (1.0f - farEnd);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) io.setSample (c, i, (double) in.getSample (c, s + i));
                    p->processBlock (io, midi);
                    for (int c = 0; c < 2; ++c) out.copyFrom (c, s, io, c, 0, 256);
                }
                bool finite = true;
                for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i));
                const double tp = finite ? db (juce::jmax (truePeak (out, 0, 0.2), truePeak (out, 1, 0.2))) : 99.0;
                if (finite) highest = juce::jmax (highest, tp);
                if (! finite) bad.add (id + " (not finite)");
                else if (tp > -3.0) bad.add (id + " (" + juce::String (tp, 2) + " dBTP)");
            }
            check (bad.isEmpty() && moved >= 14, "Squilla: each of " + juce::String (moved) + " controls thrown end to end, again and again, while drums play with every part on: every sample finite and none over the -3 dBTP ceiling (the highest: " + juce::String (highest, 2) + " dBTP)"
                                                     + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }

        // ===== its window
        {
            auto p = make();
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
            int knobs = 0, menus = 0;
            juce::StringArray outside;
            if (ed != nullptr)
            {
                std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                {
                    if (dynamic_cast<juce::Slider*> (&c) != nullptr) ++knobs;
                    if (dynamic_cast<juce::ComboBox*> (&c) != nullptr) ++menus;
                    if ((dynamic_cast<juce::Slider*> (&c) != nullptr || dynamic_cast<juce::ComboBox*> (&c) != nullptr) && c.isShowing() == false && c.isVisible())
                    {
                        const auto r = ed->getLocalArea (&c, c.getLocalBounds());
                        if (! ed->getLocalBounds().contains (r) || r.isEmpty()) outside.add (c.getName().isNotEmpty() ? c.getName() : juce::String ("a control"));
                    }
                    for (auto* k : c.getChildren()) walk (*k);
                };
                walk (*ed);
            }
            check (ed != nullptr && knobs >= 12 && menus >= 3 && outside.isEmpty(),
                   "Squilla: its window opens with every control inside it (" + juce::String (knobs) + " knobs, " + juce::String (menus) + " menus"
                       + (outside.isEmpty() ? juce::String() : "; outside: " + outside.joinIntoString (", ")) + ")");
        }
    }
}

#include "SquillaWindowTests.inc"
