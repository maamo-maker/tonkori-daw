#include "Fx64.h"
#include "FxProcessors.h"
#include "PompiliusDsp.h"
#include "PompiliusPanel.h"

/*  Pompilius (a Tonkori original): a chambered nautilus. A room of up to 32 chambers, each larger than the last by the same
    ratio: the small ones ring as notes, the large ones answer as echoes. The DSP is PompiliusDsp.h; this is the processor: its
    controls, and when the shell gives way. Its window is the animal itself, in three dimensions (PompiliusPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace po = pompilius;

        class Pompilius : public Wide64
        {
        public:
            Pompilius() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.pompilius", "Pompilius", "Creative & Multi-FX", "Tonkori original",
                         "A nautilus: a room of chambers that grow by one ratio. The small ones ring as notes, the large ones echo" };
                i.width = pompilius3d::Panel::width; i.height = pompilius3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("ratio", "Ratio", { 1.24f, 1.43f, 0.001f }, 1.333f, [] (float v, int) { return std::abs (v - 1.333f) < 0.0006f ? juce::String ("4 : 3") : (std::abs (v - 1.25f) < 0.0006f ? juce::String ("5 : 4") : (std::abs (v - 1.4f) < 0.0006f ? juce::String ("7 : 5") : juce::String (v, 3))); }));
                l.add (floatParam ("chambers", "Chambers", { 1.0f, 32.0f, 1.0f }, 24.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
                l.add (floatParam ("first", "Smallest", { 55.0f, 108.0f, 1.0f }, 96.0f, [] (float v, int) { return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 4); }));
                l.add (floatParam ("ring", "Ring", logRange (0.05f, 40.0f, 3.0f), 3.0f, [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }, "s"));
                l.add (floatParam ("pearl", "Pearl", { 0.0f, 100.0f, 0.1f }, 65.0f, pctText, "%"));
                l.add (floatParam ("liquid", "Liquid", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("tube", "Tube", logRange (0.05f, 60.0f, 4.0f), 4.0f, [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }, "s"));
                l.add (floatParam ("depth", "Depth", { 0.0f, 800.0f, 1.0f }, 100.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " m"; }, "m"));
                l.add (floatParam ("drift", "Drift", { 0.0f, 100.0f, 0.1f }, 12.0f, pctText, "%"));
                l.add (floatParam ("wind", "Winding", { 0.0f, 100.0f, 0.1f }, 80.0f, pctText, "%"));
                l.add (floatParam ("tilt", "Small or Large", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("Both") : (v < 0 ? "Small " : "Large ") + tonkori::numbers::upTo (std::abs (v), 1) + " %"; }));
                l.add (floatParam ("hood", "Hood", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (choiceParam ("when", "It gives way", { "Only at 800 m", "Before every bar", "Every 2 bars", "Every 4 bars", "Every 8 bars", "At a loud hit" }, 0));
                l.add (boolParam ("now", "Give way now", false));
                l.add (floatParam ("crush", "Crush", logRange (0.05f, 8.0f, 0.6f), 0.6f, [] (float v, int) { return msText (v * 1000.0f, 0); }, "s"));
                l.add (floatParam ("grow", "Grow", logRange (0.05f, 16.0f, 1.5f), 1.5f, [] (float v, int) { return msText (v * 1000.0f, 0); }, "s"));
                l.add (floatParam ("room", "Room", { 0.0f, 100.0f, 0.1f }, 45.0f, pctText, "%"));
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
            void resetState() override { engine.reset(); fast = slow = 0.0; lastRound = -1.0e18; pressed = v ("now") > 0.5f; }
            double getTailLengthSeconds() const override { return juce::jlimit (0.5, 60.0, v ("ring") * 1.4 + 2.0); }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || chans <= 0) return;
                double bpm = 120.0, bar = 4.0, beats = 0.0; bool plays = false;
                if (auto* ph = getPlayHead())
                    if (auto pos = ph->getPosition())
                    {
                        if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
                        if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) bar = ts->numerator * 4.0 / ts->denominator;
                        if (auto p = pos->getPpqPosition(); p && pos->getIsPlaying()) { beats = *p; plays = true; }
                    }

                const double perSample = bpm / 60.0 / rate; double top = 0.0;
                po::Controls c;
                const double ratio = v ("ratio"); c.ratio = std::abs (ratio - 1.333) < 0.0006 ? 4.0 / 3.0 : ratio;                 // (at 4 : 3 it is a fourth exactly)
                c.chambers = juce::roundToInt (v ("chambers")); c.first = 1.0 / (440.0 * std::exp2 ((v ("first") - 69.0) / 12.0));
                c.ring = v ("ring"); c.pearl = v ("pearl") * 0.01; c.liquid = v ("liquid") * 0.01; c.tube = v ("tube"); c.depth = v ("depth");
                c.drift = v ("drift") * 0.01; c.wind = v ("wind") * 0.01; c.tilt = std::abs (v ("tilt")) < 0.05f ? 0.0 : v ("tilt") * 0.01; c.hood = v ("hood") * 0.01;
                c.room = v ("room") * 0.01; c.body = v ("body") * 0.01; c.crush = v ("crush"); c.grow = v ("grow");
                const int when = juce::jlimit (0, 5, juce::roundToInt (v ("when"))); const double round = when >= 1 && when <= 4 ? bar * (double) (1 << (when - 1)) : 0.0;
                if (const bool p = v ("now") > 0.5f; p != pressed) { pressed = p; engine.implode(); }

                std::array<double*, maxChannels> at {};
                for (int s = 0; s < n; s += 32)
                {
                    const int len = juce::jmin (32, n - s);
                    for (int k = 0; k < chans; ++k) at[(size_t) k] = io.getWritePointer (k, s);
                    // it begins to give way so long before the bar that all of it falls on the bar
                    if (round > 0.0 && plays)
                    {
                        const double ahead = (beats + perSample * s + c.crush * bpm / 60.0) / round, which = std::floor (ahead + 1.0e-7);
                        if (which != lastRound) { if (lastRound > -1.0e17 && which == lastRound + 1.0) engine.implode(); lastRound = which; }
                    }
                    else lastRound = -1.0e18;
                    for (int i = 0; i < len; ++i)
                    {
                        double in = 0.0; for (int k = 0; k < chans; ++k) in = juce::jmax (in, std::abs (at[(size_t) k][i]));
                        top = juce::jmax (top, in); fast = in > fast ? fast + (in - fast) * juce::jmin (1.0, 2200.0 / rate) : fast * (1.0 - 33.0 / rate);
                        if (when == 5 && fast > 2.2 * slow && fast > 0.25) { engine.implode(); slow = juce::jmax (slow, fast * 0.6); }
                        slow = in > slow ? slow + (in - slow) * (28.0 / rate) : slow * (1.0 - 4.0 / rate);
                    }
                    engine.set (c);
                    engine.process (at.data(), chans, len);
                }
                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state(); constexpr auto plain = std::memory_order_relaxed;
                for (size_t k = 0; k < (size_t) po::most; ++k) { live.level[k].store ((float) s.level[k], plain); live.full[k].store ((float) s.full[k], plain); live.there[k].store ((float) s.there[k], plain); }
                live.chambers.store (s.chambers, plain); live.squeezed.store ((float) s.squeezed, plain); live.hood.store ((float) s.hood, plain); live.collapse.store ((float) s.collapse, plain); live.grown.store ((float) s.grown, plain); live.implosions.store (s.implosions, plain);
                for (int k = 0; k < chans; ++k) top = juce::jmax (top, io.getMagnitude (k, 0, n));
                if (const auto loud = (float) top; loud > live.peak.load (plain)) live.peak.store (loud, plain);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<pompilius3d::Panel> (*this, live); }
            po::State now() const { return engine.state(); }

            pompilius3d::Live live;

        private:
            po::Engine engine;
            double rate = 48000.0, fast = 0.0, slow = 0.0, lastRound = -1.0e18; bool pressed = false;
        };
    }

    std::unique_ptr<Processor> makePompilius() { return std::make_unique<Pompilius>(); }
    Info pompiliusInfo() { return Pompilius::info(); }
    bool pompiliusStateForTest (Processor& p, pompilius::State& s) { auto* m = dynamic_cast<Pompilius*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
