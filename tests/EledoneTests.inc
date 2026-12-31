// Included by EngineSelfTest.cpp, after PompiliusTests.inc. Group 281: Eledone, an octopus: one sound shared out among eight arms.
//
//   What is held, each against a number:
//     the null        with every arm where the sound lies and nothing asked, and at no reach with everything asked, the output is
//                     the input, to the bit and at once
//     the shares      by pitch: eight bands that together are flat; by hit: each hit goes to one arm alone, the third one round
//     an arm          its own level, place, pitch and delay; arms at one pitch leave a tone between two of them whole
//     the touch       it reaches the next arm, the one after and the ones beyond as often as in the animal, one after the other
//     the cords       a hit in one arm moves the third one round, and that one the third from it, through all eight
//     the will        arms move by themselves only when asked, and the sound stays about as loud
//     the grip        a hit is caught, goes round at its own length for as long as asked, and is let go
//     and             no click, 32-bit against 64-bit, reset, block size, channels, silence, every control moved
//
// Written with the effect, before its first run in the app.

#include "../src/fx/EledoneDsp.h"
#include "../src/fx/FxProcessors.h"

namespace eledonetest
{
    using namespace fxt;
    namespace el = tonkori::fx::eledone;
    using milnesiumtest::rate; using milnesiumtest::Song; using milnesiumtest::play; using milnesiumtest::tones; using milnesiumtest::drums; using milnesiumtest::db;
    using milnesiumtest::rmsOf; using milnesiumtest::peakOf; using milnesiumtest::tone; using milnesiumtest::centsOff; using milnesiumtest::apart;
    using sepiatest::noise; using sepiatest::one; using Sound = juce::AudioBuffer<double>; using Acts = std::vector<std::pair<double, std::function<void()>>>; using With = std::vector<std::pair<juce::String, float>>;
    inline juce::String arm (int k, const char* what) { return "a" + juce::String (k + 1) + what; }

    /** Every arm where the sound lies, and nothing asked: a test turns on what it asks about. */
    inline std::unique_ptr<fx::Processor> make (With with = {}) { auto p = fx::create ("fx.eledone"); if (p != nullptr) { setP (*p, "will", 0.0f); setP (*p, "touch", 0.0f); for (int k = 0; k < 8; ++k) setP (*p, arm (k, "pan"), 0.0f); for (auto& [k, v] : with) setP (*p, k, v); } return p; }
    inline el::State state (fx::Processor& p) { el::State s; fx::eledoneStateForTest (p, s); return s; }
    inline double crossing (int k) { return 150.0 * std::pow (40.0, k / 6.0); }                // (the seven crossings as they begin)
    inline double middle (int k) { return k == 0 ? 85.0 : (k == 7 ? 9500.0 : std::sqrt (crossing (k - 1) * crossing (k))); }
    inline Sound clicks (double seconds, double every, double level = 0.8) { Sound b (2, (int) (seconds * rate)); b.clear(); for (double t = 0.05; t < seconds; t += every) for (int c = 0; c < 2; ++c) b.setSample (c, (int) (t * rate), level); return b; }

    inline void tests()
    {
        auto probe = make(); if (probe == nullptr) { check (false, "Eledone: in the catalogue (fx.eledone)"); return; }
        juce::StringArray ids { "share", "low", "high", "reach", "will", "stirs", "moves", "touch", "run", "runs", "cords", "grip", "hold", "morsel", "bite" }; for (int k = 0; k < 8; ++k) for (auto* w : { "lev", "pan", "pit", "del" }) ids.add (arm (k, w));
        auto busy = [] (With with = {}) { auto p = make ({ { "will", 80.0f }, { "stirs", 5.0f }, { "moves", 2.0f }, { "touch", 60.0f }, { "cords", 60.0f }, { "grip", 50.0f }, { "hold", 0.5f } }); for (int k = 0; k < 8; ++k) { setP (*p, arm (k, "pan"), k % 2 ? 60.0f : -60.0f); setP (*p, arm (k, "pit"), k < 3 ? -5.0f : (k < 6 ? 0.0f : 4.0f)); setP (*p, arm (k, "del"), 12.0f * (float) k); } for (auto& [k, v] : with) setP (*p, k, v); return p; };
        {
            juce::StringArray missing; for (auto& id : ids) if (probe->apvts.getParameter (id) == nullptr) missing.add (id); probe->setRateAndBufferSizeDetails (rate, 256); probe->prepareToPlay (rate, 256);
            check (probe->info.name == "Eledone" && probe->info.category == "Creative & Multi-FX" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing() && probe->getLatencySamples() == 0,
                   "Eledone: in the catalogue under Creative & Multi-FX, a 64-bit processor with its " + juce::String (ids.size()) + " controls and no latency" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
            auto in = drums (3.0, 250.0, 0.5); auto p = make(); const double a = apart (play (*p, in), in, 0, 0.0, 3.0); auto q = busy ({ { "reach", 0.0f } }); const double b = apart (play (*q, in), in, 0, 0.0, 3.0);
            check (a == 0.0 && b == 0.0, "Eledone: with every arm where the sound lies and nothing asked, and at no reach with everything asked, the output is the input, to the bit and at once (the largest differences: " + juce::String (a, 14) + ", " + juce::String (b, 14) + ")");
        }

        // ===== the shares, by pitch
        {
            // one arm a hair to one side: all eight are heard, and together they are the sound
            auto p = make ({ { arm (7, "pan"), 0.1f } }); Sound in (2, 65536); in.clear(); in.setSample (0, 100, 1.0); in.setSample (1, 100, 1.0); auto out = play (*p, in); double worst = 0.0;
            for (double f = 25.0; f < 20000.0; f *= 1.09) { double a = 0, b = 0; for (int i = 0; i < 60000; ++i) { a += out.getSample (0, i) * std::cos (juce::MathConstants<double>::twoPi * f * i / rate); b += out.getSample (0, i) * std::sin (juce::MathConstants<double>::twoPi * f * i / rate); } worst = juce::jmax (worst, std::abs (db (std::hypot (a, b)))); }
            check (worst < 0.01, "Eledone: its eight shares together are the sound: flat from 25 Hz to 20 kHz within " + juce::String (worst, 4) + " dB");
            juce::StringArray wrong; double least = 99.0, most = -99.0; std::vector<std::pair<double, double>> parts; for (int k = 0; k < 8; ++k) parts.push_back ({ middle (k), 0.05 }); const auto all = tones (1.5, parts);
            for (int k = 0; k < 8; ++k)
            {
                auto q = make(); for (int j = 0; j < 8; ++j) if (j != k) setP (*q, arm (j, "lev"), -60.0f); auto o = play (*q, all); const double own = db (tone (o, 0, 0.5, 1.4, middle (k)) / tone (all, 0, 0.5, 1.4, middle (k))); double other = -200.0; for (int j = 0; j < 8; ++j) if (std::abs (j - k) >= 2) other = juce::jmax (other, db (tone (o, 0, 0.5, 1.4, middle (j)) / tone (all, 0, 0.5, 1.4, middle (j)))); least = juce::jmin (least, own); most = juce::jmax (most, other); if (own < -2.0 || other > -55.0) wrong.add ("arm " + juce::String (k + 1) + ": " + one (own) + ", " + one (other));
            }
            check (wrong.isEmpty(), "Eledone: by pitch, each arm holds its own band (alone, what lies in its middle comes through at " + one (least) + " dB or more, and what lies two arms away at " + one (most) + " dB or less)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
        }

        // ===== an arm: its place, its pitch, its delay
        {
            const auto in = tones (1.5, { { middle (2), 0.1 }, { middle (5), 0.1 } }); auto p = make ({ { arm (2, "pan"), -100.0f }, { arm (5, "lev"), -12.0f } }); auto out = play (*p, in); auto at = [&] (int c, int k) { return db (tone (out, c, 0.5, 1.4, middle (k)) / 0.1); }; const double l = at (0, 2), r = at (1, 2), low = at (0, 5) - db (tone (in, 0, 0.5, 1.4, middle (5)) / 0.1);
            check (l > 1.8 && r < -14.0 && std::abs (low + 9.0) < 1.5, "Eledone: an arm at the far left takes its band there (" + one (l) + " dB left, " + one (r) + " right), and what lies in one held 12 dB lower is " + one (-low) + " lower, with what its neighbours have of it");
            juce::StringArray wrong; double off = 0.0, dirt = -200.0; for (auto [k, st] : { std::pair<int, float> { 1, -5.0f }, { 2, 7.0f }, { 4, -12.0f }, { 5, 12.0f }, { 6, 3.0f } })
            {
                auto q = make ({ { arm (k, "pit"), st } }); for (int j = 0; j < 8; ++j) if (j != k) setP (*q, arm (j, "lev"), -60.0f); const double f = middle (k), to = f * std::pow (2.0, st / 12.0); auto o = play (*q, tones (3.0, { { f, 0.2 } })); const double cents = centsOff (o, 0, 1.0, 2.9, to), amp = tone (o, 0, 1.0, 2.9, to), whole = rmsOf (o, 0, 1.0, 2.9), rest = db (std::sqrt (juce::jmax (1.0e-30, whole * whole - 0.5 * amp * amp)) / whole); off = juce::jmax (off, std::abs (cents)); dirt = juce::jmax (dirt, rest); if (std::abs (cents) > 1.0 || rest > -30.0) wrong.add ("arm " + juce::String (k + 1) + " by " + juce::String (st, 0) + ": " + juce::String (cents, 2) + " cents, " + one (rest) + " dB");
            }
            check (wrong.isEmpty(), "Eledone: an arm's own pitch, an octave down to an octave up: within " + juce::String (off, 2) + " cents, and all else at least " + one (-dirt) + " dB under" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
            // a tone on the crossing of two arms: at one pitch they read as one, and it stays whole
            double least = 99.0; for (int k : { 1, 3, 5 }) for (float st : { -7.0f, 7.0f }) { auto q = make(); for (int j = 0; j < 8; ++j) setP (*q, arm (j, "pit"), st); const double f = crossing (k); auto o = play (*q, tones (2.0, { { f, 0.2 } })); least = juce::jmin (least, db (tone (o, 0, 0.8, 1.9, f * std::pow (2.0, st / 12.0)) / 0.2)); }
            check (least > -0.3, "Eledone: with all arms at one pitch a tone between two of them stays whole (within " + juce::String (-least, 2) + " dB, a fifth down and up)");
            auto q = make(); for (int j = 0; j < 8; ++j) setP (*q, arm (j, "del"), 100.0f); auto o = play (*q, clicks (0.6, 9.0)); int first = -1; for (int i = 0; i < o.getNumSamples() && first < 0; ++i) if (std::abs (o.getSample (0, i)) > 0.02) first = i; const double late = (first - (int) (0.05 * rate)) / rate * 1000.0; check (std::abs (late - 100.0) < 0.2, "Eledone: an arm's own delay is what is asked (100 ms: " + juce::String (late, 2) + ")");
        }

        // ===== by hit
        {
            auto p = make ({ { "share", 1.0f } }); const auto in = drums (4.3, 250.0, 0.6); std::vector<int> order; Acts acts; for (int k = 0; k < 16; ++k) acts.push_back ({ 0.1 + 0.25 * k + 0.12, [&] { order.push_back (state (*p).touched + 1); } }); play (*p, in, acts); bool asLoop = order.size() == 16; static const int loop[8] { 1, 4, 7, 2, 5, 8, 3, 6 }; int from = 0; while (from < 8 && loop[from] != (order.empty() ? 0 : order[0])) ++from; juce::StringArray said; for (size_t k = 0; k < order.size(); ++k) { asLoop = asLoop && order[k] == loop[(from + (int) k) % 8]; said.add (juce::String (order[k])); }
            check (asLoop, "Eledone: by hit, each hit goes to the third arm round from the last (" + said.joinIntoString (", ") + ")");
            // one arm alone: it holds every eighth hit and nothing of the others
            auto q = make ({ { "share", 1.0f } }); for (int j = 0; j < 8; ++j) if (j != 4) setP (*q, arm (j, "lev"), -60.0f); auto o = play (*q, in); double mine = 0.0, most = 0.0, second = 0.0; for (int k = 0; k < 16; ++k) { const double e = rmsOf (o, 0, 0.1 + 0.25 * k + 0.004, 0.1 + 0.25 * k + 0.2) / rmsOf (in, 0, 0.1 + 0.25 * k + 0.004, 0.1 + 0.25 * k + 0.2); if (e > 0.5) { ++mine; most = juce::jmax (most, std::abs (db (e))); } else second = juce::jmax (second, e); }
            check (mine == 2.0 && most < 0.5 && second < 0.03, "Eledone: by hit, an arm alone holds every eighth hit (" + juce::String ((int) mine) + " of 16, within " + juce::String (most, 2) + " dB) and nothing of the others (" + one (db (juce::jmax (1.0e-6, second))) + " dB)");
        }

        // ===== the touch, the cords
        {
            // counted over many hits: how often a touch reaches the next arm, the one after and the ones beyond
            el::Engine e; e.prepare (rate, 2); el::Controls c; c.share = 1; c.touch = 0.5; c.run = 0.024; c.morsel = 0.03; e.set (c); std::array<int, 5> got {}, could {}; std::vector<double> l (256), r (256); auto before = e.state(); const int each = 256 * 47; int hits = 0;
            for (int k = 0; k < 900; ++k) { for (int s = 0; s < each; s += 256) { std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0); if (s == 0) for (int i = 0; i < 200; ++i) l[(size_t) i] = r[(size_t) i] = 0.5 * std::exp (-i / 40.0); double* io[2] { l.data(), r.data() }; e.process (io, 2, 256); } const auto now = e.state(); if (now.hitCount == before.hitCount + 1) { ++hits; for (int j = 0; j < 8; ++j) { const int d = std::abs (j - now.touched), far_ = juce::jmin (d, 8 - d); if (far_ == 0) continue; ++could[(size_t) far_]; got[(size_t) far_] += now.sparks[(size_t) j] - before.sparks[(size_t) j]; } } before = now; }
            std::array<double, 5> share {}; for (size_t k = 1; k < 5; ++k) share[k] = 100.0 * got[k] / juce::jmax (1, could[k]);
            check (hits > 880 && std::abs (share[1] - 80.0) < 5.0 && std::abs (share[2] - 33.0) < 5.0 && std::abs (share[3] - 13.0) < 4.0, "Eledone: at half, a touch reaches the arms as often as it does in the animal's ring: the next one " + one (share[1]) + " %, the one after " + one (share[2]) + ", the third " + one (share[3]) + " (measured in the animal: 80, 33 and 13; " + juce::String (hits) + " hits)");

            // it runs round as they sit: with the arms placed in the opposite order, the third seat round is the third number back
            { auto p = make ({ { "share", 1.0f } }); for (int k = 0; k < 8; ++k) setP (*p, arm (k, "pan"), 70.0f - 20.0f * (float) k); std::vector<int> order; Acts acts; for (int k = 0; k < 8; ++k) acts.push_back ({ 0.22 + 0.25 * k, [&] { order.push_back (state (*p).touched); } }); play (*p, drums (2.3, 250.0, 0.6), acts); bool back = order.size() == 8; for (size_t k = 1; k < order.size(); ++k) back = back && order[k] == (order[k - 1] + 5) % 8; check (back, "Eledone: the arms sit in the order of their places, and what goes round goes round as they sit"); }

            // one hit, everything touched: when each arm speaks
            auto when = [&] (el::Controls q, bool moves) { el::Engine g; g.prepare (rate, 2); g.set (q); std::array<double, 8> at; at.fill (-1.0); std::vector<double> a (32), b (32); el::State was = g.state(); for (int s = 0; s < (int) (1.6 * rate); s += 32) { for (int i = 0; i < 32; ++i) a[(size_t) i] = b[(size_t) i] = s + i >= 4800 && s + i < 5000 ? 0.5 * std::exp (-(s + i - 4800) / 40.0) : 0.0; double* io[2] { a.data(), b.data() }; g.process (io, 2, 32); const auto now = g.state(); for (size_t k = 0; k < 8; ++k) if (at[k] < 0.0 && (moves ? std::abs (now.place[k]) > 0.01 : now.sparks[k] > was.sparks[k])) at[k] = (s - 4800) / rate * 1000.0; } return std::pair (at, g.state().touched); };
            el::Controls q; q.share = 1; q.touch = 1.0; q.run = 0.1; const auto [at, k0] = when (q, false); bool right = k0 >= 0; juce::StringArray said; for (int d = 1; d <= 4; ++d) for (int side : { 1, -1 }) { const double t = at[(size_t) ((k0 + side * d + 8) % 8)]; right = right && std::abs (t - 100.0 * (17.0 / 24.0 + d)) < 1.5; if (side > 0) said.add (one (t)); } right = right && at[(size_t) k0] < 0.0;
            check (right, "Eledone: a touch runs from arm to arm in the time asked, after the ring's own delay (at 100 ms: " + said.joinIntoString (", ") + " ms, both ways round), and not back into the arm that was hit");
            el::Controls w; w.share = 1; w.cords = 1.0; w.run = 0.04; const auto [mv, k1] = when (w, true); bool chain = k1 >= 0; double last = 0.0; juce::StringArray way; for (int n = 1; n < 8; ++n) { const int k = (k1 + 3 * n) % 8; const double t = mv[(size_t) k]; chain = chain && t > last; last = t; way.add (juce::String (k + 1) + " at " + juce::String (juce::roundToInt (t))); }
            check (chain, "Eledone: along the cords a hit in arm " + juce::String (k1 + 1) + " moves the third one round, and that one the third from it, through all the others (" + way.joinIntoString (", ") + " ms)");
        }
        {
            auto p = make ({ { "touch", 0.0f } }); const auto in = drums (0.4, 2000.0, 0.6); Sound longer (2, (int) (2.0 * rate)); longer.clear(); for (int c = 0; c < 2; ++c) longer.copyFrom (c, 0, in, c, 0, in.getNumSamples()); int before = 0, after = 0; Acts acts { { 0.9, [&] { for (int s : state (*p).sparks) before += s; fx::eledonePokeForTest (*p, 1); } }, { 1.9, [&] { for (int s : state (*p).sparks) after += s; } } }; auto out = play (*p, longer, acts); const double silence = peakOf (out, 0, 0.7, 0.89), spoke = peakOf (out, 0, 0.9, 1.5);
            check (before == 0 && after >= 1 && spoke > silence + 0.002, "Eledone: an arm poked in the window says its last hit again, and the touch runs on (" + juce::String (after) + " arms spoke)");
        }

        // ===== the will
        {
            const auto in = noise (12.0, 0.1, 40.0, 16000.0, -3.0, 71); auto moved = [&] (float will, double& loud) { auto p = make ({ { "will", will }, { "stirs", 4.0f } }); std::array<double, 8> lo, hi; lo.fill (9); hi.fill (-9); Acts acts; for (int k = 0; k < 240; ++k) acts.push_back ({ 0.05 * k, [&, k] { const auto s = state (*p); for (size_t i = 0; i < 8; ++i) { lo[i] = juce::jmin (lo[i], s.place[i]); hi[i] = juce::jmax (hi[i], s.place[i]); } } }); auto out = play (*p, in, acts); loud = db (rmsOf (out, 0, 1.0, 11.9) / rmsOf (in, 0, 1.0, 11.9)); double least = 9, most = 0; for (size_t i = 0; i < 8; ++i) { least = juce::jmin (least, hi[i] - lo[i]); most = juce::jmax (most, hi[i] - lo[i]); } return std::pair (least, most); };
            double quiet = 0, lively = 0; const auto none = moved (0.0f, quiet), full = moved (100.0f, lively); check (none.second == 0.0 && full.first > 0.25 && std::abs (lively) < 3.0, "Eledone: with no will no arm moves by itself; with all of it every arm does (the least of them over " + juce::String (juce::roundToInt (50.0 * full.first)) + " % of the way across), and the sound is as loud within " + one (std::abs (lively)) + " dB");
        }

        // ===== the grip
        {
            auto p = make ({ { "share", 1.0f }, { "grip", 100.0f }, { "hold", 1.0f }, { "morsel", 100.0f } }); Sound in (2, (int) (2.5 * rate)); in.clear(); for (int i = 0; i < 2400; ++i) { const double v = 0.6 * std::exp (-i / 500.0) * std::sin (0.2 * i); in.setSample (0, 9600 + i, v); in.setSample (1, 9600 + i, v); } double full = 0.0, later = 1.0; Acts acts { { 0.8, [&] { for (double g : state (*p).grip) full = juce::jmax (full, g); } }, { 1.8, [&] { later = 0.0; for (double g : state (*p).grip) later = juce::jmax (later, g); } } }; auto out = play (*p, in, acts);
            juce::StringArray said; bool round = true; double last = 1.0e9; for (int k = 1; k <= 9; ++k) { const double at = 0.2 + 0.1 * k, e = rmsOf (out, 0, at, at + 0.05); round = round && e > 0.01 && e < last * 1.02; last = e; said.add (one (db (e / rmsOf (in, 0, 0.2, 0.25)))); } const double gone = peakOf (out, 0, 1.36, 2.4);
            check (round && full > 0.98 && later < 0.02 && gone < 1.0e-6, "Eledone: a hit that is caught comes round every 100 ms, a little softer each time (" + said.joinIntoString (", ") + " dB), and after a second it is let go");
            auto q = make ({ { "grip", 100.0f }, { "hold", 0.8f }, { "bite", 2.0f } }); Song song; auto o = play (*q, drums (3.0, 500.0, 0.6), {}, 256, &song); bool fine = true; for (int i = 0; i < o.getNumSamples(); ++i) fine = fine && std::isfinite (o.getSample (0, i)); const double top = peakOf (o, 0, 0.0, 3.0); check (fine && top < 1.6, "Eledone: by pitch it catches part of a hit while the rest goes on (its loudest sample " + one (db (top)) + " dBFS)");
        }

        // ===== and what every plug-in is held to
        {
            // a steady tone, and the controls moved: no click. Its own sharpest bend is the measure
            const double f = 330.0; auto p = make(); auto in = tones (9.0, { { f, 0.4 } }); for (int c = 0; c < 2; ++c) in.applyGainRamp (c, 0, 9600, 0.0, 1.0); Acts acts; int n = 0;
            for (auto [t, id, v] : std::vector<std::tuple<double, juce::String, float>> { { 0.6, arm (1, "pan"), -80.0f }, { 1.1, arm (1, "lev"), -12.0f }, { 1.6, arm (2, "pan"), 100.0f }, { 2.1, "low", 300.0f }, { 2.6, "high", 3000.0f }, { 3.1, arm (1, "del"), 40.0f }, { 3.6, arm (1, "pit"), 5.0f }, { 4.4, arm (1, "pit"), 0.0f }, { 4.9, arm (1, "del"), 0.0f }, { 5.4, "reach", 0.0f }, { 5.9, "reach", 100.0f }, { 6.4, "share", 1.0f }, { 7.0, "share", 0.0f }, { 7.5, arm (1, "lev"), -60.0f }, { 8.0, arm (1, "lev"), 0.0f } }) { acts.push_back ({ t, [&p, id, v] { setP (*p, id, v); } }); ++n; }
            auto out = play (*p, in, acts); double worst = 0.0, where = 0.0; const double own = 0.4 * std::pow (juce::MathConstants<double>::twoPi * f * 1.35 / rate, 3.0); for (int i = (int) (0.4 * rate); i < (int) (8.9 * rate); ++i) { const double b = std::abs (out.getSample (0, i) - 3.0 * out.getSample (0, i - 1) + 3.0 * out.getSample (0, i - 2) - out.getSample (0, i - 3)); if (b > worst) { worst = b; where = i / rate; } }
            check (worst / own < 12.0, "Eledone: its places, levels, pitches, delays, bands, reach and its way of sharing moved (" + juce::String (n) + " times), a steady tone has no click in it (its sharpest bend is " + juce::String (worst / own, 2) + " times the tone's own, at " + juce::String (where, 2) + " s; a step of -40 dB would be " + juce::String (juce::roundToInt (0.01 * 0.4 * 3.0 / own)) + ")");
        }
        {
            auto in = drums (3.0, 170.0, 0.6); auto p = busy(); auto wide = play (*p, in); auto q = busy(); q->setProcessingPrecision (juce::AudioProcessor::singlePrecision); q->setRateAndBufferSizeDetails (rate, 256); q->prepareToPlay (rate, 256); juce::AudioBuffer<float> io (2, 256); juce::MidiBuffer midi; auto r = busy(); r->setProcessingPrecision (juce::AudioProcessor::doublePrecision); r->setRateAndBufferSizeDetails (rate, 256); r->prepareToPlay (rate, 256); Sound io2 (2, 256); double d = 0.0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) { io.setSample (c, i, (float) in.getSample (c, s + i)); io2.setSample (c, i, (double) (float) in.getSample (c, s + i)); } q->processBlock (io, midi); r->processBlock (io2, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) d = juce::jmax (d, std::abs ((double) io.getSample (c, i) - (double) (float) io2.getSample (c, i))); }
            check (d == 0.0, "Eledone: a 32-bit block gives the 64-bit result, rounded once at the way out (the largest difference: " + juce::String (d, 14) + ")");
            auto small = play (*busy(), in, {}, 64), large = play (*busy(), in, {}, 1024), odd = play (*busy(), in, {}, 211); double e = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples() - 1100; ++i) e = juce::jmax (e, std::abs (small.getSample (c, i) - large.getSample (c, i)), std::abs (small.getSample (c, i) - odd.getSample (c, i))); check (e < 1.0e-9, "Eledone: with every part on, blocks of 64, 211 and 1,024 samples give the same output (the largest difference: " + juce::String (e, 14) + ")");
            auto fresh = play (*busy(), in); auto t = busy(); play (*t, drums (5.0, 90.0, 0.9)); const double t0 = juce::Time::getMillisecondCounterHiRes(); t->reset(); const double took = juce::Time::getMillisecondCounterHiRes() - t0; Sound back (2, 256); double g = 0.0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) back.copyFrom (c, 0, in, c, s, 256); t->processBlock (back, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) g = juce::jmax (g, std::abs (back.getSample (c, i) - fresh.getSample (c, s + i))); }
            check (g == 0.0 && took < 4.0, "Eledone: after a reset it plays as a fresh one, to the bit, and the reset takes " + juce::String (took, 2) + " ms (under 4)");
            juce::StringArray wrong; for (int ch : { 1, 2, 6 }) { auto b = drums (3.0, 170.0, 0.6, ch); auto w = busy(); auto out = play (*w, b); bool ok = true; for (int c = 0; c < ch; ++c) { for (int i = 0; i < out.getNumSamples(); ++i) ok = ok && std::isfinite (out.getSample (c, i)); if (rmsOf (out, c, 1.0, 2.9) < 0.002) ok = false; } if (! ok) wrong.add (juce::String (ch)); } check (wrong.isEmpty(), "Eledone: one channel, two and six all sound, every sample finite" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
            Sound z (2, (int) (4.0 * rate)); z.clear(); auto out = play (*busy(), z); check (peakOf (out, 0, 0.0, 4.0) == 0.0 && peakOf (out, 1, 0.0, 4.0) == 0.0, "Eledone: silence in, silence out, with every part on");
        }
        {
            juce::StringArray bad; double most = 0.0; int moved = 0; auto in = drums (3.0, 170.0, 0.6); const double top = peakOf (in, 0, 0.0, 3.0);
            for (auto& id : ids)
            {
                auto p = busy(); auto* rp = p->apvts.getParameter (id); if (rp == nullptr) { bad.add (id); continue; } ++moved; Acts acts; for (int k = 1; k < 30; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } }); auto out = play (*p, in, acts); bool finite = true; for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i));
                const double peak = finite ? juce::jmax (peakOf (out, 0, 0.0, 3.0), peakOf (out, 1, 0.0, 3.0)) : 1.0e9; most = juce::jmax (most, peak); if (! finite) bad.add (id + " (not finite)"); else if (peak > top * 5.0) bad.add (id + " (" + one (db (peak / top)) + " dB over)");
            }
            check (bad.isEmpty() && moved == ids.size(), "Eledone: each of " + juce::String (moved) + " controls thrown end to end, again and again, on drums with every part on: finite, and the loudest sample is " + one (db (most / top)) + " dB from the drums' own" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }
    }
}

#include "EledoneWindowTests.inc"
