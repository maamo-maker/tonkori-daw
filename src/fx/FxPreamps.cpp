#include "Fx64.h"
#include "FxProcessors.h"
#include "FxUI.h"
#include "FxPanels.h"
#include "preamps/PreampModels.h"

/*  Propylaea (Build 70): microphone preamps rebuilt from their published figures, and an original. One plug-in for the
    collection (named for the gateway of the Athenian Acropolis: every sound passes through a preamp first), each preamp under a Tonkori name (docs/PREAMPS.md links each name to its source). No maker's name or
    model number appears in what the plug-in shows.

    The DSP is src/fx/preamps/, 64-bit throughout. This file is the processor around it (parameters, the controls
    smoothed every 32 samples, every model and oversampling mode built at prepare so a change is crossfaded on the
    audio thread with nothing allocated, the latency reported) and its window. */

namespace tonkori::fx
{
    namespace
    {
        namespace pa = preamps;

        juce::String dbuText (float v, int)  { return "0 dBFS = " + juce::String (v >= 0 ? "+" : "") + juce::String (v, 1) + " dBu"; }
        juce::String ohmText (float v, int)  { return v >= 1000.0f ? juce::String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " k" : tonkori::numbers::whole (v); }
        juce::String gainText (float v, int) { return (v >= 0 ? "+" : "") + juce::String (v, 1) + " dB"; }

        juce::StringArray modelNames()
        {
            juce::StringArray s;
            for (auto& m : pa::models()) s.add (m.name);
            return s;
        }

        juce::StringArray sourceNames()
        {
            juce::StringArray s;
            for (int i = 0; i < 5; ++i) s.add (juce::String (pa::sourceName (i)).replace ("ohm", juce::String::fromUTF8 ("\xce\xa9")));
            return s;
        }

        bool modelHas (int model, const juce::String& id) { return pa::modelHas (model, id.toStdString()); }
        bool controlLive (int model, bool eqIn, const juce::String& id) { return pa::controlLive (model, eqIn, id.toStdString()); }

        /** The gains a model reaches (dB), with its switches as they are: Gain's knob stops there. */
        juce::Range<double> gainRange (int model, const pa::Controls& c)
        {
            pa::Controls lo = c, hi = c;
            lo.gainDb = -1000.0; hi.gainDb = 1000.0;
            return { pa::steppedGain (model, lo), pa::steppedGain (model, hi) };
        }

        //==============================================================================
        class Preamps : public Wide64
        {
        public:
            Preamps() : Wide64 (info(), layout())
            {
                P.model = rawPtr ("model"); P.cal = rawPtr ("cal"); P.recAt = rawPtr ("recAt"); P.source = rawPtr ("source");
                P.gain = rawPtr ("gain"); P.pad = rawPtr ("pad"); P.phantom = rawPtr ("phantom"); P.ribbon = rawPtr ("ribbon");
                P.lowZ = rawPtr ("lowZ"); P.line = rawPtr ("line"); P.tap = rawPtr ("tap"); P.load = rawPtr ("load");
                P.eqIn = rawPtr ("eqIn"); P.hf = rawPtr ("hf"); P.mid = rawPtr ("mid"); P.midFreq = rawPtr ("midFreq");
                P.lf = rawPtr ("lf"); P.lfFreq = rawPtr ("lfFreq"); P.hpf = rawPtr ("hpf"); P.noise = rawPtr ("noise");
                P.polarity = rawPtr ("polarity"); P.os = rawPtr ("os");
            }

            static Info info()
            {
                Info i { "fx.preamps", "Propylaea", "Channel Strip & Console", "Tonkori original",
                         "Microphone preamps rebuilt from their published figures, and an original: gain law, input impedance, transformers, stages and noise, 64-bit" };
                i.width = 1040; i.height = 600;
                i.formerly = { "Preamps" };                      // its working name in Build 70's first pull request
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("model", "Preamp", modelNames(), pa::indexOf ("rupert")));
                l.add (floatParam ("cal", "Calibration", { 12.0f, 28.0f, 0.5f }, 24.0f, dbuText, "dBu"));
                l.add (floatParam ("recAt", "Recorded at", { 0.0f, 80.0f, 0.5f }, 40.0f, gainText, "dB"));
                l.add (choiceParam ("source", "Source", sourceNames(), (int) pa::Source::flat150));
                l.add (floatParam ("gain", "Gain", { -10.0f, 90.0f, 0.5f }, 40.0f, gainText, "dB"));
                l.add (boolParam ("pad", "Pad", false));
                l.add (boolParam ("phantom", "48 V", false));
                l.add (boolParam ("ribbon", "Ribbon mode", false));
                l.add (boolParam ("lowZ", "300 ohm input", false));
                l.add (boolParam ("line", "Line input", false));
                l.add (boolParam ("tap", "3:1 output tap", false));
                l.add (floatParam ("load", "Load", logRange (1200.0f, 40000.0f, 8100.0f), 8100.0f, ohmText, juce::String::fromUTF8 ("\xce\xa9")));
                l.add (boolParam ("eqIn", "EQ in", false));
                l.add (dbParam ("hf", "High shelf", -16.0f, 16.0f, 0.0f));
                l.add (dbParam ("mid", "Mid", -18.0f, 18.0f, 0.0f));
                l.add (choiceParam ("midFreq", "Mid frequency", { "360 Hz", "700 Hz", "1.6 kHz", "3.2 kHz", "4.8 kHz", "7.2 kHz" }, 2));
                l.add (dbParam ("lf", "Low shelf", -16.0f, 16.0f, 0.0f));
                l.add (choiceParam ("lfFreq", "Low frequency", { "35 Hz", "60 Hz", "110 Hz", "220 Hz" }, 1));
                l.add (choiceParam ("hpf", "High-pass", { "Off", "50 Hz", "80 Hz", "160 Hz", "300 Hz" }, 0));
                l.add (boolParam ("noise", "Unit noise", false));
                l.add (boolParam ("polarity", "Polarity", false));
                l.add (choiceParam ("os", "Oversampling", { "Linear phase", "Minimum phase", "Zero latency" }, 0));
                return l;
            }

            //==============================================================================
            int currentLatency() const override { return pa::Channel::latencyFor (fs, phaseNow()); }

            void prepare (double rate, int maxBlock, int numChannels) override
            {
                numCh = juce::jlimit (1, maxChannels, numChannels);
                fs = rate;
                widen.prepare (numCh, 0, juce::jmax (maxBlock, 16));
                pa::Channel::Setup s;
                s.rate = rate; s.maxBlock = sub; s.phase = phaseNow(); s.offline = isNonRealtime();
                chans.clear();
                for (int c = 0; c < numCh; ++c)
                {
                    s.seed = 0x70726561ULL + 104729ULL * (uint64_t) (c + 1);
                    chans.push_back (std::make_unique<pa::Channel>());
                    chans.back()->prepare (s, model());
                }
                smoothed = target();
                smoothCal = P.cal->load(); smoothRec = P.recAt->load();
                for (auto& ch : chans) ch->configure (smoothed, smoothCal, smoothRec);
            }

            void resetState() override { for (auto& ch : chans) ch->reset(); }

            std::unique_ptr<juce::Component> createPanel() override;

            //==============================================================================
            int model() const { return juce::jlimit (0, (int) pa::models().size() - 1, (int) P.model->load()); }
            pa::Phase phaseNow() const { return (pa::Phase) juce::jlimit (0, 2, (int) P.os->load()); }

            /** The controls as the parameters ask for them now (the gain stepped for the model). */
            pa::Controls target() const
            {
                pa::Controls c;
                auto b = [] (const std::atomic<float>* a) { return a->load() >= 0.5f; };
                c.source = juce::jlimit (0, 4, (int) P.source->load());
                c.pad = b (P.pad); c.phantom = b (P.phantom); c.ribbon = b (P.ribbon); c.lowZ = b (P.lowZ); c.line = b (P.line); c.tap = b (P.tap);
                c.loadOhms = P.load->load();
                c.eqIn = b (P.eqIn);
                c.hfDb = P.hf->load(); c.midDb = P.mid->load(); c.lfDb = P.lf->load();
                c.midFreq = (int) P.midFreq->load(); c.lfFreq = (int) P.lfFreq->load(); c.hpf = (int) P.hpf->load();
                c.midHz = pa::rupertMidFreqs()[(size_t) juce::jlimit (0, 5, c.midFreq)];
                c.lfHz = pa::rupertLowFreqs()[(size_t) juce::jlimit (0, 3, c.lfFreq)];
                c.hpfHz = pa::rupertHpfFreqs()[(size_t) juce::jlimit (0, 4, c.hpf)];
                c.eqAmount = c.eqIn ? 1.0 : 0.0;
                c.noise = b (P.noise);
                c.gainDb = P.gain->load();
                c.gainDb = pa::steppedGain (model(), c);
                c.gainFinal = true;
                return c;
            }

            /** What the window shows. */
            struct Shown
            {
                std::array<std::atomic<float>, 4> drive {};
                std::array<std::atomic<const char*>, 4> stage {};
                std::atomic<int> stages { 0 };
                std::atomic<float> gainSet { 0.0f }, outDbu { -120.0f };
            } shown;

        protected:
            void render (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) override
            {
                pa::FlushDenormals ftz;
                const int n = d.getNumSamples();
                const int ch = juce::jmin (numCh, d.getNumChannels(), (int) chans.size());
                const int m = model();
                const auto ph = phaseNow();
                for (int c = 0; c < ch; ++c) chans[(size_t) c]->select (m, ph);

                const auto want = target();
                const double cal = P.cal->load(), rec = P.recAt->load();
                const bool flip = P.polarity->load() >= 0.5f;
                double peak = 0.0;
                for (int s = 0; s < n; s += sub)
                {
                    const int len = juce::jmin (sub, n - s);
                    const double a = 1.0 - std::exp (-(double) len / (0.02 * fs));
                    smooth (want, a);
                    smoothCal += (cal - smoothCal) * a;
                    smoothRec += (rec - smoothRec) * a;
                    for (int c = 0; c < ch; ++c)
                    {
                        auto& chan = *chans[(size_t) c];
                        chan.configure (smoothed, smoothCal, smoothRec);
                        double* x = d.getWritePointer (c) + s;
                        chan.process (x, len);
                        if (flip) for (int i = 0; i < len; ++i) x[i] = -x[i];
                        for (int i = 0; i < len; ++i) peak = std::max (peak, std::abs (x[i]));
                    }
                }
                if (! chans.empty())
                {
                    std::array<pa::Unit::Stage, 4> st {};
                    const int k = chans[0]->model().stages (st);
                    for (int i = 0; i < 4; ++i)
                    {
                        shown.drive[(size_t) i] = i < k ? (float) st[(size_t) i].drive : 0.0f;
                        shown.stage[(size_t) i] = i < k ? st[(size_t) i].name : nullptr;
                    }
                    shown.stages = k;
                    shown.gainSet = (float) smoothed.gainDb;
                    shown.outDbu = (float) pa::gainToDb (peak * chans[0]->fullScaleVolts() / (pa::dBuVolts * std::sqrt (2.0)) + 1.0e-12);
                }
            }

        private:
            void smooth (const pa::Controls& w, double a)
            {
                auto toward = [a] (double& v, double t) { v += (t - v) * a; };
                const double g = smoothed.gainDb, hf = smoothed.hfDb, mid = smoothed.midDb, lf = smoothed.lfDb, load = smoothed.loadOhms;
                const double midHz = smoothed.midHz, lfHz = smoothed.lfHz, hpfHz = smoothed.hpfHz, eqAmt = smoothed.eqAmount;
                smoothed = w;
                smoothed.gainDb = g; smoothed.hfDb = hf; smoothed.midDb = mid; smoothed.lfDb = lf; smoothed.loadOhms = load;
                toward (smoothed.gainDb, w.gainDb);
                toward (smoothed.hfDb, w.hfDb); toward (smoothed.midDb, w.midDb); toward (smoothed.lfDb, w.lfDb);
                smoothed.loadOhms = std::exp (std::log (load) + (std::log (w.loadOhms) - std::log (load)) * a);
                if (std::abs (smoothed.gainDb - w.gainDb) < 1.0e-6) smoothed.gainDb = w.gainDb;
                // Build 71: EQ in glides; the stepped frequencies and the high-pass change as the channel's transitions
                // (a copy of the path takes the new setting, rings out, and is crossfaded in: pa::Channel::configure)
                smoothed.midHz = w.midHz; smoothed.lfHz = w.lfHz; smoothed.hpfHz = w.hpfHz;
                juce::ignoreUnused (midHz, lfHz, hpfHz);
                smoothed.eqAmount = eqAmt >= 0.0 ? eqAmt : w.eqAmount;
                toward (smoothed.eqAmount, w.eqAmount);
                if (std::abs (smoothed.eqAmount - w.eqAmount) < 1.0e-4) smoothed.eqAmount = w.eqAmount;
            }

            struct Params
            {
                std::atomic<float> *model, *cal, *recAt, *source, *gain, *pad, *phantom, *ribbon, *lowZ, *line, *tap, *load,
                                   *eqIn, *hf, *mid, *midFreq, *lf, *lfFreq, *hpf, *noise, *polarity, *os;
            } P {};
            std::vector<std::unique_ptr<pa::Channel>> chans;
            pa::Controls smoothed;
            double fs = 48000, smoothCal = 24, smoothRec = 40;
            static constexpr int sub = 32;
        };

        //==============================================================================
        /** The model, what it is set to, where it is working and its published figures. */
        class WhereView : public juce::Component, private juce::Timer
        {
        public:
            explicit WhereView (Preamps& p) : proc (p) { startTimerHz (20); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (1.0f);
                g.setColour (col::panelHi);
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (col::line);
                g.drawRoundedRectangle (r, 5.0f, 1.0f);
                auto in = r.reduced (14.0f, 12.0f);

                const int m = proc.model();
                const auto& info = pa::models()[(size_t) m];
                g.setColour (col::text);
                g.setFont (font (24.0f, true));
                g.drawText (info.name, in.removeFromTop (30.0f), juce::Justification::centredLeft);
                g.setColour (col::textDim);
                g.setFont (font (11.5f));
                const juce::String tier = info.tier == pa::Tier::circuit ? "Circuit model" : info.tier == pa::Tier::reference ? "Reference model" : "Original";
                g.drawText (juce::String (info.family) + juce::String::fromUTF8 (" \xc2\xb7 ") + tier, in.removeFromTop (16.0f), juce::Justification::centredLeft);
                g.drawFittedText (info.character, in.removeFromTop (30.0f).toNearestInt(), juce::Justification::topLeft, 2);

                in.removeFromTop (6.0f);
                g.setColour (col::text);
                g.setFont (font (13.0f, true));
                const float gs = proc.shown.gainSet.load();
                g.drawText ("Gain " + juce::String (gs >= 0 ? "+" : "") + tonkori::numbers::fixed (gs, gs == std::round (gs) ? 0 : 1) + " dB", in.removeFromTop (18.0f), juce::Justification::centredLeft);
                g.setColour (col::textDim);
                g.setFont (font (11.0f));
                const int lat = proc.currentLatency();
                const juce::String mode = proc.phaseNow() == pa::Phase::linear ? "Linear phase" : proc.phaseNow() == pa::Phase::minimum ? "Minimum phase" : "Zero latency";
                g.drawText (mode + ", " + juce::String (lat) + " samples (" + juce::String (1000.0 * lat / juce::jmax (1.0, proc.rate()), 2) + " ms)",
                            in.removeFromTop (16.0f), juce::Justification::centredLeft);
                const float out = proc.shown.outDbu.load();
                g.drawText ("Output peak " + (out < -99.0f ? juce::String ("-") : juce::String (out >= 0 ? "+" : "") + juce::String (out, 1) + " dBu")
                                + juce::String::fromUTF8 (" \xc2\xb7 maximum +") + tonkori::numbers::upTo (info.pub.maxOutDbu, 1) + " dBu",
                            in.removeFromTop (16.0f), juce::Justification::centredLeft);

                in.removeFromTop (10.0f);
                g.setColour (col::textFaint);
                g.setFont (font (10.0f, true));
                g.drawText ("WHERE IT IS WORKING", in.removeFromTop (14.0f), juce::Justification::centredLeft);
                const int k = proc.shown.stages.load();
                for (int i = 0; i < k; ++i)
                {
                    auto row = in.removeFromTop (30.0f);
                    const char* name = proc.shown.stage[(size_t) i].load();
                    const float dv = juce::jlimit (0.0f, 1.2f, proc.shown.drive[(size_t) i].load());
                    shownDrive[(size_t) i] = juce::jmax (dv, shownDrive[(size_t) i] * 0.9f);
                    const float v = shownDrive[(size_t) i];
                    g.setColour (col::text);
                    g.setFont (font (11.5f));
                    g.drawText (name != nullptr ? name : "", row.removeFromTop (15.0f), juce::Justification::centredLeft);
                    const juce::String word = v < 0.15f ? "Clean" : v < 0.6f ? "Warming" : v < 0.95f ? "Working" : "At its limit";
                    g.setColour (col::textDim);
                    g.drawText (word, row.withTrimmedBottom (15.0f).withY (row.getY() - 15.0f), juce::Justification::centredRight);
                    auto bar = row.removeFromTop (5.0f).withTrimmedTop (1.0f);
                    g.setColour (col::line);
                    g.fillRoundedRectangle (bar, 2.0f);
                    g.setColour (v < 0.6f ? col::text : v < 0.95f ? col::warn : col::record);
                    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, v)), 2.0f);
                }

                in.removeFromTop (8.0f);
                g.setColour (col::textFaint);
                g.setFont (font (10.0f, true));
                g.drawText (info.tier == pa::Tier::original ? "DESIGN TARGETS" : "PUBLISHED FIGURES", in.removeFromTop (14.0f), juce::Justification::centredLeft);
                g.setFont (font (11.0f));
                auto line = [&] (const juce::String& a, const juce::String& b)
                {
                    auto row = in.removeFromTop (16.0f);
                    g.setColour (col::textDim); g.drawText (a, row, juce::Justification::centredLeft);
                    g.setColour (col::text);    g.drawText (b, row, juce::Justification::centredRight);
                };
                const auto& p = info.pub;
                line ("Gain", tonkori::numbers::upTo (p.gainMin, 1) + " to " + tonkori::numbers::upTo (p.gainMax, 1) + " dB" + (p.gainStep > 0 ? ", " + tonkori::numbers::upTo (p.gainStep, 1) + " dB steps" : juce::String (", continuous")));
                line ("Input impedance", ohmText ((float) p.inputOhms, 0) + juce::String::fromUTF8 (" \xce\xa9"));
                line ("Maximum output", "+" + tonkori::numbers::upTo (p.maxOutDbu, 1) + " dBu");
                line ("Input noise", juce::String (p.einDbu, 1) + " dBu, " + tonkori::numbers::upTo (p.einSourceOhms, 1) + juce::String::fromUTF8 (" \xce\xa9"));
            }

        private:
            void timerCallback() override { repaint(); }
            Preamps& proc;
            std::array<float, 4> shownDrive {};
        };

        //==============================================================================
        class PreampsPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit PreampsPanel (Preamps& p) : proc (p)
            {
                const std::vector<ui::SectionPanel::Spec> specs {
                    { "Preamp",    { { "model", "Preamp" }, { "os", "Oversampling" } } },
                    { "Source",    { { "source", "Source" }, { "cal", "Calibration" }, { "recAt", "Recorded at" } } },
                    { "Input",     { { "pad", "Pad" }, { "phantom", "48 V" }, { "ribbon", "Ribbon" }, { "lowZ", "300 ohm" }, { "line", "Line" }, { "load", "Load" } } },
                    { "Gain",      { { "gain", "Gain" }, { "tap", "3:1 tap" } } },
                    { "Equalizer", { { "eqIn", "EQ in" }, { "hpf", "High-pass" }, { "lf", "Low" }, { "lfFreq", "#" }, { "mid", "Mid" }, { "midFreq", "#" }, { "hf", "High" } } },
                    { "Output",    { { "polarity", "Polarity" }, { "noise", "Unit noise" } } } };
                panel = std::make_unique<ui::SectionPanel> (p, specs, std::vector<int> { 2, 2, 2 });
                panel->setKnobSize (72, 84);
                panel->setDisplay (std::make_unique<WhereView> (p), ui::SectionPanel::Display::right, 300, 1.9f);
                addAndMakeVisible (*panel);
                // the panel adds each section, then that section's controls, in order
                for (auto& s : specs)
                {
                    order.add ({});
                    for (auto& it : s.items) order.add (it.first);
                }
                startTimerHz (10);
                timerCallback();
            }

            void resized() override { panel->setBounds (getLocalBounds()); }

        private:
            void timerCallback() override
            {
                const int m = proc.model();
                const auto want = proc.target();
                // Gain stops at the model's range (with its switches); a value set outside it (another model, typed)
                // is brought inside, so the knob shows the gain the model runs at
                const auto range = gainRange (m, want);
                if (auto* g = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter ("gain")))
                {
                    const double now = g->convertFrom0to1 (g->getValue());
                    if (! range.contains (now) && now != range.getEnd())
                        g->setValueNotifyingHost (g->convertTo0to1 ((float) range.clipValue (now)));
                }
                if (m == shownModel && want.eqIn == shownEq && range == shownRange) return;
                shownModel = m;
                shownEq = want.eqIn;
                shownRange = range;
                for (int i = 0; i < panel->getNumChildComponents() && i < order.size(); ++i)
                {
                    if (order[i].isEmpty()) continue;
                    auto* c = panel->getChildComponent (i);
                    const bool live = controlLive (m, want.eqIn, order[i]);
                    c->setEnabled (live);
                    c->setAlpha (live ? 1.0f : 0.32f);
                    if (order[i] == "gain")
                        if (auto* k = dynamic_cast<Knob*> (c)) k->setLimits (range);
                }
            }

            Preamps& proc;
            std::unique_ptr<ui::SectionPanel> panel;
            juce::StringArray order;
            int shownModel = -1;
            bool shownEq = false;
            juce::Range<double> shownRange;
        };

        std::unique_ptr<juce::Component> Preamps::createPanel() { return std::make_unique<PreampsPanel> (*this); }
    }

    std::unique_ptr<Processor> makePreamps() { return std::make_unique<Preamps>(); }
    Info preampsInfo()                       { return Preamps::info(); }
}
