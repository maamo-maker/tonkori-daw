#include "EqCore.h"
#include "FxProcessors.h"

/*  Parametric EQ (4 bands, the outer ones switchable to shelf / pass filter), Graphic EQ (10
    octave bands, +/-24 dB) and Precision EQ (5 fully parametric bands of any type, Q up to 100,
    pass filters to 48 dB/oct; the EqX of this set). */

namespace tonkori::fx
{
    namespace
    {
        const juce::Colour bandColours[] { juce::Colour (0xffe8a23a), juce::Colour (0xff4fc3a1), juce::Colour (0xff5b9df0),
                                           juce::Colour (0xffb784e8), juce::Colour (0xffe5697a), juce::Colour (0xff9bc34a),
                                           juce::Colour (0xff4cc2e0), juce::Colour (0xffd9b44a), juce::Colour (0xffe07fc0),
                                           juce::Colour (0xff8a9cf0) };

        //==============================================================================
        class EqProcessor : public Processor
        {
        public:
            EqProcessor (const Info& i, std::vector<BandSpec> s, float curveRange)
                : Processor (i, makeLayout (s)), specs (std::move (s)), range (curveRange)
            {
                engine.bind (apvts, specs);
            }

            static Layout makeLayout (const std::vector<BandSpec>& specs)
            {
                Layout l;
                for (size_t b = 0; b < specs.size(); ++b) addBandParams (l, specs[b], "Band " + juce::String ((int) b + 1));
                return l;
            }

            void prepare (double r, int, int ch) override { engine.prepare (r, ch); }
            void resetState() override { engine.reset(); }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                engine.process (io);
                spectrum.push (io, io.getNumChannels());
            }

            std::vector<BandSpec> specs;
            float range;
            EqEngine engine;
            SpectrumTap spectrum;
        };

        /** Curve on top, one control strip per band below. */
        class EqPanel : public juce::Component
        {
        public:
            EqPanel (EqProcessor& p, int curveHeight) : proc (p), curve (p, p.specs, &p.spectrum, p.range), curveH (curveHeight)
            {
                addAndMakeVisible (curve);
                for (size_t b = 0; b < p.specs.size(); ++b)
                    addAndMakeVisible (strips.add (new BandStrip (p, p.specs[b], "Band " + juce::String ((int) b + 1))));
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                curve.setBounds (r.removeFromTop (curveH));
                r.removeFromTop (8);
                const int n = strips.size();
                const int w = (r.getWidth() - (n - 1) * 6) / n;
                for (auto* s : strips) { s->setBounds (r.removeFromLeft (w)); r.removeFromLeft (6); }
            }

        private:
            EqProcessor& proc;
            EqCurve curve;
            juce::OwnedArray<BandStrip> strips;
            int curveH;
        };

        //==============================================================================
        class ParametricEq : public EqProcessor
        {
        public:
            ParametricEq() : EqProcessor (info(), bandsFor(), 24.0f) {}

            static Info info()
            {
                Info i { "eq.parametric", "Parametric EQ", "EQ", "Pyramix Parametric EQ",
                         "4 bands; band 1 and 4 also shelf or pass filter" };
                i.width = 760; i.height = 400;
                return i;
            }

            static std::vector<BandSpec> bandsFor()
            {
                std::vector<BandSpec> s (4);
                s[0] = { "b1.", { Shape::bell, Shape::lowShelf, Shape::highPass }, 1, 100.0f, 0.0f, 0.707f, 0.1f, 40.0f, true, 1, bandColours[0] };
                s[1] = { "b2.", { Shape::bell, Shape::notch }, 0, 400.0f, 0.0f, 1.0f, 0.1f, 40.0f, true, 1, bandColours[1] };
                s[2] = { "b3.", { Shape::bell, Shape::notch }, 0, 2500.0f, 0.0f, 1.0f, 0.1f, 40.0f, true, 1, bandColours[2] };
                s[3] = { "b4.", { Shape::bell, Shape::highShelf, Shape::lowPass }, 1, 8000.0f, 0.0f, 0.707f, 0.1f, 40.0f, true, 1, bandColours[3] };
                return s;
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<EqPanel> (*this, 220); }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Flat", {} },
                    { "Vocal presence", { { "b1.type", 2 }, { "b1.freq", 90 }, { "b2.gain", -2.5f }, { "b2.freq", 300 }, { "b2.q", 1.2f },
                                          { "b3.freq", 3500 }, { "b3.gain", 2.5f }, { "b3.q", 0.9f }, { "b4.freq", 12000 }, { "b4.gain", 2.0f } } },
                    { "Remove rumble and hum", { { "b1.type", 2 }, { "b1.freq", 45 }, { "b2.type", 1 }, { "b2.freq", 50 }, { "b2.q", 12 },
                                                 { "b3.type", 1 }, { "b3.freq", 100 }, { "b3.q", 12 } } },
                    { "Air", { { "b4.freq", 14000 }, { "b4.gain", 3.0f }, { "b4.q", 0.6f } } },
                };
            }
        };

        class GraphicEq : public EqProcessor
        {
        public:
            GraphicEq() : EqProcessor (info(), bandsFor(), 24.0f) {}

            static Info info()
            {
                Info i { "eq.graphic", "Graphic EQ", "EQ", "Pyramix 10 band EQ", "10 octave bands, 31.5 Hz to 16 kHz, +/-24 dB" };
                i.width = 640; i.height = 380;
                return i;
            }

            static constexpr float centres[10] { 31.5f, 63.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f };

            static std::vector<BandSpec> bandsFor()
            {
                std::vector<BandSpec> s;
                for (int b = 0; b < 10; ++b)
                {
                    BandSpec sp;
                    sp.prefix = "g" + juce::String (b + 1) + ".";
                    sp.shapes = { Shape::bell };
                    sp.freq = centres[b];
                    sp.q = 1.414f;       // one octave
                    sp.fixedFreq = true;
                    sp.colour = bandColours[b];
                    s.push_back (sp);
                }
                return s;
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                struct Panel : public juce::Component
                {
                    Panel (GraphicEq& p) : curve (p, p.specs, &p.spectrum, 24.0f)
                    {
                        addAndMakeVisible (curve);
                        for (int b = 0; b < 10; ++b)
                        {
                            const float f = centres[b];
                            const juce::String label = f >= 1000 ? juce::String ((int) (f / 1000.0f)) + "k" : (f < 40 ? juce::String ("31.5") : juce::String ((int) f));
                            auto* fd = faders.add (new Fader (p, "g" + juce::String (b + 1) + ".gain", label));
                            addAndMakeVisible (fd);
                        }
                    }
                    void resized() override
                    {
                        auto r = getLocalBounds().reduced (10);
                        curve.setBounds (r.removeFromTop (150));
                        r.removeFromTop (8);
                        const int w = r.getWidth() / 10;
                        for (auto* f : faders) f->setBounds (r.removeFromLeft (w).reduced (3, 0));
                    }
                    EqCurve curve;
                    juce::OwnedArray<Fader> faders;
                };
                return std::make_unique<Panel> (*this);
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Flat", {} },
                    { "Smile", { { "g1.gain", 4 }, { "g2.gain", 3 }, { "g3.gain", 1.5f }, { "g5.gain", -1 }, { "g6.gain", -1.5f }, { "g7.gain", -0.5f },
                                 { "g8.gain", 1 }, { "g9.gain", 2.5f }, { "g10.gain", 3.5f } } },
                    { "Telephone", { { "g1.gain", -24 }, { "g2.gain", -24 }, { "g3.gain", -18 }, { "g4.gain", -6 }, { "g6.gain", 4 }, { "g7.gain", 6 },
                                     { "g8.gain", -6 }, { "g9.gain", -24 }, { "g10.gain", -24 } } },
                };
            }
        };

        class PrecisionEq : public EqProcessor
        {
        public:
            PrecisionEq() : EqProcessor (info(), bandsFor(), 24.0f) {}

            static Info info()
            {
                Info i { "eq.precision", "Precision EQ", "EQ", "Pyramix EqX",
                         "5 bands of any type, Q 0.1-100, analog-matched to Nyquist" };
                i.width = 900; i.height = 420;
                return i;
            }

            static std::vector<BandSpec> bandsFor()
            {
                const std::vector<Shape> all { Shape::bell, Shape::lowShelf, Shape::highShelf, Shape::highPass, Shape::lowPass, Shape::notch, Shape::bandPass };
                const float f[5] { 60, 250, 1000, 4000, 12000 };
                const int t[5] { 3, 0, 0, 0, 2 };
                std::vector<BandSpec> s;
                for (int b = 0; b < 5; ++b)
                {
                    BandSpec sp;
                    sp.prefix = "b" + juce::String (b + 1) + ".";
                    sp.shapes = all;
                    sp.defType = t[b];
                    sp.freq = f[b];
                    sp.q = (t[b] == 3 || t[b] == 2) ? 0.707f : 1.0f;
                    sp.qMin = 0.1f; sp.qMax = 100.0f;
                    sp.defOn = b != 0;   // the high-pass starts off
                    sp.defSlope = 3;     // 24 dB/oct
                    sp.colour = bandColours[b];
                    s.push_back (sp);
                }
                return s;
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<EqPanel> (*this, 230); }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Flat", {} },
                    { "Mastering polish", { { "b1.on", 1 }, { "b1.freq", 25 }, { "b1.slope", 2 }, { "b2.freq", 180 }, { "b2.gain", -0.8f }, { "b2.q", 0.8f },
                                            { "b3.freq", 2800 }, { "b3.gain", -0.6f }, { "b3.q", 1.4f }, { "b5.freq", 11000 }, { "b5.gain", 1.2f }, { "b5.q", 0.6f } } },
                    { "Surgical notch 60 Hz + harmonics", { { "b2.type", 5 }, { "b2.freq", 60 }, { "b2.q", 30 }, { "b3.type", 5 }, { "b3.freq", 120 }, { "b3.q", 30 },
                                                            { "b4.type", 5 }, { "b4.freq", 180 }, { "b4.q", 30 }, { "b5.on", 0 } } },
                };
            }
        };
    }

    std::unique_ptr<Processor> makeParametricEq()  { return std::make_unique<ParametricEq>(); }
    std::unique_ptr<Processor> makeGraphicEq()     { return std::make_unique<GraphicEq>(); }
    std::unique_ptr<Processor> makePrecisionEq()   { return std::make_unique<PrecisionEq>(); }
    Info parametricEqInfo()  { return ParametricEq::info(); }
    Info graphicEqInfo()     { return GraphicEq::info(); }
    Info precisionEqInfo()   { return PrecisionEq::info(); }
}
