// Included by EngineSelfTest.cpp. Group 245: Yenisei, the throat singer, and Yenisei Mouth, the same mouth for any sound.
// Measured on what comes out:
// - the drone's harmonics are where the note says, and the one that sings stands clear of its neighbours (sygyt), more
//   the higher the Focus; what sings is the hand's, the keys' or the wave's choice, on the session's own time;
// - the styles: an octave under (kargyraa), the shake (borbangnadyr), the gallop on the beat (ezengileer), all about as loud;
// - the effect: a buzz put through it sings the same harmonic, noise rings it, silence stays silence;
// - one to three singers, the voice begins and ends, nothing is allocated, the same take twice;
// - and in the engine, Nomos in front of it: the overtones it is asked for are the overtones it sings.

#include "fx/YeniseiDsp.h"

namespace yeniseitest
{
    namespace fx = tonkori::fx;
    namespace ye = tonkori::fx::yenisei;
    using M = juce::MidiMessage;
    using nomostest::Head;
    constexpr double rate = 48000.0;
    inline void set (fx::Processor& p, const juce::String& id, float v) { quintiletest::set (p, id, v); }

    /** n samples of it; keys at their samples (minus: lifted); `in` fills what comes in. Left channel. */
    inline std::vector<double> run (fx::Processor& p, int n, std::vector<std::pair<int, int>> keys = {}, std::function<double (int)> in = {}, bool playing = false, std::function<void (int)> each = {}, int block = 480)
    {
        Head head; head.playing = playing; p.setPlayConfigDetails (2, 2, rate, block); p.prepareToPlay (rate, block); p.setPlayHead (&head);
        juce::AudioBuffer<double> b (2, block); juce::MidiBuffer midi; std::vector<double> out ((size_t) n);
        for (int s = 0; s < n; s += block)
        {
            const int len = std::min (block, n - s); b.setSize (2, len, false, false, true); b.clear(); midi.clear();
            if (in) for (int i = 0; i < len; ++i) { const double v = in (s + i); b.setSample (0, i, v); b.setSample (1, i, v); }
            for (auto& k : keys) if (k.first >= s && k.first < s + len) midi.addEvent (k.second > 0 ? M::noteOn (1, k.second, (juce::uint8) 100) : M::noteOff (1, -k.second), k.first - s);
            p.processBlock (b, midi); for (int i = 0; i < len; ++i) out[(size_t) (s + i)] = b.getSample (0, i);
            if (each) each (s + len); head.ppq += len / 24000.0;
        }
        p.setPlayHead (nullptr); return out;
    }
    /** How loud it is near f (Hann window, the best of a few bins round it). */
    inline double at (const std::vector<double>& x, double f, int from, int len, double spread = 0.004)
    {
        double best = 0.0;
        for (int k = -3; k <= 3; ++k) best = std::max (best, std::abs (quintiletest::component (x, f * (1.0 + spread * k / 3.0), from, len)));
        return best;
    }
    inline double rms (const std::vector<double>& x, int from, int len) { double s = 0.0; for (int i = from; i < from + len; ++i) s += x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / len); }
    inline double db (double v) { return 20.0 * std::log10 (std::max (1.0e-12, v)); }
    inline juce::String one (double v) { return tonkori::numbers::fixed (v, 1); }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const double f0 = ye::noteHz (45);       // A2, 110 Hz
        // ===== by hand: each harmonic asked for stands clear of its neighbours; between two it slides
        {
            juce::StringArray bad; double least = 1e9;
            for (int n : { 6, 8, 9, 10, 12, 13 })
            {
                auto p = fx::create ("inst.yenisei"); set (*p, "song", 2); set (*p, "overtone", (float) n); set (*p, "drone", 45); set (*p, "breath", 0);
                const auto x = run (*p, 72000, { { 0, 45 } }); const double me = db (at (x, n * f0, 24000, 32768)), side = std::max (db (at (x, (n - 1) * f0, 24000, 32768)), db (at (x, (n + 1) * f0, 24000, 32768)));
                least = std::min (least, me - side); if (me - side < 12.0 || me < db (at (x, 3 * f0, 24000, 32768))) bad.add (juce::String (n) + ": " + one (me - side) + " dB");
            }
            check (bad.isEmpty(), "Yenisei: sygyt sings the harmonic it is given, at least " + one (least) + " dB over the ones beside it and over the drone's third" + nomostest::list (bad));
            auto clear = [&] (float focus) { auto p = fx::create ("inst.yenisei"); set (*p, "song", 2); set (*p, "overtone", 9); set (*p, "drone", 45); set (*p, "breath", 0); set (*p, "focus", focus); const auto x = run (*p, 72000, { { 0, 45 } }); return db (at (x, 9 * f0, 24000, 32768)) - db (at (x, 10 * f0, 24000, 32768)); };
            const double a = clear (20), b = clear (60), c = clear (95);
            check (a + 3 < b && b + 3 < c, "Yenisei: the higher the Focus the more it whistles: the ninth stands " + one (a) + ", " + one (b) + " and " + one (c) + " dB over the tenth at 20, 60 and 95 %");
        }

        // ===== the keys: the lowest is the drone, in the octave from Drone; one above asks for an overtone, whatever its octave
        {
            auto p = fx::create ("inst.yenisei"); set (*p, "song", 1); set (*p, "drone", 41); juce::StringArray got; bool ok = true;
            // over C: G is the 6th or 12th, C the 8th, D the 9th, E the 10th, A flat the nearest to the 13th
            for (auto [key, want] : std::initializer_list<std::pair<int, int>> { { 67, 6 }, { 72, 8 }, { 74, 9 }, { 76, 10 }, { 80, 13 }, { 62, 9 }, { 88, 10 } }) { run (*p, 9600, { { 0, 36 }, { 100, key } }); const auto s = fx::yeniseiSings (*p); got.add (juce::String (s.second)); ok = ok && s.second == want && std::abs (s.first - ye::noteHz (48)) < 0.5; }
            set (*p, "hold", 1); set (*p, "drone", 43); run (*p, 9600, { { 0, 86 } }); const auto s = fx::yeniseiSings (*p); const bool held = std::abs (s.first - ye::noteHz (43)) < 0.5 && s.second == 12;
            check (ok && held, "Yenisei: over a low C, the keys G C D E A-flat D E ask for harmonics " + got.joinIntoString (" ") + "; with the drone held on G, a high D is its twelfth");
        }

        // ===== the wave: read in steps on the session's time, its height a rung of the ladder
        {
            auto p = fx::create ("inst.yenisei"); set (*p, "wave", 98); set (*p, "frame", 40); set (*p, "cycle", 3); set (*p, "step", 8); juce::StringArray wrong; int seen = 0;
            run (*p, 96000, { { 0, 45 } }, {}, true, [&] (int end)
            {
                const double q = (end - 480) / 24000.0 + 0.012, step = std::floor (q / 0.5) * 0.5; if (q - step < 0.03 || step + 0.5 - q < 0.03) return;
                const auto& l = ye::ladders[0]; const int want = l.step[(size_t) juce::jlimit (0, l.count - 1, (int) std::floor ((0.5 + 0.5 * fx::nomos::waveAt (98, 0.4, step / 4.0)) * l.count * 0.9999))];
                ++seen; if (fx::yeniseiSings (*p).second != want) wrong.add (one (q) + ": " + juce::String (fx::yeniseiSings (*p).second) + " for " + juce::String (want));
            });
            check (seen > 100 && wrong.isEmpty(), "Yenisei: the wave picks the overtone, step by step, where the session is (" + juce::String (seen) + " looks in a bar)" + nomostest::list (wrong));
        }

        // ===== the styles
        {
            auto voice = [&] (int style, int n = 96000) { auto p = fx::create ("inst.yenisei"); set (*p, "style", (float) style); set (*p, "song", 2); set (*p, "overtone", 8); set (*p, "drone", 45); set (*p, "breath", 0); return run (*p, n, { { 0, 45 } }, {}, true); };
            std::vector<std::vector<double>> v; for (int s = 0; s < ye::styles; ++s) v.push_back (voice (s));
            const double under = db (at (v[ye::kargyraa], 0.5 * f0, 48000, 32768)) - db (at (v[ye::kargyraa], f0, 48000, 32768)), none = db (at (v[ye::sygyt], 0.5 * f0, 48000, 32768)) - db (at (v[ye::sygyt], f0, 48000, 32768));
            check (under > -14.0 && none < -40.0, "Yenisei: kargyraa sounds an octave under its note (" + one (under) + " dB beside it), sygyt does not (" + one (none) + " dB)");
            // the ninth harmonic, which the shake reaches for, comes and goes; the eighth in the gallop beats with the quarter
            auto wobble = [&] (const std::vector<double>& x, double f, double hz) { double re = 0, im = 0, sum = 0; int n = 0; for (int k = 48000; k + 1536 < 96000; k += 240) { const double a = std::abs (quintiletest::component (x, f, k, 1536)), t = k / rate; re += a * std::cos (ye::twoPi * hz * t); im += a * std::sin (ye::twoPi * hz * t); sum += a; ++n; } return 2.0 * std::hypot (re, im) / std::max (1.0e-9, sum); };
            const double shaken = wobble (v[ye::borbangnadyr], 9 * f0, 6.6), still = wobble (v[ye::sygyt], 9 * f0, 6.6), ride = wobble (v[ye::ezengileer], 8 * f0, 2.0), calm = wobble (v[ye::sygyt], 8 * f0, 2.0);
            check (shaken > 0.4 && still < 0.15, "Yenisei: borbangnadyr shakes to the next harmonic six or seven times a second (" + one (100 * shaken) + " %, sygyt " + one (100 * still) + " %)");
            check (ride > 0.3 && calm < 0.1, "Yenisei: ezengileer beats in time with the session (" + one (100 * ride) + " % at the quarter, sygyt " + one (100 * calm) + " %)");
            double lo = 1e9, hi = -1e9; for (auto& x : v) { const double l = db (rms (x, 48000, 48000)); lo = std::min (lo, l); hi = std::max (hi, l); }
            check (hi - lo < 4.0 && hi < -10.0, "Yenisei: the five styles are within " + one (hi - lo) + " dB of each other");
        }

        // ===== the voice begins and ends, to silence; one, two and three singers; the same take twice; its level holds from note to note
        {
            auto p = fx::create ("inst.yenisei"); set (*p, "release", 100); const auto x = run (*p, 144000, { { 0, 45 }, { 48000, -45 } }); double after = 0.0; for (int i = 120000; i < 144000; ++i) after = std::max (after, std::abs (x[(size_t) i])); double jump = 0.0; for (size_t i = 1; i < 2400; ++i) jump = std::max (jump, std::abs (x[i] - x[i - 1]));
            const auto again = run (*p, 144000, { { 0, 45 }, { 48000, -45 } }); juce::StringArray loud; double lo = 1e9, hi = -1e9; for (int s = 1; s <= 3; ++s) { set (*p, "singers", (float) s); const double l = db (rms (run (*p, 96000, { { 0, 45 } }), 48000, 48000)); loud.add (one (l)); lo = std::min (lo, l); hi = std::max (hi, l); }
            check (after == 0.0 && jump < 0.2 && x == again && hi - lo < 4.0, "Yenisei: a note begins softly (" + tonkori::numbers::fixed (jump, 3) + ") and ends in silence (" + juce::String (after) + "), the same twice" + (x == again ? "" : " (it is not)") + "; one, two and three singers are about as loud (" + loud.joinIntoString (", ") + " dB)");
        }

        // ===== the effect: a buzz in, its ninth harmonic out; noise in, the same place rings; silence in, silence out
        {
            auto p = fx::create ("fx.yenisei"); set (*p, "song", 2); set (*p, "overtone", 9); set (*p, "drone", 45);
            auto buzz = [&] (int i) { double s = 0.0; const double t = i / rate; for (int k = 1; k <= 60; ++k) s += std::sin (ye::twoPi * k * f0 * t) / k; return 0.2 * s; };
            const auto x = run (*p, 72000, {}, buzz); const double me = db (at (x, 9 * f0, 24000, 32768)) - std::max (db (at (x, 8 * f0, 24000, 32768)), db (at (x, 10 * f0, 24000, 32768)));
            juce::Random r (245); const auto y = run (*p, 144000, {}, [&] (int) { return 0.2 * (r.nextDouble() * 2.0 - 1.0); }); double ring = 0.0, away = 0.0; for (int k = 0; k < 12; ++k) { ring += at (y, 9 * f0, 24000 + k * 9000, 16384); away += at (y, 7.5 * f0, 24000 + k * 9000, 16384); }
            const auto z = run (*p, 24000); double quiet = 0.0; for (double v : z) quiet = std::max (quiet, std::abs (v));
            check (me > 12.0 && db (ring / away) > 14.0 && quiet == 0.0, "Yenisei Mouth: a buzz on A comes out singing its ninth harmonic (" + one (me) + " dB clear), noise rings it (" + one (db (ring / away)) + " dB over the noise beside it), silence stays silence");
            set (*p, "style", ye::kargyraa); const auto g = run (*p, 72000, {}, buzz); const double under = db (at (g, 0.5 * f0, 24000, 32768)) - db (at (g, f0, 24000, 32768)); check (under > -16.0, "Yenisei Mouth: kargyraa puts an octave under a buzz (" + one (under) + " dB beside it)");
            set (*p, "style", ye::sygyt); set (*p, "song", 1); const auto k = run (*p, 24000, { { 100, 64 } }, buzz); check (fx::yeniseiSings (*p).second == 6 || fx::yeniseiSings (*p).second == 12, "Yenisei Mouth: a note sent to it chooses the overtone (an E over A: the " + juce::String (fx::yeniseiSings (*p).second) + "th)");
        }

        // ===== 64-bit inside: a change of 1e-12 in what comes in comes out in proportion; and in a 32-bit host only the edges are 32-bit
        {
            auto p = fx::create ("fx.yenisei"); set (*p, "song", 2); set (*p, "drone", 45); auto hum = [&] (int i) { return 0.25 * std::sin (ye::twoPi * 8 * f0 * i / rate); };
            const auto a = run (*p, 24000, {}, hum), b = run (*p, 24000, {}, [&] (int i) { return hum (i) * (1.0 + 1.0e-12); }); double most = 0.0, moved = 0.0; for (size_t i = 12000; i < a.size(); ++i) { most = std::max (most, std::abs (a[i])); moved = std::max (moved, std::abs (b[i] - a[i])); }
            auto narrow = [&] (const char* id) { auto q = fx::create (id); set (*q, "song", 2); set (*q, "drone", 45); q->setPlayConfigDetails (2, 2, rate, 480); q->prepareToPlay (rate, 480); std::vector<double> x (24000); juce::AudioBuffer<float> f (2, 480); juce::MidiBuffer m; for (int s = 0; s < 24000; s += 480) { m.clear(); if (s == 0) m.addEvent (M::noteOn (1, 45, (juce::uint8) 100), 0); for (int i = 0; i < 480; ++i) for (int c = 0; c < 2; ++c) f.setSample (c, i, (float) hum (s + i)); q->processBlock (f, m); for (int i = 0; i < 480; ++i) x[(size_t) (s + i)] = f.getSample (0, i); } return x; };
            auto q = fx::create ("inst.yenisei"); set (*q, "song", 2); set (*q, "drone", 45); const auto wide = run (*q, 24000, { { 0, 45 } }), thin = narrow ("inst.yenisei"), thinMouth = narrow ("fx.yenisei"); double r1 = 0.0, r2 = 0.0; for (size_t i = 0; i < 24000; ++i) { r1 = std::max (r1, std::abs (wide[i] - thin[i])); r2 = std::max (r2, std::abs (a[i] - thinMouth[i])); }
            check (moved > 0.3e-12 * most && moved < 3.0e-12 * most && db (r1) < -140.0 && db (r2) < -120.0 && q->processesInDouble() && p->processesInDouble(), "Yenisei: 64-bit inside: a change of 1e-12 comes through in proportion (" + juce::String (moved / most * 1.0e12, 2) + "e-12); with 32 bits only at the edges the voice differs by " + one (db (r1)) + " dBFS and the mouth, whose input is 32-bit too, by " + one (db (r2)));
        }

        // ===== a minute of anything: finite, never loud, nothing allocated
        for (auto* id : { "inst.yenisei", "fx.yenisei" })
        {
            auto p = fx::create (id); Head head; p->setPlayConfigDetails (2, 2, rate, 256); p->prepareToPlay (rate, 256); p->setPlayHead (&head); juce::AudioBuffer<double> b (2, 256); juce::MidiBuffer midi; midi.ensureSize (4096); juce::Random r (2450); long allocated = 0; double most = 0.0; bool finite = true;
            std::vector<juce::RangedAudioParameter*> params; for (auto* q : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            for (int k = 0; k < (int) (30.0 * rate / 256); ++k)
            {
                if (k % 40 == 0) for (auto* rp : params) if (r.nextInt (3) == 0) rp->setValueNotifyingHost (r.nextFloat());
                midi.clear(); if (r.nextInt (10) == 0) { const int n = 30 + r.nextInt (50); midi.addEvent (r.nextBool() ? M::noteOn (1, n, (juce::uint8) 100) : M::noteOff (1, n), r.nextInt (256)); }
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, 0.25 * (r.nextDouble() * 2.0 - 1.0));
                { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (b, midi); allocated += tonkori::testalloc::count.load() - before; }
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) { const double v = b.getSample (c, i); finite = finite && std::isfinite (v); most = std::max (most, std::abs (v)); } head.ppq += 256 / 24000.0;
            }
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 30000.0; p->setPlayHead (nullptr);
            check (finite && allocated == 0 && most < 8.0 && took < 0.5, juce::String (id) + ": half a minute of random settings and notes: finite, " + one (db (most)) + " dBFS at the most, nothing allocated (" + juce::String (allocated) + "), " + one (100.0 * took) + " % of the time it takes to play");
        }

        // ===== in the engine: Nomos in front of it, an overtone song. And on an audio track, with no instrument at all: Nomos
        // before Yenisei Mouth, which sings the line through the recording (30 Dec: "nomos only works with midi notes and not audio?")
        for (const bool audio : { false, true })
        {
            const auto dir = root.getChildFile ("yenisei"); dir.createDirectory(); auto edit = engine64test::newSession (engine, dir, "yenisei-path", 1); auto* t = te::getAudioTracks (*edit)[0]; int heard = 0, right = 0; double loud = 0.0; fx::Nomos* nomos = nullptr;
            for (auto id : { juce::String ("note.nomos"), juce::String (audio ? "fx.yenisei" : "inst.yenisei") })
            {
                auto proc = fx::create (id); juce::PluginDescription d; proc->fillInPluginDescription (d);
                if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, id.startsWith ("note.") ? tonkori::plugins::Kind::midiEffect : audio ? tonkori::plugins::Kind::effect : tonkori::plugins::Kind::instrument, id.startsWith ("note.") ? 0 : t->pluginList.size());
            }
            for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* p = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
            {
                for (auto& pr : p->factoryPresets()) if (pr.name == "Overtone Song" || pr.name == "Sung from the Keys") p->applyPreset (pr);
                if (auto* n = dynamic_cast<fx::Nomos*> (p)) nomos = n; else { set (*p, "glide", 5); set (*p, "drone", audio ? 48 : 41); if (audio) { set (*p, "song", 1); set (*p, "hold", 1); set (*p, "ladder", 0); } else set (*p, "breath", 0); }
            }
            if (audio)
            {
                // the recording: sixteen seconds of a bowed C, every harmonic in it
                juce::AudioBuffer<float> saw (1, 16 * 48000); for (int i = 0; i < saw.getNumSamples(); ++i) { double v = 0.0; for (int h = 1; h <= 40; ++h) v += std::sin (juce::MathConstants<double>::twoPi * std::fmod (h * ye::noteHz (48) * i / 48000.0, 1.0)) / h; saw.setSample (0, i, (float) (0.12 * v)); }
                const auto rec = dir.getChildFile ("recording.wav"); juce::WavAudioFormat wav; if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (new juce::FileOutputStream (rec), 48000.0, 1, 24, {}, 0) }) w->writeFromAudioSampleBuffer (saw, 0, saw.getNumSamples());
                t->insertWaveClip ("Recording", rec, { { te::TimePosition(), te::TimePosition::fromSeconds (16.0) }, {} }, false);
            }
            else t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (16.0) }, nullptr);
            const auto file = dir.getChildFile ("song.wav");
            if (nomos != nullptr && engine64test::renderIt (engine, *edit, file, 16.0)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
            {
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true); std::vector<double> x ((size_t) b.getNumSamples()); for (size_t i = 0; i < x.size(); ++i) x[i] = b.getSample (0, (int) i); loud = b.getMagnitude (0, b.getNumSamples());
                auto s = nomos->settingsNow(); auto sc = std::make_unique<fx::nomos::Score>(); sc->make (s, 0); const double c3 = ye::noteHz (48);
                for (int i = 0; i < sc->count; ++i)
                {
                    const auto& e = sc->events[(size_t) i]; const int a = (int) (e.on * 24000.0) + 1600; if (e.voice != 0 || a + 4096 > (int) (e.off * 24000.0) || a + 4096 > (int) x.size() || e.pitch % 12 == 0) continue;
                    const int want = ye::harmonicFor (ye::noteHz (e.pitch), c3, ye::ladders[0]); int best = 0; double most = 0.0; for (int k : { 6, 8, 9, 10, 12, 13 }) { const double v = at (x, k * c3, a, 4096); if (v > most) { most = v; best = k; } } ++heard; right += best == want;
                }
            }
            check (heard >= 8 && right >= heard * 9 / 10 && loud > 0.02, juce::String (audio ? "Yenisei Mouth, on an audio track" : "Yenisei, in the engine") + ": Nomos in front asks for " + juce::String (heard) + " overtones and it sings " + juce::String (right) + " of them, " + (audio ? "through the recording" : "over one drone")); dir.deleteRecursively();
        }
    }
}
