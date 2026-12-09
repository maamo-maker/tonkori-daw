#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"

/*  Build 40, the vintage set: Bridge Compressor (diode bridge), Valve Limiter (variable-mu),
    Opto Leveler (light cell), Passive EQ and Desk (a console channel).

    These are Tonkori's own designs. Each is a behavioral model: the figures that the makers
    and reviewers of studio equipment of the 1950s to 1970s published (ratios, attack and
    recovery times, equalizer ranges, how recovery depends on the program) set the numbers,
    and the arithmetic is written here from those figures. No circuit, code, name or panel is
    copied. docs/RESEARCH-VINTAGE.md lists every source, what was taken from it, and which
    numbers are this design's own decisions because nothing was published.

    All of it renders in 64-bit float. */

namespace tonkori::fx
{
    namespace
    {
        using dsp::coefFor;
        using dsp::dbToGain;
        using dsp::gainToDb;

        /** A processor that renders in 64-bit float (a 32-bit block is widened at its edges). */
        class Wide : public Processor
        {
        public:
            Wide (const Info& i, Layout l) : Processor (i, std::move (l)) {}

            bool processesInDouble() const override { return true; }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override
            {
                widen.run (io, key, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>* k) { render (d, k); });
            }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override { render (io, key); }

            DynMeters meters;

        protected:
            virtual void render (juce::AudioBuffer<double>&, const juce::AudioBuffer<double>*) = 0;
            Widen widen;
            int numCh = 2;
            float v (const char* id) const { return raw (id); }
        };

        /** The tone of an amplifier stage: odd harmonics from a bounded cubic of strength k
            (x - k x^3 for small x, never folding back), even harmonics from b x^2 less its DC. */
        struct Tone
        {
            OnePole dc;
            void reset() noexcept { dc.reset(); }
            inline double run (double x, double k, double b, double dcA) noexcept
            {
                double y = k > 0.0 ? x / std::sqrt (1.0 + 2.0 * k * x * x) : x;
                if (b > 0.0) y += dc.hp (b * x * x, dcA);
                return y;
            }
        };

        inline juce::String numText (float v, int) { return juce::String (v, 1); }
        template <typename T, size_t N> T pick (const T (&table)[N], float index) { return table[(size_t) juce::jlimit (0, (int) N - 1, (int) index)]; }

        //==============================================================================
        // Bridge Compressor
        class Bridge : public Wide
        {
        public:
            Bridge() : Wide (info(), layout()) {}

            // From published figures: the ratios, a 5 ms attack, recoveries of 400 ms, 800 ms, 1.5 s and automatic,
            // a limiter above 100:1 that follows the compressor, attacking in 1 ms or 100 microseconds and recovering
            // in 100, 200 or 800 ms or automatically, the ratio reached within 5 to 10 dB of the threshold, and
            // harmonic distortion of 0.03 % at 0 dBu and 0.2 % at +15 dBu.
            static constexpr double attackMs = 5.0, kneeDb = 8.0, limAttackMs = 1.0, limFastAttackMs = 0.1;
            static constexpr double ampSecond = 0.005;        // b in b x^2: 0.03 % at -18 dBFS and 0.18 % at -3 dBFS (0 dBu taken as -18 dBFS)
            // This design's own: the compressor's fast attack, the automatic recovery's two rates (the originals also
            // vary the attack in that position; this one does not), and how much third harmonic the bridge adds.
            static constexpr double fastAttackMs = 1.5, autoFastMs = 150.0, limAutoFastMs = 60.0, autoSlowMs = 3000.0, autoChargeMs = 400.0;
            static constexpr double bridgeThird = 0.15, rectifierMs = 5.0;

            static Info info()
            {
                Info i { "dyn.bridge", "Bridge Compressor", "Dynamics", "Tonkori original",
                         "Diode-bridge compressor and limiter after late-1960s console designs: stepped ratios, slow or automatic recovery, a tone that thickens as it works" };
                i.width = 860; i.height = 362;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("thr", "Threshold", { -40.0f, 0.0f, 0.1f }, -18.0f, dbText, "dB"));
                l.add (choiceParam ("ratio", "Ratio", { "1.5 : 1", "2 : 1", "3 : 1", "4 : 1", "6 : 1" }, 2));
                l.add (choiceParam ("rec", "Recovery", { "400 ms", "800 ms", "1.5 s", "Auto" }, 1));
                l.add (boolParam ("fast", "Fast attack", false));
                l.add (boolParam ("limOn", "Limiter", false));
                l.add (floatParam ("limLevel", "Limit level", { -20.0f, 0.0f, 0.1f }, -6.0f, dbText, "dB"));
                l.add (choiceParam ("limRec", "Limiter recovery", { "100 ms", "200 ms", "800 ms", "Auto" }, 0));
                l.add (boolParam ("limFast", "Limiter fast attack", false));
                l.add (floatParam ("makeup", "Make-up", { 0.0f, 24.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (boolParam ("link", "Link", true));
                l.add (floatParam ("color", "Color", { 0.0f, 100.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                resetState();
            }
            void resetState() override
            {
                for (auto& e : comp) e.reset();
                for (auto& e : lim) e.reset();
                for (auto& t : tone) t.reset();
                rectified.fill (0.0);
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                static constexpr double ratios[] { 1.5, 2.0, 3.0, 4.0, 6.0 }, recs[] { 400.0, 800.0, 1500.0, 1500.0 }, limRecs[] { 100.0, 200.0, 800.0, 800.0 };
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double thr = v ("thr"), ratio = pick (ratios, v ("ratio"));
                const bool autoRec = (int) v ("rec") == 3, limAuto = (int) v ("limRec") == 3;
                const bool limOn = v ("limOn") > 0.5f, link = v ("link") > 0.5f && ch > 1;
                const double limLevel = v ("limLevel"), makeup = dbToGain (v ("makeup")), color = v ("color") * 0.01, mix = v ("mix") * 0.01;
                const double attC = coefFor (v ("fast") > 0.5f ? fastAttackMs : attackMs, sampleRate), limAttC = coefFor (v ("limFast") > 0.5f ? limFastAttackMs : limAttackMs, sampleRate);
                const double relC = coefFor (autoRec ? autoFastMs : pick (recs, v ("rec")), sampleRate), limRelC = coefFor (limAuto ? limAutoFastMs : pick (limRecs, v ("limRec")), sampleRate);
                const double aSlow = coefFor (autoSlowMs, sampleRate), aCharge = coefFor (autoChargeMs, sampleRate);
                const double dcA = OnePole::coef (8.0, sampleRate), holdC = coefFor (rectifierMs, sampleRate);
                float inPk = 0, outPk = 0, grMin = 0, limMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    double level[maxChannels], top = -200.0;
                    for (int c = 0; c < ch; ++c)
                    {
                        // the rectifier holds each peak across the wave, so a steady tone meets a steady curve
                        auto& r = rectified[(size_t) c];
                        r = juce::jmax (std::abs (io.getReadPointer (c)[i]), r * holdC);
                        level[c] = gainToDb (r); top = juce::jmax (top, level[c]);
                    }
                    for (int c = 0; c < ch; ++c)
                    {
                        const double lv = link ? top : level[c];
                        // the knee opens at the threshold and has reached the ratio 8 dB above it
                        const double gc = comp[(size_t) c].run (kneeGain (lv, thr + kneeDb * 0.5, ratio, kneeDb), attC, relC, autoRec, aSlow, aCharge);
                        // the limiter looks at what the compressor leaves
                        const double gl = limOn ? lim[(size_t) c].run (kneeGain (lv + gc, limLevel, 100.0, 1.0), limAttC, limRelC, limAuto, aSlow, aCharge) : 0.0;
                        const double g = gc + gl;
                        auto* d = io.getWritePointer (c);
                        const double x = d[i];
                        // the bridge: more third harmonic the deeper it reduces; the amplifier after it: a little second
                        const double depth = juce::jmin (1.0, -g / 20.0);
                        const double y = tone[(size_t) c].run (x * dbToGain (g), color * bridgeThird * depth, color * ampSecond, dcA) * makeup;
                        d[i] = x + (y - x) * mix;
                        inPk = juce::jmax (inPk, (float) std::abs (x)); outPk = juce::jmax (outPk, (float) std::abs (d[i]));
                        grMin = juce::jmin (grMin, (float) g); limMin = juce::jmin (limMin, (float) gl);
                    }
                }
                meters.publish ((float) gainToDb (inPk), (float) gainToDb (outPk), grMin, limMin, 0.0f);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Compress", { { "thr", "Threshold" }, { "ratio", "#" }, { "rec", "#" }, { "fast", "Fast" } } },
                    { "Limit", { { "limOn", "On" }, { "limLevel", "Level" }, { "limRec", "#" }, { "limFast", "Fast" } } },
                    { "Output", { { "makeup", "Make-up" }, { "color", "Color" }, { "mix", "Mix" }, { "link", "Link" } } } }, std::vector<int> { 2, 1 }, &meters);
                panel->setKnobSize (88, 100);
                panel->setDisplay (std::make_unique<NeedleMeter> ([pp = panel.get()] { return -pp->reduction(); }), SectionPanel::Display::right, 200);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Drum bus: thick", { { "thr", -22 }, { "ratio", 3 }, { "rec", 0 }, { "makeup", 5 } } },
                    { "Vocal: firm and close", { { "thr", -24 }, { "ratio", 2 }, { "rec", 3 }, { "makeup", 5 } } },
                    { "Mix bus: slow glue", { { "thr", -16 }, { "ratio", 0 }, { "rec", 2 }, { "makeup", 1.5f } } },
                    { "Bass: held", { { "thr", -22 }, { "ratio", 3 }, { "rec", 1 }, { "makeup", 4 } } },
                    { "Limiter alone: catch the peaks", { { "thr", 0 }, { "ratio", 0 }, { "limOn", 1 }, { "limLevel", -8 }, { "limRec", 3 } } },
                    { "Parallel: crushed underneath", { { "thr", -34 }, { "ratio", 4 }, { "rec", 0 }, { "fast", 1 }, { "makeup", 10 }, { "mix", 35 } } },
                    { "Clean: the timing without the tone", { { "thr", -20 }, { "ratio", 2 }, { "rec", 3 }, { "color", 0 }, { "makeup", 3 } } },
                };
            }

        private:
            std::array<Recovery, maxChannels> comp, lim;
            std::array<Tone, maxChannels> tone;
            std::array<double, maxChannels> rectified {};
        };

        //==============================================================================
        // Valve Limiter
        class Valve : public Wide
        {
        public:
            Valve() : Wide (info(), layout()) {}

            /** One position of the time switch: attack, and up to three recoveries. The second and
                third only fill while reduction lasts (their charge times), so a lone peak recovers
                at the first rate, repeated peaks at the second, sustained program at the third. */
            struct Times { double attackMs, a, b, bCharge, c, cCharge; };
            // Attack and recovery as published for the six positions; the charge times are this design's own.
            static constexpr Times table[6] {
                { 0.2, 300.0, 0, 0, 0, 0 },
                { 0.2, 800.0, 0, 0, 0, 0 },
                { 0.4, 2000.0, 0, 0, 0, 0 },
                { 0.8, 5000.0, 0, 0, 0, 0 },
                { 0.4, 2000.0, 10000.0, 1500.0, 0, 0 },
                { 0.2, 300.0, 10000.0, 1000.0, 25000.0, 8000.0 },
            };
            static constexpr double finalRatio = 20.0;        // a variable-mu stage has no fixed ratio: it steepens with level, toward limiting
            static constexpr double third0 = 0.01, thirdDeep = 0.06, secondDeep = 0.004;

            /** Gain reduction (dB) for a level `over` dB above the threshold: the slope begins at 1:1 and steepens over `curve` dB. */
            static double reductionFor (double over, double curve) noexcept
            {
                if (over <= 0.0) return 0.0;
                return -(1.0 - 1.0 / finalRatio) * (over - curve * (1.0 - std::exp (-over / curve)));
            }

            static Info info()
            {
                Info i { "dyn.valve", "Valve Limiter", "Dynamics", "Tonkori original",
                         "Variable-mu limiter after 1950s designs: six time constants, two of them following the program; stereo, dual or mid-side" };
                i.width = 860; i.height = 362;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("input", "Input", { 0.0f, 24.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("thr", "Threshold", { -40.0f, 0.0f, 0.1f }, -16.0f, dbText, "dB"));
                l.add (choiceParam ("time", "Time constant", { "1   0.2 ms / 0.3 s", "2   0.2 ms / 0.8 s", "3   0.4 ms / 2 s", "4   0.8 ms / 5 s", "5   program: 2 to 10 s", "6   program: 0.3 to 25 s" }, 1));
                l.add (floatParam ("curve", "Curve", { 2.0f, 14.0f, 0.1f }, 8.0f, dbText, "dB"));
                l.add (floatParam ("output", "Output", { -12.0f, 12.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (choiceParam ("mode", "Mode", { "Stereo", "Dual", "Mid-Side" }, 0));
                l.add (floatParam ("color", "Color", { 0.0f, 100.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                resetState();
            }
            void resetState() override
            {
                for (auto& s : stage) s = {};
                for (auto& t : tone) t.reset();
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const auto t = table[(size_t) juce::jlimit (0, 5, (int) v ("time"))];
                const double in = dbToGain (v ("input")), out = dbToGain (v ("output")), thr = v ("thr"), curve = v ("curve");
                const int mode = ch > 1 ? (int) v ("mode") : 1;
                const bool ms = mode == 2;
                const double color = v ("color") * 0.01, mix = v ("mix") * 0.01;
                const double attC = coefFor (t.attackMs, sampleRate), relA = coefFor (t.a, sampleRate);
                const double relB = coefFor (t.b, sampleRate), chB = coefFor (t.bCharge, sampleRate), relC = coefFor (t.c, sampleRate), chC = coefFor (t.cCharge, sampleRate);
                const bool hasB = t.b > 0.0, hasC = t.c > 0.0;
                const double dcA = OnePole::coef (8.0, sampleRate);
                float inPk = 0, outPk = 0, grMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    double x[maxChannels], level[maxChannels], top = -200.0;
                    for (int c = 0; c < ch; ++c) x[c] = io.getReadPointer (c)[i] * in;
                    if (ms) { const double m = 0.5 * (x[0] + x[1]), s = 0.5 * (x[0] - x[1]); x[0] = m; x[1] = s; }
                    for (int c = 0; c < ch; ++c) { level[c] = gainToDb (std::abs (x[c])); top = juce::jmax (top, level[c]); }
                    for (int c = 0; c < ch; ++c)
                    {
                        auto& s = stage[(size_t) c];
                        const double target = reductionFor ((mode == 0 ? top : level[c]) - thr, curve);
                        s.a = target < s.a ? target + (s.a - target) * attC : target + (s.a - target) * relA;
                        double g = s.a;
                        const bool asked = target < -0.05;          // the later stages fill only while the program asks for reduction
                        if (hasB) { s.b = (asked && s.a < s.b) ? s.a + (s.b - s.a) * chB : s.b * relB; g = juce::jmin (g, s.b); }
                        if (hasC) { s.c = (asked && s.a < s.c) ? s.a + (s.c - s.a) * chC : s.c * relC; g = juce::jmin (g, s.c); }
                        // push-pull valves: odd harmonics, a little more as the gain comes down; the imbalance between the halves adds some second
                        const double depth = juce::jmin (1.0, -g / 20.0);
                        x[c] = tone[(size_t) c].run (x[c] * dbToGain (g), color * (third0 + thirdDeep * depth), color * secondDeep * depth, dcA);
                        grMin = juce::jmin (grMin, (float) g);
                    }
                    if (ms) { const double l = x[0] + x[1], r = x[0] - x[1]; x[0] = l; x[1] = r; }
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        const double dry = d[i];
                        d[i] = dry + (x[c] * out - dry) * mix;
                        inPk = juce::jmax (inPk, (float) std::abs (dry * in)); outPk = juce::jmax (outPk, (float) std::abs (d[i]));
                    }
                }
                meters.publish ((float) gainToDb (inPk), (float) gainToDb (outPk), grMin, 0.0f, 0.0f);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Limit", { { "input", "Input" }, { "thr", "Threshold" }, { "curve", "Curve" }, { "time", "#" } } },
                    { "Mode", { { "mode", "#" } } },
                    { "Output", { { "output", "Output" }, { "color", "Color" }, { "mix", "Mix" } } } }, std::vector<int> { 1, 2 }, &meters);
                panel->setKnobSize (88, 100);
                panel->setDisplay (std::make_unique<NeedleMeter> ([pp = panel.get()] { return -pp->reduction(); }), SectionPanel::Display::right, 200);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Mix bus: slow breath", { { "thr", -14 }, { "time", 2 }, { "curve", 10 } } },
                    { "Master: follows the program", { { "thr", -12 }, { "time", 4 }, { "curve", 12 }, { "color", 60 } } },
                    { "Master: long program, hands off", { { "thr", -12 }, { "time", 5 }, { "curve", 12 }, { "color", 60 } } },
                    { "Vocal: forward", { { "input", 4 }, { "thr", -18 }, { "time", 1 }, { "curve", 8 } } },
                    { "Drums: grab and let go", { { "input", 6 }, { "thr", -16 }, { "time", 0 }, { "curve", 5 } } },
                    { "Mid-Side: hold the middle", { { "thr", -16 }, { "time", 2 }, { "mode", 2 }, { "curve", 9 } } },
                    { "Tone only: through the valves", { { "thr", 0 }, { "input", 3 }, { "output", -3 } } },
                };
            }

        private:
            struct Stage { double a = 0, b = 0, c = 0; };
            std::array<Stage, maxChannels> stage;
            std::array<Tone, maxChannels> tone;
        };

        //==============================================================================
        // Opto Leveler
        class Opto : public Wide
        {
        public:
            Opto() : Wide (info(), layout()) {}

            // From published figures: an attack near 10 ms, about half the reduction released in 60 ms, the rest
            // over 0.5 to 5 s depending on how long and how hard the cell was lit, about 3:1 as a compressor and
            // steeper as a limiter.
            static constexpr double attackMs = 10.0, restFast = 0.5, restSlow = 5.0, compressRatio = 3.0;
            // This design's own: the split between the quick and the slow part of the cell and their rates (set so
            // that half is released near 60 ms), how fast the cell's memory fills and empties, the limiter's ratio.
            static constexpr double quickShare = 0.6, quickReleaseMs = 40.0, slowAttackMs = 30.0, memoryFillMs = 3000.0, memoryEmptyMs = 15000.0, limitRatio = 12.0;
            static constexpr double tubeSecond = 0.006;

            static Info info()
            {
                Info i { "dyn.opto", "Opto Leveler", "Dynamics", "Tonkori original",
                         "Light-cell leveling amplifier after early-1960s designs: two controls, a release that remembers how hard it has worked" };
                i.width = 700; i.height = 362;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("reduction", "Peak reduction", { 0.0f, 100.0f, 0.1f }, 40.0f, numText));
                l.add (floatParam ("gain", "Gain", { 0.0f, 30.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (choiceParam ("mode", "Mode", { "Compress", "Limit" }, 0));
                l.add (floatParam ("emph", "HF emphasis", { 0.0f, 100.0f, 1.0f }, 0.0f, pctText, "%"));
                l.add (boolParam ("link", "Link", true));
                l.add (floatParam ("color", "Color", { 0.0f, 100.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                resetState();
            }
            void resetState() override
            {
                for (auto& c : cell) c = {};
                for (auto& t : tone) t.reset();
                for (auto& f : emphasis) f.reset();
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const bool limit = v ("mode") > 0.5f, link = v ("link") > 0.5f && ch > 1;
                const double thr = -0.4 * v ("reduction"), ratio = limit ? limitRatio : compressRatio, knee = limit ? 6.0 : 12.0;
                const double gain = dbToGain (v ("gain")), emph = v ("emph") * 0.01 * 3.0, color = v ("color") * 0.01, mix = v ("mix") * 0.01;
                const double attQ = coefFor (attackMs, sampleRate), relQ = coefFor (quickReleaseMs, sampleRate), attS = coefFor (slowAttackMs, sampleRate);
                const double fill = coefFor (memoryFillMs, sampleRate), empty = coefFor (memoryEmptyMs, sampleRate);
                const double hpA = OnePole::coef (1000.0, sampleRate), dcA = OnePole::coef (8.0, sampleRate);
                double relS[maxChannels];
                for (int c = 0; c < ch; ++c)      // the slow part falls to a tenth in 0.5 s (a cell barely lit) to 5 s (long and hard)
                    relS[c] = std::exp (-1.0 / ((restFast + (restSlow - restFast) * cell[(size_t) c].memory) / 2.302585 * sampleRate));
                float inPk = 0, outPk = 0, grMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    double level[maxChannels], top = -200.0;
                    for (int c = 0; c < ch; ++c)
                    {
                        const double x = io.getReadPointer (c)[i];
                        const double key = emph > 0.0 ? x + emph * emphasis[(size_t) c].hp (x, hpA) : x;
                        level[c] = gainToDb (std::abs (key)); top = juce::jmax (top, level[c]);
                    }
                    for (int c = 0; c < ch; ++c)
                    {
                        auto& k = cell[(size_t) c];
                        const double target = kneeGain (link ? top : level[c], thr, ratio, knee);
                        const double tq = quickShare * target, ts = target - tq;
                        k.quick = tq < k.quick ? tq + (k.quick - tq) * attQ : tq + (k.quick - tq) * relQ;
                        k.slow = ts < k.slow ? ts + (k.slow - ts) * attS : ts + (k.slow - ts) * relS[c];
                        const double g = k.quick + k.slow;
                        const double lit = juce::jmin (1.0, -g / 12.0);
                        k.memory = lit > k.memory ? lit + (k.memory - lit) * fill : lit + (k.memory - lit) * empty;

                        auto* d = io.getWritePointer (c);
                        const double x = d[i];
                        const double y = tone[(size_t) c].run (x * dbToGain (g), 0.0, color * tubeSecond, dcA) * gain;
                        d[i] = x + (y - x) * mix;
                        inPk = juce::jmax (inPk, (float) std::abs (x)); outPk = juce::jmax (outPk, (float) std::abs (d[i]));
                        grMin = juce::jmin (grMin, (float) g);
                    }
                }
                meters.publish ((float) gainToDb (inPk), (float) gainToDb (outPk), grMin, 0.0f, 0.0f);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Level", { { "reduction", "Peak reduction" }, { "gain", "Gain" }, { "mode", "#" } } },
                    { "Character", { { "emph", "HF emphasis" }, { "color", "Color" }, { "mix", "Mix" }, { "link", "Link" } } } }, std::vector<int> { 1, 1 }, &meters);
                panel->setKnobSize (88, 100);
                panel->setDisplay (std::make_unique<NeedleMeter> ([pp = panel.get()] { return -pp->reduction(); }), SectionPanel::Display::right, 200);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Vocal: level it, leave it alone", { { "reduction", 45 }, { "gain", 5 } } },
                    { "Vocal: bright singer", { { "reduction", 45 }, { "gain", 5 }, { "emph", 60 } } },
                    { "Bass: even", { { "reduction", 55 }, { "gain", 6 } } },
                    { "Acoustic guitar: gentle", { { "reduction", 30 }, { "gain", 3 } } },
                    { "Limit: firm", { { "reduction", 50 }, { "gain", 5 }, { "mode", 1 } } },
                    { "Parallel: weight under the take", { { "reduction", 75 }, { "gain", 12 }, { "mix", 40 } } },
                };
            }

        private:
            struct Cell { double quick = 0, slow = 0, memory = 0; };
            std::array<Cell, maxChannels> cell;
            std::array<Tone, maxChannels> tone;
            std::array<OnePole, maxChannels> emphasis;
        };

        //==============================================================================
        /** A first-order shelf (s + zero) / (s + pole): gain zero/pole at DC, unity at the top. */
        inline dsp::Coeffs firstOrderShelf (double zeroHz, double poleHz, double rate)
        {
            const double kz = std::tan (dsp::pi * juce::jlimit (0.1, rate * 0.49, zeroHz) / rate), kp = std::tan (dsp::pi * juce::jlimit (0.1, rate * 0.49, poleHz) / rate);
            dsp::Coeffs c;
            c.b0 = (1.0 + kz) / (1.0 + kp); c.b1 = (kz - 1.0) / (1.0 + kp); c.a1 = (kp - 1.0) / (1.0 + kp);
            return c;
        }

        //==============================================================================
        // Passive EQ
        class PassiveEq : public Wide
        {
        public:
            PassiveEq() : Wide (info(), layout()) {}

            // From published figures: low shelf boost to 13.5 dB and cut to 17.5 dB at 20, 30, 60 or 100 Hz, which
            // overlap without cancelling (boost below, a dip above); a high peak to 18 dB at seven frequencies with
            // a bandwidth control; a high shelf cut to 16 dB at 5, 10 or 20 kHz.
            static constexpr double lowBoostDb = 13.5, lowCutDb = 17.5, highBoostDb = 18.0, highCutDb = 16.0;
            // This design's own: where the two low shelves turn (the cut reaches twice as high as the boost), the
            // bandwidth's range, the make-up stage's tone.
            static constexpr double boostTurn = 1.5, cutTurn = 3.0, sharpQ = 2.8, broadQ = 0.55, stageSecond = 0.004;

            struct Values { double lowHz, lowBoost, lowCut, highHz, highBoost, bandwidth, cutHz, highCut; };
            struct Set { std::array<dsp::Coeffs, 4> c; };

            static Set design (const Values& p, double rate)
            {
                Set s;
                const double g = dbToGain (lowBoostDb * p.lowBoost * 0.1), a = dbToGain (lowCutDb * p.lowCut * 0.1);
                // boost: within 1.5 dB of full at the marked frequency, gone a decade above it
                s.c[0] = firstOrderShelf (p.lowHz * boostTurn * g, p.lowHz * boostTurn, rate);
                // cut: turns twice as high, so it still holds where the boost has let go
                s.c[1] = firstOrderShelf (p.lowHz * cutTurn, p.lowHz * cutTurn * a, rate);
                const double q = sharpQ * std::pow (broadQ / sharpQ, p.bandwidth * 0.1);
                s.c[2] = dsp::design (dsp::Shape::bell, p.highHz, q, highBoostDb * p.highBoost * 0.1, rate);
                s.c[3] = dsp::design (dsp::Shape::highShelf, p.cutHz, 0.6, -highCutDb * p.highCut * 0.1, rate);
                return s;
            }

            static double responseDb (const Set& s, double hz, double rate)
            {
                double m = 1.0;
                for (auto& c : s.c) m *= c.magnitude (hz, rate);
                return gainToDb (m);
            }

            Values values() const
            {
                static constexpr double lows[] { 20.0, 30.0, 60.0, 100.0 }, highs[] { 3000.0, 4000.0, 5000.0, 8000.0, 10000.0, 12000.0, 16000.0 }, cuts[] { 5000.0, 10000.0, 20000.0 };
                return { pick (lows, v ("lowFreq")), v ("lowBoost"), v ("lowAtten"), pick (highs, v ("highFreq")), v ("highBoost"), v ("bandwidth"), pick (cuts, v ("attenFreq")), v ("highAtten") };
            }

            static Info info()
            {
                Info i { "eq.passive", "Passive EQ", "EQ", "Tonkori original",
                         "Passive program equalizer after 1950s designs: low boost and cut that overlap without cancelling, a high peak with bandwidth, a high cut" };
                i.width = 900; i.height = 386;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("lowFreq", "Low frequency", { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2));
                l.add (floatParam ("lowBoost", "Low boost", { 0.0f, 10.0f, 0.01f }, 0.0f, numText));
                l.add (floatParam ("lowAtten", "Low atten", { 0.0f, 10.0f, 0.01f }, 0.0f, numText));
                l.add (choiceParam ("highFreq", "High frequency", { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 3));
                l.add (floatParam ("highBoost", "High boost", { 0.0f, 10.0f, 0.01f }, 0.0f, numText));
                l.add (floatParam ("bandwidth", "Bandwidth", { 0.0f, 10.0f, 0.01f }, 5.0f, numText));
                l.add (choiceParam ("attenFreq", "Atten frequency", { "5 kHz", "10 kHz", "20 kHz" }, 1));
                l.add (floatParam ("highAtten", "High atten", { 0.0f, 10.0f, 0.01f }, 0.0f, numText));
                l.add (floatParam ("color", "Color", { 0.0f, 100.0f, 1.0f }, 50.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                resetState();
            }
            void resetState() override
            {
                for (auto& ch : filters) for (auto& f : ch) f.reset();
                for (auto& t : tone) t.reset();
                glide.fresh = true;
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const auto p = values();
                if (glide.towards ({ p.lowHz, p.lowBoost, p.lowCut, p.highHz, p.highBoost, p.bandwidth, p.cutHz, p.highCut }, n / sampleRate))
                {
                    const auto& g = glide.now;
                    const auto set = design ({ p.lowHz, g[1], g[2], p.highHz, g[4], g[5], p.cutHz, g[7] }, sampleRate);
                    for (int c = 0; c < ch; ++c) for (size_t k = 0; k < 4; ++k) filters[(size_t) c][k].c = set.c[k];
                }
                const double second = v ("color") * 0.01 * stageSecond, dcA = OnePole::coef (8.0, sampleRate);
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = io.getWritePointer (c);
                    auto& f = filters[(size_t) c];
                    for (int i = 0; i < n; ++i)
                        d[i] = tone[(size_t) c].run (f[3].process (f[2].process (f[1].process (f[0].process (d[i])))), 0.0, second, dcA);
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Low", { { "lowFreq", "#" }, { "lowBoost", "Boost" }, { "lowAtten", "Atten" } } },
                    { "High", { { "highFreq", "#" }, { "highBoost", "Boost" }, { "bandwidth", "Bandwidth" } } },
                    { "High cut", { { "attenFreq", "#" }, { "highAtten", "Atten" } } },
                    { "Stage", { { "color", "Color" } } } });
                panel->setKnobSize (88, 100);
                panel->setDisplay (std::make_unique<ResponseView> ([this] (double hz) { return responseDb (design (values(), sampleRate), hz, sampleRate); }, 20.0f),
                                   SectionPanel::Display::top, 150);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Low end: more, and tighter", { { "lowFreq", 2 }, { "lowBoost", 5 }, { "lowAtten", 3 } } },
                    { "Kick: weight at 30", { { "lowFreq", 1 }, { "lowBoost", 6 }, { "lowAtten", 2.5f } } },
                    { "Air", { { "highFreq", 5 }, { "highBoost", 3.5f }, { "bandwidth", 8 } } },
                    { "Vocal: presence", { { "highFreq", 2 }, { "highBoost", 3 }, { "bandwidth", 6 }, { "lowFreq", 3 }, { "lowAtten", 2 } } },
                    { "Soften the top", { { "attenFreq", 1 }, { "highAtten", 4 } } },
                    { "Master: a little of both ends", { { "lowFreq", 1 }, { "lowBoost", 2 }, { "highFreq", 6 }, { "highBoost", 2 }, { "bandwidth", 9 }, { "color", 30 } } },
                };
            }

        private:
            std::array<std::array<dsp::Biquad, 4>, maxChannels> filters;
            std::array<Tone, maxChannels> tone;
            Glide<8> glide;
        };

        //==============================================================================
        // Desk
        class Desk : public Wide
        {
        public:
            /** The whole channel, or one of its two modules on its own (the Classic Console's EQ and dynamics slots). */
            enum class Part { all, eq, dyn };
            explicit Desk (Part p = Part::all) : Wide (info (p), layout (p)), part (p) {}
            const Part part;

            // From published figures for large consoles of the late 1970s: a channel compressor from 1:1 to limiting
            // with a soft knee, attack of 30 ms or 3 ms for 20 dB, release 0.1 to 4 s and make-up set by ratio and
            // threshold; a gate or expander with up to 40 dB of range, opening in 1.5 ms or 0.1 ms for 40 dB,
            // release 0.1 to 4 s; a four-band equalizer whose outer bands are shelves or bells, with filters.
            static constexpr double softKneeDb = 10.0, attackDb = 20.0, attackMs = 30.0, fastAttackMs = 3.0, openDb = 40.0, openMs = 1.5, fastOpenMs = 0.1;
            // This design's own: the filter slopes and band ranges as laid out below, the gate's 3 dB of hysteresis and 10 ms hold.
            static constexpr double hysteresisDb = 3.0, holdMs = 10.0, followMs = 10.0;

            struct Values { double hp, lp, lfGain, lfHz, lfBell, lmGain, lmHz, lmQ, hmGain, hmHz, hmQ, hfGain, hfHz, hfBell; };
            struct Set { std::array<dsp::Coeffs, 7> c; };       // high-pass (two sections), low-pass, four bands

            static Set design (const Values& p, double rate)
            {
                Set s;
                if (p.hp > 16.5) { s.c[0] = dsp::designFirstOrder (true, p.hp, rate); s.c[1] = dsp::design (dsp::Shape::highPass, p.hp, 1.0, 0.0, rate); }      // 18 dB per octave
                if (p.lp < 21900.0) s.c[2] = dsp::design (dsp::Shape::lowPass, p.lp, 0.7071, 0.0, rate);                                                       // 12 dB per octave
                s.c[3] = dsp::design (p.lfBell > 0.5 ? dsp::Shape::bell : dsp::Shape::lowShelf, p.lfHz, p.lfBell > 0.5 ? 1.2 : 0.7071, p.lfGain, rate);
                s.c[4] = dsp::design (dsp::Shape::bell, p.lmHz, p.lmQ, p.lmGain, rate);
                s.c[5] = dsp::design (dsp::Shape::bell, p.hmHz, p.hmQ, p.hmGain, rate);
                s.c[6] = dsp::design (p.hfBell > 0.5 ? dsp::Shape::bell : dsp::Shape::highShelf, p.hfHz, p.hfBell > 0.5 ? 1.2 : 0.7071, p.hfGain, rate);
                return s;
            }

            static double responseDb (const Set& s, double hz, double rate)
            {
                double m = 1.0;
                for (auto& c : s.c) m *= c.magnitude (hz, rate);
                return gainToDb (m);
            }

            Values values() const
            {
                return { v ("hp"), v ("lp"), v ("lfGain"), v ("lfFreq"), v ("lfBell"), v ("lmGain"), v ("lmFreq"), v ("lmQ"),
                         v ("hmGain"), v ("hmFreq"), v ("hmQ"), v ("hfGain"), v ("hfFreq"), v ("hfBell") };
            }

            static double ratioOf (double knob) noexcept { return knob >= 19.95 ? 100.0 : knob; }
            static double makeupDb (double thr, double ratio, double knee) noexcept { return -0.5 * kneeGain (0.0, thr, ratio, knee); }

            static Info info (Part part = Part::all)
            {
                if (part == Part::eq)
                {
                    Info i { "strip.deskEq", "Desk EQ", "EQ", "Tonkori original",
                             "The Desk's equalizer on its own (the Classic Console's EQ module): filters and four bands whose outer bands are shelves or bells" };
                    i.width = 760; i.height = 400;
                    return i;
                }
                if (part == Part::dyn)
                {
                    Info i { "strip.deskDyn", "Desk Dynamics", "Dynamics", "Tonkori original",
                             "The Desk's dynamics on their own (the Classic Console's dynamics module): compressor, and gate or expander" };
                    i.width = 600; i.height = 300;
                    return i;
                }
                Info i { "strip.desk", "Desk", "Channel Strip & Console", "Tonkori original",
                         "A console channel after late-1970s desks: filters, four-band equalizer, compressor and gate or expander, in either order" };
                i.width = 1100; i.height = 468;
                return i;
            }

            static Layout layout (Part part = Part::all)
            {
                Layout l;
                const bool eq = part != Part::dyn, dyn = part != Part::eq;
                auto gain = [&] (const char* id, const char* name) { l.add (floatParam (id, name, { -15.0f, 15.0f, 0.1f }, 0.0f, dbText, "dB")); };
                if (eq)
                {
                l.add (floatParam ("hp", "High-pass", logRange (16.0f, 350.0f, 80.0f), 16.0f, [] (float x, int n) { return x <= 16.5f ? juce::String ("Off") : hzText (x, n); }, "Hz"));
                l.add (floatParam ("lp", "Low-pass", logRange (3000.0f, 22000.0f, 9000.0f), 22000.0f, [] (float x, int n) { return x >= 21900.0f ? juce::String ("Off") : hzText (x, n); }, "Hz"));
                gain ("lfGain", "Low gain");
                l.add (floatParam ("lfFreq", "Low frequency", logRange (30.0f, 450.0f, 120.0f), 100.0f, hzText, "Hz"));
                l.add (boolParam ("lfBell", "Low bell", false));
                gain ("lmGain", "Low-mid gain");
                l.add (floatParam ("lmFreq", "Low-mid frequency", logRange (200.0f, 2500.0f, 700.0f), 600.0f, hzText, "Hz"));
                l.add (floatParam ("lmQ", "Low-mid Q", logRange (0.5f, 3.0f, 1.2f), 1.2f, qText));
                gain ("hmGain", "High-mid gain");
                l.add (floatParam ("hmFreq", "High-mid frequency", logRange (600.0f, 7000.0f, 2000.0f), 3000.0f, hzText, "Hz"));
                l.add (floatParam ("hmQ", "High-mid Q", logRange (0.5f, 3.0f, 1.2f), 1.2f, qText));
                gain ("hfGain", "High gain");
                l.add (floatParam ("hfFreq", "High frequency", logRange (1500.0f, 16000.0f, 5000.0f), 8000.0f, hzText, "Hz"));
                l.add (boolParam ("hfBell", "High bell", false));
                }
                if (dyn)
                {
                l.add (floatParam ("cRatio", "Compressor ratio", logRange (1.0f, 20.0f, 4.0f), 1.0f, [] (float x, int n) { return x >= 19.95f ? juce::String ("inf : 1") : ratioText (x, n); }));
                l.add (floatParam ("cThr", "Compressor threshold", { -40.0f, 0.0f, 0.1f }, -18.0f, dbText, "dB"));
                l.add (floatParam ("cRel", "Compressor release", logRange (100.0f, 4000.0f, 600.0f), 300.0f, msText, "ms"));
                l.add (boolParam ("cFast", "Compressor fast attack", false));
                l.add (boolParam ("cHard", "Compressor hard knee", false));
                l.add (floatParam ("gThr", "Gate threshold", { -70.0f, 0.0f, 0.1f }, -40.0f, dbText, "dB"));
                l.add (floatParam ("gRange", "Gate range", { 0.0f, 40.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("gRel", "Gate release", logRange (100.0f, 4000.0f, 600.0f), 300.0f, msText, "ms"));
                l.add (boolParam ("gFast", "Gate fast attack", false));
                l.add (boolParam ("gGate", "Gate (not expander)", false));
                }
                if (part == Part::all) l.add (boolParam ("dynFirst", "Dynamics before the equalizer", false));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                resetState();
            }
            void resetState() override
            {
                for (auto& ch : filters) for (auto& f : ch) f.reset();
                glide.fresh = true;
                comp = gate = 0.0; open = false; held = 0; follow = 0.0;
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const bool hasEq = part != Part::dyn, hasDyn = part != Part::eq;
                if (hasEq)
                {
                    const auto p = values();
                    if (glide.towards ({ p.hp, p.lp, p.lfGain, p.lfHz, p.lfBell, p.lmGain, p.lmHz, p.lmQ, p.hmGain, p.hmHz, p.hmQ, p.hfGain, p.hfHz, p.hfBell }, n / sampleRate))
                    {
                        const auto& g = glide.now;
                        const auto set = design ({ g[0], g[1], g[2], g[3], p.lfBell, g[5], g[6], g[7], g[8], g[9], g[10], g[11], g[12], p.hfBell }, sampleRate);
                        for (int c = 0; c < ch; ++c) for (size_t k = 0; k < 7; ++k) filters[(size_t) c][k].c = set.c[k];
                    }
                }
                const bool dynFirst = part == Part::all && v ("dynFirst") > 0.5f;
                const double ratio = hasDyn ? ratioOf (v ("cRatio")) : 1.0, thr = hasDyn ? (double) v ("cThr") : 0.0,
                             knee = hasDyn && v ("cHard") > 0.5f ? 0.0 : softKneeDb;
                const double makeup = dbToGain (makeupDb (thr, ratio, knee));
                // attack and opening are rates (so many dB in so many ms): a bigger step takes longer, as the program asks
                const double attackStep = attackDb / ((hasDyn && v ("cFast") > 0.5f ? fastAttackMs : attackMs) * 0.001 * sampleRate);
                const double openStep = openDb / ((hasDyn && v ("gFast") > 0.5f ? fastOpenMs : openMs) * 0.001 * sampleRate);
                const double cRelC = coefFor (hasDyn ? (double) v ("cRel") : 300.0, sampleRate), gRelC = coefFor (hasDyn ? (double) v ("gRel") : 300.0, sampleRate);
                const double gThr = hasDyn ? (double) v ("gThr") : -40.0, range = hasDyn ? (double) v ("gRange") : 0.0;
                const bool isGate = hasDyn && v ("gGate") > 0.5f, gateOn = range > 0.05, compOn = ratio > 1.001;
                const int hold = (int) (holdMs * 0.001 * sampleRate);
                const double followC = coefFor (followMs, sampleRate);      // the level is held between the peaks of a wave, so the rates above are met
                float inPk = 0, outPk = 0, grMin = 0, gateMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    double x[maxChannels], top = 0.0;
                    for (int c = 0; c < ch; ++c)
                    {
                        auto& f = filters[(size_t) c];
                        const double in = io.getReadPointer (c)[i];
                        inPk = juce::jmax (inPk, (float) std::abs (in));
                        double y = in;
                        if (hasEq)
                        {
                            y = f[2].process (f[1].process (f[0].process (y)));
                            if (! dynFirst) y = f[6].process (f[5].process (f[4].process (f[3].process (y))));
                        }
                        x[c] = y; top = juce::jmax (top, std::abs (y));
                    }
                    double g = 0.0;
                    follow = juce::jmax (top, follow * followC);
                    if (compOn || gateOn || comp < 0.0 || gate < 0.0)
                    {
                        const double level = gainToDb (follow);
                        if (compOn || comp < 0.0)
                        {
                            const double target = compOn ? kneeGain (level, thr, ratio, knee) : 0.0;
                            comp = target < comp ? juce::jmax (target, comp - attackStep) : target + (comp - target) * cRelC;
                            if (comp > -1.0e-9) comp = 0.0;
                        }
                        if (gateOn || gate < 0.0)
                        {
                            double target = 0.0;
                            if (gateOn)
                            {
                                if (level > gThr) { open = true; held = hold; }
                                else if (level < gThr - hysteresisDb && --held <= 0) { open = false; held = 0; }
                                // a gate shuts by the whole range; an expander by 1 dB for each dB below the threshold
                                target = isGate ? (open ? 0.0 : -range) : juce::jmax (-range, juce::jmin (0.0, level - gThr));
                            }
                            gate = target > gate ? juce::jmin (target, gate + openStep) : target + (gate - target) * gRelC;
                            if (gate > -1.0e-9) gate = 0.0;
                        }
                        g = comp + gate;
                        grMin = juce::jmin (grMin, (float) comp); gateMin = juce::jmin (gateMin, (float) gate);
                    }
                    const double gain = (g < 0.0 ? dbToGain (g) : 1.0) * (compOn ? makeup : 1.0);
                    for (int c = 0; c < ch; ++c)
                    {
                        double y = x[c] * gain;
                        if (dynFirst) { auto& f = filters[(size_t) c]; y = f[6].process (f[5].process (f[4].process (f[3].process (y)))); }
                        io.getWritePointer (c)[i] = y;
                        outPk = juce::jmax (outPk, (float) std::abs (y));
                    }
                }
                meters.publish ((float) gainToDb (inPk), (float) gainToDb (outPk), grMin, gateMin, 0.0f);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                if (part == Part::eq)
                {
                    auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                        { "Filters", { { "hp", "High-pass" }, { "lp", "Low-pass" } } },
                        { "Low", { { "lfGain", "Gain" }, { "lfFreq", "Freq" }, { "lfBell", "Bell" } } },
                        { "Low mid", { { "lmGain", "Gain" }, { "lmFreq", "Freq" }, { "lmQ", "Q" } } },
                        { "High mid", { { "hmGain", "Gain" }, { "hmFreq", "Freq" }, { "hmQ", "Q" } } },
                        { "High", { { "hfGain", "Gain" }, { "hfFreq", "Freq" }, { "hfBell", "Bell" } } } }, std::vector<int> { 5 }, &meters);
                    panel->setDisplay (std::make_unique<ResponseView> ([this] (double hz) { return responseDb (design (values(), sampleRate), hz, sampleRate); }, 18.0f),
                                       SectionPanel::Display::top, 130);
                    return panel;
                }
                if (part == Part::dyn)
                    return std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                        { "Compressor", { { "cRatio", "Ratio" }, { "cThr", "Threshold" }, { "cRel", "Release" }, { "cFast", "Fast" }, { "cHard", "Hard" } } },
                        { "Gate / expander", { { "gThr", "Threshold" }, { "gRange", "Range" }, { "gRel", "Release" }, { "gFast", "Fast" }, { "gGate", "Gate" } } } },
                        std::vector<int> { 2 }, &meters);
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Filters", { { "hp", "High-pass" }, { "lp", "Low-pass" } } },
                    { "Low", { { "lfGain", "Gain" }, { "lfFreq", "Freq" }, { "lfBell", "Bell" } } },
                    { "Low mid", { { "lmGain", "Gain" }, { "lmFreq", "Freq" }, { "lmQ", "Q" } } },
                    { "High mid", { { "hmGain", "Gain" }, { "hmFreq", "Freq" }, { "hmQ", "Q" } } },
                    { "High", { { "hfGain", "Gain" }, { "hfFreq", "Freq" }, { "hfBell", "Bell" } } },
                    { "Compressor", { { "cRatio", "Ratio" }, { "cThr", "Threshold" }, { "cRel", "Release" }, { "cFast", "Fast" }, { "cHard", "Hard" } } },
                    { "Gate / expander", { { "gThr", "Threshold" }, { "gRange", "Range" }, { "gRel", "Release" }, { "gFast", "Fast" }, { "gGate", "Gate" } } },
                    { "Order", { { "dynFirst", "Dyn first" } } } }, std::vector<int> { 5, 3 }, &meters);
                panel->setDisplay (std::make_unique<ResponseView> ([this] (double hz) { return responseDb (design (values(), sampleRate), hz, sampleRate); }, 18.0f),
                                   SectionPanel::Display::top, 130);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                auto all = allPresets();
                if (part == Part::all) return all;
                // a module keeps the presets' settings that are its own, and the presets that still say something
                std::vector<Preset> out;
                for (auto& pr : all)
                {
                    Preset q { pr.name, {} };
                    for (auto& kv : pr.values) if (apvts.getParameter (kv.first) != nullptr) q.values.insert (kv);
                    if (! q.values.empty()) out.push_back (q);
                }
                return out;
            }

            std::vector<Preset> allPresets() const
            {
                return {
                    { "Vocal", { { "hp", 90 }, { "lmGain", -2.5f }, { "lmFreq", 350 }, { "hmGain", 2.5f }, { "hmFreq", 3500 }, { "hfGain", 2 }, { "hfFreq", 10000 }, { "cRatio", 3 }, { "cThr", -20 }, { "cRel", 250 } } },
                    { "Kick", { { "hp", 30 }, { "lfGain", 4 }, { "lfFreq", 60 }, { "lmGain", -5 }, { "lmFreq", 380 }, { "lmQ", 1.6f }, { "hmGain", 4 }, { "hmFreq", 4000 }, { "cRatio", 4 }, { "cThr", -16 }, { "cRel", 150 }, { "gThr", -32 }, { "gRange", 18 }, { "gRel", 180 }, { "gFast", 1 }, { "gGate", 1 } } },
                    { "Snare", { { "hp", 80 }, { "lfGain", 3 }, { "lfFreq", 200 }, { "lfBell", 1 }, { "hmGain", 3 }, { "hmFreq", 5000 }, { "hfGain", 3 }, { "hfFreq", 10000 }, { "cRatio", 4 }, { "cThr", -14 }, { "cRel", 120 }, { "cFast", 1 } } },
                    { "Bass", { { "hp", 35 }, { "lfGain", 2 }, { "lfFreq", 80 }, { "lmGain", -3 }, { "lmFreq", 250 }, { "hmGain", 2.5f }, { "hmFreq", 900 }, { "lp", 8000 }, { "cRatio", 4 }, { "cThr", -20 }, { "cRel", 400 } } },
                    { "Toms: gated", { { "hp", 60 }, { "lmGain", -4 }, { "lmFreq", 400 }, { "hmGain", 3 }, { "hmFreq", 3500 }, { "gThr", -30 }, { "gRange", 30 }, { "gRel", 350 }, { "gFast", 1 }, { "gGate", 1 } } },
                    { "Dialogue: clean up", { { "hp", 80 }, { "lmGain", -2 }, { "lmFreq", 300 }, { "hmGain", 2 }, { "hmFreq", 3000 }, { "gThr", -48 }, { "gRange", 10 }, { "gRel", 400 }, { "cRatio", 2.5f }, { "cThr", -22 }, { "cRel", 300 } } },
                };
            }

        private:
            std::array<std::array<dsp::Biquad, 7>, maxChannels> filters;
            Glide<14> glide;
            double comp = 0.0, gate = 0.0, follow = 0.0;
            bool open = false;
            int held = 0;
        };
    }

    std::unique_ptr<Processor> makeBridge()      { return std::make_unique<Bridge>(); }
    std::unique_ptr<Processor> makeValve()       { return std::make_unique<Valve>(); }
    std::unique_ptr<Processor> makeOpto()        { return std::make_unique<Opto>(); }
    std::unique_ptr<Processor> makePassiveEq()   { return std::make_unique<PassiveEq>(); }
    std::unique_ptr<Processor> makeDesk()        { return std::make_unique<Desk>(); }
    std::unique_ptr<Processor> makeDeskEq()      { return std::make_unique<Desk> (Desk::Part::eq); }
    std::unique_ptr<Processor> makeDeskDyn()     { return std::make_unique<Desk> (Desk::Part::dyn); }
    Info deskEqInfo()                            { return Desk::info (Desk::Part::eq); }
    Info deskDynInfo()                           { return Desk::info (Desk::Part::dyn); }
    Info bridgeInfo()                            { return Bridge::info(); }
    Info valveInfo()                             { return Valve::info(); }
    Info optoInfo()                              { return Opto::info(); }
    Info passiveEqInfo()                         { return PassiveEq::info(); }
    Info deskInfo()                              { return Desk::info(); }

    double passiveEqResponseForTest (Processor& p, double hz)
    {
        if (auto* e = dynamic_cast<PassiveEq*> (&p)) return PassiveEq::responseDb (PassiveEq::design (e->values(), e->rate()), hz, e->rate());
        return 0.0;
    }
    double deskResponseForTest (Processor& p, double hz)
    {
        if (auto* e = dynamic_cast<Desk*> (&p)) return Desk::responseDb (Desk::design (e->values(), e->rate()), hz, e->rate());
        return 0.0;
    }
}
