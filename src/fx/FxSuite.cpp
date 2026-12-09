#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"
#include <juce_dsp/juce_dsp.h>

/*  The mastering side of the suite (build 41), all in 64-bit float: Multiband Dynamics, Imager
    and Exciter. The three share one band split: four bands, Linkwitz-Riley at 24 dB per octave,
    arranged so that the bands sum back to the input with a flat magnitude. */

namespace tonkori::fx
{
    namespace
    {
        using dsp::coefFor;
        using dsp::dbToGain;
        using dsp::gainToDb;

        /** What the three have in common: the crossovers as parameters, gliding, and shown. */
        class Banded : public Wide64
        {
        public:
            Banded (const Info& i, Layout l) : Wide64 (i, std::move (l)) {}

            static void addCrossovers (Layout& l)
            {
                l.add (floatParam ("x1", "Low crossover", logRange (40.0f, 500.0f, 120.0f), 120.0f, hzText, "Hz"));
                l.add (floatParam ("x2", "Mid crossover", logRange (250.0f, 4000.0f, 900.0f), 900.0f, hzText, "Hz"));
                l.add (floatParam ("x3", "High crossover", logRange (2000.0f, 16000.0f, 5000.0f), 5000.0f, hzText, "Hz"));
            }

            /** The crossovers as the split holds them (kept in order), for the display. */
            std::array<double, 3> crossovers() const { return { shownXo[0].load(), shownXo[1].load(), shownXo[2].load() }; }

        protected:
            BandSplit split;
            Glide<3> glide;
            std::array<std::atomic<double>, 3> shownXo { 120.0, 900.0, 5000.0 };

            void prepareSplit (int channels) { split.prepare (channels); glide.fresh = true; }

            /** Call at the top of a block: moves the crossovers toward their knobs. */
            void updateSplit (int numSamples, double rate)
            {
                if (glide.towards ({ (double) v ("x1"), (double) v ("x2"), (double) v ("x3") }, numSamples / sampleRate))
                {
                    split.set (glide.now[0], glide.now[1], glide.now[2], rate);
                    for (int i = 0; i < 3; ++i) shownXo[(size_t) i] = split.crossover (i);
                }
            }
        };

        static const char* const bandNames[] { "Low", "Low mid", "High mid", "High" };
        static const char* const thrIds[] { "t1", "t2", "t3", "t4" }, * const ratioIds[] { "r1", "r2", "r3", "r4" }, * const gainIds[] { "g1", "g2", "g3", "g4" }, * const amountIds[] { "a1", "a2", "a3", "a4" };
        inline juce::String bandId (const char* stem, int band) { return juce::String (stem) + juce::String (band + 1); }

        //==============================================================================
        // Multiband Dynamics
        class Multiband : public Banded
        {
        public:
            Multiband() : Banded (info(), layout()) {}

            // each band keeps time with what it carries: the lows slower, the highs quicker
            static constexpr double attackScale[4] { 2.0, 1.4, 1.0, 0.6 }, releaseScale[4] { 1.6, 1.25, 1.0, 0.8 };
            // and its detector holds each peak for half a cycle of the lowest note the band can carry, so a steady tone reads steady
            static constexpr double holdMs[4] { 25.0, 8.0, 2.0, 0.5 };

            static Info info()
            {
                Info i { "master.multiband", "Multiband Dynamics", "Mastering", "Tonkori original",
                         "Four bands, each with its own threshold, ratio and gain; the bands sum back flat" };
                i.width = 1000; i.height = 478;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                addCrossovers (l);
                for (int b = 0; b < 4; ++b)
                {
                    const juce::String n (bandNames[b]);
                    l.add (floatParam (bandId ("t", b), n + " threshold", { -60.0f, 0.0f, 0.1f }, 0.0f, dbText, "dB"));
                    l.add (floatParam (bandId ("r", b), n + " ratio", logRange (1.0f, 10.0f, 2.5f), 2.0f, ratioText));
                    l.add (floatParam (bandId ("g", b), n + " gain", { -12.0f, 12.0f, 0.1f }, 0.0f, dbText, "dB"));
                }
                l.add (floatParam ("attack", "Attack", logRange (0.1f, 200.0f, 15.0f), 20.0f, msText, "ms"));
                l.add (floatParam ("release", "Release", logRange (10.0f, 2000.0f, 150.0f), 150.0f, msText, "ms"));
                l.add (floatParam ("knee", "Knee", { 0.0f, 18.0f, 0.1f }, 6.0f, dbText, "dB"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                prepareSplit (numCh);
                resetState();
            }
            void resetState() override
            {
                split.reset(); glide.fresh = true;
                for (auto& e : env) e.reset();
                held.fill (0.0); holdLeft.fill (0);
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                updateSplit (n, sampleRate);
                double thr[4], ratio[4], gain[4], attC[4], relC[4];
                for (int b = 0; b < 4; ++b)
                {
                    thr[b] = raw (thrIds[b]); ratio[b] = raw (ratioIds[b]); gain[b] = dbToGain (raw (gainIds[b]));
                    attC[b] = coefFor (v ("attack") * attackScale[b], sampleRate); relC[b] = coefFor (v ("release") * releaseScale[b], sampleRate);
                }
                const double knee = v ("knee"), mix = v ("mix") * 0.01, holdC = coefFor (5.0, sampleRate);
                int holdFor[4];
                for (int b = 0; b < 4; ++b) holdFor[b] = (int) (holdMs[b] * 0.001 * sampleRate);
                float inPk = 0, outPk = 0, grMin[4] { 0, 0, 0, 0 };

                for (int i = 0; i < n; ++i)
                {
                    double band[maxChannels][4], peak[4] { 0, 0, 0, 0 }, lin[4];
                    for (int c = 0; c < ch; ++c)
                    {
                        const double x = io.getReadPointer (c)[i];
                        inPk = juce::jmax (inPk, (float) std::abs (x));
                        split.split (c, x, band[c]);
                        for (int b = 0; b < 4; ++b) peak[b] = juce::jmax (peak[b], std::abs (band[c][b]));
                    }
                    for (int b = 0; b < 4; ++b)
                    {
                        auto& h = held[(size_t) b];
                        if (peak[b] >= h) { h = peak[b]; holdLeft[(size_t) b] = holdFor[b]; }
                        else if (holdLeft[(size_t) b] > 0) --holdLeft[(size_t) b];
                        else h = juce::jmax (peak[b], h * holdC);
                        const double g = env[(size_t) b].run (kneeGain (gainToDb (held[(size_t) b]), thr[b], ratio[b], knee), attC[b], relC[b], false, 0.0, 0.0);
                        lin[b] = dbToGain (g) * gain[b];
                        grMin[b] = juce::jmin (grMin[b], (float) g);
                    }
                    for (int c = 0; c < ch; ++c)
                    {
                        // the dry side of the mix is the bands summed as they are: the same phase as the wet side
                        const double dry = (band[c][0] + band[c][1]) + (band[c][2] + band[c][3]);
                        const double wet = (band[c][0] * lin[0] + band[c][1] * lin[1]) + (band[c][2] * lin[2] + band[c][3] * lin[3]);
                        const double y = dry + (wet - dry) * mix;
                        io.getWritePointer (c)[i] = y;
                        outPk = juce::jmax (outPk, (float) std::abs (y));
                    }
                }
                float deepest = 0;
                for (int b = 0; b < 4; ++b) { if (grMin[b] < bandGr[(size_t) b].load()) bandGr[(size_t) b] = grMin[b]; deepest = juce::jmin (deepest, grMin[b]); }
                meters.publish ((float) gainToDb (inPk), (float) gainToDb (outPk), deepest, 0.0f, 0.0f);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                std::vector<SectionPanel::Spec> specs;
                static const char* ids[4][3] { { "t1", "r1", "g1" }, { "t2", "r2", "g2" }, { "t3", "r3", "g3" }, { "t4", "r4", "g4" } };
                for (int b = 0; b < 4; ++b) specs.push_back ({ bandNames[b], { { ids[b][0], "Threshold" }, { ids[b][1], "Ratio" }, { ids[b][2], "Gain" } } });
                specs.push_back ({ "Crossovers", { { "x1", "Low" }, { "x2", "Mid" }, { "x3", "High" } } });
                specs.push_back ({ "Time and mix", { { "attack", "Attack" }, { "release", "Release" }, { "knee", "Knee" }, { "mix", "Mix" } } });
                auto panel = std::make_unique<SectionPanel> (*this, std::move (specs), std::vector<int> { 4, 2 }, &meters);
                panel->setDisplay (std::make_unique<BandView> ([this] { return crossovers(); },
                                                               [this] { std::array<float, 4> g {}; for (size_t b = 0; b < 4; ++b) g[b] = bandGr[b].exchange (0.0f); return g; },
                                                               -12.0f, 0.0f, BandView::Style::fromTop, " dB"),
                                   SectionPanel::Display::top, 120);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Master: gentle, all four", { { "t1", -18 }, { "r1", 1.8f }, { "t2", -20 }, { "r2", 1.6f }, { "t3", -22 }, { "r3", 1.6f }, { "t4", -24 }, { "r4", 1.5f }, { "attack", 30 }, { "release", 200 } } },
                    { "Hold the low end", { { "t1", -20 }, { "r1", 3 }, { "x1", 110 }, { "attack", 25 }, { "release", 180 } } },
                    { "Tame a harsh top", { { "t4", -28 }, { "r4", 2.5f }, { "x3", 6000 }, { "attack", 5 }, { "release", 90 } } },
                    { "De-mud: low mids only", { { "t2", -26 }, { "r2", 2.2f }, { "x1", 150 }, { "x2", 500 } } },
                    { "Drum bus: weight and snap", { { "t1", -18 }, { "r1", 3 }, { "g1", 1.5f }, { "t3", -20 }, { "r3", 2 }, { "g4", 1 }, { "attack", 12 }, { "release", 120 } } },
                    { "Parallel: dense underneath", { { "t1", -34 }, { "r1", 4 }, { "t2", -34 }, { "r2", 4 }, { "t3", -36 }, { "r3", 4 }, { "t4", -38 }, { "r4", 4 }, { "g1", 4 }, { "g2", 4 }, { "g3", 4 }, { "g4", 4 }, { "mix", 30 } } },
                };
            }

            DynMeters meters;

        private:
            std::array<Recovery, 4> env;
            std::array<double, 4> held {};
            std::array<int, 4> holdLeft {};
            std::array<std::atomic<float>, 4> bandGr { 0.0f, 0.0f, 0.0f, 0.0f };
        };

        //==============================================================================
        // Imager
        class Imager : public Banded
        {
        public:
            Imager() : Banded (info(), layout()) {}

            static Info info()
            {
                Info i { "master.imager", "Imager", "Mastering", "Tonkori original",
                         "Stereo width in four bands: narrow the bottom, open the top; the middle is never touched, so the mono sum stays" };
                i.width = 820; i.height = 350;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                addCrossovers (l);
                for (int b = 0; b < 4; ++b) l.add (floatParam (bandId ("w", b), juce::String (bandNames[b]) + " width", { 0.0f, 200.0f, 1.0f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                prepareSplit (2);
                resetState();
            }
            void resetState() override
            {
                split.reset(); glide.fresh = true;
                for (auto& s : sums) s = {};
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples();
                if (juce::jmin (numCh, io.getNumChannels()) < 2) return;          // one channel has no width
                updateSplit (n, sampleRate);
                const double w[4] { v ("w1") * 0.01, v ("w2") * 0.01, v ("w3") * 0.01, v ("w4") * 0.01 };
                const double k = coefFor (300.0, sampleRate);
                auto* L = io.getWritePointer (0); auto* R = io.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    double bl[4], br[4], l = 0, r = 0;
                    split.split (0, L[i], bl); split.split (1, R[i], br);
                    for (int b = 0; b < 4; ++b)
                    {
                        const double m = 0.5 * (bl[b] + br[b]), s = 0.5 * (bl[b] - br[b]) * w[b];
                        const double ol = m + s, orr = m - s;
                        l += ol; r += orr;
                        auto& a = sums[(size_t) b];
                        a.lr = ol * orr + (a.lr - ol * orr) * k; a.ll = ol * ol + (a.ll - ol * ol) * k; a.rr = orr * orr + (a.rr - orr * orr) * k;
                    }
                    L[i] = l; R[i] = r;
                }
                for (size_t b = 0; b < 4; ++b)
                {
                    const double d = std::sqrt (sums[b].ll * sums[b].rr);
                    correlation[b] = d > 1.0e-14 ? (float) juce::jlimit (-1.0, 1.0, sums[b].lr / d) : 0.0f;
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Width", { { "w1", "Low" }, { "w2", "Low mid" }, { "w3", "High mid" }, { "w4", "High" } } },
                    { "Crossovers", { { "x1", "Low" }, { "x2", "Mid" }, { "x3", "High" } } } });
                // each band's correlation as it leaves: +1 is mono, 0 is wide, below 0 cancels in mono
                panel->setDisplay (std::make_unique<BandView> ([this] { return crossovers(); },
                                                               [this] { std::array<float, 4> c {}; for (size_t b = 0; b < 4; ++b) c[b] = correlation[b].load(); return c; },
                                                               -1.0f, 1.0f, BandView::Style::centred, ""),
                                   SectionPanel::Display::top, 120);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Mono below 120 Hz", { { "w1", 0 }, { "x1", 120 } } },
                    { "Master: firm bottom, open top", { { "w1", 0 }, { "w2", 90 }, { "w3", 115 }, { "w4", 130 } } },
                    { "Wider highs", { { "w4", 140 }, { "x3", 6000 } } },
                    { "Narrow everything a little", { { "w1", 60 }, { "w2", 80 }, { "w3", 80 }, { "w4", 80 } } },
                    { "Check in mono", { { "w1", 0 }, { "w2", 0 }, { "w3", 0 }, { "w4", 0 } } },
                };
            }

        private:
            struct Sums { double lr = 0, ll = 0, rr = 0; };
            std::array<Sums, 4> sums;
            std::array<std::atomic<float>, 4> correlation { 0.0f, 0.0f, 0.0f, 0.0f };
        };

        //==============================================================================
        // Exciter
        class Exciter : public Banded
        {
        public:
            Exciter() : Banded (info(), layout()) {}

            static constexpr int factor = 4;                                    // harmonics are made at four times the rate, so they don't fold back
            /** Curves with unity slope at rest. Tape is odd (tanh). Warm adds only an even part (u tanh u: u squared
                when small, |u| when large), so its harmonics are the second, fourth and so on. Tube has both. */
            static inline double shape (double u, int character) noexcept
            {
                if (character == 1) return std::tanh (u);
                if (character == 0) return u + 0.35 * u * std::tanh (u);
                return std::tanh (u) + 0.3 * u * std::tanh (u) / (1.0 + std::abs (u));
            }

            static Info info()
            {
                Info i { "master.exciter", "Exciter", "Mastering", "Tonkori original",
                         "Harmonics added in four bands: warm (even), tape (odd) or tube; made at four times the rate so nothing folds back" };
                i.width = 880; i.height = 350;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                addCrossovers (l);
                for (int b = 0; b < 4; ++b) l.add (floatParam (bandId ("a", b), juce::String (bandNames[b]) + " amount", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (choiceParam ("char", "Character", { "Warm", "Tape", "Tube" }, 0));
                return l;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                prepareSplit (numCh);
                os = std::make_unique<juce::dsp::Oversampling<double>> ((size_t) numCh, 2, juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple, true, true);
                os->initProcessing ((size_t) juce::jmax (16, maxBlock));
                latency = juce::roundToInt (os->getLatencyInSamples());
                dry.prepare (numCh, latency + juce::jmax (16, maxBlock) + 8);
                juce::ignoreUnused (r);
                resetState();
            }
            void resetState() override
            {
                split.reset(); glide.fresh = true;
                if (os != nullptr) os->reset();
                dry.clear();
                for (auto& d : dc) d.reset();
            }

            int currentLatency() const override { return latency; }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (os == nullptr || ch <= 0 || n <= 0) return;
                updateSplit (n, sampleRate * factor);
                double amount[4], drive[4];
                for (int b = 0; b < 4; ++b) { amount[b] = raw (amountIds[b]) * 0.01; drive[b] = 1.0 + 7.0 * amount[b]; }
                const int character = juce::jlimit (0, 2, (int) v ("char"));
                const double dcA = OnePole::coef (8.0, sampleRate);

                // the input, kept back by what the oversampling takes
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = io.getWritePointer (c);
                    for (int i = 0; i < n; ++i) { dry.buf[(size_t) c][(size_t) ((dry.pos + i) & (dry.size - 1))] = d[i]; }
                }
                juce::dsp::AudioBlock<double> block (io.getArrayOfWritePointers(), (size_t) ch, (size_t) n);
                auto up = os->processSamplesUp (juce::dsp::AudioBlock<const double> (block));
                const int un = (int) up.getNumSamples();
                for (int c = 0; c < ch; ++c)
                {
                    auto* u = up.getChannelPointer ((size_t) c);
                    for (int j = 0; j < un; ++j)
                    {
                        double band[4], added = 0.0;
                        split.split (c, u[j], band);
                        for (int b = 0; b < 4; ++b)
                            if (amount[b] > 0.0) added += amount[b] * (shape (drive[b] * band[b], character) / drive[b] - band[b]);
                        u[j] = added;                                              // only what was added comes back down
                    }
                }
                os->processSamplesDown (block);
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = io.getWritePointer (c);
                    for (int i = 0; i < n; ++i)
                        d[i] = dry.buf[(size_t) c][(size_t) ((dry.pos + i - latency) & (dry.size - 1))] + dc[(size_t) c].hp (d[i], dcA);
                }
                dry.pos = (dry.pos + n) & (dry.size - 1);
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Amount", { { "a1", "Low" }, { "a2", "Low mid" }, { "a3", "High mid" }, { "a4", "High" } } },
                    { "Character", { { "char", "#" } } },
                    { "Crossovers", { { "x1", "Low" }, { "x2", "Mid" }, { "x3", "High" } } } });
                panel->setDisplay (std::make_unique<BandView> ([this] { return crossovers(); },
                                                               [this] { return std::array<float, 4> { raw ("a1"), raw ("a2"), raw ("a3"), raw ("a4") }; },
                                                               0.0f, 100.0f, BandView::Style::fromFloor, " %"),
                                   SectionPanel::Display::top, 120);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Air: a little on top", { { "a4", 25 }, { "char", 1 }, { "x3", 7000 } } },
                    { "Warm the middle", { { "a2", 30 }, { "a3", 15 }, { "char", 0 } } },
                    { "Bass you can hear on small speakers", { { "a1", 45 }, { "char", 2 }, { "x1", 140 } } },
                    { "Tape: all four, lightly", { { "a1", 12 }, { "a2", 15 }, { "a3", 15 }, { "a4", 12 }, { "char", 1 } } },
                    { "Vocal: presence", { { "a3", 35 }, { "char", 2 }, { "x2", 1200 }, { "x3", 6000 } } },
                };
            }

        private:
            std::unique_ptr<juce::dsp::Oversampling<double>> os;
            Ring dry;
            int latency = 0;
            std::array<OnePole, maxChannels> dc;
        };
    }

    std::unique_ptr<Processor> makeMultiband()   { return std::make_unique<Multiband>(); }
    std::unique_ptr<Processor> makeImager()      { return std::make_unique<Imager>(); }
    std::unique_ptr<Processor> makeExciter()     { return std::make_unique<Exciter>(); }
    Info multibandInfo()                         { return Multiband::info(); }
    Info imagerInfo()                            { return Imager::info(); }
    Info exciterInfo()                           { return Exciter::info(); }
}
