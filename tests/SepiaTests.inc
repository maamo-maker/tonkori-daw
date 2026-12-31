// Included by EngineSelfTest.cpp, after MesonychTests.inc; it uses MilnesiumTests.inc's helpers. Group 279: Sepia, a cuttlefish:
// the sound hides behind the other tracks, or shows where they leave room.
//
//   What is held, each against a number:
//     the null        nothing asked, or no others to hear: what leaves is what came in
//     hiding          no place of it stands higher than so far under the others; what lies lower already is let be; by Range
//                     at the most; half of it by half; when the others stop it comes out again
//     showing         it leaves the places they fill and grows where they are thin, and is as loud as it was
//     the patterns    uniform: all of it by one level; mottle: in patches as wide as asked; disruptive: the beginning of a
//                     sound to one side and the rest to the other, the next patch the other way about
//     the wave        a dip that travels at the speed asked, the way asked, with the song when asked; as loud on the whole
//     the ink         a dark copy that hangs at the hit's own pitch for the time asked; and the sound darts aside and is back
//     and             no click, the latency reported, 32-bit against 64-bit, reset, block size, channels, silence, every control moved
//
// Written with the effect, before its first run.

#include "../src/fx/SepiaDsp.h"
#include "../src/fx/FxProcessors.h"

namespace sepiatest
{
    using namespace fxt;
    namespace se = tonkori::fx::sepia;
    using milnesiumtest::rate; using milnesiumtest::Song; using milnesiumtest::play; using milnesiumtest::tones; using milnesiumtest::drums; using milnesiumtest::db;
    using milnesiumtest::rmsOf; using milnesiumtest::peakOf; using milnesiumtest::tone; using milnesiumtest::apart;
    using Sound = juce::AudioBuffer<double>; using Acts = std::vector<std::pair<double, std::function<void()>>>;

    inline std::unique_ptr<fx::Processor> make (std::vector<std::pair<juce::String, float>> with = {}) { auto p = fx::create ("fx.sepia"); if (p != nullptr) for (auto& [k, v] : with) setP (*p, k, v); return p; }
    inline se::State state (fx::Processor& p) { se::State s; fx::sepiaStateForTest (p, s); return s; }

    /** One run in 64-bit with the others on its key input. */
    inline Sound beside (fx::Processor& p, const Sound& in, const Sound& others, Acts acts = {}, int block = 256, Song* song = nullptr)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples(); auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = juce::AudioChannelSet::canonicalChannelSet (ch); layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        if (! p.setBusesLayout (layout)) return {};
        p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.setRateAndBufferSizeDetails (rate, block); p.setPlayHead (song); p.prepareToPlay (rate, block);
        Sound out (ch, n), io (ch + 2, block); juce::MidiBuffer midi; size_t next = 0;
        for (int s = 0; s < n; s += block)
        {
            while (next < acts.size() && acts[next].first * rate <= s) acts[next++].second();
            const int len = juce::jmin (block, n - s); Sound view (io.getArrayOfWritePointers(), ch + 2, len); view.clear();
            for (int c = 0; c < ch; ++c) view.copyFrom (c, 0, in, c, s, len);
            for (int c = 0; c < 2; ++c) view.copyFrom (ch + c, 0, others, c, s, len);
            p.processBlock (view, midi); for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
            if (song != nullptr && song->playing) song->ppq += len / rate * song->bpm / 60.0;
        }
        p.setPlayHead (nullptr); return out;
    }

    /** Steady noise, both sides alike or not, between two pitches: `slope` dB an octave. */
    inline Sound noise (double seconds, double level, double from = 40.0, double to = 18000.0, double slope = 0.0, int seed = 279, bool alike = false)
    {
        const int n = (int) (seconds * rate), size = juce::nextPowerOfTwo (n); tonkori::acoustics::Fft f (size); Sound b (2, n); juce::Random g (seed);
        for (int c = 0; c < 2; ++c)
        {
            if (c == 1 && alike) { b.copyFrom (1, 0, b, 0, 0, n); break; }
            std::vector<std::complex<double>> s ((size_t) size / 2 + 1); std::vector<double> x ((size_t) size); double p = 0.0;
            for (int k = 1; k < size / 2; ++k) { const double hz = k * rate / size; if (hz < from || hz > to) continue; const double a = std::pow (10.0, slope * std::log2 (hz / 1000.0) / 20.0); s[(size_t) k] = std::polar (a, 2.0 * fd::pi * g.nextDouble()); }
            f.inverse (s.data(), x.data()); for (int i = 0; i < n; ++i) p += x[(size_t) i] * x[(size_t) i]; const double by = level / std::sqrt (p / n); for (int i = 0; i < n; ++i) b.setSample (c, i, x[(size_t) i] * by);
        }
        return b;
    }
    /** The mean power between pitches over a stretch, in dB: one reading for each pair, both sides together (or one). */
    inline std::vector<double> between (const Sound& b, double from, double to, const std::vector<double>& edges, int side = -1)
    {
        constexpr int size = 4096; static tonkori::acoustics::Fft f (size); std::vector<double> x ((size_t) size), out (edges.size() - 1, 0.0); std::vector<std::complex<double>> s ((size_t) size / 2 + 1); int frames = 0;
        for (int at = (int) (from * rate); at + size <= juce::jmin (b.getNumSamples(), (int) (to * rate)); at += size / 2, ++frames)
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                if (side >= 0 && c != side) continue; for (int i = 0; i < size; ++i) x[(size_t) i] = b.getSample (c, at + i) * (0.5 - 0.5 * std::cos (2.0 * fd::pi * i / size)); f.forward (x.data(), s.data());
                for (size_t q = 0; q + 1 < edges.size(); ++q) for (int k = (int) std::ceil (edges[q] * size / rate); k * rate / size < edges[q + 1]; ++k) out[q] += std::norm (s[(size_t) k]);
            }
        for (auto& v : out) v = 10.0 * std::log10 (juce::jmax (1.0e-30, v * 32.0 / (3.0 * size * (double) size) / juce::jmax (1, frames) / (side >= 0 ? 1 : b.getNumChannels()))); return out;
    }
    inline std::vector<double> octaves (double from, double to, double each = 1.0) { std::vector<double> v; for (double f = from; f <= to * 1.0001; f *= std::pow (2.0, each)) v.push_back (f); return v; }
    /** How loud it is to the ear, about (ITU-R BS.1770's weighting, by its curve), dB. */
    inline double loud (const Sound& b, double from, double to)
    {
        const auto e = octaves (20.0, 20480.0, 0.1); const auto p = between (b, from, to, e); double sum = 0.0;
        for (size_t k = 0; k < p.size(); ++k) { const double hz = std::sqrt (e[k] * e[k + 1]), low = std::pow (hz * hz / (hz * hz + 38.0 * 38.0), 2.0), q = std::pow (hz / 1700.0, 2.0); sum += std::pow (10.0, 0.1 * p[k]) * low * (1.0 + 1.5 * q / (1.0 + q)); }
        return 10.0 * std::log10 (sum);
    }
    inline juce::String one (double v) { return juce::String (v, 1); }

    inline void tests()
    {
        auto probe = make(); if (probe == nullptr) { check (false, "Sepia: in the catalogue (fx.sepia)"); return; }
        probe->setRateAndBufferSizeDetails (rate, 256); probe->prepareToPlay (rate, 256); const int L = probe->getLatencySamples(); const double lag = L / rate;
        static const juce::StringArray ids { "show", "range", "under", "quick", "pattern", "cell", "outline", "wave", "waveRate", "waveSync", "way", "ink", "inkTime", "jet" };
        {
            juce::StringArray missing; for (auto& id : ids) if (probe->apvts.getParameter (id) == nullptr) missing.add (id);
            check (probe->info.name == "Sepia" && probe->info.category == "Creative & Multi-FX" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing() && probe->info.sidechain && probe->getBusCount (true) == 2,
                   "Sepia: in the catalogue under Creative & Multi-FX, a 64-bit processor with its 14 controls and a key input" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
        }
        const auto e = octaves (100.0, 12800.0); auto text = [] (const std::vector<double>& v) { juce::StringArray a; for (double q : v) a.add (one (q)); return a.joinIntoString (", "); };

        // ===== the null
        {
            auto in = drums (2.0, 250.0, 0.5); auto p = make(); auto out = beside (*p, in, noise (2.0, 0.1)); const double worst = apart (out, in, L, 0.0, 2.0);
            check (worst == 0.0, "Sepia: with nothing asked of it the output is the input, to the bit, " + juce::String (L) + " samples later (the largest difference: " + juce::String (worst, 14) + ")");
            double most = 0.0; Sound none (2, in.getNumSamples()); none.clear();
            for (float to : { -100.0f, 100.0f }) for (float pattern : { 0.0f, 1.0f }) { auto q = make ({ { "show", to }, { "pattern", pattern } }); most = juce::jmax (most, apart (play (*q, in), in, L, 0.0, 2.0)); auto r = make ({ { "show", to }, { "pattern", pattern } }); most = juce::jmax (most, apart (beside (*r, in, none), in, L, 0.0, 2.0)); }
            check (most < 1.0e-14, "Sepia: with no others to hear it is heard as it is, hidden or shown (the largest difference: " + one (db (most)) + " dBFS)");
        }

        // ===== hiding
        {
            const auto others = noise (6.0, 0.05, 40.0, 18000.0, -3.0, 1), in = noise (6.0, 0.2, 40.0, 18000.0, 0.0, 2); juce::StringArray wrong; double worst = 0.0;
            for (float under : { 3.0f, 12.0f })
            {
                auto p = make ({ { "show", -100.0f }, { "under", under }, { "range", 36.0f }, { "cell", 0.3f } }); auto out = beside (*p, in, others); const auto o = between (out, 2.0, 6.0, e), k = between (others, 2.0, 6.0, e);
                for (size_t q = 0; q < o.size(); ++q) { const double off = k[q] - o[q] - under; worst = juce::jmax (worst, std::abs (off)); if (std::abs (off) > 1.5) wrong.add (juce::String (juce::roundToInt (e[q])) + " Hz: " + one (k[q] - o[q]) + " dB"); }
                if (state (*p).hidden < 0.85) wrong.add ("it says it is " + juce::String (juce::roundToInt (100.0 * state (*p).hidden)) + " % hidden");
            }
            check (wrong.isEmpty(), "Sepia: hidden, each octave of it from 100 Hz to 12.8 kHz lies as far under the others as asked (3 and 12 dB), within " + one (worst) + " dB, however much louder it was" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }
        {
            const auto others = noise (4.0, 0.2, 40.0, 18000.0, 0.0, 3), in = noise (4.0, 0.01, 40.0, 18000.0, 0.0, 4); auto p = make ({ { "show", -100.0f } }); auto out = beside (*p, in, others); const double d = apart (out, in, L, 0.5, 4.0);
            check (d < 1.0e-9, "Sepia: hidden, what lies lower than that already is let be (the largest difference: " + one (db (d)) + " dBFS)");
        }
        {
            // others only in the low half: a high tone has nothing to hide behind there
            const auto others = noise (5.0, 0.1, 40.0, 500.0, 0.0, 5); auto in = tones (5.0, { { 4000.0, 0.2 } }); juce::StringArray wrong; juce::String said;
            for (auto [show, range, want] : { std::tuple { -100.0f, 18.0f, -18.0 }, { -100.0f, 9.0f, -9.0 }, { -50.0f, 18.0f, -9.0 } }) { auto p = make ({ { "show", show }, { "range", range } }); auto out = beside (*p, in, others); const double g = db (tone (out, 0, 2.0, 4.5, 4000.0) / 0.2); said << (said.isEmpty() ? "" : ", ") << juce::String (g, 2); if (std::abs (g - want) > 0.1) wrong.add (juce::String (g, 2)); }
            check (wrong.isEmpty(), "Sepia: what has nothing to hide behind is drawn in by Range and no more, and by half of it half hidden (" + said + " dB for 18, 9 and half of 18)");
        }
        {
            auto others = noise (12.0, 0.1, 40.0, 18000.0, 0.0, 6); for (int c = 0; c < 2; ++c) others.applyGain (c, (int) (4.0 * rate), (int) (8.0 * rate), 0.0); auto in = tones (12.0, { { 700.0, 0.3 } });
            auto p = make ({ { "show", -100.0f }, { "range", 24.0f } }); auto out = beside (*p, in, others); auto at = [&] (double s) { return db (tone (out, 0, s + lag, s + lag + 0.3, 700.0) / 0.3); }; const double under = at (3.0), just = at (4.9), back = at (11.0);
            check (under < -12.0 && just < -12.0 && std::abs (back) < 0.05, "Sepia: when the others stop it stays hidden for a bar's time (" + one (just) + " dB), and then comes out (" + juce::String (back, 2) + " dB)");
        }

        // ===== showing
        {
            const auto others = noise (8.0, 0.1, 200.0, 1000.0, 0.0, 7), in = noise (8.0, 0.1, 60.0, 14000.0, -3.0, 8); auto p = make ({ { "show", 100.0f }, { "cell", 0.4f }, { "range", 12.0f } }); auto out = beside (*p, in, others);
            const std::vector<double> parts { 70.0, 150.0, 250.0, 800.0, 1400.0, 12000.0 }; const auto a = between (in, 3.0, 8.0, parts), b = between (out, 3.0, 8.0, parts); const double low = b[0] - a[0], filled = b[2] - a[2], high = b[4] - a[4], as = loud (out, 3.0, 8.0) - loud (in, 3.0, 8.0);
            check (filled < -6.0 && low > 1.0 && high > 1.0 && high - filled > 10.0 && std::abs (as) < 0.35, "Sepia: shown, it leaves where they are (" + one (filled) + " dB from 250 to 800 Hz) and grows where they are not (" + one (low) + " dB under, " + one (high) + " dB over), and is as loud as it was (within " + juce::String (as, 2) + " dB)");
        }

        // ===== the patterns
        {
            const auto others = noise (5.0, 0.03, 40.0, 18000.0, -3.0, 9), in = noise (5.0, 0.2, 40.0, 18000.0, 0.0, 10); auto p = make ({ { "show", -100.0f }, { "pattern", 0.0f }, { "range", 36.0f }, { "quick", 1000.0f } }); auto out = beside (*p, in, others);
            const auto a = between (in, 3.0, 5.0, e), b = between (out, 3.0, 5.0, e); double least = 1.0e9, most = -1.0e9; for (size_t q = 0; q < a.size(); ++q) { least = juce::jmin (least, b[q] - a[q]); most = juce::jmax (most, b[q] - a[q]); }
            const double under = loud (others, 3.0, 5.0) - loud (out, 3.0, 5.0);
            check (most - least < 0.2 && most < -8.0 && std::abs (under - 6.0) < 0.6, "Sepia: uniform, all of it is lowered by one level (" + one (most) + " dB, the octaves alike within " + juce::String (most - least, 3) + "), until it is as far under them as asked, as a whole (" + one (under) + " dB for 6)");
            auto rising = noise (12.0, 0.05, 40.0, 18000.0, -3.0, 11); for (int c = 0; c < 2; ++c) rising.applyGain (c, (int) (6.0 * rate), (int) (6.0 * rate), 2.8183829); auto q = make ({ { "show", 100.0f }, { "pattern", 0.0f }, { "quick", 60.0f } }); const auto steady = noise (12.0, 0.1, 40.0, 18000.0, 0.0, 12); auto rides = beside (*q, steady, rising);
            const double before = loud (rides, 5.0, 5.9) - loud (steady, 5.0, 5.9), after = loud (rides, 6.4, 7.0) - loud (steady, 6.4, 7.0);
            check (std::abs (before) < 0.6 && after > 5.5 && after < 9.5, "Sepia: uniform and shown, it goes up with them when they get louder (" + one (after) + " dB for 9), and is otherwise as it was (" + one (before) + " dB)");
        }
        {
            // others in one place only: the patch round it that is let be is as wide as the cells are
            const auto others = noise (6.0, 0.2, 950.0, 1050.0, 0.0, 13), in = noise (6.0, 0.02, 40.0, 18000.0, 0.0, 14); juce::StringArray said; std::vector<double> wide; const auto fine = octaves (62.5, 16000.0, 0.125);
            for (float cell : { 0.3f, 1.0f, 2.5f }) { auto p = make ({ { "show", -100.0f }, { "cell", cell }, { "range", 20.0f } }); auto out = beside (*p, in, others); const auto a = between (in, 2.0, 6.0, fine), b = between (out, 2.0, 6.0, fine); double w = 0.0; for (size_t q = 0; q < a.size(); ++q) w += b[q] - a[q] > -10.0 ? 0.125 : 0.0; wide.push_back (w); said.add (juce::String (w, 2)); }
            check (wide[0] < 1.2 && wide[1] > 1.35 * wide[0] && wide[2] > 1.7 * wide[1] && wide[2] < 4.0, "Sepia: mottled, the patch it leaves open is as wide as its cells are (" + said.joinIntoString (", ") + " octaves for cells of 0.3, 1 and 2.5)");
        }
        {
            // a sound that begins at once and goes on: at the middle of a patch, and of the next
            juce::StringArray wrong, said; for (int patch : { 4, 5 })
            {
                const double hz = 40.0 * std::pow (2.0, patch); Sound in (2, (int) (2.0 * rate)); in.clear(); for (int i = (int) (0.5 * rate); i < in.getNumSamples(); ++i) { const double v = 0.3 * std::sin (2.0 * fd::pi * hz * (i / rate - 0.5)); in.setSample (0, i, v); in.setSample (1, i, v); }
                auto p = make ({ { "pattern", 2.0f }, { "outline", 100.0f }, { "cell", 1.0f } }); auto out = play (*p, in); auto lean = [&] (double from, double to) { return db (rmsOf (out, 0, from + lag, to + lag) / juce::jmax (1.0e-9, rmsOf (out, 1, from + lag, to + lag))); };
                const double begin = lean (0.502, 0.518), rest = lean (1.0, 1.9), both = db (std::sqrt (0.5 * (std::pow (rmsOf (out, 0, 1.0, 1.9), 2.0) + std::pow (rmsOf (out, 1, 1.0, 1.9), 2.0))) / rmsOf (in, 0, 1.0, 1.9)); said.add (one (begin) + " dB then " + one (rest)); const double way = patch == 4 ? 1.0 : -1.0;
                if (begin * way > -6.0 || rest * way < 10.0 || std::abs (both) > 0.1) wrong.add (juce::String (hz) + " Hz (" + juce::String (both, 2) + " dB in all)");
            }
            check (wrong.isEmpty(), "Sepia: disruptive, the beginning of a sound is set to one side and the rest of it to the other, and in the next patch the other way about (left over right: " + said.joinIntoString ("; ") + "), as strong as it was" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== the wave
        {
            const auto in = noise (10.0, 0.1, 40.0, 18000.0, -3.0, 15); juce::StringArray wrong, said;
            // when a pitch is darkest, in seconds from a moment on; and how dark
            auto darkest = [&] (const Sound& b, int side, double hz, double from, double& deep) { double best = 1.0e9, at = 0.0, top = -1.0e9; for (double s = from; s < from + 1.25; s += 0.0125) { double p = 0.0; for (double r : { 0.0, 1.25, 2.5, 3.75, 5.0 }) p += std::pow (10.0, 0.1 * between (b, s + r - 0.0427, s + r + 0.0430, { hz / 1.12, hz * 1.12 }, side)[0]); p = 10.0 * std::log10 (p); top = juce::jmax (top, p); if (p < best) { best = p; at = s; } } deep = top - best; return at; };
            auto cycle = [] (double d) { return d - std::floor (d); };
            for (int way = 0; way < 4; ++way)
            {
                auto p = make ({ { "wave", 100.0f }, { "waveRate", 0.8f }, { "way", (float) way } }); auto out = play (*p, in); double a = 0, b = 0, c = 0, d = 0; const double low = darkest (out, 0, 200.0, 1.0, a), high = darkest (out, 0, 1600.0, 1.0, b), lowR = darkest (out, 1, 200.0, 1.0, c), highR = darkest (out, 1, 1600.0, 1.0, d);
                const double later = cycle ((high - low) * 0.8), laterR = cycle ((highR - lowR) * 0.8), as = loud (out, 1.0, 9.75) - loud (in, 1.0, 9.75); said.add (juce::String (later, 2) + (way == 2 ? " and " + juce::String (laterR, 2) : juce::String()));
                // (three octaves are half a band's length: a third of nine, one and a half bands over them)
                if (way < 3 && std::abs (later - 0.5) > 0.08) wrong.add ("way " + juce::String (way) + ": " + juce::String (later, 2)); if (juce::jmin (a, b, c) < 15.0) wrong.add ("way " + juce::String (way) + " only " + one (juce::jmin (a, b, c)) + " dB deep"); if (std::abs (as) > 0.6) wrong.add ("way " + juce::String (way) + " " + juce::String (as, 2) + " dB louder");
                if (way == 2) { double g = 0; const double l = darkest (out, 0, 566.0, 1.0, g), r = darkest (out, 1, 566.0, 1.0, g), l0 = cycle ((l - low) * 0.8), r0 = cycle ((r - lowR) * 0.8); said.set (2, said[2] + " (from 200 to 566 Hz " + juce::String (l0, 2) + " left, " + juce::String (r0, 2) + " right)"); if (std::abs (l0 - 0.25) > 0.08 || std::abs (r0 - 0.75) > 0.08) wrong.add ("not against each other"); }
                if (way < 2) { double g = 0; const double q = cycle ((darkest (out, 0, 566.0, 1.0, g) - low) * 0.8), want = way == 0 ? 0.25 : 0.75; if (std::abs (q - want) > 0.08) wrong.add ("way " + juce::String (way) + " goes the wrong way: " + juce::String (q, 2)); }
            }
            check (wrong.isEmpty(), "Sepia: the wave travels through the pitches at the rate and the way asked (from 200 Hz to 1.6 kHz in parts of its round: " + said.joinIntoString (", ") + "), over 15 dB deep, and the sound is as loud on the whole" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }
        {
            const auto in = noise (9.0, 0.1, 40.0, 18000.0, -3.0, 16); auto at = [&] (double start) { Song song; song.ppq = start; auto p = make ({ { "wave", 100.0f }, { "waveSync", 3.0f } }); auto out = play (*p, in, {}, 256, &song); double best = 1.0e9, when = 0.0; for (double s = 2.0; s < 4.0; s += 0.02) { double v = 0.0; for (double r : { 0.0, 2.0, 4.0 }) v += std::pow (10.0, 0.1 * between (out, lag + s + r - 0.0427, lag + s + r + 0.0430, { 350.0, 460.0 })[0]); if (v < best) { best = v; when = s; } } return std::fmod (start + when * 2.0, 4.0); };
            const double a = at (0.0), b = at (17.0); check (std::abs (std::remainder (a - b, 4.0)) < 0.12, "Sepia: with the song, the band passes a pitch at the same place in every bar, wherever it was started from (beat " + juce::String (a + 1.0, 2) + " and " + juce::String (b + 1.0, 2) + ")");
        }

        // ===== the ink
        {
            auto hit = [] (double seconds, double at, std::vector<double> hz) { Sound b (2, (int) (seconds * rate)); b.clear(); for (int i = (int) (at * rate); i < b.getNumSamples(); ++i) { const double t = i / rate - at; double v = 0.0; for (double f : hz) v += 0.3 * std::exp (-t / 0.05) * std::cos (2.0 * fd::pi * f * t); b.setSample (0, i, v); b.setSample (1, i, v); } return b; };
            juce::StringArray said, wrong; for (float ms : { 600.0f, 3000.0f })
            {
                const auto in = hit (ms * 0.0022 + 1.0, 0.3, { 440.0 }); auto p = make ({ { "ink", 100.0f }, { "inkTime", ms }, { "jet", 0.0f } }); auto out = play (*p, in); const double T = ms * 0.001, at = 0.3 + lag; auto level = [&] (double s) { return db (rmsOf (out, 0, at + s - 0.04 * T, at + s + 0.04 * T)); };
                const double falls = (level (0.35 * T) - level (0.85 * T)) / (0.5 * T) * T; said.add (one (falls)); if (falls < 50.0 || falls > 85.0) wrong.add (juce::String (ms) + " ms: " + one (falls) + " dB in its time"); const double pitched = tone (out, 0, at + 0.4 * T, at + 0.6 * T, 440.0), beside_ = tone (out, 0, at + 0.4 * T, at + 0.6 * T, 520.0); if (pitched < 3.0 * beside_) wrong.add ("not at its pitch");
                if (const double left = db (peakOf (out, 0, at + 1.9 * T, at + 2.1 * T)); left > -110.0) wrong.add ("still there: " + one (left) + " dB"); if (const double first = db (rmsOf (out, 0, at + 0.12, at + 0.22) / rmsOf (in, 0, 0.3, 0.4)); first > -2.0 || first < -26.0) wrong.add ("it begins at " + one (first) + " dB of the hit");
            }
            check (wrong.isEmpty(), "Sepia: a hit leaves its ink, at its own pitch, that fades by " + said.joinIntoString (" and ") + " dB in the 0.6 and 3 seconds asked, and is gone" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
            const auto in = hit (3.0, 0.3, { 300.0, 5000.0 }); auto p = make ({ { "ink", 100.0f }, { "inkTime", 2000.0f }, { "jet", 0.0f } }); auto out = play (*p, in); auto part = [&] (double hz, double s) { return db (tone (out, 0, 0.3 + lag + s, 0.3 + lag + s + 0.15, hz)); }; const double low0 = part (300.0, 0.25), high0 = part (5000.0, 0.25), low1 = part (300.0, 1.0), high1 = part (5000.0, 1.0);
            check (low0 - high0 > 12.0 && (low1 - high1) - (low0 - high0) > 12.0, "Sepia: the ink is dark, and its high end goes first (5 kHz lies " + one (low0 - high0) + " dB under 300 Hz at first, " + one (low1 - high1) + " dB later)");
        }
        {
            auto in = tones (4.2, { { 500.0, 0.05 } }); const auto d = drums (4.2, 1000.0, 0.7, 2, 500.0); for (int c = 0; c < 2; ++c) in.addFrom (c, 0, d, c, 0, in.getNumSamples()); auto p = make ({ { "ink", 40.0f }, { "inkTime", 600.0f }, { "jet", 100.0f } }); auto out = play (*p, in); auto lean = [&] (double s) { return db (tone (out, 0, s + lag, s + lag + 0.05, 500.0) / juce::jmax (1.0e-9, tone (out, 1, s + lag, s + lag + 0.05, 500.0))); };
            const double a = lean (0.57), b = lean (1.57), c = lean (2.57), rest = lean (1.40); check (std::abs (a) > 7.0 && a * b < 0.0 && b * c < 0.0 && std::abs (b) > 7.0 && std::abs (rest) < 1.5, "Sepia: at each hit the sound darts aside, once left and once right (" + one (a) + ", " + one (b) + ", " + one (c) + " dB), and is back before the next (" + one (rest) + " dB)");
        }

        // ===== no click
        {
            auto in = tones (9.0, { { 300.0, 0.4 } }); const auto others = noise (9.0, 0.02, 2000.0, 9000.0, 0.0, 17); auto rough = [] (const Sound& b, double from, double to) { double m = 0.0; for (int c = 0; c < 2; ++c) for (int i = (int) (from * rate); i < (int) (to * rate); ++i) m = juce::jmax (m, std::abs (b.getSample (c, i) - 3.0 * b.getSample (c, i - 1) + 3.0 * b.getSample (c, i - 2) - b.getSample (c, i - 3))); return m; };
            const double smooth = rough (in, 1.0, 7.0); auto p = make(); auto say = [&] (const char* id, float v) { return [&p, id, v] { setP (*p, id, v); }; };
            auto out = beside (*p, in, others, { { 1.0, say ("show", -100.0f) }, { 2.0, say ("show", 100.0f) }, { 2.7, say ("pattern", 0.0f) }, { 3.4, say ("pattern", 2.0f) }, { 4.1, say ("show", 0.0f) }, { 4.8, say ("pattern", 1.0f) }, { 5.5, say ("wave", 100.0f) }, { 6.2, say ("way", 2.0f) }, { 6.9, say ("wave", 0.0f) }, { 7.6, say ("range", 0.0f) } });
            const double worst = rough (out, 0.5, 8.9) / smooth; check (worst < 6.0, "Sepia: hidden, shown, its pattern changed, a wave sent over it and stilled, a steady tone has no click in it (its sharpest bend is " + juce::String (worst, 2) + " times the tone's own; a step of -40 dB would be " + juce::String (juce::roundToInt (0.01 * 0.4 * 3.0 / smooth)) + ")");
        }

        auto busy = [] { return make ({ { "show", -70.0f }, { "range", 24.0f }, { "under", 4.0f }, { "quick", 80.0f }, { "pattern", 2.0f }, { "cell", 0.7f }, { "outline", 80.0f }, { "wave", 60.0f }, { "waveSync", 1.0f }, { "way", 2.0f }, { "ink", 70.0f }, { "inkTime", 900.0f }, { "jet", 80.0f } }); };
        const auto others = noise (6.0, 0.1, 60.0, 12000.0, -3.0, 18);
        {
            auto in = drums (6.0, 170.0, 0.6); juce::AudioBuffer<float> f (4, in.getNumSamples()); Sound g (2, in.getNumSamples()), h (2, in.getNumSamples());
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) { f.setSample (c, i, (float) in.getSample (c, i)); f.setSample (c + 2, i, (float) others.getSample (c, i)); g.setSample (c, i, (double) f.getSample (c, i)); h.setSample (c, i, (double) f.getSample (c + 2, i)); }
            auto same = beside (*busy(), g, h); auto p = busy(); auto layout = p->getBusesLayout(); layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo(); p->setBusesLayout (layout); p->setProcessingPrecision (juce::AudioProcessor::singlePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); juce::MidiBuffer midi; double d = 0.0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { juce::AudioBuffer<float> view (f.getArrayOfWritePointers(), 4, s, 256); p->processBlock (view, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) d = juce::jmax (d, std::abs ((double) view.getSample (c, i) - (double) (float) same.getSample (c, s + i))); }
            check (d == 0.0, "Sepia: a 32-bit block gives the 64-bit result, rounded once at the way out (the largest difference: " + juce::String (d, 14) + ")");
            Song one_, two; auto small = beside (*busy(), in, others, {}, 64, &one_), large = beside (*busy(), in, others, {}, 1024, &two); double q = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) q = juce::jmax (q, std::abs (small.getSample (c, i) - large.getSample (c, i)));
            check (q < 1.0e-9, "Sepia: with every part on, blocks of 64 and of 1,024 samples give the same output (the largest difference: " + juce::String (q, 14) + ")");
        }
        {
            auto in = drums (3.0, 170.0, 0.6); auto fresh = beside (*busy(), in, others); auto p = busy(); beside (*p, drums (5.0, 90.0, 0.9), others); const double t0 = juce::Time::getMillisecondCounterHiRes(); p->reset(); const double took = juce::Time::getMillisecondCounterHiRes() - t0;
            Sound io (4, 256); juce::MidiBuffer midi; double d = 0.0; for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) { io.copyFrom (c, 0, in, c, s, 256); io.copyFrom (c + 2, 0, others, c, s, 256); } p->processBlock (io, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) d = juce::jmax (d, std::abs (io.getSample (c, i) - fresh.getSample (c, s + i))); }
            check (d == 0.0 && took < 4.0, "Sepia: after a reset it plays as a fresh one, to the bit, and the reset takes " + juce::String (took, 2) + " ms (under 4)");
        }
        {
            juce::StringArray wrong; for (int ch : { 1, 2, 6 }) { auto in = drums (3.0, 170.0, 0.6, ch); auto p = busy(); auto out = beside (*p, in, others); bool ok = out.getNumChannels() == ch; for (int c = 0; c < ch && ok; ++c) { for (int i = 0; i < out.getNumSamples(); ++i) ok = ok && std::isfinite (out.getSample (c, i)); if (rmsOf (out, c, 1.0, 2.9) < 0.002) ok = false; } if (! ok) wrong.add (juce::String (ch)); }
            check (wrong.isEmpty(), "Sepia: one channel, two and six all sound, every sample finite" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
            juce::StringArray late; for (double r : { 44100.0, 48000.0, 96000.0, 192000.0 }) { Sound in (2, (int) r); in.clear(); in.setSample (0, 100, 0.5); in.setSample (1, 100, 0.5); auto p = make(); auto out = play (*p, in, {}, 256, nullptr, r); int at = -1; for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.1) { at = i; break; } if (at != 100 + p->getLatencySamples()) late.add (juce::String (r)); }
            check (late.isEmpty(), "Sepia: the latency it reports is the latency it has, at 44.1, 48, 96 and 192 kHz" + (late.isEmpty() ? juce::String() : " (not: " + late.joinIntoString (", ") + ")"));
        }
        {
            Sound z (2, (int) (4.0 * rate)); z.clear(); auto out = beside (*busy(), z, others); check (peakOf (out, 0, 0.0, 4.0) == 0.0 && peakOf (out, 1, 0.0, 4.0) == 0.0, "Sepia: silence in, silence out, with every part on and the others playing");
        }
        {
            juce::StringArray bad; double most = 0.0; int moved = 0; auto in = drums (4.0, 170.0, 0.6); const double top = peakOf (in, 0, 0.0, 4.0);
            for (auto& id : ids)
            {
                auto p = busy(); auto* rp = p->apvts.getParameter (id); if (rp == nullptr) { bad.add (id); continue; } ++moved; Acts acts; for (int k = 1; k < 40; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } });
                auto out = beside (*p, in, others, acts); bool finite = true; for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i)); const double peak = finite ? juce::jmax (peakOf (out, 0, 0.0, 4.0), peakOf (out, 1, 0.0, 4.0)) : 1.0e9; most = juce::jmax (most, peak);
                if (! finite) bad.add (id + " (not finite)"); else if (peak > top * 2.0) bad.add (id + " (" + one (db (peak / top)) + " dB over)");
            }
            check (bad.isEmpty() && moved == ids.size(), "Sepia: each of " + juce::String (moved) + " controls thrown end to end, again and again, on drums with every part on: finite, and the loudest sample is " + one (db (most / top)) + " dB from the drums' own" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }
    }
}

#include "SepiaWindowTests.inc"
