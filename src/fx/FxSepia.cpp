#include "Fx64.h"
#include "FxProcessors.h"
#include "SepiaDsp.h"
#include "SepiaPanel.h"

/*  Sepia (a Tonkori original): a cuttlefish. The sound hides behind the other tracks, or shows where they leave room. The
    DSP is SepiaDsp.h; this is the processor: its controls, the key input the others come in by, and the song's bars for the
    waves over its skin. Its window is the animal itself, in three dimensions (SepiaPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace se = sepia;

        class Sepia : public Wide64
        {
        public:
            Sepia() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.sepia", "Sepia", "Creative & Multi-FX", "Tonkori original",
                         "A cuttlefish: the sound hides behind the other tracks, or shows where they leave room" };
                i.sidechain = true;
                i.width = sepia3d::Panel::width; i.height = sepia3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("show", "Hide or Show", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("As it is") : (v < 0 ? "Hides " : "Shows ") + tonkori::numbers::upTo (std::abs (v), 1) + " %"; }));
                l.add (floatParam ("range", "Range", { 0.0f, 36.0f, 0.1f }, 18.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; }, "dB"));
                l.add (floatParam ("under", "Under", { 0.0f, 30.0f, 0.1f }, 6.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; }, "dB"));
                l.add (floatParam ("quick", "Quickness", logRange (5.0f, 2000.0f, 150.0f), 150.0f, msText, "ms"));
                l.add (choiceParam ("pattern", "Pattern", { "Uniform", "Mottle", "Disruptive" }, 1));
                l.add (floatParam ("cell", "Cell size", logRange (0.15f, 4.0f, 0.8f), 0.6f, [] (float v, int) { return juce::String (v, 2) + " oct"; }, "oct"));
                l.add (floatParam ("outline", "Outline", { 0.0f, 100.0f, 0.1f }, 60.0f, pctText, "%"));
                l.add (floatParam ("wave", "Wave", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("waveRate", "Wave rate", logRange (0.05f, 8.0f, 0.8f), 0.8f, [] (float v, int) { return juce::String (v, 2) + " / s"; }, "/ s"));
                l.add (choiceParam ("waveSync", "The wave comes", { "At its own rate", "Every 1/4 note", "Every 1/2 note", "Every bar", "Every 2 bars", "Every 4 bars" }, 0));
                l.add (choiceParam ("way", "The wave goes", { "From low to high", "From high to low", "Left against right", "Out from the middle" }, 0));
                l.add (floatParam ("ink", "Ink", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("inkTime", "Ink time", logRange (150.0f, 20000.0f, 2000.0f), 2000.0f, msText, "ms"));
                l.add (floatParam ("jet", "Jet", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int maxBlock, int chans) override
            {
                rate = r;
                numCh = juce::jmin (chans, maxChannels);
                widen.prepare (numCh, 2, maxBlock);
                engine.prepare (r, numCh);
                resetState();
            }
            void resetState() override { engine.reset(); ownBeats = 0.0; }
            int currentLatency() const override { return engine.latency(); }
            double getTailLengthSeconds() const override { return juce::jlimit (0.2, 25.0, v ("ink") > 0.0f ? v ("inkTime") * 0.0012 : 0.0); }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels()), sides = key != nullptr ? juce::jmin (2, key->getNumChannels()) : 0;
                if (n <= 0 || chans <= 0) return;

                // the song: where it is, or a count of its own while it stands. (A frame is worked out for the place it came in at.)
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

                se::Controls c;
                const double show = v ("show"); c.show = std::abs (show) < 0.05 ? 0.0 : show * 0.01;          // (its middle is exactly nothing: on some processors a knob's own arithmetic leaves a millionth there)
                c.rangeDb = v ("range"); c.underDb = v ("under"); c.quickMs = v ("quick");
                c.pattern = juce::jlimit (0, 2, juce::roundToInt (v ("pattern"))); c.cell = v ("cell"); c.outline = v ("outline") * 0.01;
                c.wave = v ("wave") * 0.01; c.way = juce::jlimit (0, 3, juce::roundToInt (v ("way")));
                const int sync = juce::jlimit (0, 5, juce::roundToInt (v ("waveSync"))); const double each = sync == 1 ? 1.0 : (sync == 2 ? 2.0 : bar * (sync == 5 ? 4.0 : (sync == 4 ? 2.0 : 1.0)));
                c.waveHz = sync == 0 ? (double) v ("waveRate") : bpm / 60.0 / each; c.wavePerSample = perSample / each;
                c.ink = v ("ink") * 0.01; c.inkSeconds = v ("inkTime") * 0.001; c.jet = v ("jet") * 0.01;

                std::array<double*, maxChannels> at {}; std::array<const double*, 2> from {};
                for (int s = 0; s < n; s += 32)
                {
                    const int len = juce::jmin (32, n - s);
                    c.waveAt = sync > 0 ? (beats + perSample * s) / each + 65536.0 : -1.0;                   // (never under 0)
                    engine.set (c);
                    for (int k = 0; k < chans; ++k) at[(size_t) k] = io.getWritePointer (k, s);
                    for (int k = 0; k < sides; ++k) from[(size_t) k] = key->getReadPointer (k, s);
                    engine.process (at.data(), chans, sides > 0 ? from.data() : nullptr, sides, len);
                }
                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state(); constexpr auto plain = std::memory_order_relaxed;
                for (size_t b = 0; b < (size_t) se::bands; ++b) { live.others[b].store ((float) s.others[b], plain); live.own[b].store ((float) s.own[b], plain); live.left[b].store ((float) s.left[b], plain); live.right[b].store ((float) s.right[b], plain); }
                live.background.store ((float) s.background, plain); live.hidden.store ((float) s.hidden, plain); live.ink.store ((float) s.ink, plain); live.side.store ((float) s.side, plain); live.hits.store (s.hits, plain); live.key.store (sides > 0, plain);
                double top = 0.0; for (int k = 0; k < chans; ++k) top = juce::jmax (top, io.getMagnitude (k, 0, n));
                if (const auto loud = (float) top; loud > live.peak.load (plain)) live.peak.store (loud, plain);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<sepia3d::Panel> (*this, live); }
            se::State now() const { return engine.state(); }

            sepia3d::Live live;

        private:
            se::Engine engine;
            double rate = 48000.0, ownBeats = 0.0;
        };
    }

    std::unique_ptr<Processor> makeSepia() { return std::make_unique<Sepia>(); }
    Info sepiaInfo() { return Sepia::info(); }
    bool sepiaStateForTest (Processor& p, sepia::State& s) { auto* m = dynamic_cast<Sepia*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
