// Included by EngineSelfTest.cpp. Group 244: Nomos, the note tool that reads a melody from a wave and may speak it in a
// musician's language. Checked here, on its notes:
// - the sequencer: each open step of the Gate plays the wave's height, in the scale, on its sample; four sequencers with
//   their own lengths and rates; ties; Frame and Smooth; Mod to velocity, probability and length; every scale; the five
//   things MIDI in does; sixteen memory keys, from the window and from MIDI; padlocks; Clear and its return; waves of
//   your own; the transport stopped, looped and moved;
// - the tongues: each measured player is told from the 42 others by its lines alone; Outside at 0 never leaves the
//   scale; what each composer does with a line is done (rows of twelve, a phase, additive lengths, bells, a canon that
//   converges, rhythms the same backwards, two interlocking halves, three times and home);
// - the rules of the house: the same bar plays the same notes, every note is let go, the audio is untouched, nothing is
//   allocated; its state is kept; no musician is named in the window; and in the engine it plays an instrument.

#include "fx/Nomos.h"

namespace nomostest
{
    namespace fx = tonkori::fx;
    namespace no = tonkori::fx::nomos;
    namespace col = tonkori::ui::colours;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0, bpm = 120.0, perQuarter = 24000.0;

    struct Head : public juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p; p.setIsPlaying (playing); p.setBpm (tempo); p.setTimeSignature (TimeSignature { 4, 4 }); p.setPpqPosition (ppq); p.setTimeInSeconds (ppq * 60.0 / tempo);
            return p;
        }
        bool playing = true; double ppq = 0.0, tempo = bpm;
    };
    struct Note { int at = 0, pitch = 0, off = -1; float velocity = 0.0f; };

    inline std::unique_ptr<fx::Nomos> make() { return std::make_unique<fx::Nomos>(); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }
    inline float get (fx::Processor& p, const juce::String& id) { auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id)); return rp->convertFrom0to1 (rp->getValue()); }
    /** The sequencer alone, plain: every step open, no ties, straight, C chromatic over three octaves. */
    inline void plainly (fx::Processor& p)
    {
        for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "speak", 0 }, { "gate", 65535 }, { "tie", 0 }, { "frame", 30 }, { "cycle", 3 }, { "root", 0 }, { "scale", 0 }, { "low", 48 }, { "high", 84 }, { "len", 50 }, { "wave", 1 } }) set (p, id, v);
    }

    /** n samples through it in blocks, with the transport from `from` quarters; keys at their samples (minus: lifted). */
    inline std::vector<Note> run (fx::Processor& p, int n, int block = 512, std::vector<std::pair<int, int>> keys = {}, double from = 0.0, std::function<void (int block, Head&)> each = {}, bool fresh = true)
    {
        Head head; head.ppq = from;
        if (fresh) { p.setPlayConfigDetails (2, 2, rate, block); p.prepareToPlay (rate, block); }
        p.setPlayHead (&head);
        juce::AudioBuffer<double> buf (2, block); juce::MidiBuffer midi; midi.ensureSize (32768);
        std::vector<Note> out; std::array<int, 128> open; open.fill (-1);
        for (int start = 0, b = 0; start < n; start += block, ++b)
        {
            if (each) each (b, head);
            const int len = std::min (block, n - start);
            buf.setSize (2, len, false, false, true); buf.clear(); midi.clear();
            for (auto& k : keys) if (k.first >= start && k.first < start + len) midi.addEvent (k.second > 0 ? M::noteOn (1, k.second, (juce::uint8) 100) : M::noteOff (1, -k.second), k.first - start);
            p.processBlock (buf, midi);
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage(); const int at = start + meta.samplePosition;
                if (m.isNoteOn()) { open[(size_t) m.getNoteNumber()] = (int) out.size(); out.push_back ({ at, m.getNoteNumber(), -1, m.getFloatVelocity() }); }
                else if (m.isNoteOff()) { auto& o = open[(size_t) m.getNoteNumber()]; if (o >= 0) out[(size_t) o].off = at; o = -1; }
            }
            if (head.playing) head.ppq += len / perQuarter * head.tempo / bpm;
        }
        p.setPlayHead (nullptr);
        return out;
    }
    inline juce::String list (const juce::StringArray& s) { return s.isEmpty() ? juce::String() : " (" + s.joinIntoString ("; ").substring (0, 400) + ")"; }

    //==============================================================================
    inline void sequencerTests()
    {
        // ===== the waves
        {
            juce::StringArray bad; std::set<juce::String> seen;
            for (int w = 0; w < no::numWaves; ++w)
            {
                double lo = 9, hi = -9, moved = 0; bool finite = true;
                for (int f = 0; f <= 8; ++f) for (int i = 0; i < 200; ++i) { const double y = no::waveAt (w, f / 8.0, i / 200.0); finite = finite && std::isfinite (y) && std::abs (y) <= 1.0; lo = std::min (lo, y); hi = std::max (hi, y); if (f > 0) moved += std::abs (y - no::waveAt (w, (f - 1) / 8.0, i / 200.0)); }
                if (! finite || hi - lo < 1.8 || moved / 1600.0 < 0.01 || ! seen.insert (no::waveNames[w]).second) bad.add (no::waveNames[w]);
            }
            check (no::numWaves >= 100 && bad.isEmpty(), "Nomos: " + juce::String (no::numWaves) + " waves, each named once, each filling the range from bottom to top and changing through its frames" + list (bad));
        }

        // ===== each open step of the Gate plays the wave's height there, in the scale, on its sample
        {
            int checked = 0; juce::StringArray wrong;
            for (int block : { 512, 37 })
                for (int wave : { 1, 40, 75, 98 })
                {
                    auto p = make(); plainly (*p); set (*p, "wave", (float) wave); set (*p, "scale", 2); set (*p, "root", 2); set (*p, "gate", (float) 0b1101'1011'0110'1101); set (*p, "nudgeX", 12.5f);
                    const auto out = run (*p, (int) (8 * perQuarter), block);
                    std::vector<std::pair<int, int>> want;
                    for (int k = 0; k < 32; ++k)
                    {
                        if (((0b1101'1011'0110'1101 >> (k % 16)) & 1) == 0) continue;
                        // worked out here on its own: the height, the range, the nearest note of D Dorian (the lower of two)
                        const double y = 48.0 + 36.0 * (0.5 + 0.5 * no::waveAt (wave, 0.3, std::fmod (k * 0.25 / 4.0 + 0.125, 1.0)));
                        int best = 0; double d = 1e9; for (int q = 30; q < 100; ++q) if (juce::Array<int> { 2, 4, 5, 7, 9, 11, 0 }.contains (q % 12) && std::abs (q - y) < d - 1e-4) { d = std::abs (q - y); best = q; }
                        want.push_back ({ (int) (k * 0.25 * perQuarter), best });
                    }
                    if (out.size() != want.size()) { wrong.add (juce::String (no::waveNames[wave]) + ": " + juce::String ((int) out.size()) + " notes for " + juce::String ((int) want.size())); continue; }
                    for (size_t i = 0; i < want.size(); ++i) { ++checked; if (std::abs (out[i].at - want[i].first) > 1 || out[i].pitch != want[i].second) wrong.add (juce::String (out[i].at) + "/" + juce::String (out[i].pitch) + " for " + juce::String (want[i].first) + "/" + juce::String (want[i].second)); }
                    for (auto& e : out) if (e.off >= 0 && std::abs (e.off - e.at - 3000) > 2) wrong.add ("length " + juce::String (e.off - e.at));
                }
            check (wrong.isEmpty() && checked > 150, "Nomos: each open step plays the wave's height, in the scale, within a sample, and lasts its Gate length (" + juce::String (checked) + " notes, four waves, blocks of 512 and of 37)" + list (wrong));
        }

        // ===== the sequencers go round on their own: 5 steps against 16, another rate
        {
            auto p = make(); plainly (*p); set (*p, "gate", 0b10101); set (*p, "gateSteps", 5); set (*p, "gateRate", 8);
            const auto out = run (*p, (int) (10 * perQuarter)); juce::String got; bool ok = true; int i = 0;
            for (int k = 0; k < 20; ++k) if (k % 5 == 0 || k % 5 == 2 || k % 5 == 4) { ok = ok && i < (int) out.size() && std::abs (out[(size_t) i].at - k * 12000) <= 1; ++i; }
            check (ok && i == (int) out.size(), "Nomos: a Gate of 5 steps at 1/8 goes round every five eighths (" + juce::String ((int) out.size()) + " notes in ten beats)");
        }

        // ===== swing
        {
            auto p = make(); plainly (*p); set (*p, "swing", 66.6f);
            const auto out = run (*p, (int) (2 * perQuarter)); bool ok = out.size() == 8;
            for (size_t i = 0; ok && i < out.size(); ++i) ok = std::abs (out[i].at - (int) std::lround (i * 6000 + (i % 2 == 1 ? 0.332 * 6000 : 0.0))) <= 2;
            check (ok, "Nomos: Swing at 66.6 % puts every second step two thirds of the way through its pair");
        }

        // ===== ties: a note held into the next; the same note, one note; into silence, through it
        {
            auto p = make(); plainly (*p); set (*p, "wave", 84); set (*p, "gate", 0b0000'0000'0101'0011); set (*p, "tie", 0b0000'0000'0001'0001);
            const auto out = run (*p, (int) (4 * perQuarter)); bool ok = out.size() == 4;
            if (ok) ok = out[0].off == out[1].at && std::abs (out[1].off - out[1].at - 3000) <= 1 && std::abs (out[2].off - (out[2].at + 12000)) <= 1 && std::abs (out[3].at - 36000) <= 1;
            check (ok, "Nomos: a tied step runs into the next note, or through the silent step after it (" + juce::String ((int) out.size()) + " notes)");
            auto q = make(); plainly (*q); set (*q, "wave", 72); set (*q, "gate", 0b11); set (*q, "tie", 0b01);         // three steps to a cycle: the first two are one height
            const auto one = run (*q, (int) (2 * perQuarter));
            check (one.size() == 1 && std::abs (one[0].off - 9000) <= 1, "Nomos: a note tied to itself is one note, not struck again (" + juce::String ((int) one.size()) + ")");
        }

        // ===== Frame: adds to the knob, step by step; Smooth glides between
        {
            auto p = make(); plainly (*p); set (*p, "frame", 10); set (*p, "f1", 0); set (*p, "f2", 80); set (*p, "frameSteps", 2); set (*p, "frameRate", 5); set (*p, "frameSmooth", 0);
            auto s = p->settingsNow(); const double a = s.frameAt (0.5), b = s.frameAt (1.5), c = s.frameAt (2.5);
            set (*p, "frameSmooth", 1); s = p->settingsNow(); const double d = s.frameAt (0.5), e = s.frameAt (1.25);
            check (std::abs (a - 0.1) < 1e-6 && std::abs (b - 0.9) < 1e-6 && std::abs (c - 0.1) < 1e-6 && std::abs (d - 0.5) < 1e-6 && std::abs (e - 0.7) < 1e-6, "Nomos: the Frame sequencer adds to the Frame knob a step at a time, and with Smooth glides from one to the next");
        }

        // ===== Mod: how hard, how likely, how long
        {
            auto p = make(); plainly (*p); set (*p, "modTo", 0); set (*p, "modSteps", 4); for (int i = 1; i <= 4; ++i) set (*p, "m" + juce::String (i), (float) i * 25.0f);
            const auto hard = run (*p, (int) (4 * perQuarter)); bool v = hard.size() == 16;
            for (size_t i = 0; v && i < 16; ++i) v = std::abs (hard[i].velocity - (float) (i % 4 + 1) * 0.25f) < 0.01f;
            set (*p, "modTo", 2); const auto longs = run (*p, (int) (4 * perQuarter)); bool l = longs.size() == 16;
            for (size_t i = 0; l && i + 1 < 16; ++i) l = std::abs (longs[i].off - longs[i].at - 1500 * (int) (i % 4 + 1)) <= 1;
            set (*p, "modTo", 1); for (int i = 1; i <= 4; ++i) set (*p, "m" + juce::String (i), i == 2 ? 0.0f : i == 3 ? 50.0f : 100.0f); set (*p, "form", 4);
            const auto odds = run (*p, (int) (64 * perQuarter)); std::array<int, 4> n {}; for (auto& e : odds) ++n[(size_t) ((e.at + 2) / 6000 % 4)];
            check (v && l && n[0] == 64 && n[1] == 0 && n[2] > 20 && n[2] < 44 && n[3] == 64, "Nomos: Mod sets each step's velocity, its length, or its odds (at 100, 0, 50 and 100 %: " + juce::String (n[0]) + ", " + juce::String (n[1]) + ", " + juce::String (n[2]) + " and " + juce::String (n[3]) + " of 64)");
        }

        // ===== every scale, on every root: nothing outside it, nothing outside the range
        {
            juce::StringArray bad; auto sc = std::make_unique<no::Score>(); auto p = make(); plainly (*p); auto s = p->settingsNow(); int notes = 0;
            for (int k = 0; k < no::numScales; ++k)
                for (int root = 0; root < 12; ++root)
                {
                    s.v[no::kScale] = (float) k; s.v[no::kRoot] = (float) root; s.v[no::kWave] = (float) ((k * 5 + root) % no::numWaves); sc->make (s, 0);
                    for (int i = 0; i < sc->count; ++i) { ++notes; const auto& e = sc->events[(size_t) i]; if (! no::has (no::scales[k].up | no::scales[k].down, e.pitch - root) || e.pitch < 46 || e.pitch > 86) { bad.addIfNotAlreadyThere (no::scales[k].name); } }
                }
            check (bad.isEmpty() && notes > 10000, "Nomos: " + juce::String (no::numScales) + " scales on twelve roots: every note in the scale and the range (" + juce::String (notes) + " notes)" + list (bad));
        }
    }

    //==============================================================================
    inline void inputTests()
    {
        // ===== the five things MIDI in does
        auto p = make(); plainly (*p); set (*p, "scale", 1);
        const auto bare = run (*p, (int) (4 * perQuarter));
        // through: the key and the line together, the line unmoved
        const auto with = run (*p, (int) (4 * perQuarter), 512, { { 100, 100 }, { 5000, -100 } });
        bool through = with.size() == bare.size() + 1; int key = 0; for (auto& e : with) key += e.pitch == 100 && e.at == 100 && e.off == 5000;
        // after the scale: the shape kept, all of it moved
        set (*p, "input", 2); const auto after = run (*p, (int) (4 * perQuarter), 512, { { 0, 67 } }); bool aft = after.size() == bare.size();
        for (size_t i = 0; aft && i < bare.size(); ++i) aft = after[i].pitch == bare[i].pitch + 7;
        // before it: moved, and still in the scale
        set (*p, "input", 1); const auto before = run (*p, (int) (4 * perQuarter), 512, { { 0, 61 } }); bool bef = before.size() == bare.size(), differs = false;
        for (size_t i = 0; bef && i < bare.size(); ++i) { bef = juce::Array<int> { 0, 2, 4, 5, 7, 9, 11 }.contains (before[i].pitch % 12); differs = differs || before[i].pitch != bare[i].pitch; }
        check (through && key == 1 && aft && bef && differs, "Nomos: MIDI in passes through beside the line, or moves it after the scale (a G: seven up, its shape kept) or before it (moved, still in the scale)");
        // the held keys are the only notes there are; none held, silence
        set (*p, "input", 4);
        const auto held = run (*p, (int) (12 * perQuarter), 512, { { 0, 60 }, { 0, 64 }, { 0, 67 }, { 96000, -60 }, { 96000, -64 }, { 96000, -67 }, { 192000, 62 }, { 192000, 65 }, { 192000, 69 } });
        int first = 0, silent = 0, second = 0, wrong = 0;
        for (auto& e : held) { const int pc = e.pitch % 12; if (e.at < 96000) { ++first; wrong += pc != 0 && pc != 4 && pc != 7; } else if (e.at < 192000) ++silent; else { ++second; wrong += pc != 2 && pc != 5 && pc != 9; } if (e.at < 96000) wrong += e.off < 0 || e.off > 96001; }
        check (first == 16 && silent == 0 && second == 16 && wrong == 0, "Nomos: MIDI in on Quantizer: C E G held, only C, E and G; let go, silence at once; D F A, only those (" + juce::String (first) + ", " + juce::String (silent) + " and " + juce::String (second) + " notes)");
        // with a tongue too, and Outside at 0
        set (*p, "speak", 100); set (*p, "outside", 0);
        int spoken = 0, off = 0; for (int t = 0; t < no::numTongues; t += 7) { set (*p, "tongue", (float) t); for (auto& e : run (*p, (int) (8 * perQuarter), 512, { { 0, 60 }, { 0, 64 }, { 0, 67 }, { 0, 70 } })) { ++spoken; off += ! juce::Array<int> { 0, 4, 7, 10 }.contains (e.pitch % 12); } }
        check (spoken > 60 && off == 0, "Nomos: a tongue given a chord by hand keeps to it with Outside at 0 (" + juce::String (spoken) + " notes, " + juce::String (off) + " outside)");
    }

    //==============================================================================
    inline void memoryTests (const juce::File& dir)
    {
        // ===== memory keys, from the window and from MIDI, at its sample
        auto p = make(); plainly (*p); set (*p, "wave", 84); p->storeMemory (0);
        set (*p, "wave", 85); set (*p, "scale", 17); set (*p, "f3", 60); p->storeMemory (5);
        p->recallMemory (0); const bool first = juce::roundToInt (get (*p, "wave")) == 84 && juce::roundToInt (get (*p, "scale")) == 0 && get (*p, "f3") < 0.1f;
        p->recallMemory (5); const bool second = juce::roundToInt (get (*p, "wave")) == 85 && juce::roundToInt (get (*p, "scale")) == 17 && std::abs (get (*p, "f3") - 60.0f) < 0.1f;
        p->recallMemory (9); const bool empty = juce::roundToInt (get (*p, "wave")) == 85;
        p->copyMemory (0, 9); p->clearMemory (0); const bool moved = p->memoryUsed (9) && ! p->memoryUsed (0) && p->memoryUsed (5);
        check (first && second && empty && moved, "Nomos: a memory key keeps everything and brings it back; an empty one does nothing; copied and cleared");
        set (*p, "input", 3); p->recallMemory (9);
        const auto expectA = [&] { auto q = make(); plainly (*q); set (*q, "wave", 84); return run (*q, (int) (4 * perQuarter)); }();
        const auto expectB = [&] { auto q = make(); plainly (*q); set (*q, "wave", 85); set (*q, "scale", 17); set (*q, "f3", 60); return run (*q, (int) (4 * perQuarter)); }();
        // a note at the third beat: middle C sharp (61) is key 2, empty: skipped; F (65) is key 6
        const auto got = run (*p, (int) (4 * perQuarter), 512, { { 24000, 61 }, { 48000, 65 } }); bool ok = got.size() == 16 && expectA.size() == 16 && expectB.size() == 16;
        for (size_t i = 0; ok && i < 16; ++i) ok = got[i].pitch == (i < 8 ? expectA[i] : expectB[i]).pitch;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (ok && juce::roundToInt (get (*p, "wave")) == 85 && juce::roundToInt (get (*p, "input")) == 3, "Nomos: MIDI in on Memory keys: a note recalls its key from that sample on (an empty one is skipped), and the controls follow; MIDI in itself stays as it is set");

        // ===== padlocks: through presets, memory keys, Dice; kept in the session, not in a preset
        {
            auto q = make(); plainly (*q); set (*q, "root", 7); set (*q, "gate", 0b1001); set (*q, "gateSteps", 7); q->setLocked (no::sGate, true); q->setLocked (no::sQuantizer, true);
            const float scale = get (*q, "scale"); q->storeMemory (1);
            juce::StringArray moved_; auto still = [&] (const char* by) { if (std::abs (get (*q, "root") - 7.0f) > 0.01f || std::abs (get (*q, "gate") - 9.0f) > 0.1f || std::abs (get (*q, "gateSteps") - 7.0f) > 0.01f || get (*q, "scale") != scale) moved_.add (by); };
            for (auto& pr : q->factoryPresets()) q->applyFactoryPreset (pr); still ("a preset"); const bool others = std::abs (get (*q, "wave") - 1.0f) > 0.1f || std::abs (get (*q, "tongue") - (float) fx::Nomos::tongueNamed ("hamlet")) > 0.1f;
            q->dice (false); still ("Dice"); q->dice (true); still ("Mutate"); q->resetToDefaults(); still ("Reset"); p->copyMemory (5, 2); q->recallMemory (1); still ("a memory key");
            juce::MemoryBlock mb; q->getStateInformation (mb); auto r = make(); r->setStateInformation (mb.getData(), (int) mb.getSize());
            const bool kept = r->locked (no::sGate) && r->locked (no::sQuantizer) && ! r->locked (no::sWave) && r->memoryUsed (1) && ! r->memoryUsed (0);
            q->setLocked (no::sGate, false); q->resetToDefaults(); const bool freed = get (*q, "gate") > 100.0f;
            check (moved_.isEmpty() && others && kept && freed, "Nomos: a locked section keeps its settings through every preset, Dice, Mutate, Reset and memory keys while the rest changes; padlocks and memory keys are kept with the session" + list (moved_));
        }

        // ===== Clear, and Clear again
        {
            auto q = make(); set (*q, "gate", 0b1011); q->clearLane (no::sGate); const bool gone = get (*q, "gate") < 0.5f; q->clearLane (no::sGate); const bool back = std::abs (get (*q, "gate") - 11.0f) < 0.1f;
            set (*q, "f4", 33); q->clearLane (no::sFrame); set (*q, "f1", 20); q->clearLane (no::sFrame); const bool drawnOver = get (*q, "f1") < 0.1f && get (*q, "f4") < 0.1f;
            check (gone && back && drawnOver, "Nomos: Clear empties a sequencer, Clear again brings it back, and what is drawn in between is cleared as new");
        }

        // ===== waves of your own
        {
            dir.createDirectory();
            auto write = [&] (const juce::String& name, int samples, int bits, std::function<float (int)> f)
            {
                const auto file = dir.getChildFile (name); file.deleteFile(); juce::AudioBuffer<float> b (1, samples); for (int i = 0; i < samples; ++i) b.setSample (0, i, f (i));
                juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
                auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (bits)); w->writeFromAudioSampleBuffer (b, 0, samples); w.reset(); return file;
            };
            // four frames: a sine, a square, a ramp up, a ramp down
            const auto table = write ("table.wav", 2048 * 4, 16, [] (int i) { const double x = (i % 2048) / 2048.0; switch (i / 2048) { case 0: return (float) std::sin (no::tau * x); case 1: return x < 0.5 ? 1.0f : -1.0f; case 2: return (float) (2 * x - 1); default: return (float) (1 - 2 * x); } });
            const auto one = write ("one.wav", 600, 24, [] (int i) { return (float) (0.4 * std::sin (no::tau * i / 600.0)); });
            const auto song = write ("song.wav", 5000, 16, [] (int i) { return (float) std::sin (0.1 * i); }), quiet = write ("quiet.wav", 2048, 16, [] (int) { return 0.0f; });
            auto q = make(); plainly (*q);
            const auto said1 = q->importWave (table); auto s = q->settingsNow(); double worst = 0.0;
            for (int i = 0; i < 64; ++i) { const double x = (i + 0.25) / 64.0; worst = std::max ({ worst, std::abs (s.wave (0.0, x) - std::sin (no::tau * x)), std::abs (s.wave (2.0 / 3.0, x) - (2 * x - 1)) * (i > 0 && i < 63 ? 1.0 : 0.0) }); }
            const auto played = run (*q, (int) (4 * perQuarter)); const bool chosen = juce::roundToInt (get (*q, "wave")) == no::numWaves && q->importedName (0) == "table";
            const auto said2 = q->importWave (one); const bool single = said2.isEmpty() && std::abs (q->settingsNow().wave (0.5, 0.25) - 1.0) < 0.01;
            const auto no1 = q->importWave (song), no2 = q->importWave (quiet), no3 = q->importWave (dir.getChildFile ("missing.wav"));
            juce::MemoryBlock mb; q->getStateInformation (mb); auto r = make(); r->setStateInformation (mb.getData(), (int) mb.getSize()); set (*r, "wave", (float) no::numWaves); set (*q, "wave", (float) no::numWaves);
            double same = 0.0; for (int i = 0; i < 64; ++i) same = std::max (same, std::abs (r->settingsNow().wave (0.4, i / 64.0) - q->settingsNow().wave (0.4, i / 64.0)));
            check (said1.isEmpty() && worst < 0.02 && played.size() == 16 && chosen && single && no1.isNotEmpty() && no2.isNotEmpty() && no3.isNotEmpty() && same < 1.0e-3 && r->importedCount() == 2,
                   "Nomos: a wavetable of 2,048-sample cycles is read as it is (within " + tonkori::numbers::fixed (worst, 3) + "), a single cycle of any length too; a song, silence and a missing file are refused in words; the waves are kept in the session (" + no1 + ")");
        }

        // ===== one of your presets carries the memory keys and the waves
        {
            auto q = make(); plainly (*q); q->importWave (dir.getChildFile ("table.wav")); q->storeMemory (3); q->setLocked (no::sWave, true);
            const juce::String name = "Nomos self-test " + juce::String (juce::Time::getMillisecondCounter()); const bool saved = q->saveUserPreset (name);
            auto r = make(); const bool loaded = r->loadUserPreset (r->userPresetFile (name)); r->userPresetFile (name).deleteFile();
            check (saved && loaded && r->memoryUsed (3) && r->importedName (0) == "table" && ! r->locked (no::sWave), "Nomos: a preset of yours carries its memory keys and imported waves, and not the padlocks");
        }
    }

    //==============================================================================
    inline void transportTests()
    {
        // ===== the same bar, the same notes: from anywhere, in any block, round a loop
        auto speaking = [] { auto p = make(); set (*p, "speak", 100); set (*p, "again", 0); return p; };
        auto p = speaking(); const auto whole = run (*p, (int) (32 * perQuarter));
        auto q = speaking(); const auto late = run (*q, (int) (16 * perQuarter), 333, {}, 16.0);
        std::vector<Note> tail; for (auto& e : whole) if (e.at >= (int) (16 * perQuarter)) tail.push_back (e);
        bool same = tail.size() == late.size() && tail.size() > 8; for (size_t i = 0; same && i < tail.size(); ++i) same = tail[i].pitch == late[i].pitch && std::abs (tail[i].at - (int) (16 * perQuarter) - late[i].at) <= 1;
        auto r = speaking(); int jumps = 0; const auto loop = run (*r, (int) (48 * perQuarter), 480, {}, 0.0, [&] (int, Head& h) { if (h.ppq >= 16.0 - 1e-6) { h.ppq -= 16.0; ++jumps; } });
        std::array<std::vector<int>, 3> round; for (auto& e : loop) round[(size_t) std::min (2, e.at / (int) (16 * perQuarter))].push_back ((e.at % (int) (16 * perQuarter)) * 128 + e.pitch);
        check (same && jumps == 2 && round[0] == round[1] && round[1] == round[2] && round[0].size() > 8, "Nomos: the same bar plays the same notes wherever playback began and whatever the block (" + juce::String ((int) late.size()) + " notes), and a loop is the same each time round");

        // ===== stopped: let go at once, and silent; with Run it plays all the same
        auto s = speaking(); set (*s, "speak", 0); set (*s, "gate", 65535); set (*s, "len", 100);
        const auto stop = run (*s, (int) (8 * perQuarter), 512, {}, 0.0, [] (int b, Head& h) { if (b == 200) h.playing = false; });
        int after = 0, open = 0; for (auto& e : stop) { after += e.at >= 200 * 512; open += e.off < 0 || e.off > 200 * 512; }
        set (*s, "run", 1); const auto free = run (*s, (int) (4 * perQuarter), 512, {}, 0.0, [] (int, Head& h) { h.playing = false; });
        check (after == 0 && open == 0 && free.size() == 16, "Nomos: when the transport stops, what sounds is let go and nothing more is played; with Run on it plays while stopped (" + juce::String ((int) free.size()) + " notes in a bar)");

        // ===== bypassed: no notes, and MIDI goes through
        set (*s, "run", 0); set (*s, "bypass", 1); const auto by = run (*s, (int) (4 * perQuarter), 512, { { 1000, 72 }, { 2000, -72 } });
        check (by.size() == 1 && by[0].pitch == 72 && by[0].off == 2000, "Nomos: bypassed it plays nothing and lets MIDI through (" + juce::String ((int) by.size()) + ")");
    }

    //==============================================================================
    inline int kindOf (int i) { return i <= -5 ? 0 : i <= -3 ? 1 : i < 0 ? 2 : i == 0 ? 3 : i <= 2 ? 4 : i <= 4 ? 5 : 6; }

    inline void tongueTests()
    {
        auto sc = std::make_unique<no::Score>(); auto p = make();
        for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "speak", 100 }, { "gate", 65535 }, { "form", 3 }, { "again", 0 }, { "low", 48 }, { "high", 84 }, { "voices", 0 }, { "pace", 1 }, { "cycle", 7 }, { "follow", 20 } }) set (*p, id, v);
        auto base = p->settingsNow();

        // ===== who they are: names once each, nobody named where it can be seen, every one of them speaks at every length and pace
        {
            juce::StringArray bad; std::set<juce::String> seen; int measured = 0; double slowest = 0.0;
            for (int t = 0; t < no::numTongues; ++t)
            {
                const auto& g = no::tongues[t]; measured += g.measured;
                const auto shown = (juce::String::fromUTF8 (g.name) + " " + juce::String::fromUTF8 (g.blurb)).toLowerCase();
                for (auto& w : juce::StringArray::fromTokens (juce::String::fromUTF8 (g.heard), " ", "")) if (w.length() > 3 && ! juce::StringArray { "tuvan", "throat", "singing", "balinese", "gamelan", "young" }.contains (w) && shown.containsWholeWord (w)) bad.add (juce::String (g.name) + " says " + w);
                if (! seen.insert (g.name).second) bad.add (juce::String (g.name) + " twice");
                auto s = base; s.v[no::kTongue] = (float) t; s.v[no::kVoices] = 1.0f;
                for (int form = 0; form < 5; ++form) for (int pace = 0; pace < 4; ++pace)
                {
                    s.v[no::kForm] = (float) form; s.v[no::kPace] = (float) pace; int n = 0;
                    for (int c = 0; c < 8; ++c)
                    {
                        const auto t0 = juce::Time::getMillisecondCounterHiRes(); sc->make (s, c); slowest = std::max (slowest, juce::Time::getMillisecondCounterHiRes() - t0); n += sc->count;
                        for (int i = 0; i < sc->count; ++i) { const auto& e = sc->events[(size_t) i]; if (! (e.off > e.on) || e.on < sc->start - 1e-6 || e.on >= sc->end || ! (e.velocity > 0.0) || (i > 0 && e.on < sc->events[(size_t) i - 1].on)) { bad.addIfNotAlreadyThere (juce::String (g.name) + ": a note out of place"); break; } }
                    }
                    if (n == 0) bad.addIfNotAlreadyThere (juce::String (g.name) + ": silent");
                }
            }
            check (no::numTongues >= 90 && measured >= 40 && bad.isEmpty(), "Nomos: " + juce::String (no::numTongues) + " tongues, " + juce::String (measured) + " of them measured from solos, each named once for a place and never for a person; every one speaks, at every length and pace, every note in its place" + list (bad));
            check (slowest < 12.0, "Nomos: a chapter is made in the time of a block (the longest took " + tonkori::numbers::fixed (slowest, 2) + " ms)");
        }

        // ===== each measured player is told from all the others by its lines alone
        {
            std::vector<int> who; for (int t = 0; t < no::numTongues; ++t) if (no::tongues[t].measured) who.push_back (t);
            auto logs = [] (const std::uint8_t* row, int n, int i) { double sum = 0.0; for (int k = 0; k < n; ++k) sum += row[k]; return std::log (row[i] / std::max (1.0, sum) + 1.0e-4); };
            int right = 0; juce::StringArray mistaken;
            for (int t : who)
            {
                std::array<std::array<int, 25>, 7> went {}; std::array<std::array<int, 12>, 3> sat {};
                for (int c = 0; c < 48; ++c)
                {
                    auto s = base; s.v[no::kTongue] = (float) t; s.v[no::kWave] = (float) ((c * 7) % no::numWaves); s.v[no::kScale] = c % 3 == 0 ? 1.0f : c % 3 == 1 ? 2.0f : 5.0f; s.v[no::kRoot] = 0; s.v[no::kTake] = (float) (c + 1);
                    sc->make (s, c); int kind = 3;
                    for (int i = 0; i < sc->count; ++i)
                    {
                        const auto& e = sc->events[(size_t) i]; ++sat[(size_t) (c % 3)][(size_t) (e.pitch % 12)];
                        if (i + 1 >= sc->count) break; const auto& f = sc->events[(size_t) i + 1]; if (f.on - e.off > 0.75) { kind = 3; continue; }
                        int d = (int) f.pitch - (int) e.pitch; while (d > 12) d -= 12; while (d < -12) d += 12; ++went[(size_t) kind][(size_t) d + 12]; kind = kindOf (d);
                    }
                }
                double best = -1e300; int most = -1;
                for (int x : who)
                {
                    const auto& g = no::tongues[x]; double l = 0.0;
                    for (int k = 0; k < 7; ++k) for (int i = 0; i < 25; ++i) if (went[(size_t) k][(size_t) i] > 0) l += went[(size_t) k][(size_t) i] * logs (g.ivl[k], 25, i);
                    for (int f = 0; f < 3; ++f) for (int d = 0; d < 12; ++d) l += sat[(size_t) f][(size_t) d] * 0.5 * (logs (g.pc[f == 0 ? 0 : f == 1 ? 1 : 2][0], 12, d) + logs (g.pc[f == 0 ? 0 : f == 1 ? 1 : 2][1], 12, d));
                    if (l > best) { best = l; most = x; }
                }
                if (most == t) ++right; else mistaken.add (juce::String (no::tongues[t].name) + " taken for " + no::tongues[most].name);
            }
            check (right >= (int) who.size() * 85 / 100, "Nomos: from its lines alone, " + juce::String (right) + " of " + juce::String ((int) who.size()) + " measured players are told from all the others (by chance, one)" + list (mistaken));
        }

        // ===== how much they play and how long they breathe is as it was measured
        {
            juce::StringArray far; double sum = 0.0; int n = 0;
            for (int t = 0; t < no::numTongues; ++t)
            {
                const auto& g = no::tongues[t]; if (! g.measured) continue; double notes = 0.0, beats = 0.0, want = 0.0, w = 0.0;
                for (int k = 0; k < no::numCells; ++k) { int ones = 0; for (int b = 0; b < 8; ++b) ones += (no::cells[k].mask >> b) & 1; want += g.cell[k] * ones; w += g.cell[k]; }
                want /= w;
                for (int c = 0; c < 40; ++c) { auto s = base; s.v[no::kTongue] = (float) t; s.v[no::kTake] = (float) (c + 1); s.v[no::kBreath] = 0.0f; sc->make (s, c); notes += sc->count; beats += sc->end - sc->start; }
                const double r = notes / beats / want; sum += r; ++n; if (r < 0.75 || r > 1.3) far.add (juce::String (g.name) + " " + tonkori::numbers::fixed (r, 2));
            }
            check (far.isEmpty(), "Nomos: each measured tongue plays as many notes to a beat as its player did (" + tonkori::numbers::fixed (100.0 * sum / n, 0) + " % on average)" + list (far));
        }

        // ===== Outside at 0: never out of the scale, whoever speaks
        {
            juce::StringArray bad; int notes = 0;
            for (int t = 0; t < no::numTongues; ++t)
                for (int c = 0; c < 6; ++c)
                {
                    auto s = base; s.v[no::kTongue] = (float) t; s.v[no::kOutside] = 0; s.v[no::kOwnScale] = 0; s.v[no::kVoices] = 1; s.v[no::kScale] = c % 2 == 0 ? 2.0f : 17.0f; s.v[no::kRoot] = (float) c; sc->make (s, c);
                    for (int i = 0; i < sc->count; ++i) { ++notes; if (! no::has (no::scales[c % 2 == 0 ? 2 : 17].up, sc->events[(size_t) i].pitch - c)) { bad.addIfNotAlreadyThere (no::tongues[t].name); } }
                }
            check (bad.isEmpty() && notes > 5000, "Nomos: with Outside at 0 no tongue leaves the scale, nor any voice its process adds (" + juce::String (notes) + " notes)" + list (bad));
        }

        // ===== ragas keep their own law: up by one ladder and down by another
        {
            int up = 0, down = 0, wrong = 0;
            for (int c = 0; c < 30; ++c)
            {
                auto s = base; s.v[no::kTongue] = (float) fx::Nomos::tongueNamed ("varanasi"); s.v[no::kRoot] = 0; s.v[no::kTake] = (float) (c + 1); sc->make (s, c); const auto& law = no::scales[no::tongues[fx::Nomos::tongueNamed ("varanasi")].scale];
                for (int i = 1; i < sc->count; ++i) { const auto& e = sc->events[(size_t) i]; const int d = e.pitch - sc->events[(size_t) i - 1].pitch; wrong += ! no::has (law.down | law.up, e.pitch); if (d > 0) ++up; if (d < 0) ++down; }
            }
            check (up > 100 && down > 100 && wrong == 0, "Nomos: a tongue with a raga of its own keeps to it (" + juce::String (up) + " steps up, " + juce::String (down) + " down, " + juce::String (wrong) + " out of it)");
        }

        // ===== Blend: at 0 the first tongue, at 100 the second
        {
            auto s = base; s.v[no::kTongue] = (float) fx::Nomos::tongueNamed ("hamlet"); s.v[no::kTongueB] = (float) fx::Nomos::tongueNamed ("paris"); s.v[no::kBlend] = 100.0f; s.v[no::kProcess] = 2; sc->make (s, 3);
            auto other = std::make_unique<no::Score>(); auto u = base; u.v[no::kTongue] = s.v[no::kTongueB]; other->make (u, 3); bool same = sc->count == other->count && sc->count > 10;
            for (int i = 0; same && i < sc->count; ++i) same = sc->events[(size_t) i].pitch == other->events[(size_t) i].pitch;
            s.v[no::kBlend] = 50.0f; sc->make (s, 3); bool mixed = sc->count != other->count; for (int i = 0; ! mixed && i < sc->count; ++i) mixed = sc->events[(size_t) i].pitch != other->events[(size_t) i].pitch;
            check (same && mixed, "Nomos: Blend at 100 is the second tongue note for note, and half way it is neither");
        }
    }

    //==============================================================================
    inline void processTests()
    {
        auto sc = std::make_unique<no::Score>(); auto p = make();
        for (auto [id, v] : std::initializer_list<std::pair<const char*, float>> { { "speak", 100 }, { "gate", 65535 }, { "form", 4 }, { "again", 4 }, { "low", 40 }, { "high", 88 }, { "root", 0 }, { "scale", 1 }, { "pace", 1 }, { "breath", 0 } }) set (*p, id, v);
        const auto base = p->settingsNow();
        auto with = [&] (const char* tongue, int take = 1) { auto s = base; s.v[no::kTongue] = (float) fx::Nomos::tongueNamed (tongue); s.v[no::kTake] = (float) take; return s; };
        auto line = [&] (int voice) { std::vector<no::Event> v; for (int i = 0; i < sc->count; ++i) if (sc->events[(size_t) i].voice == voice) v.push_back (sc->events[(size_t) i]); return v; };

        // ===== rows: every twelve notes all twelve, and each of the three kinds built as its composer built them
        {
            int rows = 0, broken = 0, mirrors = 0, triads = 0, atoms = 0, checkedKinds[3] {};
            for (int kind = 0; kind < 3; ++kind)
                for (int take = 1; take <= 20; ++take)
                {
                    sc->make (with (kind == 0 ? "leopoldstadt" : kind == 1 ? "carinthia" : "mittersill", take), 0); const auto v = line (0);
                    for (size_t r = 0; r + 12 <= v.size(); r += 12) { unsigned m = 0; for (size_t i = 0; i < 12; ++i) m |= 1u << (v[r + i].pitch % 12); ++rows; broken += m != 0xfff; }
                    if (v.size() < 12) continue; ++checkedKinds[kind];
                    std::array<int, 12> row; for (size_t i = 0; i < 12; ++i) row[i] = v[i].pitch % 12;
                    if (kind == 0) { unsigned a = 0; for (int i = 0; i < 6; ++i) a |= 1u << row[(size_t) i]; bool some = false; for (int tr = 0; tr < 12; ++tr) { unsigned b = 0; for (int i = 0; i < 6; ++i) b |= 1u << (((tr - row[(size_t) i]) % 12 + 12) % 12); some = some || (a & b) == 0; } mirrors += some; }
                    if (kind == 1) { int n = 0; for (size_t i = 0; i + 2 < 12; ++i) { const int x = (row[i + 1] - row[i] + 12) % 12, y = (row[i + 2] - row[i + 1] + 12) % 12; n += (x == 3 && y == 4) || (x == 4 && y == 3); } triads += n >= 4; }
                    if (kind == 2) { auto shape = [&] (size_t i) { std::array<int, 3> t { row[i], row[i + 1], row[i + 2] }; std::sort (t.begin(), t.end()); std::array<int, 3> g { t[1] - t[0], t[2] - t[1], 12 - t[2] + t[0] }; std::sort (g.begin(), g.end()); return g; }; atoms += shape (0) == shape (3) && shape (3) == shape (6) && shape (6) == shape (9); }
                }
            check (rows > 100 && broken == 0 && mirrors == checkedKinds[0] && triads == checkedKinds[1] && atoms == checkedKinds[2] && checkedKinds[2] > 10,
                   "Nomos: twelve-tone tongues: " + juce::String (rows) + " rows, all twelve notes in each before any returns; a half that mirrors the other (Leopoldstadt), triads inside (Carinthia), one three-note atom four times (Mittersill)");
        }

        // ===== phase: the second player is a sixteenth further ahead every four times round
        {
            sc->make (with ("newyork"), 0); const auto a = line (0), b = line (1); juce::StringArray bad;
            for (int lap = 0; lap < 5; ++lap)
            {
                // in the steady part of each lap: the same twelve notes, `lap` sixteenths early
                const double t = lap * 12.0 + 3.0; int matched = 0, n = 0;
                for (auto& e : a) if (e.on >= t - 1e-6 && e.on < t + 3.0 - 1e-6) { ++n; for (auto& f : b) if (std::abs (f.on - (e.on - lap * 0.25)) < 1e-3 && f.pitch == e.pitch) { ++matched; break; } }
                if (matched < n || n < 8) bad.add ("lap " + juce::String (lap) + ": " + juce::String (matched) + " of " + juce::String (n));
            }
            check (bad.isEmpty(), "Nomos: New York: two players of one pattern, the second a sixteenth further ahead every four times round" + list (bad));
        }

        // ===== additive: 3 notes, 4, ... 8 and back, each length twice
        {
            sc->make (with ("baltimore"), 0); const auto v = line (0); bool ok = v.size() > 130; size_t at = 0; const int order[] { 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 7, 7, 6, 6, 5, 5, 4, 4, 3, 3, 4, 4 };
            for (int m : order) {      // (the figure in full is first heard from note 50)
                for (int i = 0; ok && i < m; ++i) ok = v[at + (size_t) i].pitch == v[50 + (size_t) i].pitch && std::abs (v[at + (size_t) i].on - 0.25 * (double) (at + (size_t) i)) < 1e-6; at += (size_t) m; }
            check (ok, "Nomos: Baltimore: a figure of three notes grows by one to eight and shrinks again, each length played twice");
        }

        // ===== bells: under or over every note of the scale's voice, the triad's nearest note
        {
            sc->make (with ("paide"), 0); const auto a = line (0), b = line (1); bool ok = a.size() == b.size() && a.size() > 10; int steps = 0;
            for (size_t i = 0; ok && i < a.size(); ++i) { const int d = std::abs ((int) a[i].pitch - (int) b[i].pitch); ok = juce::Array<int> { 0, 3, 7 }.contains (b[i].pitch % 12) && d > 0 && d <= 5 && a[i].on == b[i].on; if (i > 0) steps += std::abs ((int) a[i].pitch - (int) a[i - 1].pitch) <= 2; }
            check (ok && steps > (int) a.size() * 7 / 10, "Nomos: Paide: a voice that walks the scale (" + juce::String (steps) + " steps in " + juce::String ((int) a.size()) + " notes) and one that knows only the triad, never further than its next note");
        }

        // ===== canon: five against four, begun late, together at the end
        {
            auto s = with ("texarkana"); s.v[no::kForm] = 2; sc->make (s, 0); const auto a = line (0), b = line (1); bool ok = a.size() > 10 && b.size() == a.size(); double first = 1e9;
            for (size_t i = 0; ok && i < a.size(); ++i) { ok = std::abs ((16.0 - b[i].on) - (16.0 - a[i].on) * 0.8) < 1e-6; first = std::min (first, b[i].on); }
            check (ok && first >= 3.2 - 1e-6, "Nomos: Texarkana: the second voice begins 3.2 beats late, plays the same line at 5 : 4 and arrives with the first");
        }

        // ===== rhythms the same backwards; two halves of one melody; a phrase three times and home
        {
            auto s = with ("avignon"); s.v[no::kVoices] = 0; bool found = false; int looked = 0;
            for (int take = 1; take <= 10; ++take)
            {
                s.v[no::kTake] = (float) take; sc->make (s, 0); const auto v = line (0); std::vector<int> d; for (size_t i = 1; i < v.size(); ++i) d.push_back (juce::roundToInt ((v[i].on - v[i - 1].on) * 8.0));
                for (size_t n : { 5u, 7u }) if (d.size() > n * 2) { bool pal = true; for (size_t i = 0; i < n / 2; ++i) pal = pal && d[i] == d[n - 1 - i]; if (pal) { ++looked; found = true; break; } }
            }
            check (found && looked >= 8, "Nomos: Avignon: rhythms that read the same from either end (" + juce::String (looked) + " of 10 takes from their first note)");
            sc->make (with ("ubud"), 0); const auto a = line (0), b = line (1); std::array<int, 256> hit {}; for (auto& e : a) hit[(size_t) juce::roundToInt (e.on * 4.0)] += 1; for (auto& e : b) hit[(size_t) juce::roundToInt (e.on * 4.0)] += 100;
            int once = 0; for (int x : hit) once += x == 1 || x == 100; int near = 0; for (size_t i = 0; i < b.size(); ++i) for (auto& e : a) if (std::abs (e.on - b[i].on) < 0.51 && std::abs ((int) e.pitch - (int) b[i].pitch) <= 5) { ++near; break; }
            check (once == 256 && a.size() > 90 && b.size() > 60 && near >= (int) b.size() * 8 / 10, "Nomos: Ubud: every sixteenth is played by one hand or the other and never by both (" + juce::String ((int) a.size()) + " and " + juce::String ((int) b.size()) + ")");
            auto u = with ("varanasi"); u.v[no::kForm] = 2; u.v[no::kVoices] = 0; sc->make (u, 0); const auto v = line (0); bool three = false; juce::String shape;
            for (int k = 3; k <= 5 && ! three; ++k) for (int g = 1; g <= 3 && ! three; ++g)
            {
                const double t = 16.0 - (3 * k + 2 * g) * 0.25; std::vector<double> on; for (auto& e : v) if (e.on >= t - 1e-6) on.push_back (e.on);
                bool ok = (int) on.size() == 3 * k; for (int i = 0; ok && i < 3 * k; ++i) ok = std::abs (on[(size_t) i] - (t + ((i / k) * (k + g) + i % k) * 0.25)) < 1e-6; if (ok) { three = true; shape = juce::String (k) + " notes, " + juce::String (g) + " silent"; }
            }
            sc->make (u, 1); const auto next = line (0);
            check (three && ! next.empty() && std::abs (next[0].on - 16.0) < 1e-6, "Nomos: Varanasi: a chapter ends on one phrase three times over (" + shape + ") and lands on the next downbeat");
        }
    }

    //==============================================================================
    inline void shoot (const juce::File& folder)
    {
        folder.createDirectory(); const auto was = col::schemeName;
        for (auto* id : { "note.nomos", "inst.yenisei", "fx.yenisei" }) for (auto* scheme : { "Ink", "Paper" })
        {
            auto p = fx::create (id);
            if (auto* pal = tonkori::ui::findPalette (scheme)) tonkori::ui::applyPalette (*pal);
            tonkori::ui::LookAndFeel laf; std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded()); if (ed == nullptr) continue; ed->setLookAndFeel (&laf);
            const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f); const auto f = folder.getChildFile (juce::String (id) + "-" + juce::String (scheme) + ".png"); f.deleteFile();
            if (auto os = f.createOutputStream()) { juce::PNGImageFormat png; png.writeImageToStream (image, *os); } ed->setLookAndFeel (nullptr);
        }
        if (auto* pal = tonkori::ui::findPalette (was)) tonkori::ui::applyPalette (*pal);
    }

    /** Not a test: with TONKORI_NOMOS_HEAR set to a folder, sixteen seconds of each of these as WAV files, to listen to. */
    inline void hear (te::Engine& engine, const juce::File& dir, const juce::File& folder)
    {
        struct Example { const char* file; const char* preset; const char* instrument; const char* sound; double bpm; };
        const Example examples[] = {
            { "01-hamlet", "Sheets of Sixteenths", "inst.nodaline", "Tine Piano", 120 },        { "02-alton", "Few Notes, Long Silences", "inst.nodaline", "Tine Piano", 120 },
            { "03-fort-worth", "Free of the Key", "inst.nodaline", "Rosewood Bar", 138 },        { "04-varanasi", "Dawn Raga", "inst.quintile", "Long Sustain", 96 },
            { "05-lees-summit", "Long Legato Eighths", "inst.quintile", "Parlour Strings", 132 }, { "06-west-hartford", "Two Hands Thinking", "inst.nodaline", "Tine Piano", 104 },
            { "07-new-york", "Two Players, One Pattern", "inst.nodaline", "Rosewood Bar", 132 },  { "08-baltimore", "Growing by One", "inst.nodaline", "Tine Piano", 120 },
            { "09-leopoldstadt", "Twelve Notes in Turn", "inst.nodaline", "Tine Piano", 88 },    { "10-carinthia", "Row with a Waltz In It", "inst.quintile", "Parlour Strings", 100 },
            { "11-mittersill", "Atoms and Silence", "inst.nodaline", "Glass Bowl", 76 },         { "12-kyzyl", "Overtone Song", "inst.yenisei", "Whistle on the River", 92 } };
        folder.createDirectory();
        for (auto& e : examples)
        {
            auto edit = engine64test::newSession (engine, dir, juce::String ("nomos-hear-") + e.file, 1); auto* t = te::getAudioTracks (*edit)[0]; if (t == nullptr) continue;
            edit->tempoSequence.getTempo (0)->setBpm (e.bpm);
            for (int k = 0; k < 2; ++k)
            {
                auto proc = fx::create (k == 0 ? "note.nomos" : e.instrument); juce::PluginDescription d; proc->fillInPluginDescription (d);
                auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d); if (plug == nullptr) continue;
                tonkori::plugins::placeInChain (t->pluginList, plug, k == 0 ? tonkori::plugins::Kind::midiEffect : tonkori::plugins::Kind::instrument, 0);
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get())) if (auto* p = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                    for (auto& pr : p->factoryPresets()) if (pr.name == (k == 0 ? e.preset : e.sound)) { p->applyPreset (pr); std::cout << "  hear  " << e.file << ": " << pr.name << "\n"; }
            }
            t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (16.0) }, nullptr);
            engine64test::renderIt (engine, *edit, folder.getChildFile (juce::String (e.file) + ".wav"), 16.0);
        }
    }

    inline void houseTests (te::Engine& engine, const juce::File& dir)
    {
        // ===== a minute of random settings and keys: every note let go, the audio untouched, nothing allocated
        {
            auto p = make(); Head head; p->setPlayConfigDetails (2, 2, rate, 256); p->prepareToPlay (rate, 256); p->setPlayHead (&head);
            juce::AudioBuffer<double> buf (2, 256); juce::MidiBuffer midi; midi.ensureSize (32768); juce::Random rnd (244); std::vector<juce::RangedAudioParameter*> params;
            for (auto* pr : p->getParameters()) if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (pr)) if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn", "input" }.contains (rp->getParameterID())) params.push_back (rp);
            std::array<int, 128> sounding {}; bool untouched = true; long allocated = 0; int notes = 0, twice = 0;
            for (int b = 0; b < (int) (60.0 * rate / 256); ++b)
            {
                if (b % 60 == 0) { for (auto* rp : params) if (rnd.nextInt (3) == 0) rp->setValueNotifyingHost (rnd.nextFloat()); set (*p, "input", (float) (rnd.nextInt (4) == 3 ? 4 : rnd.nextInt (3))); if (rnd.nextInt (3) > 0) set (*p, "gate", 65535); }
                if (rnd.nextInt (300) == 0) head.ppq = rnd.nextInt (200); head.playing = b % 1000 < 950;
                midi.clear(); if (rnd.nextInt (8) == 0) { const int n = 40 + rnd.nextInt (40); midi.addEvent (rnd.nextBool() ? M::noteOn (2, n, (juce::uint8) 90) : M::noteOff (2, n), rnd.nextInt (256)); }
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) buf.setSample (c, k, 0.25 * std::sin (0.01 * (b * 256 + k) + c));
                { tonkori::testalloc::Scope counting; const long before = tonkori::testalloc::count.load(); p->processBlock (buf, midi); allocated += tonkori::testalloc::count.load() - before; }
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) untouched = untouched && buf.getSample (c, k) == 0.25 * std::sin (0.01 * (b * 256 + k) + c);
                for (const auto meta : midi) { const auto m = meta.getMessage(); if (m.getChannel() != 1) continue; auto& s = sounding[(size_t) std::max (0, m.isNoteOnOrOff() ? m.getNoteNumber() : 0)]; if (m.isNoteOn()) { ++notes; if (++s > 1) ++twice; } else if (m.isNoteOff()) s = std::max (0, s - 1); }
                if (head.playing) head.ppq += 256 / perQuarter;
            }
            head.playing = false; midi.clear(); p->processBlock (buf, midi); for (const auto meta : midi) { const auto m = meta.getMessage(); if (m.isNoteOff()) --sounding[(size_t) m.getNoteNumber()]; }
            int left = 0; for (int s : sounding) left += s > 0; p->setPlayHead (nullptr);
            check (untouched && allocated == 0 && left == 0 && twice == 0 && notes > 100, "Nomos: a minute of random settings, keys, jumps and stops: " + juce::String (notes) + " notes, each let go before it sounds again and none left on, the audio untouched, nothing allocated on the audio thread (" + juce::String (allocated) + ")");
        }

        // ===== bends: a slide goes from its start to the note's own tuning, and the wheel is put back
        {
            auto p = make(); set (*p, "speak", 100); set (*p, "tongue", (float) fx::Nomos::tongueNamed ("maihar")); set (*p, "bend", 100); Head head; p->setPlayConfigDetails (2, 2, rate, 512); p->prepareToPlay (rate, 512); p->setPlayHead (&head);
            juce::AudioBuffer<double> buf (2, 512); juce::MidiBuffer midi; int wheels = 0, lowest = 8192, last = 8192, voices = 0;
            for (int b = 0; b < 1500; ++b) { if (b == 1450) head.playing = false; midi.clear(); p->processBlock (buf, midi); for (const auto meta : midi) { const auto m = meta.getMessage(); if (m.isPitchWheel()) { ++wheels; last = m.getPitchWheelValue(); lowest = std::min (lowest, last); } voices += m.isNoteOn(); } if (head.playing) head.ppq += 512 / perQuarter; }
            p->setPlayHead (nullptr);
            check (wheels > 100 && lowest <= 1 && last == 8192 && voices > 10, "Nomos: Bend slides into notes by the pitch wheel (" + juce::String (wheels) + " moves, as far as two semitones below) and puts it back when it stops");
        }

        // ===== 64-bit inside: a wave moved by a millionth of a millionth moves its height by as much; times hold to a millionth of a sample an hour in
        {
            const double a = no::waveAt (0, 0.0, 0.1), b = no::waveAt (0, 0.0, 0.1 + 1.0e-12), slope = (no::waveAt (0, 0.0, 0.1001) - no::waveAt (0, 0.0, 0.0999)) / 0.0002, got = (b - a) / 1.0e-12;
            auto p = make(); plainly (*p); auto sc = std::make_unique<no::Score>(); auto s = p->settingsNow(); s.v[no::kGateRate] = 9; sc->make (s, 450); double off = 0.0;      // triplets, an hour in at 120
            for (int i = 0; i < sc->count; ++i) { const double k = std::round (sc->events[(size_t) i].on * 3.0); off = std::max (off, std::abs (sc->events[(size_t) i].on - k / 3.0) * perQuarter); }
            check (std::abs (got / slope - 1.0) < 0.01 && sc->count == 48 && off < 1.0e-6 && p->processesInDouble(), "Nomos: 64-bit inside: a shift of 1e-12 in the wave is there in its height, and an hour in its triplets are within a millionth of a sample");
        }

        // ===== the window: it opens, the search knows whose language each is, the window does not say
        {
            auto p = make(); std::unique_ptr<juce::Component> panel (p->createPanel()); juce::Image shot = panel != nullptr ? panel->createComponentSnapshot (panel->getLocalBounds()) : juce::Image();
            auto finds = [&] (const juce::String& w, const char* key) { const auto v = fx::nomosSearchForTest (*p, w); return v.size() >= 1 && std::find (v.begin(), v.end(), fx::Nomos::tongueNamed (key)) != v.end(); };
            const bool people = finds ("coltrane", "hamlet") && finds ("ornette", "fortworth") && finds ("shankar", "varanasi") && finds ("metheny", "leessummit") && finds ("mehldau", "westhartford") && finds ("miles", "alton") && finds ("reich", "newyork") && finds ("glass", "baltimore") && finds ("webern", "mittersill") && finds ("berg", "carinthia") && finds ("schoenberg", "leopoldstadt") && finds ("tuvan", "kyzyl");
            // with their accents or without: people type both
            const bool spelt = finds ("bartok", "banat") && finds (juce::CharPointer_UTF8 ("Bart\xc3\xb3k"), "banat") && finds ("part", "paide") && finds (juce::CharPointer_UTF8 ("p\xc3\xa4rt"), "paide") && finds (juce::CharPointer_UTF8 ("sch\xc3\xb6nberg"), "leopoldstadt") && finds ("schonberg", "leopoldstadt");
            if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOMOS_SHOT", {}); to.isNotEmpty()) shoot (juce::File (to));      // (a picture of the window, while working on it)
            check (shot.isValid() && shot.getWidth() == fx::Nomos::info().width && people && spelt && fx::nomosSearchForTest (*p, "zzz").empty(), "Nomos: its window opens, and the search finds each tongue by its musician's or composer's name, with its accents or without");
        }

        // ===== the tables are those the scripts make: as many players, cells that are rhythms, rows that are not empty
        {
            juce::StringArray bad;
            for (auto& g : no::tongues) { for (auto& row : g.ivl) { int s = 0; for (auto x : row) s += x; if (s == 0) bad.addIfNotAlreadyThere (g.name); } int c = 0; for (auto x : g.cell) c += x; if (c == 0 || g.phrase[0] > g.phrase[2] || g.family < 0 || g.family >= no::numFamilies || g.scale >= no::numScales) bad.addIfNotAlreadyThere (g.name); }
            check (bad.isEmpty(), "Nomos: every tongue's tables are whole" + list (bad));
        }

        // ===== presets
        {
            auto p = make(); juce::StringArray bad; const auto presets = p->factoryPresets();
            for (auto& pr : presets) { auto q = make(); q->applyPreset (pr); auto s = q->settingsNow(); if (s.whole (no::kInput) == no::inQuantizer) { s.keys = 0b10010001; s.lowestKey = 60; } auto sc = std::make_unique<no::Score>(); int n = 0; for (int c = 0; c < 6; ++c) { sc->make (s, c); n += sc->count; } if (n == 0) bad.add (pr.name); }
            check (presets.size() >= 24 && bad.isEmpty(), "Nomos: " + juce::String (presets.size()) + " presets, every one of them plays" + list (bad));
        }

        // ===== a preset that names how many notes it plays, plays that many whatever the session's tempo (30 Dec: at 112 BPM
        // "Few Notes, Long Silences" played in double time, Pace being "With the tempo")
        {
            auto density = [&] (const char* name, double bpm)
            {
                auto q = make(); for (auto& pr : q->factoryPresets()) if (pr.name == name) q->applyPreset (pr);
                auto s = q->settingsNow(); s.tempo = bpm; auto sc = std::make_unique<no::Score>(); double sung = 0.0; int n = 0;
                for (int c = 0; c < 24; ++c) { sc->make (s, c); double at = -1.0, last = -1.0; for (int i = 0; i < sc->count; ++i) { const auto& e = sc->events[(size_t) i]; if (e.voice != 0 || std::abs (e.on - at) < 1.0e-6) continue; if (last >= 0.0 && e.on - last < 1.01) { sung += e.on - last; ++n; } at = last = e.on; } }
                return sung > 0.0 ? n / sung : 0.0;             // notes a quarter, inside the phrases
            };
            juce::StringArray bad, said;
            for (auto [name, low, high] : std::initializer_list<std::tuple<const char*, double, double>> { { "Few Notes, Long Silences", 1.2, 2.3 }, { "Long Legato Eighths", 1.6, 2.4 }, { "Sheets of Sixteenths", 3.2, 4.8 } })
                for (double bpm : { 70.0, 112.0, 126.0, 160.0, 220.0 })
                {
                    const auto got = density (name, bpm); if (bpm == 112.0) said.add (juce::String (name) + " " + juce::String (got, 1));
                    if (got < low || got > high) bad.add (juce::String (name) + " at " + juce::String (bpm, 0) + ": " + juce::String (got, 2));
                }
            check (bad.isEmpty(), "Nomos: the presets that promise a density keep it from 70 to 220 BPM (notes a beat inside a phrase: " + said.joinIntoString (", ") + ")" + list (bad));
        }

        // ===== in the engine: before an instrument, on the transport, it plays it; and what it plays can be written to a track
        {
            auto edit = engine64test::newSession (engine, dir, "nomos-path", 1); auto* t = te::getAudioTracks (*edit)[0]; int first = -1; fx::Nomos* inside = nullptr; double loud = 0.0;
            if (t != nullptr)
            {
                for (auto id : { juce::String ("note.nomos"), juce::String ("inst.quintile") })
                {
                    auto proc = fx::create (id); juce::PluginDescription d; proc->fillInPluginDescription (d);
                    if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) tonkori::plugins::placeInChain (t->pluginList, plug, id.startsWith ("note.") ? tonkori::plugins::Kind::midiEffect : tonkori::plugins::Kind::instrument, 0);
                }
                for (auto* pl : t->pluginList) if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl)) if (auto* n = dynamic_cast<fx::Nomos*> (ext->getAudioPluginInstance())) inside = n;
                if (inside != nullptr) { plainly (*inside); set (*inside, "gate", 0b0001'0000'0001'0000); }
                t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, nullptr);
                const auto file = dir.getChildFile ("nomos-path.wav");
                if (engine64test::renderIt (engine, *edit, file)) if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                {
                    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                    for (int i = 0; i < b.getNumSamples() && first < 0; ++i) if (b.getSample (0, i) != 0.0f) first = i; loud = b.getMagnitude (0, b.getNumSamples());
                }
            }
            check (first == 24000 && loud > 0.01, "Nomos, in the engine: before Quintile, its first open step (the second beat) sounds at " + juce::String (first) + " (for 24000), on the session's transport");
            // Write to Track
            int clips = 0, notes = 0, tracks = 0; bool there = false; juce::String said;
            if (inside != nullptr)
            {
                fx::writeNotesHook() = [&] (fx::Processor& pr, const std::vector<fx::WrittenNote>& n, double start, double length, const juce::String& name) { juce::String s; tonkori::lift::write (*edit, pr, n, start, length, name, s); return s; };
                said = inside->writeLine(); fx::writeNotesHook() = nullptr; const auto all = te::getAudioTracks (*edit); tracks = all.size();
                if (tracks == 2) for (auto* c : all[1]->getClips()) if (auto* m = dynamic_cast<te::MidiClip*> (c)) { ++clips; notes += m->getSequence().getNumNotes(); there = m->getSequence().getNumNotes() > 0 && std::abs (m->getSequence().getNote (0)->getStartBeat().inBeats() - 1.0) < 1e-6; }
                // the engine sets a new track up a moment later, on the message thread: that belongs to the same step (30 Dec:
                // in the app the first Undo took back only that, and the track stayed)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
                edit->getUndoManager().undo();
            }
            check (clips == 1 && notes == 8 && there && te::getAudioTracks (*edit).size() == 1, "Nomos: Write to Track makes a MIDI clip of the chapter on a track of its own (" + juce::String (notes) + " notes, the first on the second beat), one step of Undo (" + said + ")");
        }
    }

    inline void tests (te::Engine& engine, const juce::File& root)
    {
        const auto part = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOMOS_PART", {}); const auto want = [&] (const char* n) { return part.isEmpty() || part == n; };
        const auto dir = root.getChildFile ("nomos"); dir.createDirectory();
        if (want ("sequencer")) sequencerTests();
        if (want ("input")) inputTests();
        if (want ("memory")) memoryTests (dir);
        if (want ("transport")) transportTests();
        if (want ("tongues")) tongueTests();
        if (want ("process")) processTests();
        if (want ("house")) houseTests (engine, dir);
        if (const auto to = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOMOS_HEAR", {}); to.isNotEmpty()) hear (engine, dir, juce::File (to));
        dir.deleteRecursively();
    }
}
