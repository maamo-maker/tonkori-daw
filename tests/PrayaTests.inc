// Included by EngineSelfTest.cpp, after CharoniaTests.inc, whose ways of measuring it uses. Group 289: Praya, an orchestra on one keyboard
// (docs/PRAYA.md). What the other three prove of their players is not proved again; here is what an orchestra has of its own:
// - who plays what: a chord among each family as it is written for one, the basses an octave under it, everyone within their range;
// - a melody that is slurred takes the whole section with it, a second note divides it, and nobody hangs;
// - everybody in tune; the host's blocks change nothing, the swell and the fortepiano too; 64-bit; nothing allocated;
// - sections sent out and called back while it plays, without a click; the picture and the keyboard pressed; an export.

#include "../src/fx/Praya.h"

namespace prayatest
{
    namespace fx = tonkori::fx;
    namespace orch = tonkori::orchestra;
    using namespace chelystest;
    using donaxtest::hzOf;
    enum { violinsOne, violinsTwo, violas, cellos, basses, flutes, oboes, clarinets, bassoons, trumpets, horns, trombones, tuba };

    inline fx::Praya& it (fx::Processor& p) { return dynamic_cast<fx::Praya&> (p); }
    inline std::unique_ptr<fx::Processor> make (std::initializer_list<int> only = {}) { auto p = fx::create ("inst.praya"); if (only.size() > 0) for (int s = 0; s < orch::numSections; ++s) set (*p, "s" + juce::String (s + 1) + ".on", std::find (only.begin(), only.end(), s) != only.end() ? 1.0f : 0.0f); return p; }
    inline void plain (fx::Processor& p) { for (auto* id : { "vib", "human", "loose", "phrase", "reverb" }) set (p, id, 0); set (p, "dynFrom", 1); }
    /** What a section plays now, top to bottom, each note once. */
    inline std::vector<int> playing (fx::Processor& p, int s) { std::vector<int> v; for (auto& n : it (p).shown.note[(size_t) s]) if (const int k = n.load(); k >= 0 && std::find (v.begin(), v.end(), k) == v.end()) v.push_back (k); return v; }
    inline juce::String told (fx::Processor& p) { juce::String s; for (int i = 0; i < orch::numSections; ++i) { s << orch::sections[i].name << ":"; for (int n : playing (p, i)) s << " " << n; s << "; "; } return s; }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto folder = root.getChildFile ("praya-recordings"); folder.deleteRecursively(); tonkori::chelys::setLibraryFolderForTest (folder); tonkori::winds::setLibraryFolderForTest (folder);

        // ===== what it is, and its silence; who there is
        {
            auto p = make(); juce::PluginDescription d; p->fillInPluginDescription (d); const auto x = run (*p, 48000, {}); std::array<int, 3> people {};
            for (int k = 0; k < 3; ++k) { set (*p, "size", (float) k); run (*p, 960, {}, 480, {}, false); for (auto& n : it (*p).shown.people) people[(size_t) k] += n.load(); }
            check (d.isInstrument && d.category == "Orchestra" && p->acceptsMidi() && p->processesInDouble() && p->getLatencySamples() == 0 && peak (x, 0, 48000) == 0.0 && tonkori::plugins::instrumentCategories().contains ("Orchestra") && people == std::array<int, 3> { 17, 31, 45 },
                   "Praya: an instrument with a place of its own in the library, Orchestra; 64-bit, no delay, silent to the bit until it is played; 17 players, 31 or 45 (" + juce::String (people[0]) + ", " + juce::String (people[1]) + ", " + juce::String (people[2]) + ")");
        }

        // ===== who plays what
        {
            auto p = make(); set (*p, "size", 2); const int chord[] { 48, 55, 60, 64, 67, 72, 76 }; std::vector<Event> e; for (int n : chord) e.push_back (on (0, n)); run (*p, 9600, e); using V = std::vector<int>;
            const bool strings = playing (*p, violinsOne) == V { 76 } && playing (*p, violinsTwo) == V { 72, 67 } && playing (*p, violas) == V { 64, 60 } && playing (*p, cellos) == V { 55, 48 } && playing (*p, basses) == V { 36 };
            const bool woods = playing (*p, flutes) == V { 76 } && playing (*p, oboes) == V { 72, 67 } && playing (*p, clarinets) == V { 64, 60 } && playing (*p, bassoons) == V { 55, 48 }, metal = playing (*p, tuba) == V { 36 } && playing (*p, trumpets).front() == 76 && playing (*p, trombones).back() == 48;
            check (strings && woods && metal, "Praya: a chord of seven notes is dealt out as it is written for an orchestra: the first violins and the flutes have the top, the cellos and the bassoons the bottom, the basses and the tuba an octave under it" + (strings && woods && metal ? juce::String() : " (" + told (*p) + ")"));
            auto q = make(); set (*q, "deal", 0); run (*q, 9600, { on (0, 60) }); bool all = true; for (int s = 0; s < orch::numSections; ++s) { const auto v = playing (*q, s); const int want = s == basses || s == tuba ? 48 : 60; all = all && v == V { want }; }
            auto r = make(); run (*r, 9600, { on (0, 96) }); int high = 0; bool reach = true; for (int s = 0; s < orch::numSections; ++s) for (int n : playing (*r, s)) { ++high; reach = reach && n >= orch::sections[s].lowest && n <= orch::sections[s].highest; }
            check (all && high >= 2 && reach, "Praya: one key is played by everyone who has it, the basses an octave under; at C7 only by those who reach it (" + juce::String (high) + " sections), and by none out of its range");
            // a second key divides a section, and the line that goes on takes all of it along
            auto s = make ({ violinsOne }); set (*s, "deal", 0); run (*s, 24000, { on (0, 72) }); const auto one1 = playing (*s, violinsOne); run (*s, 24000, { on (0, 64) }, 480, {}, false); const auto two1 = playing (*s, violinsOne); run (*s, 24000, { off (0, 64) }, 480, {}, false);
            auto t = make ({ violinsOne }); run (*t, 24000, { on (0, 72) }); run (*t, 24000, { on (0, 76), off (2000, 72) }, 480, {}, false); const auto moved = playing (*t, violinsOne); int parts = 0; for (auto& n : it (*t).shown.note[violinsOne]) parts += n.load() == 76;
            check (one1 == V { 72 } && two1 == V { 72, 64 } && moved == V { 76 } && parts == 2, "Praya: a second key divides the first violins; a key that is slurred to takes all of them with it");
        }

        // ===== in tune, each of them
        {
            juce::StringArray wrong; double worst = 0.0;
            for (int s = 0; s < orch::numSections; ++s) { const auto& w = orch::sections[s]; const int key = (w.lowest + w.highest) / 2; auto p = make ({ s }); plain (*p); set (*p, "s" + juce::String (s + 1) + ".oct", 1); set (*p, "art", orch::longNotes); const double c = cents (run (*p, 72000, { on (0, key) })[s % 2 == 0 ? 0 : 1], hzOf (key), 30000, 32768); worst = std::max (worst, std::abs (c)); if (std::abs (c) > 9.0) wrong.add (juce::String (w.name) + ": " + one (c)); }
            check (wrong.isEmpty(), "Praya: each of the thirteen sections is in tune, to within " + one (worst) + " cents, which is how far its players are from each other" + nomostest::list (wrong));
        }

        // ===== the host's blocks change nothing, whatever goes of itself; 64-bit
        {
            auto busy = [] (double fs) { std::vector<Event> e; juce::Random r (289); for (int k = 0, at = 50; k < 60; ++k) { const int key = 36 + r.nextInt (48); if (k % 5 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (10)) }); if (k % 7 == 0) e.push_back ({ at + 31, M::controllerEvent (1, 1, 20 + r.nextInt (100)) }); if (k % 13 == 0) e.push_back ({ at + 60, M::controllerEvent (1, 64, k % 26 == 0 ? 127 : 0) }); e.push_back (on (at, key, 20 + r.nextInt (100))); e.push_back (off (at + 300 + r.nextInt ((int) (fs * 0.25)), key)); at += r.nextInt ((int) (fs * 0.07)); } std::stable_sort (e.begin(), e.end(), [] (const Event& x, const Event& y) { return x.at < y.at; }); return e; };
            auto how = [&] (int block, int size, int deal, double fs) { auto p = make(); set (*p, "size", (float) size); set (*p, "deal", (float) deal); return run (*p, (int) (fs * 2.5), busy (fs), block, {}, true, fs); };
            const double a = apart (how (64, 1, 1, 48000), how (480, 1, 1, 48000)), b = apart (how (37, 0, 0, 48000), how (512, 0, 0, 48000)), c = apart (how (64, 0, 1, 96000), how (400, 0, 1, 96000));
            check (a < 1.0e-9 && b < 1.0e-9 && c < 1.0e-9, "Praya: in sixty notes of every kind the host's block size changes nothing: 64 and 480 samples, a studio orchestra (to " + one (db (a)) + " dBFS); 37 and 512, a chamber orchestra, everyone at once (" + one (db (b)) + "); at 96 kHz (" + one (db (c)) + ")");
            // at 96 and 192 kHz it is worked out at 48: every second or fourth sample is that one, 24 of them later, and what lies between has nothing of its own up where nobody plays
            juce::StringArray rates; bool same = true; double over = -300.0;
            for (int times : { 2, 4 })
            {
                const int late = orch::Raise::reach / 2; auto tune = [&] (int k) { return std::vector<Event> { on (0, 48), on (0, 67), on (0, 76), on (20000 * k, 79), off (21000 * k, 76) }; }; auto of = [&] (int k) { auto p = make(); set (*p, "dyn", 90); return run (*p, 72000 * k, tune (k), 480, {}, true, 48000.0 * k); };
                const auto plain1 = of (1), fast = of (times); double off1 = 0.0; for (int i = 0; i + late < 72000; ++i) off1 = std::max (off1, std::abs (fast[0][(size_t) ((i + late) * times)] - plain1[0][(size_t) i])); same = same && off1 < 1.0e-12;
                double most = 1.0e-12, above = 1.0e-12; for (double f = 200.0; f < 24000.0 * times; f += f < 2000.0 ? 21.0 : 137.0) { const double c = std::abs (quintiletest::component (fast[0], f / times, 20000 * times, 32768)); (f < 20000.0 ? most : above) = std::max (f < 20000.0 ? most : above, f >= 20000.0 && f < 28500.0 ? 0.0 : c); } over = std::max (over, db (above / most));
                rates.add (juce::String (48 * times) + " kHz, to " + one (db (off1)) + " dBFS");
            }
            check (same && over < -100.0, "Praya: at a higher rate it is the same orchestra, sample for sample, half a millisecond later (" + rates.joinIntoString ("; ") + "), and nothing over 28 kHz (" + one (over) + " dB)");
            auto with = [&] (double nudge) { auto p = make(); set (*p, "size", 0); it (*p).nudgePitch (nudge); return run (*p, 24000, { on (0, 60), on (0, 67), on (9000, 64), off (9400, 60) }); };
            const auto x = with (0.0), y = with (1.0e-9), z = with (2.0e-9); double d1 = 0.0, d2 = 0.0; for (size_t i = 0; i < x[0].size(); ++i) { d1 += std::abs (y[0][i] - x[0][i]); d2 += std::abs (z[0][i] - x[0][i]); }
            check (d1 > 0.0 && std::abs (d2 / d1 - 2.0) < 0.05, "Praya: 64-bit throughout, the seats and the room too: a billionth of a cent comes through, and twice it twice as much (" + juce::String (d1 > 0.0 ? d2 / d1 : 0.0, 4) + ")");
        }

        // ===== the swell, the fortepiano, the wheel
        {
            auto of = [&] (int way, float seconds) { auto p = make ({ violinsOne, violas, cellos, horns }); plain (*p); set (*p, "dyn", 80); set (*p, "art", (float) way); set (*p, "swell", seconds); return run (*p, 240000, { on (0, 60), on (0, 64) }); };
            const auto x = of (orch::swell, 2.0f), y = of (orch::fortepiano, 2.0f); const double end = rms (x[0], 200000, 240000), begins = rms (x[0], 9600, 19200); int i = 0; while (i < 230000 && rms (x[0], i, i + 2400) < end * 0.84) i += 480; const double falls = db (rms (y[0], 96000, 192000) / rms (y[0], 4800, 9600));
            auto p = make(); plain (*p); run (*p, 48000, { { 0, M::controllerEvent (1, 1, 20) }, on (1, 60) }); const auto soft = run (*p, 48000, {}, 480, {}, false), loud = run (*p, 48000, { { 0, M::controllerEvent (1, 1, 120) } }, 480, {}, false); const double opens = db (rms (loud[0], 24000, 48000) / rms (soft[0], 24000, 48000));
            check (std::abs (i / rate - 2.0) < 0.35 && db (end / begins) > 10.0 && falls < -8.0 && opens > 14.0, "Praya: a swell told to take two seconds is there after " + two (i / rate) + ", " + one (db (end / begins)) + " dB up; a fortepiano falls by " + one (-falls) + "; the wheel opens the whole orchestra by " + one (opens));
        }

        // ===== soft brass sits in the strings, loud brass stands over them; by the wheel and by touch
        {
            auto loud = [&] (int s, int key, float dyn, int from, int touch) { auto p = make ({ s }); set (*p, "size", 2); set (*p, "art", orch::longNotes); set (*p, "dyn", dyn); set (*p, "dynFrom", (float) from); const auto x = run (*p, 84000, { on (0, key, touch) }); return db (std::sqrt (rms (x[0], 36000, 84000) * rms (x[1], 36000, 84000))); };
            auto over = [&] (float dyn, int from, int touch) { double sum = 0.0; for (int k : { 0, 4, 8, 12 }) sum += loud (trumpets, 60 + k, dyn, from, touch) - loud (violinsOne, 69 + k, dyn, from, touch); return sum / 4.0; };
            const double soft = over (25, 1, 90), full = over (95, 1, 90), softly = over (60, 2, 25), hard = over (60, 2, 122);
            check (soft < -1.0 && full > 2.0 && softly < -1.0 && hard > 2.0, "Praya: soft, the trumpets are under the violins (" + one (soft) + " dB by the wheel, " + one (softly) + " by touch); loud, they are over them (" + one (full) + ", " + one (hard) + ")");
        }

        // ===== nobody hangs; the pedal; a rest is silence again
        {
            auto p = make(); set (*p, "size", 0); set (*p, "loose", 100); std::vector<Event> e; juce::Random r (2890); for (int k = 0; k < 150; ++k) { const int at = k * 600 + r.nextInt (300), n = 30 + r.nextInt (66); if (k % 6 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (10)) }); if (k % 17 == 0) e.push_back ({ at, M::controllerEvent (1, 64, k % 34 == 0 ? 127 : 0) }); e.push_back (on (at, n, 20 + r.nextInt (100))); e.push_back (off (at + 20 + r.nextInt (900), n)); } e.push_back ({ 92000, M::controllerEvent (1, 64, 0) });
            const int n = (int) rate * 18; const auto x = run (*p, n, e); const double end = peak (x, n - 24000, n); bool none = true; for (int s = 0; s < orch::numSections; ++s) none = none && playing (*p, s).empty();
            auto q = make ({ violas }); set (*q, "reverb", 0); const auto y = run (*q, 192000, { on (0, 60), { 1000, M::controllerEvent (1, 64, 127) }, off (20000, 60), { 96000, M::controllerEvent (1, 64, 0) } }); const double holds = db (rms (y[0], 60000, 90000) / rms (y[0], 12000, 20000)), goes = db (rms (y[0], 150000, 190000) / rms (y[0], 12000, 20000));
            check (end == 0.0 && none && holds > -6.0 && goes < -50.0, "Praya: after 150 short notes of every kind, with the pedal down and up, nobody is left playing and the rest is silence (" + juce::String (end) + "); the pedal holds a note (" + one (holds) + " dB) and lets it go (" + one (goes) + ")");
        }

        // ===== sections sent out and called back while it plays; the reverb; another size
        {
            auto p = make(); set (*p, "s10.on", 0); set (*p, "s12.on", 0); set (*p, "size", 0); const auto x = run (*p, 192000, { on (0, 55), on (0, 62), on (0, 67), on (0, 71) }, 480, [&] (int s) { if (s == 48000) set (*p, "s1.on", 0); if (s == 72000) set (*p, "reverb", 0); if (s == 96000) { set (*p, "reverb", 1); set (*p, "s1.on", 1); } if (s % 4800 == 0) juce::Thread::sleep (6); });
            const double usual = step (x, 24000, 47000), most = step (x, 47000, 192000); const bool back = ! playing (*p, violinsOne).empty();
            set (*p, "s10.on", 1); const bool came = until (*p, [&] { return ! playing (*p, trumpets).empty(); }); run (*p, 24000, {}, 480, {}, false); const double heard = it (*p).shown.level[trumpets].load();
            check (most < 2.5 * usual && back && came && heard > 0.001, "Praya: the first violins sent out and called back and the reverb off and on while a chord is held: no step larger than " + two (most / std::max (1.0e-12, usual)) + " times the sound's own; trumpets that were not there when it was opened come, and join the chord");
        }

        // ===== the picture and the keyboard, pressed
        {
            auto p = make(); p->setPlayConfigDetails (2, 2, rate, 480); p->prepareToPlay (rate, 480); std::unique_ptr<juce::Component> panel (it (*p).createPanel()); panel->setSize (1160, 672); auto* stage = panel->findChildWithID ("praya.stage"); auto* keys = panel->findChildWithID ("praya.keys"); bool found = stage != nullptr && keys != nullptr; int sent = 0; double note = -1.0; bool gone = false;
            juce::AudioBuffer<double> b (2, 480); juce::MidiBuffer none; auto go = [&] (int n) { for (int i = 0; i < n; ++i) { b.clear(); p->processBlock (b, none); } }; go (4);
            if (found)
            {
                auto event = [] (juce::Component* c, float x, float y) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, { x, y }, now, 1, false); };
                // every section is found somewhere on the stage, and comes back where it went
                std::set<int> seen; for (int y = 8; y < stage->getHeight(); y += 12) for (int x = 8; x < stage->getWidth(); x += 14) { std::array<bool, orch::numSections> was {}; for (int s = 0; s < orch::numSections; ++s) was[(size_t) s] = it (*p).isOn (s); stage->mouseDown (event (stage, (float) x, (float) y)); for (int s = 0; s < orch::numSections; ++s) if (was[(size_t) s] != it (*p).isOn (s)) { seen.insert (s); stage->mouseDown (event (stage, (float) x, (float) y)); if (was[(size_t) s] != it (*p).isOn (s)) found = false; } } sent = (int) seen.size();
                keys->mouseDown (event (keys, (float) keys->getWidth() * 0.5f, (float) keys->getHeight() - 4.0f)); go (6); const auto v = playing (*p, violas); note = v.empty() ? -1.0 : v.front(); keys->mouseUp (event (keys, 0.0f, 0.0f)); go (6); gone = playing (*p, violas).empty();
            }
            check (found && sent == orch::numSections && note >= 60.0 && note <= 72.0 && gone, "Praya: each of the thirteen is sent out and called back where it sits (" + juce::String (sent) + "), and the keyboard plays (" + one (note) + ")");
        }

        // ===== half a minute of anything: finite, never very loud, nothing allocated; what it costs
        {
            auto p = make(); constexpr int block = 256; p->setPlayConfigDetails (2, 2, rate, block); p->prepareToPlay (rate, block); juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi; midi.ensureSize (4096); juce::Random r (28900); long allocated = 0; double most = 0.0; bool finite = true;
            std::vector<juce::RangedAudioParameter*> params; for (auto* q : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            for (int k = 0; k < (int) (30.0 * rate / block); ++k)
            {
                if (k % 60 == 0) for (auto* rp : params) if (r.nextInt (5) == 0) rp->setValueNotifyingHost (r.nextFloat());
                midi.clear(); if (r.nextInt (5) == 0) { const int n = 20 + r.nextInt (80); midi.addEvent (r.nextInt (2) > 0 ? M::noteOn (1, n, (juce::uint8) (1 + r.nextInt (127))) : M::noteOff (1, n), r.nextInt (block)); } if (r.nextInt (500) == 0) midi.addEvent (M::allNotesOff (1), 0); if (r.nextInt (100) == 0) midi.addEvent (M::controllerEvent (1, 64, r.nextInt (128)), r.nextInt (block));
                b.clear(); { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (b, midi); allocated += tonkori::testalloc::count.load() - before; }
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const double v = b.getSample (c, i); finite = finite && std::isfinite (v); most = std::max (most, std::abs (v)); }
            }
            check (finite && allocated == 0 && most < 64.0, "Praya: half a minute of random settings, sections, sizes, rooms and notes: finite, " + one (db (most)) + " dBFS at the most, nothing allocated (" + juce::String (allocated) + ")");
            for (int size = 0; size < 3; ++size)
            {
                auto q = make(); set (*q, "size", (float) size); q->setPlayConfigDetails (2, 2, rate, 128); q->prepareToPlay (rate, 128); juce::AudioBuffer<double> x (2, 128); juce::MidiBuffer m; Blocks t; const int chord[] { 48, 55, 60, 64, 67, 72 };
                for (int k = 0; k < 3750; ++k) { x.clear(); m.clear(); if (k % 375 == 0) for (int n : chord) { const int s = (k / 375) % 3, w = (k / 375 + 2) % 3; if (k > 0) m.addEvent (M::noteOff (1, n + w * 2), 0); m.addEvent (M::noteOn (1, n + s * 2, (juce::uint8) 90), 0); } t.time ([&] { q->processBlock (x, m); }); }
                std::cout << "        " << orch::sizeNames[size] << ", a chord of six every second, in a room, 128 samples at a time, of one core: " << t.told (128000.0 / rate) << std::endl;
            }
        }

        // ===== in the engine: a chord, exported as soon as it is set
        {
            const auto dir = root.getChildFile ("praya"); dir.createDirectory(); auto edit = engine64test::newSession (engine, dir, "praya-path", 1); auto* t = te::getAudioTracks (*edit)[0]; fx::Praya* inside = nullptr; int right = 0; double before = 0.0, tailDb = 0.0;
            { auto proc = fx::create ("inst.praya"); juce::PluginDescription d; proc->fillInPluginDescription (d); if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, tonkori::plugins::Kind::instrument, 0); }
            for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* p = dynamic_cast<fx::Praya*> (ext->getAudioPluginInstance())) inside = p;
            const std::array<int, 4> keys { 48, 55, 64, 72 }; if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr)) for (int k : keys) clip->getSequence().addNote (k, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (4.0), 90, 0, nullptr);
            const auto file = dir.getChildFile ("orchestra.wav");
            if (inside != nullptr)
            {
                set (*inside, "vib", 0); set (*inside, "room", 3); set (*inside, "size", 2); set (*inside, "s13.on", 0);
                if (engine64test::renderIt (engine, *edit, file, 7.0)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                {
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); std::vector<double> x ((size_t) b.getNumSamples()); for (size_t i = 0; i < x.size(); ++i) x[i] = b.getSample (0, (int) i) + b.getSample (1, (int) i);
                    const double fs = r->sampleRate, beat = 60.0 / edit->tempoSequence.getTempo (0)->getBpm(); before = rms (x, 0, (int) (0.9 * beat * fs)); const int from = (int) (2.5 * beat * fs), end = (int) (5.05 * beat * fs);
                    if (from + 16384 < (int) x.size()) for (int k : { 36, 48, 55, 64, 72 }) right += db (std::abs (quintiletest::component (x, hzOf (k) * rate / fs, from, 16384)) / std::abs (quintiletest::component (x, hzOf (k) * std::exp2 (1.0 / 8.0) * rate / fs, from, 16384))) > 8.0;
                    if (end + (int) (0.6 * fs) < (int) x.size()) tailDb = db (rms (x, end + (int) (0.4 * fs), end + (int) (0.5 * fs)) / rms (x, (int) (4.3 * beat * fs), (int) (4.8 * beat * fs)));
                }
            }
            check (inside != nullptr && right == 5 && before < 1.0e-6 && tailDb > -50.0 && tailDb < 0.0, "Praya, in the engine: a symphony orchestra in a chapel, set and exported at once: the four notes of its chord are there and the basses' under them (" + juce::String (right) + "), nothing before them, and the chapel after them (" + one (tailDb) + " dB)"); dir.deleteRecursively();
        }
        tonkori::chelys::setLibraryFolderForTest ({}); tonkori::winds::setLibraryFolderForTest ({}); folder.deleteRecursively();
    }
}
