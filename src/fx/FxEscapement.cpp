#include "Miniature.h"
#include "FxProcessors.h"
#include "EscapementDsp.h"

/*  Escapement (Tonkori Miniatures): a double pendulum moves two resonant filters. The DSP is EscapementDsp.h; this is
    the processor and its stage: the pendulum itself, its arms at the angles the integrator gives, with a fading
    trace of the lower bob, and each filter's centre on a scale beside it. */

namespace tonkori::fx
{
    namespace
    {
        namespace ep = escapement;
        namespace col = tonkori::ui::colours;

        class Escapement : public Miniature
        {
        public:
            static constexpr int history = 160;     // the arms' angles, every 20 ms

            Escapement() : Miniature (info(), layout())
            {
                lengthP = rawPtr ("length"); pushP = rawPtr ("push"); frictionP = rawPtr ("friction"); depthP = rawPtr ("depth");
                nudgeP = rawPtr ("nudge"); lockP = rawPtr ("lock"); resP = rawPtr ("resonance");
            }

            static Info info()
            {
                Info i { "fx.escapement", "Escapement", Miniature::category, "Tonkori original",
                         "A double pendulum moves two resonant filters: a gentle push swings steadily, a hard one never repeats" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("length", "Length", logRange (0.1f, 10.0f, 1.0f), 1.0f,
                                   [] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " m  (" + juce::String (ep::periodOf ((double) v), 2) + " s)"; }, "m"));
                l.add (floatParam ("push", "Push", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("friction", "Friction", { 0.0f, 100.0f, 0.1f }, 10.0f, pctText, "%"));
                l.add (floatParam ("depth", "Depth", { 0.0f, 100.0f, 0.1f }, 60.0f, pctText, "%"));
                l.add (boolParam ("nudge", "Nudge", false));
                l.add (choiceParam ("lock", "Lock to tempo", { "Off", "A swing a beat", "A swing in two beats", "A swing a bar" }, 0));
                l.add (floatParam ("resonance", "Resonance", logRange (1.0f, 16.0f, 5.0f), 6.0f, qText));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "push", "friction", "length", "depth" }; }
            juce::StringArray lidIds() const override { return { "lock", "resonance", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "nudge", "Nudge", "Pushes the lower arm along its swing while you hold it; let go and the push stops (the swing it caused carries on)", 'n', 0.0, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "Upper arm's start", "x Push's", 1.0, 0.03, true },
                    { "Lower arm's start", "x Push's", 1.0, 0.03, true },
                };
                return t;
            }

            void prepareMiniature (double r, int, int) override { engine.prepare (r); epochSeen = 0; stepSamples = std::max (1, (int) std::lround (r * 0.02)); }
            void resetState() override { engine.reset(); }
            double getTailLengthSeconds() const override { return 0.5; }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                // a new serial starts the pendulum again from its new place
                if (serialEpoch() != epochSeen || exact() != exactSeen) { if (epochSeen != 0) engine.reset(); epochSeen = serialEpoch(); exactSeen = exact(); }
                ep::Controls c;
                const int lock = juce::roundToInt (lockP->load());
                c.length = lock == 0 ? (double) lengthP->load() : ep::lengthFor ((lock == 1 ? 1.0 : (lock == 2 ? 2.0 : 4.0)) * 60.0 / bpm());
                c.push = (double) pushP->load() * 0.01;
                c.friction = (double) frictionP->load() * 0.01;
                c.depth = (double) depthP->load() * 0.01;
                c.q = (double) resP->load();
                c.nudge = nudgeP->load() > 0.5f || midiHolds (0);
                c.start = { tolerance (0), tolerance (1) };
                c.solo = solo.load();
                engine.setControls (c);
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
                        arm1[(size_t) at].store (engine.lastT1, std::memory_order_relaxed);
                        arm2[(size_t) at].store (engine.lastT2, std::memory_order_relaxed);
                        written.store (at, std::memory_order_release);
                    }
                }
                shown[0].store (engine.lastT1); shown[1].store (engine.lastT2); shown[2].store (engine.f1); shown[3].store (engine.f2);
                shown[4].store (engine.energy()); shown[5].store (engine.targetEnergy()); shown[6].store (c.length); shown[7].store (c.nudge ? 1.0 : 0.0);
            }

            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (auto& s : shown) v.push_back (s.load());
                return v;
            }
            double handActivity (int index) const override { return index == 0 ? shown[7].load() : 0.0; }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

            std::atomic<int> solo { -1 };

        private:
            std::atomic<float>* lengthP = nullptr, * pushP = nullptr, * frictionP = nullptr, * depthP = nullptr, * nudgeP = nullptr, * lockP = nullptr, * resP = nullptr;
            ep::Engine engine;
            std::array<std::atomic<double>, 8> shown {};
            std::array<std::atomic<double>, history> arm1 {}, arm2 {};
            std::atomic<int> written { 0 };
            std::uint32_t epochSeen = 0;
            bool exactSeen = false;
            int stepSamples = 960, phase = 0;
        };

        void Escapement::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            auto r = area.reduced (16.0f, 12.0f);
            auto scaleArea = r.removeFromRight (150.0f);
            const auto pivot = juce::Point<float> (r.getCentreX(), r.getY() + 16.0f);
            const float arm = (r.getHeight() - 30.0f) * 0.48f;
            auto tip = [&] (double t1, double t2)
            {
                const auto p1 = pivot + juce::Point<float> ((float) std::sin (t1), (float) std::cos (t1)) * arm;
                return std::make_pair (p1, p1 + juce::Point<float> ((float) std::sin (t2), (float) std::cos (t2)) * arm);
            };
            // the lower bob's trace, fading with age
            const int at = written.load (std::memory_order_acquire);
            juce::Point<float> prev;
            for (int k = history - 1; k >= 0; --k)
            {
                const int idx = (at - k + history) % history;
                const auto p = tip (arm1[(size_t) idx].load (std::memory_order_relaxed), arm2[(size_t) idx].load (std::memory_order_relaxed)).second;
                if (k < history - 1)
                {
                    g.setColour (miniui::roleColour (0).withAlpha (0.65f * (1.0f - (float) k / history)));
                    g.drawLine ({ prev, p }, 1.4f);
                }
                prev = p;
            }
            // the pendulum
            const auto pts = tip (shown[0].load(), shown[1].load());
            g.setColour (col::lineStrong);
            g.fillRect (juce::Rectangle<float> (60.0f, 4.0f).withCentre (pivot.translated (0.0f, -3.0f)));
            g.setColour (col::text);
            g.drawLine ({ pivot, pts.first }, 2.0f);
            g.drawLine ({ pts.first, pts.second }, 2.0f);
            for (auto p : { pts.first, pts.second }) g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (p));
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (pivot));

            // what it is doing
            const double L = shown[6].load(), E = shown[4].load(), Et = shown[5].load();
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText (juce::String (L, L < 1.0 ? 2 : 1) + " m   a gentle swing takes " + juce::String (ep::periodOf (L), 3) + " s",
                        juce::Rectangle<float> (r.getX(), r.getY(), 360.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::font (11.5f));
            g.drawText ("energy " + juce::String (E, 3) + " J/kg of " + juce::String (Et, 3) + (shown[7].load() > 0.5 ? juce::String ("   NUDGE") : juce::String()),
                        juce::Rectangle<float> (r.getX(), r.getY() + 18.0f, 360.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft);

            // each filter on its scale, 50 Hz to 8 kHz
            auto sc = scaleArea.reduced (10.0f, 18.0f);
            auto yAt = [&] (double f) { return sc.getBottom() - (float) (std::log (f / 50.0) / std::log (8000.0 / 50.0)) * sc.getHeight(); };
            g.setColour (col::lineStrong);
            g.drawVerticalLine ((int) sc.getCentreX(), sc.getY(), sc.getBottom());
            g.setFont (tonkori::ui::mono (9.5f));
            for (double f : { 100.0, 300.0, 1000.0, 3000.0 })
            {
                g.setColour (col::textFaint);
                g.drawText (f < 1000.0 ? juce::String ((int) f) : juce::String ((int) (f / 1000.0)) + "k", juce::Rectangle<float> (sc.getX() - 6.0f, yAt (f) - 6.0f, 40.0f, 12.0f).toNearestInt(), juce::Justification::centredLeft);
            }
            const double f1 = shown[2].load(), f2 = shown[3].load();
            for (int k = 0; k < 2; ++k)
            {
                const double f = k == 0 ? f1 : f2;
                const float y = yAt (juce::jlimit (50.0, 8000.0, f));
                g.setColour (miniui::roleColour (k == 0 ? 1 : 2));
                g.fillRoundedRectangle (juce::Rectangle<float> (38.0f, 8.0f).withCentre ({ sc.getCentreX(), y }), 3.0f);
                g.setColour (col::text);
                g.drawText (juce::String (k == 0 ? "upper " : "lower ") + (f < 1000.0 ? tonkori::numbers::whole (f) + " Hz" : juce::String (f / 1000.0, 2) + " kHz"),
                            juce::Rectangle<float> (sc.getCentreX() + 22.0f, y - 6.0f, 90.0f, 12.0f).toNearestInt(), juce::Justification::centredLeft);
            }
        }
    }

    std::unique_ptr<Processor> makeEscapement() { return std::make_unique<Escapement>(); }
    Info escapementInfo()                       { return Escapement::info(); }
    void escapementSoloForTest (Processor& p, int filter) { if (auto* e = dynamic_cast<Escapement*> (&p)) e->solo.store (filter); }
}
