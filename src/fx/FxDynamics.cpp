#include "DynCore.h"
#include "FxProcessors.h"

/*  Dynamics: gate, expander, two compressors and a limiter on one transfer curve, plus a
    de-esser; peak or RMS detection with channel linking, look-ahead delay, sidechain from the
    track itself or a key input, with its own EQ and a listen switch; automatic gain
    compensation. (Pyramix Dynamics.) */

namespace tonkori::fx
{
    namespace
    {
        class Dynamics : public Processor
        {
        public:
            Dynamics() : Processor (info(), layout())
            {
                for (auto id : { "ref", "g.on", "g.thr", "g.range", "g.hold", "g.att", "g.rel", "e.on", "e.thr", "e.ratio",
                                 "c1.on", "c1.thr", "c1.ratio", "c2.on", "c2.thr", "c2.ratio", "l.on", "l.thr", "knee",
                                 "det", "rms", "link", "delay", "att", "rel", "hold", "auto",
                                 "sc.src", "sc.eq", "sc.type", "sc.freq", "sc.gain", "sc.q", "sc.listen",
                                 "ds.on", "ds.freq", "ds.thr", "ds.range", "ds.mode", "ds.listen" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "dyn.dynamics", "Dynamics", "Dynamics", "Pyramix Dynamics",
                         "Gate, expander, two compressors, limiter and de-esser on one curve" };
                i.sidechain = true;
                i.width = 1180; i.height = 470;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("ref", "Reference level", { -30.0f, 0.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (boolParam ("g.on", "Gate on", false));
                l.add (dbParam ("g.thr", "Gate threshold", -90.0f, 0.0f, -60.0f));
                l.add (dbParam ("g.range", "Gate range", -90.0f, 0.0f, -40.0f));
                l.add (floatParam ("g.hold", "Gate hold", logRange (0.0f, 2000.0f, 100.0f), 50.0f, msText, "ms"));
                l.add (floatParam ("g.att", "Gate attack", logRange (0.01f, 100.0f, 2.0f), 0.5f, msText, "ms"));
                l.add (floatParam ("g.rel", "Gate release", logRange (5.0f, 5000.0f, 200.0f), 150.0f, msText, "ms"));
                l.add (boolParam ("e.on", "Expander on", false));
                l.add (dbParam ("e.thr", "Expander threshold", -80.0f, 0.0f, -45.0f));
                l.add (floatParam ("e.ratio", "Expander ratio", logRange (1.0f, 10.0f, 2.5f), 2.0f, ratioText));
                l.add (boolParam ("c1.on", "Compressor 1 on", true));
                l.add (dbParam ("c1.thr", "Compressor 1 threshold", -60.0f, 0.0f, -20.0f));
                l.add (floatParam ("c1.ratio", "Compressor 1 ratio", logRange (1.0f, 20.0f, 3.0f), 2.0f, ratioText));
                l.add (boolParam ("c2.on", "Compressor 2 on", false));
                l.add (dbParam ("c2.thr", "Compressor 2 threshold", -60.0f, 0.0f, -10.0f));
                l.add (floatParam ("c2.ratio", "Compressor 2 ratio", logRange (1.0f, 20.0f, 3.0f), 6.0f, ratioText));
                l.add (boolParam ("l.on", "Limiter on", false));
                l.add (dbParam ("l.thr", "Limiter threshold", -30.0f, 0.0f, -1.0f));
                l.add (floatParam ("knee", "Knee", { 0.0f, 24.0f, 0.1f }, 6.0f, dbText, "dB"));
                l.add (choiceParam ("det", "Detector", { "Peak", "RMS" }, 0));
                l.add (floatParam ("rms", "RMS window", logRange (1.0f, 300.0f, 20.0f), 10.0f, msText, "ms"));
                l.add (floatParam ("link", "Channel link", { 0.0f, 100.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("delay", "Look-ahead delay", { 0.0f, 10.0f, 0.01f }, 0.0f, msText, "ms"));
                l.add (floatParam ("att", "Attack", logRange (0.01f, 600.0f, 10.0f), 5.0f, msText, "ms"));
                l.add (floatParam ("rel", "Release", logRange (5.0f, 5000.0f, 200.0f), 120.0f, msText, "ms"));
                l.add (floatParam ("hold", "Hold", logRange (0.0f, 500.0f, 50.0f), 0.0f, msText, "ms"));
                l.add (boolParam ("auto", "Auto gain", false));
                l.add (choiceParam ("sc.src", "Key source", { "This track", "Key input" }, 0));
                l.add (boolParam ("sc.eq", "Key EQ on", false));
                l.add (choiceParam ("sc.type", "Key EQ type", { "Bell", "High-pass", "Low-pass", "Band-pass" }, 1));
                l.add (floatParam ("sc.freq", "Key EQ frequency", logRange (20.0f, 20000.0f, 1000.0f), 150.0f, hzText, "Hz"));
                l.add (dbParam ("sc.gain", "Key EQ gain", -24.0f, 24.0f, 6.0f));
                l.add (floatParam ("sc.q", "Key EQ Q", logRange (0.1f, 20.0f, 1.0f), 0.707f, qText));
                l.add (boolParam ("sc.listen", "Listen to key", false));
                l.add (boolParam ("ds.on", "De-esser on", false));
                l.add (floatParam ("ds.freq", "De-esser frequency", logRange (2000.0f, 16000.0f, 6000.0f), 6500.0f, hzText, "Hz"));
                l.add (dbParam ("ds.thr", "De-esser threshold", -60.0f, 0.0f, -28.0f));
                l.add (floatParam ("ds.range", "De-esser range", { 0.0f, 24.0f, 0.1f }, 8.0f, dbText, "dB"));
                l.add (choiceParam ("ds.mode", "De-esser mode", { "Split band", "Wide band" }, 0));
                l.add (boolParam ("ds.listen", "Listen to sibilance", false));
                return l;
            }

            DynMeters meters;
            SpectrumTap heard;                    // what comes in, for the colours of its history

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = ch;
                lookahead.prepare (ch, (int) std::ceil (0.010 * r) + maxBlock + 2);
                for (int c = 0; c < maxChannels; ++c) { comp[(size_t) c] = {}; gate[(size_t) c] = {}; det[(size_t) c] = {}; gateLv[(size_t) c] = {}; dsBall[(size_t) c] = {}; }
                for (auto& w : ahead) w.prepare ((int) std::ceil (0.010 * r) + 2);     // the look-ahead's longest window, 10 ms and a sample
                keyF = {};
                dsSplit.reset(); dsDetect.reset();
                autoGain.prepare (r);
                makeup = 1.0;
                lastDs = -1;
                keyBuf.setSize (ch, maxBlock);
            }

            /** The running state prepare sets, nothing allocated (the engine's reset, group 224). */
            void resetState() override
            {
                lookahead.clear();
                for (int c = 0; c < maxChannels; ++c) { comp[(size_t) c] = {}; gate[(size_t) c] = {}; det[(size_t) c] = {}; gateLv[(size_t) c] = {}; dsBall[(size_t) c] = {}; }
                for (auto& w : ahead) w.clear();
                keyF.runner.reset();
                dsSplit.reset(); dsDetect.reset();
                autoGain.reset();
                makeup = 1.0; lastDs = -1; dsLevel = 0; dsGain = 1.0; dsShelfDb = 0; dsCount = 0;
            }

            int currentLatency() const override { return (int) std::round (p.at ("delay")->load() * 0.001 * sampleRate); }

            dsp::Curve curveNow() const
            {
                dsp::Curve c;
                const double ref = p.at ("ref")->load();
                c.expOn = p.at ("e.on")->load() > 0.5f;  c.expThr = p.at ("e.thr")->load() + ref;  c.expRatio = p.at ("e.ratio")->load();
                c.c1On = p.at ("c1.on")->load() > 0.5f;  c.c1Thr = p.at ("c1.thr")->load() + ref; c.c1Ratio = p.at ("c1.ratio")->load();
                c.c2On = p.at ("c2.on")->load() > 0.5f;  c.c2Thr = p.at ("c2.thr")->load() + ref; c.c2Ratio = p.at ("c2.ratio")->load();
                c.limOn = p.at ("l.on")->load() > 0.5f;  c.limThr = p.at ("l.thr")->load() + ref;
                c.knee = p.at ("knee")->load();
                return c;
            }

            /** Static output for an input level (for the display): curve and gate (range below it). */
            double displayOutput (double x) const
            {
                const auto c = curveNow();
                double y = c.output (x);
                if (p.at ("g.on")->load() > 0.5f && x < p.at ("g.thr")->load() + p.at ("ref")->load()) y += p.at ("g.range")->load();
                return y;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override   { run (io, key); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override { run (io, key); }

            template<typename T>
            void run (juce::AudioBuffer<T>& io, const juce::AudioBuffer<T>* key)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double r = sampleRate;
                const auto curve = curveNow();
                const double ref = p.at ("ref")->load();
                heard.push (io, ch);

                // detector setup
                const bool rms = p.at ("det")->load() > 0.5f;
                for (int c = 0; c < ch; ++c) { det[(size_t) c].set (rms, p.at ("rms")->load(), r); gateLv[(size_t) c].set (r); }
                // the expander reads the gate's level (in Peak mode a held peak: see dsp::GateLevel); the rest of the
                // curve reads the detector as before
                auto curveNoExp = curve;
                curveNoExp.expOn = false;
                for (int c = 0; c < ch; ++c)
                {
                    comp[(size_t) c].set (p.at ("att")->load(), p.at ("rel")->load(), p.at ("hold")->load(), r);
                    gate[(size_t) c].set (p.at ("g.att")->load(), p.at ("g.rel")->load(), p.at ("g.hold")->load(), r);
                }
                const double link = p.at ("link")->load() * 0.01;
                const bool gateOn = p.at ("g.on")->load() > 0.5f;
                const double gThr = p.at ("g.thr")->load() + ref, gRange = p.at ("g.range")->load();
                const int la = juce::jmin (currentLatency(), lookahead.size - 2);

                // key signal (sidechain or own input), filtered
                const bool external = p.at ("sc.src")->load() > 0.5f && key != nullptr;
                const bool keyEq = p.at ("sc.eq")->load() > 0.5f;
                if (keyEq) keyF.update ((int) p.at ("sc.type")->load(), p.at ("sc.freq")->load(), p.at ("sc.gain")->load(), p.at ("sc.q")->load(), r);
                if (keyBuf.getNumSamples() < n) keyBuf.setSize (ch, n, false, false, true);
                for (int c = 0; c < ch; ++c)
                {
                    const T* src = external ? key->getReadPointer (juce::jmin (c, key->getNumChannels() - 1)) : io.getReadPointer (c);
                    auto* dst = keyBuf.getWritePointer (c);
                    for (int i = 0; i < n; ++i) dst[i] = keyEq ? keyF.runner.process (c, (double) src[i]) : (double) src[i];
                }

                // de-esser setup
                const bool dsOn = p.at ("ds.on")->load() > 0.5f;
                const double dsF = p.at ("ds.freq")->load();
                if (dsOn && dsF != lastDs)
                {
                    lastDs = dsF;
                    dsDetect.set (dsp::designBand (Shape::highPass, dsF * 0.8, 0.707, 0, 24, r));
                    dsSplit.set (dsp::designBand (Shape::highShelf, dsF / std::sqrt (2.0), 0.707, dsShelfDb, 12, r));
                    dsBall[0].set (0.5, 60.0, 0.0, r);
                }
                const double dsThr = p.at ("ds.thr")->load(), dsRange = p.at ("ds.range")->load();
                const bool dsWide = p.at ("ds.mode")->load() > 0.5f, dsListen = p.at ("ds.listen")->load() > 0.5f;
                const bool keyListen = p.at ("sc.listen")->load() > 0.5f;
                const bool autoOn = p.at ("auto")->load() > 0.5f;

                float inPk = 0, outPk = 0, maxKey = -120;
                double minGr = 0, minDs = 0;
                std::array<double, maxChannels> lv {}, lvG {};

                for (int i = 0; i < n; ++i)
                {
                    double maxLv = -600, maxLvG = -600;
                    for (int c = 0; c < ch; ++c)
                    {
                        const double k = keyBuf.getSample (c, i);
                        lv[(size_t) c] = det[(size_t) c].processDb (k);
                        lvG[(size_t) c] = rms ? lv[(size_t) c] : gateLv[(size_t) c].processDb (k);
                        maxLv = juce::jmax (maxLv, lv[(size_t) c]);
                        maxLvG = juce::jmax (maxLvG, lvG[(size_t) c]);
                    }
                    maxKey = juce::jmax (maxKey, (float) maxLv);

                    double inSq = 0, outSq = 0;
                    for (int c = 0; c < ch; ++c)
                    {
                        const double L = lv[(size_t) c] + (maxLv - lv[(size_t) c]) * link;
                        const double LG = lvG[(size_t) c] + (maxLvG - lvG[(size_t) c]) * link;
                        // the lowest gain the curve asks for over the look-ahead window: the audio still in the delay
                        // (with no look-ahead, this sample's own)
                        auto& w = ahead[(size_t) c];
                        w.window = juce::jlimit (1, w.cap - 2, la + 1);
                        double gdb = comp[(size_t) c].process (w.push (curveNoExp.gain (L) + curve.expanderGain (LG)));
                        if (gateOn)
                            gdb += gate[(size_t) c].process (LG >= gThr, gRange);
                        minGr = juce::jmin (minGr, gdb);

                        auto* d = io.getWritePointer (c);
                        const double x = (double) d[i];
                        inPk = juce::jmax (inPk, (float) std::abs (x));
                        double y = lookahead.push (c, x, la) * dsp::dbToGain (gdb);

                        if (dsOn)
                        {
                            const double hd = dsDetect.process (c, y);
                            dsLevel = juce::jmax (dsLevel, std::abs (hd));
                            y = dsListen ? hd : (dsWide ? y * dsGain : dsSplit.process (c, y));
                        }

                        if (keyListen) y = keyBuf.getSample (c, i);
                        inSq += x * x;
                        outSq += y * y;
                        d[i] = (T) y;
                    }
                    lookahead.advance();

                    if (dsOn)
                    {
                        // linked: the loudest channel's sibilance sets the cut, applied as a
                        // dynamic high shelf half an octave below the frequency (split band)
                        // or as a broadband gain (wide band)
                        const double over = dsp::gainToDb (dsLevel) - dsThr;
                        const double dg = dsBall[0].process (over > 0 ? -juce::jmin (dsRange, over * 0.75) : 0.0);
                        minDs = juce::jmin (minDs, dg);
                        dsGain = dsp::dbToGain (dg);
                        dsLevel = 0;
                        if ((++dsCount & 15) == 0 && std::abs (dg - dsShelfDb) > 0.02)
                        {
                            dsShelfDb = dg;
                            dsSplit.set (dsp::designBand (Shape::highShelf, dsF / std::sqrt (2.0), 0.707, dg, 12, r));
                        }
                    }

                    if (autoOn && ! keyListen && ! dsListen)
                    {
                        makeup = autoGain.step (inSq / ch, outSq / ch);
                        for (int c = 0; c < ch; ++c) { auto& s = io.getWritePointer (c)[i]; s = (T) ((double) s * makeup); }
                    }
                    for (int c = 0; c < ch; ++c) outPk = juce::jmax (outPk, (float) std::abs ((double) io.getSample (c, i)));
                }

                meters.autoGainDb = autoOn ? (float) autoGain.gainDb : 0.0f;
                meters.publish (juce::Decibels::gainToDecibels (inPk, -120.0f), juce::Decibels::gainToDecibels (outPk, -120.0f),
                                (float) minGr, (float) minDs, maxKey);
            }

            float gainNowDb() const override { return meters.nowDb.load(); }
            std::unique_ptr<juce::Component> createPanel() override;

            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            dsp::DelayLine lookahead;
            std::array<dsp::Ballistics, maxChannels> comp, dsBall;
            std::array<dsp::GateBallistics, maxChannels> gate;    // lane B, Build 57: opens at its attack, closes at its release
            std::array<dsp::Detector, maxChannels> det;
            std::array<dsp::SlidingMin, maxChannels> ahead;        // lane B, Build 57: the curve's gain over the look-ahead window
            std::array<dsp::GateLevel, maxChannels> gateLv;        // lane B, Build 57: the gate's and the expander's level in Peak mode
            dsp::BandRunner<maxChannels> dsSplit, dsDetect;
            KeyFilter keyF;
            AutoGain autoGain;
            double makeup = 1.0, lastDs = -1, dsLevel = 0, dsGain = 1.0, dsShelfDb = 0;
            int dsCount = 0;
            juce::AudioBuffer<double> keyBuf;     // the key signal, in 64-bit
        };

        //==============================================================================
        class DynamicsPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit DynamicsPanel (Dynamics& d)
                : proc (d),
                  transfer ([&d] (double x) { return d.displayOutput (x); },
                            [this] { return std::pair<float, float> { latest.key, latest.key + latest.gr }; }),
                  history ([this] { return latest; }, [&d] { return d.heard.region (d.getSampleRate()); }),
                  bars ([this] { return latest.in; }, [this] { return latest.gr + latest.gr2; }, [this] { return latest.out; }),
                  gateS ("Gate"), expS ("Expander"), c1S ("Compressor 1"), c2S ("Compressor 2"), limS ("Limiter"),
                  timeS ("Timing"), detS ("Detector"), keyS ("Key (sidechain)"), dsS ("De-esser")
            {
                for (auto* s : { &gateS, &expS, &c1S, &c2S, &limS, &timeS, &detS, &keyS, &dsS }) addAndMakeVisible (*s);
                addAndMakeVisible (transfer); addAndMakeVisible (history); addAndMakeVisible (bars);

                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (d, id, label)); addAndMakeVisible (x); return x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (d, id, label)); addAndMakeVisible (x); return x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (d, id)); addAndMakeVisible (x); return x; };

                gate = { t ("g.on", "On"), k ("g.thr", "Threshold"), k ("g.range", "Range"), k ("g.hold", "Hold"), k ("g.att", "Attack"), k ("g.rel", "Release") };
                exp = { t ("e.on", "On"), k ("e.thr", "Threshold"), k ("e.ratio", "Ratio") };
                c1 = { t ("c1.on", "On"), k ("c1.thr", "Threshold"), k ("c1.ratio", "Ratio") };
                c2 = { t ("c2.on", "On"), k ("c2.thr", "Threshold"), k ("c2.ratio", "Ratio") };
                lim = { t ("l.on", "On"), k ("l.thr", "Threshold") };
                tim = { k ("delay", "Look-ahead"), k ("att", "Attack"), k ("rel", "Release"), k ("hold", "Hold"), k ("knee", "Knee"), k ("ref", "Reference") };
                detC = { c ("det"), k ("rms", "RMS window"), k ("link", "Link"), t ("auto", "Auto gain") };
                keyC = { c ("sc.src"), t ("sc.eq", "EQ"), c ("sc.type"), k ("sc.freq", "Freq"), k ("sc.gain", "Gain"), k ("sc.q", "Q"), t ("sc.listen", "Listen") };
                dsC = { t ("ds.on", "On"), k ("ds.freq", "Freq"), k ("ds.thr", "Threshold"), k ("ds.range", "Range"), c ("ds.mode"), t ("ds.listen", "Listen") };
                autoLabel.setFont (mono (10.5f));
                autoLabel.setColour (juce::Label::textColourId, col::textDim);
                addAndMakeVisible (autoLabel);
                startTimerHz (30);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto left = r.removeFromLeft (250);
                transfer.setBounds (left.removeFromTop (250));
                left.removeFromTop (8);
                history.setBounds (left.removeFromTop (130));
                autoLabel.setBounds (left.removeFromTop (18));
                r.removeFromLeft (8);
                bars.setBounds (r.removeFromLeft (72).withTrimmedBottom (40));
                r.removeFromLeft (8);

                const int rowH = (r.getHeight() - 16) / 3;
                auto row1 = r.removeFromTop (rowH); r.removeFromTop (8);
                auto row2 = r.removeFromTop (rowH); r.removeFromTop (8);
                auto row3 = r;
                const int unit = (row1.getWidth() - 3 * 8) / 14;
                auto take = [&] (juce::Rectangle<int>& row, int units) { auto a = row.removeFromLeft (unit * units); row.removeFromLeft (8); return a; };

                layoutSection (gateS, take (row1, 5), gate);
                layoutSection (expS, take (row1, 3), exp);
                layoutSection (c1S, take (row1, 3), c1);
                layoutSection (c2S, row1, c2);
                layoutSection (limS, take (row2, 2), lim);
                layoutSection (timeS, take (row2, 6), tim);
                layoutSection (detS, row2, detC);
                layoutSection (keyS, take (row3, 8), keyC);
                layoutSection (dsS, row3, dsC);
            }

        private:
            Dynamics& proc;
            DynMeters::Snapshot latest { -120, -120, 0, 0, -120, 0 };
            TransferView transfer;
            HistoryView history;
            DynBars bars;
            Section gateS, expS, c1S, c2S, limS, timeS, detS, keyS, dsS;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> gate, exp, c1, c2, lim, tim, detC, keyC, dsC;
            juce::Label autoLabel;

            void timerCallback() override
            {
                latest = proc.meters.take();
                autoLabel.setText (proc.raw ("auto") > 0.5f ? "Auto gain " + dbText (latest.autoGain, 0) : juce::String(), juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> Dynamics::createPanel() { return std::make_unique<DynamicsPanel> (*this); }
    }

    std::unique_ptr<Processor> makeDynamics() { return std::make_unique<Dynamics>(); }
    Info dynamicsInfo() { return Dynamics::info(); }
}
