#include "DynCore.h"
#include "FxProcessors.h"

/*  Channel Strip (StripTools) and Bus Strip (BusTools).

    Channel Strip: 5-band EQ (high-pass, low shelf, bell, high shelf, low-pass; Q 0.2-100) that
    can sit before or after the dynamics; compressor (or upward "de-compressor") and expander
    (or upward expander) sharing attack, release and hold; a key path from the track or a key
    input with its own EQ, a choice of channel (loudest, mono mix or one channel), taken before
    or after the EQ; automatic gain compensation.

    Bus Strip: the same EQ and a look-ahead brick-wall limiter with program-dependent release
    (velocity, release offset, curve, anticipation) and true-peak detection. Its delay is
    reported, and channels switched off still go through the same delay, so the bus stays
    aligned. */

namespace tonkori::fx
{
    namespace
    {
        const juce::Colour stripColours[] { juce::Colour (0xffe5697a), juce::Colour (0xffe8a23a), juce::Colour (0xff4fc3a1),
                                            juce::Colour (0xff5b9df0), juce::Colour (0xffb784e8) };

        std::vector<BandSpec> stripBands()
        {
            std::vector<BandSpec> s (5);
            s[0] = { "b1.", { Shape::highPass }, 0, 40.0f, 0.0f, 0.707f, 0.2f, 100.0f, false, 1, stripColours[0] };
            s[1] = { "b2.", { Shape::lowShelf, Shape::bell }, 0, 120.0f, 0.0f, 0.707f, 0.2f, 100.0f, true, 1, stripColours[1] };
            s[2] = { "b3.", { Shape::bell }, 0, 1000.0f, 0.0f, 1.0f, 0.2f, 100.0f, true, 1, stripColours[2] };
            s[3] = { "b4.", { Shape::highShelf, Shape::bell }, 0, 8000.0f, 0.0f, 0.707f, 0.2f, 100.0f, true, 1, stripColours[3] };
            s[4] = { "b5.", { Shape::lowPass }, 0, 18000.0f, 0.0f, 0.707f, 0.2f, 100.0f, false, 1, stripColours[4] };
            return s;
        }

        const char* bandTitles[] { "High-pass", "Low", "Mid", "High", "Low-pass" };

        void addEqParams (Layout& l)
        {
            auto bands = stripBands();
            for (size_t b = 0; b < bands.size(); ++b) addBandParams (l, bands[b], juce::String ("EQ ") + bandTitles[b]);
            l.add (boolParam ("eq.pre", "EQ before dynamics", true));
        }

        //==============================================================================
        class ChannelStrip : public Processor
        {
        public:
            ChannelStrip() : Processor (info(), layout())
            {
                eq.bind (apvts, stripBands());
                for (auto id : { "eq.pre", "c.on", "c.thr", "c.ratio", "c.att", "c.rel", "c.hold", "c.knee", "c.up",
                                 "e.on", "e.thr", "e.ratio", "e.up", "sc.src", "sc.eq", "sc.type", "sc.freq", "sc.gain", "sc.q",
                                 "sc.chan", "sc.pre", "sc.listen", "auto" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "strip.channel", "Channel Strip", "Channel Strip & Console", "Pyramix StripTools",
                         "EQ, compressor / de-compressor, expander, key path" };
                i.sidechain = true;
                i.width = 1080; i.height = 540;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                addEqParams (l);
                l.add (boolParam ("c.on", "Compressor on", true));
                l.add (dbParam ("c.thr", "Compressor threshold", -60.0f, 0.0f, -18.0f));
                l.add (floatParam ("c.ratio", "Compressor ratio", logRange (1.0f, 20.0f, 3.0f), 2.0f, ratioText));
                l.add (floatParam ("c.att", "Attack", logRange (0.01f, 600.0f, 10.0f), 8.0f, msText, "ms"));
                l.add (floatParam ("c.rel", "Release", logRange (5.0f, 5000.0f, 200.0f), 150.0f, msText, "ms"));
                l.add (floatParam ("c.hold", "Hold", logRange (0.0f, 500.0f, 50.0f), 0.0f, msText, "ms"));
                l.add (floatParam ("c.knee", "Knee", { 0.0f, 24.0f, 0.1f }, 6.0f, dbText, "dB"));
                l.add (boolParam ("c.up", "De-compress (upward)", false));
                l.add (boolParam ("e.on", "Expander on", false));
                l.add (dbParam ("e.thr", "Expander threshold", -80.0f, 0.0f, -45.0f));
                l.add (floatParam ("e.ratio", "Expander ratio", logRange (1.0f, 10.0f, 2.5f), 2.0f, ratioText));
                l.add (boolParam ("e.up", "De-expand (upward)", false));
                l.add (choiceParam ("sc.src", "Key source", { "This track", "Key input" }, 0));
                l.add (boolParam ("sc.eq", "Key EQ on", false));
                l.add (choiceParam ("sc.type", "Key EQ type", { "High-pass", "Low shelf", "Bell", "High shelf", "Low-pass" }, 0));
                l.add (floatParam ("sc.freq", "Key EQ frequency", logRange (20.0f, 20000.0f, 1000.0f), 120.0f, hzText, "Hz"));
                l.add (dbParam ("sc.gain", "Key EQ gain", -24.0f, 24.0f, 6.0f));
                l.add (floatParam ("sc.q", "Key EQ Q", logRange (0.2f, 100.0f, 1.0f), 0.707f, qText));
                l.add (choiceParam ("sc.chan", "Key channel", { "Loudest", "Mono mix", "Channel 1", "Channel 2", "Channel 3", "Channel 4" }, 0));
                l.add (choiceParam ("sc.pre", "Key tap", { "Before EQ", "After EQ" }, 1));
                l.add (boolParam ("sc.listen", "Listen to key", false));
                l.add (boolParam ("auto", "Auto gain", false));
                return l;
            }

            dsp::Curve curveNow() const
            {
                dsp::Curve c;
                c.c1On = p.at ("c.on")->load() > 0.5f; c.c1Thr = p.at ("c.thr")->load(); c.c1Ratio = p.at ("c.ratio")->load();
                c.c1Upward = p.at ("c.up")->load() > 0.5f; c.upMax = 18;
                c.expOn = p.at ("e.on")->load() > 0.5f; c.expThr = p.at ("e.thr")->load(); c.expRatio = p.at ("e.ratio")->load();
                c.expUpward = p.at ("e.up")->load() > 0.5f; c.expMax = 12;
                c.knee = p.at ("c.knee")->load();
                return c;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = ch;
                eq.prepare (r, ch);
                for (auto& b : ball) b = {};
                keyF = {};
                autoGain.prepare (r);
                keyBuf.setSize (1, maxBlock);
                pre.setSize (ch, maxBlock);
            }

            void resetState() override { eq.reset(); }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double r = sampleRate;
                const bool eqPre = p.at ("eq.pre")->load() > 0.5f;
                if (pre.getNumSamples() < n) pre.setSize (ch, n, false, false, true);
                if (keyBuf.getNumSamples() < n) keyBuf.setSize (1, n, false, false, true);
                for (int c = 0; c < ch; ++c) pre.copyFrom (c, 0, io, c, 0, n);

                if (eqPre) eq.process (io);

                // key: source, tap, channel choice, filter
                const bool external = p.at ("sc.src")->load() > 0.5f && key != nullptr;
                const juce::AudioBuffer<float>& src = external ? *key : (p.at ("sc.pre")->load() < 0.5f || ! eqPre ? pre : io);
                const int srcCh = external ? key->getNumChannels() : ch;
                const int mode = (int) p.at ("sc.chan")->load();
                const bool keyEq = p.at ("sc.eq")->load() > 0.5f;
                if (keyEq)
                {
                    static const int map[] { 1, 0, 0, 0, 2 };   // KeyFilter: bell, HP, LP, BP — shelves use bell
                    const int t = (int) p.at ("sc.type")->load();
                    const double f = p.at ("sc.freq")->load(), g = p.at ("sc.gain")->load(), q = p.at ("sc.q")->load();
                    if (t == 1 || t == 3)
                    {
                        if (t != lastShelf || f != lastF || g != lastG || q != lastQ)
                        {
                            keyF.runner.set (dsp::designBand (t == 1 ? Shape::lowShelf : Shape::highShelf, f, q, g, 12, r));
                            lastShelf = t; lastF = f; lastG = g; lastQ = q; keyF.lastType = -1;
                        }
                    }
                    else { keyF.update (map[t], f, g, q, r); lastShelf = -1; }
                }
                auto* kb = keyBuf.getWritePointer (0);
                for (int i = 0; i < n; ++i)
                {
                    double v = 0;
                    if (mode == 0)      { for (int c = 0; c < srcCh; ++c) v = std::abs (src.getSample (c, i)) > std::abs (v) ? src.getSample (c, i) : v; }
                    else if (mode == 1) { for (int c = 0; c < srcCh; ++c) v += src.getSample (c, i); v /= juce::jmax (1, srcCh); }
                    else                v = src.getSample (juce::jmin (mode - 2, srcCh - 1), i);
                    kb[i] = keyEq ? (float) keyF.runner.process (0, v) : (float) v;
                }

                const auto curve = curveNow();
                ball[0].set (p.at ("c.att")->load(), p.at ("c.rel")->load(), p.at ("c.hold")->load(), r);
                const bool listen = p.at ("sc.listen")->load() > 0.5f;
                const bool autoOn = p.at ("auto")->load() > 0.5f;
                float inPk = 0, outPk = 0, keyPk = -120;
                double minGr = 0, maxUp = 0;

                for (int i = 0; i < n; ++i)
                {
                    const double kdb = dsp::gainToDb (std::abs (kb[i]));
                    keyPk = juce::jmax (keyPk, (float) kdb);
                    const double g = ball[0].process (curve.gain (kdb));
                    minGr = juce::jmin (minGr, g); maxUp = juce::jmax (maxUp, g);
                    const double lin = dsp::dbToGain (g);
                    double inSq = 0, outSq = 0;
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        const float x = pre.getSample (c, i);
                        inPk = juce::jmax (inPk, std::abs (x));
                        const double y = listen ? kb[i] : d[i] * lin;
                        inSq += (double) x * x; outSq += y * y;
                        d[i] = (float) y;
                    }
                    if (autoOn && ! listen)
                    {
                        const double mk = autoGain.step (inSq, outSq);
                        for (int c = 0; c < ch; ++c) io.getWritePointer (c)[i] *= (float) mk;
                    }
                }

                if (! eqPre && ! listen) eq.process (io);
                for (int c = 0; c < ch; ++c) outPk = juce::jmax (outPk, io.getMagnitude (c, 0, n));
                meters.autoGainDb = autoOn ? (float) autoGain.gainDb : 0.0f;
                meters.publish (juce::Decibels::gainToDecibels (inPk, -120.0f), juce::Decibels::gainToDecibels (outPk, -120.0f),
                                (float) minGr, (float) -maxUp, keyPk);
                spectrum.push (io, ch);
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Clean vocal", { { "b1.on", 1 }, { "b1.freq", 85 }, { "b2.gain", -1.5f }, { "b2.freq", 250 }, { "b3.freq", 3200 }, { "b3.gain", 2 },
                                       { "b4.gain", 2.5f }, { "b4.freq", 11000 }, { "c.thr", -22 }, { "c.ratio", 3 }, { "c.att", 4 }, { "c.rel", 100 } } },
                    { "Acoustic guitar", { { "b1.on", 1 }, { "b1.freq", 70 }, { "b3.freq", 400 }, { "b3.gain", -2 }, { "b3.q", 1.4f }, { "b4.gain", 2 },
                                           { "c.thr", -20 }, { "c.ratio", 2.2f }, { "c.att", 15 }, { "c.rel", 220 } } },
                    { "Bring up the quiet parts", { { "c.up", 1 }, { "c.thr", -30 }, { "c.ratio", 2 }, { "c.att", 10 }, { "c.rel", 300 } } },
                    { "Kick gate", { { "c.on", 0 }, { "e.on", 1 }, { "e.thr", -30 }, { "e.ratio", 6 }, { "c.att", 0.5f }, { "c.rel", 80 },
                                     { "sc.eq", 1 }, { "sc.type", 4 }, { "sc.freq", 150 } } },
                };
            }

            DynMeters meters;
            SpectrumTap spectrum;
            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            EqEngine eq;
            std::array<dsp::Ballistics, 1> ball;
            KeyFilter keyF;
            int lastShelf = -1; double lastF = 0, lastG = 0, lastQ = 0;
            AutoGain autoGain;
            juce::AudioBuffer<float> keyBuf, pre;
        };

        //==============================================================================
        class BusStrip : public Processor
        {
        public:
            BusStrip() : Processor (info(), layout())
            {
                eq.bind (apvts, stripBands());
                for (auto id : { "eq.pre", "l.on", "l.thr", "l.rel", "l.tp", "l.vel", "l.off", "l.curve", "l.ant" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "strip.bus", "Bus Strip", "Mastering", "Pyramix BusTools",
                         "EQ and look-ahead brick-wall limiter, delay compensated" };
                i.width = 1080; i.height = 510;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                addEqParams (l);
                l.add (boolParam ("l.on", "Limiter on", true));
                l.add (dbParam ("l.thr", "Limiter threshold", -30.0f, 0.0f, -1.0f));
                l.add (floatParam ("l.rel", "Release", logRange (1.0f, 2000.0f, 100.0f), 120.0f, msText, "ms"));
                l.add (boolParam ("l.tp", "True peak", true));
                l.add (floatParam ("l.vel", "Velocity", logRange (10.0f, 3000.0f, 300.0f), 250.0f, msText, "ms"));
                l.add (floatParam ("l.off", "Release offset", logRange (0.1f, 200.0f, 10.0f), 8.0f, msText, "ms"));
                l.add (floatParam ("l.curve", "Release curve", logRange (0.25f, 4.0f, 1.0f), 1.0f, [] (float v, int) { return juce::String (v, 2); }));
                l.add (floatParam ("l.ant", "Anticipation", { 0.5f, 10.0f, 0.01f }, 2.0f, msText, "ms"));
                return l;
            }

            int currentLatency() const override
            {
                const int la = juce::jmax (1, (int) std::round (p.at ("l.ant")->load() * 0.001 * sampleRate));
                return la + (p.at ("l.tp")->load() > 0.5f ? dsp::TruePeak4x::delay() : 0);
            }

            void prepare (double r, int, int ch) override
            {
                numCh = ch;
                eq.prepare (r, ch);
                configureLimiter (true);
            }

            void resetState() override { eq.reset(); configureLimiter (true); }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const bool eqPre = p.at ("eq.pre")->load() > 0.5f;
                configureLimiter (false);

                float inPk = 0;
                for (int c = 0; c < ch; ++c) inPk = juce::jmax (inPk, io.getMagnitude (c, 0, n));
                if (eqPre) eq.process (io);

                double minG = 1.0;
                const bool on = p.at ("l.on")->load() > 0.5f;
                limiter.ceiling = dsp::dbToGain (p.at ("l.thr")->load());
                limiter.releaseMs = p.at ("l.rel")->load();
                limiter.offsetMs = juce::jmin ((double) p.at ("l.off")->load(), limiter.releaseMs);
                limiter.curve = p.at ("l.curve")->load();
                limiter.velCoef = dsp::coefFor (p.at ("l.vel")->load(), sampleRate);
                auto* const* data = io.getArrayOfWritePointers();
                if (on) for (int i = 0; i < n; ++i) minG = juce::jmin (minG, limiter.processFrame (data, i));
                else
                {
                    // keep the delay when the limiter is off, so switching it does not move the audio
                    for (int i = 0; i < n; ++i)
                    {
                        for (int c = 0; c < ch; ++c) data[c][i] = limiter.delay.push (c, data[c][i], limiter.latency());
                        limiter.delay.advance();
                    }
                }

                if (! eqPre) eq.process (io);
                float outPk = 0;
                for (int c = 0; c < ch; ++c) outPk = juce::jmax (outPk, io.getMagnitude (c, 0, n));
                meters.publish (juce::Decibels::gainToDecibels (inPk, -120.0f), juce::Decibels::gainToDecibels (outPk, -120.0f),
                                (float) dsp::gainToDb (minG), 0.0f, juce::Decibels::gainToDecibels (inPk, -120.0f));
                spectrum.push (io, ch);
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::vector<Preset> factoryPresets() const override
            {
                return {
                    { "Transparent master (-1 dBTP)", { { "l.thr", -1 }, { "l.tp", 1 }, { "l.rel", 150 }, { "l.off", 10 }, { "l.ant", 3 } } },
                    { "Loud and punchy", { { "l.thr", -0.3f }, { "l.tp", 1 }, { "l.rel", 60 }, { "l.off", 3 }, { "l.vel", 120 }, { "l.ant", 1.5f } } },
                    { "Streaming safe (-1 dBTP, slow)", { { "l.thr", -1 }, { "l.tp", 1 }, { "l.rel", 300 }, { "l.off", 30 }, { "l.ant", 5 } } },
                    { "Broadcast bus (-3 dBTP)", { { "l.thr", -3 }, { "l.tp", 1 }, { "l.rel", 200 }, { "l.ant", 4 } } },
                };
            }

            DynMeters meters;
            SpectrumTap spectrum;
            std::map<juce::String, std::atomic<float>*> p;
            dsp::LookaheadLimiter limiter;

        private:
            int numCh = 2;
            EqEngine eq;
            int configuredLatency = -1; bool configuredTp = false;

            void configureLimiter (bool force)
            {
                const int la = juce::jmax (1, (int) std::round (p.at ("l.ant")->load() * 0.001 * sampleRate));
                const bool tp = p.at ("l.tp")->load() > 0.5f;
                if (! force && la == configuredLatency && tp == configuredTp) return;
                limiter.truePeak = tp;
                limiter.prepare (sampleRate, numCh, la);
                configuredLatency = la; configuredTp = tp;
            }
        };

        //==============================================================================
        /** EQ curve and meters on top, band strips, then the dynamics controls. */
        class StripPanel : public juce::Component, private juce::Timer
        {
        public:
            StripPanel (Processor& proc, DynMeters& m, SpectrumTap& spec, std::function<double (double)> curve, bool isBus)
                : meters (m), eqCurve (proc, stripBands(), &spec, 18.0f),
                  bars ([this] { return latest.in; }, [this] { return latest.gr; }, [this] { return latest.out; }),
                  history ([this] { return latest; }),
                  bus (isBus)
            {
                addAndMakeVisible (eqCurve); addAndMakeVisible (bars); addAndMakeVisible (history);
                if (! bus)
                {
                    transfer = std::make_unique<TransferView> (std::move (curve), [this] { return std::pair<float, float> { latest.key, latest.key + latest.gr - latest.gr2 }; });
                    addAndMakeVisible (*transfer);
                }
                auto bands = stripBands();
                for (size_t b = 0; b < bands.size(); ++b) addAndMakeVisible (strips.add (new BandStrip (proc, bands[b], bandTitles[b])));
                eqPre = std::make_unique<Toggle> (proc, "eq.pre", bus ? "EQ before limiter" : "EQ before dynamics");
                addAndMakeVisible (*eqPre);

                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (proc, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (proc, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (proc, id)); addAndMakeVisible (x); return (juce::Component*) x; };

                if (! bus)
                {
                    s1 = std::make_unique<Section> ("Compressor"); s2 = std::make_unique<Section> ("Expander"); s3 = std::make_unique<Section> ("Key (sidechain)");
                    g1 = { t ("c.on", "On"), k ("c.thr", "Threshold"), k ("c.ratio", "Ratio"), k ("c.att", "Attack"), k ("c.rel", "Release"), k ("c.hold", "Hold"), k ("c.knee", "Knee"), t ("c.up", "Upward") };
                    g2 = { t ("e.on", "On"), k ("e.thr", "Threshold"), k ("e.ratio", "Ratio"), t ("e.up", "Upward") };
                    g3 = { c ("sc.src"), c ("sc.chan"), c ("sc.pre"), t ("sc.eq", "EQ"), c ("sc.type"), k ("sc.freq", "Freq"), k ("sc.gain", "Gain"), k ("sc.q", "Q"), t ("sc.listen", "Listen"), t ("auto", "Auto gain") };
                }
                else
                {
                    s1 = std::make_unique<Section> ("Limiter"); s2 = std::make_unique<Section> ("Dynamic release"); s3 = std::make_unique<Section> ("Delay compensation");
                    g1 = { t ("l.on", "On"), k ("l.thr", "Threshold"), k ("l.rel", "Release"), t ("l.tp", "True peak") };
                    g2 = { k ("l.vel", "Velocity"), k ("l.off", "Offset"), k ("l.curve", "Curve"), k ("l.ant", "Anticipation") };
                    latencyLabel.setFont (mono (12.0f));
                    latencyLabel.setColour (juce::Label::textColourId, col::textDim);
                    latencyLabel.setJustificationType (juce::Justification::centred);
                    addAndMakeVisible (latencyLabel);
                    procPtr = &proc;
                }
                for (auto* s : { s1.get(), s2.get(), s3.get() }) { addAndMakeVisible (*s); s->toBack(); }
                timerCallback();
                startTimerHz (30);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (190);
                eqCurve.setBounds (top.removeFromLeft (bus ? 640 : 540));
                top.removeFromLeft (8);
                if (transfer) { transfer->setBounds (top.removeFromLeft (190)); top.removeFromLeft (8); }
                bars.setBounds (top.removeFromLeft (80));
                top.removeFromLeft (8);
                history.setBounds (top);
                r.removeFromTop (8);

                auto bandsRow = r.removeFromTop (156);
                auto pre = bandsRow.removeFromRight (120);
                eqPre->setBounds (pre.withSizeKeepingCentre (116, 26));
                const int w = (bandsRow.getWidth() - 4 * 6) / 5;
                for (auto* s : strips) { s->setBounds (bandsRow.removeFromLeft (w)); bandsRow.removeFromLeft (6); }
                r.removeFromTop (8);

                if (! bus)
                {
                    layoutSection (*s1, r.removeFromLeft (430), g1); r.removeFromLeft (8);
                    layoutSection (*s2, r.removeFromLeft (220), g2); r.removeFromLeft (8);
                    // key: the three source choices on a line, then EQ, its type, knobs, listen, auto gain
                    s3->setBounds (r);
                    auto c = s3->contentInParent();
                    auto line = c.removeFromTop (22);
                    const int w3 = (line.getWidth() - 8) / 3;
                    for (int i = 0; i < 3; ++i) { g3[(size_t) i]->setBounds (line.removeFromLeft (w3)); line.removeFromLeft (4); }
                    c.removeFromTop (6);
                    auto side = c.removeFromLeft (100);
                    g3[3]->setBounds (side.removeFromTop (24).reduced (0, 1));           // EQ
                    side.removeFromTop (4);
                    g3[4]->setBounds (side.removeFromTop (24));                          // type
                    auto right = c.removeFromRight (84);
                    g3[8]->setBounds (right.removeFromTop (24).reduced (2, 1));          // listen
                    right.removeFromTop (4);
                    g3[9]->setBounds (right.removeFromTop (24).reduced (2, 1));          // auto gain
                    const int kw = c.getWidth() / 3;
                    for (int i = 5; i < 8; ++i) g3[(size_t) i]->setBounds (c.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 70), juce::jmin (c.getHeight(), 84)));
                }
                else
                {
                    layoutSection (*s1, r.removeFromLeft (360), g1); r.removeFromLeft (8);
                    layoutSection (*s2, r.removeFromLeft (380), g2); r.removeFromLeft (8);
                    s3->setBounds (r);
                    latencyLabel.setBounds (s3->contentInParent());
                }
            }

        private:
            DynMeters& meters;
            DynMeters::Snapshot latest { -120, -120, 0, 0, -120, 0 };
            EqCurve eqCurve;
            DynBars bars;
            HistoryView history;
            std::unique_ptr<TransferView> transfer;
            juce::OwnedArray<BandStrip> strips;
            std::unique_ptr<Toggle> eqPre;
            std::unique_ptr<Section> s1, s2, s3;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> g1, g2, g3;
            juce::Label latencyLabel;
            Processor* procPtr = nullptr;
            bool bus;

            void timerCallback() override
            {
                latest = meters.take();
                if (procPtr != nullptr)
                {
                    const int l = procPtr->getLatencySamples();
                    const double rate = procPtr->getSampleRate() > 0 ? procPtr->getSampleRate() : 48000.0;
                    latencyLabel.setText ("Delay " + juce::String (l) + " samples (" + juce::String (1000.0 * l / rate, 2)
                                          + " ms), reported to the session and applied to every channel", juce::dontSendNotification);
                }
            }
        };

        std::unique_ptr<juce::Component> ChannelStrip::createPanel()
        {
            return std::make_unique<StripPanel> (*this, meters, spectrum, [this] (double x) { return curveNow().output (x); }, false);
        }

        std::unique_ptr<juce::Component> BusStrip::createPanel()
        {
            return std::make_unique<StripPanel> (*this, meters, spectrum, std::function<double (double)> {}, true);
        }
    }

    std::unique_ptr<Processor> makeChannelStrip() { return std::make_unique<ChannelStrip>(); }
    std::unique_ptr<Processor> makeBusStrip()     { return std::make_unique<BusStrip>(); }
    Info channelStripInfo() { return ChannelStrip::info(); }
    Info busStripInfo()     { return BusStrip::info(); }
}
