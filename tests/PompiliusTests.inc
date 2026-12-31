// Included by EngineSelfTest.cpp, after SepiaTests.inc, whose helpers it uses. Group 280: Pompilius, a chambered nautilus: a room
// of chambers that grow by one ratio.
//
//   What is held, each against a number:
//     the null        with no room the output is the input, to the bit and at once
//     the chambers    each beside the last by the ratio asked; the smallest on the note asked; together as loud as what went in,
//                     however long they ring
//     the ring        as long as asked; the high end goes sooner the less pearl there is
//     the liquid      it comes in from the outermost, as slowly as the tube lets it; a full chamber is dark and short
//     the depth       the walls draw in and the room rises in pitch, an octave at the bottom; at 800 m it gives way
//     the collapse    all of it falls on the bar, and then there is nothing; it grows again from the inside out
//     the winding     the chambers stand where the spiral has turned to
//     the hood        the room is held back while the sound goes on, and comes out when it stops
//     and             no click, 32-bit against 64-bit, reset, block size, channels, silence, every control moved
//
// Written with the effect, before its first run.

#include "../src/fx/PompiliusDsp.h"
#include "../src/fx/FxProcessors.h"

namespace pompiliustest
{
    using namespace fxt;
    namespace po = tonkori::fx::pompilius;
    using milnesiumtest::rate; using milnesiumtest::Song; using milnesiumtest::play; using milnesiumtest::tones; using milnesiumtest::drums; using milnesiumtest::db;
    using milnesiumtest::rmsOf; using milnesiumtest::peakOf; using milnesiumtest::tone; using milnesiumtest::centsOff; using milnesiumtest::apart;
    using sepiatest::noise; using sepiatest::between; using sepiatest::octaves; using sepiatest::one; using Sound = juce::AudioBuffer<double>; using Acts = std::vector<std::pair<double, std::function<void()>>>;
    using With = std::vector<std::pair<juce::String, float>>;

    /** Only the room is heard, and it hangs still, near the surface: a test turns on what it asks about. */
    inline std::unique_ptr<fx::Processor> make (With with = {}) { auto p = fx::create ("fx.pompilius"); if (p != nullptr) { for (auto& [k, v] : With { { "body", 0.0f }, { "room", 100.0f }, { "drift", 0.0f }, { "depth", 0.0f }, { "wind", 0.0f }, { "pearl", 100.0f } }) setP (*p, k, v); for (auto& [k, v] : with) setP (*p, k, v); } return p; }
    inline po::State state (fx::Processor& p) { po::State s; fx::pompiliusStateForTest (p, s); return s; }
    inline Sound click (double seconds, double at = 0.01, double level = 0.8) { Sound b (2, (int) (seconds * rate)); b.clear(); for (int c = 0; c < 2; ++c) b.setSample (c, (int) (at * rate), level); return b; }
    inline double noteHz (int n) { return 440.0 * std::pow (2.0, (n - 69) / 12.0); }

    inline void tests()
    {
        auto probe = make(); if (probe == nullptr) { check (false, "Pompilius: in the catalogue (fx.pompilius)"); return; }
        static const juce::StringArray ids { "ratio", "chambers", "first", "ring", "pearl", "liquid", "tube", "depth", "drift", "wind", "tilt", "hood", "when", "now", "crush", "grow", "room", "body" };
        {
            juce::StringArray missing; for (auto& id : ids) if (probe->apvts.getParameter (id) == nullptr) missing.add (id); probe->setRateAndBufferSizeDetails (rate, 256); probe->prepareToPlay (rate, 256);
            check (probe->info.name == "Pompilius" && probe->info.category == "Creative & Multi-FX" && missing.isEmpty() && probe->supportsDoublePrecisionProcessing() && probe->getLatencySamples() == 0,
                   "Pompilius: in the catalogue under Creative & Multi-FX, a 64-bit processor with its 18 controls and no latency" + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
            auto in = drums (2.0, 250.0, 0.5); auto p = make ({ { "room", 0.0f }, { "body", 100.0f } }); const double worst = apart (play (*p, in), in, 0, 0.0, 2.0); check (worst == 0.0, "Pompilius: with no room the output is the input, to the bit and at once (the largest difference: " + juce::String (worst, 14) + ")");
        }

        // ===== the chambers
        {
            juce::StringArray wrong; double worst = 0.0; for (int n : { 57, 69, 84, 96, 105 }) { auto p = make ({ { "chambers", 1.0f }, { "first", (float) n }, { "ring", 6.0f } }); auto out = play (*p, click (3.0)); const double c = centsOff (out, 0, 0.1, 2.4, noteHz (n)); worst = juce::jmax (worst, std::abs (c)); if (std::abs (c) > 1.5) wrong.add (juce::String (n) + ": " + juce::String (c, 2)); }
            check (wrong.isEmpty(), "Pompilius: the smallest chamber rings on the note asked, A3 to A7, within " + juce::String (worst, 2) + " cents" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            // with nothing kept back a click is heard once from each chamber, one after the other: the times between are the chambers
            wrong.clear(); double off = 0.0; for (float ratio : { 1.25f, 1.333f, 1.4f })
            {
                auto p = make ({ { "chambers", 14.0f }, { "first", 60.0f }, { "ratio", ratio }, { "ring", 0.05f } }); auto out = play (*p, click (3.0)); const double r = ratio == 1.333f ? 4.0 / 3.0 : (double) ratio; double at = 0.01 * rate, d = rate / noteHz (60);
                for (int k = 0; k < 14; ++k, d *= r) { at += d; if (k < 9) continue; double best = 0.0; int where = 0; for (int i = (int) (at - 0.25 * d); i < (int) (at + 0.25 * d) && i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > best) { best = std::abs (out.getSample (0, i)); where = i; } off = juce::jmax (off, std::abs (where - at)); if (std::abs (where - at) > 6.0) wrong.add (juce::String (ratio, 3) + ", chamber " + juce::String (k + 1) + ": " + one (where - at) + " samples"); }
            }
            check (wrong.isEmpty(), "Pompilius: each chamber is longer than the last by the ratio asked, 5 : 4, 4 : 3 and 7 : 5, and the sound goes through them one after the other (within " + one (off) + " samples after 14)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ").substring (0, 300) + ")"));

            wrong.clear(); juce::StringArray said; const auto in = noise (24.0, 0.1, 40.0, 16000.0, 0.0, 41); for (float ring : { 0.3f, 3.0f, 30.0f }) for (float n : { 6.0f, 28.0f }) { auto p = make ({ { "ring", ring }, { "chambers", n } }); auto out = play (*p, in); const double g = db (rmsOf (out, 0, 16.0, 24.0) / 0.1); said.add (one (g)); if (g > 1.5 || g < -9.0) wrong.add (juce::String (ring) + " s, " + juce::String (n) + ": " + one (g)); }
            check (wrong.isEmpty(), "Pompilius: 6 chambers or 28, ringing for 0.3, 3 or 30 seconds, the room is about as loud as what goes in (" + said.joinIntoString (", ") + " dB)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
            // a note held that is a chamber's own
            double most = -99.0; for (int n : { 96, 91, 86, 81 }) { auto p = make ({ { "ring", 30.0f } }); auto out = play (*p, tones (12.0, { { noteHz (n), 0.1 } })); most = juce::jmax (most, db (peakOf (out, 0, 8.0, 12.0) / 0.1)); }
            check (most < 20.0, "Pompilius: a note held that is a chamber's own, ringing for 30 seconds, comes to " + one (most) + " dB over itself (under 20)");
        }

        // ===== the ring and the walls
        {
            juce::StringArray wrong, said; for (float ring : { 1.0f, 4.0f }) { auto p = make ({ { "chambers", 1.0f }, { "first", 55.0f }, { "ring", ring } }); auto out = play (*p, click (ring * 0.9 + 1.0)); const double T = ring; auto lev = [&] (double s) { return db (tone (out, 0, s, s + 0.10, noteHz (55))); }; const double fall = (lev (0.12 * T) - lev (0.72 * T)) / (0.6 * T), want = 60.0 / (ring * std::pow (1.0 / noteHz (55) / 0.05, 0.22)); said.add (one (fall) + " for " + one (want)); if (std::abs (fall / want - 1.0) > 0.06) wrong.add (juce::String (ring)); }
            check (wrong.isEmpty(), "Pompilius: a chamber falls away at the rate asked (" + said.joinIntoString (", ") + " dB a second)" + (wrong.isEmpty() ? juce::String() : " (not at " + wrong.joinIntoString (", ") + " s)"));
            auto high = [&] (float pearl) { auto p = make ({ { "pearl", pearl }, { "ring", 3.0f } }); auto out = play (*p, click (4.0)); const auto a = between (out, 0.1, 0.5, { 200.0, 800.0, 4000.0, 9000.0 }), b = between (out, 1.2, 1.8, { 200.0, 800.0, 4000.0, 9000.0 }); return (a[2] - b[2]) - (a[0] - b[0]); }; const double bright = high (100.0f), dull = high (20.0f);
            check (dull > bright + 15.0, "Pompilius: the less pearl on its walls, the sooner the high end goes (4 to 9 kHz falls " + one (bright) + " dB more than the middle in a second at 100 %, " + one (dull) + " dB at 20 %)");
        }

        // ===== the liquid
        {
            auto p = make ({ { "chambers", 20.0f }, { "tube", 2.0f } }); const auto in = noise (6.0, 0.1, 40.0, 16000.0, 0.0, 42); std::vector<double> full; Acts acts { { 1.0, [&] { setP (*p, "liquid", 50.0f); } } }; for (double s : { 1.0, 1.52, 2.05, 4.0 }) acts.push_back ({ s, [&] { full.push_back (state (*p).liquid); } }); std::sort (acts.begin(), acts.end(), [] (auto& a, auto& b) { return a.first < b.first; }); auto out = play (*p, in, acts); const auto s = state (*p);
            check (full.size() == 4 && full[0] < 0.01 && std::abs (full[1] - 0.26) < 0.03 && std::abs (full[3] - 0.5) < 0.001 && s.full[19] == 1.0 && s.full[11] == 1.0 && s.full[8] == 0.0 && s.full[0] == 0.0, "Pompilius: liquid comes in from the outermost chamber, as slowly as the tube lets it (" + juce::String (juce::roundToInt (100.0 * full[1])) + " % after half a second of two)");
            auto dry = make ({ { "chambers", 20.0f }, { "ring", 4.0f } }), wet = make ({ { "chambers", 20.0f }, { "ring", 4.0f }, { "liquid", 100.0f } }); const auto a = play (*dry, click (4.0)), b = play (*wet, click (4.0)); const double da = db (rmsOf (a, 0, 1.0, 1.5) / rmsOf (a, 0, 0.05, 0.25)), dw = db (rmsOf (b, 0, 1.0, 1.5) / rmsOf (b, 0, 0.05, 0.25));
            check (dw < da - 8.0, "Pompilius: full of liquid it is short: a second after a click it has fallen " + one (-dw) + " dB, empty " + one (-da));
        }

        // ===== the depth
        {
            juce::StringArray said, wrong; for (auto [m, octave] : { std::pair<float, double> { 400.0f, std::pow (0.5, 1.15) }, { 790.0f, std::pow (790.0 / 800.0, 1.15) } }) { auto p = make ({ { "chambers", 1.0f }, { "first", 72.0f }, { "ring", 6.0f }, { "depth", m } }); auto out = play (*p, click (3.0)); const double c = centsOff (out, 0, 0.1, 2.4, noteHz (72) * std::pow (2.0, octave)); said.add (juce::String (octave * 12.0, 2)); if (std::abs (c) > 1.5) wrong.add (juce::String (m) + " m: " + juce::String (c, 2) + " cents"); }
            check (wrong.isEmpty(), "Pompilius: as it goes down the walls draw in and it rises in pitch, by " + said.joinIntoString (" and ") + " semitones at 400 and 790 m" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));
            auto p = make ({ { "crush", 0.4f }, { "grow", 0.5f } }); int first = 0, still = 0, again = 0; auto out = play (*p, noise (6.0, 0.1, 40.0, 16000.0, 0.0, 43), { { 1.0, [&] { setP (*p, "depth", 800.0f); } }, { 2.9, [&] { first = state (*p).implosions; } }, { 3.0, [&] { still = state (*p).implosions; setP (*p, "depth", 300.0f); } }, { 4.0, [&] { setP (*p, "depth", 800.0f); } }, { 5.8, [&] { again = state (*p).implosions; } } });
            check (first == 1 && still == 1 && again == 2, "Pompilius: at 800 m it gives way, once, and again only when it has been up in between");
        }

        // ===== the collapse
        {
            // 120 BPM, two bars are four seconds
            Song song; auto in = drums (9.0, 250.0, 0.5); auto p = make ({ { "when", 2.0f }, { "crush", 0.8f }, { "grow", 1.0f }, { "ring", 6.0f } }); std::vector<int> stands; std::vector<double> inner, outer; Acts acts; for (int k = 0; k < 10; ++k) acts.push_back ({ 4.05 + 0.1 * k, [&] { const auto s = state (*p); inner.push_back (s.there[1]); outer.push_back (s.there[23]); } }); auto out = play (*p, in, acts, 256, &song);
            const double before = db (rmsOf (out, 0, 2.6, 3.1)), at = db (rmsOf (out, 0, 3.92, 3.995)), after = db (rmsOf (out, 0, 4.002, 4.03)), later = db (rmsOf (out, 0, 6.0, 7.0)); bool insideOut = inner[2] > 0.3 && outer[2] < 0.02 && outer[9] > inner[2]; double when = 0.0, most = 0.0; for (int i = (int) (3.0 * rate); i < (int) (4.3 * rate); ++i) if (std::abs (out.getSample (0, i)) > most) { most = std::abs (out.getSample (0, i)); when = i / rate; }
            check (state (*p).implosions == 2 && at > before + 5.0 && after < at - 40.0 && later > before - 6.0 && when > 3.90 && when < 4.002, "Pompilius: every two bars all of it falls on the bar: it swells from " + one (before) + " to " + one (at) + " dB, is loudest " + juce::String (juce::roundToInt ((4.0 - when) * 1000.0)) + " ms before the bar, and then there is nothing (" + one (after) + " dB)");
            check (insideOut, "Pompilius: it grows again from the inside out (after 0.25 s of a second the second chamber stands to " + juce::String (juce::roundToInt (100.0 * inner[2])) + " %, the outermost to " + juce::String (juce::roundToInt (100.0 * outer[2])) + " %)");
            auto q = make ({ { "crush", 0.3f }, { "grow", 0.3f } }); int pressed = 0, back = 0; play (*q, in, { { 1.0, [&] { setP (*q, "now", 1.0f); } }, { 2.0, [&] { pressed = state (*q).implosions; setP (*q, "now", 0.0f); } }, { 3.0, [&] { back = state (*q).implosions; } } }); auto r = make ({ { "when", 5.0f }, { "crush", 0.2f }, { "grow", 0.2f } }); play (*r, drums (4.0, 1000.0, 0.7, 2, 500.0)); const int hits = state (*r).implosions;
            check (pressed == 1 && back == 2 && hits == 4, "Pompilius: each press gives way once, and so does each loud hit when asked (" + juce::String (hits) + " of 4)");
        }

        // ===== the winding, small or large, the hood
        {
            auto lean = [&] (float wind) { auto p = make ({ { "chambers", 14.0f }, { "first", 60.0f }, { "ring", 0.05f }, { "wind", wind } }); auto b = click (3.0); b.clear (1, 0, b.getNumSamples()); auto out = play (*p, b); double at = 0.01 * rate, d = rate / noteHz (60); std::vector<double> v; for (int k = 0; k < 14; ++k, d *= 4.0 / 3.0) { at += d; if (k >= 6) { const int i = juce::roundToInt (at); double l = 0, r = 0; for (int j = i - 3; j < i + 12; ++j) { l += std::pow (out.getSample (0, j), 2.0); r += std::pow (out.getSample (1, j), 2.0); } v.push_back (10.0 * std::log10 (juce::jmax (1.0e-20, l) / juce::jmax (1.0e-20, r))); } } return v; };
            const auto round = lean (100.0f), none = lean (0.0f); double most = -99, least = 99, flat = 0; for (double q : round) { most = juce::jmax (most, q); least = juce::jmin (least, q); } for (double q : none) flat = juce::jmax (flat, std::abs (q)); check (most > 6.0 && least < -6.0 && flat < 0.2, "Pompilius: the chambers stand where the spiral has turned to, from " + one (most) + " dB to one side to " + one (-least) + " dB to the other; with no winding, in the middle");
            auto share = [&] (float tilt) { auto p = make ({ { "chambers", 20.0f }, { "tilt", tilt } }); play (*p, noise (4.0, 0.1, 40.0, 16000.0, 0.0, 44)); const auto s = state (*p); double small = 0, large = 0; for (int k = 0; k < 10; ++k) { small += s.level[(size_t) k] * s.level[(size_t) k]; large += s.level[(size_t) (k + 10)] * s.level[(size_t) (k + 10)]; } return 10.0 * std::log10 (large / small); }; const double a = share (-100.0f), b = share (100.0f); check (a < -12.0 && b > 12.0, "Pompilius: turned to Small the small chambers are " + one (-a) + " dB over the large, turned to Large " + one (b) + " dB under");
            auto p = make ({ { "hood", 100.0f }, { "ring", 6.0f } }), q = make ({ { "ring", 6.0f } }); auto in = noise (4.0, 0.1, 40.0, 16000.0, 0.0, 45); for (int c = 0; c < 2; ++c) in.applyGain (c, (int) (2.0 * rate), (int) (2.0 * rate), 0.0); const auto x = play (*p, in), y = play (*q, in); const double held = db (rmsOf (x, 0, 1.0, 1.9) / rmsOf (y, 0, 1.0, 1.9)), out_ = db (rmsOf (x, 0, 3.4, 3.9) / rmsOf (y, 0, 3.4, 3.9)); check (held < -12.0 && out_ > -4.0, "Pompilius: with its hood drawn the room is held back while the sound goes on (" + one (held) + " dB), and comes out when it stops (" + one (out_) + " dB)");
        }

        // ===== no click
        {
            auto in = tones (9.0, { { 300.0, 0.4 } }); for (int i = 0; i < 9600; ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, in.getSample (c, i) * std::pow (std::sin (0.5 * fd::pi * i / 9600.0), 2.0)); double where = 0.0;      // (it comes in gently: its own beginning goes round in there too)
            auto rough = [&] (const Sound& b, double from, double to) { double m = 0.0; for (int c = 0; c < 2; ++c) for (int i = (int) (from * rate); i < (int) (to * rate); ++i) if (const double v = std::abs (b.getSample (c, i) - 3.0 * b.getSample (c, i - 1) + 3.0 * b.getSample (c, i - 2) - b.getSample (c, i - 3)); v > m) { m = v; where = i / rate; } return m; }; const double smooth = rough (in, 1.0, 7.0);
            auto p = make ({ { "body", 100.0f }, { "room", 50.0f }, { "tube", 0.3f } }); auto say = [&] (const char* id, float v) { return [&p, id, v] { setP (*p, id, v); }; };
            auto out = play (*p, in, { { 1.0, say ("ratio", 1.4f) }, { 1.8, say ("chambers", 9.0f) }, { 2.6, say ("chambers", 30.0f) }, { 3.4, say ("first", 84.0f) }, { 4.2, say ("liquid", 80.0f) }, { 5.0, say ("depth", 600.0f) }, { 5.8, say ("tilt", 90.0f) }, { 6.6, say ("wind", 100.0f) }, { 7.4, say ("room", 0.0f) }, { 8.2, say ("room", 100.0f) } });
            const double worst = rough (out, 0.5, 8.9) / smooth; check (worst < 12.0, "Pompilius: its ratio, its chambers, its smallest note, its liquid, its depth and its room moved, a steady tone has no click in it (its sharpest bend is " + juce::String (worst, 2) + " times the tone's own, at " + juce::String (where, 2) + " s; a step of -40 dB would be " + juce::String (juce::roundToInt (0.01 * 0.4 * 3.0 / smooth)) + ")");
        }

        auto busy = [] { return make ({ { "body", 80.0f }, { "room", 70.0f }, { "drift", 60.0f }, { "depth", 220.0f }, { "wind", 90.0f }, { "pearl", 70.0f }, { "liquid", 30.0f }, { "tube", 0.5f }, { "hood", 40.0f }, { "tilt", 20.0f }, { "ring", 5.0f }, { "when", 1.0f }, { "crush", 0.4f }, { "grow", 0.4f }, { "chambers", 26.0f } }); };
        {
            auto in = drums (6.0, 170.0, 0.6); juce::AudioBuffer<float> f (2, in.getNumSamples()); for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) f.setSample (c, i, (float) in.getSample (c, i)); Sound g (2, in.getNumSamples()); for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) g.setSample (c, i, (double) f.getSample (c, i));
            auto b = busy(); b->setProcessingPrecision (juce::AudioProcessor::singlePrecision); auto narrow = fxt::run (*b, f, rate); auto same = play (*busy(), g); double d = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < f.getNumSamples(); ++i) d = juce::jmax (d, std::abs ((double) narrow.getSample (c, i) - (double) (float) same.getSample (c, i)));
            check (d == 0.0, "Pompilius: a 32-bit block gives the 64-bit result, rounded once at the way out (the largest difference: " + juce::String (d, 14) + ")");
            Song one_, two; auto small = play (*busy(), in, {}, 64, &one_), large = play (*busy(), in, {}, 1024, &two); double e = 0.0; for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) e = juce::jmax (e, std::abs (small.getSample (c, i) - large.getSample (c, i))); check (e < 1.0e-9, "Pompilius: with every part on, blocks of 64 and of 1,024 samples give the same output (the largest difference: " + juce::String (e, 14) + ")");
        }
        {
            auto in = drums (3.0, 170.0, 0.6); auto fresh = play (*busy(), in); auto p = busy(); play (*p, drums (5.0, 90.0, 0.9)); const double t0 = juce::Time::getMillisecondCounterHiRes(); p->reset(); const double took = juce::Time::getMillisecondCounterHiRes() - t0; Sound io (2, 256); juce::MidiBuffer midi; double d = 0.0;
            for (int s = 0; s + 256 <= in.getNumSamples(); s += 256) { for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, 256); p->processBlock (io, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) d = juce::jmax (d, std::abs (io.getSample (c, i) - fresh.getSample (c, s + i))); }
            check (d == 0.0 && took < 4.0, "Pompilius: after a reset it plays as a fresh one, to the bit, and the reset takes " + juce::String (took, 2) + " ms (under 4)");
            juce::StringArray wrong; for (int ch : { 1, 2, 6 }) { auto b = drums (3.0, 170.0, 0.6, ch); auto q = busy(); auto out = play (*q, b); bool ok = true; for (int c = 0; c < ch; ++c) { for (int i = 0; i < out.getNumSamples(); ++i) ok = ok && std::isfinite (out.getSample (c, i)); if (rmsOf (out, c, 1.0, 2.9) < 0.002) ok = false; } if (! ok) wrong.add (juce::String (ch)); } check (wrong.isEmpty(), "Pompilius: one channel, two and six all sound, every sample finite" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
            Sound z (2, (int) (4.0 * rate)); z.clear(); auto out = play (*busy(), z); check (peakOf (out, 0, 0.0, 4.0) == 0.0 && peakOf (out, 1, 0.0, 4.0) == 0.0, "Pompilius: silence in, silence out, with every part on");
        }
        {
            juce::StringArray bad; double most = 0.0; int moved = 0; auto in = drums (4.0, 170.0, 0.6); const double top = peakOf (in, 0, 0.0, 4.0);
            for (auto& id : ids)
            {
                auto p = busy(); auto* rp = p->apvts.getParameter (id); if (rp == nullptr) { bad.add (id); continue; } ++moved; Acts acts; for (int k = 1; k < 40; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } }); auto out = play (*p, in, acts); bool finite = true; for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i)) && std::isfinite (out.getSample (1, i));
                const double peak = finite ? juce::jmax (peakOf (out, 0, 0.0, 4.0), peakOf (out, 1, 0.0, 4.0)) : 1.0e9; most = juce::jmax (most, peak); if (! finite) bad.add (id + " (not finite)"); else if (peak > top * 4.0) bad.add (id + " (" + one (db (peak / top)) + " dB over)");
            }
            check (bad.isEmpty() && moved == ids.size(), "Pompilius: each of " + juce::String (moved) + " controls thrown end to end, again and again, on drums with every part on: finite, and the loudest sample is " + one (db (most / top)) + " dB from the drums' own" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }
    }
}

#include "PompiliusWindowTests.inc"
