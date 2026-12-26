#include "Miniature.h"
#include "FxProcessors.h"
#include "SpringtideDsp.h"

/*  Springtide (Tonkori Miniatures): a spring tank you can kick. The DSP is SpringtideDsp.h; this is the processor and
    its stage: the tank from above, each spring a coil whose turns move with the wave running along it (the spring's
    own output, drawn along its length at the time the wave takes to get there). */

namespace tonkori::fx
{
    namespace
    {
        namespace sp = springtide;
        namespace col = tonkori::ui::colours;

        class Springtide : public Miniature
        {
        public:
            static constexpr int history = 128;       // each spring's output, every millisecond

            Springtide() : Miniature (info(), layout())
            {
                springsP = rawPtr ("springs"); tensionP = rawPtr ("tension"); driveP = rawPtr ("drive"); mixP = rawPtr ("mix"); kickP = rawPtr ("kick");
            }

            static Info info()
            {
                Info i { "fx.springtide", "Springtide", Miniature::category, "Tonkori original",
                         "A spring tank you can kick: one to three springs whose echoes are chirps, highs first, longer each time round" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("springs", "Springs", { 1.0f, 3.0f, 1.0f }, 3.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }));
                l.add (floatParam ("tension", "Tension", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("drive", "Drive", { 0.0f, 100.0f, 0.1f }, 20.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 35.0f, pctText, "%"));
                l.add (boolParam ("kick", "Kick", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "drive", "springs", "tension", "mix" }; }
            juce::StringArray lidIds() const override { return { "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "kick", "Kick", "Jolts the tank while you hold it: a thump and a rattle every 90 to 150 ms. Let go and what it set ringing rings out", 'k', 0.0, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "Spring 1's length", "m", sp::lengths[0], 0.03, true },
                    { "Spring 2's length", "m", sp::lengths[1], 0.03, true },
                    { "Spring 3's length", "m", sp::lengths[2], 0.03, true },
                };
                return t;
            }

            void prepareMiniature (double r, int, int) override
            {
                engine.prepare (r);
                stepSamples = std::max (1, (int) std::lround (r * 0.001));
                for (auto& h : coil) for (auto& v : h) v.store (0.0);
            }
            void resetState() override { engine.reset(); }
            double getTailLengthSeconds() const override { return sp::t60At ((double) tensionP->load() * 0.01) * 1.2; }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                sp::Controls c;
                c.springs = juce::roundToInt (springsP->load());
                c.tension = (double) tensionP->load() * 0.01;
                c.drive = (double) driveP->load() * 0.01;
                c.mix = (double) mixP->load() * 0.01;
                c.kick = kickP->load() > 0.5f || midiHolds (0);
                for (int s = 0; s < 3; ++s) c.length[(size_t) s] = tolerance (s);
                c.solo = solo.load();
                engine.setControls (c);
                // in pieces of a millisecond, so the picture has each spring's output every millisecond
                int done = 0;
                while (done < n)
                {
                    const int m = std::min (n - done, stepSamples - phase);
                    engine.process (io.getWritePointer (0) + done, ch > 1 ? io.getWritePointer (1) + done : nullptr, m);
                    done += m; phase += m;
                    if (phase >= stepSamples)
                    {
                        phase = 0;
                        const int at = (written.load (std::memory_order_relaxed) + 1) % history;
                        for (int s = 0; s < 3; ++s) coil[(size_t) s][(size_t) at].store (engine.displacement (s), std::memory_order_relaxed);
                        written.store (at, std::memory_order_release);
                    }
                }
                shownLevel.store (engine.level);
                shownKick.store (engine.kickActive);
            }

            std::vector<double> stageNumbers() const override
            {
                const int at = written.load();
                return { coil[0][(size_t) at].load(), coil[1][(size_t) at].load(), coil[2][(size_t) at].load(), shownLevel.load(), shownKick.load() };
            }
            double handActivity (int index) const override { return index == 0 ? shownKick.load() : 0.0; }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

            /** The self-test listens to one spring at a time (-1: all, as the controls say). */
            std::atomic<int> solo { -1 };

        private:
            std::atomic<float>* springsP = nullptr, * tensionP = nullptr, * driveP = nullptr, * mixP = nullptr, * kickP = nullptr;
            sp::Engine engine;
            std::array<std::array<std::atomic<double>, history>, 3> coil {};
            std::atomic<int> written { 0 };
            std::atomic<double> shownLevel { 0.0 }, shownKick { 0.0 };
            int stepSamples = 48, phase = 0;
        };

        void Springtide::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 14.0f);
            const int count = juce::roundToInt (springsP->load());
            const double tension = (double) tensionP->load() * 0.01;
            // the tank
            const auto tank = springtideTank (area);
            g.setColour (col::panel);
            g.fillRoundedRectangle (tank, 6.0f);
            g.setColour (col::lineStrong);
            g.drawRoundedRectangle (tank, 6.0f, 1.2f);
            const float x0 = tank.getX() + 40.0f, x1 = tank.getRight() - 40.0f;
            // the transducers at each end
            g.setColour (col::lineStrong);
            for (auto& end : springtideEnds (area)) g.fillRoundedRectangle (end, 3.0f);
            const int at = written.load (std::memory_order_acquire);
            for (int s = 0; s < 3; ++s)
            {
                const bool on = s < count;
                const float y = springtideLine (area, s);
                const double len = tolerance (s);
                const float x1s = x0 + (x1 - x0) * (float) (len / sp::lengths[2]);
                const double halfTripMs = 0.5 * sp::spacing (len, tension) * 1000.0;
                juce::Path coilPath;
                const int turns = (int) (len * 160.0);
                const int pts = turns * 12;
                for (int k = 0; k <= pts; ++k)
                {
                    const float u = (float) k / pts;
                    // the wave along the spring: what left the input end u of a half trip ago
                    const int lag = juce::jlimit (0, history - 1, (int) std::lround (u * halfTripMs));
                    const double d = on ? coil[(size_t) s][(size_t) ((at - lag + history) % history)].load (std::memory_order_relaxed) : 0.0;
                    const float disp = (float) juce::jlimit (-1.0, 1.0, d * 6.0) * 10.0f;
                    const float ph = u * (float) turns * juce::MathConstants<float>::twoPi;
                    const float x = x0 + (x1s - x0) * u + 3.0f * std::cos (ph);
                    const float yy = y + 7.0f * std::sin (ph) + disp;
                    if (k == 0) coilPath.startNewSubPath (x, yy); else coilPath.lineTo (x, yy);
                }
                g.setColour (on ? col::text.withAlpha (0.85f) : col::textFaint.withAlpha (0.35f));
                g.strokePath (coilPath, juce::PathStrokeType (1.2f));
                g.setColour (on ? col::textDim : col::textFaint);
                g.setFont (tonkori::ui::mono (10.0f));
                g.drawText (juce::String (len * 100.0, 1) + " cm   " + juce::String (sp::spacing (len, tension) * 1000.0, 1) + " ms",
                            springtideWords (area, s, len).toNearestInt(), juce::Justification::centredRight);
            }
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText (juce::String (count) + (count == 1 ? " spring" : " springs") + ", rings " + juce::String (sp::t60At (tension), 1) + " s to -60 dB",
                        juce::Rectangle<float> (r.getX(), r.getY(), 360.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            if (shownKick.load() > 0.5)
            {
                g.setColour (miniui::roleColour (0));
                g.setFont (tonkori::ui::font (12.0f, true));
                g.drawText ("KICK", juce::Rectangle<float> (r.getRight() - 80.0f, r.getY(), 80.0f, 18.0f).toNearestInt(), juce::Justification::centredRight);
            }
        }
    }

    juce::Rectangle<float> springtideTank (juce::Rectangle<float> stage)  { return stage.reduced (18.0f, 14.0f).withTrimmedTop (24.0f).withTrimmedBottom (10.0f); }

    std::array<juce::Rectangle<float>, 2> springtideEnds (juce::Rectangle<float> stage)
    {
        const auto tank = springtideTank (stage);
        const auto plate = juce::Rectangle<float> (16.0f, tank.getHeight() - 30.0f).withPosition (tank.getX() + 22.0f, tank.getY() + 15.0f);
        return { plate, plate.withX (tank.getRight() - 38.0f) };
    }

    float springtideLine (juce::Rectangle<float> stage, int spring)
    {
        const auto tank = springtideTank (stage);
        return tank.getY() + tank.getHeight() * (0.25f + 0.25f * (float) spring);
    }

    juce::Rectangle<float> springtideWords (juce::Rectangle<float> stage, int spring, double length)
    {
        const auto tank = springtideTank (stage);
        const float x0 = tank.getX() + 40.0f, x1 = tank.getRight() - 40.0f;
        const float end = std::min (x1, x0 + (x1 - x0) * (float) (length / springtide::lengths[2]));      // under the coil's far end
        return juce::Rectangle<float> (end - 140.0f, springtideLine (stage, spring) + tank.getHeight() * 0.125f - 7.0f, 140.0f, 14.0f);
    }

    std::unique_ptr<Processor> makeSpringtide() { return std::make_unique<Springtide>(); }
    Info springtideInfo()                       { return Springtide::info(); }
    void springtideSoloForTest (Processor& p, int spring) { if (auto* s = dynamic_cast<Springtide*> (&p)) s->solo.store (spring); }
}
