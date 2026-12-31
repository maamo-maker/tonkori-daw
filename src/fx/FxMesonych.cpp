#include "Fx64.h"
#include "FxProcessors.h"
#include "MesonychDsp.h"
#include "MesonychPanel.h"

/*  Mesonych (a Tonkori original): a colossal squid, as a sub bass played from the keys, one note at a time. The DSP is
    MesonychDsp.h; this is the instrument: its controls, and the notes at their exact samples. Its window is the animal itself,
    in three dimensions (MesonychPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace me = mesonych;

        class Mesonych : public Wide64
        {
        public:
            Mesonych() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "inst.mesonych", "Mesonych", "Instruments", "Tonkori original", "A colossal squid: a sub bass that stays whole under everything the filter does" };
                i.kind = Info::Kind::instrument; i.libraryCategory = "Synth"; i.width = mesonych3d::Panel::width; i.height = mesonych3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                auto hz = [] (float v, int) { return v < 1000.0f ? juce::String (v, 1) + " Hz" : juce::String (v * 0.001f, 2) + " kHz"; };
                auto waves = [] (float v, int) { return v < 2.0f ? juce::String ("triangle") : std::abs (v - 50.0f) < 1.0f ? juce::String ("saw") : std::abs (v - 75.0f) < 1.0f ? juce::String ("square") : v > 98.0f ? juce::String ("pulse") : juce::String (v, 1) + " %"; };
                l.add (choiceParam ("octave", "It sounds", { "As played", "An octave down", "Two octaves down" }, 1));
                l.add (floatParam ("sub", "Sub", { 0.0f, 100.0f, 0.1f }, 70.0f, pctText, "%"));
                l.add (choiceParam ("under", "The sub lies", { "At the note", "An octave under", "Two octaves under" }, 1));
                l.add (floatParam ("hooks", "Hooks", { 0.0f, 100.0f, 0.1f }, 20.0f, pctText, "%"));
                l.add (floatParam ("voices", "Voices", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("wave", "Wave", { 0.0f, 100.0f, 0.1f }, 50.0f, waves, "%"));
                l.add (floatParam ("second", "Second", { 0.0f, 100.0f, 0.1f }, 70.0f, pctText, "%"));
                l.add (choiceParam ("interval", "The second is", { "In unison", "A fifth up", "An octave up", "An octave down" }, 0));
                l.add (floatParam ("detune", "Apart", { 0.0f, 50.0f, 0.1f }, 8.0f, [] (float v, int) { return juce::String (v, 1) + " cents"; }, "cents"));
                l.add (floatParam ("drift", "Drift", { 0.0f, 100.0f, 0.1f }, 20.0f, pctText, "%"));
                l.add (floatParam ("drive", "Bite", { 0.0f, 100.0f, 0.1f }, 35.0f, pctText, "%"));
                l.add (floatParam ("cutoff", "Cutoff", logRange (16.0f, 18000.0f, 540.0f), 320.0f, hz, "Hz"));
                l.add (floatParam ("resonance", "Resonance", { 0.0f, 100.0f, 0.1f }, 25.0f, pctText, "%"));
                l.add (floatParam ("track", "Track", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("reach", "Reach", { 0.0f, 100.0f, 0.1f }, 45.0f, pctText, "%"));
                l.add (floatParam ("fall", "Draw back", logRange (10.0f, 10000.0f, 350.0f), 350.0f, msText, "ms"));
                l.add (floatParam ("attack", "Attack", logRange (0.5f, 5000.0f, 40.0f), 3.0f, msText, "ms"));
                l.add (floatParam ("decay", "Decay", logRange (10.0f, 20000.0f, 800.0f), 800.0f, msText, "ms"));
                l.add (floatParam ("sustain", "Sustain", { 0.0f, 100.0f, 0.1f }, 80.0f, pctText, "%"));
                l.add (floatParam ("release", "Release", logRange (5.0f, 10000.0f, 200.0f), 120.0f, msText, "ms"));
                l.add (floatParam ("glide", "Glide", juce::NormalisableRange<float> (0.0f, 2000.0f, 0.1f, 0.35f), 0.0f, [] (float v, int d) { return v < 0.5f ? juce::String ("none") : msText (v, d); }, "ms"));
                l.add (choiceParam ("strikes", "A new note strikes", { "Only after a rest", "Every time" }, 0));
                l.add (floatParam ("touch", "Touch", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int maxBlock, int chans) override
            {
                numCh = juce::jmin (chans, maxChannels); widen.prepare (numCh, 1, maxBlock); mono.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
                engine.prepare (r); resetState();
            }
            void resetState() override { engine.reset(); }
            double getTailLengthSeconds() const override { return juce::jlimit (0.05, 12.0, v ("release") * 0.0012); }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(); io.clear(); if (n <= 0 || n > (int) mono.size()) return;       // (larger than prepared: never on the audio thread)
                me::Controls c; auto part = [this] (const char* id) { return v (id) * 0.01; };
                c.octave = -12.0 * juce::jlimit (0, 2, juce::roundToInt (v ("octave"))); c.sub = part ("sub"); c.under = juce::jlimit (0, 2, juce::roundToInt (v ("under"))); c.hooks = part ("hooks");
                static constexpr double steps[4] { 0.0, 7.0, 12.0, -12.0 };
                c.voices = part ("voices"); c.wave = part ("wave"); c.second = part ("second"); c.interval = steps[juce::jlimit (0, 3, juce::roundToInt (v ("interval")))]; c.detune = v ("detune"); c.drift = part ("drift");
                c.drive = part ("drive"); c.cutoff = v ("cutoff"); c.resonance = part ("resonance"); c.track = part ("track"); c.reach = part ("reach"); c.fallMs = v ("fall");
                c.attackMs = v ("attack"); c.decayMs = v ("decay"); c.sustain = part ("sustain"); c.releaseMs = v ("release"); c.glideMs = v ("glide"); c.strikes = v ("strikes") > 0.5f; c.touch = part ("touch");
                engine.set (c);

                // the notes, each at its own sample
                int at = 0; auto until = [&] (int to) { if (to > at) { engine.process (mono.data() + at, to - at); at = to; } };
                if (auto* midi = blockMidi()) for (const auto meta : *midi) { until (juce::jlimit (0, n, meta.samplePosition)); hear (meta.getMessage()); }
                until (n);
                for (int k = 0; k < juce::jmin (2, io.getNumChannels()); ++k) io.copyFrom (k, 0, mono.data(), n);

                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state(); constexpr auto plain = std::memory_order_relaxed; live.level.store ((float) s.level, plain); live.cutoff.store ((float) s.cutoff, plain); live.note.store ((float) s.note, plain); live.subHz.store ((float) s.subHz, plain); live.strikes.store (s.strikes, plain); live.held.store (s.held, plain);
                if (const auto top = (float) io.getMagnitude (0, 0, n); top > live.peak.load (plain)) live.peak.store (top, plain);
            }
            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<mesonych3d::Panel> (*this, live); }
            me::State now() const { return engine.state(); }

            mesonych3d::Live live;

        private:
            me::Engine engine; std::vector<double> mono;

            void hear (const juce::MidiMessage& m)
            {
                if (m.isNoteOn()) engine.press (m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff()) engine.lift (m.getNoteNumber());
                else if (m.isPitchWheel()) engine.setBend ((m.getPitchWheelValue() - 8192) / (m.getPitchWheelValue() >= 8192 ? 8191.0 : 8192.0) * 2.0);
                else if (m.isControllerOfType (1)) engine.setWheel (m.getControllerValue() / 127.0);
                else if (m.isSustainPedalOn()) engine.setPedal (true); else if (m.isSustainPedalOff()) engine.setPedal (false);
                else if (m.isAllSoundOff()) engine.silence(); else if (m.isAllNotesOff()) engine.liftAll();
            }
        };
    }

    std::unique_ptr<Processor> makeMesonych() { return std::make_unique<Mesonych>(); }
    Info mesonychInfo() { return Mesonych::info(); }
    bool mesonychStateForTest (Processor& p, mesonych::State& s) { auto* m = dynamic_cast<Mesonych*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
