#include "Fx64.h"
#include "FxProcessors.h"
#include "EledoneDsp.h"
#include "EledonePanel.h"

/*  Eledone (a Tonkori original): an octopus. One sound shared out among eight arms, by pitch or by hit, each with a level, a place,
    a pitch and a delay of its own; a hit in one runs on to the others, they move by themselves, and they catch and hold. The
    DSP is EledoneDsp.h; this is the processor: its controls and the song's time. Its window is the animal itself, in three
    dimensions (EledonePanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace el = eledone;

        class Eledone : public Wide64
        {
        public:
            Eledone() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.eledone", "Eledone", "Creative & Multi-FX", "Tonkori original",
                         "An octopus: eight arms share out the sound, each with its own place, pitch and delay, and a will of its own" };
                i.width = eledone3d::Panel::width; i.height = eledone3d::Panel::height;
                return i;
            }

            /** Where each arm begins: the low ones ahead, the high ones out to the sides. */
            static constexpr std::array<float, el::arms> fan { 0.0f, -15.0f, 25.0f, -40.0f, 50.0f, -65.0f, 75.0f, -90.0f };

            static Layout layout()
            {
                Layout l;
                auto ms = [] (float v, int) { return msText (v, 0); };
                l.add (choiceParam ("share", "Shared out", { "By pitch", "By hit" }, 0));
                l.add (floatParam ("low", "Arm 1 up to", logRange (40.0f, 800.0f, 150.0f), 150.0f, hzText, "Hz"));
                l.add (floatParam ("high", "Arm 8 from", logRange (1500.0f, 16000.0f, 6000.0f), 6000.0f, hzText, "Hz"));
                l.add (floatParam ("reach", "Reach", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("will", "Will", { 0.0f, 100.0f, 0.1f }, 20.0f, pctText, "%"));
                l.add (floatParam ("stirs", "Stirs", logRange (0.05f, 20.0f, 1.0f), 1.0f, [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " /s"; }, "/s"));
                l.add (choiceParam ("moves", "The will moves", { "Places", "Places and levels", "Pitches too" }, 1));
                l.add (floatParam ("touch", "Touch", { 0.0f, 100.0f, 0.1f }, 35.0f, pctText, "%"));
                l.add (floatParam ("run", "From arm to arm", logRange (4.0f, 500.0f, 60.0f), 60.0f, ms, "ms"));
                l.add (choiceParam ("runs", "The touch runs", { "In its own time", "By 1/32", "By 1/16", "By 1/8" }, 0));
                l.add (floatParam ("cords", "Cords", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("grip", "Grip", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("hold", "Hold", logRange (0.05f, 20.0f, 1.0f), 1.0f, [] (float v, int) { return msText (v * 1000.0f, 0); }, "s"));
                l.add (floatParam ("morsel", "Morsel", logRange (12.0f, 500.0f, 110.0f), 110.0f, ms, "ms"));
                l.add (choiceParam ("bite", "A morsel is", { "Its own length", "1/32", "1/16", "1/8", "1/4" }, 0));
                for (int k = 0; k < el::arms; ++k)
                {
                    const juce::String id = "a" + juce::String (k + 1), arm = "Arm " + juce::String (k + 1) + " ";
                    l.add (floatParam (id + "lev", arm + "Level", { -60.0f, 12.0f, 0.1f }, 0.0f, [] (float v, int) { return v <= -59.95f ? juce::String ("Off") : dbText (v, 0); }, "dB"));
                    l.add (floatParam (id + "pan", arm + "Place", { -100.0f, 100.0f, 0.1f }, fan[(size_t) k], [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("Centre") : (v < 0 ? "L " : "R ") + tonkori::numbers::upTo (std::abs (v), 1); }));
                    l.add (floatParam (id + "pit", arm + "Pitch", { -12.0f, 12.0f, 0.01f }, 0.0f, [] (float v, int) { return (v > 0.0f ? "+" : "") + tonkori::numbers::upTo (v, 2) + " st"; }, "st"));
                    juce::NormalisableRange<float> late (0.0f, 1000.0f, 0.1f, 0.4f); l.add (floatParam (id + "del", arm + "Delay", late, 0.0f, ms, "ms"));
                }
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
            void resetState() override { engine.reset(); live.pokes.store (0); }
            double getTailLengthSeconds() const override { return 1.5 + v ("hold") + (double) v ("run") * 0.005; }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || chans <= 0) return;
                double bpm = 120.0;
                if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);

                el::Controls c; const double beat = 60.0 / bpm;
                c.share = juce::roundToInt (v ("share")); c.low = v ("low"); c.high = v ("high"); c.reach = v ("reach") * 0.01;
                c.will = v ("will") * 0.01; c.stirs = v ("stirs"); c.moves = juce::roundToInt (v ("moves"));
                const int runs = juce::roundToInt (v ("runs")), bite = juce::roundToInt (v ("bite"));
                c.touch = v ("touch") * 0.01; c.run = runs > 0 ? beat * 0.125 * (double) (1 << (runs - 1)) : v ("run") * 0.001; c.cords = v ("cords") * 0.01;
                c.grip = v ("grip") * 0.01; c.hold = v ("hold"); c.morsel = bite > 0 ? beat * 0.125 * (double) (1 << (bite - 1)) : v ("morsel") * 0.001;
                // (the middle of a control is exactly nothing: on some processors a knob's own arithmetic leaves a millionth there)
                auto middle = [] (float x, float least) { return std::abs (x) < least ? 0.0 : (double) x; };
                for (size_t k = 0; k < (size_t) el::arms; ++k) { c.level[k] = middle (v (ids[k].level), 0.05f); c.place[k] = middle (v (ids[k].place), 0.05f) * 0.01; c.pitch[k] = middle (v (ids[k].pitch), 0.005f); c.delay[k] = middle (v (ids[k].delay), 0.05f) * 0.001; }
                engine.set (c);
                // (an arm poked in the window)
                if (const int pokes = live.pokes.exchange (0); pokes != 0) for (int k = 0; k < el::arms; ++k) if (pokes & (1 << k)) engine.poke (k);

                std::array<double*, maxChannels> at {}; double top = 0.0;
                for (int k = 0; k < chans; ++k) { at[(size_t) k] = io.getWritePointer (k); top = juce::jmax (top, io.getMagnitude (k, 0, n)); }
                engine.process (at.data(), chans, n);

                // for the window: how it is, and the loudest since it last looked
                const auto s = engine.state(); constexpr auto plain = std::memory_order_relaxed;
                for (size_t k = 0; k < (size_t) el::arms; ++k) { live.level[k].store ((float) (s.level[k] * s.gain[k]), plain); live.place[k].store ((float) s.place[k], plain); live.gain[k].store ((float) s.gain[k], plain); live.grip[k].store ((float) s.grip[k], plain); live.sparks[k].store (s.sparks[k], plain); live.hits[k].store (s.hits[k], plain); }
                live.touched.store (s.touched, plain);
                for (int k = 0; k < chans; ++k) top = juce::jmax (top, io.getMagnitude (k, 0, n));
                if (const auto loud = (float) top; loud > live.peak.load (plain)) live.peak.store (loud, plain);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<eledone3d::Panel> (*this, live); }
            el::State now() const { return engine.state(); }
            void poke (int arm) { live.pokes.fetch_or (1 << arm); }

            eledone3d::Live live;

        private:
            struct Ids { const char *level, *place, *pitch, *delay; };
            static constexpr std::array<Ids, el::arms> ids { { { "a1lev", "a1pan", "a1pit", "a1del" }, { "a2lev", "a2pan", "a2pit", "a2del" }, { "a3lev", "a3pan", "a3pit", "a3del" }, { "a4lev", "a4pan", "a4pit", "a4del" }, { "a5lev", "a5pan", "a5pit", "a5del" }, { "a6lev", "a6pan", "a6pit", "a6del" }, { "a7lev", "a7pan", "a7pit", "a7del" }, { "a8lev", "a8pan", "a8pit", "a8del" } } };
            el::Engine engine;
            double rate = 48000.0;
        };
    }

    std::unique_ptr<Processor> makeEledone() { return std::make_unique<Eledone>(); }
    Info eledoneInfo() { return Eledone::info(); }
    bool eledoneStateForTest (Processor& p, eledone::State& s) { auto* m = dynamic_cast<Eledone*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
    bool eledonePokeForTest (Processor& p, int arm) { auto* m = dynamic_cast<Eledone*> (&p); if (m == nullptr) return false; m->poke (arm); return true; }
}
