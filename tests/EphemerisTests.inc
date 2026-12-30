// Included by EngineSelfTest.cpp. Group 164: Ephemeris (Miniatures stage 2): planets circle; a note sounds each time
// one crosses a line. A note tool, so its sound is its notes; the family's rules are checked here on them:
// - every note within one sample of its planet's crossing (three planets, blocks of 512 and of 37);
// - at Eccentricity 0.3 with four Lines, the quarter-turns take 0.156, 0.344, 0.344 and 0.156 of the period;
// - the serial: the same serial, the same notes; another, other starting places; Exact starts every planet at
//   perihelion; kept in its state;
// - Hold keeps the planets when the keys lift; let go, those whose keys are up stop;
// - every note let go; its audio passes through untouched; a minute of random settings and keys allocates nothing;
// - the face: four controls, at most six under the lid; every preset's inner year;
// - and in the engine: before Quintile on a track, a held note in a clip plays it at the planet's crossings.

#include "fx/EphemerisDsp.h"

namespace ephemeristest
{
    namespace fx = tonkori::fx;
    namespace ep = tonkori::fx::ephemeris;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("note.ephemeris"); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }
    struct Note { int at, note; bool on; };

    /** n samples through Ephemeris in blocks; the keys pressed at their samples (and lifted, -note); its notes out. */
    inline std::vector<Note> run (fx::Processor& p, int n, std::vector<std::pair<int, int>> keys, int block = 512, std::function<void (int)> each = {})
    {
        p.setPlayConfigDetails (2, 2, rate, block);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<double> buf (2, block);
        juce::MidiBuffer midi;
        midi.ensureSize (8192);
        std::vector<Note> out;
        int b = 0;
        for (int start = 0; start < n; start += block, ++b)
        {
            if (each) each (b);
            const int len = std::min (block, n - start);
            buf.setSize (2, len, false, false, true);
            buf.clear();
            midi.clear();
            for (auto& k : keys)
                if (k.first >= start && k.first < start + len)
                    midi.addEvent (k.second > 0 ? M::noteOn (1, k.second, (juce::uint8) 100) : M::noteOff (1, -k.second), k.first - start);
            p.processBlock (buf, midi);
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                if (m.isNoteOn()) out.push_back ({ start + meta.samplePosition, m.getNoteNumber(), true });
                else if (m.isNoteOff()) out.push_back ({ start + meta.samplePosition, m.getNoteNumber(), false });
            }
        }
        return out;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto p0 = make();
        check (p0 != nullptr && p0->info.kind == fx::Info::Kind::noteTool && p0->acceptsMidi() && p0->producesMidi(),
               "Ephemeris: built in, a note tool (takes MIDI, makes MIDI), listed with the instruments");
        if (p0 == nullptr) return;
        const double bar = 2.0 * rate;     // 120 BPM in 4/4 with no transport: a bar is 2 s

        // ===== every note within one sample of its planet's crossing
        {
            int checked = 0, wrong = 0;
            juce::String first;
            for (int block : { 512, 37 })
            {
                auto p = make();
                set (*p, "year", 1.0f); set (*p, "spacing", 1.0f); set (*p, "ecc", 0.3f); set (*p, "lines", 4.0f); set (*p, "exact", 1.0f);
                const int n = (int) (6.0 * bar);
                const auto out = run (*p, n, { { 0, 60 }, { 0, 64 }, { 0, 67 } }, block);
                const int notes[3] { 60, 64, 67 };
                for (int k = 0; k < 3; ++k)
                {
                    const double period = bar * ep::periodRatio (k, 1.0);
                    std::vector<double> crossings;
                    for (int turn = 0; turn * period < n + period; ++turn)
                        for (int j = 0; j < 4; ++j)
                        {
                            const double t = (turn + (j == 0 ? 0.0 : ep::meanAt (ep::twoPi * j / 4, 0.3)) / ep::twoPi) * period;
                            if (t < n) crossings.push_back (t);
                        }
                    std::vector<int> heard;
                    for (auto& e : out) if (e.on && e.note == notes[k]) heard.push_back (e.at);
                    if (heard.size() != crossings.size()) { ++wrong; if (first.isEmpty()) first = juce::String (notes[k]) + ": " + juce::String ((int) heard.size()) + " notes for " + juce::String ((int) crossings.size()); continue; }
                    for (size_t i = 0; i < heard.size(); ++i)
                    {
                        ++checked;
                        const double d = heard[i] - crossings[i];
                        if (d < 0.0 || d >= 1.0) { ++wrong; if (first.isEmpty()) first = juce::String (notes[k]) + " at " + juce::String (heard[i]) + " for " + juce::String (crossings[i], 3); }
                    }
                }
            }
            check (wrong == 0 && checked > 60, "Ephemeris: every note within one sample of its planet's crossing (" + juce::String (checked) + " notes, three planets, blocks of 512 and of 37"
                                                    + (first.isEmpty() ? juce::String() : "; first wrong: " + first) + ")");
        }

        // ===== at Eccentricity 0.3 with four Lines, the quarter-turns take 0.156, 0.344, 0.344 and 0.156 of the period
        {
            auto p = make();
            set (*p, "year", 1.0f); set (*p, "ecc", 0.3f); set (*p, "lines", 4.0f); set (*p, "exact", 1.0f);
            const auto out = run (*p, (int) (2.2 * bar), { { 0, 60 } });
            std::vector<int> on;
            for (auto& e : out) if (e.on) on.push_back (e.at);
            juce::String got;
            bool ok = on.size() >= 5;
            const double want[4] { 0.156, 0.344, 0.344, 0.156 };
            for (int q = 0; q < 4 && ok; ++q)
            {
                const double share = (on[(size_t) q + 1] - on[(size_t) q]) / bar;
                ok = ok && std::abs (share - want[q]) < 0.001;
                got << (q > 0 ? ", " : "") << juce::String (share, 4);
            }
            check (ok, "Ephemeris: at Eccentricity 0.3 with four Lines, the quarter-turns take " + got + " of the period (Kepler: 0.156, 0.344, 0.344, 0.156)");
        }

        // ===== the serial: the same serial, the same notes; another, other places; Exact at perihelion; kept
        {
            auto notesWith = [&] (std::uint64_t serial, bool exact)
            {
                auto p = make();
                dynamic_cast<fx::Miniature*> (p.get())->setSerial (serial);
                if (exact) set (*p, "exact", 1.0f);
                std::vector<int> at;
                for (auto& e : run (*p, (int) (2.0 * bar), { { 0, 60 }, { 0, 67 } })) if (e.on) at.push_back (e.at * 128 + e.note);
                return at;
            };
            const auto a = notesWith (0xE9E3ull, false), a2 = notesWith (0xE9E3ull, false), b = notesWith (0xB0B0ull, false);
            const auto ea = notesWith (0xE9E3ull, true), eb = notesWith (0xB0B0ull, true);
            const bool startsAtOnce = ! ea.empty() && ea[0] / 128 == 0;
            auto p = make();
            dynamic_cast<fx::Miniature*> (p.get())->setSerial (0x5E21A1ull);
            juce::MemoryBlock mb;
            p->getStateInformation (mb);
            auto q = make();
            q->setStateInformation (mb.getData(), (int) mb.getSize());
            check (a == a2 && a != b && ea == eb && startsAtOnce && dynamic_cast<fx::Miniature*> (q.get())->serial() == 0x5E21A1ull,
                   "Ephemeris: the same serial plays the same notes, another starts the planets elsewhere; Exact starts every planet at perihelion (a note at once); the serial is kept");
        }

        // ===== Hold keeps the planets when the keys lift; let go, those whose keys are up stop
        {
            auto p = make();
            set (*p, "year", 0.5f); set (*p, "lines", 4.0f); set (*p, "exact", 1.0f);
            auto* m = dynamic_cast<fx::Miniature*> (p.get());
            const int held = (int) (0.2 * bar) / 512, letGo = (int) (2.0 * bar) / 512;
            const auto out = run (*p, (int) (3.0 * bar), { { 0, 62 }, { (int) (0.5 * bar), -62 } }, 512, [&] (int b)
            {
                if (b == held) m->hold ("hold", true);
                if (b == letGo) m->hold ("hold", false);
            });
            int during = 0, after = 0;
            for (auto& e : out)
                if (e.on)
                {
                    if (e.at > (int) (0.6 * bar) && e.at < letGo * 512) ++during;
                    if (e.at > (letGo + 1) * 512) ++after;
                }
            check (during >= 8 && after == 0, "Ephemeris: Hold keeps a planet circling after its key lifts (" + juce::String (during) + " notes), and let go it stops ("
                                                  + juce::String (after) + " after)");
        }

        // ===== bypassed: the planets are silent, what sounds is let go, and the keys go through to the instrument
        // (regression: Bypass did nothing here, the planets played on and the keys never arrived)
        {
            auto p = make();
            set (*p, "year", 1.0f); set (*p, "ecc", 0.0f); set (*p, "lines", 8.0f); set (*p, "length", 2000.0f); set (*p, "exact", 1.0f);
            const int off = (int) (1.0 * bar) / 512, on = (int) (2.0 * bar) / 512;
            const auto out = run (*p, (int) (3.0 * bar), { { 0, 62 }, { (int) (1.5 * bar), 70 }, { (int) (1.6 * bar), -70 }, { (int) (1.8 * bar), -62 } }, 512, [&] (int b)
            {
                if (b == off) set (*p, "bypass", 1.0f);
                if (b == on) set (*p, "bypass", 0.0f);
            });
            int planets = 0, keys = 0, sounding = 0;
            for (auto& e : out)
            {
                if (e.at < off * 512) sounding += e.on ? 1 : -1;
                else if (e.at < on * 512) { if (e.on) { if (e.note == 70) ++keys; else ++planets; } else if (e.note == 62 && e.at < (off + 1) * 512) sounding = 0; }
                else if (e.on) ++planets;
            }
            check (planets == 0 && keys == 1 && sounding == 0, "Ephemeris: bypassed, the planets are silent, their notes are let go and the keys go through (" + juce::String (planets) + " planet notes, "
                                                                   + juce::String (keys) + " key, " + juce::String (sounding) + " left sounding)");
        }

        // ===== every note let go; the audio untouched; a minute of random settings and keys allocates nothing
        {
            auto p = make();
            p->setPlayConfigDetails (2, 2, rate, 256);
            p->prepareToPlay (rate, 256);
            juce::AudioBuffer<double> buf (2, 256);
            juce::MidiBuffer midi;
            midi.ensureSize (8192);
            juce::Random rnd (164);
            std::vector<juce::RangedAudioParameter*> params;
            for (auto* pr : p->getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (pr))
                    if (! juce::StringArray { "bypass", "in", "out", "inOn", "outOn" }.contains (rp->getParameterID())) params.push_back (rp);
            std::array<int, 128> sounding {};
            bool paired = true, untouched = true;
            long allocated = 0;
            for (int b = 0; b < (int) (60.0 * rate / 256); ++b)
            {
                if (b % 40 == 0) for (auto* rp : params) if (rnd.nextInt (3) == 0) rp->setValueNotifyingHost (rnd.nextFloat());
                midi.clear();
                if (rnd.nextInt (8) == 0) { const int n = 40 + rnd.nextInt (40); midi.addEvent (rnd.nextBool() ? M::noteOn (1, n, (juce::uint8) 90) : M::noteOff (1, n), rnd.nextInt (256)); }
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) buf.setSample (c, k, 0.25 * std::sin (0.01 * (b * 256 + k) + c));
                {
                    tonkori::testalloc::Scope counting;
                    const long before = tonkori::testalloc::count.load();
                    p->processBlock (buf, midi);
                    allocated += tonkori::testalloc::count.load() - before;
                }
                for (int c = 0; c < 2; ++c) for (int k = 0; k < 256; ++k) untouched = untouched && buf.getSample (c, k) == 0.25 * std::sin (0.01 * (b * 256 + k) + c);
                for (const auto meta : midi)
                {
                    const auto m = meta.getMessage();
                    if (m.isNoteOn()) ++sounding[(size_t) m.getNoteNumber()];
                    else if (m.isNoteOff()) sounding[(size_t) m.getNoteNumber()] = std::max (0, sounding[(size_t) m.getNoteNumber()] - 1);
                    if (sounding[(size_t) m.getNoteNumber()] > 1) paired = false;
                }
            }
            check (paired && untouched && allocated == 0, "Ephemeris: a minute of random settings and keys: every note let go before it sounds again, the audio untouched, nothing allocated on the audio thread ("
                                                              + juce::String (allocated) + ")");
        }

        // ===== the face, and every preset's inner year
        {
            auto* m = dynamic_cast<fx::Miniature*> (p0.get());
            const bool face = m != nullptr && m->faceIds().size() == 4 && m->lidIds().size() <= 6 && m->lidIds().contains ("exact");
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                const auto at = pr.description.indexOf ("Inner year ");
                if (at < 0) { bad.add (pr.name + ": no figure"); continue; }
                const double claimed = pr.description.substring (at + 11).getDoubleValue();
                auto p = make();
                p->applyPreset (pr);
                set (*p, "exact", 1.0f); set (*p, "lines", 1.0f);
                std::vector<int> on;
                for (auto& e : run (*p, (int) ((claimed * 2.0 + 0.1) * rate), { { 0, 60 } })) if (e.on) on.push_back (e.at);
                const double year = on.size() >= 2 ? (on[1] - on[0]) / rate : 0.0;
                if (std::abs (year - claimed) > 1.0 / rate) bad.add (pr.name + ": " + juce::String (year, 4) + " s for " + juce::String (claimed));
            }
            check (face && presets.size() >= 12 && bad.isEmpty(), "Ephemeris: four controls on the face, three under the lid; " + juce::String (presets.size()) + " presets, each one's inner year as it says"
                                                                      + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }

        // ===== in the engine: before Quintile on a track, a held note in a clip plays it at the planet's crossings
        {
            auto edit = engine64test::newSession (engine, dir, "ephemeris-path", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            int first = -1, second = -1;
            if (t != nullptr)
            {
                for (auto id : { juce::String ("note.ephemeris"), juce::String ("inst.quintile") })
                {
                    auto proc = fx::create (id);
                    juce::PluginDescription d;
                    proc->fillInPluginDescription (d);
                    if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                        tonkori::plugins::placeInChain (t->pluginList, plug, id.startsWith ("note.") ? tonkori::plugins::Kind::midiEffect : tonkori::plugins::Kind::instrument, 0);
                }
                for (auto* pl : t->pluginList)
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl))
                        if (auto* fxp = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                            if (fxp->info.id == "note.ephemeris") { set (*fxp, "exact", 1.0f); set (*fxp, "ecc", 0.0f); set (*fxp, "lines", 4.0f); set (*fxp, "year", 1.0f); }
                if (auto clip = t->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, nullptr))
                    clip->getSequence().addNote (60, te::BeatPosition::fromBeats (0.5), te::BeatDuration::fromBeats (1.5), 100, 0, nullptr);
                const auto file = dir.getChildFile ("ephemeris-path.wav");
                if (engine64test::renderIt (engine, *edit, file))
                    if (std::unique_ptr<juce::AudioFormatReader> r { engine.getAudioFileFormatManager().readFormatManager.createReaderFor (file) })
                    {
                        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                        for (int i = 0; i < b.getNumSamples() && first < 0; ++i) if (b.getSample (0, i) != 0.0f) first = i;
                        // the second note: a quarter of a 2 s year later, where a fresh pluck jumps out of the first's ring
                        const int near = first + (int) (0.5 * rate);
                        double before = 0.0;
                        for (int i = near - 600; i < near - 50 && i >= 0; ++i) before = std::max (before, (double) std::abs (b.getSample (0, i)));
                        for (int i = near - 50; i < near + 50 && i < b.getNumSamples(); ++i) if (second < 0 && std::abs (b.getSample (0, i)) > 1.5 * before + 1.0e-3) second = i;
                    }
            }
            const int expected = (int) (0.25 * rate);
            check (first == expected && second >= first + (int) (0.5 * rate) - 2 && second <= first + (int) (0.5 * rate) + 2,
                   "Ephemeris, in the engine: before Quintile, a note held in a clip plays it at once (" + juce::String (first) + ", for " + juce::String (expected)
                       + ") and again a quarter of the year later (" + juce::String (second - first) + " samples on, for " + juce::String ((int) (0.5 * rate)) + ")");
        }

        // ===== a note tool has no Dry/Wet: its output is notes, and the audio passes untouched, so there is nothing to
        // blend; an instrument has none either, and an effect keeps its own. Regression: Ephemeris's window showed a
        // Dry/Wet knob that did nothing, and the automation menu offered it a Dry/Wet lane
        {
            auto edit = engine64test::newSession (engine, dir, "ephemeris-drywet", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            juce::StringArray wrong;
            int seen = 0;
            if (t != nullptr)
            {
                const std::pair<const char*, tonkori::plugins::Kind> chain[] { { "note.ephemeris", tonkori::plugins::Kind::midiEffect },
                                                                                { "inst.quintile", tonkori::plugins::Kind::instrument },
                                                                                { "fx.reverb", tonkori::plugins::Kind::effect } };
                for (auto& [id, kind] : chain)
                {
                    auto proc = fx::create (id);
                    juce::PluginDescription d;
                    proc->fillInPluginDescription (d);
                    if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
                        tonkori::plugins::placeInChain (t->pluginList, plug, kind, 0);
                }
                for (auto* pl : t->pluginList)
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl))
                        if (auto* fxp = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                        {
                            ++seen;
                            const bool wants = fxp->info.id == "fx.reverb";
                            bool listed = false;
                            for (auto* ap : ext->getAutomatableParameters()) listed = listed || ap == ext->dryWetMix.get();
                            if (ext->hasDryWet() != wants || listed != wants)
                                wrong.add (fxp->info.id + (wants ? " has none" : " has one") + (listed ? ", listed for automation" : ""));
                        }
            }
            check (seen == 3 && wrong.isEmpty(), "Ephemeris, in the engine: a note tool has no Dry/Wet (nor an instrument), an effect keeps its own, in its window and for automation"
                                                     + (wrong.isEmpty() ? juce::String() : " (" + wrong.joinIntoString ("; ") + ")"));
        }
    }
}
