#include "FxUI.h"
#include "FxProcessors.h"
#include "dsp/Filters.h"
#include "../engine/Ltc.h"
#include "../sync/SessionClock.h"

/*  Tone (alignment sine, with the EBU stereo ident) and Generator (function generator: sine,
    pulse, triangle, sawtooth, DC, white and pink noise, log sweep, LTC from the timeline).
    Pulse and sawtooth are band-limited (polyBLEP), so they do not alias. */

namespace tonkori::fx
{
    namespace
    {
        inline double polyBlep (double t, double dt)
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
            return 0.0;
        }

        Info genInfo (const char* id, const char* name, const char* equiv, const char* blurb, int w, int h)
        {
            Info i { id, name, "Utility", equiv, blurb };
            i.hasInOut = false;
            i.width = w; i.height = h;
            return i;
        }

        Info toneInfo()      { return genInfo ("gen.tone", "Tone", "Pyramix Tone", "Alignment sine; EBU stereo ident", 640, 210); }
        Info generatorInfo() { return genInfo ("gen.function", "Generator", "Pyramix Generator",
                                               "Sine, pulse, triangle, saw, DC, white / pink noise, sweep, LTC", 860, 300); }

        double transportSeconds (juce::AudioProcessor& p, bool& playing)
        {
            playing = false;
            if (auto* ph = p.getPlayHead())
                if (auto pos = ph->getPosition())
                {
                    playing = pos->getIsPlaying();
                    if (auto t = pos->getTimeInSeconds()) return *t;
                }
            return 0.0;
        }

        /** Where LTC is and at which rate: from the session's timecode (rate and start), or from the
            generator's own rate and start hour. */
        template <typename Proc>
        void ltcTime (Proc& p, bool& playing, double& t, ltc::Rate& r)
        {
            t = transportSeconds (p, playing);
            if (p.raw ("session") > 0.5f)
            {
                auto& clock = tonkori::sync::SessionClock::get();
                r = tonkori::sync::ltcRateFor (clock.rateIndex.load (std::memory_order_relaxed));
                t += clock.startSeconds.load (std::memory_order_relaxed);
            }
            else
            {
                r = (ltc::Rate) juce::jlimit (0, 6, (int) p.raw ("fps"));
                t += p.raw ("offset") * 3600.0;
            }
        }

        //==============================================================================
        class Tone : public Processor
        {
        public:
            Tone() : Processor (toneInfo(), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (boolParam ("on", "Tone on", true));
                l.add (floatParam ("freq", "Frequency", logRange (10.0f, 40000.0f, 1000.0f), 1000.0f, hzText, "Hz"));
                l.add (floatParam ("level", "Level", { -140.0f, 0.0f, 0.1f }, -18.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }));
                l.add (choiceParam ("ident", "Ident", { "None", "EBU stereo ident (left breaks)", "Left only", "Right only", "Right in opposite polarity" }, 0));
                l.add (choiceParam ("mode", "Output", { "Replace the input", "Add to the input" }, 0));
                return l;
            }

            void prepare (double r, int, int) override { fs = r; phase = 0; sampleCount = 0; }
            void resetState() override { phase = 0; sampleCount = 0; }      // the engine's reset (group 224)

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: rendered in 64-bit
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                const bool add = raw ("mode") > 0.5f;
                if (raw ("on") < 0.5f) { if (! add) io.clear(); return; }
                const double inc = raw ("freq") / fs;
                const double amp = dsp::dbToGain (raw ("level"));
                const int ident = (int) raw ("ident");
                for (int i = 0; i < n; ++i)
                {
                    const double v = amp * std::sin (2.0 * dsp::pi * phase);
                    phase += inc; if (phase >= 1.0) phase -= 1.0;
                    // EBU Tech 3304 ident: left interrupted for 250 ms every 3 s
                    const bool leftOff = ident == 1 && std::fmod ((double) sampleCount / fs, 3.0) < 0.25;
                    ++sampleCount;
                    for (int c = 0; c < ch; ++c)
                    {
                        double s = v;
                        if ((ident == 2 && c != 0) || (ident == 3 && c == 0) || (c == 0 && leftOff)) s = 0;
                        if (ident == 4 && c == 1) s = -v;
                        auto* d = io.getWritePointer (c);
                        d[i] = add ? (T) ((double) d[i] + s) : (T) s;
                    }
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                struct Panel : public juce::Component
                {
                    Panel (Tone& t) : s ("Tone")
                    {
                        addAndMakeVisible (s);
                        auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (t, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto c = [&] (const char* id) { auto* x = choices.add (new Choice (t, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                        on = std::make_unique<Toggle> (t, "on", "On", col::play.darker (0.2f));
                        addAndMakeVisible (*on);
                        g = { on.get(), k ("freq", "Frequency"), k ("level", "Level"), c ("ident"), c ("mode") };
                        auto* f = quick.add (new juce::TextButton ("1 kHz")); f->onClick = [&t] { set (t, "freq", 1000.0f); }; addAndMakeVisible (f);
                        auto* a = quick.add (new juce::TextButton ("-18 dBFS")); a->onClick = [&t] { set (t, "level", -18.0f); }; addAndMakeVisible (a);
                        auto* b = quick.add (new juce::TextButton ("-20 dBFS")); b->onClick = [&t] { set (t, "level", -20.0f); }; addAndMakeVisible (b);
                        auto* z = quick.add (new juce::TextButton ("440 Hz")); z->onClick = [&t] { set (t, "freq", 440.0f); }; addAndMakeVisible (z);
                    }
                    static void set (Tone& t, const char* id, float v)
                    {
                        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (t.apvts.getParameter (id))) p->setValueNotifyingHost (p->convertTo0to1 (v));
                    }
                    void resized() override
                    {
                        auto r = getLocalBounds().reduced (10);
                        auto row = r.removeFromBottom (26);
                        for (auto* q : quick) { q->setBounds (row.removeFromLeft (80)); row.removeFromLeft (6); }
                        r.removeFromBottom (8);
                        layoutSection (s, r, g);
                    }
                    Section s;
                    std::unique_ptr<Toggle> on;
                    juce::OwnedArray<Knob> knobs;
                    juce::OwnedArray<Choice> choices;
                    juce::OwnedArray<juce::TextButton> quick;
                    std::vector<juce::Component*> g;
                };
                return std::make_unique<Panel> (*this);
            }

        private:
            double fs = 48000, phase = 0;
            juce::int64 sampleCount = 0;
        };

        //==============================================================================
        class Generator : public Processor
        {
        public:
            Generator() : Processor (generatorInfo(), layout()) {}

            static Layout layout()
            {
                Layout l;
                l.add (boolParam ("on", "Generator on", true));
                l.add (choiceParam ("wave", "Waveform", { "Sine", "Pulse", "Triangle", "Sawtooth", "DC", "White noise", "Pink noise", "Log sweep", "LTC (timecode)" }, 0));
                l.add (floatParam ("freq", "Frequency", logRange (1.0f, 40000.0f, 1000.0f), 1000.0f, hzText, "Hz"));
                l.add (floatParam ("level", "Level", { -140.0f, 0.0f, 0.1f }, -18.0f, [] (float v, int) { return juce::String (v, 1) + " dBFS"; }));
                l.add (floatParam ("width", "Pulse width", { 1.0f, 99.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("f2", "Sweep to", logRange (1.0f, 40000.0f, 1000.0f), 20000.0f, hzText, "Hz"));
                l.add (floatParam ("dur", "Sweep time", logRange (0.1f, 60.0f, 5.0f), 10.0f, [] (float v, int) { return juce::String (v, 1) + " s"; }));
                l.add (choiceParam ("fps", "LTC frame rate", { "24", "25", "29.97 drop", "29.97 non-drop", "30", "23.976", "30 drop" }, 1));
                l.add (floatParam ("offset", "LTC start (hours)", { 0.0f, 23.0f, 1.0f }, 1.0f, [] (float v, int) { return juce::String::formatted ("%02d:00:00:00", (int) v); }));
                l.add (choiceParam ("mode", "Output", { "Replace the input", "Add to the input" }, 0));
                l.add (boolParam ("invert", "Last channel in opposite polarity", false));
                l.add (boolParam ("session", "LTC follows the session timecode", true));
                return l;
            }

            void prepare (double r, int, int) override
            {
                fs = r; phase = 0; sweepPos = 0;
                pink.fill (0.0);
                ltcEnc.prepare (r);
                rng.setSeed (1234);
                scratch.resize (8192);
                ltcScratch.resize (8192);
            }

            /** The running state prepare sets, nothing allocated (the engine's reset, group 224). */
            void resetState() override
            {
                phase = 0; sweepPos = 0;
                pink.fill (0.0);
                ltcEnc.prepare (fs);           // its smoothing only: nothing allocated
                rng.setSeed (1234);
                haveSpare = false; spare = 0;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: rendered in 64-bit
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename S> void run (juce::AudioBuffer<S>& io)    // S: the sample type (T is the sweep time below)
            {
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                const bool add = raw ("mode") > 0.5f;
                if (raw ("on") < 0.5f) { if (! add) io.clear(); return; }
                const int wave = (int) raw ("wave");
                const double amp = dsp::dbToGain (raw ("level"));
                const double f = raw ("freq"), dt = f / fs, pw = raw ("width") * 0.01;
                if ((int) scratch.size() < n) scratch.resize ((size_t) n);
                if ((int) ltcScratch.size() < n) ltcScratch.resize ((size_t) n);

                if (wave == 8)
                {
                    bool playing = false;
                    double t = 0;
                    ltcTime (*this, playing, t, ltcEnc.fpsRate);
                    ltcEnc.level = (float) amp;
                    // the timecode encoder writes its two-level signal in 32-bit; carried on in 64-bit
                    if (playing) ltcEnc.render (ltcScratch.data(), n, t);
                    else std::fill (ltcScratch.begin(), ltcScratch.begin() + n, 0.0f);
                    for (int i = 0; i < n; ++i) scratch[(size_t) i] = (double) ltcScratch[(size_t) i];
                }
                else
                {
                    for (int i = 0; i < n; ++i)
                    {
                        double v = 0;
                        switch (wave)
                        {
                            case 0: v = std::sin (2.0 * dsp::pi * phase); break;
                            case 1:
                            {
                                v = phase < pw ? 1.0 : -1.0;
                                v += polyBlep (phase, dt);
                                v -= polyBlep (std::fmod (phase + 1.0 - pw, 1.0), dt);
                                v -= (2.0 * pw - 1.0);   // remove the DC of an asymmetric pulse
                                break;
                            }
                            case 2: v = 1.0 - 4.0 * std::abs (phase - 0.5); break;
                            case 3: v = 2.0 * phase - 1.0 - polyBlep (phase, dt); break;
                            case 4: v = 1.0; break;
                            case 5: v = gauss() * 1.0; break;
                            case 6:
                            {
                                // Paul Kellet's refined pink filter on white noise
                                const double w = gauss();
                                pink[0] = 0.99886 * pink[0] + w * 0.0555179; pink[1] = 0.99332 * pink[1] + w * 0.0750759;
                                pink[2] = 0.96900 * pink[2] + w * 0.1538520; pink[3] = 0.86650 * pink[3] + w * 0.3104856;
                                pink[4] = 0.55000 * pink[4] + w * 0.5329522; pink[5] = -0.7616 * pink[5] - w * 0.0168980;
                                v = (pink[0] + pink[1] + pink[2] + pink[3] + pink[4] + pink[5] + pink[6] + w * 0.5362) * 0.332;   // RMS 1 (level = RMS)
                                pink[6] = w * 0.115926;
                                break;
                            }
                            case 7:
                            {
                                const double T = raw ("dur"), f1 = f, f2 = raw ("f2");
                                const double k = std::log (f2 / f1);
                                const double t = sweepPos / fs;
                                const double ph = 2.0 * dsp::pi * f1 * T / k * (std::exp (t / T * k) - 1.0);
                                v = std::sin (ph);
                                sweepPos += 1.0; if (sweepPos >= T * fs) sweepPos = 0;
                                break;
                            }
                            default: break;
                        }
                        // noise level is RMS, tones are peak
                        scratch[(size_t) i] = v * amp;
                        phase += dt; if (phase >= 1.0) phase -= 1.0;
                    }
                }

                const bool inv = raw ("invert") > 0.5f && ch > 1;
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = io.getWritePointer (c);
                    const double sg = (inv && c == ch - 1) ? -1.0 : 1.0;
                    for (int i = 0; i < n; ++i) d[i] = add ? (S) ((double) d[i] + sg * scratch[(size_t) i]) : (S) (sg * scratch[(size_t) i]);
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                struct Panel : public juce::Component, private juce::Timer
                {
                    Panel (Generator& gen) : proc (gen), s ("Signal"), sweep ("Sweep"), ltcS ("Timecode")
                    {
                        for (auto* x : { &s, &sweep, &ltcS }) addAndMakeVisible (*x);
                        auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (gen, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto c = [&] (const char* id) { auto* x = choices.add (new Choice (gen, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (gen, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        g1 = { t ("on", "On"), c ("wave"), k ("freq", "Frequency"), k ("level", "Level"), k ("width", "Width"), c ("mode"), t ("invert", "Invert last") };
                        g2 = { k ("f2", "To"), k ("dur", "Time") };
                        g3 = { c ("fps"), k ("offset", "Starts at"), t ("session", "Session timecode") };
                        tc.setFont (mono (16.0f, true));
                        tc.setColour (juce::Label::textColourId, col::text);
                        tc.setJustificationType (juce::Justification::centred);
                        addAndMakeVisible (tc);
                        startTimerHz (25);
                    }
                    void resized() override
                    {
                        auto r = getLocalBounds().reduced (10);
                        layoutSection (s, r.removeFromTop (r.getHeight() / 2 - 4), g1);
                        r.removeFromTop (8);
                        layoutSection (sweep, r.removeFromLeft (260), g2); r.removeFromLeft (8);
                        ltcS.setBounds (r);
                        auto c = ltcS.contentInParent();
                        tc.setBounds (c.removeFromRight (juce::jmin (200, c.getWidth() - 420)));     // (what the three controls leave)
                        g3[0]->setBounds (c.removeFromLeft (150).withSizeKeepingCentre (150, 24));
                        c.removeFromLeft (10);
                        g3[1]->setBounds (c.removeFromLeft (90).withSizeKeepingCentre (80, juce::jmin (84, c.getHeight())));
                        c.removeFromLeft (10);
                        g3[2]->setBounds (c.removeFromLeft (150).withSizeKeepingCentre (150, 24));
                    }
                    void timerCallback() override
                    {
                        bool playing = false;
                        double t = 0;
                        ltc::Rate r;
                        ltcTime (proc, playing, t, r);
                        tc.setText (ltc::fromFrameCount ((juce::int64) std::floor (t * ltc::framesPerSecond (r)), r).toString(), juce::dontSendNotification);
                    }
                    Generator& proc;
                    Section s, sweep, ltcS;
                    juce::OwnedArray<Knob> knobs;
                    juce::OwnedArray<Choice> choices;
                    juce::OwnedArray<Toggle> toggles;
                    std::vector<juce::Component*> g1, g2, g3;
                    juce::Label tc;
                };
                return std::make_unique<Panel> (*this);
            }

        private:
            double fs = 48000, phase = 0, sweepPos = 0;
            std::array<double, 7> pink {};
            juce::Random rng;
            ltc::Encoder ltcEnc;
            std::vector<double> scratch;       // the signal, in 64-bit
            std::vector<float> ltcScratch;
            bool haveSpare = false; double spare = 0;

            double gauss()
            {
                if (haveSpare) { haveSpare = false; return spare; }
                double u, v, s;
                do { u = rng.nextDouble() * 2 - 1; v = rng.nextDouble() * 2 - 1; s = u * u + v * v; } while (s >= 1.0 || s == 0.0);
                const double m = std::sqrt (-2.0 * std::log (s) / s);
                spare = v * m; haveSpare = true;
                return u * m;
            }
        };
    }

    std::unique_ptr<Processor> makeTone()      { return std::make_unique<Tone>(); }
    std::unique_ptr<Processor> makeGenerator() { return std::make_unique<Generator>(); }
    Info toneInfoX()      { return toneInfo(); }
    Info generatorInfoX() { return generatorInfo(); }
}
