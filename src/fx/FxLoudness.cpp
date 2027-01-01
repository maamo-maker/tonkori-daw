#include "MeterKit.h"
#include "../immersive/LoudnessWeights.h"
#include "FxProcessors.h"
#include "../engine/Loudness.h"

/*  Loudness Check (the Final Check of this set): ITU-R BS.1770-4 / EBU R128 loudness against a
    delivery standard, with pass / fail, true peak, PPM, VU, a loudness history and the stereo
    picture, and a report. The measurement can follow the transport (only while playing), so
    a full pass of the programme gives the delivery numbers. */

namespace tonkori::fx
{
    namespace
    {
        struct Standard { const char* name; float target, tolerance, maxTp, maxShort; };
        const Standard standards[] {
            { "EBU R128 (-23 LUFS, -1 dBTP)",            -23.0f, 0.5f, -1.0f, 0.0f },
            { "EBU R128 S1, short form (S max -18)",     -23.0f, 0.5f, -1.0f, -18.0f },
            { "ATSC A/85 (-24 LKFS, -2 dBTP)",           -24.0f, 2.0f, -2.0f, 0.0f },
            { "ARIB TR-B32 Japan (-24, -1 dBTP)",        -24.0f, 1.0f, -1.0f, 0.0f },
            { "OP-59 Australia (-24, -2 dBTP)",          -24.0f, 1.0f, -2.0f, 0.0f },
            { "Netflix (-27 LKFS, -2 dBTP)",             -27.0f, 2.0f, -2.0f, 0.0f },
            { "Apple Music / Podcasts (-16, -1 dBTP)",   -16.0f, 1.0f, -1.0f, 0.0f },
            { "Spotify / YouTube (-14, -1 dBTP)",        -14.0f, 1.0f, -1.0f, 0.0f },
            { "Amazon Music (-14, -2 dBTP)",             -14.0f, 1.0f, -2.0f, 0.0f },
            { "Custom",                                  -23.0f, 1.0f, -1.0f, 0.0f },
        };
        constexpr int numStandards = (int) std::size (standards);

        class LoudnessCheck : public Processor, private juce::Timer
        {
        public:
            LoudnessCheck() : Processor (info(), layout())
            {
                history.assign ((size_t) maxHistory, { -200.0f, -200.0f });
                startTimerHz (20);
            }

            static Info info()
            {
                Info i { "meter.loudness", "Loudness Check", "Metering & Analysis", "Pyramix Final Check",
                         "EBU R128 / ATSC / streaming loudness with pass-fail, true peak, PPM, VU, history" };
                i.hasInOut = false;
                i.width = 1040; i.height = 560;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                juce::StringArray names;
                for (auto& s : standards) names.add (s.name);
                l.add (choiceParam ("standard", "Standard", names, 0));
                l.add (floatParam ("target", "Custom target", { -40.0f, -5.0f, 0.1f }, -23.0f, [] (float v, int) { return juce::String (v, 1) + " LUFS"; }));
                l.add (floatParam ("tol", "Custom tolerance", { 0.0f, 5.0f, 0.1f }, 1.0f, [] (float v, int) { return "+/- " + juce::String (v, 1) + " LU"; }));
                l.add (floatParam ("maxTp", "Custom true-peak limit", { -10.0f, 0.0f, 0.1f }, -1.0f, [] (float v, int) { return juce::String (v, 1) + " dBTP"; }));
                l.add (boolParam ("playing", "Measure only while playing", true));
                l.add (choiceParam ("ppm", "PPM", { "Type I (DIN)", "Type I (Nordic)", "Type IIa (BBC)", "Type IIb (EBU)" }, 3));
                l.add (floatParam ("vuRef", "0 VU at", { -24.0f, 0.0f, 0.5f }, -18.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }));
                l.add (choiceParam ("span", "History", { "2 minutes", "10 minutes", "30 minutes", "1 hour", "2 hours" }, 0));
                l.add (choiceParam ("units", "Show", { "LUFS", "LU (relative to target)" }, 0));
                // Tonkori Immersive, phase 8: the layout whose BS.1770 weights apply (Auto: from the channel count)
                juce::StringArray layouts { "Auto (from the channel count)" };
                for (auto& p : tonkori::immersive::presets()) layouts.add (p.id);
                layouts.add ("Unweighted (every channel 1.0)");
                l.add (choiceParam ("layout", "Layout", layouts, 0));
                return l;
            }

            Standard current() const
            {
                const int i = juce::jlimit (0, numStandards - 1, (int) raw ("standard"));
                auto s = standards[i];
                if (i == numStandards - 1) { s.target = raw ("target"); s.tolerance = raw ("tol"); s.maxTp = raw ("maxTp"); }
                return s;
            }

            void prepare (double r, int, int ch) override
            {
                const int n = juce::jmin (ch, tonkori::loudness::LoudnessCore::maxChannels);
                core.prepare (r, n);
                // each layout's weights made here, so the audio thread only copies them
                layoutWeights.clear();
                layoutWeights.push_back (tonkori::immersive::loudnessWeightsForChannels (n));
                for (auto& p : tonkori::immersive::presets()) layoutWeights.push_back (tonkori::immersive::loudnessWeights (p));
                layoutWeights.push_back (std::vector<double> ((size_t) n, 1.0));
                weightsInUse = -1;
                applyLayout();
                meter.prepare (r, ch);
            }

            void applyLayout()
            {
                const int i = juce::jlimit (0, (int) layoutWeights.size() - 1, (int) raw ("layout"));
                if (i != weightsInUse && ! layoutWeights.empty())
                {
                    core.setWeights (layoutWeights[(size_t) i]);
                    weightsInUse = i;
                }
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                meter.process (io);
                bool measure = true;
                if (raw ("playing") > 0.5f)
                    if (auto* ph = getPlayHead())
                        if (auto pos = ph->getPosition()) measure = pos->getIsPlaying();
                if (! measure) return;
                applyLayout();
                core.process (io.getArrayOfReadPointers(), io.getNumChannels(), io.getNumSamples(), [this] (double ms, float tp)
                {
                    int s1, n1, s2, n2;
                    fifo.prepareToWrite (1, s1, n1, s2, n2);
                    if (n1 > 0) { blocks[(size_t) s1] = { ms, tp }; fifo.finishedWrite (1); }
                });
            }

            void resetMeasurement() { resetPending = true; }
            void pumpForTest() { timerCallback(); }

            // message thread state
            tonkori::loudness::LoudnessStats stats;
            struct Point { float m, s; };
            static constexpr int maxHistory = 72000;   // 2 hours of 100 ms
            std::vector<Point> history;
            int historyWrite = 0, historyCount = 0;
            MultiMeter meter;

            juce::String report() const
            {
                const auto st = current();
                const double I = stats.integrated(), tp = stats.truePeakDb(), smax = stats.maxShortTerm();
                const bool iOk = std::isfinite (I) && std::abs (I - st.target) <= st.tolerance + 1e-9;
                const bool tpOk = tp <= st.maxTp + 1e-9;
                const bool sOk = st.maxShort >= 0.0f || smax <= st.maxShort;
                juce::String r;
                r << "Tonkori DAW loudness report\n"
                  << "Date: " << juce::Time::getCurrentTime().toString (true, true) << "\n"
                  << "Standard: " << st.name << "\n"
                  << "Target: " << juce::String (st.target, 1) << " LUFS +/- " << juce::String (st.tolerance, 1) << " LU, true peak <= " << juce::String (st.maxTp, 1) << " dBTP\n"
                  << "Measured: " << juce::String (stats.seconds(), 1) << " s\n\n"
                  << "Integrated loudness: " << (std::isfinite (I) ? juce::String (I, 1) + " LUFS" : juce::String ("-")) << (iOk ? "   PASS" : "   FAIL") << "\n"
                  << "Loudness range: " << juce::String (stats.loudnessRange(), 1) << " LU\n"
                  << "True peak max: " << juce::String (tp, 1) << " dBTP" << (tpOk ? "   PASS" : "   FAIL") << "\n"
                  << "Momentary max: " << juce::String (stats.maxMomentary(), 1) << " LUFS\n"
                  << "Short-term max: " << juce::String (smax, 1) << " LUFS" << (st.maxShort < 0 ? (sOk ? "   PASS" : "   FAIL") : juce::String()) << "\n\n"
                  << "Overall: " << (iOk && tpOk && sOk ? "PASS" : "FAIL") << "\n";
                return r;
            }

            std::unique_ptr<juce::Component> createPanel() override;

        private:
            tonkori::loudness::LoudnessCore core;
            std::vector<std::vector<double>> layoutWeights;      // Auto, the presets, Unweighted
            int weightsInUse = -1;
            struct Block { double ms; float tp; };
            std::array<Block, 512> blocks {};
            juce::AbstractFifo fifo { 512 };
            std::atomic<bool> resetPending { false };

            void timerCallback() override
            {
                if (resetPending.exchange (false))
                {
                    stats.reset();
                    historyWrite = historyCount = 0;
                }
                int s1, n1, s2, n2;
                const int ready = fifo.getNumReady();
                fifo.prepareToRead (ready, s1, n1, s2, n2);
                auto take = [this] (int start, int n)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        stats.addSubBlock (blocks[(size_t) (start + i)].ms, blocks[(size_t) (start + i)].tp);
                        history[(size_t) historyWrite] = { (float) stats.momentary(), (float) stats.shortTerm() };
                        historyWrite = (historyWrite + 1) % maxHistory;
                        historyCount = juce::jmin (maxHistory, historyCount + 1);
                    }
                };
                take (s1, n1); take (s2, n2);
                fifo.finishedRead (n1 + n2); const auto st = current(); const double s = stats.shortTerm(); tell (0, std::isfinite (s) ? juce::jmin (-0.01, s) : -70.0); tell (1, st.target); tell (2, st.maxTp); tell (3, st.tolerance);
            }
        };

        //==============================================================================
        class BigReadout : public juce::Component
        {
        public:
            juce::String title, value, unit;
            juce::Colour chip = juce::Colours::transparentBlack;
            juce::String chipText;
            bool large = false;

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::panel);
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (col::line);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                auto in = r.reduced (10, 6);
                g.setColour (col::textDim);
                g.setFont (font (11.0f, true));
                g.drawText (title.toUpperCase(), in.removeFromTop (14), juce::Justification::centredLeft);
                if (chipText.isNotEmpty())
                {
                    // under the title, which it covered ("TRUE PEAK MAX")
                    const auto c = in.withTrimmedTop (3.0f).removeFromTop (14).removeFromRight (40);
                    g.setColour (chip);
                    g.fillRoundedRectangle (c, 4.0f);
                    g.setColour (col::onFill (chip));
                    g.setFont (font (10.0f, true));
                    g.drawText (chipText, c, juce::Justification::centred);
                }
                g.setColour (col::text);
                g.setFont (mono (large ? 34.0f : 22.0f, true));
                g.drawText (value, in, juce::Justification::centredLeft);
                g.setColour (col::textFaint);
                g.setFont (font (11.0f));
                g.drawText (unit, in, juce::Justification::bottomRight);
            }
        };

        class HistoryGraph : public juce::Component
        {
        public:
            explicit HistoryGraph (LoudnessCheck& p) : proc (p) {}

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::bg.darker (0.15f));
                g.fillRoundedRectangle (r, 5.0f);
                const auto st = proc.current();
                const bool rel = proc.raw ("units") > 0.5f;
                const float top = st.target + 12.0f, bottom = st.target - 24.0f;
                auto y = [&] (float lufs) { return r.getBottom() - (r.getHeight() - 4) * juce::jlimit (0.0f, 1.0f, (lufs - bottom) / (top - bottom)); };
                // target band
                g.setColour (col::play.withAlpha (0.10f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX(), y (st.target + st.tolerance), r.getRight(), y (st.target - st.tolerance)));
                g.setFont (mono (9.0f));
                for (float d = std::ceil (bottom / 6.0f) * 6.0f; d <= top; d += 6.0f)
                {
                    g.setColour (col::line.withAlpha (0.5f));
                    g.drawHorizontalLine (juce::roundToInt (y (d)), r.getX(), r.getRight());
                    g.setColour (col::textFaint);
                    g.drawText (rel ? tonkori::numbers::whole (d - st.target) : tonkori::numbers::whole (d), juce::Rectangle<float> (r.getX() + 3, y (d) - 11, 34, 10), juce::Justification::left);
                }
                g.setColour (col::accent.withAlpha (0.8f));
                g.drawHorizontalLine (juce::roundToInt (y (st.target)), r.getX(), r.getRight());

                static const int spans[] { 1200, 6000, 18000, 36000, 72000 };
                const int span = spans[juce::jlimit (0, 4, (int) proc.raw ("span"))];
                const int n = juce::jmin (proc.historyCount, span);
                if (n < 2) return;
                const int stride = juce::jmax (1, n / juce::jmax (1, getWidth()));
                juce::Path mPath, sPath;
                bool started = false;
                for (int i = 0; i < n; i += stride)
                {
                    const int k = (proc.historyWrite - n + i + LoudnessCheck::maxHistory) % LoudnessCheck::maxHistory;
                    const auto pt = proc.history[(size_t) k];
                    const float x = r.getX() + r.getWidth() * (float) (span - n + i) / (float) span;
                    const float ym = y (juce::jmax (bottom, pt.m)), ys = y (juce::jmax (bottom, pt.s));
                    if (! started) { mPath.startNewSubPath (x, r.getBottom()); sPath.startNewSubPath (x, ys); started = true; }
                    mPath.lineTo (x, ym);
                    sPath.lineTo (x, ys);
                }
                mPath.lineTo (r.getRight(), r.getBottom());
                mPath.closeSubPath();
                g.setColour (col::textDim.withAlpha (0.25f));
                g.fillPath (mPath);
                g.setColour (col::warn);
                g.strokePath (sPath, juce::PathStrokeType (1.6f));
                g.setColour (col::textFaint);
                g.drawText ("momentary (grey), short-term (amber)", r.reduced (6, 4), juce::Justification::topRight);
            }

        private:
            LoudnessCheck& proc;
        };

        class LoudnessPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit LoudnessPanel (LoudnessCheck& p)
                : proc (p), graph (p), gonio (p.meter),
                  standard (p, "standard"), ppmType (p, "ppm"), span (p, "span"), units (p, "units"), layoutChoice (p, "layout"),
                  playing (p, "playing", "Only while playing"),
                  target (p, "target", "Target"), tol (p, "tol", "Tolerance"), maxTp (p, "maxTp", "TP limit"), vuRef (p, "vuRef", "0 VU")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &integrated, &shortTerm, &momentary, &lra, &truePk, &mMax, &sMax,
                                                                          &graph, &gonio, &corr, &ppmBars, &vuBars, &tpBars, &standard, &ppmType, &span, &units, &layoutChoice, &playing,
                                                                          &target, &tol, &maxTp, &vuRef, &reset, &exportReport, &status })
                    addAndMakeVisible (c);
                integrated.title = "Integrated"; integrated.unit = "LUFS"; integrated.large = true;
                shortTerm.title = "Short-term"; momentary.title = "Momentary"; lra.title = "Loudness range"; lra.unit = "LU";
                truePk.title = "True peak max"; truePk.unit = "dBTP"; mMax.title = "M max"; sMax.title = "S max";
                for (auto* b : { &shortTerm, &momentary, &mMax, &sMax }) b->unit = "LUFS";
                ppmBars.labels = { "L", "R" }; vuBars.labels = { "L", "R" }; tpBars.labels = { "L", "R" };
                reset.setButtonText ("Reset");
                reset.onClick = [this] { proc.resetMeasurement(); };
                exportReport.setButtonText ("Save report...");
                exportReport.onClick = [this]
                {
                    chooser = std::make_shared<juce::FileChooser> ("Save the loudness report", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                                       .getChildFile ("Loudness report.txt"), "*.txt");
                    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
                    {
                        auto f = fc.getResult();
                        if (f != juce::File()) f.replaceWithText (proc.report());
                    });
                };
                status.setFont (font (11.0f));
                status.setColour (juce::Label::textColourId, col::textDim);
                timerCallback();
                startTimerHz (15);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (86);
                integrated.setBounds (top.removeFromLeft (230)); top.removeFromLeft (8);
                const int w = (top.getWidth() - 5 * 8) / 6;
                for (auto* b : { &shortTerm, &momentary, &lra, &truePk, &mMax, &sMax }) { b->setBounds (top.removeFromLeft (w)); top.removeFromLeft (8); }
                r.removeFromTop (8);

                auto controls = r.removeFromBottom (92);
                auto row = controls.removeFromTop (26);
                standard.setBounds (row.removeFromLeft (300)); row.removeFromLeft (8);
                playing.setBounds (row.removeFromLeft (140)); row.removeFromLeft (8);
                reset.setBounds (row.removeFromLeft (70)); row.removeFromLeft (8);
                exportReport.setBounds (row.removeFromLeft (120)); row.removeFromLeft (8);
                span.setBounds (row.removeFromLeft (110)); row.removeFromLeft (8);
                units.setBounds (row.removeFromLeft (180));
                controls.removeFromTop (4);
                auto knobs = controls.removeFromLeft (360);
                const int kw = knobs.getWidth() / 4;
                target.setBounds (knobs.removeFromLeft (kw)); tol.setBounds (knobs.removeFromLeft (kw)); maxTp.setBounds (knobs.removeFromLeft (kw)); vuRef.setBounds (knobs);
                controls.removeFromLeft (10);
                auto ppmRow = controls.removeFromTop (24);
                ppmType.setBounds (ppmRow.removeFromLeft (150)); ppmRow.removeFromLeft (8);
                layoutChoice.setBounds (ppmRow.removeFromLeft (240));            // the layout's BS.1770 weights (Tonkori Immersive)
                status.setBounds (controls);
                r.removeFromBottom (8);

                auto right = r.removeFromRight (300);
                auto meters = right.removeFromTop (right.getHeight() - 150).withTrimmedTop (16);
                const int mw = meters.getWidth() / 3;
                ppmBars.setBounds (meters.removeFromLeft (mw).reduced (2, 0));
                vuBars.setBounds (meters.removeFromLeft (mw).reduced (2, 0));
                tpBars.setBounds (meters.reduced (2, 0));
                right.removeFromTop (6);
                corr.setBounds (right.removeFromBottom (20));
                right.removeFromBottom (4);
                gonio.setBounds (right.withSizeKeepingCentre (juce::jmin (right.getWidth(), right.getHeight()), right.getHeight()));
                r.removeFromRight (8);
                graph.setBounds (r);
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (col::textFaint);
                g.setFont (font (10.0f, true));
                for (auto* b : { &ppmBars, &vuBars, &tpBars })
                {
                    const char* t = b == &ppmBars ? "PPM" : (b == &vuBars ? "VU" : "TRUE PEAK");
                    g.drawText (t, b->getBounds().withHeight (12).translated (0, -13), juce::Justification::centred);
                }
            }

        private:
            LoudnessCheck& proc;
            BigReadout integrated, shortTerm, momentary, lra, truePk, mMax, sMax;
            HistoryGraph graph;
            Goniometer gonio;
            CorrelationBar corr;
            BarMeters ppmBars, vuBars, tpBars;
            Choice standard, ppmType, span, units, layoutChoice;
            Toggle playing;
            Knob target, tol, maxTp, vuRef;
            juce::TextButton reset, exportReport;
            juce::Label status;
            std::shared_ptr<juce::FileChooser> chooser;
            std::vector<float> ppm { -120, -120 }, tpk { -120, -120 }, tpHold { -120, -120 };

            static juce::String fmt (double v) { return std::isfinite (v) && v > -199.0 ? juce::String (v, 1) : juce::String ("-"); }

            void timerCallback() override
            {
                const auto st = proc.current();
                const bool rel = proc.raw ("units") > 0.5f;
                auto show = [&] (double lufs) { return std::isfinite (lufs) && lufs > -199 ? juce::String (rel ? lufs - st.target : lufs, 1) : juce::String ("-"); };
                const auto& s = proc.stats;
                const double I = s.integrated(), tp = s.truePeakDb();
                integrated.value = show (I);
                integrated.unit = rel ? "LU" : "LUFS";
                const bool hasI = std::isfinite (I) && s.seconds() > 3.0;
                integrated.chipText = ! hasI ? juce::String() : (std::abs (I - st.target) <= st.tolerance ? "PASS" : (I > st.target ? "HIGH" : "LOW"));
                integrated.chip = integrated.chipText == "PASS" ? col::play.darker (0.2f) : col::record;
                shortTerm.value = show (s.shortTerm()); momentary.value = show (s.momentary());
                lra.value = s.seconds() > 3.0 ? juce::String (s.loudnessRange(), 1) : "-";
                truePk.value = fmt (tp);
                truePk.chipText = s.seconds() > 0.5 ? (tp <= st.maxTp ? "PASS" : "OVER") : juce::String();
                truePk.chip = tp <= st.maxTp ? col::play.darker (0.2f) : col::record;
                mMax.value = show (s.maxMomentary());
                sMax.value = show (s.maxShortTerm());
                sMax.chipText = st.maxShort < 0 && s.seconds() > 3.0 ? (s.maxShortTerm() <= st.maxShort ? "PASS" : "OVER") : juce::String();
                sMax.chip = s.maxShortTerm() <= st.maxShort ? col::play.darker (0.2f) : col::record;
                for (auto* b : { &integrated, &shortTerm, &momentary, &lra, &truePk, &mMax, &sMax }) b->repaint();
                graph.repaint();
                gonio.refresh();
                corr.set (proc.meter.correlation.load());

                const int ppmSel = (int) proc.raw ("ppm");
                const auto ppmScale = ppmSel == 0 ? tm::Scale::ppmTypeI : (ppmSel == 1 ? tm::Scale::ppmNordic : (ppmSel == 2 ? tm::Scale::ppmBbc : tm::Scale::ppmEbu));
                const float ref = proc.raw ("vuRef");
                std::vector<float> vu (2);
                for (int c = 0; c < 2; ++c)
                {
                    ppm[(size_t) c] = proc.meter.readDb (ppmScale, juce::jmin (c, proc.meter.channelCount.load() - 1));
                    vu[(size_t) c] = proc.meter.readDb (tm::Scale::vu, juce::jmin (c, proc.meter.channelCount.load() - 1)) - ref;
                    const float t = proc.meter.readDb (tm::Scale::truePeak, juce::jmin (c, proc.meter.channelCount.load() - 1));
                    tpk[(size_t) c] = juce::jmax (t, tpk[(size_t) c] - 0.8f);
                    tpHold[(size_t) c] = juce::jmax (tpHold[(size_t) c], t);
                }
                ppmBars.minDb = -50; ppmBars.maxDb = 0; ppmBars.warnDb = -9; ppmBars.overDb = 0; ppmBars.markDb = ref;
                ppmBars.set (ppm, {});
                vuBars.minDb = -20; vuBars.maxDb = 3; vuBars.warnDb = 0; vuBars.overDb = 3; vuBars.markDb = 0;
                vuBars.set (vu, {});
                tpBars.minDb = -30; tpBars.maxDb = 3; tpBars.warnDb = st.maxTp - 3; tpBars.overDb = st.maxTp; tpBars.markDb = st.maxTp;
                tpBars.set (tpk, tpHold);
                status.setText ("Measured " + juce::String (s.seconds(), 1) + " s" + (proc.raw ("playing") > 0.5f ? " (while playing)" : ""), juce::dontSendNotification);
                const bool custom = (int) proc.raw ("standard") == numStandards - 1;
                for (auto* k : { &target, &tol, &maxTp }) { k->setEnabled (custom); k->setAlpha (custom ? 1.0f : 0.4f); }
            }
        };

        std::unique_ptr<juce::Component> LoudnessCheck::createPanel() { return std::make_unique<LoudnessPanel> (*this); }
    }

    std::unique_ptr<Processor> makeLoudnessCheck() { return std::make_unique<LoudnessCheck>(); }
    Info loudnessCheckInfo() { return LoudnessCheck::info(); }
    juce::String loudnessReportForTest (Processor& p) { if (auto* l = dynamic_cast<LoudnessCheck*> (&p)) return l->report(); return {}; }
    void loudnessPumpForTest (Processor& p) { if (auto* l = dynamic_cast<LoudnessCheck*> (&p)) l->pumpForTest(); }
}
