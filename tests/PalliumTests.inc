// Included by EngineSelfTest.cpp, after MilnesiumTests.inc, whose helpers it uses. Group 277: Pallium, a vampire squid: the
// sound turned inside out, and the lights it leaves.
//
//   What is held, each against a number:
//     the null        no Turn, Glow, Cloud or Snow: what leaves is what came in, to the bit
//     the cloak       half way everything is as loud as everything else; all the way the gaps stand where the hits were
//     the air         what is under it is not raised; down to -120 dBFS a tone comes forward and is still clean
//     the lights      nothing is heard twice; what has ended rings on at its own pitch, for the time asked; it narrows as it
//                     dies; noise leaves none; they flash when asked, on the song's notes too
//     the cloud       each hit lets go up to a thousand sparks, over the time asked and no longer, at the pitch asked
//     the snow        what the hits leave is gathered, and falls on the bar, an octave down
//     and             no click, the latency reported, 32-bit against 64-bit, reset, block size, channels, silence, every control moved
//
// Written with the effect, before its first run.

#include "../src/fx/PalliumDsp.h"
#include "../src/fx/FxProcessors.h"

namespace palliumtest
{
    using namespace fxt;
    namespace pa = tonkori::fx::pallium;
    using milnesiumtest::rate; using milnesiumtest::Song; using milnesiumtest::play; using milnesiumtest::tones; using milnesiumtest::drums; using milnesiumtest::db;
    using milnesiumtest::rmsOf; using milnesiumtest::peakOf; using milnesiumtest::tone; using milnesiumtest::centsOff; using milnesiumtest::apart;

    /** One with its lights out: only what a test turns on is on. */
    inline std::unique_ptr<fx::Processor> make() { auto p = fx::create ("fx.pallium"); if (p != nullptr) setP (*p, "glow", 0.0f); return p; }
    inline pa::State state (fx::Processor& p) { pa::State s; fx::palliumStateForTest (p, s); return s; }

    /** A tone that is loud and quiet in turn, `each` seconds of each, the steps rounded over 5 ms. */
    inline juce::AudioBuffer<double> steps (double seconds, double each, double hz, double loud, double quiet)
    {
        juce::AudioBuffer<double> b (2, (int) (seconds * rate));
        double g = loud;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / rate, want = std::fmod (t, 2.0 * each) < each ? loud : quiet;
            g += (want - g) * (1.0 / (0.002 * rate));
            const double v = g * std::sin (2.0 * fd::pi * hz * t);
            b.setSample (0, i, v); b.setSample (1, i, 0.5 * v);
        }
        return b;
    }
    /** Tones that stop at a moment, and silence after. */
    inline juce::AudioBuffer<double> stopped (double seconds, double at, std::vector<std::pair<double, double>> parts)
    {
        auto b = tones (seconds, parts);
        for (int i = 0; i < b.getNumSamples(); ++i) { const double g = juce::jlimit (0.0, 1.0, (at - i / rate) / 0.004), h = juce::jlimit (0.0, 1.0, i / rate / 0.02); for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * g * h); }
        return b;
    }
    /** One hit: a tone that starts at once and is gone in a moment. */
    inline juce::AudioBuffer<double> hit (double seconds, double at, double hz, double level = 0.6, double tau = 0.03)
    {
        juce::AudioBuffer<double> b (2, (int) (seconds * rate)); b.clear();
        for (int i = (int) (at * rate); i < b.getNumSamples(); ++i) { const double t = i / rate - at; for (int c = 0; c < 2; ++c) b.setSample (c, i, level * std::exp (-t / tau) * std::cos (2.0 * fd::pi * hz * t)); }
        return b;
    }

    inline void tests()
    {
        auto probe = make();
        if (probe == nullptr) { check (false, "Pallium: in the catalogue (fx.pallium)"); return; }
        probe->setRateAndBufferSizeDetails (rate, 256); probe->prepareToPlay (rate, 256);
        const int L = probe->getLatencySamples(); const double lag = L / rate;

        {
            juce::StringArray missing;
            for (auto* id : { "turn", "quick", "air", "glow", "glowTime", "flash", "cloud", "cloudTime", "sparks", "snow", "falls", "body" }) if (probe->apvts.getParameter (id) == nullptr) missing.add (id);
            check (probe->info.name == "Pallium" && probe->info.category == "Creative & Multi-FX" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing(),
                   "Pallium: in the catalogue under Creative & Multi-FX, a 64-bit processor with its 12 controls" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
        }
        {
            auto in = drums (2.0, 250.0, 0.5); auto p = make(); auto out = play (*p, in);
            const double worst = apart (out, in, L, 0.0, 2.0);
            check (worst == 0.0, "Pallium: with nothing turned and no lights, the output is the input, to the bit, " + juce::String (L) + " samples later (the largest difference: " + juce::String (worst, 14) + ")");
        }
        {
            juce::StringArray wrong;
            for (double r : { 44100.0, 48000.0, 96000.0, 192000.0 })
            {
                auto p = make(); p->setRateAndBufferSizeDetails (r, 256); p->prepareToPlay (r, 256);
                const int lat = p->getLatencySamples();
                juce::AudioBuffer<double> in (2, lat + 4000); in.clear(); in.setSample (0, 1000, 0.5); in.setSample (1, 1000, 0.5);
                auto out = play (*p, in, {}, 256, nullptr, r);
                int at = -1; for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.25) { at = i; break; }
                if (at - 1000 != lat || lat > (int) (0.03 * r)) wrong.add (juce::String (r) + " Hz: says " + juce::String (lat) + ", an impulse takes " + juce::String (at - 1000));
            }
            check (wrong.isEmpty(), "Pallium: the latency it reports is what an impulse takes, at 44.1, 48, 96 and 192 kHz, and under 30 ms" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== the cloak: a tone 40 dB louder and quieter in turn
        {
            auto in = steps (8.0, 0.5, 520.0, 0.3, 0.003); juce::StringArray said, wrong;
            for (float turn : { 25.0f, 50.0f, 75.0f, 100.0f })
            {
                auto p = make(); setP (*p, "turn", turn); setP (*p, "quick", 20.0f);
                auto out = play (*p, in);
                const double hi = db (tone (out, 0, 6.2 + lag, 6.45 + lag, 520.0)), lo = db (tone (out, 0, 6.75 + lag, 6.97 + lag, 520.0)), want = 40.0 * (1.0 - 0.02 * turn);
                said.add (juce::String (hi - lo, 1));
                if (std::abs (hi - lo - want) > 2.0) wrong.add (juce::String (turn) + " %: " + juce::String (hi - lo, 1) + " dB, not " + juce::String (want, 1));
                if (turn == 50.0f && std::abs (hi - db (0.3)) > 1.5) wrong.add ("half way the loud part is at " + juce::String (hi, 1) + " dB, not where it was");
            }
            check (wrong.isEmpty(), "Pallium: the cloak: a part 40 dB over another is " + said.joinIntoString (", ") + " dB over it at a quarter, half, three quarters and all the way round (20, 0, -20 and -40 asked)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }
        {
            // music without gaps: what is loud all the time sinks and has nothing to give way to, so it is raised again
            std::vector<std::pair<double, double>> held; for (int k = 0; k < 6; ++k) held.push_back ({ 180.0 * std::pow (1.37, k), 0.08 }); auto in = tones (7.0, held); for (int i = 0; i < in.getNumSamples(); ++i) { const double g = 0.75 + 0.25 * std::sin (i / rate * 14.0); for (int c = 0; c < 2; ++c) in.setSample (c, i, in.getSample (c, i) * g); }
            juce::StringArray said, wrong; for (float turn : { 60.0f, 80.0f, 100.0f }) { auto p = make(); setP (*p, "turn", turn); auto out = play (*p, in); const double off = db (rmsOf (out, 0, 4.0, 6.9) / rmsOf (in, 0, 4.0, 6.9)); said.add (juce::String (off, 1)); if (std::abs (off) > 1.5) wrong.add (juce::String (turn)); }
            check (wrong.isEmpty(), "Pallium: held chords without a gap in them stay as loud when they are turned (" + said.joinIntoString (", ") + " dB at 60, 80 and 100 %)");
        }
        {
            // drums: the gap comes forward and the hit sinks
            auto in = drums (6.0, 500.0, 0.6); juce::Random g (4);
            for (int i = 0; i < in.getNumSamples(); ++i) { const double v = 0.0009 * (g.nextDouble() * 2.0 - 1.0); in.addSample (0, i, v); in.addSample (1, i, v); }
            auto p = make(); setP (*p, "turn", 100.0f); setP (*p, "quick", 40.0f); auto out = play (*p, in);
            const double hitIn = db (rmsOf (in, 0, 4.6, 4.63)), gapIn = db (rmsOf (in, 0, 4.95, 5.08)), hitOut = db (rmsOf (out, 0, 4.6 + lag, 4.63 + lag)), gapOut = db (rmsOf (out, 0, 4.95 + lag, 5.08 + lag));
            const double whole = db (rmsOf (out, 0, 3.0, 5.9) / rmsOf (in, 0, 3.0, 5.9));
            check (hitIn - gapIn > 40.0 && gapOut - hitOut > 15.0 && std::abs (whole) < 4.0, "Pallium: turned all the way, a drum's hit is " + juce::String (gapOut - hitOut, 1) + " dB under the room between two of them, where it was " + juce::String (hitIn - gapIn, 1) + " dB over it, and the whole is as loud as before (" + juce::String (whole, 1) + " dB)");
        }
        {
            // quickness: how long after a loud part the quiet has come up to 6 dB from where it settles
            juce::Array<double> took;
            for (float quick : { 20.0f, 200.0f })
            {
                auto in = steps (6.0, 1.0, 520.0, 0.3, 0.003); auto p = make(); setP (*p, "turn", 50.0f); setP (*p, "quick", quick);
                auto out = play (*p, in);
                double at = 9.0;
                for (double s = 5.0; s < 5.95; s += 0.005) if (db (tone (out, 0, s + lag, s + 0.03 + lag, 520.0)) > db (0.3) - 6.0) { bool stays = true; for (double q = s; q < juce::jmin (5.95, s + 0.1); q += 0.01) stays = stays && db (tone (out, 0, q + lag, q + 0.03 + lag, 520.0)) > db (0.3) - 7.0; if (stays && s > 5.01) { at = s - 5.0; break; } }
                took.add (at);
            }
            check (took[0] < 0.12 && took[1] > 0.25 && took[1] < 0.9, "Pallium: after a loud part the quiet comes forward in " + juce::String (juce::roundToInt (took[0] * 1000.0)) + " ms at a Quickness of 20 ms and in " + juce::String (juce::roundToInt (took[1] * 1000.0)) + " ms at 200 ms");
        }
        // ===== the air
        {
            auto in = steps (8.0, 0.5, 520.0, 0.3, 1.0e-5);                                   // the quiet part: -100 dBFS
            auto a = make(), b = make();
            for (auto* p : { a.get(), b.get() }) { setP (*p, "turn", 100.0f); setP (*p, "quick", 20.0f); }
            setP (*a, "air", -70.0f); setP (*b, "air", -120.0f);
            auto high = play (*a, in), low = play (*b, in);
            const double left = db (tone (high, 0, 6.75 + lag, 6.97 + lag, 520.0)) - db (tone (high, 0, 6.2 + lag, 6.45 + lag, 520.0)), came = db (tone (low, 0, 6.75 + lag, 6.97 + lag, 520.0));
            double noise = 0.0; for (double hz : { 1900.0, 3300.0, 5100.0, 7900.0, 12100.0 }) noise = juce::jmax (noise, tone (low, 0, 6.75 + lag, 6.97 + lag, hz));
            check (left < -30.0 && came > db (0.3) - 12.0 && came - db (noise) > 100.0, "Pallium: a tone at -100 dBFS stays under all the rest with Air at -70 (" + juce::String (left, 1) + " dB), and comes forward to " + juce::String (came, 1) + " dB with Air at -120, with nothing else within " + juce::String (juce::roundToInt (came - db (noise))) + " dB of it");
        }

        // ===== the lights
        const std::vector<std::pair<double, double>> chord { { 220.0, 0.12 }, { 277.18, 0.10 }, { 329.63, 0.11 }, { 880.0, 0.05 } };
        {
            auto in = stopped (6.0, 2.0, chord); auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "glowTime", 4000.0f);
            auto out = play (*p, in);
            double during = 0.0, off = 0.0, level = 0.0, fell = 0.0; const double after = db (rmsOf (in, 0, 5.0, 5.9));
            for (auto& [hz, amp] : chord)
            {
                during = juce::jmax (during, std::abs (db (tone (out, 0, 1.0 + lag, 1.9 + lag, hz) / amp)));
                off = juce::jmax (off, std::abs (centsOff (out, 0, 4.4, 5.9, hz)));
                const double life = 4.0 * juce::jlimit (0.4, 1.4, std::pow (500.0 / hz, 0.25)), a = db (tone (out, 0, 2.43, 2.57, hz)), b = db (tone (out, 0, 4.43, 4.57, hz));
                level = juce::jmax (level, std::abs (a + 60.0 * 0.5 / life - db (amp))); fell = juce::jmax (fell, std::abs ((a - b) - 60.0 * 2.0 / life));
            }
            check (during < 0.3 && after < -200.0 && off < 1.0 && level < 1.5 && fell < 1.0, "Pallium: while a chord sounds its lights add nothing (each note within " + juce::String (during, 2) + " dB of itself); when it stops they take it up where it was (within " + juce::String (level, 2)
                       + " dB), ring on at its own pitches (within " + juce::String (off, 2) + " cents) and fade at the rate asked (within " + juce::String (fell, 2) + " dB)");
        }
        {
            auto in = stopped (14.0, 1.5, { { 500.0, 0.3 } }); auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "glowTime", 120000.0f);
            auto out = play (*p, in); const double fell = db (rmsOf (out, 0, 2.0, 4.0)) - db (rmsOf (out, 0, 12.0, 14.0));
            check (std::abs (fell - 5.0) < 0.5, "Pallium: at a Glow time of two minutes a light loses " + juce::String (fell, 1) + " dB in ten seconds (5.0 asked)");
        }
        {
            // it narrows: how far the pitch strays in the first part of its life and in the last
            auto in = stopped (8.0, 1.5, { { 1000.0, 0.3 } }); auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "glowTime", 6000.0f); auto out = play (*p, in);
            auto strays = [&] (double from, double to) { double m = 0.0; for (double s = from; s < to; s += 0.1) m = juce::jmax (m, std::abs (centsOff (out, 0, s, s + 0.12, 1000.0, 30.0))); return m; };
            const double wide = strays (1.8, 3.4), narrow = strays (6.0, 7.6);
            check (wide > 1.5 && wide < 12.0 && narrow < 0.6, "Pallium: a light is " + juce::String (wide, 1) + " cents wide when it begins to fade and " + juce::String (narrow, 2) + " at the end");
        }
        {
            // forty notes left glowing: together no louder than the loudest the music has been
            juce::AudioBuffer<double> in (2, (int) (13.0 * rate)); in.clear();
            for (int k = 0; k < 40; ++k) { const double hz = 150.0 * std::pow (2.0, k * 7 % 41 / 12.0); for (int i = 0; i < (int) (0.24 * rate); ++i) { const double u = i / rate, v = 0.35 * std::sin (2.0 * juce::MathConstants<double>::pi * hz * u) * juce::jmin (1.0, u / 0.004, (0.24 - u) / 0.004); const int at = (int) (k * 0.25 * rate) + i; for (int c = 0; c < 2; ++c) in.setSample (c, at, v); } }
            auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "glowTime", 120000.0f); auto out = play (*p, in);
            const double left = db (rmsOf (out, 0, 10.6, 12.8) / (0.35 / std::sqrt (2.0))); const int lit = state (*p).ringing;
            check (left < 1.6 && left > -4.0 && lit >= 30, "Pallium: with " + juce::String (lit) + " lights left glowing by forty notes, together they are " + juce::String (left, 1) + " dB from the loudest the music was");
        }
        {
            juce::AudioBuffer<double> in (2, (int) (5.0 * rate)); juce::Random g (9);
            for (int i = 0; i < in.getNumSamples(); ++i) { const double v = i < (int) (2.0 * rate) ? 0.4 * (g.nextDouble() * 2.0 - 1.0) : 0.0; in.setSample (0, i, v); in.setSample (1, i, v); }
            auto p = make(); setP (*p, "glow", 100.0f); auto out = play (*p, in);
            const double left = db (rmsOf (out, 0, 2.4, 3.0) / rmsOf (in, 0, 0.5, 1.9));
            check (left < -20.0, "Pallium: noise leaves hardly any light: " + juce::String (left, 1) + " dB under it half a second later");
        }
        {
            juce::StringArray wrong;
            auto in = stopped (6.0, 1.0, { { 500.0, 0.3 } });
            auto look = [&] (int flash, Song* song)
            {
                auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "glowTime", 30000.0f); setP (*p, "flash", (float) flash);
                auto out = play (*p, in, {}, 256, song);
                std::vector<double> peaks; double last = 0.0, before = 0.0;
                for (double s = 1.5; s < 5.9; s += 0.005) { const double v = rmsOf (out, 0, s, s + 0.01); if (before > last && before > v && before > 0.05) peaks.push_back (s); last = before; before = v; }
                return peaks;
            };
            const auto two = look (2, nullptr);
            double gap = 0.0; for (size_t k = 1; k < two.size(); ++k) gap = juce::jmax (gap, std::abs (two[k] - two[k - 1] - 0.5));
            Song song; song.bpm = 150.0; const auto quarter = look (5, &song);                                          // a quarter note: 0.4 s
            double off = 0.0; for (double s : quarter) { const double beat = (s - lag) * 150.0 / 60.0; off = juce::jmax (off, std::abs (beat - std::round (beat)) * 0.4); }
            check (two.size() >= 8 && gap < 0.02 && quarter.size() >= 9 && off < 0.02, "Pallium: twice a second the lights flash " + juce::String ((int) two.size()) + " times in 4.4 seconds, half a second apart within " + juce::String (juce::roundToInt (gap * 1000.0)) + " ms; on quarter notes at 150 BPM each flash is on its beat within " + juce::String (juce::roundToInt (off * 1000.0)) + " ms");
        }
        {
            auto in = stopped (4.0, 2.0, { { 440.0, 0.3 } }); auto p = make(); setP (*p, "glow", 100.0f); setP (*p, "body", 0.0f); setP (*p, "glowTime", 8000.0f);
            auto out = play (*p, in); const double during = db (rmsOf (out, 0, 1.0, 1.9) / rmsOf (in, 0, 1.0, 1.9)), after = db (rmsOf (out, 0, 2.2, 2.8) / rmsOf (in, 0, 1.0, 1.9));
            check (std::abs (during) < 0.5 && after > -4.5 && after < -2.0, "Pallium: with the Body gone only the lights are heard: the note is all light while it sounds (" + juce::String (during, 2) + " dB) and goes on after it (" + juce::String (after, 1) + " dB)");
        }

        // ===== the cloud
        {
            auto in = drums (4.0, 250.0, 0.6); auto p = make(); setP (*p, "cloud", 20.0f); setP (*p, "cloudTime", 300.0f); play (*p, in);
            const int hits = state (*p).hits;
            check (hits == 16, "Pallium: of 16 drum hits it finds " + juce::String (hits));
        }
        {
            juce::StringArray wrong; juce::Array<int> counts; double late = -400.0, early = 0.0, mid = 0.0;
            for (float amount : { 10.0f, 50.0f, 100.0f })
            {
                auto in = hit (5.0, 0.5, 700.0); auto p = make(); setP (*p, "cloud", amount); setP (*p, "cloudTime", 2000.0f); setP (*p, "sparks", 0.0f);
                int most = 0; std::vector<std::pair<double, std::function<void()>>> acts; for (int k = 0; k < 20; ++k) acts.push_back ({ 0.5 + 0.01 * k, [&] { most = juce::jmax (most, state (*p).sparks); } });
                auto out = play (*p, in, acts); counts.add (most);
                if (amount == 100.0f) { early = db (rmsOf (out, 0, 0.7, 1.0)); mid = db (rmsOf (out, 0, 1.4, 1.8)); late = db (rmsOf (out, 0, 2.6 + lag, 4.9)); }
                if (state (*p).sparks != 0) wrong.add ("sparks left at the end");
            }
            check (wrong.isEmpty() && counts[0] >= 8 && counts[0] <= 12 && counts[1] == 250 && counts[2] == 1000 && early > -45.0 && mid > -60.0 && mid < early - 3.0 && late < -190.0,
                   "Pallium: a hit lets go " + juce::String (counts[0]) + ", " + juce::String (counts[1]) + " and " + juce::String (counts[2]) + " sparks at a Cloud of 10, 50 and 100 %; they thin out (" + juce::String (early, 1) + " dB, then " + juce::String (mid, 1)
                       + " dB) and are all out after the time asked (" + juce::String (late, 0) + " dB)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }
        {
            juce::StringArray wrong;
            for (auto [kind, hz] : { std::pair<int, double> { 0, 1500.0 }, { 1, 3000.0 } })
            {
                auto in = hit (3.0, 0.5, 1500.0, 0.6, 0.12); auto p = make(); setP (*p, "cloud", 100.0f); setP (*p, "cloudTime", 2000.0f); setP (*p, "sparks", (float) kind); setP (*p, "body", 0.0f);
                auto out = play (*p, in);
                double here = 0.0, there = 0.0; for (double s = 0.7; s < 1.6; s += 0.05) { here += tone (out, 0, s, s + 0.05, hz); there += tone (out, 0, s, s + 0.05, 4500.0 - hz); }
                if (here < there * 4.0) wrong.add (juce::String (kind) + ": " + juce::String (db (here / there), 1) + " dB");
            }
            check (wrong.isEmpty(), "Pallium: the sparks are at the hit's own pitch, or an octave up, as asked" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== the snow: hits with a quiet tone between them; 120 BPM, two bars are four seconds
        {
            auto in = drums (9.0, 500.0, 0.6); for (int i = 0; i < in.getNumSamples(); ++i) { const double v = 0.004 * std::sin (2.0 * fd::pi * 1200.0 * i / rate); in.addSample (0, i, v); in.addSample (1, i, v); }
            auto p = make(); setP (*p, "snow", 100.0f); setP (*p, "falls", 1.0f); setP (*p, "body", 0.0f);
            Song song; double most = 0.0; std::vector<std::pair<double, std::function<void()>>> acts; for (int k = 1; k < 39; ++k) acts.push_back ({ 0.1 * k, [&] { most = juce::jmax (most, state (*p).gathered); } });
            auto out = play (*p, in, acts, 256, &song);
            const double before = db (rmsOf (out, 0, 0.0, 3.99 + lag)), fell = db (rmsOf (out, 0, 4.05 + lag, 4.6 + lag));
            auto pitchAt = [&] (double s) { double best = 0.0, at = 0.0; for (double hz = 500.0; hz < 1400.0; hz += 5.0) if (const double v = tone (out, 0, s, s + 0.06, hz); v > best) { best = v; at = hz; } return at; };
            const double first = pitchAt (4.03 + lag), later = pitchAt (4.0 + lag + 1.5);
            check (most > 0.4 && before < -200.0 && fell > -40.0 && first > 1150.0 && std::abs (later / 1200.0 - std::pow (2.0, -1.53 / 3.0)) < 0.04,
                   "Pallium: what the hits leave is gathered (the ball " + juce::String (juce::roundToInt (most * 100.0)) + " % full), nothing is heard of it before the bar, and there it falls (" + juce::String (fell, 1) + " dB), from " + juce::String (juce::roundToInt (first)) + " Hz to "
                       + juce::String (juce::roundToInt (later)) + " Hz half way down");
        }

        // ===== no click
        {
            auto in = tones (8.0, { { 300.0, 0.4 } });
            auto rough = [] (const juce::AudioBuffer<double>& b, double from, double to) { double m = 0.0; for (int c = 0; c < 2; ++c) for (int i = (int) (from * rate); i < (int) (to * rate); ++i) m = juce::jmax (m, std::abs (b.getSample (c, i) - 3.0 * b.getSample (c, i - 1) + 3.0 * b.getSample (c, i - 2) - b.getSample (c, i - 3))); return m; };
            const double smooth = rough (in, 1.0, 7.0);
            auto p = make(); setP (*p, "glowTime", 2000.0f);
            auto out = play (*p, in, { { 1.0, [&] { setP (*p, "turn", 60.0f); } }, { 2.0, [&] { setP (*p, "turn", 100.0f); } }, { 3.0, [&] { setP (*p, "turn", 0.0f); } }, { 4.0, [&] { setP (*p, "glow", 100.0f); } }, { 4.5, [&] { setP (*p, "body", 0.0f); } }, { 5.2, [&] { setP (*p, "body", 100.0f); } }, { 6.0, [&] { setP (*p, "glow", 0.0f); } } });
            const double worst = rough (out, 0.5, 7.9) / smooth;
            check (worst < 6.0, "Pallium: turned, turned back, lit, its body taken away and given back, a steady tone has no click in it (its sharpest bend is " + juce::String (worst, 2) + " times the tone's own; a step of -40 dB would be " + juce::String (juce::roundToInt (0.01 * 0.4 * 3.0 / smooth)) + ")");
        }

        auto busy = []
        {
            auto p = make();
            setP (*p, "turn", 65.0f); setP (*p, "quick", 60.0f); setP (*p, "air", -80.0f); setP (*p, "glow", 70.0f); setP (*p, "glowTime", 3000.0f); setP (*p, "flash", 5.0f);
            setP (*p, "cloud", 60.0f); setP (*p, "cloudTime", 1500.0f); setP (*p, "sparks", 3.0f); setP (*p, "snow", 60.0f); setP (*p, "falls", 0.0f); setP (*p, "body", 80.0f);
            return p;
        };
        {
            auto in = drums (6.0, 170.0, 0.6); auto b = busy();
            juce::AudioBuffer<float> f (2, in.getNumSamples()); for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) f.setSample (c, i, (float) in.getSample (c, i));
            juce::AudioBuffer<double> g (2, in.getNumSamples()); for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) g.setSample (c, i, (double) f.getSample (c, i));
            b->setProcessingPrecision (juce::AudioProcessor::singlePrecision);
            auto narrow = fxt::run (*b, f, rate); auto same = play (*busy(), g);
            double d = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < f.getNumSamples(); ++i) d = juce::jmax (d, std::abs ((double) narrow.getSample (c, i) - (double) (float) same.getSample (c, i)));
            check (d == 0.0, "Pallium: a 32-bit block gives the 64-bit result, rounded once at the way out (the largest difference: " + juce::String (d, 14) + ")");
            Song one, two; auto small = play (*busy(), in, {}, 64, &one), large = play (*busy(), in, {}, 1024, &two);
            double e = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) e = juce::jmax (e, std::abs (small.getSample (c, i) - large.getSample (c, i)));
            check (e < 1.0e-9, "Pallium: with every part on, blocks of 64 and of 1,024 samples give the same output (the largest difference: " + juce::String (e, 14) + ")");
        }
        {
            auto in = drums (3.0, 170.0, 0.6); auto fresh = play (*busy(), in); auto p = busy();
            p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); play (*p, drums (5.0, 90.0, 0.9));
            const double t0 = juce::Time::getMillisecondCounterHiRes(); p->reset(); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            juce::AudioBuffer<double> io (2, 256); juce::MidiBuffer midi; double d = 0.0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256)
            {
                for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, 256);
                p->processBlock (io, midi);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) d = juce::jmax (d, std::abs (io.getSample (c, i) - fresh.getSample (c, s + i)));
            }
            check (d == 0.0 && took < 4.0, "Pallium: after a reset it plays as a fresh one, to the bit, and the reset takes " + juce::String (took, 2) + " ms (under 4)");
        }
        {
            juce::StringArray wrong;
            for (int ch : { 1, 2, 6 })
            {
                auto in = drums (3.0, 170.0, 0.6, ch); auto p = busy(); auto out = play (*p, in); bool ok = true;
                for (int c = 0; c < ch; ++c) { for (int i = 0; i < out.getNumSamples(); ++i) ok = ok && std::isfinite (out.getSample (c, i)); if (rmsOf (out, c, 1.0, 2.9) < 0.002) ok = false; }
                if (! ok) wrong.add (juce::String (ch));
            }
            check (wrong.isEmpty(), "Pallium: one channel, two and six all sound, every sample finite" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
        }
        {
            juce::AudioBuffer<double> z (2, (int) (4.0 * rate)); z.clear(); auto out = play (*busy(), z);
            check (peakOf (out, 0, 0.0, 4.0) == 0.0 && peakOf (out, 1, 0.0, 4.0) == 0.0, "Pallium: silence in, silence out, with every part on");
        }
        {
            juce::StringArray bad; double most = 0.0; int moved = 0; auto in = drums (4.0, 170.0, 0.6); const double top = peakOf (in, 0, 0.0, 4.0);
            for (auto* id : { "turn", "quick", "air", "glow", "glowTime", "flash", "cloud", "cloudTime", "sparks", "snow", "falls", "body" })
            {
                auto p = busy(); auto* rp = p->apvts.getParameter (id); if (rp == nullptr) { bad.add (id); continue; }
                ++moved; std::vector<std::pair<double, std::function<void()>>> acts; for (int k = 1; k < 40; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } });
                auto out = play (*p, in, acts); bool finite = true;
                for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i));
                const double peak = finite ? juce::jmax (peakOf (out, 0, 0.0, 4.0), peakOf (out, 1, 0.0, 4.0)) : 1.0e9; most = juce::jmax (most, peak);
                if (! finite) bad.add (juce::String (id) + " (not finite)"); else if (peak > top * 2.0) bad.add (juce::String (id) + " (" + juce::String (db (peak / top), 1) + " dB over)");
            }
            check (bad.isEmpty() && moved == 12, "Pallium: each of " + juce::String (moved) + " controls thrown end to end, again and again, on drums with every part on: finite, and the loudest sample is " + juce::String (db (most / top), 1) + " dB from the drums' own" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }
    }
}

#include "PalliumWindowTests.inc"
