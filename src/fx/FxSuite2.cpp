#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"
#include "dsp/DynamicsDsp.h"

/*  The suite, second part (build 43), in 64-bit float: Transient Shaper and De-esser.
    Both work in decibels, so what they do does not depend on how loud the material is. */

namespace tonkori::fx
{
    namespace
    {
        using dsp::coefFor;

        /** A level that rises at once and holds each peak for a window: steady tones read steady (no ripple
            at their own frequency), and only a change in the music moves it. */
        struct HeldPeak
        {
            dsp::SlidingMin smin;                        // of the negated level: a sliding maximum
            void prepare (int window) { smin.prepare (window); }
            inline double push (double level) noexcept { return -smin.push (-level); }
        };

        /** A follower with its own attack and release (one pole each way). */
        struct Follower
        {
            double z = 0, att = 0, rel = 0;
            void set (double attackMs, double releaseMs, double rate) { att = coefFor (attackMs, rate); rel = coefFor (releaseMs, rate); }
            inline double run (double x) noexcept { z = x + (z - x) * (x > z ? att : rel); return z; }
        };

        //==============================================================================
        // Transient Shaper: the onset of each sound and its tail, each up or down on its own
        class TransientShaper : public Wide64
        {
        public:
            TransientShaper() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "dyn.transient", "Transient Shaper", "Dynamics", "Tonkori original",
                         "The attack and the sustain of each sound, louder or softer, whatever its level" };
                i.width = 760; i.height = 384;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("attack", "Attack", { -100.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("sustain", "Sustain", { -100.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("focus", "Attack length", logRange (1.0f, 40.0f, 8.0f), 8.0f, msText, "ms"));
                l.add (floatParam ("length", "Sustain length", logRange (40.0f, 1500.0f, 250.0f), 250.0f, msText, "ms"));
                l.add (floatParam ("out", "Output", { -18.0f, 18.0f, 0.01f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double rate, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                held.prepare (juce::jmax (1, (int) std::lround (0.020 * rate)));     // 20 ms: a 50 Hz half-cycle and some
                history.prepare (rate);
                resetState();
            }
            void resetState() override
            {
                held.prepare (juce::jmax (1, (int) std::lround (0.020 * sampleRate)));
                for (auto* f : { &onFast, &onSlow, &tailFast, &tailSlow }) f->z = 0.0;
                smooth = 0.0;
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                const double a = v ("attack") * 0.01, s = v ("sustain") * 0.01, mix = v ("mix") * 0.01;
                const double out = dsp::dbToGain (v ("out"));
                // onset: a fast and a slow rise, the same fall; the gap while they part is the attack
                onFast.set (0.1, 60.0, sampleRate);
                onSlow.set (v ("focus"), 60.0, sampleRate);
                // tail: the same rise, a fast and a slow fall; the gap while the sound dies away is the sustain
                tailFast.set (0.1, 15.0, sampleRate);
                tailSlow.set (0.1, v ("length"), sampleRate);
                const double glide = coefFor (0.3, sampleRate), fall = coefFor (0.05, sampleRate);
                for (int i = 0; i < n; ++i)
                {
                    double level = 1.0e-9;
                    for (int c = 0; c < chans; ++c) level = juce::jmax (level, std::abs (io.getSample (c, i)));
                    const double h = held.push (level);
                    const double f1 = onFast.run (h), f2 = onSlow.run (h), t1 = tailFast.run (h), t2 = tailSlow.run (h);
                    const double onsetDb = 20.0 * std::log10 ((f1 + 1.0e-12) / (f2 + 1.0e-12));        // >= 0 while a sound starts
                    const double tailDb = 20.0 * std::log10 ((t2 + 1.0e-12) / (t1 + 1.0e-12));         // >= 0 while it dies away
                    // a new sound ends the last one's tail: while an onset is under way the sustain lets go of it,
                    // so a lifted tail never carries over onto the next hit
                    const double tail = juce::jmax (0.0, tailDb) * juce::jmax (0.0, 1.0 - juce::jmax (0.0, onsetDb) / 6.0);
                    const double wantDb = juce::jlimit (-24.0, 18.0, a * juce::jmax (0.0, onsetDb) + s * tail);
                    smooth = wantDb + (smooth - wantDb) * (wantDb < smooth ? fall : glide);
                    const double g = dsp::dbToGain (smooth);
                    for (int c = 0; c < chans; ++c)
                    {
                        const double x = io.getSample (c, i);
                        io.setSample (c, i, (x * (1.0 - mix) + x * g * mix) * out);
                    }
                    history.add ((float) (smooth * mix));
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Attack", { { "attack", "Attack" }, { "focus", "Length" } } },
                    { "Sustain", { { "sustain", "Sustain" }, { "length", "Length" } } },
                    { "Output", { { "out", "Output" }, { "mix", "Mix" } } } });
                panel->setDisplay (std::make_unique<GainTrace> (history, 18.0f, "GAIN"), SectionPanel::Display::top, 130);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Drums: more snap", { { "attack", 60 }, { "focus", 6 } } },
                    { "Drums: tighter room", { { "sustain", -55 }, { "length", 220 } } },
                    { "Kick: punch, short tail", { { "attack", 45 }, { "focus", 12 }, { "sustain", -35 }, { "length", 160 } } },
                    { "Acoustic guitar: softer picking", { { "attack", -40 }, { "focus", 4 } } },
                    { "Piano: longer ring", { { "sustain", 40 }, { "length", 600 } } },
                    { "Loop: flatten", { { "attack", -50 }, { "sustain", -25 } } },
                };
            }

            GainHistory history;

        private:
            HeldPeak held;
            Follower onFast, onSlow, tailFast, tailSlow;
            double smooth = 0.0;
        };

        //==============================================================================
        // De-esser: the band above a frequency, down when it crosses a threshold
        class DeEsser : public Wide64
        {
        public:
            DeEsser() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "dyn.deesser", "De-esser", "Dynamics", "Tonkori original",
                         "Sibilance down: the band above a frequency (or the whole voice) only while it is too loud" };
                i.width = 760; i.height = 374;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("freq", "Frequency", logRange (2000.0f, 16000.0f, 6500.0f), 6500.0f, hzText, "Hz"));
                l.add (floatParam ("thr", "Threshold", { -60.0f, 0.0f, 0.1f }, -30.0f, dbText, "dB"));
                l.add (floatParam ("range", "Range", { 0.0f, 24.0f, 0.1f }, 10.0f, [] (float v, int) { return juce::String (v, 1) + " dB"; }, "dB"));
                l.add (choiceParam ("mode", "Mode", { "Split band", "Whole signal" }, 0));
                l.add (boolParam ("listen", "Listen to the band", false));
                return l;
            }

            void prepare (double rate, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                history.prepare (rate);
                resetState();
            }
            void resetState() override
            {
                for (auto& x : split) x.reset();
                held.prepare (juce::jmax (1, (int) std::lround (0.002 * sampleRate)));    // 2 ms: half a cycle at 250 Hz and above
                follower.z = 0.0; smooth = 0.0; lastFreq = -1.0;
            }

            /** Two-way Linkwitz-Riley (24 dB per octave): the bands sum back to an all-pass, flat in level. */
            struct Split
            {
                dsp::Biquad lp[2], hp[2];
                void set (double hz, double rate)
                {
                    const auto l = butterworth (false, hz, rate), h = butterworth (true, hz, rate);
                    lp[0].c = lp[1].c = l; hp[0].c = hp[1].c = h;
                }
                void reset() { for (auto* b : { &lp[0], &lp[1], &hp[0], &hp[1] }) b->reset(); }
                inline void run (double x, double& lo, double& hi) noexcept { lo = lp[1].process (lp[0].process (x)); hi = hp[1].process (hp[0].process (x)); }
            };

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                const double freq = v ("freq"), thr = v ("thr"), range = v ("range");
                const bool whole = v ("mode") > 0.5f, listen = v ("listen") > 0.5f;
                if (freq != lastFreq) { for (int c = 0; c < chans; ++c) split[(size_t) c].set (freq, sampleRate); lastFreq = freq; }
                follower.set (0.3, 60.0, sampleRate);
                const double glide = coefFor (0.5, sampleRate);
                for (int i = 0; i < n; ++i)
                {
                    double lo[maxChannels] {}, hi[maxChannels] {}, level = 1.0e-9;
                    for (int c = 0; c < chans; ++c)
                    {
                        split[(size_t) c].run (io.getSample (c, i), lo[c], hi[c]);
                        level = juce::jmax (level, std::abs (hi[c]));
                    }
                    const double levelDb = 20.0 * std::log10 (follower.run (held.push (level)) + 1.0e-12);
                    // above the threshold the band comes down six to one, with a 3 dB knee, as far as the range allows
                    const double wantDb = juce::jmax (-range, kneeGain (levelDb, thr, 6.0, 3.0));
                    smooth = wantDb + (smooth - wantDb) * glide;
                    const double g = dsp::dbToGain (smooth);
                    for (int c = 0; c < chans; ++c)
                    {
                        const double x = io.getSample (c, i);
                        io.setSample (c, i, listen ? hi[c] : (whole ? x * g : lo[c] + hi[c] * g));
                    }
                    history.add ((float) smooth);
                    reductionNow.store ((float) smooth, std::memory_order_relaxed);
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Band", { { "freq", "Frequency" }, { "listen", "Listen" } } },
                    { "Level", { { "thr", "Threshold" }, { "range", "Range" } } },
                    { "Mode", { { "mode", "#" } } } });
                panel->setDisplay (std::make_unique<GainTrace> (history, 12.0f, "REDUCTION", true), SectionPanel::Display::top, 110);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Female voice", { { "freq", 7500 }, { "thr", -30 }, { "range", 8 } } },
                    { "Male voice", { { "freq", 5500 }, { "thr", -30 }, { "range", 8 } } },
                    { "Close, bright mic: firm", { { "freq", 6500 }, { "thr", -36 }, { "range", 14 } } },
                    { "Dialogue: gentle, whole signal", { { "freq", 5000 }, { "thr", -28 }, { "range", 5 }, { "mode", 1 } } },
                    { "Cymbals: tame the top", { { "freq", 9000 }, { "thr", -24 }, { "range", 6 } } },
                };
            }

            GainHistory history;
            std::atomic<float> reductionNow { 0.0f };

        private:
            std::array<Split, maxChannels> split;
            HeldPeak held;
            Follower follower;
            double smooth = 0.0, lastFreq = -1.0;
        };
    }

    std::unique_ptr<Processor> makeTransientShaper() { return std::make_unique<TransientShaper>(); }
    std::unique_ptr<Processor> makeDeEsser()         { return std::make_unique<DeEsser>(); }
    Info transientShaperInfo()                       { return TransientShaper::info(); }
    Info deEsserInfo()                               { return DeEsser::info(); }
}
