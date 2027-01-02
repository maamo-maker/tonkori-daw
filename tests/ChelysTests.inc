// Included by EngineSelfTest.cpp. Group 286: Chelys, the strings: violin, viola, cello and contrabass (docs/CHELYS.md).
// Measured on what comes out, with the small sets that are in the app:
// - each plays its notes in tune, from the sample they are given at, as loud as the wheel says and brighter for it;
// - a slur is one bow, a chord two strings and more, a section several players; nothing hangs, and rest is silence to the bit;
// - the host's block size changes nothing, the same notes give the same sound, all of it is 64-bit and nothing is allocated;
// - the rooms die away as their numbers say; the reverb goes off and on, and another instrument comes, without a click;
// - the keys, the wheels and the pedals; the recordings fetched, checked, taken up while it plays, and let go of;
// - and in the engine: an export, with an instrument changed just before it, is whole.

#include "../src/fx/Chelys.h"
#include "../src/net/Gate.h"
#include "../src/net/Sha256.h"
#include <ctime>

namespace chelystest
{
    namespace fx = tonkori::fx;
    namespace ch = tonkori::chelys;
    namespace net = tonkori::net;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;

    inline void set (fx::Processor& p, const juce::String& id, float v) { quintiletest::set (p, id, v); }
    inline double db (double v) { return 20.0 * std::log10 (std::max (1.0e-15, v)); }
    inline juce::String one (double v) { return tonkori::numbers::fixed (v, 1); }
    inline juce::String two (double v) { return tonkori::numbers::fixed (v, 2); }
    inline fx::Chelys& it (fx::Processor& p) { return dynamic_cast<fx::Chelys&> (p); }
    /** Everything that is left to chance, still. */
    inline void plain (fx::Processor& p) { for (auto* id : { "vib", "inton", "human", "phrase", "symp" }) set (p, id, 0); set (p, "reverb", 0); set (p, "open", 0); set (p, "dynFrom", 1); }
    inline std::unique_ptr<fx::Processor> make (int kind) { auto p = fx::create ("inst.chelys"); set (*p, "instrument", (float) kind); return p; }

    struct Event { int at = 0; M m; };
    inline Event on (int at, int note, int velocity = 90, int channel = 1) { return { at, M::noteOn (channel, note, (juce::uint8) velocity) }; }
    inline Event off (int at, int note, int channel = 1)                   { return { at, M::noteOff (channel, note) }; }
    using Sound = std::array<std::vector<double>, 2>;

    inline Sound run (fx::Processor& p, int n, const std::vector<Event>& events, int block = 480, std::function<void (int)> each = {}, bool prepare = true, double fs = rate)
    {
        if (prepare) { p.setPlayConfigDetails (2, 2, fs, block); p.prepareToPlay (fs, block); }
        Sound out; for (auto& c : out) c.assign ((size_t) n, 0.0); juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi;
        for (int s = 0; s < n; s += block)
        {
            const int len = std::min (block, n - s); b.setSize (2, len, false, false, true); b.clear(); midi.clear(); if (each) each (s);
            for (auto& e : events) if (e.at >= s && e.at < s + len) midi.addEvent (e.m, e.at - s);
            p.processBlock (b, midi); for (int c = 0; c < 2; ++c) std::copy (b.getReadPointer (c), b.getReadPointer (c) + len, out[(size_t) c].begin() + s);
        }
        return out;
    }
    inline double peak (const Sound& x, int from, int to) { double m = 0.0; for (auto& c : x) for (int i = from; i < to; ++i) m = std::max (m, std::abs (c[(size_t) i])); return m; }
    inline double rms (const std::vector<double>& x, int from, int to) { double s = 0.0; for (int i = from; i < to; ++i) s += x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / std::max (1, to - from)); }
    inline double apart (const Sound& a, const Sound& b) { double m = 0.0; for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < a[c].size(); ++i) m = std::max (m, std::abs (a[c][i] - b[c][i])); return m; }
    /** The largest step from one sample to the next. */
    inline double step (const Sound& x, int from, int to) { double m = 0.0; for (auto& c : x) for (int i = from + 1; i < to; ++i) m = std::max (m, std::abs (c[(size_t) i] - c[(size_t) i - 1])); return m; }
    /** A note's own pitch, from its first harmonics: where the energy of each of them stands. In cents from `hz`. */
    inline double cents (const std::vector<double>& x, double hz, int from, int len)
    {
        double best = 0.0, most = -1.0;
        for (double c = -60.0; c <= 60.0; c += 1.0) { double e = 0.0; for (int h = 1; h <= 6; ++h) e += std::abs (quintiletest::component (x, hz * h * std::exp2 (c / 1200.0), from, len)); if (e > most) { most = e; best = c; } }
        return best;
    }
    /** Where the middle of its spectrum is, in harmonics. */
    inline double brightness (const std::vector<double>& x, double hz, int from, int len) { double a = 0.0, b = 0.0; for (int h = 1; h <= 30; ++h) { const double v = std::abs (quintiletest::component (x, hz * h, from, len)); a += v * v * h; b += v * v; } return a / std::max (1.0e-30, b); }

    /** The time this thread has worked, in ms: what else the machine was doing meanwhile is not in it. */
    inline double worked() { timespec t {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec * 1000.0 + (double) t.tv_nsec * 1.0e-6; }
    /** How long each of a host's blocks took, by the clock and by the work in it. */
    struct Blocks
    {
        std::vector<double> clock, work;
        template <typename Play> void time (Play&& play) { const double c = juce::Time::getMillisecondCounterHiRes(), w = worked(); play(); work.push_back (worked() - w); clock.push_back (juce::Time::getMillisecondCounterHiRes() - c); }
        juce::String told (double has)
        {
            double all = 0.0; for (double v : work) all += v; const auto n = work.size();
            auto late = [has] (std::vector<double> v) { return (int) std::count_if (v.begin(), v.end(), [has] (double t) { return t > has; }); }; const int byWork = late (work), byClock = late (clock); std::sort (work.begin(), work.end());
            return one (100.0 * all / (has * (double) n)) + " % on average, 999 in 1,000 under " + one (100.0 * work[n - 1 - n / 1000] / has) + " %, the longest " + one (100.0 * work.back() / has) + " %; of " + juce::String ((int) n) + " blocks " + juce::String (byWork) + " had more work in them than time, and " + juce::String (byClock) + " were late by the clock, with what else this machine was doing";
        }
    };

    /** Waits for what the Workshop makes, blocks going by meanwhile. */
    inline bool until (fx::Processor& p, const std::function<bool()>& done, int ms = 20000)
    {
        juce::AudioBuffer<double> b (2, 480); juce::MidiBuffer none; const auto t0 = juce::Time::getMillisecondCounter();
        while (! done()) { b.clear(); p.processBlock (b, none); juce::Thread::sleep (4); if (juce::Time::getMillisecondCounter() - t0 > (juce::uint32) ms) return false; }
        return true;
    }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        static const char* const names[] { "violin", "viola", "cello", "contrabass" };
        // the recordings are looked for in a folder of this test's own, where there are none
        const auto folder = root.getChildFile ("chelys-recordings"); folder.deleteRecursively(); ch::setLibraryFolderForTest (folder);

        // ===== what it is, and its silence
        {
            auto p = fx::create ("inst.chelys"); juce::PluginDescription d; p->fillInPluginDescription (d);
            const auto x = run (*p, 48000, {});
            check (d.isInstrument && d.category == "Guitar & Strings" && p->acceptsMidi() && p->processesInDouble() && p->getLatencySamples() == 0 && peak (x, 0, 48000) == 0.0 && ! it (*p).playsFull(),
                   "Chelys: an instrument among Guitar & Strings, 64-bit, no delay, silent to the bit until it is played, with the recordings that come with the app");
        }

        // ===== the small sets: put back together to the byte; a bank that is not whole is refused, whatever is wrong with it
        {
            bool all = true; int refused = 0, tried = 0; juce::Random r (286);
            for (int k = 0; k < ch::kinds; ++k) { const auto b = ch::smallBank ((ch::Kind) k); all = all && b != nullptr && b->kind == k && b->small && b->takes.size() >= 12 && b->shorts.size() >= 20; }
            int bytes = 0; const auto* data = TonkoriChelys::getNamedResource ("viola_small_chelys", bytes); if (data == nullptr) data = TonkoriChelys::getNamedResource ("violasmall_chelys", bytes);
            juce::String why; std::vector<std::uint8_t> whole; if (data != nullptr) { juce::MemoryInputStream in (data, (size_t) bytes, false); whole = ch::unpack (in, why); }
            for (int t = 0; t < 400 && ! whole.empty(); ++t)
            {
                auto bad = whole; const int hits = 1 + r.nextInt (4); for (int h = 0; h < hits; ++h) bad[(size_t) r.nextInt (128 + 80 * 20 + 40 * 20)] = (std::uint8_t) r.nextInt (256);
                if (r.nextInt (5) == 0) bad.resize ((size_t) r.nextInt ((int) bad.size())); std::string w; ++tried; const auto b = ch::Bank::read (std::move (bad), w); refused += b == nullptr;
            }
            bool broken = false; if (data != nullptr) { juce::MemoryBlock m (data, (size_t) bytes); m[bytes / 2] = (char) (m[bytes / 2] ^ 0x55); juce::MemoryInputStream in (m, false); juce::String w; broken = ch::unpack (in, w).empty() && w.isNotEmpty(); }
            check (all && whole.size() > 1000000 && why.isEmpty() && tried == 400 && refused > 100 && broken, "Chelys: the four small sets are whole; of " + juce::String (tried) + " damaged ones " + juce::String (refused) + " are refused and none is read past its end; a damaged pack is refused" + (why.isEmpty() ? juce::String() : " (" + why + ")"));
        }

        // ===== in tune: four notes of each, on every string; the tuning, the transposition and the wheel
        {
            juce::StringArray wrong; double worst = 0.0;
            for (int k = 0; k < ch::kinds; ++k)
            {
                static constexpr int low[] { 55, 48, 36, 28 };
                for (int n : { 3, 12, 21, 32 })
                {
                    auto p = make (k); plain (*p); set (*p, "art", ch::longNotes); const int key = low[k] + n; const double hz = ch::noteHz (key); const auto x = run (*p, 72000, { on (0, key) }); const double c = cents (x[0], hz, 30000, 32768);
                    worst = std::max (worst, std::abs (c)); if (std::abs (c) > 3.0) wrong.add (juce::String (names[k]) + " " + juce::String (key) + ": " + one (c));
                }
            }
            auto moved = [&] (const char* id, float v, int wheel) { auto p = make (ch::cello); plain (*p); set (*p, "art", ch::longNotes); if (id != nullptr) set (*p, id, v); return run (*p, 72000, { { 0, M::pitchWheel (1, wheel) }, on (1, 57) }); };
            const double t = cents (moved ("tune", 30.0f, 8192)[0], 220.0, 30000, 32768), u = cents (moved ("transp", 5.0f, 8192)[0], ch::noteHz (62), 30000, 32768), w = cents (moved ("bendRange", 3.0f, 16383)[0], ch::noteHz (60), 30000, 32768);
            check (wrong.isEmpty() && std::abs (t - 30.0) < 3.0 && std::abs (u) < 3.0 && std::abs (w) < 3.0, "Chelys: every note of sixteen on the four is in tune (within " + one (worst) + " cents); Tuning, Transpose and the wheel move it by what they say (" + one (t) + ", " + one (u) + ", " + one (w) + ")" + nomostest::list (wrong));
        }

        // ===== a note at sample k sounds from sample k, every articulation of it, and the host's block size changes nothing
        {
            juce::StringArray late; bool still = true;
            for (int a = 0; a < ch::articulations; ++a)
            {
                auto p = make (ch::viola); set (*p, "art", (float) a); set (*p, "reverb", 0); const auto x = run (*p, 9600, { on (1237, 62) }); still = still && peak (x, 0, 1237) == 0.0;
                int first = 1237; while (first < 9600 && x[0][(size_t) first] == 0.0 && x[1][(size_t) first] == 0.0) ++first; if (first > 1239) late.add (juce::String (fx::Chelys::articulationNames()[(size_t) a]) + " by " + juce::String (first - 1237));
            }
            check (still && late.isEmpty(), "Chelys: a note at sample 1,237 sounds from there and not before, in all fifteen articulations" + nomostest::list (late));
            std::vector<Event> tune { on (100, 48), on (20011, 52, 40), off (20300, 48), on (41003, 55, 120), off (41003, 52), { 50007, M::controllerEvent (1, 1, 100) }, off (70001, 55), on (70002, 36), on (70002, 43), on (70002, 52), on (70002, 60), off (95000, 36), off (95000, 43), off (95000, 52), off (95000, 60) };
            auto how = [&] (int block, int players) { auto p = make (ch::cello); set (*p, "art", ch::legato); set (*p, "players", (float) players); return run (*p, 120000, tune, block); };
            const auto a = how (480, 1), b = how (64, 1), c = how (1000, 1), d = how (37, 4), e = how (512, 4);
            check (peak (a, 0, 120000) > 0.05 && apart (a, b) < 1.0e-9 && apart (a, c) < 1.0e-9 && apart (d, e) < 1.0e-9, "Chelys: blocks of 64, 480 and 1,000 samples give the same sound (to " + one (db (std::max (apart (a, b), apart (a, c)))) + " dBFS), and so do 37 and 512 with four players (" + one (db (apart (d, e))) + ")");
            // and at 96 kHz, busier: a hundred and twenty notes over every articulation, one player and ten, each of whom has a moment of their own to work out what comes next
            std::vector<Event> busy; juce::Random r (286); for (int k = 0, at = 50; k < 120; ++k) { const int key = 38 + r.nextInt (34); if (k % 6 == 0) busy.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (15)) }); busy.push_back (on (at, key, 20 + r.nextInt (100))); busy.push_back (off (at + 300 + r.nextInt (16000), key)); at += r.nextInt (3000); }
            std::stable_sort (busy.begin(), busy.end(), [] (const Event& x, const Event& y) { return x.at < y.at; });
            auto fast = [&] (int block, int players) { auto p = fx::create ("inst.chelys"); set (*p, "instrument", ch::cello); set (*p, "players", (float) players); return run (*p, 240000, busy, block, {}, true, 96000.0); };
            const double one1 = apart (fast (64, 1), fast (480, 1)), ten = apart (fast (64, 10), fast (1000, 10));
            check (one1 < 1.0e-9 && ten < 1.0e-9, "Chelys: at 96 kHz too, in a hundred and twenty notes of every kind: one player to " + one (db (one1)) + " dBFS, ten to " + one (db (ten)));
        }

        // ===== 64-bit throughout, and as loud and as bright as it is played
        {
            auto with = [&] (double nudge) { auto p = make (ch::violin); it (*p).nudgePitch (nudge); return run (*p, 24000, { on (0, 69), on (9000, 74), off (9400, 69) }); };
            const auto a = with (0.0), b = with (1.0e-9), c = with (2.0e-9); double d1 = 0.0, d2 = 0.0; for (size_t i = 0; i < a[0].size(); ++i) { d1 += std::abs (b[0][i] - a[0][i]); d2 += std::abs (c[0][i] - a[0][i]); }
            check (d1 > 0.0 && std::abs (d2 / d1 - 2.0) < 0.02, "Chelys: 64-bit throughout, the reverb too: a billionth of a cent comes through, and twice it twice as much (" + juce::String (d1 > 0.0 ? d2 / d1 : 0.0, 4) + ")");
            juce::StringArray bad; for (int k = 0; k < ch::kinds; ++k)
            {
                static constexpr int key[] { 69, 62, 50, 40 }; std::array<double, 3> loud {}, bright {};
                for (int i = 0; i < 3; ++i) { auto p = make (k); plain (*p); const auto x = run (*p, 72000, { { 0, M::controllerEvent (1, 1, 20 + 50 * i) }, on (1, key[k]) }); loud[(size_t) i] = db (rms (x[0], 36000, 72000)); bright[(size_t) i] = brightness (x[0], ch::noteHz (key[k]), 36000, 32768); }
                if (! (loud[1] > loud[0] + 3.0 && loud[2] > loud[1] + 3.0 && loud[2] < loud[0] + 40.0 && bright[2] > bright[0])) bad.add (juce::String (names[k]) + ": " + one (loud[0]) + ", " + one (loud[1]) + ", " + one (loud[2]) + " dB, " + two (bright[0]) + " to " + two (bright[2]));
            }
            check (bad.isEmpty(), "Chelys: the wheel makes each of the four louder step by step, and brighter with it" + nomostest::list (bad));
        }

        // ===== a slur is one bow: the level dips where the finger comes down and does not stop; apart, the notes do; a chord is as many strings
        {
            auto slur = [&] (bool over) { auto p = make (ch::cello); plain (*p); return run (*p, 96000, over ? std::vector<Event> { on (0, 52), on (48000, 55), off (50000, 52) } : std::vector<Event> { on (0, 52), off (28000, 52), on (48000, 55) }); };
            const auto a = slur (true), b = slur (false); auto lowest = [] (const Sound& x) { double m = 1.0e9; for (int i = 40000; i < 52000; i += 240) m = std::min (m, rms (x[0], i, i + 960)); return m; };
            const double held = rms (a[0], 16000, 28000), dip = db (lowest (a) / held), gap = db (lowest (b) / held), after = cents (a[0], ch::noteHz (55), 60000, 32768);
            check (dip > -14.0 && gap < -25.0 && std::abs (after) < 3.0, "Chelys: two keys that overlap are one bow: the sound dips by " + one (-dip) + " dB between them, and by " + one (-gap) + " when they do not; the second is in tune");
            auto p = make (ch::cello); plain (*p); set (*p, "art", ch::longNotes); set (*p, "chord", 0); const auto x = run (*p, 72000, { on (0, 36), on (0, 43), on (0, 52), on (0, 60) }); int there = 0; for (int key : { 36, 43, 52, 60 }) there += db (std::abs (quintiletest::component (x[0], ch::noteHz (key), 36000, 32768))) > -70.0;
            check (there == 4, "Chelys: a chord of four is on four strings (" + juce::String (there) + " of its notes sound)");
        }

        // ===== the keys that choose an articulation, the controllers that do, the window; last moved wins
        {
            auto p = make (ch::cello); auto art = [&] (std::vector<Event> e, bool prepare = false) { run (*p, 960, e, 480, {}, prepare); return it (*p).articulationNow(); };
            const int a = art ({}, true), b = art ({ on (10, 21 + ch::pizzicato), off (400, 21 + ch::pizzicato) }), c = art ({ { 5, M::controllerEvent (1, 32, 1 + ch::tremolo) } }), d = art ({ { 5, M::programChange (1, ch::staccato) } });
            it (*p).choose (ch::marcato); const int e = art ({}); set (*p, "keys", 0); const int f = art ({ on (10, 21 + ch::trill) }); p->reset(); const int g = art ({});
            auto q = make (ch::contrabass); run (*q, 960, { on (10, 94 + ch::spiccato) }); const auto quiet = run (*q, 9600, {}, 480, {}, false);
            check (a == ch::legato && b == ch::pizzicato && c == ch::tremolo && d == ch::staccato && e == ch::marcato && f == ch::marcato && g == ch::marcato && it (*q).articulationNow() == ch::spiccato && peak (quiet, 0, 9600) == 0.0,
                   "Chelys: a key under the cello or over the contrabass, controller 32, a program change and the window each choose the articulation, silently; with Switches off the keys do not");
            // the pedal holds, the wheel sets the dynamics from when it is moved
            auto h = make (ch::cello); set (*h, "reverb", 0); set (*h, "symp", 0); const auto y = run (*h, 192000, { on (0, 48), { 1000, M::controllerEvent (1, 64, 127) }, off (20000, 48), { 96000, M::controllerEvent (1, 64, 0) } }); const double holds = db (rms (y[0], 60000, 90000) / rms (y[0], 12000, 20000)), goes = db (rms (y[0], 160000, 190000) / rms (y[0], 12000, 20000));
            auto v = make (ch::cello); run (*v, 4800, { on (0, 48) }); const bool touch = it (*v).followsTouch(); run (*v, 4800, { { 0, M::controllerEvent (1, 1, 30) } }, 480, {}, false); const bool wheel = ! it (*v).followsTouch();
            check (holds > -9.0 && goes < -50.0 && touch && wheel, "Chelys: the pedal holds a note (" + one (holds) + " dB) and lets it go (" + one (goes) + "); touch sets how loud it is until the wheel is moved");
            auto m = make (ch::cello); plain (*m); set (*m, "mpe", 1); set (*m, "art", ch::longNotes); const auto z = run (*m, 72000, { on (0, 43, 90, 2), on (0, 57, 90, 3), { 10, M::pitchWheel (3, 8192 + 8192 / 48) } }); const double low = cents (z[0], ch::noteHz (43), 30000, 32768); double at57 = std::abs (quintiletest::component (z[0], ch::noteHz (57), 36000, 32768)), at58 = std::abs (quintiletest::component (z[0], ch::noteHz (58), 36000, 32768));
            check (std::abs (low) < 3.0 && at58 > 4.0 * at57, "Chelys: with MPE one finger bends its own note and not the other's (the other is " + one (low) + " cents away)");
        }

        // ===== sections: as loud as one is, near enough; short notes never hang; a rest is silence again
        {
            std::array<double, 3> loud {}; int i = 0; for (int n : { 1, 4, 10 }) { auto p = make (ch::violin); set (*p, "players", (float) n); loud[(size_t) i++] = db (rms (run (*p, 96000, { on (0, 69) })[0], 30000, 96000)); }
            auto p = make (ch::violin); set (*p, "players", 10); set (*p, "loose", 100); set (*p, "symp", 0); std::vector<Event> e; juce::Random r (2850); for (int k = 0; k < 120; ++k) { const int at = k * 700 + r.nextInt (300), n = 60 + r.nextInt (30); e.push_back (on (at, n, 20 + r.nextInt (100))); e.push_back (off (at + 20 + r.nextInt (200), n)); }
            const int n = (int) rate * 16; const auto x = run (*p, n, e); const double end = peak (x, n - 24000, n);
            check (*std::max_element (loud.begin(), loud.end()) - *std::min_element (loud.begin(), loud.end()) < 6.0 && end == 0.0, "Chelys: one, four and ten players are about as loud (" + one (loud[0]) + ", " + one (loud[1]) + ", " + one (loud[2]) + " dB); after 120 very short notes none of ten hangs, and the rest is silence (" + juce::String (end) + ")");
        }

        // ===== the rooms: each dies away as its numbers say, and the further pairs hear it later
        {
            juce::StringArray wrong, said;
            for (int q = 0; q < ch::numRooms; ++q)
            {
                const auto h = ch::RoomMaker::hear (q, rate); const auto& x = h[ch::farPair][0]; std::vector<double> left (x.size() + 1, 0.0); for (size_t i = x.size(); i-- > 0;) left[i] = left[i + 1] + x[i] * x[i];
                auto falls = [&] (double by) { size_t i = 0; while (i < x.size() && 10.0 * std::log10 (left[i] / left[0] + 1.0e-30) > by) ++i; return (double) i / rate; }; const double t = 3.0 * (falls (-25.0) - falls (-5.0)), want = ch::rooms[q].decay[3];
                auto first = [] (const std::vector<double>& y) { double m = 0.0; for (double v : y) m = std::max (m, std::abs (v)); int i = 0; while (std::abs (y[(size_t) i]) < 0.2 * m) ++i; return i; }; const int a = first (h[ch::closePair][0]), b = first (h[ch::tree][0]), c = first (h[ch::farPair][0]);
                said.add (juce::String (ch::rooms[q].name) + " " + two (t) + " s"); if (std::abs (t / want - 1.0) > 0.2 || ! (a < b && b < c)) wrong.add (juce::String (ch::rooms[q].name) + ": " + two (t) + " s for " + two (want) + ", first heard at " + juce::String (a) + ", " + juce::String (b) + ", " + juce::String (c));
            }
            check (wrong.isEmpty(), "Chelys: the four rooms die away as their numbers say (" + said.joinIntoString (", ") + "), the near pair hears first and the far pair last" + nomostest::list (wrong));
            auto tail = [&] (float reverb) { auto p = make (ch::violin); set (*p, "symp", 0); set (*p, "reverb", reverb); const auto x = run (*p, 120000, { on (0, 74), off (48000, 74) }); return db (rms (x[0], 96000, 102000) / rms (x[0], 24000, 48000)); }; const double in = tail (1), dry = tail (0);
            check (in > -45.0 && dry < -90.0, "Chelys: a second after the bow has left it a room still answers (" + one (in) + " dB), and with Reverb off there is none (" + one (dry) + ")");
        }

        // ===== the reverb switched, a room and a size changed, another instrument taken up, all while it plays: no click, and it is there
        {
            auto p = make (ch::viola); set (*p, "symp", 0); set (*p, "room", 2); const std::vector<Event> e { on (0, 62, 80) };
            const auto x = run (*p, 240000, e, 480, [&] (int s) { if (s == 48000) set (*p, "reverb", 0); if (s == 96000) set (*p, "reverb", 1); if (s == 144000) set (*p, "size", 60); juce::Thread::sleep (s % 4800 == 0 ? 6 : 0); });
            const double usual = step (x, 24000, 47000), most = step (x, 47000, 240000); const double dry = db (rms (x[0], 60000, 90000)), wet = db (rms (x[0], 200000, 240000));
            check (most < 2.5 * usual && dry > -60.0 && wet > -60.0, "Chelys: the reverb off and on and the body made larger while a note is held: no step larger than " + two (most / std::max (1.0e-12, usual)) + " times the sound's own");
            auto q = make (ch::cello); run (*q, 48000, { on (0, 50, 90) }); set (*q, "instrument", (float) ch::violin); const auto y = run (*q, 9600, {}, 480, {}, false); const bool came = until (*q, [&] { return it (*q).soundsAs() == ch::violin; }); const auto z = run (*q, 48000, { on (0, 88, 90), off (40000, 88) }, 480, {}, false);
            const double before = step (y, 0, 4000), there = std::abs (cents (z[0], ch::noteHz (88), 20000, 16384));
            check (came && before < 0.2 && there < 25.0 && peak (z, 20000, 40000) > 0.01, "Chelys: a violin taken up where a cello was, while it played: it came, and plays what a cello cannot");
        }

        // ===== half a minute of anything: finite, never very loud, nothing allocated on the audio thread
        {
            auto p = fx::create ("inst.chelys"); constexpr int block = 256; p->setPlayConfigDetails (2, 2, rate, block); p->prepareToPlay (rate, block); juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi; midi.ensureSize (4096); juce::Random r (28500); long allocated = 0; double most = 0.0, took = 0.0, longest = 0.0; bool finite = true;
            std::vector<juce::RangedAudioParameter*> params; for (auto* q : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            for (int k = 0; k < (int) (30.0 * rate / block); ++k)
            {
                if (k % 40 == 0) for (auto* rp : params) if (r.nextInt (4) == 0) rp->setValueNotifyingHost (r.nextFloat());
                midi.clear(); if (r.nextInt (6) == 0) { const int n = 26 + r.nextInt (75); midi.addEvent (r.nextInt (3) > 0 ? M::noteOn (1, n, (juce::uint8) (1 + r.nextInt (127))) : M::noteOff (1, n), r.nextInt (block)); } if (r.nextInt (30) == 0) midi.addEvent (M::controllerEvent (1, std::array<int, 7> { 1, 2, 11, 21, 64, 74, 5 }[(size_t) r.nextInt (7)], r.nextInt (128)), r.nextInt (block)); if (r.nextInt (900) == 0) midi.addEvent (M::allNotesOff (1), 0);
                b.clear(); const double t0 = juce::Time::getMillisecondCounterHiRes();
                { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (b, midi); allocated += tonkori::testalloc::count.load() - before; }
                const double t = juce::Time::getMillisecondCounterHiRes() - t0; took += t; longest = std::max (longest, t);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const double v = b.getSample (c, i); finite = finite && std::isfinite (v); most = std::max (most, std::abs (v)); }
            }
            check (finite && allocated == 0 && most < 32.0, "Chelys: half a minute of random settings, instruments, rooms and notes: finite, " + one (db (most)) + " dBFS at the most, nothing allocated (" + juce::String (allocated) + "); " + one (took / 300.0) + " % of the time it takes to play, the longest block " + two (longest) + " ms of " + two (1000.0 * block / rate));
            // what one costs as it opens, in its room, and a section of ten
            auto cost = [&] (int players, int reverb) { auto q = fx::create ("inst.chelys"); set (*q, "players", (float) players); set (*q, "reverb", (float) reverb); q->setPlayConfigDetails (2, 2, rate, 512); q->prepareToPlay (rate, 512); const double t0 = juce::Time::getMillisecondCounterHiRes(); run (*q, 48000 * 4, { on (0, 50), on (40000, 53), off (41000, 50), on (90000, 57), off (91000, 53) }, 512, {}, false); return (juce::Time::getMillisecondCounterHiRes() - t0) / 40.0; };
            const double a = cost (1, 0), c = cost (1, 1), d = cost (10, 1); std::cout << "        of one core: a soloist " << one (a) << " %, in a room " << one (c) << " %, ten in a room " << one (d) << " %" << std::endl;
            // a host's small block, and the most there is to do in it: ten cellos, chords of four. Told and not judged: how long a block takes is this machine's too
            {
                auto q = make (ch::cello); set (*q, "players", 10); q->setPlayConfigDetails (2, 2, rate, 64); q->prepareToPlay (rate, 64); juce::AudioBuffer<double> x (2, 64); juce::MidiBuffer m; Blocks t;
                for (int k = 0; k < 7500; ++k)
                {
                    m.clear(); x.clear(); if (k % 375 == 0) for (int j = 0; j < 4; ++j) { const int now = 45 + 7 * j + (k / 375) % 3, was = 45 + 7 * j + (k / 375 + 2) % 3; if (k > 0) m.addEvent (M::noteOff (1, was), 0); m.addEvent (M::noteOn (1, now, (juce::uint8) 90), 0); }
                    t.time ([&] { q->processBlock (x, m); });
                }
                std::cout << "        ten cellos in chords of four, in a room, 64 samples at a time: " << t.told (64000.0 / rate) << std::endl;
            }
        }

        // ===== the full recordings: fetched through the gate, checked, taken up by what is open, refused when wrong, let go of
        {
            int bytes = 0; const char* data = nullptr; for (int i = 0; i < TonkoriChelys::namedResourceListSize; ++i) if (juce::String (TonkoriChelys::originalFilenames[i]) == "violin-small.chelys") data = TonkoriChelys::getNamedResource (TonkoriChelys::namedResourceList[i], bytes);
            tonkori::Sha256 h; h.add (data, (size_t) bytes); const auto sum = h.finish(); juce::MemoryInputStream in (data, (size_t) bytes, false); juce::String why; const auto bank = ch::unpack (in, why); const auto was = ch::recordingsOf (ch::violin); juce::StringArray asked;
            std::atomic<int> spoil { 0 }; net::StandIns si; si.open = [&] (const juce::URL& u, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { asked.add (u.toString (false)); juce::MemoryBlock m (data, (size_t) bytes); if (spoil.load() > 0) m[1000] = (char) (m[1000] ^ 1); return std::make_unique<juce::MemoryInputStream> (m, true); }; net::setStandIns (si);
            ch::setRecordingsForTest (ch::violin, { "violin.chelys", bytes, (juce::int64) bank.size(), sum.toRawUTF8() });
            auto& shop = ch::Workshop::get(); using State = ch::Workshop::State; auto p = make (ch::violin); run (*p, 4800, { on (0, 69) }); const bool small = ! it (*p).playsFull() && shop.seen (ch::violin).state == State::none;
            auto settled = [&] { const auto s = shop.seen (ch::violin).state; return s == State::here || s == State::failed; };
            net::setUnplugged (true); shop.fetch (ch::violin); until (*p, settled); const auto closed = shop.seen (ch::violin); net::setUnplugged (false); const int askedWhileClosed = asked.size();
            spoil = 1; shop.fetch (ch::violin); until (*p, settled, 60000); const auto wrong = shop.seen (ch::violin); const bool nothing = ! ch::fullBank (ch::violin).exists();
            spoil = 0; shop.fetch (ch::violin); until (*p, settled, 60000); const auto good = shop.seen (ch::violin); const bool whole = ch::fullBank (ch::violin).getSize() == (juce::int64) bank.size(), took = until (*p, [&] { return it (*p).playsFull(); }); const auto x = run (*p, 24000, { on (0, 74) }, 480, {}, false);
            auto q = make (ch::violin); run (*q, 480, {}); const bool opened = it (*q).playsFull(); q.reset(); const bool gone = shop.remove (ch::violin) && ! ch::fullBank (ch::violin).exists(), back = until (*p, [&] { return ! it (*p).playsFull(); });
            check (small && closed.state == State::failed && closed.why.contains ("Unplugged") && askedWhileClosed == 0, "Chelys: with Unplugged on the recordings are not fetched, and it says why (" + closed.why + ")");
            check (wrong.state == State::failed && nothing && good.state == State::here && whole && took && opened && peak (x, 4800, 24000) > 0.005 && asked.size() >= 2 && asked[0].contains ("maamo-maker/tonkori-daw/releases/download/chelys-v1/violin.chelys"), "Chelys: the full recordings are fetched from Tonkori's own releases; wrong ones are thrown away (" + wrong.why + "), the right ones taken up by an instance that is open, and by the next one");
            check (gone && back, "Chelys: removed again, the small set plays on in what is open");
            net::setStandIns ({}); ch::setRecordingsForTest (ch::violin, was);
        }

        // ===== in the engine: an instrument, a room and a section chosen, and exported at once: all of it is there
        {
            const auto dir = root.getChildFile ("chelys"); dir.createDirectory(); auto edit = engine64test::newSession (engine, dir, "chelys-path", 1); auto* t = te::getAudioTracks (*edit)[0]; fx::Chelys* inside = nullptr; double right = 0.0, before = 0.0, tailDb = 0.0;
            { auto proc = fx::create ("inst.chelys"); juce::PluginDescription d; proc->fillInPluginDescription (d); if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, tonkori::plugins::Kind::instrument, 0); }
            for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* p = dynamic_cast<fx::Chelys*> (ext->getAudioPluginInstance())) inside = p;
            if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr)) for (int k = 0; k < 4; ++k) clip->getSequence().addNote (std::array<int, 4> { 79, 83, 86, 91 }[(size_t) k], te::BeatPosition::fromBeats (1.0 + k), te::BeatDuration::fromBeats (1.05), 90, 0, nullptr);
            const auto file = dir.getChildFile ("strings.wav");
            if (inside != nullptr)
            {
                set (*inside, "instrument", ch::violin); set (*inside, "room", 3); set (*inside, "players", 3); set (*inside, "vib", 0); set (*inside, "inton", 0);
                if (engine64test::renderIt (engine, *edit, file, 6.0)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                {
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); std::vector<double> x ((size_t) b.getNumSamples()); for (size_t i = 0; i < x.size(); ++i) x[i] = b.getSample (0, (int) i);
                    const double fs = r->sampleRate; auto at = [fs] (double s) { return (int) (s * fs); }; const double beat = 60.0 / edit->tempoSequence.getTempo (0)->getBpm(); before = rms (x, 0, at (0.9 * beat));
                    for (int k = 0; k < 4; ++k) { const double hz = ch::noteHz (std::array<int, 4> { 79, 83, 86, 91 }[(size_t) k]) * rate / fs; const int from = at ((1.45 + k) * beat); if (from + 8192 < (int) x.size()) right += std::abs (cents (x, hz, from, 8192)) < 25.0; }
                    const int end = at (5.05 * beat); if (end + at (0.6) < (int) x.size()) tailDb = db (rms (x, end + at (0.4), end + at (0.5)) / rms (x, at (4.3 * beat), at (4.8 * beat)));
                }
            }
            check (inside != nullptr && right == 4.0 && before < 1.0e-6 && tailDb > -50.0 && tailDb < 0.0, "Chelys, in the engine: a violin section in a chapel, chosen and exported at once: its four notes are there and in tune (" + juce::String (right, 0) + "), nothing before them (" + one (db (before)) + " dBFS), and the chapel after them (" + one (tailDb) + " dB)"); dir.deleteRecursively();
        }
        ch::setLibraryFolderForTest ({}); folder.deleteRecursively();
    }
}
