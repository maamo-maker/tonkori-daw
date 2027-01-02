// Included by EngineSelfTest.cpp, after ChelysTests.inc, whose ways of measuring it uses. Group 287: Donax, the woodwinds (docs/DONAX.md).
// Measured on what comes out, with the small sets that are in the app:
// - each of the nine plays its notes in tune, from the sample they are given at, as loud as the wheel says and brighter for it;
// - a clarinet's tube is closed at one end, and it is heard; the four that no recording stands for are longer tubes of those that are;
// - a slur is one breath, a line one note at a time, a chord a player for each note; a tongue flutters and repeats as fast as it is told to;
// - the host's block size changes nothing, all of it is 64-bit and nothing is allocated; nothing hangs, and rest is silence to the bit;
// - the keys, the wheel, the breath and the pedal; the picture pressed; the recordings fetched, checked, taken up, let go of;
// - and in the engine: an export, with an instrument changed just before it, is whole.

#include "../src/fx/Donax.h"

namespace donaxtest
{
    namespace fx = tonkori::fx;
    namespace ch = tonkori::winds;
    namespace net = tonkori::net;
    using namespace chelystest;
    enum { piccolo, flute, altoFlute, oboe, corAnglais, clarinet, bassClarinet, bassoon, contrabassoon };

    inline fx::Donax& it (fx::Processor& p) { return dynamic_cast<fx::Donax&> (p); }
    inline std::unique_ptr<fx::Processor> make (int kind) { auto p = fx::create ("inst.donax"); set (*p, "instrument", (float) kind); return p; }
    /** Everything that is left to chance, still. */
    inline void plain (fx::Processor& p) { for (auto* id : { "vib", "inton", "human", "phrase", "breath", "reverb" }) set (p, id, 0); set (p, "dynFrom", 1); }
    inline double harmonic (const std::vector<double>& x, double hz, int h, int from = 36000, int len = 32768) { return db (std::abs (quintiletest::component (x, hz * h, from, len))); }
    inline double hzOf (int key) { return 440.0 * std::exp2 ((key - 69) / 12.0); }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto folder = root.getChildFile ("donax-recordings"); folder.deleteRecursively(); ch::setLibraryFolderForTest (folder);

        // ===== what it is, and its silence
        {
            auto p = fx::create ("inst.donax"); juce::PluginDescription d; p->fillInPluginDescription (d); const auto x = run (*p, 48000, {});
            check (d.isInstrument && d.category == "Winds & Brass" && p->acceptsMidi() && p->processesInDouble() && p->getLatencySamples() == 0 && peak (x, 0, 48000) == 0.0 && ! it (*p).playsFull(),
                   "Donax: an instrument among Winds & Brass, 64-bit, no delay, silent to the bit until it is played, with the recordings that come with the app");
            namespace pl = tonkori::plugins; auto sorted = [] (const char* name) { return pl::inferCategory (name, "Instrument", true); };
            check (pl::instrumentCategories().contains ("Winds & Brass") && sorted ("Solo Bassoon") == "Winds & Brass" && sorted ("Bass Clarinet") == "Winds & Brass" && sorted ("Chamber Brass") == "Winds & Brass" && sorted ("Upright Bass") == "Guitar & Strings", "Donax: the library has a place for winds and brass, and puts a bassoon there and not with the basses");
        }

        // ===== the small sets: put back together to the byte; a bank that is not whole is refused, whatever is wrong with it
        {
            bool all = true; int refused = 0, tried = 0; juce::Random r (287);
            for (int k = 0; k < ch::bores; ++k) { const auto b = ch::smallBank ((ch::Bore) k); all = all && b != nullptr && b->bore == k && b->small && b->notes >= 30; }
            int bytes = 0; const char* data = nullptr; for (int i = 0; i < TonkoriDonax::namedResourceListSize; ++i) if (juce::String (TonkoriDonax::originalFilenames[i]) == "clarinet-small.donax") data = TonkoriDonax::getNamedResource (TonkoriDonax::namedResourceList[i], bytes);
            juce::String why; std::vector<std::uint8_t> whole; if (data != nullptr) { juce::MemoryInputStream in (data, (size_t) bytes, false); whole = tonkori::chelys::unpack (in, why); }
            for (int t = 0; t < 400 && ! whole.empty(); ++t)
            {
                auto bad = whole; const int hits = 1 + r.nextInt (4); for (int h = 0; h < hits; ++h) bad[(size_t) r.nextInt (2400)] = (std::uint8_t) r.nextInt (256);
                if (r.nextInt (5) == 0) bad.resize ((size_t) r.nextInt ((int) bad.size())); std::string w; ++tried; refused += ch::Bank::read (std::move (bad), w) == nullptr;
            }
            std::string w; const auto other = tonkori::chelys::Bank::read (std::vector<std::uint8_t> (whole), w) == nullptr;       // (a clarinet is no string)
            check (all && whole.size() > 1000000 && why.isEmpty() && tried == 400 && refused > 100 && other, "Donax: the four small sets are whole; of " + juce::String (tried) + " damaged ones " + juce::String (refused) + " are refused and none is read past its end; the strings do not take a clarinet's for theirs" + (why.isEmpty() ? juce::String() : " (" + why + ")"));
        }

        // ===== in tune: five notes of each, from its lowest to its highest; the tuning, the transposition and the wheel
        {
            juce::StringArray wrong; double worst = 0.0;
            for (int k = 0; k < ch::numInstruments; ++k) for (int n = 0; n < 5; ++n)
            {
                const auto& w = ch::instrumentAt (k); const int key = w.lowest + 1 + n * (w.highest - w.lowest - 2) / 4; auto p = make (k); plain (*p); set (*p, "art", ch::longNotes);
                const auto x = run (*p, 72000, { on (0, key) }); const double c = cents (x[0], hzOf (key), 30000, 32768); worst = std::max (worst, std::abs (c)); if (std::abs (c) > 2.0) wrong.add (juce::String (w.name) + " " + juce::String (key) + ": " + one (c));
            }
            auto moved = [&] (const char* id, float v, int wheel) { auto p = make (clarinet); plain (*p); set (*p, "art", ch::longNotes); if (id != nullptr) set (*p, id, v); return run (*p, 72000, { { 0, M::pitchWheel (1, wheel) }, on (1, 69) }); };
            const double t = cents (moved ("tune", 30.0f, 8192)[0], 440.0, 30000, 32768), u = cents (moved ("transp", 5.0f, 8192)[0], hzOf (74), 30000, 32768), w = cents (moved ("bendRange", 3.0f, 16383)[0], hzOf (72), 30000, 32768);
            check (wrong.isEmpty() && std::abs (t - 30.0) < 2.0 && std::abs (u) < 2.0 && std::abs (w) < 2.0, "Donax: forty-five notes of the nine are in tune (within " + one (worst) + " cents); Tuning, Transpose and the wheel move it by what they say (" + one (t) + ", " + one (u) + ", " + one (w) + ")" + nomostest::list (wrong));
        }

        // ===== the tubes: a clarinet, closed at one end, has hardly any second harmonic low down, and an oboe's cone has one; the longer tubes sound as the one they are made from does at that fingering
        {
            auto held = [&] (int kind, int key) { auto p = make (kind); plain (*p); set (*p, "art", ch::longNotes); return run (*p, 72000, { on (0, key) })[0]; };
            auto second = [&] (int kind, int key) { const auto x = held (kind, key); return harmonic (x, hzOf (key), 2) - std::max (harmonic (x, hzOf (key), 1), harmonic (x, hzOf (key), 3)); };
            const double c = second (clarinet, 55), b = second (bassClarinet, 43), o = second (oboe, 64), f = second (bassoon, 43);
            check (c < -18.0 && b < -18.0 && o > -10.0 && f > -10.0, "Donax: low on a clarinet the second harmonic is " + one (-c) + " dB down, on the bass clarinet made from it " + one (-b) + "; on an oboe and a bassoon it is not (" + one (o) + ", " + one (f) + ")");
            juce::StringArray far; for (auto [longer, of] : { std::pair { altoFlute, flute }, { corAnglais, oboe }, { bassClarinet, clarinet }, { contrabassoon, bassoon }, { piccolo, flute } })
            {
                const auto& w = ch::instrumentAt (longer); const int key = (w.lowest + w.highest) / 2; const auto x = held (longer, key), y = held (of, key + w.shift); std::vector<double> apart; double least = 1.0e9, most = -1.0e9;
                for (int h = 1; h <= 5; ++h) { const double e = harmonic (x, hzOf (key), h) - harmonic (y, hzOf (key + w.shift), h); least = std::min (least, e); most = std::max (most, e); } if (most - least > 12.0) far.add (juce::String (w.name) + ": " + one (most - least) + " dB");
            }
            check (far.isEmpty(), "Donax: the five that are made have the first harmonics of the recorded fingering, to within 12 dB of each other" + nomostest::list (far));
        }

        // ===== a note at sample k sounds from sample k, every articulation of it, and the host's block size changes nothing
        {
            juce::StringArray late; bool still = true;
            for (int a = 0; a < ch::articulations; ++a)
            {
                auto p = make (oboe); set (*p, "art", (float) a); set (*p, "reverb", 0); const auto x = run (*p, 9600, { on (1237, 72) }); still = still && peak (x, 0, 1237) == 0.0;
                int first = 1237; while (first < 9600 && x[0][(size_t) first] == 0.0 && x[1][(size_t) first] == 0.0) ++first; if (first > 1239) late.add (juce::String (fx::Donax::articulationNames()[(size_t) a]) + " by " + juce::String (first - 1237));
            }
            check (still && late.isEmpty(), "Donax: a note at sample 1,237 sounds from there and not before, in all fourteen articulations" + nomostest::list (late));
            auto busy = [] (int low, int span, int many, double fs) { std::vector<Event> e; juce::Random r (287); for (int k = 0, at = 50; k < many; ++k) { const int key = low + r.nextInt (span); if (k % 6 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (14)) }); if (k % 9 == 0) e.push_back ({ at + 77, M::controllerEvent (1, 2, 20 + r.nextInt (100)) }); e.push_back (on (at, key, 20 + r.nextInt (100))); e.push_back (off (at + 300 + r.nextInt ((int) (fs * 0.17)), key)); at += r.nextInt ((int) (fs * 0.06)); } std::stable_sort (e.begin(), e.end(), [] (const Event& x, const Event& y) { return x.at < y.at; }); return e; };
            auto how = [&] (int kind, int block, int players, int chords, double fs) { auto p = make (kind); const auto& w = ch::instrumentAt (kind); set (*p, "players", (float) players); set (*p, "chords", (float) chords); return run (*p, (int) (fs * 2.5), busy (w.lowest, w.highest - w.lowest, 70, fs), block, {}, true, fs); };
            const double a = apart (how (flute, 64, 1, 0, 48000), how (flute, 1000, 1, 0, 48000)), b = apart (how (bassoon, 37, 4, 0, 48000), how (bassoon, 512, 4, 0, 48000)), c = apart (how (clarinet, 64, 1, 1, 96000), how (clarinet, 480, 1, 1, 96000));
            check (a < 1.0e-9 && b < 1.0e-9 && c < 1.0e-9, "Donax: in seventy notes of every kind the host's block size changes nothing: 64 and 1,000 samples, one flute (to " + one (db (a)) + " dBFS); 37 and 512, four bassoons (" + one (db (b)) + "); 64 and 480, clarinets in chords at 96 kHz (" + one (db (c)) + ")");
        }

        // ===== 64-bit throughout, and as loud and as bright as it is played
        {
            auto with = [&] (double nudge) { auto p = make (flute); it (*p).nudgePitch (nudge); return run (*p, 24000, { on (0, 72), on (9000, 77), off (9400, 72) }); };
            const auto a = with (0.0), b = with (1.0e-9), c = with (2.0e-9); double d1 = 0.0, d2 = 0.0; for (size_t i = 0; i < a[0].size(); ++i) { d1 += std::abs (b[0][i] - a[0][i]); d2 += std::abs (c[0][i] - a[0][i]); }
            check (d1 > 0.0 && std::abs (d2 / d1 - 2.0) < 0.02, "Donax: 64-bit throughout, the reverb too: a billionth of a cent comes through, and twice it twice as much (" + juce::String (d1 > 0.0 ? d2 / d1 : 0.0, 4) + ")");
            juce::StringArray bad; for (int k = 0; k < ch::numInstruments; ++k)
            {
                const auto& w = ch::instrumentAt (k); const int key = w.lowest + (w.highest - w.lowest) / 3; std::array<double, 3> loud {}, bright {};
                for (int i = 0; i < 3; ++i) { auto p = make (k); plain (*p); const auto x = run (*p, 72000, { { 0, M::controllerEvent (1, 1, 20 + 50 * i) }, on (1, key) }); loud[(size_t) i] = db (rms (x[0], 36000, 72000)); bright[(size_t) i] = brightness (x[0], hzOf (key), 36000, 32768); }
                if (! (loud[1] > loud[0] + 2.0 && loud[2] > loud[1] + 2.0 && loud[2] < loud[0] + 40.0 && bright[2] > bright[0])) bad.add (juce::String (w.name) + ": " + one (loud[0]) + ", " + one (loud[1]) + ", " + one (loud[2]) + " dB, " + two (bright[0]) + " to " + two (bright[2]));
            }
            check (bad.isEmpty(), "Donax: the wheel makes each of the nine louder step by step, and brighter with it" + nomostest::list (bad));
        }

        // ===== a slur is one breath; a line is one note at a time, and comes back to the one still held; a chord is a player for each
        {
            auto slur = [&] (bool over) { auto p = make (clarinet); plain (*p); return run (*p, 144000, over ? std::vector<Event> { on (0, 65), on (48000, 69), off (96000, 69) } : std::vector<Event> { on (0, 65), off (36000, 65), on (48000, 69), off (96000, 69) }); };
            const auto a = slur (true), b = slur (false); auto lowest = [] (const Sound& x) { double m = 1.0e9; for (int i = 40000; i < 52000; i += 240) m = std::min (m, rms (x[0], i, i + 480)); return m; };
            const double held = rms (a[0], 16000, 34000), dip = db (lowest (a) / held), gap = db (lowest (b) / held), after = cents (a[0], hzOf (69), 56000, 32768), back = cents (a[0], hzOf (65), 104000, 32768);
            check (dip > -6.0 && gap < -25.0 && std::abs (after) < 2.0 && std::abs (back) < 2.0 && rms (b[0], 134000, 144000) < 1.0e-4, "Donax: two keys that overlap are one breath: the sound dips by " + one (-dip) + " dB between them, and by " + one (-gap) + " when they do not; let go of the second and the first, still held, is back");
            auto chord = [&] (int chords) { auto p = make (clarinet); plain (*p); set (*p, "chords", (float) chords); set (*p, "art", ch::longNotes); const auto x = run (*p, 72000, { on (0, 53), on (0, 60), on (0, 65), on (0, 69) }); int n = 0; for (int key : { 53, 60, 65, 69 }) n += db (std::abs (quintiletest::component (x[0], hzOf (key), 36000, 32768))) > -62.0; return n; };
            const int line = chord (0), four = chord (1); check (line == 1 && four == 4, "Donax: of four keys at once a line plays one, and a player for each note plays all four (" + juce::String (line) + ", " + juce::String (four) + ")");
        }

        // ===== the tongue: how fast it flutters and repeats; a trill is two notes; a staccato is short however long the key is held
        {
            auto beats = [&] (int art, double low, double high) { auto p = make (flute); plain (*p); set (*p, "art", (float) art); set (*p, "flutRate", 27); set (*p, "tongRate", 8); const auto x = run (*p, 144000, { on (0, 74) });
                std::vector<double> e; double mean = 0.0; for (int i = 48000; i + 96 < 144000; i += 96) { e.push_back (rms (x[0], i, i + 96)); mean += e.back(); } mean /= (double) e.size(); double best = 0.0, most = 0.0;
                for (double f = low; f <= high; f += 0.1) { std::complex<double> s; for (size_t i = 0; i < e.size(); ++i) s += (e[i] - mean) * std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * f * (double) i * 96.0 / rate); if (std::abs (s) > most) { most = std::abs (s); best = f; } } return best; };
            const double flut = beats (ch::flutter, 12.0, 40.0), twice = beats (ch::doubleTongue, 3.0, 12.0);
            check (std::abs (flut - 27.0) < 3.0 && std::abs (twice - 8.0) < 0.6, "Donax: set to 27 Hz the tongue flutters at " + one (flut) + "; set to 8 a second double tongue strikes " + one (twice));
            auto p = make (flute); plain (*p); set (*p, "art", ch::trill); set (*p, "trillInt", 1); const auto x = run (*p, 96000, { on (0, 74) }); const double lower = harmonic (x[0], hzOf (74), 1), upper = harmonic (x[0], hzOf (76), 1);
            auto q = make (bassoon); set (*q, "art", ch::staccato); set (*q, "reverb", 0); const auto y = run (*q, 96000, { on (0, 48) }); const double there = db (peak (y, 0, 24000)), gone = db (peak (y, 60000, 96000));
            check (lower > -60.0 && upper > -60.0 && there > -40.0 && gone < -90.0, "Donax: a trill is both of its notes (" + one (lower) + ", " + one (upper) + " dB); a staccato that is held is over by itself (" + one (there) + " dBFS, then " + one (gone) + ")");
        }

        // ===== the keys that choose an articulation, the controllers that do; the breath, the wheel and the pedal
        {
            auto p = make (flute); auto art = [&] (std::vector<Event> e, bool prepare = false) { run (*p, 960, e, 480, {}, prepare); return it (*p).articulationNow(); };
            const int a = art ({}, true), b = art ({ on (10, 21 + ch::flutter), off (400, 21 + ch::flutter) }), c = art ({ { 5, M::controllerEvent (1, 32, 1 + ch::echo) } }), d = art ({ { 5, M::programChange (1, ch::staccato) } });
            it (*p).choose (ch::accent); const int e = art ({}); set (*p, "keys", 0); const int f = art ({ on (10, 21 + ch::trill) });
            auto q = make (bassoon); run (*q, 960, { on (10, 94 + ch::growl) }); const auto quiet = run (*q, 9600, {}, 480, {}, false);
            check (a == ch::legato && b == ch::flutter && c == ch::echo && d == ch::staccato && e == ch::accent && f == ch::accent && it (*q).articulationNow() == ch::growl && peak (quiet, 0, 9600) == 0.0,
                   "Donax: a key under the flute or over the bassoon, controller 32, a program change and the window each choose the articulation, silently; with Switches off the keys do not");
            auto v = make (oboe); set (*v, "reverb", 0); set (*v, "vib", 0); run (*v, 48000, { on (0, 70) }); const bool touch = it (*v).followsTouch(); const auto soft = run (*v, 48000, { { 0, M::controllerEvent (1, 2, 12) } }, 480, {}, false), hard = run (*v, 48000, { { 0, M::controllerEvent (1, 2, 120) } }, 480, {}, false); const bool breath = ! it (*v).followsTouch(); const double opens = db (rms (hard[0], 24000, 48000) / rms (soft[0], 24000, 48000));
            check (touch && breath && opens > 8.0, "Donax: touch sets how loud it is until a breath controller (CC 2) is moved, and the breath opens a held note by " + one (opens) + " dB");
            auto h = make (clarinet); set (*h, "reverb", 0); const auto y = run (*h, 192000, { on (0, 60), { 1000, M::controllerEvent (1, 64, 127) }, off (20000, 60), { 96000, M::controllerEvent (1, 64, 0) } }); const double holds = db (rms (y[0], 60000, 90000) / rms (y[0], 12000, 20000)), goes = db (rms (y[0], 120000, 190000) / rms (y[0], 12000, 20000));
            check (holds > -6.0 && goes < -60.0, "Donax: the pedal holds a note (" + one (holds) + " dB) and lets it go (" + one (goes) + ")");
            auto m = make (clarinet); plain (*m); set (*m, "mpe", 1); set (*m, "chords", 1); set (*m, "art", ch::longNotes); const auto z = run (*m, 72000, { on (0, 53, 90, 2), on (0, 69, 90, 3), { 10, M::pitchWheel (3, 8192 + 8192 / 48) } }); const double low = cents (z[0], hzOf (53), 30000, 32768), at69 = harmonic (z[0], hzOf (69), 1), at70 = harmonic (z[0], hzOf (70), 1);
            check (std::abs (low) < 2.0 && at70 > at69 + 12.0, "Donax: with MPE one finger bends its own note and not the other's (the other is " + one (low) + " cents away)");
        }

        // ===== several: as loud as one is, near enough; short notes never hang; a rest is silence again
        {
            std::array<double, 3> loud {}; int i = 0; for (int n : { 1, 2, 4 }) { auto p = make (oboe); set (*p, "players", (float) n); loud[(size_t) i++] = db (rms (run (*p, 96000, { on (0, 72) })[0], 30000, 96000)); }
            auto p = make (flute); set (*p, "players", 3); set (*p, "chords", 1); set (*p, "loose", 100); std::vector<Event> e; juce::Random r (2870); for (int k = 0; k < 120; ++k) { const int at = k * 700 + r.nextInt (300), n = 62 + r.nextInt (30); if (k % 10 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (14)) }); e.push_back (on (at, n, 20 + r.nextInt (100))); e.push_back (off (at + 20 + r.nextInt (200), n)); }
            const int n = (int) rate * 16; const auto x = run (*p, n, e); const double end = peak (x, n - 24000, n);
            check (*std::max_element (loud.begin(), loud.end()) - *std::min_element (loud.begin(), loud.end()) < 6.0 && end == 0.0, "Donax: one, two and four players are about as loud (" + one (loud[0]) + ", " + one (loud[1]) + ", " + one (loud[2]) + " dB); after 120 very short notes of every kind none hangs, and the rest is silence (" + juce::String (end) + ")");
        }

        // ===== the reverb switched, the bore made larger, another instrument taken up, all while it plays: no click, and it is there
        {
            auto p = make (clarinet); set (*p, "room", 2); const std::vector<Event> e { on (0, 65, 80) };
            const auto x = run (*p, 240000, e, 480, [&] (int s) { if (s == 48000) set (*p, "reverb", 0); if (s == 96000) set (*p, "reverb", 1); if (s == 144000) set (*p, "size", 60); juce::Thread::sleep (s % 4800 == 0 ? 6 : 0); });
            const double usual = step (x, 24000, 47000), most = step (x, 47000, 240000); const double dry = db (rms (x[0], 60000, 90000)), wet = db (rms (x[0], 200000, 240000));
            check (most < 2.5 * usual && dry > -60.0 && wet > -60.0, "Donax: the reverb off and on and the bore made larger while a note is held: no step larger than " + two (most / std::max (1.0e-12, usual)) + " times the sound's own");
            auto q = make (contrabassoon); run (*q, 48000, { on (0, 34, 90) }); set (*q, "instrument", (float) piccolo); const auto y = run (*q, 9600, {}, 480, {}, false); const bool came = until (*q, [&] { return it (*q).soundsAs() == piccolo; }); const auto z = run (*q, 48000, { on (0, 98, 90), off (40000, 98) }, 480, {}, false);
            const double before = step (y, 0, 4000), there = std::abs (cents (z[0], hzOf (98), 20000, 16384));
            check (came && before < 0.2 && there < 20.0 && peak (z, 20000, 40000) > 0.005, "Donax: a piccolo taken up where a contrabassoon was, while it played: it came, and plays what the other cannot");
        }

        // ===== the picture: pressed along the tube it plays the note of each hole, higher towards the lips, and the next register over it
        {
            juce::StringArray wrong; int notes = 0;
            for (int k = 0; k < ch::numInstruments; ++k)
            {
                auto p = make (k); p->setPlayConfigDetails (2, 2, rate, 480); p->prepareToPlay (rate, 480); std::unique_ptr<juce::Component> panel (it (*p).createPanel()); panel->setSize (1160, 664); auto* stage = panel->findChildWithID ("donax.stage"); if (stage == nullptr) { wrong.add ("no picture"); continue; }
                auto press = [&] (float x, float y) -> int { auto event = [&] { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, stage, stage, now, { x, y }, now, 1, false); };
                    juce::AudioBuffer<double> b (2, 480); juce::MidiBuffer none; stage->mouseDown (event()); for (int i = 0; i < 12; ++i) { b.clear(); p->processBlock (b, none); } const int n = it (*p).shown.state.load() > 0 ? juce::roundToInt (it (*p).shown.note.load()) : -1; stage->mouseUp (event()); for (int i = 0; i < 120; ++i) { b.clear(); p->processBlock (b, none); } return n; };
                const float tube = (float) stage->getHeight() * 0.5f + 16.0f + (k >= bassoon ? 13.0f : 0.0f), w = (float) stage->getWidth(); const auto& what = ch::instrumentAt (k); int last = 1000; bool falls = true; int got = 0;
                for (float at : { 0.62f, 0.70f, 0.78f }) { const int n = press (w * at, tube), up = press (w * at, tube - (k >= bassoon ? 52.0f : 42.0f)); ++notes; got += n > 0; if (k < bassoon) falls = falls && n > 0 && n < last && n >= what.lowest - 1 && n <= what.highest + 3 && (up == n + (k == clarinet || k == bassClarinet ? 19 : 12) || up == -1); last = n; }
                if (got < 3 || ! falls) wrong.add (juce::String (what.name) + ": " + juce::String (got) + " of 3");
            }
            check (wrong.isEmpty(), "Donax: pressed at " + juce::String (notes) + " places on the nine tubes the picture plays the note of each hole, lower towards the bell, and the octave or a clarinet's twelfth over it" + nomostest::list (wrong));
        }

        // ===== half a minute of anything: finite, never very loud, nothing allocated on the audio thread
        {
            auto p = fx::create ("inst.donax"); constexpr int block = 256; p->setPlayConfigDetails (2, 2, rate, block); p->prepareToPlay (rate, block); juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi; midi.ensureSize (4096); juce::Random r (28700); long allocated = 0; double most = 0.0, took = 0.0, longest = 0.0; bool finite = true;
            std::vector<juce::RangedAudioParameter*> params; for (auto* q : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            for (int k = 0; k < (int) (30.0 * rate / block); ++k)
            {
                if (k % 40 == 0) for (auto* rp : params) if (r.nextInt (4) == 0) rp->setValueNotifyingHost (r.nextFloat());
                midi.clear(); if (r.nextInt (6) == 0) { const int n = 20 + r.nextInt (92); midi.addEvent (r.nextInt (3) > 0 ? M::noteOn (1, n, (juce::uint8) (1 + r.nextInt (127))) : M::noteOff (1, n), r.nextInt (block)); } if (r.nextInt (30) == 0) midi.addEvent (M::controllerEvent (1, std::array<int, 7> { 1, 2, 11, 21, 64, 74, 5 }[(size_t) r.nextInt (7)], r.nextInt (128)), r.nextInt (block)); if (r.nextInt (900) == 0) midi.addEvent (M::allNotesOff (1), 0);
                b.clear(); const double t0 = juce::Time::getMillisecondCounterHiRes();
                { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (b, midi); allocated += tonkori::testalloc::count.load() - before; }
                const double t = juce::Time::getMillisecondCounterHiRes() - t0; took += t; longest = std::max (longest, t);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const double v = b.getSample (c, i); finite = finite && std::isfinite (v); most = std::max (most, std::abs (v)); }
            }
            check (finite && allocated == 0 && most < 32.0, "Donax: half a minute of random settings, instruments, rooms and notes: finite, " + one (db (most)) + " dBFS at the most, nothing allocated (" + juce::String (allocated) + "); " + one (took / 300.0) + " % of the time it takes to play, the longest block " + two (longest) + " ms of " + two (1000.0 * block / rate));
            // what one costs as it opens, in its room, and the most there is to do in a small block: a player for each of ten notes. Told and not judged: how long a block takes is this machine's too
            auto cost = [&] (int reverb) { auto q = fx::create ("inst.donax"); set (*q, "reverb", (float) reverb); q->setPlayConfigDetails (2, 2, rate, 512); q->prepareToPlay (rate, 512); const double t0 = juce::Time::getMillisecondCounterHiRes(); run (*q, 48000 * 4, { on (0, 72), on (40000, 74), off (41000, 72), on (90000, 79), off (91000, 74) }, 512, {}, false); return (juce::Time::getMillisecondCounterHiRes() - t0) / 40.0; };
            const double a = cost (0), c = cost (1); auto q = make (clarinet); set (*q, "chords", 1); q->setPlayConfigDetails (2, 2, rate, 64); q->prepareToPlay (rate, 64); juce::AudioBuffer<double> x (2, 64); juce::MidiBuffer m; Blocks t;
            for (int k = 0; k < 7500; ++k)
            {
                m.clear(); x.clear(); if (k % 375 == 0) for (int j = 0; j < 10; ++j) { const int now = 50 + 4 * j + (k / 375) % 3, was = 50 + 4 * j + (k / 375 + 2) % 3; if (k > 0) m.addEvent (M::noteOff (1, was), 0); m.addEvent (M::noteOn (1, now, (juce::uint8) 90), 0); }
                t.time ([&] { q->processBlock (x, m); });
            }
            std::cout << "        of one core: a soloist " << one (a) << " %, in a room " << one (c) << " %; ten clarinets in a chord, in a room, 64 samples at a time: " << t.told (64000.0 / rate) << std::endl;
        }

        // ===== the full recordings: fetched through the gate, checked, taken up by what is open and by what is made from the same instrument, let go of
        {
            int bytes = 0; const char* data = nullptr; for (int i = 0; i < TonkoriDonax::namedResourceListSize; ++i) if (juce::String (TonkoriDonax::originalFilenames[i]) == "clarinet-small.donax") data = TonkoriDonax::getNamedResource (TonkoriDonax::namedResourceList[i], bytes);
            tonkori::Sha256 h; h.add (data, (size_t) bytes); const auto sum = h.finish(); juce::MemoryInputStream in (data, (size_t) bytes, false); juce::String why; const auto bank = tonkori::chelys::unpack (in, why); const auto was = ch::recordingsOf (ch::clarinet); juce::StringArray asked;
            std::atomic<int> spoil { 0 }; net::StandIns si; si.open = [&] (const juce::URL& u, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { asked.add (u.toString (false)); juce::MemoryBlock m (data, (size_t) bytes); if (spoil.load() > 0) m[1000] = (char) (m[1000] ^ 1); return std::make_unique<juce::MemoryInputStream> (m, true); }; net::setStandIns (si);
            ch::setRecordingsForTest (ch::clarinet, { "clarinet.donax", bytes, (juce::int64) bank.size(), sum.toRawUTF8() });
            auto& shop = ch::Workshop::get(); using State = ch::Workshop::State; auto p = make (clarinet); run (*p, 4800, { on (0, 69) }); const bool small = ! it (*p).playsFull() && shop.seen (ch::clarinet).state == State::none;
            auto settled = [&] { const auto s = shop.seen (ch::clarinet).state; return s == State::here || s == State::failed; };
            net::setUnplugged (true); shop.fetch (ch::clarinet); until (*p, settled); const auto closed = shop.seen (ch::clarinet); net::setUnplugged (false); const int askedWhileClosed = asked.size();
            spoil = 1; shop.fetch (ch::clarinet); until (*p, settled, 60000); const auto wrong = shop.seen (ch::clarinet); const bool nothing = ! ch::fullBank (ch::clarinet).exists();
            spoil = 0; shop.fetch (ch::clarinet); until (*p, settled, 60000); const auto good = shop.seen (ch::clarinet); const bool whole = ch::fullBank (ch::clarinet).getSize() == (juce::int64) bank.size(), took = until (*p, [&] { return it (*p).playsFull(); }); const auto x = run (*p, 24000, { on (0, 74) }, 480, {}, false);
            auto q = make (bassClarinet); run (*q, 480, {}); const bool opened = it (*q).playsFull(); q.reset(); auto f = make (flute); run (*f, 480, {}); const bool other = ! it (*f).playsFull(); f.reset(); const bool gone = shop.remove (ch::clarinet) && ! ch::fullBank (ch::clarinet).exists(), back = until (*p, [&] { return ! it (*p).playsFull(); });
            check (small && closed.state == State::failed && closed.why.contains ("Unplugged") && askedWhileClosed == 0, "Donax: with Unplugged on the recordings are not fetched, and it says why (" + closed.why + ")");
            check (wrong.state == State::failed && nothing && good.state == State::here && whole && took && opened && other && peak (x, 4800, 24000) > 0.003 && asked.size() >= 2 && asked[0].contains ("maamo-maker/tonkori-daw/releases/download/donax-v1/clarinet.donax"), "Donax: the full recordings are fetched from Tonkori's own releases; wrong ones are thrown away (" + wrong.why + "), the right ones taken up by a clarinet that is open and by a bass clarinet, and not by a flute");
            check (gone && back, "Donax: removed again, the small set plays on in what is open");
            net::setStandIns ({}); ch::setRecordingsForTest (ch::clarinet, was);
        }

        // ===== in the engine: an instrument, a room and two players chosen, and exported at once: all of it is there
        {
            const auto dir = root.getChildFile ("donax"); dir.createDirectory(); auto edit = engine64test::newSession (engine, dir, "donax-path", 1); auto* t = te::getAudioTracks (*edit)[0]; fx::Donax* inside = nullptr; int right = 0; double before = 0.0, tailDb = 0.0;
            { auto proc = fx::create ("inst.donax"); juce::PluginDescription d; proc->fillInPluginDescription (d); if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, tonkori::plugins::Kind::instrument, 0); }
            for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* p = dynamic_cast<fx::Donax*> (ext->getAudioPluginInstance())) inside = p;
            const std::array<int, 4> keys { 36, 41, 43, 48 }; if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr)) for (int k = 0; k < 4; ++k) clip->getSequence().addNote (keys[(size_t) k], te::BeatPosition::fromBeats (1.0 + k), te::BeatDuration::fromBeats (1.05), 90, 0, nullptr);
            const auto file = dir.getChildFile ("woodwinds.wav");
            if (inside != nullptr)
            {
                set (*inside, "instrument", bassClarinet); set (*inside, "room", 3); set (*inside, "players", 2); set (*inside, "vib", 0); set (*inside, "inton", 0);
                if (engine64test::renderIt (engine, *edit, file, 6.0)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                {
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); std::vector<double> x ((size_t) b.getNumSamples()); for (size_t i = 0; i < x.size(); ++i) x[i] = b.getSample (0, (int) i);
                    const double fs = r->sampleRate; auto at = [fs] (double s) { return (int) (s * fs); }; const double beat = 60.0 / edit->tempoSequence.getTempo (0)->getBpm(); before = rms (x, 0, at (0.9 * beat));
                    for (int k = 0; k < 4; ++k) { const double hz = hzOf (keys[(size_t) k]) * rate / fs; const int from = at ((1.45 + k) * beat); if (from + 8192 < (int) x.size()) right += std::abs (cents (x, hz, from, 8192)) < 25.0; }
                    const int end = at (5.05 * beat); if (end + at (0.6) < (int) x.size()) tailDb = db (rms (x, end + at (0.4), end + at (0.5)) / rms (x, at (4.3 * beat), at (4.8 * beat)));
                }
            }
            check (inside != nullptr && right == 4 && before < 1.0e-6 && tailDb > -50.0 && tailDb < 0.0, "Donax, in the engine: two bass clarinets in a chapel, chosen and exported at once: their four notes are there and in tune (" + juce::String (right) + "), nothing before them (" + one (db (before)) + " dBFS), and the chapel after them (" + one (tailDb) + " dB)"); dir.deleteRecursively();
        }
        ch::setLibraryFolderForTest ({}); folder.deleteRecursively();
    }
}
