#include "Fx64.h"
#include "FxProcessors.h"
#include "PalliumDsp.h"
#include "PalliumPanel.h"

/*  Pallium (a Tonkori original): a vampire squid. The sound turned inside out, and the lights it leaves. The DSP is
    PalliumDsp.h; this is the processor: its controls, and the song's beats for the flashes and the snow. Its window is the
    animal itself, in three dimensions (PalliumPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace pa = pallium;

        class Pallium : public Wide64
        {
        public:
            Pallium() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.pallium", "Pallium", "Creative & Multi-FX", "Tonkori original",
                         "A vampire squid: the sound turned inside out, and what has ended goes on glowing" };
                i.width = pallium3d::Panel::width; i.height = pallium3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("turn", "Turn", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("quick", "Quickness", logRange (5.0f, 1000.0f, 80.0f), 80.0f, msText, "ms"));
                l.add (floatParam ("air", "Air", { -120.0f, -40.0f, 0.1f }, -70.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }, "dBFS"));
                l.add (floatParam ("glow", "Glow", { 0.0f, 100.0f, 0.1f }, 40.0f, pctText, "%"));
                l.add (floatParam ("glowTime", "Glow time", logRange (300.0f, 120000.0f, 6000.0f), 6000.0f, longText, "ms"));
                l.add (choiceParam ("flash", "The lights", { "Glow steadily", "Flash once a second", "Flash twice a second", "Flash 3 times a second", "Flash each 1/2 note", "Flash each 1/4 note", "Flash each 1/8 note" }, 0));
                l.add (floatParam ("cloud", "Cloud", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("cloudTime", "Cloud time", logRange (100.0f, 10000.0f, 2000.0f), 3000.0f, longText, "ms"));
                l.add (choiceParam ("sparks", "The sparks", { "At its own pitch", "An octave up", "In octaves", "In fifths and octaves", "At any pitch" }, 2));
                l.add (floatParam ("snow", "Snow", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (choiceParam ("falls", "It falls", { "Every bar", "Every 2 bars", "Every 4 bars", "Every 8 bars" }, 1));
                l.add (floatParam ("body", "Body", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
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
            double getTailLengthSeconds() const override { return juce::jlimit (0.5, 120.0, juce::jmax (v ("glow") > 0.0f ? v ("glowTime") * 0.0014 : 0.0, v ("cloud") > 0.0f ? v ("cloudTime") * 0.001 + 0.5 : 0.0)); }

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

                pa::Controls c;
                c.turn = v ("turn") * 0.01; c.quickMs = v ("quick"); c.airDb = v ("air");
                c.glow = v ("glow") * 0.01; c.glowSeconds = v ("glowTime") * 0.001;
                c.cloud = v ("cloud") * 0.01; c.cloudSeconds = v ("cloudTime") * 0.001; c.sparks = juce::roundToInt (v ("sparks"));
                c.snow = v ("snow") * 0.01; c.body = v ("body") * 0.01;
                const int flash = juce::jlimit (0, 6, juce::roundToInt (v ("flash")));
                static constexpr double note[] { 2.0, 1.0, 0.5 };
                c.flashHz = flash == 0 ? 0.0 : (flash <= 3 ? (double) flash : bpm / 60.0 / note[flash - 4]);
                const double stretch = bar * (double) (1 << juce::jlimit (0, 3, juce::roundToInt (v ("falls"))));
                c.stretchSeconds = stretch * 60.0 / bpm; c.barSeconds = bar * 60.0 / bpm;

                std::array<double*, maxChannels> at {};
                for (int s = 0; s < n; s += 32)
                {
                    const int len = juce::jmin (32, n - s);
                    const double here = beats + perSample * s;
                    c.flashAt = flash > 3 ? here / note[flash - 4] + 65536.0 : -1.0;                        // (never under 0)
                    c.fallsAt = here / stretch + 4096.0 + 1.0e-7;                                           // (a bar that falls on a sample is not missed by a rounding)
                    engine.set (c);
                    for (int k = 0; k < chans; ++k) at[(size_t) k] = io.getWritePointer (k, s);
                    engine.process (at.data(), chans, len);
                }
                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state(); constexpr auto plain = std::memory_order_relaxed;
                for (size_t k = 0; k < 8; ++k) live.lights[k].store ((float) s.lights[k], plain);
                live.glow.store ((float) s.glow, plain); live.turn.store ((float) s.turn, plain); live.gathered.store ((float) s.gathered, plain); live.falling.store ((float) s.falling, plain); live.hits.store (s.hits, plain);
                double top = 0.0; for (int k = 0; k < chans; ++k) top = juce::jmax (top, io.getMagnitude (k, 0, n));
                if (const auto loud = (float) top; loud > live.peak.load (plain)) live.peak.store (loud, plain);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<pallium3d::Panel> (*this, live); }
            pa::State now() const { return engine.state(); }

            pallium3d::Live live;

        private:
            pa::Engine engine;
            double rate = 48000.0, ownBeats = 0.0;

            static juce::String longText (float ms, int)
            {
                if (ms < 60000.0f) return msText (ms, 0);
                const int s = juce::roundToInt (ms / 1000.0f);
                return juce::String (s / 60) + " min" + (s % 60 > 0 ? " " + juce::String (s % 60) + " s" : juce::String());
            }
        };
    }

    std::unique_ptr<Processor> makePallium() { return std::make_unique<Pallium>(); }
    Info palliumInfo() { return Pallium::info(); }
    bool palliumStateForTest (Processor& p, pallium::State& s) { auto* m = dynamic_cast<Pallium*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
