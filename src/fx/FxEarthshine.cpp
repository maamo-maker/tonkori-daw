#include "Miniature.h"
#include "FxProcessors.h"
#include "EarthshineDsp.h"

/*  Earthshine (Tonkori Miniatures): how far away the sound is, from 1 m to the Moon. The DSP is EarthshineDsp.h; this
    is the processor around it and its stage: the path from the Earth to the Moon on a logarithmic line, the sound
    travelling out along it at its arrival time and, with Return or Call, coming back. */

namespace tonkori::fx
{
    namespace
    {
        namespace es = earthshine;
        namespace col = tonkori::ui::colours;

        juce::String grouped (double v)
        {
            auto s = juce::String ((juce::int64) std::llround (v));
            for (int i = s.length() - 3; i > 0; i -= 3) s = s.substring (0, i) + "," + s.substring (i);
            return s;
        }
        juce::String distanceText (double d)
        {
            if (d >= es::moon * 0.99999) return "384,400 km";
            if (d < 10.0) return juce::String (d, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " m";
            if (d < 1000.0) return grouped (d) + " m";
            if (d < 10000.0) return juce::String (d / 1000.0, 2) + " km";
            return grouped (d / 1000.0) + " km";
        }
        juce::String secondsText (double s)
        {
            if (s < 0.001) return tonkori::numbers::whole (s * 1.0e6) + " us";
            if (s < 1.0) return juce::String (s * 1000.0, s < 0.01 ? 2 : 1) + " ms";
            return juce::String (s, 4) + " s";
        }

        class Earthshine : public Miniature
        {
        public:
            static constexpr int history = 96;

            Earthshine() : Miniature (info(), layout())
            {
                distP = rawPtr ("dist"); weatherP = rawPtr ("weather"); returnP = rawPtr ("return"); mixP = rawPtr ("mix");
                callP = rawPtr ("call"); followP = rawPtr ("follow");
            }

            static Info info()
            {
                Info i { "fx.earthshine", "Earthshine", Miniature::category, "Tonkori original",
                         "How far away the sound is, from 1 m to the Moon on one control: air, then a telephone line, shortwave, and space" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                juce::NormalisableRange<float> range (1.0f, (float) es::moon,
                    [] (float, float, float v) { return (float) es::distanceAt ((double) v); },
                    [] (float, float, float d) { return (float) es::positionOf ((double) d); });
                l.add (floatParam ("dist", "Distance", range, 1.0f, [] (float v, int) { return distanceText ((double) v); }, "m"));
                l.add (floatParam ("weather", "Weather", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("return", "Return", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (boolParam ("call", "Call", false));
                l.add (boolParam ("follow", "Level follows distance", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "dist", "weather", "return", "mix" }; }
            juce::StringArray lidIds() const override { return { "follow", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "call", "Call", "The far end answers while you hold it: what arrived comes back again and again, a round trip apart", 'c', 0.02, true } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "The line's low edge", "Hz", 300.0, 0.03, true },
                    { "The line's high edge", "Hz", 3400.0, 0.03, true },
                };
                return t;
            }
            juce::String serialSetsAlso() const override { return "how shortwave fades, how the Moon flutters and how the air stirs"; }

            void prepareMiniature (double r, int, int) override
            {
                engine.prepare (r);
                samples.store (0);
                for (auto& h : sent) h.store (0.0);
            }
            void resetState() override { engine.reset(); }
            double getTailLengthSeconds() const override { return 2.0 * es::Engine::oneWay ((double) distP->load()) + 3.0; }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                es::Controls c;
                c.distance = juce::jlimit (1.0, es::moon, (double) distP->load());
                c.weather = (double) weatherP->load() * 0.01;
                c.returnLevel = (double) returnP->load() * 0.01;
                c.mix = (double) mixP->load() * 0.01;
                c.call = callP->load() > 0.5f || midiHolds (0);
                c.levelFollows = followP->load() > 0.5f;
                c.lowEdge = tolerance (0);
                c.highEdge = tolerance (1);
                c.seed = seed();
                engine.setControls (c);

                // what was sent this block, for the picture
                double peak = 0.0;
                for (int k = 0; k < ch; ++k)
                {
                    const auto mm = io.findMinMax (k, 0, n);
                    peak = std::max ({ peak, std::abs (mm.getStart()), std::abs (mm.getEnd()) });
                }
                engine.process (io.getWritePointer (0), ch > 1 ? io.getWritePointer (1) : nullptr, n);

                const auto at = samples.load (std::memory_order_relaxed) + n;
                const int slot = (int) ((at / std::max (1, (int) (rate() * 0.02))) % history);
                sent[(size_t) slot].store (std::max (peak, slot == lastSlot ? sent[(size_t) slot].load (std::memory_order_relaxed) : 0.0), std::memory_order_relaxed);
                sentAt[(size_t) slot].store (at, std::memory_order_relaxed);
                lastSlot = slot;
                samples.store (at, std::memory_order_release);
                shown[0].store (engine.lastD); shown[1].store (engine.lastW[0]); shown[2].store (engine.lastW[1]);
                shown[3].store (engine.lastW[2]); shown[4].store (engine.lastW[3]); shown[5].store (engine.lastFa1);
                shown[6].store (engine.lastFa2); shown[7].store (engine.lastTau); shown[8].store (engine.farLevel);
                shown[9].store (engine.backLevel); shown[10].store (engine.lastCall);
            }

            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (auto& s : shown) v.push_back (s.load());
                return v;
            }
            double handActivity (int index) const override { return index == 0 ? shown[10].load() : 0.0; }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        private:
            std::atomic<float>* distP = nullptr, * weatherP = nullptr, * returnP = nullptr, * mixP = nullptr, * callP = nullptr, * followP = nullptr;
            es::Engine engine;
            std::array<std::atomic<double>, 11> shown {};
            std::array<std::atomic<double>, history> sent {};
            std::array<std::atomic<juce::int64>, history> sentAt {};
            std::atomic<juce::int64> samples { 0 };
            int lastSlot = -1;
        };

        //==============================================================================
        void Earthshine::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const double d = shown[0].load();
            const std::array<double, 4> w { shown[1].load(), shown[2].load(), shown[3].load(), shown[4].load() };
            const auto r = area.reduced (18.0f, 14.0f);
            const float axisY = r.getBottom() - 30.0f;
            const float x0 = r.getX() + 34.0f, x1 = r.getRight() - 34.0f;
            auto xAt = [&] (double metres) { return x0 + (float) es::positionOf (metres) * (x1 - x0); };

            // the four paths, as bands along the line
            const char* names[] { "AIR", "LINE", "SHORTWAVE", "SPACE" };
            const double bounds[] { 1.0, es::airEnd, es::lineEnd, es::radioEnd, es::moon };
            for (int z = 0; z < 4; ++z)
            {
                const float a = xAt (bounds[z]), b = xAt (bounds[z + 1]);
                g.setColour (col::text.withAlpha (0.03f + 0.09f * (float) w[(size_t) z]));
                g.fillRect (juce::Rectangle<float> (a, r.getY() + 18.0f, b - a, axisY - r.getY() - 18.0f));
                g.setColour (w[(size_t) z] > 0.01 ? col::text : col::textFaint);
                g.setFont (tonkori::ui::font (10.5f, true));
                g.drawText (names[z], juce::Rectangle<float> (a, r.getY(), b - a, 16.0f).toNearestInt(), juce::Justification::centred);
            }
            // the axis and its landmarks
            g.setColour (col::lineStrong);
            g.drawHorizontalLine ((int) axisY, x0, x1);
            g.setFont (tonkori::ui::mono (10.0f));
            for (double m : { 1.0, 10.0, 100.0, 1.0e3, 1.0e4, 1.0e5, 1.0e6, 1.0e7, 1.0e8 })
            {
                const float x = xAt (m);
                g.setColour (col::lineStrong);
                g.drawVerticalLine ((int) x, axisY - 4.0f, axisY + 4.0f);
                g.setColour (col::textFaint);
                const auto label = m < 1000.0 ? juce::String ((int) m) + " m" : grouped (m / 1000.0) + " km";
                g.drawText (label, juce::Rectangle<float> (x - 40.0f, axisY + 6.0f, 80.0f, 12.0f).toNearestInt(), juce::Justification::centred);
            }
            // the Earth, and the Moon with its dark side lit by the Earth
            const float bodyY = axisY - 44.0f;
            auto earth = juce::Rectangle<float> (26.0f, 26.0f).withCentre ({ r.getX() + 13.0f, bodyY });
            g.setColour (col::trackColour (0));
            g.fillEllipse (earth);
            g.setColour (col::bg.withAlpha (0.35f));
            g.fillEllipse (earth.withTrimmedRight (13.0f));
            auto moonBox = juce::Rectangle<float> (22.0f, 22.0f).withCentre ({ r.getRight() - 11.0f, bodyY });
            g.setColour (col::textFaint.withAlpha (0.55f));
            g.fillEllipse (moonBox);                                      // earthshine: the dark side, faintly lit
            juce::Path crescent;
            crescent.addEllipse (moonBox);
            g.setColour (col::text);
            g.saveState();
            g.reduceClipRegion (crescent);
            g.excludeClipRegion (moonBox.translated (-5.0f, 0.0f).getSmallestIntegerContainer());
            g.fillEllipse (moonBox);
            g.restoreState();

            // where the sound is heard, and what it takes to get there
            const float xd = xAt (d);
            g.setColour (col::text);
            g.drawVerticalLine ((int) xd, r.getY() + 18.0f, axisY);
            const double one = es::Engine::oneWay (d);
            g.setFont (tonkori::ui::fontMedium (15.0f));
            const auto head = distanceText (d) + (d <= 1.0 ? juce::String ("   the input itself") : "   arrives " + secondsText (one) + " later");
            const float tx = juce::jlimit (r.getX(), r.getRight() - 300.0f, xd + 8.0f);
            g.drawText (head, juce::Rectangle<float> (tx, r.getY() + 22.0f, 300.0f, 20.0f).toNearestInt(), juce::Justification::centredLeft);
            if (raw ("return") > 0.0f || shown[10].load() > 0.0)
            {
                g.setColour (col::textDim);
                g.setFont (tonkori::ui::font (12.0f));
                g.drawText ("returns " + secondsText (2.0 * one) + " later" + (shown[10].load() > 0.5 ? juce::String ("   the far end answers") : juce::String()),
                            juce::Rectangle<float> (tx, r.getY() + 42.0f, 300.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft);
            }

            // the sound on its way: what was sent, each 20 ms, travelling out (and, with a return, back)
            const auto now = samples.load (std::memory_order_acquire);
            const double sr = rate() > 0.0 ? rate() : 48000.0;
            const bool returning = raw ("return") > 0.0f || shown[10].load() > 0.0;
            for (int i = 0; i < history; ++i)
            {
                const double lvl = sent[(size_t) i].load (std::memory_order_relaxed);
                if (lvl < 1.0e-4 || one <= 0.0) continue;
                const double age = (double) (now - sentAt[(size_t) i].load (std::memory_order_relaxed)) / sr;
                double p = age / one;
                if (p < 0.0 || p > (returning ? 2.0 : 1.0)) continue;
                if (p > 1.0) p = 2.0 - p;
                const float x = earth.getRight() + (float) p * (xd - earth.getRight());
                const float s = 3.0f + 7.0f * (float) std::min (1.0, std::sqrt (lvl));
                g.setColour (miniui::roleColour (0).withAlpha (0.35f + 0.6f * (float) std::min (1.0, lvl * 2.0)));
                g.fillEllipse (juce::Rectangle<float> (s, s).withCentre ({ x, bodyY }));
            }

            // shortwave's two paths: the comb they make, now
            if (w[2] > 0.02)
            {
                auto box = juce::Rectangle<float> (180.0f, 54.0f).withPosition (r.getRight() - 190.0f, r.getY() + 64.0f);
                g.setColour (col::panel.withAlpha (0.9f));
                g.fillRoundedRectangle (box, 4.0f);
                const double a1 = shown[5].load(), a2 = shown[6].load(), tau = shown[7].load();
                juce::Path p;
                for (int k = 0; k <= 90; ++k)
                {
                    const double f = 4500.0 * k / 90.0;
                    const double re = a1 + a2 * std::cos (mini::twoPi * f * tau), im = -a2 * std::sin (mini::twoPi * f * tau);
                    const double m = std::sqrt (re * re + im * im) / std::max (1.0e-6, a1 + a2);
                    const float x = box.getX() + 6.0f + (box.getWidth() - 12.0f) * (float) k / 90.0f;
                    const float y = box.getBottom() - 6.0f - (box.getHeight() - 16.0f) * (float) m;
                    if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                g.setColour (col::text.withAlpha (0.85f));
                g.strokePath (p, juce::PathStrokeType (1.3f));
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::font (10.0f));
                g.drawText ("two paths, " + juce::String (tau * 1000.0, 2) + " ms apart", box.reduced (6.0f, 2.0f).removeFromTop (12.0f).toNearestInt(), juce::Justification::centredLeft);
            }
        }
    }

    std::unique_ptr<Processor> makeEarthshine() { return std::make_unique<Earthshine>(); }
    Info earthshineInfo()                       { return Earthshine::info(); }
}
