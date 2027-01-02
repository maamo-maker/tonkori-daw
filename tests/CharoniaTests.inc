// Included by EngineSelfTest.cpp, after DonaxTests.inc, whose engine and whose ways of measuring it uses. Group 288: Charonia, the brass
// (docs/CHARONIA.md). What DonaxTests.inc proves of the engine is not proved again; here is what the brass has of its own:
// - the seven in tune and on time, in all of their fourteen ways, whatever the host's blocks are, and nothing allocated;
// - valves and slides: which harmonic, and how much more tube; the rip that goes up through them;
// - the mutes: what each does to the sound, and that they go in without a click; fortepiano, and the swell that is as long as it is told;
// - the picture pressed, and a trombone's slide dragged; the recordings, from a release of their own; an export.

#include "../src/fx/Charonia.h"

namespace charoniatest
{
    namespace fx = tonkori::fx;
    namespace ch = tonkori::winds;
    namespace net = tonkori::net;
    using namespace chelystest;
    using donaxtest::it; using donaxtest::plain; using donaxtest::harmonic; using donaxtest::hzOf;
    enum { piccoloTrumpet, trumpet, horn, trombone, bassTrombone, tuba, contrabassTuba };
    enum { legato, longNotes, portato, marcato, fortepiano, swell, flutter, growl, lipTrill, staccato, doubleTongue, glissando, rip, fall };
    inline std::unique_ptr<fx::Processor> make (int kind) { auto p = fx::create ("inst.charonia"); set (*p, "instrument", (float) kind); return p; }
    inline const ch::Instrument& what (int kind) { return ch::instrumentAt (ch::numWoodwinds + kind); }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto folder = root.getChildFile ("charonia-recordings"); folder.deleteRecursively(); ch::setLibraryFolderForTest (folder);

        // ===== what it is, and its silence; the small sets
        {
            auto p = fx::create ("inst.charonia"); juce::PluginDescription d; p->fillInPluginDescription (d); const auto x = run (*p, 48000, {}); bool all = true;
            for (int k = ch::horn; k < ch::bores; ++k) { const auto b = ch::smallBank ((ch::Bore) k); all = all && b != nullptr && b->bore == k && b->small && b->notes >= 30; }
            check (d.isInstrument && d.category == "Winds & Brass" && p->acceptsMidi() && p->processesInDouble() && p->getLatencySamples() == 0 && peak (x, 0, 48000) == 0.0 && ! it (*p).playsFull() && all,
                   "Charonia: an instrument among Winds & Brass, 64-bit, no delay, silent to the bit until it is played, with four small sets that come with the app, all whole");
        }

        // ===== in tune, and louder and brighter as it is blown
        {
            juce::StringArray wrong, bad; double worst = 0.0;
            for (int k = 0; k < ch::numBrass; ++k)
            {
                const auto& w = what (k);
                for (int n = 0; n < 5; ++n) { const int key = w.lowest + 1 + n * (w.highest - w.lowest - 2) / 4; auto p = make (k); plain (*p); set (*p, "art", longNotes); const double c = cents (run (*p, 72000, { on (0, key) })[0], hzOf (key), 30000, 32768); worst = std::max (worst, std::abs (c)); if (std::abs (c) > 2.0) wrong.add (juce::String (w.name) + " " + juce::String (key) + ": " + one (c)); }
                const int key = w.lowest + (w.highest - w.lowest) / 2; std::array<double, 3> loud {}, bright {};
                for (int i = 0; i < 3; ++i) { auto p = make (k); plain (*p); const auto x = run (*p, 72000, { { 0, M::controllerEvent (1, 1, 20 + 50 * i) }, on (1, key) }); loud[(size_t) i] = db (rms (x[0], 36000, 72000)); bright[(size_t) i] = brightness (x[0], hzOf (key), 36000, 32768); }
                if (! (loud[1] > loud[0] + 2.0 && loud[2] > loud[1] + 2.0 && bright[2] > bright[0] * 1.3)) bad.add (juce::String (w.name) + ": " + one (loud[0]) + ", " + one (loud[1]) + ", " + one (loud[2]) + " dB, " + two (bright[0]) + " to " + two (bright[2]));
            }
            check (wrong.isEmpty() && bad.isEmpty(), "Charonia: thirty-five notes of the seven are in tune (within " + one (worst) + " cents), and the wheel makes each louder step by step and a good deal brighter" + nomostest::list (wrong) + nomostest::list (bad));
        }

        // ===== on time, and the host's blocks change nothing, with a mute in and every way of playing
        {
            juce::StringArray late; for (int a = 0; a < fx::WindFamily::ways; ++a)
            {
                auto p = make (trumpet); set (*p, "art", (float) a); set (*p, "reverb", 0); const auto x = run (*p, 9600, { on (1237, 70) }); int first = 1237; while (first < 9600 && x[0][(size_t) first] == 0.0 && x[1][(size_t) first] == 0.0) ++first;
                if (first > 1239 || peak (x, 0, 1237) != 0.0) late.add (juce::String (fx::Charonia::brass().names[(size_t) a]) + " by " + juce::String (first - 1237));
            }
            check (late.isEmpty(), "Charonia: a note at sample 1,237 sounds from there and not before, in all fourteen articulations" + nomostest::list (late));
            auto busy = [] (int low, int span, double fs) { std::vector<Event> e; juce::Random r (288); for (int k = 0, at = 50; k < 70; ++k) { const int key = low + r.nextInt (span); if (k % 6 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (14)) }); e.push_back (on (at, key, 20 + r.nextInt (100))); e.push_back (off (at + 300 + r.nextInt ((int) (fs * 0.17)), key)); at += r.nextInt ((int) (fs * 0.06)); } std::stable_sort (e.begin(), e.end(), [] (const Event& x, const Event& y) { return x.at < y.at; }); return e; };
            auto how = [&] (int kind, int block, int players, int chords, int mute, double fs) { auto p = make (kind); const auto& w = what (kind); set (*p, "players", (float) players); set (*p, "chords", (float) chords); set (*p, "mute", (float) mute); return run (*p, (int) (fs * 2.5), busy (w.lowest, w.highest - w.lowest, fs), block, {}, true, fs); };
            const double a = apart (how (trumpet, 64, 1, 0, 2, 48000), how (trumpet, 1000, 1, 0, 2, 48000)), b = apart (how (trombone, 37, 4, 0, 0, 48000), how (trombone, 512, 4, 0, 0, 48000)), c = apart (how (horn, 64, 1, 1, 3, 96000), how (horn, 480, 1, 1, 3, 96000));
            check (a < 1.0e-9 && b < 1.0e-9 && c < 1.0e-9, "Charonia: in seventy notes of every kind the host's block size changes nothing: a trumpet with a harmon mute (to " + one (db (a)) + " dBFS), four trombones (" + one (db (b)) + "), stopped horns in chords at 96 kHz (" + one (db (c)) + ")");
        }

        // ===== valves and slides; the rip
        {
            auto as = [] (int kind, int note) { const auto b = ch::blownAs (what (kind), note); return std::pair { b.harmonic, b.longer }; }; using P = std::pair<int, int>;
            const bool right = as (trumpet, 60) == P { 2, 0 } && as (trumpet, 74) == P { 5, 2 } && as (trumpet, 54) == P { 2, 6 } && as (trombone, 58) == P { 4, 0 } && as (trombone, 57) == P { 4, 1 } && as (trombone, 34) == P { 1, 0 } && as (trombone, 40) == P { 2, 6 } && as (horn, 65) == P { 8, 0 } && as (tuba, 41) == P { 2, 0 };
            bool tuned = true; for (int k = 0; k < ch::numBrass; ++k) for (int n = what (k).lowest; n <= what (k).highest; ++n) { const auto b = ch::blownAs (what (k), n); const double at = what (k).pedal + 12.0 * std::log2 ((double) b.harmonic) - b.longer; tuned = tuned && std::abs (at - n) < 0.65 && b.harmonic != 7 && b.harmonic != 11; }
            check (right && tuned, "Charonia: every note of the seven is a harmonic of a tube no longer than its valves or its slide can make it, and the seventh and the eleventh are left alone: a trumpet's D5 is the fifth with the first valve, a trombone's B flat 3 the fourth in first position");
            auto p = make (horn); plain (*p); set (*p, "art", rip); const auto x = run (*p, 48000, { on (0, 65) }); auto at = [&] (double semis, int from) { return std::abs (quintiletest::component (x[0], hzOf (65) * std::exp2 (semis / 12.0), from, 2048)); };
            const double low = db (at (-12.0, 200) / at (-12.0, 20000)), there = db (at (0.0, 20000) / at (-12.0, 20000)); check (low > 20.0 && there > 20.0, "Charonia: a rip begins an octave under the note (the lower one is there " + one (low) + " dB stronger than afterwards) and ends on it");
        }

        // ===== the mutes, in and out while a note is held; fortepiano, and the swell
        {
            auto with = [&] (int mute) { auto p = make (trumpet); plain (*p); set (*p, "art", longNotes); set (*p, "mute", (float) mute); return run (*p, 72000, { on (0, 69) })[0]; };
            const auto open = with (0), straight = with (1), harmon = with (2); auto moved = [&] (const std::vector<double>& x, int h) { return harmonic (x, 440.0, h) - harmonic (open, 440.0, h); };
            const double a = moved (straight, 1), b = moved (straight, 8), c = moved (harmon, 3), d = moved (harmon, 12);
            check (a < -12.0 && b > 0.0 && c < -18.0 && d > 0.0, "Charonia: a straight mute takes the bottom from a trumpet's A4 and leaves the top (" + one (a) + " dB at 440 Hz, +" + one (b) + " at 3.5 kHz); a harmon mute hollows it (" + one (c) + " dB at 1.3 kHz, +" + one (d) + " at 5.3)");
            auto p = make (trombone); plain (*p); set (*p, "art", longNotes); const auto x = run (*p, 192000, { on (0, 58) }, 480, [&] (int s) { if (s == 48000) set (*p, "mute", 1); if (s == 96000) set (*p, "mute", 2); if (s == 144000) set (*p, "mute", 0); });
            const double usual = std::max (step (x, 24000, 47000), std::max (step (x, 80000, 95000), step (x, 130000, 143000))), most = step (x, 47000, 190000); check (most < 1.6 * usual, "Charonia: mutes put in, changed and taken out while a note is held: no step larger than " + two (most / usual) + " times the sound's own");
            auto f = make (trumpet); plain (*f); set (*f, "art", fortepiano); const auto y = run (*f, 72000, { on (0, 69) }); const double falls = db (rms (y[0], 36000, 72000) / rms (y[0], 2400, 4800));
            auto rises = [&] (double seconds) { auto q = make (horn); plain (*q); set (*q, "dyn", 80); set (*q, "art", swell); set (*q, "swell", (float) seconds); const auto z = run (*q, 240000, { on (0, 60) }); const double end = rms (z[0], 200000, 240000); int i = 0; while (i < 238000 && rms (z[0], i, i + 960) < end * 0.89) i += 480; return std::pair { (double) i / rate, db (end / rms (z[0], 4800, 9600)) }; };
            const auto r1 = rises (1.0), r3 = rises (3.0); check (falls < -6.0 && std::abs (r1.first - 1.0) < 0.2 && std::abs (r3.first - 3.0) < 0.5 && r1.second > 12.0, "Charonia: a fortepiano falls by " + one (-falls) + " dB; a swell told to take one second is there after " + two (r1.first) + ", and told three after " + two (r3.first) + ", " + one (r1.second) + " dB louder than it began");
        }

        // ===== the picture: pressed, and the slide dragged
        {
            juce::StringArray wrong;
            for (int k : { (int) trumpet, (int) horn, (int) trombone, (int) tuba })
            {
                auto p = make (k); p->setPlayConfigDetails (2, 2, rate, 480); p->prepareToPlay (rate, 480); std::unique_ptr<juce::Component> panel (it (*p).createPanel()); panel->setSize (1160, 664); auto* stage = panel->findChildWithID ("charonia.stage"); if (stage == nullptr) { wrong.add ("no picture"); continue; }
                juce::AudioBuffer<double> b (2, 480); juce::MidiBuffer none; auto go = [&] (int n) { for (int i = 0; i < n; ++i) { b.clear(); p->processBlock (b, none); } }; auto event = [&] (float x, float y) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, stage, stage, now, { x, y }, now, 1, false); };
                const float h = (float) stage->getHeight(), w = (float) stage->getWidth(); auto now = [&] { return it (*p).shown.state.load() > 0 ? (double) it (*p).shown.note.load() : -1.0; };
                stage->mouseDown (event (30.0f, h - 20.0f)); go (12); const double low = now(); stage->mouseUp (event (30.0f, h - 20.0f)); go (120); stage->mouseDown (event (30.0f, h - 120.0f)); go (12); const double up = now();
                stage->mouseDrag (event (w * 0.97f, h - 120.0f)); go (40); const double longer = now(); stage->mouseUp (event (w * 0.97f, h - 120.0f)); go (120); const double end = now();
                if (! (std::abs (low - (what (k).pedal + 12.0)) < 0.5 && up > low + 5.0 && std::abs (longer - (up - 6.0)) < 0.5 && end < 0.0)) wrong.add (juce::String (what (k).name) + ": " + one (low) + ", " + one (up) + ", " + one (longer) + ", " + one (end));
            }
            check (wrong.isEmpty(), "Charonia: in the picture the lowest place is the second harmonic, higher up a higher one, and dragged to the far side the valves or the slide take it down by six semitones" + nomostest::list (wrong));
        }

        // ===== half a minute of anything: finite, never very loud, nothing allocated; short notes never hang
        {
            auto p = fx::create ("inst.charonia"); constexpr int block = 256; p->setPlayConfigDetails (2, 2, rate, block); p->prepareToPlay (rate, block); juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi; midi.ensureSize (4096); juce::Random r (28800); long allocated = 0; double most = 0.0; bool finite = true;
            std::vector<juce::RangedAudioParameter*> params; for (auto* q : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            for (int k = 0; k < (int) (30.0 * rate / block); ++k)
            {
                if (k % 40 == 0) for (auto* rp : params) if (r.nextInt (4) == 0) rp->setValueNotifyingHost (r.nextFloat());
                midi.clear(); if (r.nextInt (6) == 0) { const int n = 20 + r.nextInt (80); midi.addEvent (r.nextInt (3) > 0 ? M::noteOn (1, n, (juce::uint8) (1 + r.nextInt (127))) : M::noteOff (1, n), r.nextInt (block)); } if (r.nextInt (900) == 0) midi.addEvent (M::allNotesOff (1), 0);
                b.clear(); { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (b, midi); allocated += tonkori::testalloc::count.load() - before; }
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const double v = b.getSample (c, i); finite = finite && std::isfinite (v); most = std::max (most, std::abs (v)); }
            }
            auto q = make (trombone); set (*q, "players", 4); set (*q, "loose", 100); std::vector<Event> e; for (int k = 0; k < 120; ++k) { const int at = k * 700 + r.nextInt (300), n = 40 + r.nextInt (30); if (k % 8 == 0) e.push_back ({ at, M::controllerEvent (1, 32, 1 + r.nextInt (14)) }); e.push_back (on (at, n, 20 + r.nextInt (100))); e.push_back (off (at + 20 + r.nextInt (200), n)); } const int n = (int) rate * 16; const double end = peak (run (*q, n, e), n - 24000, n);
            check (finite && allocated == 0 && most < 32.0 && end == 0.0, "Charonia: half a minute of random settings, instruments, mutes, rooms and notes: finite, " + one (db (most)) + " dBFS at the most, nothing allocated (" + juce::String (allocated) + "); after 120 very short notes of every kind the rest is silence (" + juce::String (end) + ")");
        }

        // ===== the full recordings, from a release of their own, into a folder of their own
        {
            int bytes = 0; const char* data = nullptr; for (int i = 0; i < TonkoriCharonia::namedResourceListSize; ++i) if (juce::String (TonkoriCharonia::originalFilenames[i]) == "trumpet-small.charonia") data = TonkoriCharonia::getNamedResource (TonkoriCharonia::namedResourceList[i], bytes);
            tonkori::Sha256 h; h.add (data, (size_t) bytes); const auto sum = h.finish(); juce::MemoryInputStream in (data, (size_t) bytes, false); juce::String why; const auto bank = tonkori::chelys::unpack (in, why); const auto was = ch::recordingsOf (ch::trumpet); juce::StringArray asked;
            net::StandIns si; si.open = [&] (const juce::URL& u, const juce::URL::InputStreamOptions&) -> std::unique_ptr<juce::InputStream> { asked.add (u.toString (false)); return std::make_unique<juce::MemoryInputStream> (data, (size_t) bytes, true); }; net::setStandIns (si);
            ch::setRecordingsForTest (ch::trumpet, { "trumpet.charonia", bytes, (juce::int64) bank.size(), sum.toRawUTF8() }); auto& shop = ch::Workshop::get(); using State = ch::Workshop::State; auto p = make (trumpet); run (*p, 4800, { on (0, 69) }); const bool small = ! it (*p).playsFull();
            shop.fetch (ch::trumpet); until (*p, [&] { const auto s = shop.seen (ch::trumpet).state; return s == State::here || s == State::failed; }, 60000); const bool took = until (*p, [&] { return it (*p).playsFull(); }); auto q = make (piccoloTrumpet); run (*q, 480, {}); const bool opened = it (*q).playsFull(); q.reset(); const bool gone = shop.remove (ch::trumpet), back = until (*p, [&] { return ! it (*p).playsFull(); });
            ch::setLibraryFolderForTest ({}); const bool own = ch::libraryFolder (true).getFileName() == "Charonia" && ch::libraryFolder (false).getFileName() == "Donax"; ch::setLibraryFolderForTest (folder);
            check (small && took && opened && gone && back && own && asked.size() >= 1 && asked[0].contains ("maamo-maker/tonkori-daw/releases/download/charonia-v1/trumpet.charonia"), "Charonia: the full recordings come from the release charonia-v1 into a folder of their own, are taken up by a trumpet that is open and by a piccolo trumpet, and let go of again");
            net::setStandIns ({}); ch::setRecordingsForTest (ch::trumpet, was);
        }

        // ===== in the engine: an instrument, a mute, a room and a chord, exported at once
        {
            const auto dir = root.getChildFile ("charonia"); dir.createDirectory(); auto edit = engine64test::newSession (engine, dir, "charonia-path", 1); auto* t = te::getAudioTracks (*edit)[0]; fx::Charonia* inside = nullptr; int right = 0; double before = 0.0;
            { auto proc = fx::create ("inst.charonia"); juce::PluginDescription d; proc->fillInPluginDescription (d); if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, tonkori::plugins::Kind::instrument, 0); }
            for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* p = dynamic_cast<fx::Charonia*> (ext->getAudioPluginInstance())) inside = p;
            const std::array<int, 4> keys { 53, 57, 60, 65 }; if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr)) for (int k : keys) clip->getSequence().addNote (k, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (4.0), 90, 0, nullptr);
            const auto file = dir.getChildFile ("brass.wav");
            if (inside != nullptr)
            {
                set (*inside, "instrument", horn); set (*inside, "chords", 1); set (*inside, "room", 1); set (*inside, "vib", 0); set (*inside, "inton", 0);
                if (engine64test::renderIt (engine, *edit, file, 6.0)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                {
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); std::vector<double> x ((size_t) b.getNumSamples()); for (size_t i = 0; i < x.size(); ++i) x[i] = b.getSample (0, (int) i);
                    const double fs = r->sampleRate, beat = 60.0 / edit->tempoSequence.getTempo (0)->getBpm(); before = rms (x, 0, (int) (0.9 * beat * fs)); const int from = (int) (2.5 * beat * fs);
                    if (from + 16384 < (int) x.size()) for (int k : keys) right += db (std::abs (quintiletest::component (x, hzOf (k) * rate / fs, from, 16384)) / std::abs (quintiletest::component (x, hzOf (k) * std::exp2 (1.0 / 24.0) * rate / fs, from, 16384))) > 12.0;
                }
            }
            check (inside != nullptr && right == 4 && before < 1.0e-6, "Charonia, in the engine: four horns in a chamber hall, chosen and exported at once: each of the chord's four notes is there (" + juce::String (right) + "), and nothing before them"); dir.deleteRecursively();
        }
        ch::setLibraryFolderForTest ({}); folder.deleteRecursively();
    }
}
