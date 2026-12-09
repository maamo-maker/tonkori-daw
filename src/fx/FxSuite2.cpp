#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"
#include "dsp/DynamicsDsp.h"

/*  The suite, second part (builds 43 and 44), in 64-bit float: Transient Shaper, De-esser, Dynamic EQ.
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
                // (its output level is the Out gain every Tonkori processor has in its header: a parameter of its own with the
                // same id, as builds 43 to 45 had, drove that one too, and the gain was applied twice)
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
                        io.setSample (c, i, x * (1.0 - mix) + x * g * mix);
                    }
                    history.add ((float) (smooth * mix));
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                    { "Attack", { { "attack", "Attack" }, { "focus", "Length" } } },
                    { "Sustain", { { "sustain", "Sustain" }, { "length", "Length" } } },
                    { "Mix", { { "mix", "Mix" } } } });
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

        //==============================================================================
        // Dynamic EQ: four bands, each a fixed boost or cut, and a part that moves with the band's own level
        class DynamicEq : public Wide64
        {
        public:
            static constexpr int numBands = 4;

            DynamicEq() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "eq.dynamic", "Dynamic EQ", "EQ", "Tonkori original",
                         "Four bands, each with a fixed gain and a part that moves only while its band is over a threshold" };
                i.width = 960; i.height = 640;
                return i;
            }

            static juce::String id (const char* stem, int b) { return juce::String (stem) + juce::String (b + 1); }

            static Layout layout()
            {
                Layout l;
                const float freqs[numBands] { 120.0f, 800.0f, 3000.0f, 8000.0f };
                const int types[numBands] { 1, 0, 0, 2 };
                for (int b = 0; b < numBands; ++b)
                {
                    const juce::String n = "Band " + juce::String (b + 1) + " ";
                    l.add (boolParam (id ("on", b), n + "on", true));
                    l.add (choiceParam (id ("type", b), n + "shape", { "Bell", "Low shelf", "High shelf" }, types[b]));
                    l.add (floatParam (id ("f", b), n + "frequency", logRange (20.0f, 20000.0f, 1000.0f), freqs[b], hzText, "Hz"));
                    l.add (floatParam (id ("q", b), n + "Q", logRange (0.3f, 10.0f, 1.0f), 1.0f, [] (float v, int) { return juce::String (v, 2); }));
                    l.add (floatParam (id ("g", b), n + "gain", { -18.0f, 18.0f, 0.01f }, 0.0f, dbText, "dB"));
                    l.add (floatParam (id ("t", b), n + "threshold", { -60.0f, 0.0f, 0.1f }, -30.0f, dbText, "dB"));
                    l.add (floatParam (id ("d", b), n + "dynamic", { -18.0f, 18.0f, 0.01f }, 0.0f, dbText, "dB"));
                }
                l.add (floatParam ("attack", "Attack", logRange (0.5f, 100.0f, 5.0f), 5.0f, msText, "ms"));
                l.add (floatParam ("release", "Release", logRange (10.0f, 1000.0f, 120.0f), 120.0f, msText, "ms"));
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
                for (auto& b : bands)
                {
                    for (auto& f : b.fixed) f.reset();
                    for (auto& f : b.side) f.reset();
                    for (auto& f : b.shelf) { f.reset(); f.c = {}; }
                    b.follower.z = 0.0; b.dynDb = 0.0; b.designedDb = 0.0; b.sinceDesign = 0; b.key = {};
                    b.shown.store (0.0f);
                }
            }

            /** The filter the moving part acts through: a band-pass at the bell's frequency (0 dB at its centre),
                or a low- or high-pass for the shelves. 1 + (G - 1) x it is a bell (or shelf) of gain G. */
            static dsp::Coeffs sideFilter (int type, double hz, double q, double rate)
            {
                const double w = 2.0 * dsp::pi * juce::jlimit (10.0, rate * 0.45, hz) / rate, cs = std::cos (w), sn = std::sin (w);
                const double alpha = sn / (2.0 * (type == 0 ? q : 0.7071067811865476)), a0 = 1.0 + alpha;
                dsp::Coeffs c;
                if (type == 0)      { c.b0 = alpha / a0; c.b1 = 0.0; c.b2 = -alpha / a0; }
                else if (type == 1) { c.b0 = (1.0 - cs) * 0.5 / a0; c.b1 = (1.0 - cs) / a0; c.b2 = c.b0; }
                else                { c.b0 = (1.0 + cs) * 0.5 / a0; c.b1 = -(1.0 + cs) / a0; c.b2 = c.b0; }
                c.a1 = -2.0 * cs / a0; c.a2 = (1.0 - alpha) / a0;
                return c;
            }

            /** A shelf (RBJ, slope 1) for the moving part of a shelving band: cheap enough to redesign as the gain moves. */
            static dsp::Coeffs movingShelf (bool low, double hz, double gainDb, double rate)
            {
                const double A = std::pow (10.0, gainDb / 40.0), w = 2.0 * dsp::pi * juce::jlimit (10.0, rate * 0.45, hz) / rate;
                const double cs = std::cos (w), alpha = std::sin (w) * 0.5 * std::sqrt (2.0), ra = 2.0 * std::sqrt (A) * alpha;
                double b0, b1, b2, a0, a1, a2;
                if (low)
                {
                    b0 = A * ((A + 1) - (A - 1) * cs + ra); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - ra);
                    a0 = (A + 1) + (A - 1) * cs + ra;       a1 = -2 * ((A - 1) + (A + 1) * cs);    a2 = (A + 1) + (A - 1) * cs - ra;
                }
                else
                {
                    b0 = A * ((A + 1) + (A - 1) * cs + ra); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - ra);
                    a0 = (A + 1) - (A - 1) * cs + ra;       a1 = 2 * ((A - 1) - (A + 1) * cs);      a2 = (A + 1) - (A - 1) * cs - ra;
                }
                dsp::Coeffs c;
                c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0; c.a1 = a1 / a0; c.a2 = a2 / a0;
                return c;
            }

            static std::complex<double> at (const dsp::Coeffs& c, double hz, double rate)
            {
                const double w = 2.0 * dsp::pi * hz / rate;
                const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
                return (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
            }

            /** The whole response (dB) at a frequency, with each band's moving part where it is now. */
            double responseDb (double hz) const
            {
                std::complex<double> h (1.0, 0.0);
                for (int b = 0; b < numBands; ++b)
                {
                    if (raw (id ("on", b).toRawUTF8()) < 0.5f) continue;
                    const int type = (int) raw (id ("type", b).toRawUTF8());
                    const double f = raw (id ("f", b).toRawUTF8()), q = raw (id ("q", b).toRawUTF8()), g0 = raw (id ("g", b).toRawUTF8());
                    const double g = std::abs (g0) < 0.005 ? 0.0 : g0;
                    if (g != 0.0) h *= at (dsp::design (shapeOf (type), f, q, g, sampleRate), hz, sampleRate);
                    const double moving = bands[(size_t) b].shown.load();
                    if (moving != 0.0)
                        h *= type == 0 ? 1.0 + (dsp::dbToGain (moving) - 1.0) * at (sideFilter (type, f, q, sampleRate), hz, sampleRate)
                                       : at (movingShelf (type == 1, f, moving, sampleRate), hz, sampleRate);
                }
                return dsp::gainToDb (std::abs (h));
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                const double att = coefFor (v ("attack"), sampleRate), rel = coefFor (v ("release"), sampleRate), glide = coefFor (1.0, sampleRate);
                for (int b = 0; b < numBands; ++b)
                {
                    auto& band = bands[(size_t) b];
                    const bool on = v (id ("on", b).toRawUTF8()) > 0.5f;
                    const int type = (int) v (id ("type", b).toRawUTF8());
                    // a knob at 0 dB can read a hair off it (the parameter's 0.01 steps, rounded differently on Apple
                    // Silicon): anything under half a step is 0, so a band at rest is not there at all
                    auto snap = [] (double x) { return std::abs (x) < 0.005 ? 0.0 : x; };
                    const double f = v (id ("f", b).toRawUTF8()), q = v (id ("q", b).toRawUTF8()), g = snap (v (id ("g", b).toRawUTF8()));
                    const double thr = v (id ("t", b).toRawUTF8()), range = snap (v (id ("d", b).toRawUTF8()));
                    const Key key { on, type, f, q, g };
                    if (! (key == band.key))
                    {
                        // the lowest tone the detector hears: a low shelf hears everything under it, down to 20 Hz
                        const double lowest = type == 1 ? 20.0 : juce::jmax (20.0, f * 0.5);
                        band.held.prepare (juce::jlimit (8, (int) (0.05 * sampleRate), (int) std::ceil (sampleRate / lowest)));
                        const auto fixed = dsp::design (shapeOf (type), f, q, g, sampleRate);
                        const auto side = sideFilter (type, f, q, sampleRate);
                        for (int c = 0; c < maxChannels; ++c) { band.fixed[(size_t) c].c = fixed; band.side[(size_t) c].c = side; }
                        band.key = key;
                    }
                    if (! on) { band.shown.store (0.0f); continue; }
                    const bool moving = range != 0.0 || band.dynDb != 0.0;
                    if (g == 0.0 && ! moving) { band.shown.store (0.0f); continue; }     // at rest a band is not there at all
                    band.follower.att = att; band.follower.rel = rel;
                    for (int i = 0; i < n; ++i)
                    {
                        double sideOut[maxChannels] {}, level = 1.0e-9;
                        for (int c = 0; c < chans; ++c)
                        {
                            double x = io.getSample (c, i);
                            if (g != 0.0) x = band.fixed[(size_t) c].process (x);
                            io.setSample (c, i, x);
                            if (moving) { sideOut[c] = band.side[(size_t) c].process (x); level = juce::jmax (level, std::abs (sideOut[c])); }
                        }
                        if (! moving) continue;
                        // over the threshold the band moves three quarters of a dB per dB, as far as its range
                        // a band's level holds for one cycle of its frequency: a steady tone reads steady, so the gain
                        // does not ripple at the tone's own frequency (which would be distortion)
                        const double levelDb = 20.0 * std::log10 (band.follower.run (band.held.push (level)) + 1.0e-12);
                        const double over = juce::jmax (0.0, levelDb - thr) * 0.75;
                        const double want = range >= 0.0 ? juce::jmin (range, over) : -juce::jmin (-range, over);
                        band.dynDb = want + (band.dynDb - want) * glide;
                        if (std::abs (band.dynDb) < 1.0e-9 && range == 0.0) band.dynDb = 0.0;
                        if (type == 0)
                        {
                            // a bell: the band's own content added back at G - 1 is a bell of gain G, never past it
                            const double k = dsp::dbToGain (band.dynDb) - 1.0;
                            for (int c = 0; c < chans; ++c) io.setSample (c, i, io.getSample (c, i) + k * sideOut[c]);
                        }
                        else
                        {
                            // a shelf: a second shelf, redesigned every 16 samples (or sooner when it moves more than 0.05 dB)
                            if (++band.sinceDesign >= 16 || std::abs (band.dynDb - band.designedDb) > 0.05)
                            {
                                const auto c2 = movingShelf (type == 1, f, band.dynDb, sampleRate);
                                for (int c = 0; c < chans; ++c) band.shelf[(size_t) c].c = c2;
                                band.designedDb = band.dynDb; band.sinceDesign = 0;
                            }
                            if (band.designedDb != 0.0)
                                for (int c = 0; c < chans; ++c) io.setSample (c, i, band.shelf[(size_t) c].process (io.getSample (c, i)));
                        }
                    }
                    band.shown.store ((float) band.dynDb);
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                std::vector<SectionPanel::Spec> specs;
                for (int b = 0; b < numBands; ++b)
                    specs.push_back ({ "Band " + juce::String (b + 1), { { idPtr ("type", b), "#" }, { idPtr ("on", b), "On" }, { idPtr ("f", b), "Freq" }, { idPtr ("q", b), "Q" },
                                                                         { idPtr ("g", b), "Gain" }, { idPtr ("t", b), "Threshold" }, { idPtr ("d", b), "Dynamic" } } });
                specs.push_back ({ "Time", { { "attack", "Attack" }, { "release", "Release" } } });
                auto panel = std::make_unique<SectionPanel> (*this, specs, std::vector<int> { 2, 2, 1 });
                panel->setDisplay (std::make_unique<ResponseView> ([this] (double hz) { return responseDb (hz); }, 18.0f), SectionPanel::Display::top, 130);
                return panel;
            }

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Vocal: harsh 3 kHz only when it shouts", { { "f3", 3200 }, { "q3", 2.0f }, { "t3", -32 }, { "d3", -6 } } },
                    { "Bass: boom down on the loud notes", { { "type1", 0 }, { "f1", 90 }, { "q1", 1.4f }, { "t1", -24 }, { "d1", -6 } } },
                    { "Mix: air that follows the cymbals", { { "f4", 10000 }, { "t4", -40 }, { "d4", 3 } } },
                    { "Acoustic guitar: body, not boom", { { "type1", 0 }, { "f1", 180 }, { "q1", 1.2f }, { "t1", -28 }, { "d1", -5 }, { "g3", 1.5f } } },
                    { "Master: tame 200 Hz build-ups", { { "type1", 0 }, { "f1", 220 }, { "q1", 1.0f }, { "t1", -22 }, { "d1", -3 } } },
                };
            }

            struct Key
            {
                bool on = false; int type = -1; double f = 0, q = 0, g = 0;
                bool operator== (const Key& o) const { return on == o.on && type == o.type && f == o.f && q == o.q && g == o.g; }
            };

        private:
            struct Band
            {
                std::array<dsp::Biquad, maxChannels> fixed, side, shelf;
                HeldPeak held;
                Follower follower;
                double dynDb = 0.0, designedDb = 0.0;
                int sinceDesign = 0;
                Key key;
                std::atomic<float> shown { 0.0f };
            };
            std::array<Band, numBands> bands;

            static dsp::Shape shapeOf (int type) { return type == 1 ? dsp::Shape::lowShelf : (type == 2 ? dsp::Shape::highShelf : dsp::Shape::bell); }

            /** Stable pointers to the band parameter ids, for the panel (which takes const char*). */
            static const char* idPtr (const char* stem, int b)
            {
                static std::map<juce::String, std::string> keep;
                auto& sv = keep[id (stem, b)];
                if (sv.empty()) sv = id (stem, b).toStdString();
                return sv.c_str();
            }
        };
    }

    std::unique_ptr<Processor> makeTransientShaper() { return std::make_unique<TransientShaper>(); }
    std::unique_ptr<Processor> makeDeEsser()         { return std::make_unique<DeEsser>(); }
    Info transientShaperInfo()                       { return TransientShaper::info(); }
    Info deEsserInfo()                               { return DeEsser::info(); }
    std::unique_ptr<Processor> makeDynamicEq()       { return std::make_unique<DynamicEq>(); }
    Info dynamicEqInfo()                             { return DynamicEq::info(); }
}
