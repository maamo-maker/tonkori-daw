#include "DynCore.h"
#include "FxProcessors.h"

/*  Delay (delay, echo, comb filter, all-pass; set in ms, metres or samples, or to the tempo)
    and Flanger (sine or triangle, feedback either polarity, stereo phase, tempo sync, optional
    through-zero). (Pyramix Delay and Flanger.) */

namespace tonkori::fx
{
    namespace
    {
        constexpr double speedOfSound = 343.0;   // m/s at 20 C

        inline juce::String noteName (int i)
        {
            static const char* n[] { "1/64", "1/32", "1/16 T", "1/16", "1/16 D", "1/8 T", "1/8", "1/8 D", "1/4 T", "1/4", "1/4 D", "1/2", "1/2 D", "1 bar" };
            return n[juce::jlimit (0, 13, i)];
        }

        inline double noteBeats (int i)
        {
            static const double b[] { 1.0 / 16, 1.0 / 8, 1.0 / 6, 1.0 / 4, 3.0 / 8, 1.0 / 3, 1.0 / 2, 3.0 / 4, 2.0 / 3, 1.0, 1.5, 2.0, 3.0, 4.0 };
            return b[juce::jlimit (0, 13, i)];
        }

        double hostBpm (juce::AudioProcessor& p)
        {
            if (auto* ph = p.getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto bpm = pos->getBpm()) return *bpm;
            return 120.0;
        }

        //==============================================================================
        class Delay : public Processor
        {
        public:
            Delay() : Processor (info(), layout())
            {
                for (auto id : { "mode", "time", "timeR", "link", "unit", "gain", "fb", "damp", "sync", "note", "mix" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "fx.delay", "Delay", "Delay & Echo", "Pyramix Delay",
                         "Delay, echo, comb filter or all-pass; in ms, metres or samples, or to the tempo" };
                i.width = 760; i.height = 300;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("mode", "Mode", { "Delay", "Echo", "Comb filter", "All-pass" }, 0));
                l.add (floatParam ("time", "Time", logRange (0.0f, 2000.0f, 100.0f), 10.0f, msText, "ms"));
                l.add (floatParam ("timeR", "Time right", logRange (0.0f, 2000.0f, 100.0f), 10.0f, msText, "ms"));
                l.add (boolParam ("link", "Link left and right", true));
                l.add (choiceParam ("unit", "Show time as", { "Milliseconds", "Metres", "Samples" }, 0));
                l.add (floatParam ("gain", "Delay gain", { -1.0f, 1.0f, 0.001f }, 0.5f, [] (float v, int) { return juce::String (v, 3); }));
                l.add (floatParam ("fb", "Feedback", { -0.98f, 0.98f, 0.001f }, 0.0f, [] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + " %"; }));
                l.add (floatParam ("damp", "Damping", logRange (1000.0f, 22000.0f, 6000.0f), 22000.0f, hzText, "Hz"));
                l.add (boolParam ("sync", "Tempo sync", false));
                l.add (choiceParam ("note", "Note", [] { juce::StringArray s; for (int i = 0; i < 14; ++i) s.add (noteName (i)); return s; }(), 9));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                return l;
            }

            void prepare (double r, int, int ch) override
            {
                numCh = ch;
                line.prepare (ch, (int) (2.1 * r) + 8);
                for (auto& d : dampers) d.reset();
                curL = curR = -1;
            }

            void resetState() override { line.clear(); curL = curR = -1; }        // as prepare(): the delays start on their targets

            double timeMs (bool right)
            {
                if (p.at ("sync")->load() > 0.5f) return 60000.0 / hostBpm (*this) * noteBeats ((int) p.at ("note")->load());
                return (right && p.at ("link")->load() < 0.5f) ? p.at ("timeR")->load() : p.at ("time")->load();
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const int mode = (int) p.at ("mode")->load();
                const double g = p.at ("gain")->load(), fb = p.at ("fb")->load(), mix = p.at ("mix")->load() * 0.01;
                const double targetL = juce::jlimit (0.0, 2.0 * sampleRate, timeMs (false) * 0.001 * sampleRate);
                const double targetR = juce::jlimit (0.0, 2.0 * sampleRate, timeMs (true) * 0.001 * sampleRate);
                if (curL < 0) { curL = targetL; curR = targetR; }
                const double dampHz = p.at ("damp")->load();
                const double dampCoef = dampHz >= 21000.0 ? 0.0 : std::exp (-2.0 * dsp::pi * dampHz / sampleRate);
                const double glide = 1.0 - std::exp (-1.0 / (0.05 * sampleRate));   // time changes glide (no zipper)

                for (int i = 0; i < n; ++i)
                {
                    curL += (targetL - curL) * glide;
                    curR += (targetR - curR) * glide;
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c);
                        const double x = (double) d[i];
                        const double D = c == 1 ? curR : curL;
                        // integer delays read exactly (sample-accurate alignment); fractional ones interpolate
                        const double delayed = D < 1.0 ? (D <= 0.0 ? x : x * (1.0 - D) + line.read (c, 1.0) * D)
                                             : (std::abs (D - std::round (D)) < 1e-3 ? (double) line.buf[(size_t) c][(size_t) ((line.pos - (int) std::round (D)) & (line.size - 1))]
                                                                                     : (double) line.read (c, D));
                        double wet = delayed, toLine = x;
                        auto& damp = dampers[(size_t) c];
                        switch (mode)
                        {
                            case 0: wet = delayed; toLine = x + fb * damp.process (delayed, dampCoef); break;                    // pure delay (+ optional feedback)
                            case 1: wet = x + g * delayed; toLine = x + fb * damp.process (delayed, dampCoef); break;           // echo
                            case 2: { const double y = x + g * damp.process (delayed, dampCoef); wet = y; toLine = y; break; }  // feedback comb
                            case 3:                                                                                                // all-pass
                            {
                                // whole samples inside the loop: a read between samples filters each pass, and the
                                // all-pass was no longer flat (8.3 dB off at 18 kHz for 7.3 ms at 48 kHz)
                                const int k = std::max (1, (int) std::round (D));
                                const double back = line.buf[(size_t) c][(size_t) ((line.pos - k) & (line.size - 1))];
                                const double v = x + g * back;
                                wet = back - g * v; toLine = v;
                                break;
                            }
                            default: break;
                        }
                        line.buf[(size_t) c][(size_t) line.pos] = toLine;
                        d[i] = (T) (x + (wet - x) * mix);
                    }
                    line.advance();
                }
                lastL = curL; lastR = curR; tell (0, curL * 1000.0 / sampleRate); tell (1, curR * 1000.0 / sampleRate);
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::map<juce::String, std::atomic<float>*> p;
            double lastL = 0, lastR = 0;

        private:
            struct OnePole
            {
                double z = 0;
                void reset() { z = 0; }
                inline double process (double x, double a) noexcept { z = x * (1.0 - a) + z * a; return z; }
            };
            int numCh = 2;
            dsp::DelayLine line;
            std::array<OnePole, maxChannels> dampers;
            double curL = -1, curR = -1;
        };

        class DelayPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit DelayPanel (Delay& d) : proc (d), main ("Delay"), shape ("Repeats")
            {
                addAndMakeVisible (main); addAndMakeVisible (shape);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (d, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (d, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (d, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                g1 = { c ("mode"), k ("time", "Time"), k ("timeR", "Right"), t ("link", "Link"), t ("sync", "Sync"), c ("note"), c ("unit") };
                g2 = { k ("gain", "Gain"), k ("fb", "Feedback"), k ("damp", "Damping"), k ("mix", "Mix") };
                readout.setFont (mono (13.0f));
                readout.setColour (juce::Label::textColourId, col::text);
                readout.setJustificationType (juce::Justification::centredLeft);
                addAndMakeVisible (readout);
                timerCallback();
                startTimerHz (10);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                readout.setBounds (r.removeFromTop (24));
                r.removeFromTop (6);
                layoutSection (main, r.removeFromTop ((r.getHeight() - 8) / 2), g1);
                r.removeFromTop (8);
                layoutSection (shape, r, g2);
            }

        private:
            Delay& proc;
            Section main, shape;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> g1, g2;
            juce::Label readout;

            void timerCallback() override
            {
                const double r = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
                const int unit = (int) proc.raw ("unit");
                auto show = [&] (double ms)
                {
                    if (unit == 1) return juce::String (ms * 0.001 * speedOfSound, 3) + " m";
                    if (unit == 2) return juce::String (juce::roundToInt (ms * 0.001 * r)) + " samples";
                    return juce::String (ms, 3) + " ms";
                };
                const bool linked = proc.raw ("link") > 0.5f && proc.raw ("sync") < 0.5f;
                const double l = proc.raw ("sync") > 0.5f ? 60000.0 / hostBpm (proc) * noteBeats ((int) proc.raw ("note")) : proc.raw ("time");
                const double rr = linked || proc.raw ("sync") > 0.5f ? l : proc.raw ("timeR");
                readout.setText (linked ? "Delay " + show (l) : "Left " + show (l) + "    Right " + show (rr), juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> Delay::createPanel() { return std::make_unique<DelayPanel> (*this); }

        //==============================================================================
        class Flanger : public Processor
        {
        public:
            Flanger() : Processor (info(), layout())
            {
                for (auto id : { "rate", "depth", "delay", "fb", "mix", "phase", "wave", "sync", "note", "tz" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "fx.flanger", "Flanger", "Modulation", "Pyramix Flanger", "Swept short delay with feedback; stereo phase, tempo sync, through-zero" };
                i.width = 760; i.height = 210;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("rate", "Rate", logRange (0.01f, 10.0f, 0.5f), 0.25f, [] (float v, int) { return juce::String (v, 3) + " Hz"; }, "Hz"));
                l.add (floatParam ("depth", "Depth", { 0.0f, 10.0f, 0.01f }, 2.0f, msText, "ms"));
                l.add (floatParam ("delay", "Delay", logRange (0.05f, 20.0f, 2.0f), 1.0f, msText, "ms"));
                l.add (floatParam ("fb", "Feedback", { -0.95f, 0.95f, 0.001f }, 0.5f, [] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + " %"; }));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("phase", "Stereo phase", { 0.0f, 180.0f, 1.0f }, 90.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " deg"; }));
                l.add (choiceParam ("wave", "Wave", { "Sine", "Triangle" }, 0));
                l.add (boolParam ("sync", "Tempo sync", false));
                l.add (choiceParam ("note", "Cycle", [] { juce::StringArray s; for (int i = 0; i < 14; ++i) s.add (noteName (i)); return s; }(), 13));
                l.add (boolParam ("tz", "Through-zero", false));
                return l;
            }

            void prepare (double r, int, int ch) override
            {
                numCh = ch;
                line.prepare (ch, (int) (0.05 * r) + 8);
                dry.prepare (ch, (int) (0.05 * r) + 8);
                fbState.fill (0.0);
                phase = 0;
            }

            void resetState() override { line.clear(); dry.clear(); fbState.fill (0.0); phase = 0; }     // the LFO's phase too (group 224)

            int currentLatency() const override
            {
                // through-zero: the dry path is delayed by the centre delay so the sweep can cross it
                return p.at ("tz")->load() > 0.5f ? (int) std::round ((p.at ("delay")->load() + p.at ("depth")->load()) * 0.001 * sampleRate) : 0;
            }

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                const double r = sampleRate;
                double hz = p.at ("rate")->load();
                if (p.at ("sync")->load() > 0.5f) hz = hostBpm (*this) / 60.0 / (noteBeats ((int) p.at ("note")->load()));
                const double depth = p.at ("depth")->load() * 0.001 * r, base = p.at ("delay")->load() * 0.001 * r;
                const double fb = p.at ("fb")->load(), mix = p.at ("mix")->load() * 0.01, stereo = p.at ("phase")->load() / 360.0;
                const bool tri = p.at ("wave")->load() > 0.5f, tz = p.at ("tz")->load() > 0.5f;
                const int dryDelay = currentLatency();
                const double inc = hz / r;

                // play-position locked LFO when the transport runs (renders repeat exactly)
                if (auto* ph = getPlayHead())
                    if (auto pos = ph->getPosition(); pos && pos->getIsPlaying())
                        if (auto t = pos->getTimeInSeconds()) phase = std::fmod (*t * hz, 1.0);

                for (int i = 0; i < n; ++i)
                {
                    for (int c = 0; c < ch; ++c)
                    {
                        const double ph = std::fmod (phase + (c % 2 == 1 ? stereo : 0.0), 1.0);
                        const double lfo = tri ? 1.0 - 4.0 * std::abs (ph - 0.5) : std::sin (2.0 * dsp::pi * ph);   // -1..1
                        auto* d = io.getWritePointer (c);
                        const double x = (double) d[i];
                        double D, ref;
                        if (tz) { D = dryDelay + depth * lfo; ref = dry.push (c, x, dryDelay); }
                        else    { D = base + depth * 0.5 * (lfo + 1.0); ref = x; }
                        D = juce::jlimit (1.0, (double) line.size - 4.0, D);
                        const double wet = line.read (c, D);
                        line.buf[(size_t) c][(size_t) line.pos] = x + fb * fbState[(size_t) c];
                        fbState[(size_t) c] = wet;
                        // classic: dry + swept copy (notches); through-zero: the swept copy is
                        // subtracted, so the sound cancels completely where the two delays cross
                        d[i] = (T) (ref * (1.0 - mix * 0.5) + (tz ? -wet : wet) * mix * 0.5);
                    }
                    line.advance();
                    if (tz) dry.advance();
                    phase += inc;
                    if (phase >= 1.0) phase -= 1.0;
                }
                for (int c = 0; c < 2; ++c) { const double ph = std::fmod (phase + (c == 1 ? stereo : 0.0), 1.0), lfo = tri ? 1.0 - 4.0 * std::abs (ph - 0.5) : std::sin (2.0 * dsp::pi * ph); tell (c, (tz ? base + depth * lfo : base + depth * 0.5 * (lfo + 1.0)) * 1000.0 / r); }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                struct Panel : public juce::Component
                {
                    Panel (Flanger& f) : s ("Flanger")
                    {
                        addAndMakeVisible (s);
                        auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (f, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (f, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto c = [&] (const char* id) { auto* x = choices.add (new Choice (f, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                        g = { k ("rate", "Rate"), k ("depth", "Depth"), k ("delay", "Delay"), k ("fb", "Feedback"), k ("phase", "Stereo"), k ("mix", "Mix"),
                              c ("wave"), t ("sync", "Sync"), c ("note"), t ("tz", "Through-zero") };
                    }
                    void resized() override { layoutSection (s, getLocalBounds().reduced (10), g); }
                    Section s;
                    juce::OwnedArray<Knob> knobs;
                    juce::OwnedArray<Toggle> toggles;
                    juce::OwnedArray<Choice> choices;
                    std::vector<juce::Component*> g;
                };
                return std::make_unique<Panel> (*this);
            }

            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            dsp::DelayLine line, dry;
            std::array<double, maxChannels> fbState {};
            double phase = 0;
        };
    }

    std::unique_ptr<Processor> makeDelay()   { return std::make_unique<Delay>(); }
    std::unique_ptr<Processor> makeFlanger() { return std::make_unique<Flanger>(); }
    Info delayInfo()   { return Delay::info(); }
    Info flangerInfo() { return Flanger::info(); }
}
