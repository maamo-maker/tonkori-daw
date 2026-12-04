#include "DynCore.h"
#include "FxProcessors.h"

/*  Master Shaper (the AnguDion II of this set): the last stage of a master. A program-dependent
    compressor that leaves the attacks through (punch), lifts low-level detail a little (body,
    clarity), with three release behaviours set by Velocity, and an M/S width control.
    Input and output trims are linked by default (+6 in, -6 out) so Amount can be judged at an
    equal level. Mono, stereo and 5.1 (Sub adds the LFE to the detector). */

namespace tonkori::fx
{
    namespace
    {
        class MasterShaper : public Processor
        {
        public:
            MasterShaper() : Processor (info(), layout())
            {
                for (auto id : { "drive", "velocity", "mode", "wideOn", "wide", "amount", "trim", "link", "sub" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "master.shaper", "Master Shaper", "Mastering", "Pyramix AnguDion II",
                         "Last stage of a master: punch, body, clarity and width" };
                i.hasInOut = false;
                i.width = 720; i.height = 330;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (dbParam ("drive", "Input", -12.0f, 12.0f, 0.0f));
                l.add (floatParam ("velocity", "Velocity", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (choiceParam ("mode", "Release", { "Smooth (auto)", "Lively (auto)", "Manual" }, 0));
                l.add (boolParam ("wideOn", "Wide", false));
                l.add (floatParam ("wide", "Width", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)); }));
                l.add (floatParam ("amount", "Amount", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (dbParam ("trim", "Output", -12.0f, 12.0f, 0.0f));
                l.add (boolParam ("link", "Link input and output", true));
                l.add (boolParam ("sub", "Include the LFE", false));
                return l;
            }

            void prepare (double r, int, int ch) override
            {
                numCh = ch;
                env = 0; gr = 0; grAvg = 0;
                rmsCoef = dsp::coefFor (8.0, r);
                attCoef = dsp::coefFor (12.0, r);
            }

            /** Static gain (dB) for a detector level (dB). */
            static double staticGain (double x, double amount)
            {
                const double thr = -24.0 * amount, ratio = 1.0 + 2.0 * amount, knee = 12.0;
                double g = dsp::Curve::corner (x, thr, 1.0, 1.0 / ratio, knee);
                // gentle upward lift of low-level detail (up to +3 dB at full amount)
                const double low = thr - 24.0;
                g += juce::jmin (3.0 * amount, dsp::Curve::corner (-x, -low, 0.0, 0.25 * amount, knee));
                return g;
            }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double drive = dsp::dbToGain (p.at ("drive")->load());
                const double trim = p.at ("link")->load() > 0.5f ? dsp::dbToGain (-p.at ("drive")->load()) : dsp::dbToGain (p.at ("trim")->load());
                const double amount = p.at ("amount")->load() * 0.01, vel = p.at ("velocity")->load() * 0.01;
                const int mode = (int) p.at ("mode")->load();
                const bool sub = p.at ("sub")->load() > 0.5f;
                const int lfe = ch == 6 ? 3 : -1;

                // release range for each mode (ms): Smooth: slow-to-very-slow ... very-fast-to-very-slow,
                // Lively: also faster averaging; Manual: one release set by Velocity.
                double relFast, relSlow, avgMs;
                if (mode == 0)      { relFast = juce::jmap (vel, 400.0, 25.0);  relSlow = 2500.0; avgMs = 600.0; }
                else if (mode == 1) { relFast = juce::jmap (vel, 80.0, 12.0);   relSlow = 2500.0; avgMs = juce::jmap (vel, 600.0, 120.0); }
                else                { relFast = relSlow = juce::jmap (vel, 1500.0, 30.0); avgMs = 300.0; }
                const double avgCoef = dsp::coefFor (avgMs, sampleRate);

                float inPk = 0, outPk = 0;
                double minGr = 0;
                for (int i = 0; i < n; ++i)
                {
                    double sq = 0; int cnt = 0;
                    for (int c = 0; c < ch; ++c)
                    {
                        if (c == lfe && ! sub) continue;
                        const double x = io.getSample (c, i) * drive;
                        sq += x * x; ++cnt;
                    }
                    env = sq / juce::jmax (1, cnt) + (env - sq / juce::jmax (1, cnt)) * rmsCoef;
                    const double lv = 10.0 * std::log10 (juce::jmax (1e-12, env)) + 3.0103;
                    const double target = staticGain (lv, amount);

                    // program-dependent release: long stretches of reduction slow it down
                    grAvg = juce::jmin (0.0, target) + (grAvg - juce::jmin (0.0, target)) * avgCoef;
                    const double depth = juce::jlimit (0.0, 1.0, -grAvg / 6.0);
                    const double relMs = relFast + (relSlow - relFast) * depth;
                    if (target < gr) gr = target + (gr - target) * attCoef;
                    else gr = target + (gr - target) * dsp::coefFor (relMs, sampleRate);
                    minGr = juce::jmin (minGr, gr);
                    const double g = dsp::dbToGain (gr) * drive * trim;
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        inPk = juce::jmax (inPk, std::abs (d[i]));
                        if (c == lfe && ! sub) { d[i] = (float) (d[i] * drive * trim); continue; }
                        d[i] = (float) (d[i] * g);
                    }
                }

                // width (stereo, or L/R and Ls/Rs of 5.1)
                if (p.at ("wideOn")->load() > 0.5f && ch >= 2)
                {
                    const double s = 1.0 + p.at ("wide")->load() * 0.01;
                    auto widen = [&] (int l, int r)
                    {
                        auto* a = io.getWritePointer (l); auto* b = io.getWritePointer (r);
                        for (int i = 0; i < n; ++i)
                        {
                            const double M = 0.5 * (a[i] + b[i]), S = 0.5 * (a[i] - b[i]) * s;
                            a[i] = (float) (M + S); b[i] = (float) (M - S);
                        }
                    };
                    widen (0, 1);
                    if (ch == 6) widen (4, 5);
                }
                for (int c = 0; c < ch; ++c) outPk = juce::jmax (outPk, io.getMagnitude (c, 0, n));
                meters.publish (juce::Decibels::gainToDecibels (inPk, -120.0f), juce::Decibels::gainToDecibels (outPk, -120.0f), (float) minGr, 0.0f, (float) (10.0 * std::log10 (juce::jmax (1e-12, env))));
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Gentle finish", { { "amount", 20 }, { "velocity", 40 } } },
                    { "Punch", { { "amount", 45 }, { "velocity", 70 }, { "mode", 1 } } },
                    { "Dense and smooth", { { "amount", 60 }, { "velocity", 30 }, { "mode", 0 }, { "drive", 3 } } },
                    { "Wider", { { "amount", 25 }, { "wideOn", 1 }, { "wide", 25 } } },
                };
            }

            DynMeters meters;
            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            double env = 0, gr = 0, grAvg = 0, rmsCoef = 0, attCoef = 0;
        };

        /** Levels on the sides, the action in the middle (double-click: 6 / 12 dB scale). */
        class ShaperDisplay : public juce::Component, private juce::Timer
        {
        public:
            explicit ShaperDisplay (DynMeters& m) : meters (m) { startTimerHz (30); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::bg.darker (0.15f));
                g.fillRoundedRectangle (r, 6.0f);
                auto inner = r.reduced (10);
                auto left = inner.removeFromLeft (22), right = inner.removeFromRight (22);
                inner.reduce (14, 0);
                auto bar = [&] (juce::Rectangle<float> b, float db, juce::Colour c)
                {
                    g.setColour (col::bg);
                    g.fillRect (b);
                    const float t = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
                    g.setColour (c);
                    g.fillRect (b.withTrimmedTop (b.getHeight() * (1.0f - t)));
                };
                bar (left, inShown, col::textDim);
                bar (right, outShown, col::play);

                // centre: the action, growing from the middle line
                const float t = juce::jlimit (0.0f, 1.0f, -grShown / scale);
                g.setColour (col::line);
                g.drawHorizontalLine (juce::roundToInt (inner.getY() + 14), inner.getX(), inner.getRight());
                auto act = inner.withTrimmedTop (14).withHeight (inner.getHeight() * 0.7f * t);
                g.setColour (col::warn.withAlpha (0.8f));
                g.fillRoundedRectangle (act.withSizeKeepingCentre (inner.getWidth() * 0.5f, act.getHeight()), 3.0f);
                g.setFont (mono (11.0f));
                g.setColour (col::text);
                g.drawText (juce::String (grShown, 1) + " dB", inner.removeFromBottom (18), juce::Justification::centred);
                g.setColour (col::textFaint);
                g.drawText ("scale " + juce::String (scale, 0) + " dB", r.reduced (10, 4).removeFromTop (14), juce::Justification::centred);
            }

            void mouseDoubleClick (const juce::MouseEvent&) override { scale = scale < 9.0f ? 12.0f : 6.0f; repaint(); }

        private:
            DynMeters& meters;
            float inShown = -120, outShown = -120, grShown = 0, scale = 6.0f;

            void timerCallback() override
            {
                auto s = meters.take();
                inShown = juce::jmax (s.in, inShown - 1.5f);
                outShown = juce::jmax (s.out, outShown - 1.5f);
                grShown = s.gr;
                repaint();
            }
        };

        std::unique_ptr<juce::Component> MasterShaper::createPanel()
        {
            struct Panel : public juce::Component
            {
                Panel (MasterShaper& m) : display (m.meters), mainS ("Shape"), widthS ("Width"), trimS ("Trims")
                {
                    addAndMakeVisible (display);
                    for (auto* s : { &mainS, &widthS, &trimS }) addAndMakeVisible (*s);
                    auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (m, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                    auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (m, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                    auto c = [&] (const char* id) { auto* x = choices.add (new Choice (m, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                    g1 = { k ("amount", "Amount"), k ("velocity", "Velocity"), c ("mode") };
                    g2 = { t ("wideOn", "On"), k ("wide", "Width") };
                    g3 = { k ("drive", "Input"), k ("trim", "Output"), t ("link", "Link"), t ("sub", "Sub (LFE)") };
                }
                void resized() override
                {
                    auto r = getLocalBounds().reduced (10);
                    display.setBounds (r.removeFromLeft (200));
                    r.removeFromLeft (10);
                    const int h = (r.getHeight() - 8) / 2;
                    auto top = r.removeFromTop (h);
                    layoutSection (mainS, top.removeFromLeft (top.getWidth() * 2 / 3 - 4), g1); top.removeFromLeft (8);
                    layoutSection (widthS, top, g2);
                    r.removeFromTop (8);
                    layoutSection (trimS, r, g3);
                }
                ShaperDisplay display;
                Section mainS, widthS, trimS;
                juce::OwnedArray<Knob> knobs;
                juce::OwnedArray<Toggle> toggles;
                juce::OwnedArray<Choice> choices;
                std::vector<juce::Component*> g1, g2, g3;
            };
            return std::make_unique<Panel> (*this);
        }
    }

    std::unique_ptr<Processor> makeMasterShaper() { return std::make_unique<MasterShaper>(); }
    Info masterShaperInfo() { return MasterShaper::info(); }
}
