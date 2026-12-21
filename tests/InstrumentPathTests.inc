// Included by EngineSelfTest.cpp. Group 157: Tonkori's instrument path (Miniatures stage 2,
// docs/prompts/BUILD64-MINIATURES.md; the audit is docs/AUDIT-MINIATURES-STAGE2.md). Written before the path.
// - A note at sample k sounds at sample k, in any block, at any block size.
// - A4 is 440 Hz within 0.1 cent; equal temperament, in double.
// - Sustain holds a released key until the pedal lifts; bend moves by up to 2 semitones; all notes off releases
//   every voice; all sound off silences them within 2 ms, without a click.
// - A stolen voice makes no click, and the note that took it is not late.
// - Nothing allocated on the audio thread with notes flowing.
// - An instrument says so to the host: the description, MIDI in, the library's Instruments.
// - A MIDI note holds a Miniature effect's hand (middle C the first hand).
// - On a track whose instrument is first, the console's EQ and dynamics go after it, not before.

#include "fx/Instrument.h"
#include "plugins/PluginLibrary.h"
#include "ui/Console.h"

namespace instrumentpathtest
{
    namespace fx = tonkori::fx;
    constexpr double rate = 48000.0;

    /** The path's own test voice: a cosine at the note's frequency (so a note's first sample is not zero), at its
        velocity, with a release of 20 ms. */
    class Tone : public fx::Instrument
    {
    public:
        explicit Tone (int poly = 8) : Instrument (info(), layout(), poly) {}

        static fx::Info info()
        {
            fx::Info i { "inst.path-test", "Path Test", fx::Instrument::category, "Tonkori original", "The instrument path's test voice" };
            i.kind = fx::Info::Kind::instrument;
            i.libraryCategory = "Synth";
            return i;
        }
        static fx::Layout layout()
        {
            fx::Layout l;
            l.add (fx::floatParam ("level", "Level", { 0.0f, 100.0f, 0.1f }, 100.0f, fx::pctText, "%"));
            l.add (fx::boolParam ("hold", "Hold", false));
            return l;
        }
        std::array<juce::String, 4> faceIds() const override { return { "level", "level", "level", "level" }; }
        juce::StringArray lidIds() const override { return { "exact" }; }
        std::vector<Hand> hands() const override { return { { "hold", "Hold", "Holds", 'h', 0.0, true } }; }
        const std::vector<fx::mini::Tolerance>& tolerances() const override { static const std::vector<fx::mini::Tolerance> t; return t; }
        void drawStage (juce::Graphics&, juce::Rectangle<float>, double) override {}
        std::vector<double> stageNumbers() const override { return { (double) soundingVoices() }; }
        double handActivity (int) const override { return 0.0; }

        std::array<double, 128> phase {}, level {}, release {};
        std::array<bool, 128> released {};
        int highestReset = -1;      // the highest voice slot this instrument was ever asked to reset

    protected:
        void prepareInstrument (double, int) override {}
        void voiceStart (int s, int, double velocity) override
        {
            phase[(size_t) s] = 0.0; level[(size_t) s] = velocity; released[(size_t) s] = false;
        }
        void voiceRelease (int s) override { released[(size_t) s] = true; release[(size_t) s] = 1.0; }
        void voiceReset (int s) override { highestReset = std::max (highestReset, s); }
        bool voiceRender (int s, double* l, double* r, int n) override
        {
            const double inc = 2.0 * juce::MathConstants<double>::pi * noteHz (voiceNote (s)) / sampleRate;
            const double step = 1.0 / (0.020 * sampleRate);
            for (int k = 0; k < n; ++k)
            {
                double g = level[(size_t) s];
                if (released[(size_t) s]) { release[(size_t) s] = std::max (0.0, release[(size_t) s] - step); g *= release[(size_t) s]; }
                const double v = g * std::cos (phase[(size_t) s]);
                l[k] += v; r[k] += v;
                phase[(size_t) s] += inc;
            }
            return ! (released[(size_t) s] && release[(size_t) s] <= 0.0);
        }
    };

    struct Event { int at; juce::MidiMessage m; };

    /** n samples of the instrument, block by block (blocks of `blockSize`), the events at their absolute samples. */
    inline std::vector<double> play (fx::Processor& p, int n, std::vector<Event> events, int blockSize = 512, std::vector<double>* right = nullptr)
    {
        p.setPlayConfigDetails (2, 2, rate, blockSize);
        p.prepareToPlay (rate, blockSize);
        std::vector<double> out ((size_t) n), outR ((size_t) n);
        juce::AudioBuffer<double> buf (2, blockSize);
        juce::MidiBuffer midi;
        for (int start = 0; start < n; start += blockSize)
        {
            const int len = std::min (blockSize, n - start);
            buf.setSize (2, len, false, false, true);
            buf.clear();
            midi.clear();
            for (auto& e : events) if (e.at >= start && e.at < start + len) midi.addEvent (e.m, e.at - start);
            p.processBlock (buf, midi);
            for (int k = 0; k < len; ++k) { out[(size_t) (start + k)] = buf.getSample (0, k); outR[(size_t) (start + k)] = buf.getSample (1, k); }
        }
        if (right != nullptr) *right = outR;
        return out;
    }

    inline int firstSound (const std::vector<double>& x)
    {
        for (size_t i = 0; i < x.size(); ++i) if (x[i] != 0.0) return (int) i;
        return -1;
    }

    /** The frequency of a steady tone from its zero crossings (interpolated), over [from, to). */
    inline double frequency (const std::vector<double>& x, int from, int to)
    {
        double first = -1, last = -1;
        int crossings = 0;
        for (int i = from + 1; i < to; ++i)
            if (x[(size_t) i - 1] < 0.0 && x[(size_t) i] >= 0.0)
            {
                const double t = (i - 1) + x[(size_t) i - 1] / (x[(size_t) i - 1] - x[(size_t) i]);
                if (first < 0) first = t; else ++crossings;
                last = t;
            }
        return crossings > 0 ? crossings * rate / (last - first) : 0.0;
    }
    inline double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }

    /** The largest second difference: a click shows as one far above what the tones themselves make. */
    inline double roughness (const std::vector<double>& x, int from, int to)
    {
        double worst = 0;
        for (int i = std::max (2, from); i < to; ++i)
            worst = std::max (worst, std::abs (x[(size_t) i] - 2.0 * x[(size_t) i - 1] + x[(size_t) i - 2]));
        return worst;
    }
    inline double peak (const std::vector<double>& x, int from, int to)
    {
        double p = 0;
        for (int i = from; i < to; ++i) p = std::max (p, std::abs (x[(size_t) i]));
        return p;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        using M = juce::MidiMessage;

        // ===== a note at sample k sounds at sample k: in the first block, mid-block, on a block's last sample, at
        // blocks of 512, 64 and 37
        {
            juce::StringArray late;
            for (int bs : { 512, 64, 37 })
                for (int k : { 0, 137, 511, 512, 1000, 4097 })
                {
                    Tone t;
                    const auto x = play (t, 6000, { { k, M::noteOn (1, 60, (juce::uint8) 100) } }, bs);
                    if (firstSound (x) != k) late.add (juce::String (k) + " at " + juce::String (bs) + ": " + juce::String (firstSound (x)));
                }
            check (late.isEmpty(), "Instrument path: a note at sample k sounds from sample k, at blocks of 512, 64 and 37"
                                       + (late.isEmpty() ? juce::String() : " (" + late.joinIntoString ("; ") + ")"));
        }

        // ===== A4 is 440 Hz within 0.1 cent; C4 and C6 in equal temperament
        {
            double worst = 0;
            juce::String detail;
            for (int note : { 69, 60, 84, 36 })
            {
                Tone t;
                const auto x = play (t, (int) rate * 2, { { 0, M::noteOn (1, note, (juce::uint8) 100) } });
                const double f = frequency (x, 4800, (int) rate * 2);
                const double c = cents (f, 440.0 * std::pow (2.0, (note - 69) / 12.0));
                worst = std::max (worst, std::abs (c));
                detail << note << ": " << juce::String (f, 4) << " Hz; ";
            }
            check (fx::Instrument::noteHz (69) == 440.0 && worst < 0.1,
                   "Instrument path: A4 is 440 Hz, and every note in equal temperament within 0.1 cent (worst " + juce::String (worst, 4) + " cent; " + detail + ")");
        }

        // ===== sustain: a key let go while the pedal is down sounds on; the pedal up releases it
        {
            Tone t;
            const int n = (int) rate;
            const auto x = play (t, n, { { 0, M::controllerEvent (1, 64, 127) }, { 100, M::noteOn (1, 60, (juce::uint8) 100) },
                                         { 4800, M::noteOff (1, 60) }, { 24000, M::controllerEvent (1, 64, 0) } });
            const double held = peak (x, 20000, 23900), after = peak (x, 24000 + (int) (0.025 * rate), n);
            check (held > 0.7 && after == 0.0,
                   "Instrument path: a key let go under the pedal sounds on (" + juce::String (held, 3) + ") and stops once the pedal lifts and its release has run (" + juce::String (after, 6) + ")");
        }

        // ===== bend: full up is 2 semitones, full down 2 below, the centre none
        {
            double up = 0, down = 0, centre = 0;
            {
                Tone t;
                const auto x = play (t, (int) rate, { { 0, M::pitchWheel (1, 16383) }, { 0, M::noteOn (1, 69, (juce::uint8) 100) } });
                up = cents (frequency (x, 4800, (int) rate), 440.0 * std::pow (2.0, 2.0 / 12.0));
            }
            {
                Tone t;
                const auto x = play (t, (int) rate, { { 0, M::pitchWheel (1, 0) }, { 0, M::noteOn (1, 69, (juce::uint8) 100) } });
                down = cents (frequency (x, 4800, (int) rate), 440.0 * std::pow (2.0, -2.0 / 12.0));
            }
            {
                Tone t;
                const auto x = play (t, (int) rate, { { 0, M::pitchWheel (1, 16383) }, { 10, M::pitchWheel (1, 8192) }, { 20, M::noteOn (1, 69, (juce::uint8) 100) } });
                centre = cents (frequency (x, 4800, (int) rate), 440.0);
            }
            check (std::abs (up) < 0.1 && std::abs (down) < 0.1 && std::abs (centre) < 0.1,
                   "Instrument path: pitch bend reaches 2 semitones up and down, and the centre is in tune (" + juce::String (up, 3) + ", "
                       + juce::String (down, 3) + ", " + juce::String (centre, 3) + " cent)");
        }

        // ===== all notes off releases every voice (and the pedal); all sound off fades them in 2 ms without a click
        {
            Tone t;
            std::vector<Event> ev { { 0, M::controllerEvent (1, 64, 127) } };
            for (int note : { 48, 55, 60, 64, 67 }) ev.push_back ({ 10, M::noteOn (1, note, (juce::uint8) 90) });
            ev.push_back ({ 9600, M::allNotesOff (1) });
            const auto x = play (t, 24000, ev);
            const bool released = peak (x, 9600 + (int) (0.021 * rate), 24000) == 0.0;

            Tone u;
            std::vector<Event> ev2;
            for (int note : { 48, 55, 60, 64, 67 }) ev2.push_back ({ 10, M::noteOn (1, note, (juce::uint8) 90) });
            ev2.push_back ({ 9600, M::allSoundOff (1) });
            const auto y = play (u, 24000, ev2);
            const bool silent = peak (y, 9600 + (int) (0.0021 * rate), 24000) == 0.0;
            const double steady = roughness (y, 4800, 9590), atCut = roughness (y, 9590, 9600 + 200);
            check (released && silent && atCut <= steady * 1.5,
                   "Instrument path: all notes off releases every voice, pedal or not; all sound off is silent within 2 ms, without a click (roughness "
                       + juce::String (atCut / std::max (1e-12, steady), 3) + " of the chord's own)");
        }

        // ===== a stolen voice makes no click, and the note that stole it is on time
        {
            Tone t (4);
            std::vector<Event> ev;
            const int notes[] { 48, 52, 55, 59, 62 };
            for (int i = 0; i < 4; ++i) ev.push_back ({ 10, M::noteOn (1, notes[i], (juce::uint8) 100) });
            ev.push_back ({ 9600, M::noteOn (1, notes[4], (juce::uint8) 100) });      // the fifth: a voice must go
            std::vector<double> right;
            const auto x = play (t, 24000, ev, 512, &right);

            Tone ref (8);       // the same without stealing: the fifth note's own start, to set the bar
            std::vector<Event> evRef { { 10, M::noteOn (1, notes[4], (juce::uint8) 100) } };
            const auto y = play (ref, 2000, evRef);
            const double steady = std::max (roughness (x, 4800, 9590), roughness (y, 10, 400));
            const double atSteal = roughness (x, 9590, 9600 + 400);
            const double newOnly = peak (x, 9600 - 1, 9600);
            check (atSteal <= steady * 1.5 && t.soundingVoices() <= 4,
                   "Instrument path: at four voices, a fifth note takes the oldest without a click (roughness " + juce::String (atSteal / std::max (1e-12, steady), 3)
                       + " of the notes' own) and four sound after its fade");
            juce::ignoreUnused (newOnly);

            Tone late (4);
            std::vector<Event> evLate;
            for (int i = 0; i < 4; ++i) evLate.push_back ({ 10, M::noteOn (1, notes[i], (juce::uint8) 100) });
            evLate.push_back ({ 9600, M::noteOn (1, 100, (juce::uint8) 100) });
            const auto z = play (late, 12000, evLate);
            // the new note alone: the difference from the four without it starts at 9600 exactly
            Tone four (4);
            std::vector<Event> evFour;
            for (int i = 0; i < 4; ++i) evFour.push_back ({ 10, M::noteOn (1, notes[i], (juce::uint8) 100) });
            const auto w = play (four, 12000, evFour);
            int firstDiff = -1;
            for (int i = 0; i < 12000 && firstDiff < 0; ++i) if (z[(size_t) i] != w[(size_t) i]) firstDiff = i;
            check (firstDiff == 9600, "Instrument path: the note that steals a voice sounds at its own sample (" + juce::String (firstDiff) + ", for 9600)");
        }

        // ===== an instrument is asked to reset only the voice slots it has (twice its voices): before 17 Dec the
        // path reset all 128 places on prepare, and Quintile, which keeps strings for its own 16, wrote past them
        {
            Tone t (4);
            t.setPlayConfigDetails (2, 2, rate, 256);
            t.prepareToPlay (rate, 256);
            t.reset();
            check (t.highestReset == 7, "Instrument path: an instrument of 4 voices is asked to reset its own 8 voice slots and no others (the highest asked: "
                                            + juce::String (t.highestReset) + ")");
        }

        // ===== nothing allocated on the audio thread with notes, pedal, bend and stealing for a minute
        {
            Tone t (6);
            t.setPlayConfigDetails (2, 2, rate, 256);
            t.prepareToPlay (rate, 256);
            juce::AudioBuffer<double> buf (2, 256);
            juce::MidiBuffer midi;
            midi.ensureSize (4096);       // the test's own buffer, grown before counting starts
            juce::Random rnd (157);
            long allocations = 0;
            {
                tonkori::testalloc::Scope counting;
                const long before = tonkori::testalloc::count.load();
                for (int b = 0; b < (int) (rate * 60 / 256); ++b)
                {
                    midi.clear();
                    for (int e = 0; e < 3; ++e)
                    {
                        const int at = rnd.nextInt (256), note = 36 + rnd.nextInt (48);
                        switch (rnd.nextInt (5))
                        {
                            case 0: case 1: midi.addEvent (M::noteOn (1, note, (juce::uint8) (1 + rnd.nextInt (127))), at); break;
                            case 2: midi.addEvent (M::noteOff (1, note), at); break;
                            case 3: midi.addEvent (M::pitchWheel (1, rnd.nextInt (16384)), at); break;
                            default: midi.addEvent (M::controllerEvent (1, 64, rnd.nextBool() ? 127 : 0), at); break;
                        }
                    }
                    buf.clear();
                    t.processBlock (buf, midi);
                }
                allocations = tonkori::testalloc::count.load() - before;
            }
            check (allocations == 0, "Instrument path: a minute of notes, pedal, bend and stolen voices allocates nothing on the audio thread ("
                                         + juce::String (allocations) + ")");
        }

        // ===== an instrument says so to the host: an instrument, taking MIDI, listed under Instruments
        {
            Tone t;
            juce::PluginDescription d;
            t.fillInPluginDescription (d);
            juce::Array<juce::PluginDescription> types;
            types.add (d);
            const auto entries = tonkori::plugins::build (types, {});
            const bool listed = entries.size() == 1 && entries[0].kind == tonkori::plugins::Kind::instrument;
            check (d.isInstrument && t.acceptsMidi() && ! t.producesMidi() && listed,
                   "Instrument path: an instrument's description says so, it takes MIDI and makes none, and the plug-in library lists it under Instruments");
        }

        // ===== a MIDI note holds a Miniature effect's hand: middle C holds Noctiluca's first pad (nothing held: a null)
        {
            auto p = fx::create ("fx.noctiluca");
            const int n = (int) rate;
            std::vector<double> x ((size_t) n);
            juce::Random rnd (5);
            for (auto& v : x) v = 0.3 * (rnd.nextDouble() * 2.0 - 1.0);
            bool ok = p != nullptr && p->acceptsMidi();
            double during = 0, before = 0, after = 0;
            if (ok)
            {
                p->setPlayConfigDetails (2, 2, rate, 512);
                p->prepareToPlay (rate, 512);
                juce::AudioBuffer<double> buf (2, 512);
                juce::MidiBuffer midi;
                for (int start = 0; start + 512 <= n; start += 512)
                {
                    const int b = start / 512;
                    for (int k = 0; k < 512; ++k) { buf.setSample (0, k, x[(size_t) (start + k)]); buf.setSample (1, k, x[(size_t) (start + k)]); }
                    midi.clear();
                    if (b == 20) midi.addEvent (M::noteOn (1, fx::Miniature::firstHandNote, (juce::uint8) 100), 0);
                    if (b == 60) midi.addEvent (M::noteOff (1, fx::Miniature::firstHandNote), 0);
                    p->processBlock (buf, midi);
                    double diff = 0;
                    for (int k = 0; k < 512; ++k) diff = std::max (diff, std::abs (buf.getSample (0, k) - x[(size_t) (start + k)]));
                    if (b < 20) before = std::max (before, diff);
                    else if (b >= 24 && b < 60) during = std::max (during, diff);
                    else if (b >= 62) after = std::max (after, diff);
                }
            }
            check (ok && before == 0.0 && during > 0.01 && after == 0.0,
                   "Instrument path: middle C held over MIDI holds a Miniature's first hand (Noctiluca: a null before, "
                       + juce::String (during, 3) + " off while held, a null again once let go)");
        }

        // ===== on a track whose instrument is first, the console's EQ and dynamics go after it
        {
            auto edit = te::Edit::createSingleTrackEdit (engine);
            auto* t = te::getAudioTracks (*edit)[0];
            bool ok = false;
            juce::String why;
            if (t != nullptr)
            {
                if (auto synth = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) t->pluginList.insertPlugin (synth, 0, nullptr);
                tonkori::console::preload (*t);
                const auto list = t->pluginList.getPlugins();
                int synthAt = -1, firstModule = -1;
                for (int i = 0; i < list.size(); ++i)
                {
                    if (list[i]->isSynth()) synthAt = i;
                    else if (list[i]->state.hasProperty (tonkori::console::slotProp) && firstModule < 0) firstModule = i;
                }
                ok = synthAt >= 0 && firstModule > synthAt;
                why = "the instrument at " + juce::String (synthAt) + ", the first module at " + juce::String (firstModule);
            }
            check (ok, "Instrument path: the console's EQ and dynamics go after a track's instrument, where they reach its sound (" + why + ")");
        }

        // ===== the console's EQ and dynamics slots offer every effect and only effects: an instrument or a note tool in
        // a slot that sits after the track's instrument would be a second instrument fed audio it cannot use
        {
            int effects = 0;
            for (auto& e : tonkori::fx::catalogue()) if (e.info.kind == tonkori::fx::Info::Kind::effect) ++effects;
            juce::StringArray wrong;
            for (auto slot : { tonkori::console::Slot::eq, tonkori::console::Slot::dyn })
            {
                const auto choices = tonkori::console::choicesFor (slot);
                for (auto& c : choices)
                    if (auto* info = tonkori::fx::builtInInfo (tonkori::fx::idPrefix + c.id); info != nullptr && info->kind != tonkori::fx::Info::Kind::effect) wrong.addIfNotAlreadyThere (c.name);
                if ((int) choices.size() != effects) wrong.addIfNotAlreadyThere (juce::String ((int) choices.size()) + " choices for " + juce::String (effects) + " effects");
            }
            check (wrong.isEmpty(), "Instrument path: the console's EQ and dynamics slots offer every effect and no instrument or note tool"
                                        + (wrong.isEmpty() ? juce::String() : " (offered: " + wrong.joinIntoString (", ") + ")"));
        }
        juce::ignoreUnused (dir);
    }
}
