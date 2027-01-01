#include "MeterKit.h"
#include "FxProcessors.h"
#include "dsp/Filters.h"

/*  Meters (they pass the audio through untouched):
      Level Meter     peak + VU + dynamics bars (Pyramix VU/Peak), or any PPM / K / RMS scale
      Phase Scope     goniometer or stereo meter, correlation, any channel pair (Phase Oscilloscope)
      Surround Meter  bars and a 360-degree level picture by speaker layer, phase of any pair
      Modulometer     quasi-peak with a mechanical needle (mass, acceleration, return)
      DC Meter        DC offset per channel, with an optional DC filter
      Wordlength      the word length actually used, bit by bit (16 / 24 / float) */

namespace tonkori::fx
{
    namespace
    {
        Info meterInfo (const char* id, const char* name, const char* equiv, const char* blurb, int w, int h)
        {
            Info i { id, name, "Metering & Analysis", equiv, blurb };
            i.hasInOut = false;
            i.width = w; i.height = h;
            return i;
        }

        Info levelMeterInfo() { return meterInfo ("meter.level", "Level Meter", "Pyramix VU/Peak meter", "Peak, VU and their difference; or PPM, K-System, RMS", 660, 420); }
        Info phaseScopeInfo() { return meterInfo ("meter.phase", "Phase Scope", "Pyramix Phase Oscilloscope", "Goniometer or stereo meter, correlation; any channel pair", 660, 460); }
        Info surroundMeterInfo() { return meterInfo ("meter.surround", "Surround Meter", "Pyramix Surround Meter", "Levels around the room by speaker layer; phase of any pair", 760, 460); }
        Info modulometerInfo() { return meterInfo ("meter.modulometer", "Modulometer", "Pyramix Modulometer", "Quasi-peak with a mechanical needle (tape-machine style)", 700, 330); }
        Info dcMeterInfo() { return meterInfo ("meter.dc", "DC Meter", "Pyramix DC meter", "DC offset per channel; optional DC filter", 660, 300); }
        Info wordlengthMeterInfo() { return meterInfo ("meter.wordlength", "Wordlength Meter", "Pyramix Wordlength meter", "The word length actually used, bit by bit", 640, 300); }

        juce::StringArray pairChoices()
        {
            juce::StringArray s;
            for (int i = 1; i <= 16; ++i) s.add ("Channel " + juce::String (i));
            return s;
        }

        //==============================================================================
        class LevelMeter : public Processor, private juce::Timer
        {
        public:
            LevelMeter() : Processor (levelMeterInfo (), layout())
            {
                startTimerHz (30);
            }

            static Layout layout()
            {
                Layout l;
                juce::StringArray scales { "Peak + VU + dynamics" };
                scales.addArray (tm::scaleNames());
                l.add (choiceParam ("scale", "Scale", scales, 0));
                l.add (floatParam ("ref", "0 VU at", { -24.0f, 0.0f, 0.5f }, -18.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }));
                l.add (floatParam ("peakRel", "Peak return", { 1.0f, 60.0f, 0.5f }, 16.0f, [] (float v, int) { return juce::String (v, 1) + " dB/s"; }));
                l.add (floatParam ("hold", "Peak hold", { 0.0f, 20.0f, 0.5f }, 2.0f, [] (float v, int) { return v >= 19.9f ? juce::String ("until reset") : juce::String (v, 1) + " s"; }));
                l.add (choiceParam ("range", "Range", { "60 dB", "40 dB", "90 dB", "24 dB" }, 0));
                return l;
            }

            void prepare (double r, int, int ch) override { meter.prepare (r, ch); }
            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io) { meter.process (io); }
            std::unique_ptr<juce::Component> createPanel() override;

            MultiMeter meter;
            // display state (message thread)
            std::vector<float> peakDb, holdDb, vuDb, maxDb;
            std::vector<double> holdUntil;

        private:
            void timerCallback() override
            {
                const int n = meter.channelCount.load();
                peakDb.resize ((size_t) n, -120.0f); holdDb.resize ((size_t) n, -120.0f); vuDb.resize ((size_t) n, -120.0f);
                maxDb.resize ((size_t) n, -120.0f); holdUntil.resize ((size_t) n, 0.0);
                const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const float rel = raw ("peakRel") / 30.0f, hold = raw ("hold");
                const int sc = (int) raw ("scale");
                for (int c = 0; c < n; ++c)
                {
                    const float pk = sc == 0 ? meter.readDb (tm::Scale::digitalPeak, c) : meter.readDb ((tm::Scale) (sc - 1), c);
                    const float v = meter.readDb (tm::Scale::vu, c);
                    peakDb[(size_t) c] = juce::jmax (pk, peakDb[(size_t) c] - rel);
                    vuDb[(size_t) c] = v;
                    maxDb[(size_t) c] = juce::jmax (maxDb[(size_t) c], pk);
                    if (pk >= holdDb[(size_t) c] || (hold < 19.9f && now > holdUntil[(size_t) c])) { holdDb[(size_t) c] = pk; holdUntil[(size_t) c] = now + hold; }
                    if (c < 4) { tell (c, peakDb[(size_t) c]); tell (4 + c, v); }
                }
            }
        };

        class LevelPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit LevelPanel (LevelMeter& m) : proc (m), scale (m, "scale"), range (m, "range"), ref (m, "ref", "0 VU"), rel (m, "peakRel", "Return"), hold (m, "hold", "Hold")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &bars, &dyn, &scale, &range, &ref, &rel, &hold, &readout, &resetMax }) addAndMakeVisible (c);
                readout.setFont (mono (11.0f));
                readout.setColour (juce::Label::textColourId, col::text);
                resetMax.setButtonText ("Reset max");
                resetMax.onClick = [this] { std::fill (proc.maxDb.begin(), proc.maxDb.end(), -120.0f); std::fill (proc.holdDb.begin(), proc.holdDb.end(), -120.0f); };
                dyn.minDb = 0; dyn.maxDb = 30; dyn.warnDb = 20; dyn.overDb = 40; dyn.unit = "dB";
                startTimerHz (30);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto side = r.removeFromRight (180);
                scale.setBounds (side.removeFromTop (24)); side.removeFromTop (6);
                range.setBounds (side.removeFromTop (24)); side.removeFromTop (6);
                auto k = side.removeFromTop (86);
                ref.setBounds (k.removeFromLeft (60)); rel.setBounds (k.removeFromLeft (60)); hold.setBounds (k);
                side.removeFromTop (6);
                resetMax.setBounds (side.removeFromTop (24));
                side.removeFromTop (6);
                readout.setBounds (side);
                r.removeFromRight (8);
                const bool pvd = (int) proc.raw ("scale") == 0;
                if (pvd) { dyn.setVisible (true); dyn.setBounds (r.removeFromRight (90)); r.removeFromRight (6); }
                else dyn.setVisible (false);
                bars.setBounds (r);
            }

        private:
            LevelMeter& proc;
            BarMeters bars, dyn;
            Choice scale, range;
            Knob ref, rel, hold;
            juce::Label readout;
            juce::TextButton resetMax;
            int lastScale = -1;

            void timerCallback() override
            {
                const int sc = (int) proc.raw ("scale");
                if (sc != lastScale) { lastScale = sc; resized(); }
                static const float ranges[] { 60, 40, 90, 24 };
                const float rangeDb = ranges[juce::jlimit (0, 3, (int) proc.raw ("range"))];
                const float refDb = proc.raw ("ref");
                const int n = (int) proc.peakDb.size();
                bars.labels = channelLabels (proc.getBus (false, 0) != nullptr ? proc.getBus (false, 0)->getCurrentLayout() : juce::AudioChannelSet::stereo(), n);
                if (sc == 0 || sc == 1 || sc == 2)
                {
                    bars.maxDb = 0; bars.minDb = -rangeDb; bars.warnDb = refDb + 9.0f; bars.overDb = -0.1f; bars.markDb = refDb;
                    bars.set (proc.peakDb, proc.holdDb, sc == 0 ? proc.vuDb : std::vector<float> {});
                }
                else
                {
                    // scales relative to their zero mark
                    const auto s = (tm::Scale) (sc - 1);
                    const float zero = tm::scaleZeroDbfs (s, refDb);
                    std::vector<float> rel (proc.peakDb.size()), hold (proc.holdDb.size());
                    for (size_t i = 0; i < rel.size(); ++i) { rel[i] = proc.peakDb[i] - zero; hold[i] = proc.holdDb[i] - zero; }
                    bars.maxDb = juce::jmin (12.0f, -zero); bars.minDb = bars.maxDb - rangeDb; bars.warnDb = 0.0f; bars.overDb = juce::jmin (-zero - 0.1f, 9.0f); bars.markDb = 0.0f;
                    bars.set (rel, hold);
                }
                if (dyn.isVisible())
                {
                    std::vector<float> d (proc.peakDb.size());
                    for (size_t i = 0; i < d.size(); ++i) d[i] = proc.vuDb[i] > -100.0f ? juce::jmax (0.0f, proc.peakDb[i] - proc.vuDb[i]) : 0.0f;
                    dyn.labels = bars.labels;
                    dyn.set (d, {});
                }
                juce::String t;
                for (int c = 0; c < n; ++c)
                    t << (c < bars.labels.size() ? bars.labels[c] : juce::String (c + 1)) << "  max " << juce::String (proc.maxDb[(size_t) c], 1)
                      << "  VU " << juce::String (proc.vuDb[(size_t) c] - refDb, 1) << "\n";
                readout.setText (t, juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> LevelMeter::createPanel() { return std::make_unique<LevelPanel> (*this); }

        //==============================================================================
        class PhaseScope : public Processor
        {
        public:
            PhaseScope() : Processor (phaseScopeInfo (), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("mode", "Display", { "Phase oscilloscope", "Stereo meter" }, 0));
                l.add (boolParam ("lines", "Interpolate", false));
                l.add (choiceParam ("a", "Left channel", pairChoices(), 0));
                l.add (choiceParam ("b", "Right channel", pairChoices(), 1));
                return l;
            }

            void prepare (double r, int, int ch) override { meter.prepare (r, ch); }
            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                meter.pairA = (int) raw ("a"); meter.pairB = (int) raw ("b");
                meter.process (io);
            }
            std::unique_ptr<juce::Component> createPanel() override;
            MultiMeter meter;
        };

        class PhasePanel : public juce::Component, private juce::Timer
        {
        public:
            explicit PhasePanel (PhaseScope& p) : proc (p), gonio (p.meter), mode (p, "mode"), a (p, "a"), b (p, "b"), lines (p, "lines", "Interpolate")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &gonio, &corr, &bars, &mode, &a, &b, &lines }) addAndMakeVisible (c);
                startTimerHz (30);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (24);
                mode.setBounds (top.removeFromLeft (170)); top.removeFromLeft (6);
                a.setBounds (top.removeFromLeft (110)); top.removeFromLeft (4);
                b.setBounds (top.removeFromLeft (110)); top.removeFromLeft (6);
                lines.setBounds (top.removeFromLeft (100));
                r.removeFromTop (8);
                corr.setBounds (r.removeFromBottom (22));
                r.removeFromBottom (6);
                bars.setBounds (r.removeFromRight (80));
                r.removeFromRight (6);
                gonio.setBounds (r);
            }
        private:
            PhaseScope& proc;
            Goniometer gonio;
            CorrelationBar corr;
            BarMeters bars;
            Choice mode, a, b;
            Toggle lines;
            std::vector<float> pk { -120, -120 };

            void timerCallback() override
            {
                gonio.mode = (int) proc.raw ("mode");
                gonio.lines = proc.raw ("lines") > 0.5f;
                gonio.refresh();
                corr.set (proc.meter.correlation.load());
                const int ia = (int) proc.raw ("a"), ib = (int) proc.raw ("b");
                pk[0] = juce::jmax (proc.meter.readDb (tm::Scale::digitalPeak, juce::jmin (ia, MultiMeter::maxCh - 1)), pk[0] - 0.8f);
                pk[1] = juce::jmax (proc.meter.readDb (tm::Scale::digitalPeak, juce::jmin (ib, MultiMeter::maxCh - 1)), pk[1] - 0.8f);
                bars.labels = { juce::String (ia + 1), juce::String (ib + 1) };
                bars.set (pk, {});
            }
        };

        std::unique_ptr<juce::Component> PhaseScope::createPanel() { return std::make_unique<PhasePanel> (*this); }

        //==============================================================================
        class SurroundMeter : public Processor
        {
        public:
            SurroundMeter() : Processor (surroundMeterInfo (), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("scale", "Scale", { "Peak", "RMS", "VU" }, 1));
                l.add (boolParam ("top", "Top layer", true));
                l.add (boolParam ("mid", "Ear layer", true));
                l.add (boolParam ("bottom", "Bottom layer", true));
                l.add (choiceParam ("a", "Phase pair A", pairChoices(), 0));
                l.add (choiceParam ("b", "Phase pair B", pairChoices(), 1));
                return l;
            }

            void prepare (double r, int, int ch) override { meter.prepare (r, ch); }
            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                meter.pairA = (int) raw ("a"); meter.pairB = (int) raw ("b");
                meter.process (io);
            }
            std::unique_ptr<juce::Component> createPanel() override;
            MultiMeter meter;
        };

        /** Azimuth (deg, 0 = front, + right) and layer (-1 bottom, 0 ear, 1 top) of a channel type. */
        inline bool speakerPosition (juce::AudioChannelSet::ChannelType t, float& az, int& layer)
        {
            using CS = juce::AudioChannelSet;
            layer = 0;
            switch (t)
            {
                case CS::left: az = -30; return true;           case CS::right: az = 30; return true;
                case CS::centre: az = 0; return true;
                case CS::leftSurround: az = -110; return true;  case CS::rightSurround: az = 110; return true;
                case CS::leftSurroundSide: az = -90; return true; case CS::rightSurroundSide: az = 90; return true;
                case CS::leftSurroundRear: az = -150; return true; case CS::rightSurroundRear: az = 150; return true;
                case CS::centreSurround: az = 180; return true;
                case CS::leftCentre: az = -15; return true;     case CS::rightCentre: az = 15; return true;
                case CS::wideLeft: az = -60; return true;       case CS::wideRight: az = 60; return true;
                case CS::topFrontLeft: az = -45; layer = 1; return true;  case CS::topFrontRight: az = 45; layer = 1; return true;
                case CS::topFrontCentre: az = 0; layer = 1; return true;
                case CS::topRearLeft: az = -135; layer = 1; return true;  case CS::topRearRight: az = 135; layer = 1; return true;
                case CS::topRearCentre: az = 180; layer = 1; return true;
                case CS::topSideLeft: az = -90; layer = 1; return true;   case CS::topSideRight: az = 90; layer = 1; return true;
                case CS::topMiddle: az = 0; layer = 1; return true;
                case CS::bottomFrontLeft: az = -45; layer = -1; return true; case CS::bottomFrontRight: az = 45; layer = -1; return true;
                case CS::bottomFrontCentre: az = 0; layer = -1; return true;
                default: return false;
            }
        }

        class Radar : public juce::Component
        {
        public:
            struct Spk { float az; int layer; float db; juce::String name; };
            std::vector<Spk> speakers;
            bool showLayer[3] { true, true, true };

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::bg.darker (0.2f));
                g.fillRoundedRectangle (r, 5.0f);
                const auto c = r.getCentre();
                const float R = juce::jmin (r.getWidth(), r.getHeight()) * 0.42f;
                // auto ranging: the loudest speaker reaches the outer ring, 40 dB below is the centre
                float top = -120;
                for (auto& s : speakers) top = juce::jmax (top, s.db);
                const float lo = top - 40.0f;
                g.setColour (col::line);
                for (int k = 1; k <= 4; ++k) g.drawEllipse (c.x - R * k / 4, c.y - R * k / 4, R * k / 2, R * k / 2, 0.7f);
                g.setColour (col::textFaint);
                g.setFont (mono (9.0f));
                g.drawText (tonkori::numbers::whole (top) + " dB", juce::Rectangle<float> (c.x + 4, c.y - R - 12, 60, 11), juce::Justification::left);
                const juce::Colour layerCol[3] { juce::Colour (0xff6fae5e), juce::Colour (0xffe8a23a), juce::Colour (0xffe5484d) };   // bottom, ear, top
                for (int layer = -1; layer <= 1; ++layer)
                {
                    if (! showLayer[layer + 1]) continue;
                    std::vector<const Spk*> ss;
                    for (auto& s : speakers) if (s.layer == layer) ss.push_back (&s);
                    if (ss.empty()) continue;
                    std::sort (ss.begin(), ss.end(), [] (const Spk* a, const Spk* b) { return a->az < b->az; });
                    juce::Path p;
                    for (size_t i = 0; i < ss.size(); ++i)
                    {
                        const float len = R * juce::jlimit (0.0f, 1.0f, (ss[i]->db - lo) / 40.0f);
                        const float a = ss[i]->az * juce::MathConstants<float>::pi / 180.0f;
                        const juce::Point<float> q (c.x + len * std::sin (a), c.y - len * std::cos (a));
                        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
                    }
                    p.closeSubPath();
                    g.setColour (layerCol[layer + 1].withAlpha (0.25f));
                    g.fillPath (p);
                    g.setColour (layerCol[layer + 1]);
                    g.strokePath (p, juce::PathStrokeType (1.5f));
                    for (auto* s : ss)
                    {
                        const float a = s->az * juce::MathConstants<float>::pi / 180.0f;
                        const juce::Point<float> q (c.x + (R + 14) * std::sin (a), c.y - (R + 14) * std::cos (a));
                        g.setFont (font (10.0f, true));
                        plated (g, s->name, juce::Rectangle<float> (q.x - 16, q.y - 6, 32, 12), juce::Justification::centred, layerCol[layer + 1], col::bg);
                    }
                }
            }
        };

        class SurroundPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit SurroundPanel (SurroundMeter& m) : proc (m), scale (m, "scale"), a (m, "a"), b (m, "b"),
                                                       top (m, "top", "Top"), mid (m, "mid", "Ear"), bottom (m, "bottom", "Bottom")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &radar, &bars, &corr, &scale, &a, &b, &top, &mid, &bottom, &lfe }) addAndMakeVisible (c);
                lfe.setFont (mono (11.0f));
                lfe.setColour (juce::Label::textColourId, col::textDim);
                startTimerHz (25);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto row = r.removeFromTop (24);
                scale.setBounds (row.removeFromLeft (100)); row.removeFromLeft (8);
                top.setBounds (row.removeFromLeft (56)); row.removeFromLeft (4);
                mid.setBounds (row.removeFromLeft (56)); row.removeFromLeft (4);
                bottom.setBounds (row.removeFromLeft (64)); row.removeFromLeft (12);
                a.setBounds (row.removeFromLeft (110)); row.removeFromLeft (4);
                b.setBounds (row.removeFromLeft (110));
                r.removeFromTop (8);
                auto left = r.removeFromLeft (360);
                corr.setBounds (left.removeFromBottom (22)); left.removeFromBottom (4);
                lfe.setBounds (left.removeFromBottom (18));
                radar.setBounds (left);
                r.removeFromLeft (8);
                bars.setBounds (r);
            }
        private:
            SurroundMeter& proc;
            Radar radar;
            BarMeters bars;
            CorrelationBar corr;
            Choice scale, a, b;
            Toggle top, mid, bottom;
            juce::Label lfe;
            std::vector<float> lv;

            void timerCallback() override
            {
                const int n = proc.meter.channelCount.load();
                const auto set = proc.getBus (false, 0) != nullptr ? proc.getBus (false, 0)->getCurrentLayout() : juce::AudioChannelSet::stereo();
                const int sc = (int) proc.raw ("scale");
                lv.resize ((size_t) n, -120.0f);
                radar.speakers.clear(); std::array<float, 16> lamps; lamps.fill (-120.0f);
                juce::String lfeText;
                for (int c = 0; c < n; ++c)
                {
                    const float v = proc.meter.readDb (sc == 0 ? tm::Scale::digitalPeak : (sc == 1 ? tm::Scale::rms : tm::Scale::vu), c);
                    lv[(size_t) c] = sc == 0 ? juce::jmax (v, lv[(size_t) c] - 1.0f) : v;
                    float az; int layer;
                    const auto t = set.getTypeOfChannel (c);
                    if (t == juce::AudioChannelSet::LFE || t == juce::AudioChannelSet::LFE2) lfeText << "LFE " << juce::String (lv[(size_t) c], 1) << " dB  ";
                    else if (speakerPosition (t, az, layer))
                        radar.speakers.push_back ({ az, layer, lv[(size_t) c], juce::AudioChannelSet::getAbbreviatedChannelTypeName (t) });
                    else if (n <= 2)
                        radar.speakers.push_back ({ c == 0 ? -30.0f : 30.0f, 0, lv[(size_t) c], c == 0 ? "L" : "R" });
                }
                // (the lamps of its figure: eight at the ear, every 45 degrees from the front; four above; four below)
                for (auto& s : radar.speakers) { const int k = s.layer == 0 ? ((juce::roundToInt (s.az / 45.0f) + 8) & 7) : (s.layer > 0 ? 8 : 12) + ((juce::roundToInt ((s.az - 45.0f) / 90.0f) + 4) & 3); auto& l = lamps[(size_t) k]; l = juce::jmax (l, s.db); }
                for (int k = 0; k < 16; ++k) proc.tell (k, juce::jmin (-0.01f, lamps[(size_t) k]));
                radar.showLayer[0] = proc.raw ("bottom") > 0.5f; radar.showLayer[1] = proc.raw ("mid") > 0.5f; radar.showLayer[2] = proc.raw ("top") > 0.5f;
                radar.repaint();
                bars.labels = channelLabels (set, n);
                bars.markDb = -18.0f;
                bars.set (lv, {});
                lfe.setText (lfeText, juce::dontSendNotification);
                corr.set (proc.meter.correlation.load());
            }
        };

        std::unique_ptr<juce::Component> SurroundMeter::createPanel() { return std::make_unique<SurroundPanel> (*this); }

        //==============================================================================
        class Modulometer : public Processor
        {
        public:
            Modulometer() : Processor (modulometerInfo (), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("release", "Return", { 2.0f, 60.0f, 0.1f }, 13.3f, [] (float v, int) { return juce::String (v, 1) + " dB/s"; }));
                l.add (floatParam ("accel", "Acceleration", logRange (50.0f, 10000.0f, 1000.0f), 1500.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " dB/s2"; }));
                l.add (floatParam ("ref", "0 dB at", { -24.0f, 0.0f, 0.5f }, -9.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }));
                l.add (floatParam ("integ", "Integration", logRange (0.1f, 50.0f, 5.0f), 5.0f, msText, "ms"));
                l.add (floatParam ("fps", "Refresh", { 10.0f, 60.0f, 1.0f }, 40.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " fps"; }));
                return l;
            }

            void prepare (double r, int, int ch) override
            {
                numCh = juce::jmin (ch, 8);
                for (auto& q : qp) q = 0;
                fs = r;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const double k = 1.0 - std::exp (-1.0 / (raw ("integ") * 0.001 * fs));
                const int n = io.getNumSamples();
                for (int c = 0; c < juce::jmin (numCh, io.getNumChannels()); ++c)
                {
                    const T* d = io.getReadPointer (c);
                    double q = qp[(size_t) c], mx = 0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = std::abs ((double) d[i]);
                        if (x > q) q += (x - q) * k;       // charge (integration)
                        mx = juce::jmax (mx, q);
                        q *= 0.99999;                       // the needle model does the return
                    }
                    qp[(size_t) c] = q;
                    float cur = level[(size_t) c].load();
                    if ((float) mx > cur) level[(size_t) c] = (float) mx;
                }
                channels = juce::jmin (numCh, io.getNumChannels());
            }

            std::unique_ptr<juce::Component> createPanel() override;
            std::array<std::atomic<float>, 8> level {};
            std::atomic<int> channels { 2 };

        private:
            int numCh = 2;
            double fs = 48000;
            std::array<double, 8> qp {};
        };

        /** One needle face: scale -40 .. +6 dB on an arc, % of modulation inside. */
        class NeedleFace : public juce::Component
        {
        public:
            float posDb = -60.0f;
            juce::String name;

            static float angleFor (float db)
            {
                // non-linear like a real meter: more room near 0 dB
                const float t = juce::jlimit (0.0f, 1.0f, std::pow ((juce::jlimit (-40.0f, 6.0f, db) + 40.0f) / 46.0f, 1.6f));
                return juce::jmap (t, -0.80f, 0.80f) * juce::MathConstants<float>::halfPi;
            }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (4);
                g.setColour (juce::Colour (0xfff1ead8));
                g.fillRoundedRectangle (r, 8.0f);
                g.setColour (col::lineStrong);
                g.drawRoundedRectangle (r, 8.0f, 1.0f);
                const juce::Point<float> pivot (r.getCentreX(), r.getBottom() - 16);
                const float R = juce::jmin (r.getWidth() * 0.46f, r.getHeight() - 30);
                const juce::Colour ink (0xff2a2a2a), red (0xffc0392b);
                for (float d : { -40.0f, -30.0f, -20.0f, -15.0f, -10.0f, -6.0f, -3.0f, 0.0f, 3.0f, 6.0f })
                {
                    const float a = angleFor (d);
                    const juce::Point<float> p1 (pivot.x + R * std::sin (a), pivot.y - R * std::cos (a));
                    const juce::Point<float> p2 (pivot.x + (R - 10) * std::sin (a), pivot.y - (R - 10) * std::cos (a));
                    g.setColour (d > 0 ? red : ink);
                    g.drawLine ({ p1, p2 }, 1.5f);
                    g.setFont (font (10.0f, d == 0));
                    const juce::Point<float> t (pivot.x + (R + 10) * std::sin (a), pivot.y - (R + 10) * std::cos (a));
                    g.drawText (d > 0 ? "+" + juce::String ((int) d) : juce::String ((int) d), juce::Rectangle<float> (t.x - 14, t.y - 7, 28, 14), juce::Justification::centred);
                }
                // red zone arc
                juce::Path zone;
                zone.addCentredArc (pivot.x, pivot.y, R - 3, R - 3, 0, angleFor (0), angleFor (6), true);
                g.setColour (red);
                g.strokePath (zone, juce::PathStrokeType (4.0f));
                g.setColour (ink.withAlpha (0.6f));
                g.setFont (font (11.0f, true));
                g.drawText (name, r.removeFromBottom (18).translated (0, -4).reduced (12, 0), juce::Justification::centredLeft);      // (in the corner: the pivot stands in the middle)
                // needle
                const float a = angleFor (posDb);
                g.setColour (ink);
                g.drawLine (pivot.x, pivot.y, pivot.x + (R + 4) * std::sin (a), pivot.y - (R + 4) * std::cos (a), 2.0f);
                g.fillEllipse (pivot.x - 5, pivot.y - 5, 10, 10);
            }
        };

        class ModulometerPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit ModulometerPanel (Modulometer& m) : proc (m), s ("Ballistics")
            {
                addAndMakeVisible (s);
                for (int i = 0; i < 2; ++i) { addAndMakeVisible (faces[(size_t) i]); faces[(size_t) i].name = i == 0 ? "LEFT" : "RIGHT"; }
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (m, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                g = { k ("release", "Return"), k ("accel", "Acceleration"), k ("ref", "0 dB at"), k ("integ", "Integration"), k ("fps", "Refresh") };
                startTimerHz (40);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto bottom = r.removeFromBottom (110);
                layoutSection (s, bottom, g);
                r.removeFromBottom (8);
                faces[0].setBounds (r.removeFromLeft (r.getWidth() / 2 - 4));
                r.removeFromLeft (8);
                faces[1].setBounds (r);
            }
        private:
            Modulometer& proc;
            std::array<NeedleFace, 2> faces;
            Section s;
            juce::OwnedArray<Knob> knobs;
            std::vector<juce::Component*> g;
            std::array<double, 2> pos { -60, -60 }, vel { 0, 0 };
            double last = 0;
            int fps = 40;

            void timerCallback() override
            {
                const int wantFps = juce::roundToInt (proc.raw ("fps"));
                if (wantFps != fps) { fps = wantFps; startTimerHz (fps); }
                const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const double dt = last > 0 ? juce::jlimit (0.001, 0.1, now - last) : 1.0 / fps;
                last = now;
                const double rel = proc.raw ("release"), acc = proc.raw ("accel"), ref = proc.raw ("ref");
                for (int c = 0; c < 2; ++c)
                {
                    const float lin = proc.level[(size_t) juce::jmin (c, proc.channels.load() - 1)].exchange (0.0f);
                    const double target = juce::Decibels::gainToDecibels ((double) lin, -80.0) - ref;
                    // needle: spring towards the target, acceleration limited, return speed limited
                    double a = 400.0 * (target - pos[(size_t) c]) - 30.0 * vel[(size_t) c];
                    a = juce::jlimit (-acc, acc, a);
                    vel[(size_t) c] += a * dt;
                    if (vel[(size_t) c] < -rel) vel[(size_t) c] = -rel;
                    pos[(size_t) c] = juce::jlimit (-60.0, 10.0, pos[(size_t) c] + vel[(size_t) c] * dt);
                    faces[(size_t) c].posDb = (float) pos[(size_t) c]; proc.tell (c, pos[(size_t) c]);
                    faces[(size_t) c].repaint();
                }
            }
        };

        std::unique_ptr<juce::Component> Modulometer::createPanel() { return std::make_unique<ModulometerPanel> (*this); }

        //==============================================================================
        class DcMeter : public Processor
        {
        public:
            DcMeter() : Processor (dcMeterInfo (), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("time", "Averaging", { "1 second", "10 seconds", "Since reset" }, 0));
                l.add (choiceParam ("unit", "Show as", { "Percent of full scale", "dBFS", "24-bit steps", "16-bit steps" }, 0));
                l.add (boolParam ("remove", "Remove DC (2 Hz filter)", false));
                return l;
            }

            void prepare (double r, int, int ch) override
            {
                numCh = juce::jmin (ch, MultiMeter::maxCh);
                fs = r;
                for (auto& m : mean) m = 0;
                for (auto& s : sum) s = 0;
                count = 0;
                hpA = std::exp (-2.0 * dsp::pi * 2.0 / r);
                for (auto& z : hpX) z = 0;
                for (auto& z : hpY) z = 0;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                if (resetFlag.exchange (false)) { for (auto& s : sum) s = 0; count = 0; for (auto& m : mean) m = 0; }
                const int mode = (int) raw ("time");
                const double k = mode == 0 ? 1.0 - std::exp (-1.0 / fs) : 1.0 - std::exp (-1.0 / (10.0 * fs));
                const bool remove = raw ("remove") > 0.5f;
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = io.getWritePointer (c);
                    double m = mean[(size_t) c], s = sum[(size_t) c];
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = (double) d[i];
                        m += (x - m) * k;
                        s += x;
                        if (remove)
                        {
                            const double y = x - hpX[(size_t) c] + hpA * hpY[(size_t) c];
                            hpX[(size_t) c] = x; hpY[(size_t) c] = y;
                            d[i] = (T) y;          // the 2 Hz filter in 64-bit
                        }
                    }
                    mean[(size_t) c] = m; sum[(size_t) c] = s;
                    dc[(size_t) c] = (float) (mode == 2 ? (count + n > 0 ? s / (double) (count + n) : 0.0) : m); if (c < 2) { tell (c, dc[(size_t) c].load()); if (ch == 1) tell (1, dc[0].load()); }
                }
                count += n;
                channels = ch;
            }

            std::unique_ptr<juce::Component> createPanel() override;
            std::array<std::atomic<float>, MultiMeter::maxCh> dc {};
            std::atomic<int> channels { 2 };
            std::atomic<bool> resetFlag { false };

        private:
            int numCh = 2;
            double fs = 48000, hpA = 0.9999;
            std::array<double, MultiMeter::maxCh> mean {}, sum {}, hpX {}, hpY {};
            juce::int64 count = 0;
        };

        class DcPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit DcPanel (DcMeter& m) : proc (m), time (m, "time"), unit (m, "unit"), remove (m, "remove", "Remove DC (2 Hz)")
            {
                for (auto* c : std::initializer_list<juce::Component*> { &time, &unit, &remove, &reset }) addAndMakeVisible (c);
                reset.setButtonText ("Reset");
                reset.onClick = [this] { proc.resetFlag = true; };
                startTimerHz (10);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto row = r.removeFromTop (24);
                time.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
                unit.setBounds (row.removeFromLeft (180)); row.removeFromLeft (6);
                remove.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
                reset.setBounds (row.removeFromLeft (70));
                area = r.withTrimmedTop (10);
            }
            void paint (juce::Graphics& g) override
            {
                const int n = juce::jmax (1, proc.channels.load());
                auto r = area;
                const int h = juce::jmin (34, r.getHeight() / n);
                for (int c = 0; c < n; ++c)
                {
                    auto row = r.removeFromTop (h).reduced (0, 3);
                    const float v = values[(size_t) c];
                    g.setColour (col::textDim);
                    g.setFont (font (11.0f));
                    g.drawText (n == 2 ? (c == 0 ? "L" : "R") : juce::String (c + 1), row.removeFromLeft (28), juce::Justification::centredLeft);
                    auto text = row.removeFromRight (180);
                    auto bar = row.toFloat();
                    g.setColour (col::bg);
                    g.fillRoundedRectangle (bar, 3.0f);
                    // +-1 % full scale across the bar (log-ish for small values)
                    const float t = juce::jlimit (-1.0f, 1.0f, (float) (std::copysign (std::log10 (1.0 + std::abs (v) * 1e5) / 3.0, (double) v)));
                    const float cx = bar.getCentreX(), x = cx + t * bar.getWidth() * 0.5f;
                    g.setColour (std::abs (v) > 0.001f ? col::warn : col::play);
                    g.fillRect (juce::jmin (cx, x), bar.getY() + 3, std::abs (x - cx) + 1.0f, bar.getHeight() - 6);
                    g.setColour (col::lineStrong);
                    g.drawVerticalLine (juce::roundToInt (cx), bar.getY(), bar.getBottom());
                    g.setColour (col::text);
                    g.setFont (mono (12.0f));
                    g.drawText (format (v), text, juce::Justification::centredRight);
                }
            }
        private:
            DcMeter& proc;
            Choice time, unit;
            Toggle remove;
            juce::TextButton reset;
            juce::Rectangle<int> area;
            std::array<float, MultiMeter::maxCh> values {};

            juce::String format (float v) const
            {
                switch ((int) proc.raw ("unit"))
                {
                    case 1: return std::abs (v) < 1e-9f ? juce::String ("-inf dBFS") : juce::String (juce::Decibels::gainToDecibels (std::abs (v)), 1) + " dBFS" + (v < 0 ? " (neg)" : "");
                    case 2: return juce::String (v * 8388608.0f, 1) + " steps";
                    case 3: return juce::String (v * 32768.0f, 2) + " steps";
                    default: return juce::String (v * 100.0f, 5) + " %";
                }
            }

            void timerCallback() override
            {
                for (int c = 0; c < MultiMeter::maxCh; ++c) values[(size_t) c] = proc.dc[(size_t) c].load();
                repaint();
            }
        };

        std::unique_ptr<juce::Component> DcMeter::createPanel() { return std::make_unique<DcPanel> (*this); }

        //==============================================================================
        class WordlengthMeter : public Processor
        {
        public:
            WordlengthMeter() : Processor (wordlengthMeterInfo (), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("window", "Window", { "Last second", "Last 10 seconds", "Since reset" }, 0));
                return l;
            }

            void prepare (double, int, int ch) override { numCh = juce::jmin (ch, MultiMeter::maxCh); }

            /** Bits needed for x (signed, 1.0 = full scale); 0 for silence, 99 = more than 24 (floating point).
                Main line, 16 Dec: a 64-bit sample is read at its own 53-bit significand, never rounded to 32-bit
                first, so a 24-bit source carried through the 64-bit engine still shows 24 bits, and anything
                finer shows as floating point. */
            template<typename SampleType>
            static int bitsFor (SampleType x, juce::uint32& mag24)
            {
                if (x == (SampleType) 0) { mag24 = 0; return 0; }
                constexpr int sig = std::numeric_limits<SampleType>::digits;             // 24 or 53
                int e = 0;
                const auto m = std::frexp (std::abs (x), &e);
                const auto M = (juce::uint64) std::ldexp ((double) m, sig);           // exact: the whole significand
                int tz = 0;
                while (tz < sig && ((M >> tz) & 1u) == 0) ++tz;
                const int bits = 1 - (e - sig + tz);
                if (bits > 24 || bits < 1) { mag24 = 0; return bits < 1 ? 1 : 99; }
                const double scaled = std::abs ((double) x) * 8388608.0;   // 2^23
                mag24 = scaled >= 8388607.0 ? 0x7fffffu : (juce::uint32) scaled;
                return bits;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit through, untouched
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                for (int c = 0; c < ch; ++c)
                {
                    const T* d = io.getReadPointer (c);
                    int mx = maxBits[(size_t) c].load();
                    juce::uint32 mask = activity[(size_t) c].load(), mag = 0;
                    bool neg = false;
                    for (int i = 0; i < n; ++i)
                    {
                        const int b = bitsFor (d[i], mag);
                        mx = juce::jmax (mx, b);
                        mask |= mag;
                        neg = neg || d[i] < 0;
                    }
                    if (neg) mask |= 0x800000u;   // sign bit used
                    maxBits[(size_t) c] = mx;
                    activity[(size_t) c] = mask;
                }
                channels = ch;
            }

            std::unique_ptr<juce::Component> createPanel() override;
            std::array<std::atomic<int>, MultiMeter::maxCh> maxBits {};
            std::array<std::atomic<juce::uint32>, MultiMeter::maxCh> activity {};
            std::atomic<int> channels { 2 };

        private:
            int numCh = 2;
        };

        class WordlengthPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit WordlengthPanel (WordlengthMeter& m) : proc (m), window (m, "window")
            {
                addAndMakeVisible (window);
                addAndMakeVisible (reset);
                reset.setButtonText ("Reset");
                reset.onClick = [this] { for (auto& h : history) h.clear(); held.fill ({ 0, 0u }); };
                startTimerHz (10);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto row = r.removeFromTop (24);
                window.setBounds (row.removeFromLeft (160)); row.removeFromLeft (6);
                reset.setBounds (row.removeFromLeft (70));
                area = r.withTrimmedTop (10);
            }
            void paint (juce::Graphics& g) override
            {
                const int n = juce::jmax (1, proc.channels.load());
                auto r = area;
                // bit header
                auto head = r.removeFromTop (14);
                head.removeFromLeft (30); head.removeFromRight (150);
                const float cell = (float) head.getWidth() / 25.0f;
                g.setFont (mono (9.0f));
                g.setColour (col::textFaint);
                for (int b = 0; b < 25; ++b)
                {
                    const juce::String lbl = b == 0 ? "S" : (b == 24 ? "f" : juce::String (b));
                    if (b == 0 || b == 8 || b == 16 || b == 24 || b == 23) g.drawText (lbl, juce::Rectangle<float> (head.getX() + b * cell, (float) head.getY(), cell, 12), juce::Justification::centred);
                }
                const int h = juce::jmin (36, r.getHeight() / n);
                for (int c = 0; c < n; ++c)
                {
                    auto row = r.removeFromTop (h).reduced (0, 4);
                    const auto [bits, mask] = held[(size_t) c];
                    g.setColour (col::textDim);
                    g.setFont (font (11.0f));
                    g.drawText (n == 2 ? (c == 0 ? "L" : "R") : juce::String (c + 1), row.removeFromLeft (30), juce::Justification::centredLeft);
                    auto text = row.removeFromRight (150);
                    for (int b = 0; b < 25; ++b)
                    {
                        auto box = juce::Rectangle<float> (row.getX() + b * cell + 1, (float) row.getY(), cell - 2, (float) row.getHeight());
                        bool on;
                        if (b == 24) on = bits == 99;
                        else on = (mask >> (23 - b)) & 1u;
                        const bool inUse = b < 24 && bits != 0 && b < juce::jmin (24, bits);
                        g.setColour (on ? (b == 24 ? col::warn : col::play) : (inUse ? col::panelHi : col::bg));
                        g.fillRoundedRectangle (box, 2.0f);
                        if (b == 15 || b == 23) { g.setColour (col::lineStrong); g.drawVerticalLine (juce::roundToInt (box.getRight() + 1), box.getY(), box.getBottom()); }
                    }
                    g.setColour (col::text);
                    g.setFont (mono (12.0f));
                    const juce::String desc = bits == 0 ? "silent" : (bits == 99 ? "32-bit float" : juce::String (bits) + " bit" + (bits <= 16 ? " (CD)" : ""));
                    g.drawText (desc, text, juce::Justification::centredRight);
                }
            }
        private:
            WordlengthMeter& proc;
            Choice window;
            juce::TextButton reset;
            juce::Rectangle<int> area;
            struct Slot { double t; int bits; juce::uint32 mask; };
            std::array<std::deque<Slot>, MultiMeter::maxCh> history;
            std::array<std::pair<int, juce::uint32>, MultiMeter::maxCh> held {};

            void timerCallback() override
            {
                const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const int w = (int) proc.raw ("window");
                const double span = w == 0 ? 1.0 : (w == 1 ? 10.0 : 1e12);
                for (int c = 0; c < MultiMeter::maxCh; ++c)
                {
                    const int b = proc.maxBits[(size_t) c].exchange (0);
                    const auto m = proc.activity[(size_t) c].exchange (0u);
                    auto& h = history[(size_t) c];
                    h.push_back ({ now, b, m });
                    while (! h.empty() && now - h.front().t > span) h.pop_front();
                    int bits = 0; juce::uint32 mask = 0;
                    for (auto& s : h) { bits = juce::jmax (bits, s.bits); mask |= s.mask; }
                    held[(size_t) c] = { bits, mask }; if (c < 2) { proc.tell (c, bits); proc.tell (2 + c, (double) mask); }
                }
                repaint();
            }
        };

        std::unique_ptr<juce::Component> WordlengthMeter::createPanel() { return std::make_unique<WordlengthPanel> (*this); }
    }

    std::unique_ptr<Processor> makeLevelMeter()      { return std::make_unique<LevelMeter>(); }
    std::unique_ptr<Processor> makePhaseScope()      { return std::make_unique<PhaseScope>(); }
    std::unique_ptr<Processor> makeSurroundMeter()   { return std::make_unique<SurroundMeter>(); }
    std::unique_ptr<Processor> makeModulometer()     { return std::make_unique<Modulometer>(); }
    std::unique_ptr<Processor> makeDcMeter()         { return std::make_unique<DcMeter>(); }
    std::unique_ptr<Processor> makeWordlengthMeter() { return std::make_unique<WordlengthMeter>(); }
    Info levelMeterInfoX()      { return levelMeterInfo(); }
    Info phaseScopeInfoX()      { return phaseScopeInfo(); }
    Info surroundMeterInfoX()   { return surroundMeterInfo(); }
    Info modulometerInfoX()     { return modulometerInfo(); }
    Info dcMeterInfoX()         { return dcMeterInfo(); }
    Info wordlengthMeterInfoX() { return wordlengthMeterInfo(); }
    int wordlengthBitsForTest (float x) { juce::uint32 m; return WordlengthMeter::bitsFor (x, m); }
    int wordlengthBitsForTest64 (double x) { juce::uint32 m; return WordlengthMeter::bitsFor (x, m); }
}
