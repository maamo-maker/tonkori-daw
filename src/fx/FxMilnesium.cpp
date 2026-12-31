#include "Fx64.h"
#include "FxProcessors.h"
#include "MilnesiumDsp.h"
#include "MilnesiumPanel.h"

/*  Milnesium (a Tonkori original): a tardigrade. The sound dries to a held core and comes back with a drop of water. The
    DSP is MilnesiumDsp.h; this is the processor: its controls, and the song's beats for the dry spells and the walk.
    Its window is the animal itself, in three dimensions (MilnesiumPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace mn = milnesium;

        class Milnesium : public Wide64
        {
        public:
            Milnesium() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.milnesium", "Milnesium", "Creative & Multi-FX", "Tonkori original",
                         "A tardigrade: the sound dries, stops and is held; a drop of water, and it goes on from where it was" };
                i.width = milnesium3d::Panel::width; i.height = milnesium3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("water", "Water", { 5.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("dry", "Drying time", logRange (20.0f, 10000.0f, 500.0f), 350.0f, msText, "ms"));
                l.add (floatParam ("revive", "Reviving time", logRange (50.0f, 300000.0f, 1500.0f), 600.0f, longText, "ms"));
                l.add (choiceParam ("wake", "It wakes", { "Where it stopped", "There, and hurries", "In the present" }, 1));
                l.add (choiceParam ("spell", "Dry spells", { "By hand", "Every beat", "Every 2 beats", "Every bar", "Every 2 bars", "Every 4 bars" }, 0));
                l.add (floatParam ("spellPart", "Dry part", { 5.0f, 95.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("partials", "Partials kept", logRange (1.0f, 400.0f, 40.0f), 48.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
                l.add (floatParam ("present", "Present", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (choiceParam ("steps", "Walk", { "Stands still", "At its own pace", "Each 1/2 note", "Each 1/4 note", "Each 1/8 note", "Each 1/8 triplet", "Each 1/16 note" }, 0));
                l.add (floatParam ("pace", "Pace", logRange (0.5f, 12.0f, 3.0f), 3.0f, [] (float v, int) { return juce::String (v, 1) + " / s"; }, "/ s"));
                l.add (floatParam ("stride", "Stride", logRange (10.0f, 2000.0f, 400.0f), 500.0f, msText, "ms"));
                l.add (floatParam ("ground", "Ground", { 0.0f, 100.0f, 0.1f }, 60.0f, pctText, "%"));
                l.add (floatParam ("radiation", "Radiation", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("shield", "Shield", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int maxBlock, int chans) override
            {
                rate = r;
                numCh = juce::jmin (chans, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                engine.prepare (r, numCh);
                resetState();
            }
            void resetState() override { engine.reset(); ownBeats = 0.0; }
            int currentLatency() const override { return engine.latency(); }
            double getTailLengthSeconds() const override { return 10.0; }        // asleep it holds for ever; an export's tail ends somewhere

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || chans <= 0) return;

                // the song: where it is, or a count of its own while it stands
                double bpm = 120.0, bar = 4.0, beats = ownBeats;
                if (auto* ph = getPlayHead())
                    if (auto pos = ph->getPosition())
                    {
                        if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
                        if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) bar = ts->numerator * 4.0 / ts->denominator;
                        if (auto p = pos->getPpqPosition(); p && pos->getIsPlaying()) beats = *p;
                    }
                const double perSample = bpm / 60.0 / rate;
                ownBeats = beats + perSample * n;
                beats -= perSample * engine.latency();                          // what is heard now left the song a latency ago

                mn::Controls c;
                c.dryMs = v ("dry"); c.reviveMs = v ("revive");
                c.wake = juce::roundToInt (v ("wake"));
                c.partials = v ("partials"); c.present = v ("present") * 0.01;
                c.strideMs = v ("stride"); c.ground = v ("ground") * 0.01;
                c.radiation = v ("radiation") * 0.01; c.shield = v ("shield") * 0.01;
                const int steps = juce::jlimit (0, 6, juce::roundToInt (v ("steps"))), spell = juce::jlimit (0, 5, juce::roundToInt (v ("spell")));
                static constexpr double note[] { 0.0, 0.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25 };
                c.walks = steps > 0;
                c.roundSeconds = steps <= 1 ? 6.0 / juce::jmax (0.1, (double) v ("pace")) : 6.0 * note[steps] * 60.0 / bpm;
                const double every = spell == 1 ? 1.0 : (spell == 2 ? 2.0 : bar * (spell == 5 ? 4.0 : (spell == 4 ? 2.0 : 1.0))), dryFrom = 1.0 - v ("spellPart") * 0.01;
                const double water = v ("water") * 0.01;

                std::array<double*, maxChannels> at {};
                for (int s = 0; s < n; s += 32)
                {
                    const int len = juce::jmin (32, n - s);
                    const double here = beats + perSample * s;
                    const double turns = here / every + 1.0e-7;                          // (a beat that falls on a sample is not missed by a rounding)
                    c.water = spell > 0 && turns - std::floor (turns) >= dryFrom ? 0.05 : water;
                    c.walkAt = steps > 1 ? here / (6.0 * note[steps]) + 4096.0 : -1.0;        // (never under 0)
                    engine.set (c);
                    for (int k = 0; k < chans; ++k) at[(size_t) k] = io.getWritePointer (k, s);
                    engine.process (at.data(), chans, len);
                }
                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state();
                live.asleep.store (s.asleep, std::memory_order_relaxed); live.walks.store (s.walk > 0.0, std::memory_order_relaxed);
                live.dryness.store ((float) s.dryness, std::memory_order_relaxed); live.pace.store ((float) s.pace, std::memory_order_relaxed);
                live.lag.store ((float) s.lag, std::memory_order_relaxed); live.round.store ((float) s.round, std::memory_order_relaxed);
                live.hits.store (s.hits, std::memory_order_relaxed);
                double top = 0.0;
                for (int k = 0; k < chans; ++k) top = juce::jmax (top, io.getMagnitude (k, 0, n));
                if (const auto t = (float) top; t > live.peak.load (std::memory_order_relaxed)) live.peak.store (t, std::memory_order_relaxed);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<milnesium3d::Panel> (*this, live); }
            mn::State now() const { return engine.state(); }

            milnesium3d::Live live;

        private:
            mn::Engine engine;
            double rate = 48000.0, ownBeats = 0.0;

            static juce::String longText (float ms, int)
            {
                if (ms < 60000.0f) return msText (ms, 0);
                const int s = juce::roundToInt (ms / 1000.0f);
                return juce::String (s / 60) + " min" + (s % 60 > 0 ? " " + juce::String (s % 60) + " s" : juce::String());
            }
        };
    }

    std::unique_ptr<Processor> makeMilnesium() { return std::make_unique<Milnesium>(); }
    Info milnesiumInfo() { return Milnesium::info(); }
    bool milnesiumStateForTest (Processor& p, milnesium::State& s) { auto* m = dynamic_cast<Milnesium*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
