#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"
#include "../engine/Loudness.h"

/*  Build 40: Compressor (transparent; key input, look-ahead, automatic make-up, parallel mix),
    Limiter (true-peak, look-ahead, with a loudness read-out) and Echo (free or tempo time,
    ping-pong, filters in the repeats, digital or tape character). All three render in 64-bit
    float; a 32-bit host block is widened and narrowed at their edges. */

namespace tonkori::fx
{
    namespace
    {
        inline juce::String noteText (int i)
        {
            static const char* n[] { "1/32", "1/16 T", "1/16", "1/16 D", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1 bar" };
            return n[juce::jlimit (0, 11, i)];
        }
        inline double noteBeatsFor (int i)
        {
            static const double b[] { 1.0 / 8, 1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2, 3.0 / 4, 2.0 / 3, 1.0, 1.5, 2.0, 4.0 };
            return b[juce::jlimit (0, 11, i)];
        }
        double bpmOf (juce::AudioProcessor& p)
        {
            if (auto* ph = p.getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto bpm = pos->getBpm()) return *bpm;
            return 120.0;
        }

        //==============================================================================
        // Compressor
        class Compressor : public Processor
        {
        public:
            Compressor() : Processor (info(), layout())
            {
                for (auto id : { "thr", "ratio", "knee", "attack", "release", "autoRel", "look", "det", "link", "keyHp", "keyExt", "keyListen", "makeup", "autoMakeup", "mix" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "dyn.compressor", "Compressor", "Dynamics", "Tonkori original", "Transparent compressor: key input, look-ahead, automatic make-up, parallel mix" };
                i.sidechain = true;
                i.width = 880; i.height = 456;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("thr", "Threshold", { -60.0f, 0.0f, 0.1f }, -18.0f, dbText, "dB"));
                l.add (floatParam ("ratio", "Ratio", logRange (1.0f, 20.0f, 4.0f), 3.0f, ratioText));
                l.add (floatParam ("knee", "Knee", { 0.0f, 24.0f, 0.1f }, 6.0f, dbText, "dB"));
                l.add (floatParam ("attack", "Attack", logRange (0.05f, 250.0f, 10.0f), 10.0f, msText, "ms"));
                l.add (floatParam ("release", "Release", logRange (5.0f, 2500.0f, 150.0f), 120.0f, msText, "ms"));
                l.add (boolParam ("autoRel", "Auto release", false));
                l.add (floatParam ("look", "Look-ahead", { 0.0f, 20.0f, 0.1f }, 0.0f, msText, "ms"));
                l.add (choiceParam ("det", "Detector", { "RMS", "Peak" }, 0));
                l.add (floatParam ("link", "Stereo link", { 0.0f, 100.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("keyHp", "Key high-pass", logRange (20.0f, 500.0f, 100.0f), 20.0f, hzText, "Hz"));
                l.add (boolParam ("keyExt", "External key", false));
                l.add (boolParam ("keyListen", "Listen to key", false));
                l.add (floatParam ("makeup", "Make-up", { -12.0f, 24.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (boolParam ("autoMakeup", "Auto make-up", true));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 2, maxBlock);
                delay.prepare (numCh, (int) (0.021 * r) + 8);
                resetState();
            }

            void resetState() override
            {
                delay.clear();
                for (auto& f : keyFilter) f.reset();
                ms.fill (0.0);
                for (auto& e : env) e.reset();
            }

            bool processesInDouble() const override { return true; }
            int currentLatency() const override { return juce::roundToInt (p.at ("look")->load() * 0.001 * sampleRate); }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override
            {
                widen.run (io, key, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>* k) { render (d, k); });
            }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override { render (io, key); }

            /** The automatic make-up: half of what a full-scale signal would lose. */
            static double autoMakeupDb (double thr, double ratio, double knee) { return -0.5 * kneeGain (0.0, thr, ratio, knee); }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double thr = p.at ("thr")->load(), ratio = p.at ("ratio")->load(), knee = p.at ("knee")->load();
                const double attC = dsp::coefFor (p.at ("attack")->load(), sampleRate);
                const double relMs = p.at ("release")->load();
                // automatic: the set release after a lone peak, five times as long after level that has lasted
                const double relC = dsp::coefFor (relMs, sampleRate), slowC = dsp::coefFor (relMs * 5.0, sampleRate), chargeC = dsp::coefFor (400.0, sampleRate);
                const bool autoRel = p.at ("autoRel")->load() > 0.5f, peak = p.at ("det")->load() > 0.5f;
                const double link = p.at ("link")->load() * 0.01, mix = p.at ("mix")->load() * 0.01;
                const double hpA = OnePole::coef (p.at ("keyHp")->load(), sampleRate);
                const bool hpOn = p.at ("keyHp")->load() > 20.5f;
                const bool ext = p.at ("keyExt")->load() > 0.5f && key != nullptr && key->getNumChannels() > 0;
                const bool listen = p.at ("keyListen")->load() > 0.5f;
                const double makeup = dsp::dbToGain (p.at ("makeup")->load() + (p.at ("autoMakeup")->load() > 0.5f ? autoMakeupDb (thr, ratio, knee) : 0.0));
                const int look = juce::jmin (currentLatency(), delay.size - 2);
                const double msC = dsp::coefFor (8.0, sampleRate);
                float inPk = 0, outPk = 0, grMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    // the key: the input, or the sidechain; high-passed; read as peak or RMS, in dB
                    double level[maxChannels], linked = -200.0, keyOut[maxChannels];
                    for (int c = 0; c < ch; ++c)
                    {
                        double k = ext ? key->getReadPointer (juce::jmin (c, key->getNumChannels() - 1))[i] : io.getReadPointer (c)[i];
                        if (hpOn) k = keyFilter[(size_t) c].hp (k, hpA);
                        keyOut[c] = k;
                        if (peak) level[c] = dsp::gainToDb (std::abs (k));
                        else
                        {
                            ms[(size_t) c] = k * k + (ms[(size_t) c] - k * k) * msC;
                            level[c] = 10.0 * std::log10 (juce::jmax (1e-30, ms[(size_t) c])) + 3.0103;      // a sine's RMS reads as its peak
                        }
                        linked = juce::jmax (linked, level[c]);
                    }
                    double deepest = 0.0;
                    for (int c = 0; c < ch; ++c)
                    {
                        const double lv = level[c] + (linked - level[c]) * link;
                        gr[(size_t) c] = env[(size_t) c].run (kneeGain (lv, thr, ratio, knee), attC, relC, autoRel, slowC, chargeC);
                        deepest = juce::jmin (deepest, gr[(size_t) c]);
                    }

                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        const double x = d[i];
                        inPk = juce::jmax (inPk, (float) std::abs (x));
                        delay.write (c, x);
                        const double dry = look > 0 ? delay.tap (c, look) : x;
                        const double wet = dry * dsp::dbToGain (gr[(size_t) c]) * makeup;
                        const double y = listen ? keyOut[c] : dry + (wet - dry) * mix;
                        d[i] = y;
                        outPk = juce::jmax (outPk, (float) std::abs (y));
                    }
                    delay.advance();
                    grMin = juce::jmin (grMin, (float) deepest);
                }
                meters.publish ((float) dsp::gainToDb (inPk), (float) dsp::gainToDb (outPk), grMin, 0.0f, 0.0f);
                lastIn = (float) dsp::gainToDb (inPk);
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Vocal: even and clear", { { "thr", -22 }, { "ratio", 3 }, { "knee", 10 }, { "attack", 8 }, { "release", 140 }, { "autoRel", 1 }, { "keyHp", 90 } } },
                    { "Bass: steady", { { "thr", -20 }, { "ratio", 4 }, { "knee", 6 }, { "attack", 25 }, { "release", 180 }, { "det", 0 } } },
                    { "Drum bus: parallel", { { "thr", -30 }, { "ratio", 8 }, { "knee", 4 }, { "attack", 3 }, { "release", 90 }, { "mix", 40 }, { "keyHp", 120 } } },
                    { "Mix bus: 2 dB of glue", { { "thr", -16 }, { "ratio", 1.8f }, { "knee", 12 }, { "attack", 30 }, { "release", 250 }, { "autoRel", 1 }, { "keyHp", 60 } } },
                    { "Peaks only, with look-ahead", { { "thr", -10 }, { "ratio", 10 }, { "knee", 2 }, { "attack", 0.5f }, { "release", 60 }, { "look", 2 }, { "det", 1 }, { "autoMakeup", 0 } } },
                    { "Ducking from the key", { { "thr", -30 }, { "ratio", 6 }, { "attack", 15 }, { "release", 300 }, { "keyExt", 1 }, { "autoMakeup", 0 } } },
                };
            }

            std::map<juce::String, std::atomic<float>*> p;
            DynMeters meters;
            std::atomic<float> lastIn { -120.0f };

        private:
            int numCh = 2;
            Widen widen;
            Ring delay;
            std::array<OnePole, maxChannels> keyFilter;
            std::array<double, maxChannels> ms {}, gr {};
            std::array<Recovery, maxChannels> env;
        };

        std::unique_ptr<juce::Component> Compressor::createPanel()
        {
            auto panel = std::make_unique<SectionPanel> (*this, std::vector<SectionPanel::Spec> {
                { "Level", { { "thr", "Threshold" }, { "ratio", "Ratio" }, { "knee", "Knee" }, { "makeup", "Make-up" }, { "autoMakeup", "Auto" } } },
                { "Time", { { "attack", "Attack" }, { "release", "Release" }, { "autoRel", "Auto" }, { "look", "Look-ahead" }, { "det", "#" } } },
                { "Key and mix", { { "keyHp", "Key HP" }, { "keyExt", "Ext key" }, { "keyListen", "Listen" }, { "link", "Link" }, { "mix", "Mix" } } } }, std::vector<int> { 1, 1, 1 }, &meters);
            // the curve, with the level on it as it plays
            panel->setDisplay (std::make_unique<TransferView> (
                                   [this] (double in) { return in + kneeGain (in, raw ("thr"), raw ("ratio"), raw ("knee")) + (raw ("autoMakeup") > 0.5f ? autoMakeupDb (raw ("thr"), raw ("ratio"), raw ("knee")) : 0.0) + raw ("makeup"); },
                                   [this, pp = panel.get()] { return std::pair<float, float> { lastIn.load(), lastIn.load() + pp->reduction() }; }),
                               SectionPanel::Display::right, 210, 1.0f);
            return panel;
        }

        //==============================================================================
        // Limiter
        class Limiter : public Processor
        {
        public:
            Limiter() : Processor (info(), layout())
            {
                for (auto id : { "gain", "ceiling", "look", "release", "tp" }) p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "dyn.limiter", "Limiter", "Dynamics", "Tonkori original", "True-peak limiter with look-ahead; no overshoot between samples; loudness of what leaves it" };
                i.width = 760; i.height = 246;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("gain", "Gain", { 0.0f, 24.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("ceiling", "Ceiling", { -12.0f, 0.0f, 0.1f }, -1.0f, dbText, "dBTP"));
                l.add (floatParam ("look", "Look-ahead", { 1.0f, 10.0f, 0.1f }, 5.0f, msText, "ms"));
                l.add (floatParam ("release", "Release", logRange (10.0f, 1000.0f, 150.0f), 200.0f, msText, "ms"));
                l.add (boolParam ("tp", "True peak", true));
                return l;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                maxLook = (int) (0.0105 * r) + 2;
                delay.prepare (numCh, maxLook + TruePeak::delay() + 8);
                tp.prepare (numCh, r);
                avg.assign ((size_t) maxLook, 1.0);
                loud.prepare (r, juce::jmin (numCh, tonkori::loudness::LoudnessCore::maxChannels));
                scratch.setSize (juce::jmax (1, numCh), juce::jmax (16, maxBlock));
                configure();
                resetState();
            }

            void resetState() override
            {
                delay.clear();
                tp.prepare (numCh, sampleRate);
                std::fill (avg.begin(), avg.end(), 1.0);
                avgSum = (double) L; avgPos = 0; env = 1.0; grAvg = 0.0;
                smin.prepare (L + 1);
            }

            bool processesInDouble() const override { return true; }
            int lookSamples() const { return juce::jlimit (1, juce::jmax (1, maxLook), juce::roundToInt (p.at ("look")->load() * 0.001 * sampleRate)); }
            int currentLatency() const override { return lookSamples() + (p.at ("tp")->load() > 0.5f ? TruePeak::delay() : 0); }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                widen.run (io, nullptr, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) { render (d); });
            }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }

            /** The gain for each sample is what keeps its true peak under the ceiling. The least of
                those over the look-ahead, averaged over the same length, has reached every peak's
                need by the time that peak leaves the delay: nothing overshoots, by construction.
                The release follows that curve upward and never goes above it. */
            void render (juce::AudioBuffer<double>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (lookSamples() != L || (p.at ("tp")->load() > 0.5f) != truePeak) { configure(); resetState(); }
                const double drive = dsp::dbToGain (p.at ("gain")->load());
                // the signal between samples is read at a few points; a little is kept back for what lies between those
                const double ceiling = dsp::dbToGain (p.at ("ceiling")->load() - (truePeak ? truePeakMarginDb : 0.0));
                const double relMs = p.at ("release")->load();
                const double velC = dsp::coefFor (200.0, sampleRate);
                const int total = L + (truePeak ? TruePeak::delay() : 0);
                float inPk = 0, outPk = 0, grMin = 0;

                for (int i = 0; i < n; ++i)
                {
                    double peak = 0;
                    for (int c = 0; c < ch; ++c)
                    {
                        const double x = io.getReadPointer (c)[i] * drive;
                        inPk = juce::jmax (inPk, (float) std::abs (x));
                        delay.write (c, x);
                        peak = juce::jmax (peak, truePeak ? tp.push (c, x, quietFloor) : std::abs (x));
                    }
                    if (truePeak) tp.advance();
                    const double need = peak > ceiling ? ceiling / peak : 1.0;
                    const double least = smin.push (need);
                    avgSum += least - avg[(size_t) avgPos];
                    avg[(size_t) avgPos] = least;
                    avgPos = (avgPos + 1) % L;
                    const double smooth = juce::jmin (1.0, avgSum / (double) L);

                    // release: quick after a lone peak, slower while the limiting is sustained
                    const double grDb = -dsp::gainToDb (smooth);
                    grAvg = grDb + (grAvg - grDb) * velC;
                    const double rel = relMs * (0.15 + 0.85 * juce::jlimit (0.0, 1.0, grAvg / 4.0));
                    if (smooth < env) env = smooth;
                    else env = smooth + (env - smooth) * dsp::coefFor (juce::jmax (1.0, rel), sampleRate);

                    for (int c = 0; c < ch; ++c)
                    {
                        const double y = delay.tap (c, total) * env;
                        io.getWritePointer (c)[i] = y;
                        outPk = juce::jmax (outPk, (float) std::abs (y));
                    }
                    delay.advance();
                    grMin = juce::jmin (grMin, (float) dsp::gainToDb (env));
                }
                meters.publish ((float) dsp::gainToDb (inPk), (float) dsp::gainToDb (outPk), grMin, 0.0f, 0.0f);

                // the loudness of what leaves (read by the panel)
                const int lch = juce::jmin (ch, scratch.getNumChannels(), (int) tonkori::loudness::LoudnessCore::maxChannels);
                if (n <= scratch.getNumSamples())
                {
                    for (int c = 0; c < lch; ++c)
                    {
                        const double* s = io.getReadPointer (c);
                        float* d = scratch.getWritePointer (c);
                        for (int i = 0; i < n; ++i) d[i] = (float) s[i];
                    }
                    loud.process (scratch.getArrayOfReadPointers(), lch, n, [this] (double msq, float peak)
                    {
                        const int w = written.load (std::memory_order_relaxed);
                        blocks[(size_t) (w % (int) blocks.size())] = { msq, peak };
                        written.store (w + 1, std::memory_order_release);
                    });
                }
            }

            /** For the panel (message thread): feeds the statistics with the sub-blocks measured since last time. */
            void drainLoudness()
            {
                const int w = written.load (std::memory_order_acquire);
                if (resetAsked.exchange (false)) { stats.reset(); read = w; }
                if (w - read > (int) blocks.size()) read = w - (int) blocks.size();
                for (; read < w; ++read) { const auto& b = blocks[(size_t) (read % (int) blocks.size())]; stats.addSubBlock (b.ms, b.tp); }
            }
            void resetLoudness() { resetAsked = true; }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Streaming master: -1 dBTP", { { "ceiling", -1.0f }, { "look", 5 }, { "release", 200 }, { "tp", 1 } } },
                    { "CD master: -0.3 dBTP", { { "ceiling", -0.3f }, { "look", 4 }, { "release", 150 }, { "tp", 1 } } },
                    { "Broadcast: -2 dBTP", { { "ceiling", -2.0f }, { "look", 6 }, { "release", 300 }, { "tp", 1 } } },
                    { "Safety on a bus", { { "ceiling", -0.5f }, { "look", 2 }, { "release", 80 }, { "tp", 0 } } },
                    { "Loud: 6 dB in", { { "gain", 6 }, { "ceiling", -1.0f }, { "look", 5 }, { "release", 250 }, { "tp", 1 } } },
                };
            }

            static constexpr double truePeakMarginDb = 0.1;
            static constexpr double quietFloor = 0.24;       // under the lowest ceiling (-12 dBTP, less the margin): nothing that quiet needs the detector

            std::map<juce::String, std::atomic<float>*> p;
            DynMeters meters;
            tonkori::loudness::LoudnessStats stats;        // message thread only

        private:
            struct Block { double ms; float tp; };
            int numCh = 2, maxLook = 512, L = 240, avgPos = 0, read = 0;
            bool truePeak = true;
            Widen widen;
            Ring delay;
            TruePeak tp;
            dsp::SlidingMin smin;
            std::vector<double> avg;
            double avgSum = 0, env = 1.0, grAvg = 0.0;
            tonkori::loudness::LoudnessCore loud;
            juce::AudioBuffer<float> scratch;
            std::array<Block, 64> blocks {};
            std::atomic<int> written { 0 };
            std::atomic<bool> resetAsked { false };

            void configure()
            {
                L = lookSamples();
                truePeak = p.at ("tp")->load() > 0.5f;
            }
        };

        class LimiterPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit LimiterPanel (Limiter& l)
                : lim (l), controls ("Limiter"), loudness ("Loudness out"),
                  bars ([this] { snap = lim.meters.take(); return snap.in; }, [this] { return snap.gr; }, [this] { return snap.out; })
            {
                addAndMakeVisible (controls); addAndMakeVisible (loudness); addAndMakeVisible (bars);
                for (auto& [id, label] : std::vector<std::pair<const char*, const char*>> { { "gain", "Gain" }, { "ceiling", "Ceiling" }, { "look", "Look-ahead" }, { "release", "Release" } })
                { auto* k = knobs.add (new Knob (l, id, label)); addAndMakeVisible (k); group.push_back (k); }
                tp = std::make_unique<Toggle> (l, "tp", "True peak");
                addAndMakeVisible (*tp);
                group.push_back (tp.get());
                readout.setFont (mono (13.0f));
                readout.setColour (juce::Label::textColourId, col::text);
                readout.setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (readout);
                reset.setButtonText ("Reset");
                reset.onClick = [this] { lim.resetLoudness(); };
                addAndMakeVisible (reset);
                timerCallback();
                startTimerHz (8);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                bars.setBounds (r.removeFromRight (96));
                r.removeFromRight (8);
                auto right = r.removeFromRight (210);
                r.removeFromRight (8);
                layoutSection (controls, r, group);
                loudness.setBounds (right);
                auto c = loudness.contentInParent();
                reset.setBounds (c.removeFromBottom (22).removeFromRight (64));
                readout.setBounds (c);
            }

        private:
            Limiter& lim;
            Section controls, loudness;
            DynMeters::Snapshot snap { -120, -120, 0, 0, -120, 0 };
            DynBars bars;
            juce::OwnedArray<Knob> knobs;
            std::unique_ptr<Toggle> tp;
            std::vector<juce::Component*> group;
            juce::Label readout;
            juce::TextButton reset;

            void timerCallback() override
            {
                lim.drainLoudness();
                auto f = [] (double v) { return std::isfinite (v) && v > -70.0 ? juce::String (v, 1) : juce::String ("--"); };
                const auto& s = lim.stats;
                readout.setText ("Integrated  " + f (s.integrated()) + " LUFS\n"
                                 "Short-term  " + f (s.shortTerm()) + " LUFS\n"
                                 "Momentary   " + f (s.momentary()) + " LUFS\n"
                                 "Range       " + juce::String (s.loudnessRange(), 1) + " LU\n"
                                 "True peak   " + f (s.truePeakDb()) + " dBTP", juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> Limiter::createPanel() { return std::make_unique<LimiterPanel> (*this); }

        //==============================================================================
        // Echo
        class Echo : public Processor
        {
        public:
            Echo() : Processor (info(), layout())
            {
                for (auto id : { "time", "sync", "note", "fb", "ping", "lowCut", "highCut", "char", "drive", "flutter", "mix" }) p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "fx.echo", "Echo", "Delay & Echo", "Tonkori original", "Echo in time or to the tempo; ping-pong; filters in the repeats; digital or tape" };
                i.width = 820; i.height = 236;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("time", "Time", logRange (1.0f, 2000.0f, 250.0f), 350.0f, msText, "ms"));
                l.add (boolParam ("sync", "Tempo sync", false));
                l.add (choiceParam ("note", "Note", [] { juce::StringArray s; for (int i = 0; i < 12; ++i) s.add (noteText (i)); return s; }(), 8));
                l.add (floatParam ("fb", "Feedback", { 0.0f, 95.0f, 0.1f }, 35.0f, pctText, "%"));
                l.add (boolParam ("ping", "Ping-pong", false));
                l.add (floatParam ("lowCut", "Low cut", logRange (20.0f, 1000.0f, 150.0f), 120.0f, hzText, "Hz"));
                l.add (floatParam ("highCut", "High cut", logRange (1000.0f, 20000.0f, 5000.0f), 6000.0f, hzText, "Hz"));
                l.add (choiceParam ("char", "Character", { "Digital", "Tape" }, 0));
                l.add (floatParam ("drive", "Drive", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("flutter", "Wow and flutter", { 0.0f, 100.0f, 0.1f }, 25.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                line.prepare (juce::jmax (2, numCh), (int) (2.2 * r) + 16);
                resetState();
            }

            void resetState() override
            {
                line.clear();
                for (auto& f : lows) f.reset();
                for (auto& f : highs) f.reset();
                for (auto& f : heads) f.reset();
                cur = -1.0; wow = flut = 0.0;
            }

            bool processesInDouble() const override { return true; }
            double getTailLengthSeconds() const override
            {
                const double fb = juce::jlimit (0.0, 0.95, (double) p.at ("fb")->load() * 0.01);
                const double repeats = fb > 0.001 ? std::log (0.001) / std::log (fb) : 1.0;       // to -60 dB
                return juce::jmin (60.0, timeMs() * 0.001 * (repeats + 1.0));
            }

            double timeMs() const
            {
                if (p.at ("sync")->load() > 0.5f) return juce::jlimit (1.0, 2000.0, 60000.0 / bpmOf (const_cast<Echo&> (*this)) * noteBeatsFor ((int) p.at ("note")->load()));
                return p.at ("time")->load();
            }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                widen.run (io, nullptr, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) { render (d); });
            }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }

            void render (juce::AudioBuffer<double>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const bool tape = p.at ("char")->load() > 0.5f;
                const bool ping = p.at ("ping")->load() > 0.5f && ch >= 2;
                const double fb = p.at ("fb")->load() * 0.01, mix = p.at ("mix")->load() * 0.01;
                const double target = juce::jlimit (1.0, (double) line.size - 8.0, timeMs() * 0.001 * sampleRate);
                if (cur < 0) cur = target;
                // tape: the time glides as a tape's speed would (the pitch bends); digital: a quick glide without zipper
                const double glide = 1.0 - std::exp (-1.0 / ((tape ? 0.25 : 0.03) * sampleRate));
                const double lowA = OnePole::coef (p.at ("lowCut")->load(), sampleRate), highA = OnePole::coef (p.at ("highCut")->load(), sampleRate);
                const double headA = OnePole::coef (9000.0, sampleRate);                       // each pass under the head loses a little more top
                const double drive = 1.0 + 5.0 * p.at ("drive")->load() * 0.01;
                const double depth = tape ? p.at ("flutter")->load() * 0.01 : 0.0;
                const double wowStep = juce::MathConstants<double>::twoPi * 0.55 / sampleRate, flutStep = juce::MathConstants<double>::twoPi * 6.3 / sampleRate;

                for (int i = 0; i < n; ++i)
                {
                    cur += (target - cur) * glide;
                    wow += wowStep; if (wow > juce::MathConstants<double>::twoPi) wow -= juce::MathConstants<double>::twoPi;
                    flut += flutStep; if (flut > juce::MathConstants<double>::twoPi) flut -= juce::MathConstants<double>::twoPi;
                    const double D = juce::jlimit (1.0, (double) line.size - 6.0, cur * (1.0 + depth * (0.0030 * std::sin (wow) + 0.0006 * std::sin (flut))));

                    double in[2] { 0, 0 }, echo[2] { 0, 0 };
                    for (int c = 0; c < ch && c < 2; ++c) in[c] = io.getReadPointer (c)[i];
                    if (ch == 1) in[1] = in[0];
                    for (int c = 0; c < 2; ++c) echo[c] = line.read (c, D);

                    for (int c = 0; c < 2; ++c)
                    {
                        // ping-pong: the input goes left, the left repeat feeds the right line and the right the left
                        const double source = ping ? (c == 0 ? 0.5 * (in[0] + in[1]) : 0.0) : in[c];
                        double back = echo[ping ? 1 - c : c];
                        back = lows[(size_t) c].hp (back, lowA);
                        back = highs[(size_t) c].lp (back, highA);
                        if (tape)
                        {
                            back = heads[(size_t) c].lp (back, headA);
                            back = std::tanh (back * drive) / drive;                              // the tape's soft ceiling
                        }
                        line.write (c, source + back * fb);
                    }
                    line.advance();

                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        const double wet = c < 2 ? echo[c] : echo[c & 1];
                        d[i] = d[i] * (1.0 - mix) + wet * mix;
                    }
                }
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Slap", { { "time", 115 }, { "fb", 8 }, { "highCut", 7000 }, { "mix", 25 } } },
                    { "Quarter notes", { { "sync", 1 }, { "note", 8 }, { "fb", 35 }, { "mix", 25 } } },
                    { "Dotted eighth, ping-pong", { { "sync", 1 }, { "note", 6 }, { "fb", 42 }, { "ping", 1 }, { "mix", 28 } } },
                    { "Tape: worn and warm", { { "char", 1 }, { "time", 380 }, { "fb", 45 }, { "drive", 55 }, { "flutter", 45 }, { "highCut", 3800 }, { "lowCut", 180 }, { "mix", 30 } } },
                    { "Tape: on the edge", { { "char", 1 }, { "time", 260 }, { "fb", 88 }, { "drive", 70 }, { "flutter", 30 }, { "highCut", 3200 }, { "mix", 35 } } },
                    { "Wide and dark", { { "time", 520 }, { "fb", 50 }, { "ping", 1 }, { "highCut", 2500 }, { "lowCut", 250 }, { "mix", 30 } } },
                };
            }

            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            Widen widen;
            Ring line;
            std::array<OnePole, 2> lows, highs, heads;
            double cur = -1.0, wow = 0.0, flut = 0.0;
        };

        class EchoPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit EchoPanel (Echo& e) : echo (e), time ("Time"), repeats ("Repeats"), character ("Character")
            {
                for (auto* s : { &time, &repeats, &character }) addAndMakeVisible (*s);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (e, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (e, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (e, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                g1 = { k ("time", "Time"), t ("sync", "Sync"), c ("note"), k ("mix", "Mix") };
                g2 = { k ("fb", "Feedback"), t ("ping", "Ping-pong"), k ("lowCut", "Low cut"), k ("highCut", "High cut") };
                g3 = { c ("char"), k ("drive", "Drive"), k ("flutter", "Flutter") };
                readout.setFont (mono (13.0f));
                readout.setColour (juce::Label::textColourId, col::text);
                addAndMakeVisible (readout);
                timerCallback();
                startTimerHz (6);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                readout.setBounds (r.removeFromTop (22));
                r.removeFromTop (6);
                const int w = (r.getWidth() - 16) / 11;
                layoutSection (time, r.removeFromLeft (w * 4), g1);
                r.removeFromLeft (8);
                layoutSection (repeats, r.removeFromLeft (w * 4), g2);
                r.removeFromLeft (8);
                layoutSection (character, r, g3);
            }

        private:
            Echo& echo;
            Section time, repeats, character;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> g1, g2, g3;
            juce::Label readout;

            void timerCallback() override
            {
                const double ms = echo.timeMs();
                const bool sync = echo.raw ("sync") > 0.5f;
                readout.setText ("Echo " + juce::String (ms, 1) + " ms" + (sync ? "  (" + noteText ((int) echo.raw ("note")) + " at " + juce::String (bpmOf (echo), 1) + " bpm)" : juce::String())
                                 + (echo.raw ("char") > 0.5f ? "   tape" : "   digital"), juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> Echo::createPanel() { return std::make_unique<EchoPanel> (*this); }
    }

    std::unique_ptr<Processor> makeCompressor()  { return std::make_unique<Compressor>(); }
    std::unique_ptr<Processor> makeLimiter()     { return std::make_unique<Limiter>(); }
    std::unique_ptr<Processor> makeEcho()        { return std::make_unique<Echo>(); }
    Info compressorInfo()                        { return Compressor::info(); }
    Info limiterInfo()                           { return Limiter::info(); }
    Info echoInfo()                              { return Echo::info(); }

    double compressorAutoMakeupForTest (double thr, double ratio, double knee) { return Compressor::autoMakeupDb (thr, ratio, knee); }
    double limiterLoudnessForTest (Processor& p)
    {
        if (auto* l = dynamic_cast<Limiter*> (&p)) { l->drainLoudness(); return l->stats.integrated(); }
        return 0.0;
    }
    double limiterTruePeakForTest (Processor& p)
    {
        if (auto* l = dynamic_cast<Limiter*> (&p)) { l->drainLoudness(); return l->stats.truePeakDb(); }
        return 0.0;
    }
}
