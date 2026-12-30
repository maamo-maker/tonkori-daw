#include "Fx64.h"
#include "FxProcessors.h"
#include "SquillaDsp.h"
#include "SquillaPanel.h"

/*  Squilla (a Tonkori original): a mantis shrimp's strike. The DSP is SquillaDsp.h; this is the processor: its
    controls, and the tempo for what is set in note values. Its window is the animal itself, in three dimensions
    (SquillaPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace sq = squilla;

        double tempoOf (juce::AudioProcessor& p)
        {
            if (auto* ph = p.getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto bpm = pos->getBpm()) return *bpm;
            return 120.0;
        }

        juce::String wholeText (float v, int) { return juce::String (juce::roundToInt (v)); }

        class Squilla : public Wide64
        {
        public:
            Squilla() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.squilla", "Squilla", "Dynamics", "Tonkori original",
                         "A mantis shrimp's strike: the blow, the bubble's second blow, and a low voice" };
                i.width = squilla3d::Panel::width; i.height = squilla3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("strike", "Strike", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("load", "Load", logRange (5.0f, 2000.0f, 250.0f), 250.0f, msText, "ms"));
                l.add (choiceParam ("mode", "Mode", { "Smasher", "Spearer" }, 0));
                l.add (choiceParam ("blowAt", "Second blow", { "No second blow", "After a time", "A 1/64 note after", "A 1/32 note after", "A 1/16 note after", "A 1/8 note after" }, 1));
                l.add (floatParam ("blowMs", "Second blow time", logRange (0.2f, 30.0f, 2.0f), 0.5f, msText, "ms"));
                l.add (floatParam ("bubble", "Bubble", logRange (0.2f, 20.0f, 2.0f), 1.0f,
                                   [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " mm"; }, "mm"));
                l.add (floatParam ("depth", "Depth", { 0.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return juce::String (v, 1) + " m"; }, "m"));
                l.add (floatParam ("rumble", "Rumble", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("rumbleHz", "Rumble pitch", { 20.0f, 60.0f, 0.1f }, 40.0f, [] (float v, int) { return juce::String (v, 1) + " Hz"; }, "Hz"));
                l.add (choiceParam ("rumbleKey", "Rumble key", { "Pitch as set", "In C", "In C#", "In D", "In Eb", "In E", "In F", "In F#", "In G", "In Ab", "In A", "In Bb", "In B" }, 0));
                l.add (floatParam ("group", "Rumble group", { 1.0f, 8.0f, 1.0f }, 1.0f, wholeText));
                l.add (floatParam ("fluoresce", "Fluoresce", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("layers", "Helicoid layers", { 0.0f, (float) sq::maxLayers, 1.0f }, 0.0f, wholeText));
                l.add (floatParam ("turn", "Helicoid turn", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("ceiling", "Ceiling", { -12.0f, 0.0f, 0.1f }, -1.0f, [] (float v, int) { return juce::String (v, 1) + " dBTP"; }, "dBTP"));
                return l;
            }

            void prepare (double r, int maxBlock, int chans) override
            {
                numCh = juce::jmin (chans, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                engine.prepare (r, numCh);
                resetState();
            }
            void resetState() override { engine.reset(); }
            int currentLatency() const override { return engine.latency(); }
            double getTailLengthSeconds() const override { return 2.5; }     // a group of the low voice, or a second blow a note away

            /** The controls as the engine takes them, at this tempo (BPM). */
            sq::Controls controls (double bpm) const
            {
                const double beat = 60000.0 / juce::jlimit (20.0, 400.0, bpm);      // ms
                static constexpr double beats[] { 0.0, 0.0, 1.0 / 16, 1.0 / 8, 1.0 / 4, 1.0 / 2 };     // 1/64, 1/32, 1/16 and 1/8 notes
                sq::Controls c;
                c.strike = v ("strike") * 0.01;
                c.loadMs = v ("load");
                c.spearer = v ("mode") > 0.5f;
                const int at = juce::jlimit (0, 5, juce::roundToInt (v ("blowAt")));
                c.secondMs = at == 0 ? 0.0 : (at == 1 ? (double) v ("blowMs") : juce::jmin (600.0, beats[at] * beat));
                c.bubbleMm = v ("bubble");
                c.depthM = v ("depth");
                c.rumble = v ("rumble") * 0.01;
                const int key = juce::roundToInt (v ("rumbleKey"));
                c.rumbleHz = key <= 0 ? (double) v ("rumbleHz") : sq::keyHz (key - 1);
                c.group = juce::roundToInt (v ("group"));
                c.groupGapMs = beat * 0.25;                                         // a sixteenth
                c.fluoresce = v ("fluoresce") * 0.01;
                c.layers = juce::roundToInt (v ("layers"));
                c.turn = v ("turn") * 0.01;
                c.ceilingDb = v ("ceiling");
                return c;
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || chans <= 0) return;
                engine.set (controls (tempoOf (*this)));
                double least = 1.0;
                engine.process (io.getArrayOfWritePointers(), chans, n, [&least] (double, double gain) { least = juce::jmin (least, gain); });
                // for the window: the hits, the spring, the low voice, and the most the ceiling took since it last looked
                live.hits.store (engine.hitCount(), std::memory_order_relaxed);
                live.energy.store ((float) engine.lastEnergy(), std::memory_order_relaxed);
                live.spring.store ((float) engine.spring(), std::memory_order_relaxed);
                live.voice.store ((float) engine.lowVoice(), std::memory_order_relaxed);
                if (const auto taken = (float) dsp::gainToDb (least); taken < live.takenDb.load (std::memory_order_relaxed)) live.takenDb.store (taken, std::memory_order_relaxed);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<squilla3d::Panel> (*this, live); }

            squilla3d::Live live;

        private:
            sq::Engine engine;
        };
    }

    std::unique_ptr<Processor> makeSquilla() { return std::make_unique<Squilla>(); }
    Info squillaInfo() { return Squilla::info(); }
    int squillaHitsForTest (Processor& p) { auto* s = dynamic_cast<Squilla*> (&p); return s != nullptr ? s->live.hits.load() : -1; }
}
