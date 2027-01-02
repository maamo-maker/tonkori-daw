// Included by EngineSelfTest.cpp, after FigureTests.inc. Group 285: Rumbling in the Benthos, a piece of sea bed that answers.
//
//   What is held, each against a number:
//     the null        with the ground and the rumbles off, the output is the input, to the bit and at once
//     when            in the song's time a burrow's answer comes on its ring: for a click, a soft stroke and a drum; at every rate
//     the ground      low sounds run faster than high ones, rock carries faster than mud; a seventh of a wavelength down, left and
//                     right change places
//     a rumble        its pitch, its fall; the first of a group longer and louder by what was measured in the animal
//     the colony      one speaks at a time when they take turns; they give way to what sounds where they speak; they are silent at
//                     noon; what one sets off in others comes to an end
//     and             the same sound every time and in blocks of any length, 32-bit against 64-bit, mono and six channels, moving
//                     everything without a click, and the ears' place found again after a reset
//     the window      every part seen and taken hold of, a burrow goes where the pointer is and catches on the rings, a click knocks,
//                     a double click puts it back; the same moment gives the same picture; what the words say is so
//
// Written with the plug-in, before its first run in the app. TONKORI_BENTHOS_SHOTS=<folder> keeps pictures of its window.

#include "../src/fx/BenthosPanel.h"
#include "../src/fx/FxProcessors.h"

namespace benthostest
{
    using namespace fxt;
    namespace be = tonkori::fx::benthos; namespace b3 = tonkori::fx::benthos3d; namespace fg = tonkori::fx::figure;
    using milnesiumtest::rate; using milnesiumtest::Song; using milnesiumtest::play; using milnesiumtest::db; using milnesiumtest::rmsOf; using milnesiumtest::peakOf; using sepiatest::noise; using sepiatest::one;
    using Sound = juce::AudioBuffer<double>; using With = std::vector<std::pair<juce::String, float>>;
    inline juce::String bur (int b, const char* what) { return "b" + juce::String (b + 1) + what; }

    /** Only what is heard through the ground, and nobody at home but those named. */
    inline std::unique_ptr<fx::Processor> make (std::initializer_list<int> home = {}, With with = {})
    {
        auto p = fx::create ("fx.benthos"); if (p == nullptr) return p; setP (*p, "own", -60.0f); setP (*p, "ground", -60.0f); setP (*p, "chorus", 0.0f); setP (*p, "turns", 0.0f); setP (*p, "give", 0.0f); setP (*p, "rattle", 0.0f);
        for (int b = 0; b < be::burrows; ++b) setP (*p, bur (b, "on"), 0.0f); for (int b : home) setP (*p, bur (b, "on"), 1.0f); for (auto& [k, v] : with) setP (*p, k, v); return p;
    }
    inline be::State state (fx::Processor& p) { be::State s; fx::benthosStateForTest (p, s); return s; }
    inline double ringOf (fx::Processor& p, int b) { return be::way (p.raw ("sx"), p.raw ("sy"), p.raw ("ex"), p.raw ("ey"), p.raw (b3::Bed::id (b, 0)), p.raw (b3::Bed::id (b, 1))) / be::ring; }
    /** One stroke: 0 a click, 1 a soft one that takes two milliseconds to come, 2 a drum. */
    inline Sound stroke (int kind, double seconds, double at = 0.25, double r = rate, int ch = 2)
    {
        Sound s (ch, (int) (seconds * r)); s.clear(); for (int i = (int) std::llround (at * r); i < s.getNumSamples(); ++i) { const double t = i / r - at; double v = 0; if (kind == 0) v = t < 0.5 / r ? 0.8 : 0.0; else if (kind == 1) v = 0.7 * juce::jmin (1.0, t / 0.002) * std::exp (-t / 0.05) * std::sin (2 * be::pi * 400 * t); else v = 0.8 * std::exp (-t / 0.06) * std::sin (2 * be::pi * (50 * t + 2.7 * (1 - std::exp (-t / 0.018)))); for (int c = 0; c < ch; ++c) s.setSample (c, i, v); } return s;
    }
    inline double firstSound (const Sound& s, double least, double r = rate) { for (int i = 0; i < s.getNumSamples(); ++i) for (int c = 0; c < s.getNumChannels(); ++c) if (std::abs (s.getSample (c, i)) > least) return i / r; return -1; }        // (in the nearer ear)
    /** How much later b says what a says: samples, where the two are most alike. */
    inline int later (const Sound& a, const Sound& b, int from, int to) { double best = -1; int at = -1; const int n = a.getNumSamples(); for (int d = from; d <= to; ++d) { double ab = 0, aa = 1e-12, bb = 1e-12; for (int i = 0; i + d < n; i += 3) { const double x = a.getSample (0, i), y = b.getSample (0, i + d); ab += x * y; aa += x * x; bb += y * y; } const double k = ab / std::sqrt (aa * bb); if (k > best) { best = k; at = d; } } return at; }
    inline bool alike (const Sound& a, const Sound& b) { if (a.getNumSamples() != b.getNumSamples()) return false; for (int c = 0; c < a.getNumChannels(); ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (a.getSample (c, i) != b.getSample (c, i)) return false; return true; }
    /** Everything at once. */
    inline std::unique_ptr<fx::Processor> busy() { auto p = fx::create ("fx.benthos"); for (auto& [k, v] : With { { "ground", -3.0f }, { "voices", 0.0f }, { "chorus", 60.0f }, { "turns", 60.0f }, { "give", 70.0f }, { "unasked", 40.0f }, { "rattle", 50.0f }, { "height", 0.2f } }) setP (*p, k, v); for (int b = 0; b < be::burrows; ++b) setP (*p, bur (b, "on"), 1.0f); return p; }
    inline Sound beat (double seconds, double every = 0.5) { Sound s (2, (int) (seconds * rate)); s.clear(); const auto d = stroke (2, every, 0.0); for (int at = 0; at < s.getNumSamples(); at += (int) (every * rate)) for (int c = 0; c < 2; ++c) s.addFrom (c, at, d, c, 0, juce::jmin (d.getNumSamples(), s.getNumSamples() - at)); return s; }

    inline void sounds()
    {
        const juce::ScopedNoDenormals fast; auto probe = make(); if (probe == nullptr) { check (false, "Benthos: in the catalogue (fx.benthos)"); return; }
        // ===== nothing asked, nothing done
        { auto p = busy(); setP (*p, "ground", -60.0f); setP (*p, "voices", -60.0f); const auto in = noise (2.0, -12.0); check (alike (play (*p, in), in) && p->getLatencySamples() == 0, "Benthos: with the ground and the rumbles off, what leaves is what came in, to the bit and at once"); }
        // ===== when
        {
            juce::StringArray bad; double worst = 0; const double ring = 60.0 / 120.0 / 4.0; Song song;
            for (int kind = 0; kind < 3; ++kind) for (int b : { 0, 1, 2, 3, 4, 5 }) { auto p = make ({ b }, { { "count", 1.0f }, { "voices", 0.0f }, { "time", 3.0f } }); const double want = 0.25 + ringOf (*p, b) * ring; const auto out = play (*p, stroke (kind, 2.2), {}, 256, &song); const double heard = firstSound (out, 2.0e-6) - want; worst = juce::jmax (worst, std::abs (heard)); if (heard < -0.0020 || heard > 0.0035) bad.add ("burrow " + juce::String (b + 1) + (kind == 0 ? ", a click: " : kind == 1 ? ", a soft stroke: " : ", a drum: ") + juce::String (heard * 1000.0, 2) + " ms"); }
            check (bad.isEmpty(), "Benthos: in the song's time each of six burrows answers on its own sixteenth, for a click, a soft stroke and a drum: its first sound is never more than 2 ms before it or 3.5 ms after (at most " + juce::String (worst * 1000.0, 2) + " ms off)" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
            auto lag = [&song] (double r, int time) { auto a = make ({ 0 }, { { "count", 1.0f }, { "time", (float) time } }), b = make ({ 3 }, { { "count", 1.0f }, { "time", (float) time } }); for (auto* p : { a.get(), b.get() }) for (auto& [k, v] : With { { "b4v", 0.0f }, { "b1v", 0.0f } }) setP (*p, k, v); for (auto* p : { a.get(), b.get() }) setP (*p, "apart", 0.0f); const double rings = ringOf (*b, 3) - ringOf (*a, 0), want = rings * be::secondsToRing (time, song.bpm) * r; const auto x = play (*a, stroke (0, 2.6, 0.1, r), {}, 256, &song, r), y = play (*b, stroke (0, 2.6, 0.1, r), {}, 256, &song, r); return std::abs (later (x, y, (int) want - 400, (int) want + 400) - want) / r; };
            double far = 0; for (double r : { 44100.0, 48000.0, 96000.0 }) far = juce::jmax (far, lag (r, 3)); far = juce::jmax (far, lag (rate, 4)); song.bpm = 93.0; far = juce::jmax (far, lag (rate, 5)); song.bpm = 120.0;
            check (far < 0.0006, "Benthos: four rings further is four sixteenths later, at 44.1, 48 and 96 kHz; so in triplets, and in eighths at another tempo (at most " + juce::String (far * 1000.0, 3) + " ms off: two burrows never speak quite alike)");
        }
        // ===== the ground itself
        {
            const auto mud = be::Soil::of (0.0), sand = be::Soil::of (0.5), rock = be::Soil::of (1.0); bool rises = true; for (double f = 20; f < 300; f *= 1.3) rises = rises && mud.group (f) > mud.group (f * 1.3) && mud.phase (f) > mud.group (f) && mud.left (5, f) > mud.left (5, f * 1.3) && mud.left (2, f) > mud.left (6, f);
            double up, side, up2, side2, up3, side3; const double wave = sand.phase (60) / 60; sand.at (0, 60, up, side); sand.at (-0.10 * wave, 60, up2, side2); sand.at (-0.25 * wave, 60, up3, side3);
            check (rises && mud.group (60) < 20 && rock.group (60) > 350 && up > 0.99 && side > 0.5 && side2 > 0 && side3 < 0 && up3 > 0, "Benthos: low sounds run faster and further than high ones, mud carries at " + one (mud.group (60)) + " m/s and rock at " + one (rock.group (60)) + "; a quarter of a wavelength down, to and fro have changed places and up and down have not");
            // its own sound: a click through soft ground is a sweep, the low first
            auto p = make ({}, { { "ground", 0.0f }, { "voices", -60.0f }, { "time", 0.0f }, { "soil", 20.0f }, { "sx", -5.0f }, { "ex", 5.0f }, { "sy", 0.0f }, { "ey", 0.0f } }); const auto out = play (*p, stroke (0, 2.5)); auto when = [&out] (double hz) { double best = 0, at = 0; for (double t = 0.3; t < 1.8; t += 0.01) { const double v = milnesiumtest::tone (out, 0, t, t + 0.08, hz); if (v > best) { best = v; at = t + 0.04 - 0.25; } } return at; }; const auto s = be::Soil::of (0.2); const double low = when (30), high = when (110); check (low < high - 0.02 && std::abs (low - 10.0 / s.group (30)) < 0.06 && std::abs (high - 10.0 / s.group (110)) < 0.06, "Benthos: a click ten metres away in soft ground comes as a sweep, 30 Hz after " + juce::String (juce::roundToInt (low * 1000)) + " ms and 110 Hz after " + juce::String (juce::roundToInt (high * 1000)) + " (the ground's own speeds: " + juce::String (juce::roundToInt (10000.0 / s.group (30))) + " and " + juce::String (juce::roundToInt (10000.0 / s.group (110))) + ")");
        }
        // ===== a rumble
        {
            juce::StringArray bad; for (double hz : { 40.0, 55.0, 110.0 }) for (float semis : { 0.0f, 12.0f }) { auto p = make ({ 0 }, { { "count", 1.0f }, { "pitch", (float) hz }, { "b1v", semis }, { "fall", 0.0f }, { "length", 1200.0f }, { "voices", 0.0f } }); const auto out = play (*p, stroke (0, 3.5)); const double want = hz * std::exp2 (semis / 12.0), off = milnesiumtest::centsOff (out, 0, 0.9, 1.5, want, 60.0); if (std::abs (off) > 12.0) bad.add (one (want) + " Hz: " + one (off) + " cents"); }
            check (bad.isEmpty(), "Benthos: each speaks at its own pitch, within 12 cents (it quavers, as a muscle does)" + (bad.isEmpty() ? juce::String() : ": not at " + bad.joinIntoString ("; ")));
            auto p = make ({ 0 }, { { "count", 2.0f }, { "voices", 0.0f }, { "fall", 0.0f }, { "length", 200.0f }, { "gaps", 6.0f }, { "time", 3.0f } }); Song song; const auto out = play (*p, stroke (0, 3.0), {}, 256, &song); const double at = 0.25 + ringOf (*p, 0) * 0.125, first = peakOf (out, 0, at, at + 0.45), second = peakOf (out, 0, at + 0.5, at + 0.95), ratio = db (first / second);
            auto lasts = [&out] (double from) { double a = -1, z = -1; const double top = peakOf (out, 0, from, from + 0.45); for (double t = from; t < from + 0.46; t += 0.001) if (peakOf (out, 0, t, t + 0.018) > 0.05 * top) { if (a < 0) a = t; z = t; } return z - a; }; const double more = lasts (at) - lasts (at + 0.5);
            check (std::abs (ratio - 5.1) < 0.4 && more > 0.04 && more < 0.16, "Benthos: the first of a group is louder than the next by " + juce::String (ratio, 2) + " dB (5.1 in the animal) and longer by " + juce::String (juce::roundToInt (more * 1000)) + " ms (92 in the animal)");
        }
        // ===== the colony
        {
            auto overlap = [] (float turns) { be::Engine e; be::Controls c; juce::Random r (4); for (size_t b = 0; b < be::burrows; ++b) { c.home[b] = true; c.x[b] = 10.0 * r.nextDouble() - 5.0; c.y[b] = 8.0 * r.nextDouble() - 4.0; c.voice[b] = (double) b; } c.turns = turns; c.chorus = 0.5; c.own = 0; c.ground = 0; c.giveWay = 0; e.set (c); e.prepare (rate, 2);
                std::vector<std::pair<double, double>> says; auto in = beat (20.0, 1.1); for (int i = 0; i + 256 <= in.getNumSamples(); i += 256) { double* io[2] { in.getWritePointer (0, i), in.getWritePointer (1, i) }; e.saids = 0; e.process (io, 2, 256); for (int k = 0; k < e.saids; ++k) if (e.said[(size_t) k].who >= 0) says.push_back ({ e.said[(size_t) k].at / rate + (double) e.said[(size_t) k].who * 1000.0, e.said[(size_t) k].lasts }); }
                int over = 0; for (auto& a : says) for (auto& b : says) { const double wa = std::floor (a.first / 1000.0), wb = std::floor (b.first / 1000.0), ta = a.first - wa * 1000, tb = b.first - wb * 1000; if (wa < wb && ta < tb + b.second && tb < ta + a.second) ++over; } return std::pair { over, (int) says.size() }; };
            const auto all = overlap (0.0f), none = overlap (1.0f); check (none.first == 0 && all.first > 20 && none.second > 40, "Benthos: when they take turns no two speak at once (" + juce::String (none.second) + " rumbles in twenty seconds); when they do not, they do (" + juce::String (all.first) + " times in " + juce::String (all.second) + ")");
        }
        {
            auto loud = [] (float give, bool full) { auto p = make ({ 0 }, { { "count", 1.0f }, { "give", give }, { "voices", 0.0f }, { "pitch", 55.0f }, { "fall", 0.0f }, { "length", 400.0f }, { "own", -60.0f } }); auto in = stroke (0, 2.5, 1.2); if (full) for (int i = 0; i < in.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) in.addSample (c, i, 0.25 * juce::jmin (1.0, i / (0.5 * rate)) * std::sin (2 * be::pi * 55.0 * i / rate)); setP (*p, "shake", full ? 0.0f : 0.0f); const auto out = play (*p, in); return peakOf (out, 0, 1.3, 2.5); };
            const double free = loud (100.0f, false), stays = loud (0.0f, true), yields = loud (100.0f, true); check (db (yields / stays) < -12.0 && std::abs (db (free / loud (0.0f, false))) < 0.5, "Benthos: where a bass holds their note they give way, by " + one (-db (yields / stays)) + " dB; where nothing does, they do not");
        }
        {
            auto groups = [] (float hour) { auto p = busy(); setP (*p, "hour", hour); setP (*p, "chorus", 40.0f); play (*p, beat (16.0, 0.8)); const auto s = state (*p); int n = 0; for (int g : s.groups) n += g; return n; }; const int dawn = groups (7.5f), noon = groups (13.0f), dusk = groups (18.25f), night = groups (1.0f); check (noon <= 2 && dusk > 25 && dawn > 20 && night > noon && night < dusk / 3, "Benthos: the colony is loud at dawn and dusk, sparse at night and silent at noon (" + juce::String (dawn) + ", " + juce::String (dusk) + ", " + juce::String (night) + " and " + juce::String (noon) + " groups in sixteen seconds)");
            auto p = busy(); for (auto& [k, v] : With { { "chorus", 100.0f }, { "unasked", 0.0f }, { "turns", 100.0f }, { "ground", -60.0f }, { "own", 0.0f } }) setP (*p, k, v); const auto out = play (*p, stroke (0, 60.0)); const auto s = state (*p); int n = 0; for (int g : s.groups) n += g; const double end = [&out] { for (int i = out.getNumSamples(); --i >= 0;) if (out.getSample (0, i) != 0.0 || out.getSample (1, i) != 0.0) return i / rate; return 0.0; }(); check (n > 9 && end < 55.0, "Benthos: at a full chorus one knock sets off " + juce::String (n) + " groups, and after " + one (end) + " s there is silence, to the bit");
        }
        // ===== the same each time, whatever the blocks
        {
            const auto in = beat (5.0, 0.37); auto p = busy(); Song song; const auto a = play (*p, in, {}, 256, &song), b = play (*p, in, {}, 256, &song); p->reset(); auto q = busy(); const auto c = play (*q, in, {}, 64, &song), d = play (*busy(), in, {}, 1000, &song), e = play (*busy(), in, {}, 77, &song); check (alike (a, b) && alike (a, c) && alike (a, d) && alike (a, e), "Benthos: the same sound every time, and in blocks of 64, 77, 256 and 1000, to the bit" + juce::String (alike (a, b) ? "" : " (not again)") + (alike (a, c) ? "" : " (not in 64)") + (alike (a, d) ? "" : " (not in 1000)") + (alike (a, e) ? "" : " (not in 77)"));
            check (peakOf (a, 0, 0, 5) < 2.5 && rmsOf (a, 0, 1, 5) > 0.02, "Benthos: and it is as loud as one would think (peak " + juce::String (peakOf (a, 0, 0, 5), 2) + ")");
        }
        {
            auto p = busy(); p->setProcessingPrecision (juce::AudioProcessor::singlePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); const auto in = beat (3.0, 0.37); Sound wide (2, in.getNumSamples()); juce::MidiBuffer midi; for (int i = 0; i + 256 <= in.getNumSamples(); i += 256) { juce::AudioBuffer<float> io (2, 256); for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) io.setSample (c, k, (float) in.getSample (c, i + k)); p->processBlock (io, midi); for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) wide.setSample (c, i + k, io.getSample (c, k)); }
            const auto a = play (*busy(), in); double off = 0; for (int i = 0; i < in.getNumSamples() - 256; ++i) off = juce::jmax (off, std::abs (a.getSample (0, i) - wide.getSample (0, i))); check (off < 2.0e-6, "Benthos: 32-bit and 64-bit sessions hear the same, within " + juce::String (db (off), 0) + " dB");
            auto m = busy(); Sound mono (1, in.getNumSamples()); mono.copyFrom (0, 0, in, 0, 0, in.getNumSamples()); const auto o1 = play (*m, mono); bool fine = true; for (int i = 0; i < o1.getNumSamples(); ++i) fine = fine && std::isfinite (o1.getSample (0, i)); check (fine && rmsOf (o1, 0, 1, 3) > 0.01, "Benthos: in mono too");
        }
        // ===== everything moved while it plays
        {
            const auto in = [] { Sound s (2, (int) (6 * rate)); for (int i = 0; i < s.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) s.setSample (c, i, 0.25 * std::sin (2 * be::pi * 60.0 * i / rate) * juce::jmin (1.0, i / 4800.0)); return s; }(); auto sharp = [] (const Sound& s, double from, double to) { double most = 0; for (int i = (int) (from * rate) + 2; i < (int) (to * rate); ++i) most = juce::jmax (most, std::abs (s.getSample (0, i) - 2 * s.getSample (0, i - 1) + s.getSample (0, i - 2))); return most; };
            auto p = make ({}, { { "ground", 0.0f } }); const auto still = play (*p, in); std::vector<std::pair<double, std::function<void()>>> acts; int k = 0; for (double t = 2.0; t < 5.5; t += 0.02, ++k) acts.push_back ({ t, [&p = *p, k] { setP (p, "ex", (float) (4.5 * std::sin (k * 0.11))); setP (p, "sy", (float) (3.5 * std::cos (k * 0.07))); setP (p, "height", (float) (1.2 * std::sin (k * 0.05))); setP (p, "soil", 45.0f + 30.0f * (float) std::sin (k * 0.03)); } }); const auto moved = play (*p, in, acts); const double a = sharp (still, 1.5, 5.8), b = sharp (moved, 1.5, 5.8); check (b < 6.0 * a + 1.0e-4, "Benthos: the weight, the ears and the soil are moved while a tone goes through the ground, without a click (" + juce::String (b / juce::jmax (1e-12, a), 1) + " times its own bend)");
        }
        // ===== what it says of itself
        {
            juce::Random r (9); int off = 0; double moved = 0; for (int k = 0; k < 400; ++k) { const double sx = k < 200 ? -0.9 : 8 * r.nextDouble() - 4, sy = k < 200 ? 0.5 : 6 * r.nextDouble() - 3; double x = 12 * r.nextDouble() - 6, y = 9 * r.nextDouble() - 4.5; const double x0 = x, y0 = y; const bool on = be::toNearestRing (sx, sy, 0.9, -0.5, x, y); const double rings = be::way (sx, sy, 0.9, -0.5, x, y) / be::ring; if (! on || std::abs (rings - std::round (rings)) > 1.0e-5 || std::abs (x) > 6.0 || std::abs (y) > 4.5) ++off; moved = juce::jmax (moved, std::hypot (x - x0, y - y0)); } check (off == 0, "Benthos: from wherever it is let go, a burrow finds a ring near by, inside the bed (400 of 400; at most " + juce::String (moved, 2) + " m away)" + (off > 0 ? ": " + juce::String (off) + " do not" : juce::String()));
            check (be::inNotes (6, 3) == "3/8" && be::inNotes (3, 3) == "3/16" && be::inNotes (16, 3) == "1" && be::inNotes (5, 4) == "5 x 1/8 T" && be::inNotes (3, 4) == "1/4" && be::inNotes (4.5, 3).rfind ("about", 0) == 0 && be::inNotes (4, 0).empty(), "Benthos: how long a note is, in words");
            auto p = fx::create ("fx.benthos"); int onRing = 0; for (int b = 0; b < be::burrows; ++b) if (std::abs (ringOf (*p, b) - std::round (ringOf (*p, b))) < 0.001) ++onRing; auto* hour = p->apvts.getParameter ("hour"); check (onRing == 9 && std::abs (hour->getValueForText ("6:30") - 6.5f / 24.0f) < 1.0e-4f && hour->getText (18.25f / 24.0f, 20) == "18:15" && std::abs (hour->getValueForText ("18") - 0.75f) < 1.0e-4f, "Benthos: it begins with every burrow on a ring (" + juce::String (onRing) + "), and an hour is read and written as one (" + hour->getText (18.25f / 24.0f, 20) + ")");
        }
    }

    struct Window
    {
        std::unique_ptr<fx::Processor> p; std::unique_ptr<juce::AudioProcessorEditor> ed; fg::FigureStage* stage = nullptr;
        static b3::Panel* panelIn (juce::Component& c) { if (auto* q = dynamic_cast<b3::Panel*> (&c)) return q; for (auto* k : c.getChildren()) if (auto* q = panelIn (*k)) return q; return nullptr; }
        Window() : p (fx::create ("fx.benthos")) { p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->setRateAndBufferSizeDetails (rate, 256); p->prepareToPlay (rate, 256); ed.reset (p->createEditorAndMakeActive()); ed->setTopLeftPosition (10, 10); ed->addToDesktop (0); ed->setVisible (true); if (auto* q = panelIn (*ed)) stage = &q->stage; }
        ~Window() { close(); }
        void close() { if (ed != nullptr) { p->editorBeingDeleted (ed.get()); ed = nullptr; } stage = nullptr; }
        static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
        /** Waits for what the window does in its own time (a button greys at its next look at the controls), not for a time in which
            it usually has: on a busy build Mac one picture can take all of that. */
        template <typename F> static bool until (F&& so, int atMost = 5000) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) atMost; pump (20); while (! so() && juce::Time::getMillisecondCounter() < end) pump (20); return so(); }
        bool drawn (int atMost = 90000) { const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) atMost; pump (120); while (! stage->finished() && juce::Time::getMillisecondCounter() < until) pump (40); pump (80); return stage->finished(); }
        void hear (const Sound& in, int blocks, int from = 0) { Sound io (2, 256); juce::MidiBuffer midi; for (int k = 0; k < blocks; ++k) { for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, ((from + k) * 256) % (in.getNumSamples() - 256), 256); p->processBlock (io, midi); } }
    };

    inline void windows()
    {
        auto proc = fx::create ("fx.benthos"); if (proc == nullptr) return; using figuretest::at; using figuretest::Grip; fg::FigureStage::resting() = false; tonkori::ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf);
        // ===== the picture by itself
        {
            auto draw = [&proc] (b3::Live& l, std::vector<std::uint8_t>* parts, std::vector<float>* state) { b3::Bed bed (l); fg::Live w; fg::FigureStage::asks (w, *proc); w.dt = 0.04f; for (int k = 0; k < 40; ++k) { l.clock = 0.04 * k; bed.move (w); } fg::Look look; look.back = { 0.02f, 0.02f, 0.02f }; look.ground = { 0.026f, 0.026f, 0.026f }; fg::Painter q; q.begin (bed.scene, bed.scene.view, 784, 280, look); q.pass(); q.pass(); q.compose (true); if (parts != nullptr) *parts = q.parts; if (state != nullptr) *state = bed.state; return q.out; };
            b3::Live a, b; for (auto* l : { &a, &b }) { l->unit = 0.125f; l->mark (1.1, -1, 0.1f, 1.0f); l->mark (1.3, 2, 0.3f, 0.8f); } std::vector<std::uint8_t> parts; std::vector<float> moving, resting; const auto x = draw (a, &parts, &moving), y = draw (b, nullptr, nullptr); b3::Live none; none.unit = 0.125f; draw (none, nullptr, &resting); std::array<int, 256> seen {}; for (auto k : parts) ++seen[k]; b3::Bed bed (none); juce::StringArray unseen; for (auto& h : bed.handles) if (seen[(size_t) h.part] < 12) unseen.add (juce::String (h.name) + " (" + juce::String (seen[(size_t) h.part]) + ")"); for (auto& h : bed.handles) if (proc->apvts.getParameter (h.param) == nullptr || (h.across != nullptr && proc->apvts.getParameter (h.across) == nullptr)) unseen.add (juce::String (h.name) + " has no control");
            check (x == y && unseen.isEmpty() && figuretest::apart (moving, resting) > 0.01f, "Benthos's sea bed: the same moment gives the same picture, a hit and a rumble move it, and each of its " + juce::String ((int) bed.handles.size()) + " parts can be seen and taken hold of" + (unseen.isEmpty() ? juce::String() : ": not " + unseen.joinIntoString (", ")));
        }
        // ===== in the window, by hand
        {
            Window w; const bool there = w.stage != nullptr && w.drawn(); check (there, "Benthos's window shows the sea bed, drawn to its end (" + juce::String (w.stage != nullptr ? w.stage->framesDrawn() : 0) + " pictures)"); if (w.stage == nullptr) return; auto& s = *w.stage; auto& p = *w.p;
            const int was = s.framesDrawn(); Window::pump (600); check (s.framesDrawn() - was <= 1, "Benthos's window: in silence it is not drawn again (" + juce::String (s.framesDrawn() - was) + ")");
            auto value = [&p] (const char* id) { return p.raw (id); }; juce::StringArray wrong; double furthest = 0; fg::Live where; fg::FigureStage::asks (where, p);
            for (int b = 0; b < be::burrows; ++b)
            {
                const int part = b3::Bed::cast0 + b; const auto from = s.placeOf (part); if (from.x < 0) { wrong.add ("burrow " + juce::String (b + 1) + " not seen"); continue; } const char *idx = b3::Bed::id (b, 0), *idy = b3::Bed::id (b, 1); auto *qx = p.apvts.getParameter (idx), *qy = p.apvts.getParameter (idy); const float x0 = value (idx), y0 = value (idy); Grip gx (*qx), gy (*qy);
                const auto to = from + (juce::Point<float> ((float) s.getWidth() * 0.5f, (float) s.getHeight() * 0.45f) - from) * 0.33f;          /* (a third of the way to the middle) */ s.mouseMove (at (s, from, from, false)); s.mouseDown (at (s, from, from, false)); s.mouseDrag (at (s, to, from, true)); s.mouseUp (at (s, to, from, true)); const double rings = ringOf (p, b), off = std::abs (rings - std::round (rings)); furthest = juce::jmax (furthest, off);
                if (std::hypot (value (idx) - x0, value (idy) - y0) < 0.5f) wrong.add ("burrow " + juce::String (b + 1) + " stays"); if (std::abs (value (idx) - x0) > 0.4f && ((value (idx) - x0) > 0) != (to.x > from.x)) wrong.add ("burrow " + juce::String (b + 1) + " goes the other way"); if (gx.began != 1 || gx.ended != 1 || gy.began != 1 || gy.ended != 1) wrong.add ("burrow " + juce::String (b + 1) + ": " + juce::String (gx.began) + " began, " + juce::String (gx.ended) + " ended");
                s.mouseDoubleClick (at (s, from, from, false, 2)); if (std::abs (value (idx) - x0) > 0.001f || std::abs (value (idy) - y0) > 0.001f) wrong.add ("burrow " + juce::String (b + 1) + " does not go back"); Window::pump (30);
            }
            check (wrong.isEmpty(), "Benthos's window: a burrow goes with the hand, across and back at once, each in one gesture, and a double click puts it where it was" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
            check (furthest < 0.001, "Benthos's window: in the song's time it goes from ring to ring (at most " + juce::String (furthest, 3) + " of a ring off)");
            // without the rings, the mouth goes exactly as far as the pointer
            {
                setP (p, "time", 0.0f); Window::pump (60); const int part = b3::Bed::cast0 + 3; const auto from = s.placeOf (part); const auto mouthAt = [&] { fg::View v = b3::Bed (static_cast<b3::Live&> (*std::make_unique<b3::Live>())).scene.view; const fg::Camera c (v, s.getWidth(), s.getHeight() - fg::FigureStage::words); const fg::V3 m { value ("b4x") * b3::Bed::S, 0, -value ("b4y") * b3::Bed::S }, d = m - c.eye; const float away = fg::dot (d, c.forward); return juce::Point<float> (c.midX + c.scale * fg::dot (d, c.right) / away, c.midY - c.scale * fg::dot (d, c.upward) / away); };
                const auto a = mouthAt(); const auto to = from.translated (-90.0f, 20.0f); s.mouseMove (at (s, from, from, false)); s.mouseDown (at (s, from, from, false)); s.mouseDrag (at (s, to, from, true)); s.mouseUp (at (s, to, from, true)); const auto b = mouthAt(); const float off = (b - a).getDistanceFrom (to - from); check (off < 14.0f, "Benthos's window: and without them it goes as far as the pointer does (" + juce::String (off, 1) + " points from it in 92)"); s.mouseDoubleClick (at (s, from, from, false, 2)); setP (p, "time", 3.0f); Window::pump (60);
            }
            // the weight is moved, and nobody is on a ring; then they are put on them
            {
                setP (p, "sx", -2.3f); setP (p, "sy", 1.7f); int off = 0, on = 0; for (int b = 0; b < be::burrows; ++b) if (const double r = ringOf (p, b); std::abs (r - std::round (r)) > 0.01) ++off; Window::pump (60); auto* button = dynamic_cast<juce::TextButton*> (w.ed->findChildWithID ("fx.benthos.rings")); if (button == nullptr) if (auto* panel = Window::panelIn (*w.ed)) button = dynamic_cast<juce::TextButton*> (panel->steps.findChildWithID ("fx.benthos.rings"));
                const bool could = button != nullptr && Window::until ([button] { return button->isEnabled(); }); if (could) { button->onClick(); juce::MessageManager::callAsync ([] { juce::Thread::sleep (200); }); /* (a long picture, as on a busy Mac) */ } const bool greyed = could && Window::until ([button] { return ! button->isEnabled(); }); for (int b = 0; b < be::burrows; ++b) if (const double r = ringOf (p, b); std::abs (r - std::round (r)) < 0.001) ++on; check (could && off > 6 && on == be::burrows && greyed, "Benthos's window: moving the weight takes " + juce::String (off) + " of the nine off their rings, and To the rings puts all nine back on one (" + juce::String (on) + ") and is then greyed" + (greyed ? "" : ": it is not")); setP (p, "sx", -0.9f); setP (p, "sy", 0.4359f); for (int b = 0; b < be::burrows; ++b) for (int k = 0; k < 2; ++k) { auto* q = p.apvts.getParameter (b3::Bed::id (b, k)); q->setValueNotifyingHost (q->getDefaultValue()); } Window::pump (60);
            }
            // a click knocks there
            {
                w.drawn(); setP (p, "chorus", 0.0f); Sound quiet (2, 48000); quiet.clear(); const auto before = state (p); const int part = b3::Bed::cast0 + 2; const auto on = s.placeOf (part); s.mouseMove (at (s, on, on, false)); s.mouseDown (at (s, on, on, false)); s.mouseUp (at (s, on, on, false)); w.hear (quiet, 200); const auto after = state (p); int others = 0; for (size_t b = 0; b < be::burrows; ++b) if (b != 2) others += after.groups[b] - before.groups[b]; check (after.groups[2] == before.groups[2] + 1 && others == 0, "Benthos's window: a click on a burrow knocks there, and it answers, once (" + juce::String (after.groups[2] - before.groups[2]) + "; the others " + juce::String (others) + ")");
            }
            // the other parts
            {
                wrong.clear(); for (auto& h : s.handlesNow()) { if (h.part >= b3::Bed::cast0) continue; w.drawn(); const auto from = s.placeOf (h.part); if (from.x < 0) { wrong.add (juce::String (h.name) + " not seen"); continue; } auto* q = p.apvts.getParameter (h.param); const float v0 = q->getValue(); const auto to = from.translated (h.part == b3::Bed::lamp ? -60.0f : 30.0f, -22.0f); s.mouseMove (at (s, from, from, false)); s.mouseDown (at (s, from, from, false)); s.mouseDrag (at (s, to, from, true)); s.mouseUp (at (s, to, from, true)); if (std::abs (q->getValue() - v0) < 0.01f) wrong.add (juce::String (h.name) + " does not move"); s.mouseDoubleClick (at (s, from, from, false, 2)); if (std::abs (q->getValue() - q->getDefaultValue()) > 0.001f) wrong.add (juce::String (h.name) + " does not go back"); } check (wrong.isEmpty(), "Benthos's window: the weight, the ears and the hour are moved by hand too" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
            }
            // shut at once
            { std::thread band ([&w] { const auto in = beat (2.0); for (int k = 0; k < 20; ++k) { w.hear (in, 20, k * 20); juce::Thread::sleep (30); } }); Window::pump (300); band.join(); s.setSize (s.getWidth() + 1, s.getHeight()); Window::pump (40); const auto t0 = juce::Time::getMillisecondCounterHiRes(); w.close(); const double took = juce::Time::getMillisecondCounterHiRes() - t0; check (took < 1500, "Benthos's window shuts at once, in the middle of a picture (" + juce::String (juce::roundToInt (took)) + " ms)"); }
        }
        // ===== pictures of it, when asked for
        if (const auto folder = juce::SystemStats::getEnvironmentVariable ("TONKORI_BENTHOS_SHOTS", {}); folder.isNotEmpty())
            for (const char* scheme : { "Ink", "Paper" })
            {
                if (auto* pal = tonkori::ui::findPalette (scheme)) tonkori::ui::applyPalette (*pal); laf.refreshColours(); Window w; w.drawn(); const auto in = beat (2.0); w.hear (in, 176); std::atomic<bool> stop { false }; std::thread band ([&] { int k = 176; while (! stop) { w.hear (in, 1, k++); juce::Thread::sleep (5); } }); Window::pump (1500);
                const auto shot = w.ed->createComponentSnapshot (w.ed->getLocalBounds(), true, 1.4f); stop = true; band.join(); juce::File f = juce::File (folder).getChildFile ("benthos-" + juce::String (scheme).toLowerCase() + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (shot, o);
            }
        if (auto* pal = tonkori::ui::findPalette ("Ink")) tonkori::ui::applyPalette (*pal); fg::FigureStage::resting() = true; juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }
    inline void tests() { sounds(); windows(); }
}
