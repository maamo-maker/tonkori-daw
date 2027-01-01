#include "FxProcessors.h"
#include "FxUI.h"
#include "SpaceDsp.h"
#include "RoomSim.h"
#include "../engine/Resample.h"

/*  Space processors, all in 64-bit (the host runs them in double precision; a 32-bit host
    path is widened at their input):

      Reverb   algorithmic: a 16-line feedback delay network with low, mid and high decay
               times, modulation, diffusion, early reflections, freeze
      Space    convolution with impulse responses: built-in spaces, any IR file (mono, stereo,
               true stereo), spaces captured with the DAW's sweep, and rooms rendered by the
               room simulator (RoomSim.h) from their size, surfaces and microphones, with the
               Tonkori room library written as IR files; length, damping, early/late and
               reverse reshape the response; zero latency
      Parhelion  sympathetic strings: tuned waveguides ring with whatever passes through, in the
               key and scale you set, or in the pitches the music is using (Listen). Formerly Halo
               (another company's plug-in name; docs/TRADEMARKS.md), and still fx.halo underneath: the
               id, the state keys and the preset file, so sessions saved with Halo load unchanged. */

namespace tonkori::fx
{
    namespace
    {
        using namespace space;

        inline juce::String secText (float v, int) { return v >= 10 ? juce::String (v, 1) + " s" : juce::String (v, 2) + " s"; }
        inline juce::String timesText (float v, int) { return juce::String (v, 2) + " x"; }
        inline double dbToGain (double db) { return db <= -59.9 ? 0.0 : std::pow (10.0, db / 20.0); }

        /** The space processors render in double; a float block is widened and narrowed here. */
        template <typename Fn>
        void inDouble (juce::AudioBuffer<float>& io, std::vector<std::vector<double>>& scratch, Fn&& fn)
        {
            const int ch = io.getNumChannels(), n = io.getNumSamples();
            if ((int) scratch.size() < ch) scratch.resize ((size_t) ch);
            std::vector<double*> ptrs ((size_t) ch);
            for (int c = 0; c < ch; ++c)
            {
                auto& v = scratch[(size_t) c];
                if ((int) v.size() < n) v.resize ((size_t) n);
                const float* s = io.getReadPointer (c);
                for (int i = 0; i < n; ++i) v[(size_t) i] = s[i];
                ptrs[(size_t) c] = v.data();
            }
            juce::AudioBuffer<double> d (ptrs.data(), ch, n);
            fn (d);
            for (int c = 0; c < ch; ++c)
            {
                float* t = io.getWritePointer (c);
                for (int i = 0; i < n; ++i) t[i] = (float) scratch[(size_t) c][(size_t) i];
            }
        }

        //==============================================================================
        // Reverb
        class Reverb : public Processor
        {
        public:
            Reverb() : Processor (info(), layout())
            {
                for (auto id : { "mix", "predelay", "size", "decay", "lowMult", "highMult", "lowCross", "highCross", "diffusion",
                                 "modulation", "early", "late", "width", "lowCut", "highCut", "freeze" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "fx.reverb", "Reverb", "Reverb", "Lexicon / Bricasti class",
                         "Algorithmic reverb: 16 modulated lines, decay set separately for lows, mids and highs, 64-bit" };
                i.width = 820; i.height = 440;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("predelay", "Pre-delay", logRange (0.0f, 500.0f, 40.0f), 20.0f, msText, "ms"));
                l.add (floatParam ("size", "Size", { 20.0f, 250.0f, 1.0f }, 100.0f, pctText, "%"));
                l.add (floatParam ("decay", "Decay", logRange (0.1f, 30.0f, 2.5f), 2.2f, secText, "s"));
                l.add (floatParam ("lowMult", "Low decay", logRange (0.25f, 3.0f, 1.0f), 1.2f, timesText));
                l.add (floatParam ("highMult", "High decay", logRange (0.1f, 1.5f, 0.5f), 0.5f, timesText));
                l.add (floatParam ("lowCross", "Low crossover", logRange (80.0f, 800.0f, 250.0f), 250.0f, hzText, "Hz"));
                l.add (floatParam ("highCross", "High crossover", logRange (1000.0f, 12000.0f, 4000.0f), 4000.0f, hzText, "Hz"));
                l.add (floatParam ("diffusion", "Diffusion", { 0.0f, 100.0f, 0.1f }, 75.0f, pctText, "%"));
                l.add (floatParam ("modulation", "Modulation", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (dbParam ("early", "Early reflections", -60.0f, 6.0f, -6.0f));
                l.add (dbParam ("late", "Late reverb", -60.0f, 6.0f, 0.0f));
                l.add (floatParam ("width", "Width", { 0.0f, 150.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("lowCut", "Low cut", logRange (10.0f, 1000.0f, 80.0f), 30.0f, hzText, "Hz"));
                l.add (floatParam ("highCut", "High cut", logRange (1000.0f, 22000.0f, 8000.0f), 16000.0f, hzText, "Hz"));
                l.add (boolParam ("freeze", "Freeze", false));
                return l;
            }

            void prepare (double r, int, int) override { fdn.prepare (r); applyParams(); }
            void resetState() override { fdn.reset(); }
            double getTailLengthSeconds() const override { return fdn.tailSeconds(); }
            bool processesInDouble() const override { return true; }

            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                inDouble (io, scratch, [this] (juce::AudioBuffer<double>& d) { render (d); });
            }

            Fdn::Params current() const
            {
                Fdn::Params q;
                q.size = p.at ("size")->load() * 0.01;
                q.decay = p.at ("decay")->load();
                q.lowMult = p.at ("lowMult")->load();
                q.highMult = p.at ("highMult")->load();
                q.lowCross = p.at ("lowCross")->load();
                q.highCross = p.at ("highCross")->load();
                q.diffusion = p.at ("diffusion")->load() * 0.01;
                q.modulation = p.at ("modulation")->load() * 0.01;
                q.preDelayMs = p.at ("predelay")->load();
                q.early = dbToGain (p.at ("early")->load());
                q.late = dbToGain (p.at ("late")->load());
                q.width = p.at ("width")->load() * 0.01;
                q.lowCut = p.at ("lowCut")->load();
                q.highCut = p.at ("highCut")->load();
                q.freeze = p.at ("freeze")->load() > 0.5f;
                return q;
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::map<juce::String, std::atomic<float>*> p;

        private:
            Fdn fdn;
            std::vector<std::vector<double>> scratch;

            void applyParams() { fdn.set (current()); }

            void render (juce::AudioBuffer<double>& io)
            {
                applyParams();
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                double* L = io.getWritePointer (0);
                double* R = ch > 1 ? io.getWritePointer (1) : nullptr;
                const double mix = p.at ("mix")->load() * 0.01;
                for (int i = 0; i < n; ++i)
                {
                    const double inL = L[i], inR = R != nullptr ? R[i] : L[i];
                    double wl, wr;
                    fdn.process (inL, inR, wl, wr);
                    L[i] = inL * (1.0 - mix) + wl * mix;
                    if (R != nullptr) R[i] = inR * (1.0 - mix) + wr * mix;
                }
            }
        };

        //==============================================================================
        // Space: convolution
        juce::File irLibrary()
        {
            return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Tonkori").getChildFile ("Impulse Responses");
        }

        const juce::StringArray& builtInSpaces()
        {
            static const juce::StringArray s { "Concert Hall", "Chamber", "Studio Room", "Plate", "Cathedral" };
            return s;
        }

        /** The "Space" menu: the built-in spaces, then "IR file", then "Room Simulator". */
        int roomSimulatorIndex() { return builtInSpaces().size() + 1; }

        const juce::StringArray& roomIds()
        {
            static const juce::StringArray s { "roomLength", "roomWidth", "roomHeight", "floor", "floorCover", "floorCoverage",
                                               "walls", "wallCover", "wallCoverage", "ceiling", "distance", "sources", "mics", "humidity" };
            return s;
        }

        juce::String metresText (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " m"; }

        /** A built-in space: the algorithmic reverb's true-stereo impulse response (L in, R in). */
        std::vector<std::vector<double>> renderSpace (int which, double rate)
        {
            Fdn::Params q;
            switch (which)
            {
                case 0: q.size = 1.4; q.decay = 2.6; q.lowMult = 1.3; q.highMult = 0.45; q.preDelayMs = 0; q.early = 0.5; break;
                case 1: q.size = 0.7; q.decay = 1.4; q.lowMult = 1.1; q.highMult = 0.6; q.preDelayMs = 0; q.early = 0.7; break;
                case 2: q.size = 0.4; q.decay = 0.6; q.highMult = 0.7; q.preDelayMs = 0; q.early = 1.0; q.diffusion = 0.6; break;
                case 3: q.size = 0.6; q.decay = 2.0; q.lowMult = 0.8; q.highMult = 0.9; q.preDelayMs = 0; q.early = 0.0; q.diffusion = 1.0; q.modulation = 0.0; break;
                default: q.size = 2.5; q.decay = 7.0; q.lowMult = 1.6; q.highMult = 0.35; q.preDelayMs = 0; q.early = 0.3; break;
            }
            q.modulation = which == 3 ? 0.0 : 0.15;
            const int len = (int) (rate * juce::jmin (12.0, q.decay * q.lowMult * 1.3 + 0.2));
            std::vector<std::vector<double>> ir (4, std::vector<double> ((size_t) len));
            for (int side = 0; side < 2; ++side)
            {
                Fdn f;
                f.prepare (rate);
                f.set (q);
                for (int i = 0; i < len; ++i)
                {
                    double l, r;
                    f.process (i == 0 && side == 0 ? 1.0 : 0.0, i == 0 && side == 1 ? 1.0 : 0.0, l, r);
                    ir[(size_t) (side * 2)][(size_t) i] = l;
                    ir[(size_t) (side * 2 + 1)][(size_t) i] = r;
                }
            }
            return ir;   // LL, LR, RL, RR
        }

        /** A loaded IR file at its own rate: 1, 2 or 4 channels (4 = LL, LR, RL, RR). */
        struct IrFile { std::vector<std::vector<double>> ch; double rate = 0; juce::String error; };

        IrFile readIr (const juce::File& f)
        {
            IrFile out;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr) { out.error = "Can't read " + f.getFileName(); return out; }
            const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30.0));
            const int ch = (int) r->numChannels;
            if (ch != 1 && ch != 2 && ch != 4) { out.error = f.getFileName() + " has " + juce::String (ch) + " channels: an IR has 1, 2 or 4 (true stereo)."; return out; }
            juce::AudioBuffer<float> b (ch, n);
            r->read (&b, 0, n, 0, true, true);
            out.rate = r->sampleRate;
            for (int c = 0; c < ch; ++c) out.ch.emplace_back (b.getReadPointer (c), b.getReadPointer (c) + n);
            return out;
        }

        std::vector<double> resampleIr (const std::vector<double>& x, double from, double to)
        {
            if (std::abs (from - to) < 0.5) return x;
            src::Resampler rs;
            if (! rs.prepare ((int) std::lround (from), (int) std::lround (to), 1)) return x;
            std::vector<float> in (x.begin(), x.end());
            const float* ptr = in.data();
            std::vector<std::vector<float>> out (1);
            rs.process (&ptr, (int) in.size(), out);
            rs.finish (out);
            return std::vector<double> (out[0].begin(), out[0].end());
        }

        /** IR shaping (offline): trim the leading silence, reverse, length, damping (the highs die
            sooner as the response goes on), early / late balance, pre-delay, normalised level. */
        struct Shape { double preDelayMs = 0, lengthPct = 100, damping = 0, earlyDb = 0, lateDb = 0; bool reverse = false; };

        void shapeIr (std::vector<std::vector<double>>& ch, double rate, const Shape& s)
        {
            if (ch.empty() || ch[0].empty()) return;
            size_t onset = ch[0].size();
            double peak = 0;
            for (auto& c : ch) for (auto v : c) peak = juce::jmax (peak, std::abs (v));
            for (auto& c : ch)
                for (size_t i = 0; i < c.size(); ++i)
                    if (std::abs (c[i]) > peak * 0.003) { onset = std::min (onset, i); break; }
            const size_t cut = onset > (size_t) (rate * 0.001) ? onset - (size_t) (rate * 0.001) : 0;
            for (auto& c : ch) c.erase (c.begin(), c.begin() + (long) std::min (cut, c.size()));

            if (s.reverse) for (auto& c : ch) std::reverse (c.begin(), c.end());

            const size_t len = std::max<size_t> (64, (size_t) (ch[0].size() * juce::jlimit (0.05, 1.0, s.lengthPct * 0.01)));
            const size_t fade = std::max<size_t> (1, len / 10);
            for (auto& c : ch)
            {
                c.resize (std::min (c.size(), len));
                for (size_t i = 0; i < fade && i < c.size(); ++i)
                    c[c.size() - 1 - i] *= 0.5 - 0.5 * std::cos (pi * (double) i / (double) fade);
            }

            if (s.damping > 0.001)
            {
                // a one-pole low-pass whose corner falls with time: 20 kHz at the start to 20 kHz * e^(-4 damping) at 1 s
                for (auto& c : ch)
                {
                    double z = 0;
                    for (size_t i = 0; i < c.size(); ++i)
                    {
                        const double t = (double) i / rate;
                        const double fc = juce::jmax (200.0, 20000.0 * std::exp (-4.0 * s.damping * t));
                        const double a = std::exp (-2.0 * pi * juce::jmin (fc, rate * 0.45) / rate);
                        z = c[i] * (1.0 - a) + z * a;
                        c[i] = z;
                    }
                }
            }

            const double ge = dbToGain (s.earlyDb), gl = dbToGain (s.lateDb);
            const double t1 = 0.07, t2 = 0.09;      // early up to 70 ms, crossfade to 90 ms
            for (auto& c : ch)
                for (size_t i = 0; i < c.size(); ++i)
                {
                    const double t = (double) i / rate;
                    const double w = t <= t1 ? 0.0 : t >= t2 ? 1.0 : (t - t1) / (t2 - t1);
                    c[i] *= ge * (1.0 - w) + gl * w;
                }

            // level: the strongest channel's energy to a fixed reference (-12 dB of a unit impulse)
            double e = 0;
            for (auto& c : ch) { double s2 = 0; for (auto v : c) s2 += v * v; e = juce::jmax (e, s2); }
            const double g = e > 0 ? 0.25 / std::sqrt (e) : 1.0;
            const size_t pd = (size_t) (juce::jmax (0.0, s.preDelayMs) * 0.001 * rate);
            for (auto& c : ch)
            {
                for (auto& v : c) v *= g;
                c.insert (c.begin(), pd, 0.0);
            }
        }

        /** Writes responses (1, 2 or 4 channels; 4 = LL, LR, RL, RR) as a 32-bit float WAV, peak at
            -6 dBFS; trim: leading silence trimmed to 1 ms, as Space plays a loaded file. */
        bool writeIr (std::vector<std::vector<double>> ch, double rate, const juce::File& f, bool trim = true)
        {
            if (ch.empty() || ch[0].empty()) return false;
            if (trim) { Shape plain; shapeIr (ch, rate, plain); }
            double peak = 0;
            for (auto& c : ch) for (auto v : c) peak = juce::jmax (peak, std::abs (v));
            const int n = (int) ch[0].size();
            juce::AudioBuffer<float> b ((int) ch.size(), n);
            for (size_t c = 0; c < ch.size(); ++c)
                for (int i = 0; i < n; ++i) b.setSample ((int) c, i, (float) (ch[c][(size_t) i] * 0.5 / juce::jmax (1e-12, peak)));
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
            if (! static_cast<juce::FileOutputStream*> (os.get())->openedOk()) return false;
            juce::WavAudioFormat wav;
            auto opts = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels ((int) ch.size()).withBitsPerSample (32)
                            .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
            auto w = wav.createWriterFor (os, opts);
            return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, n);
        }

        /** The Tonkori room library as IR files, one per room, into folder. Returns how many were
            written; error says why it stopped. */
        int writeRoomLibrary (const juce::File& folder, double rate, juce::String& error, const std::function<bool()>& stop = {})
        {
            if (! folder.createDirectory()) { error = "Can't create " + folder.getFullPathName(); return 0; }
            int written = 0;
            for (auto& lr : room::library())
            {
                if (stop && stop()) { error = "Stopped"; break; }
                const auto f = folder.getChildFile (juce::File::createLegalFileName (lr.name) + ".wav");
                if (! writeIr (room::render (lr.room, rate), rate, f)) { error = "Can't write " + f.getFullPathName(); break; }
                ++written;
            }
            return written;
        }

        /** The convolution engine for one IR setting: 2 paths (L->L, R->R) or 4 (true stereo). */
        struct SpaceEngine
        {
            std::vector<std::unique_ptr<Convolver>> paths;     // 2: L, R; 4: LL, LR, RL, RR
            double rate = 0;
            double seconds = 0;
            std::vector<float> envelope;                       // for the display: peak per 1/200 of the length
        };

        class Space : public Processor, private juce::Thread, private juce::Timer
        {
        public:
            Space() : Processor (info(), layout()), juce::Thread ("Space IR")
            {
                for (auto id : { "ir", "mix", "predelay", "length", "damping", "early", "late", "lowCut", "highCut", "width", "reverse" })
                    p[id] = rawPtr (id);
                for (auto& id : roomIds()) p[id] = rawPtr (id.toRawUTF8());
                startThread (juce::Thread::Priority::low);
                startTimer (150);
            }

            ~Space() override
            {
                stopTimer();
                signalThreadShouldExit();
                wake.signal();
                stopThread (4000);
                delete pending.exchange (nullptr);
                delete retired.exchange (nullptr);
            }

            static Info info()
            {
                Info i { "fx.space", "Space", "Reverb", "Altiverb class (convolution)",
                         "Convolution reverb: built-in spaces, your IR files, spaces captured with the DAW's sweep, rooms from the room simulator; zero latency, 64-bit" };
                i.width = 820; i.height = 650;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                auto names = builtInSpaces();
                names.add ("IR file");
                names.add ("Room Simulator");
                l.add (choiceParam ("ir", "Space", names, 0));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("predelay", "Pre-delay", logRange (0.0f, 250.0f, 30.0f), 0.0f, msText, "ms"));
                l.add (floatParam ("length", "Length", { 5.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("damping", "Damping", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (dbParam ("early", "Early", -60.0f, 6.0f, 0.0f));
                l.add (dbParam ("late", "Late", -60.0f, 6.0f, 0.0f));
                l.add (floatParam ("lowCut", "Low cut", logRange (10.0f, 1000.0f, 80.0f), 20.0f, hzText, "Hz"));
                l.add (floatParam ("highCut", "High cut", logRange (1000.0f, 22000.0f, 8000.0f), 22000.0f, hzText, "Hz"));
                l.add (floatParam ("width", "Width", { 0.0f, 150.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (boolParam ("reverse", "Reverse", false));
                // the room simulator (Space > Room Simulator); defaults: the library's Chamber Music Hall
                const room::Room d;
                juce::StringArray mats, mics;
                for (auto& m : room::materials()) mats.add (m.name);
                for (auto& m : room::micNames()) mics.add (m);
                l.add (floatParam ("roomLength", "Room length", logRange (1.5f, 120.0f, 15.0f), (float) d.length, metresText, "m"));
                l.add (floatParam ("roomWidth", "Room width", logRange (1.2f, 80.0f, 10.0f), (float) d.width, metresText, "m"));
                l.add (floatParam ("roomHeight", "Room height", logRange (2.0f, 50.0f, 6.0f), (float) d.height, metresText, "m"));
                l.add (choiceParam ("floor", "Floor", mats, d.floor));
                l.add (choiceParam ("floorCover", "Floor cover", mats, d.floorCover));
                l.add (floatParam ("floorCoverage", "Floor covered", { 0.0f, 100.0f, 0.1f }, (float) d.floorCoverage, pctText, "%"));
                l.add (choiceParam ("walls", "Walls", mats, d.walls));
                l.add (choiceParam ("wallCover", "Wall cover", mats, d.wallCover));
                l.add (floatParam ("wallCoverage", "Walls covered", { 0.0f, 100.0f, 0.1f }, (float) d.wallCoverage, pctText, "%"));
                l.add (choiceParam ("ceiling", "Ceiling", mats, d.ceiling));
                l.add (floatParam ("distance", "Distance", logRange (0.3f, 100.0f, 6.0f), (float) d.distance, metresText, "m"));
                l.add (floatParam ("sources", "Source spread", { 0.0f, 40.0f, 0.01f }, (float) d.sourceWidth, metresText, "m"));
                l.add (choiceParam ("mics", "Microphones", mics, d.mics));
                l.add (floatParam ("humidity", "Humidity", { 10.0f, 100.0f, 0.1f }, (float) d.humidity, pctText, "%"));
                return l;
            }

            void prepare (double r, int, int) override
            {
                if (std::abs (r - preparedRate) > 0.5) { preparedRate = r; requestBuild(); }
                for (auto& f : filters) for (auto& q : f) q.reset();
                setFilters();
            }

            void resetState() override { if (current) for (auto& c : current->paths) c->reset(); }
            double getTailLengthSeconds() const override { return current ? current->seconds : 3.0; }
            bool processesInDouble() const override { return true; }

            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                inDouble (io, scratch, [this] (juce::AudioBuffer<double>& d) { render (d); });
            }

            void writeExtraState (juce::ValueTree& t) const override { t.setProperty ("irFile", irFile.getFullPathName(), nullptr); }
            void readExtraState (const juce::ValueTree& t) override
            {
                const auto path = t.getProperty ("irFile").toString();
                irFile = path.isNotEmpty() ? juce::File (path) : juce::File();
                requestBuild();
            }

            /** Loads an IR file (and selects "IR file"). */
            void loadFile (const juce::File& f)
            {
                irFile = f;
                if (auto* prm = apvts.getParameter ("ir"))
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) builtInSpaces().size()));
                requestBuild();
            }

            juce::File currentFile() const { return irFile; }

            /** The room the room simulator's settings describe (sizes clamped as it renders them). */
            room::Room roomSettings() const
            {
                room::Room r;
                r.length = p.at ("roomLength")->load(); r.width = p.at ("roomWidth")->load(); r.height = p.at ("roomHeight")->load();
                r.floor = (int) p.at ("floor")->load(); r.floorCover = (int) p.at ("floorCover")->load(); r.floorCoverage = p.at ("floorCoverage")->load();
                r.walls = (int) p.at ("walls")->load(); r.wallCover = (int) p.at ("wallCover")->load(); r.wallCoverage = p.at ("wallCoverage")->load();
                r.ceiling = (int) p.at ("ceiling")->load();
                r.distance = p.at ("distance")->load(); r.sourceWidth = p.at ("sources")->load();
                r.mics = (int) p.at ("mics")->load(); r.humidity = p.at ("humidity")->load();
                return room::clamped (r);
            }

            /** Writes the Tonkori room library into folder as IR files (on Space's own thread). */
            void writeLibraryTo (const juce::File& folder)
            {
                { const juce::ScopedLock sl (statusLock); libraryFolder = folder; }
                libraryRequested = true;
                wake.signal();
            }

            /** Saves the response Space is playing as an IR file (on Space's own thread). */
            void saveResponseTo (const juce::File& f)
            {
                { const juce::ScopedLock sl (statusLock); saveFile = f; }
                saveRequested = true;
                wake.signal();
            }
            juce::String status() const { const juce::ScopedLock sl (statusLock); return statusText; }
            std::vector<float> envelope() const { const juce::ScopedLock sl (statusLock); return shownEnvelope; }
            std::vector<float> envelopeRegions() const { const juce::ScopedLock sl (statusLock); return shownRegions; }     // which region of pitch each of them is (-1: none)

            /** Tests: wait for the engine built from the current settings. */
            bool waitForEngine (int ms)
            {
                for (int t = 0; t < ms; t += 5)
                {
                    // the request first: run() marks itself building before it takes a request, so a request read as gone
                    // means building is already true, until the engine is pending
                    if (! buildRequested.load() && ! building.load() && (current != nullptr || pending.load() != nullptr)) return true;
                    juce::Thread::sleep (5);
                }
                return false;
            }

            std::unique_ptr<juce::Component> createPanel() override;
            std::map<juce::String, std::atomic<float>*> p;

        private:
            std::unique_ptr<SpaceEngine> current;                         // audio thread's
            std::atomic<SpaceEngine*> pending { nullptr }, retired { nullptr };
            std::atomic<bool> buildRequested { false }, building { false };
            juce::WaitableEvent wake;
            double preparedRate = 0;
            juce::File irFile;
            std::array<std::array<Biquad, 2>, 2> filters {};
            std::vector<std::vector<double>> scratch;
            std::vector<double> wetL, wetR, tmp;
            float fadeIn = 1.0f;
            bool quiet = true;                                            // audio thread's: the last block was silent, in and out
            static constexpr double quietBelow = 1.0e-7;                  // -140 dBFS
            juce::CriticalSection statusLock;
            juce::String statusText { "Preparing..." };
            std::vector<float> shownEnvelope, shownRegions;
            juce::String shapeKey;
            float lowCutSet = -1, highCutSet = -1;
            std::atomic<bool> libraryRequested { false }, saveRequested { false };
            juce::File libraryFolder, saveFile;                           // statusLock
            std::vector<std::vector<double>> playing;                     // statusLock: the shaped response the engine plays
            double playingRate = 0;
        public:
            std::atomic<int> lastLibraryCount { -1 };
        private:

            juce::String key() const
            {
                juce::String k;
                for (auto id : { "ir", "predelay", "length", "damping", "early", "late", "reverse" }) k << p.at (id)->load() << ";";
                if ((int) p.at ("ir")->load() == roomSimulatorIndex())
                    for (auto& id : roomIds()) k << p.at (id)->load() << ";";
                return k + irFile.getFullPathName() + ";" + juce::String (preparedRate);
            }

            void requestBuild() { buildRequested = true; wake.signal(); }

            void timerCallback() override
            {
                delete retired.exchange (nullptr);                  // engines the audio thread let go of
                const auto k = key();
                if (k != shapeKey) { shapeKey = k; requestBuild(); }
            }

            void setFilters()
            {
                const double r = preparedRate > 0 ? preparedRate : 48000.0;
                const float lc = p.at ("lowCut")->load(), hc = p.at ("highCut")->load();
                if (lc == lowCutSet && hc == highCutSet) return;
                lowCutSet = lc; highCutSet = hc;
                for (auto& f : filters)
                {
                    f[0].set (Biquad::Kind::highPass, lc, 0.7071, 0, r);
                    f[1].set (Biquad::Kind::lowPass, juce::jmin ((double) hc, r * 0.45), 0.7071, 0, r);
                }
            }

            void run() override
            {
                while (! threadShouldExit())
                {
                    wake.wait (500);
                    if (threadShouldExit()) break;
                    if (libraryRequested.exchange (false)) writeLibrary();
                    if (saveRequested.exchange (false)) saveResponse();
                    if (! buildRequested.load() || preparedRate <= 0) continue;
                    building = true;                    // before the request is taken: waitForEngine never sees neither
                    buildRequested = false;
                    build();
                    building = false;
                }
            }

            void build()
            {
                const double rate = preparedRate;
                const int which = (int) p.at ("ir")->load();
                std::vector<std::vector<double>> ch;
                juce::String what;
                if (which < builtInSpaces().size())
                {
                    ch = renderSpace (which, rate);
                    what = builtInSpaces()[which] + " (built in, true stereo)";
                }
                else if (which == roomSimulatorIndex())
                {
                    const auto r = roomSettings();
                    room::RenderInfo ri;
                    ch = room::render (r, rate, {}, &ri);
                    what = "Room " + juce::String (r.length, 1) + " x " + juce::String (r.width, 1) + " x " + juce::String (r.height, 1) + " m, "
                         + juce::String (juce::roundToInt (room::volume (r))) + " m3, decay " + juce::String (room::midOf (ri.decay), 2) + " s (Eyring)";
                }
                else
                {
                    if (! irFile.existsAsFile()) { setStatus ("Choose an IR file (Load IR...)."); return; }
                    auto f = readIr (irFile);
                    if (f.error.isNotEmpty()) { setStatus (f.error); return; }
                    for (auto& c : f.ch) ch.push_back (resampleIr (c, f.rate, rate));
                    what = irFile.getFileNameWithoutExtension() + " (" + juce::String ((int) ch.size()) + " ch, " + juce::String (f.rate / 1000.0, 1) + " kHz)";
                }
                if (threadShouldExit()) return;
                Shape s;
                s.preDelayMs = p.at ("predelay")->load();
                s.lengthPct = p.at ("length")->load();
                s.damping = p.at ("damping")->load() * 0.01;
                s.earlyDb = p.at ("early")->load();
                s.lateDb = p.at ("late")->load();
                s.reverse = p.at ("reverse")->load() > 0.5f;
                shapeIr (ch, rate, s);
                {
                    const juce::ScopedLock sl (statusLock);
                    playing = ch;
                    playingRate = rate;
                }

                auto e = std::make_unique<SpaceEngine>();
                e->rate = rate;
                e->seconds = ch.empty() ? 0.0 : ch[0].size() / rate;
                // 1 channel: the same response on both sides; 2: L and R; 4: true stereo
                std::vector<std::vector<double>> paths;
                if (ch.size() == 1)      paths = { ch[0], ch[0] };
                else if (ch.size() == 2) paths = { ch[0], ch[1] };
                else                     paths = ch;
                for (auto& irc : paths)
                {
                    auto c = std::make_unique<Convolver>();
                    c->prepare (irc);
                    e->paths.push_back (std::move (c));
                }
                const size_t n = paths.empty() ? 0 : paths[0].size();
                for (int k = 0; k < 200 && n > 0; ++k)
                {
                    double m = 0;
                    for (auto& irc : paths)
                        for (size_t i = n * (size_t) k / 200; i < n * (size_t) (k + 1) / 200; ++i) m = juce::jmax (m, std::abs (irc[i]));
                    e->envelope.push_back ((float) m);
                }
                // which region of pitch rings at each of them; brought up to the same level first, as the end of a space is very soft
                std::vector<float> regions;
                spectral::Measurer measurer; measurer.setRate (rate);
                for (int k = 0; k < 200 && n > 0; ++k)
                {
                    const auto from = (juce::int64) (n * (size_t) k / 200) - (k == 0 ? 0 : spectral::Measurer::size / 4);
                    double most = 0.0; auto at = [&] (int i) { const auto j = from + i; return j >= 0 && j < (juce::int64) n ? paths[0][(size_t) j] : 0.0; };
                    for (int i = 0; i < spectral::Measurer::size; ++i) most = juce::jmax (most, std::abs (at (i)));
                    regions.push_back (most < 1.0e-9 ? -1.0f : (float) spectral::spectralPosition (measurer.measure ([&] (int i) { return (float) (at (i) / most); })));
                }
                {
                    const juce::ScopedLock sl (statusLock);
                    statusText = what + ", " + juce::String (e->seconds, 2) + " s";
                    shownEnvelope = e->envelope;
                    shownRegions = std::move (regions);
                }
                while (! threadShouldExit() && pending.load() != nullptr) juce::Thread::sleep (5);   // the last one not yet taken
                delete pending.exchange (e.release());
            }

            void setStatus (const juce::String& s) { const juce::ScopedLock sl (statusLock); statusText = s; }

            void writeLibrary()
            {
                juce::File folder;
                { const juce::ScopedLock sl (statusLock); folder = libraryFolder; }
                setStatus ("Writing the Tonkori room library...");
                juce::String error;
                const int n = writeRoomLibrary (folder, 48000.0, error, [this] { return threadShouldExit(); });
                setStatus (error.isEmpty() ? "Wrote " + juce::String (n) + " rooms to " + folder.getFullPathName() + " (Load IR > Library)"
                                           : error + " (" + juce::String (n) + " written)");
                lastLibraryCount = n;
            }

            void saveResponse()
            {
                juce::File f;
                std::vector<std::vector<double>> ch;
                double rate = 0;
                {
                    const juce::ScopedLock sl (statusLock);
                    f = saveFile; ch = playing; rate = playingRate;
                }
                // what plays has its pre-delay and shaping in it: written as heard
                const bool ok = rate > 0 && writeIr (ch, rate, f, false);
                setStatus (ok ? "Saved " + f.getFileName() + " in " + f.getParentDirectory().getFullPathName() : "Couldn't write " + f.getFullPathName());
            }

            void render (juce::AudioBuffer<double>& io)
            {
                if (auto* next = pending.exchange (nullptr))
                {
                    if (retired.load() == nullptr) retired = current.release();
                    current.reset (next);
                    // fade the new response in over 20 ms only if something was sounding: with silence before it there is
                    // nothing to cross from, and a fade would only take the level off the start of the next sound
                    fadeIn = quiet ? 1.0f : 0.0f;
                }
                setFilters();
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                double* L = io.getWritePointer (0);
                double* R = ch > 1 ? io.getWritePointer (1) : nullptr;
                double inPeak = 0;
                for (int i = 0; i < n; ++i) inPeak = std::max (inPeak, std::max (std::abs (L[i]), R != nullptr ? std::abs (R[i]) : 0.0));
                if ((int) wetL.size() < n) { wetL.resize ((size_t) n); wetR.resize ((size_t) n); tmp.resize ((size_t) n); }
                const double mix = p.at ("mix")->load() * 0.01, width = p.at ("width")->load() * 0.01;
                if (current == nullptr || current->paths.size() < 2)
                {
                    for (int i = 0; i < n; ++i) { L[i] *= 1.0 - mix; if (R) R[i] *= 1.0 - mix; }
                    quiet = inPeak < quietBelow;
                    return;
                }
                auto& pa = current->paths;
                const double* inR = R != nullptr ? R : L;
                if (pa.size() == 4)
                {
                    pa[0]->process (L, wetL.data(), n);
                    pa[2]->process (inR, tmp.data(), n);
                    for (int i = 0; i < n; ++i) wetL[(size_t) i] += tmp[(size_t) i];
                    pa[1]->process (L, wetR.data(), n);
                    pa[3]->process (inR, tmp.data(), n);
                    for (int i = 0; i < n; ++i) wetR[(size_t) i] += tmp[(size_t) i];
                }
                else
                {
                    pa[0]->process (L, wetL.data(), n);
                    pa[1]->process (inR, wetR.data(), n);
                }
                const float step = 1.0f / (float) juce::jmax (1.0, current->rate * 0.02);
                double wetPeak = 0;
                for (int i = 0; i < n; ++i)
                {
                    double wl = wetL[(size_t) i], wr = wetR[(size_t) i];
                    const double m = 0.5 * (wl + wr), sd = 0.5 * (wl - wr) * width;
                    wl = m + sd; wr = m - sd;
                    for (auto& f : filters[0]) wl = f.process (wl);
                    for (auto& f : filters[1]) wr = f.process (wr);
                    wetPeak = std::max (wetPeak, std::max (std::abs (wl), std::abs (wr)));
                    const double fi = fadeIn;
                    if (fadeIn < 1.0f) fadeIn = juce::jmin (1.0f, fadeIn + step);
                    L[i] = L[i] * (1.0 - mix) + wl * mix * fi;
                    if (R != nullptr) R[i] = R[i] * (1.0 - mix) + wr * mix * fi;
                }
                quiet = std::max (inPeak, wetPeak) < quietBelow;
            }
        };

        //==============================================================================
        // Parhelion (formerly Halo; the class keeps the old name, as the id does): sympathetic strings
        const juce::StringArray& keyNames() { static const juce::StringArray k { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; return k; }
        const juce::StringArray& scaleNames()
        {
            static const juce::StringArray s { "Major", "Minor", "Dorian", "Mixolydian", "Pentatonic major", "Pentatonic minor",
                                               "Harmonic series", "Whole tone", "Chromatic" };
            return s;
        }
        int scaleMask (int scale)
        {
            static const int m[] { 0b101010110101, 0b010110101101, 0b011010101101, 0b011010110101, 0b001010010101, 0b010010101001,
                                   0b010010010001 /* root, M3, 5, m7 (harmonics 4,5,6,7) */, 0b010101010101, 0b111111111111 };
            return m[juce::jlimit (0, 8, scale)];
        }

        class Halo : public Processor
        {
        public:
            static constexpr int maxCourses = 24;

            Halo() : Processor (info(), layout())
            {
                for (auto id : { "mode", "key", "scale", "low", "high", "courses", "sustain", "brightness", "stiffness", "detune",
                                 "excite", "spread", "duck", "memory", "tone", "mix" })
                    p[id] = rawPtr (id);
                for (int i = 0; i < 12; ++i) notes[(size_t) i] = rawPtr (("n" + juce::String (i)).toRawUTF8());
            }

            static Info info()
            {
                Info i { "fx.halo", "Parhelion", "Creative & Multi-FX", "Tonkori original",
                         "Sympathetic strings: tuned strings ring with whatever passes through, in your key or in the pitches the music is using" };
                i.formerly = { "Halo" };
                i.width = 860; i.height = 590;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("mode", "Tuning", { "Key and scale", "Listen (follows the music)", "Chosen notes" }, 0));
                l.add (choiceParam ("key", "Key", keyNames(), 0));
                l.add (choiceParam ("scale", "Scale", scaleNames(), 0));
                l.add (floatParam ("low", "Lowest note", { 24.0f, 96.0f, 1.0f }, 40.0f, [] (float v, int) { return noteText ((int) v); }));
                l.add (floatParam ("high", "Highest note", { 36.0f, 108.0f, 1.0f }, 88.0f, [] (float v, int) { return noteText ((int) v); }));
                l.add (floatParam ("courses", "Strings", { 4.0f, (float) maxCourses, 1.0f }, 18.0f, [] (float v, int) { return juce::String ((int) v); }));
                l.add (floatParam ("sustain", "Sustain", logRange (0.2f, 30.0f, 4.0f), 4.0f, secText, "s"));
                l.add (floatParam ("brightness", "Brightness", { 0.0f, 100.0f, 0.1f }, 60.0f, pctText, "%"));
                l.add (floatParam ("stiffness", "Stiffness", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("detune", "Detune", { 0.0f, 25.0f, 0.1f }, 3.0f, [] (float v, int) { return juce::String (v, 1) + " cents"; }));
                l.add (floatParam ("excite", "Excite tilt", { -12.0f, 12.0f, 0.1f }, 0.0f, [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }));
                l.add (floatParam ("spread", "Spread", { 0.0f, 100.0f, 0.1f }, 70.0f, pctText, "%"));
                l.add (floatParam ("duck", "Duck", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("memory", "Listen memory", logRange (1.0f, 30.0f, 6.0f), 6.0f, secText, "s"));
                l.add (floatParam ("tone", "Tone", { -12.0f, 12.0f, 0.1f }, 0.0f, [] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 35.0f, pctText, "%"));
                for (int i = 0; i < 12; ++i)
                    l.add (boolParam ("n" + juce::String (i), "Note " + keyNames()[i], i == 0 || i == 4 || i == 7));
                return l;
            }

            static juce::String noteText (int m) { return keyNames()[((m % 12) + 12) % 12] + juce::String (m / 12 - 1); }

            void prepare (double r, int, int) override
            {
                for (auto& c : voices) for (auto& v : c) v.prepare (r);
                chromaFft = std::make_unique<acoustics::Fft> (4096);
                chromaIn.assign (4096, 0.0);
                chromaPos = 0;
                chroma.fill (0.0);
                tuned = false;
                exciteLo.reset(); exciteHi.reset();
                for (auto& t : toneF) for (auto& f : t) f.reset();
                env = 0;
                lastTuneKey.clear();
            }

            /** What prepare() sets, nothing allocated: the strings silent and retuned at once (not gliding from where they
                were), the filters, the duck and the listening as new. A reset Parhelion plays as a fresh one, bit for bit. */
            void resetState() override
            {
                for (auto& c : voices) for (auto& v : c) v.clear();
                std::fill (chromaIn.begin(), chromaIn.end(), 0.0);
                chromaPos = 0;
                chroma.fill (0.0);
                listenMask = 0b000010010001;
                tuned = false;
                lastTuneKey.clear();
                exciteLo.reset(); exciteHi.reset();
                for (auto& t : toneF) for (auto& f : t) f.reset();
                env = 0;
            }
            double getTailLengthSeconds() const override { return juce::jmin (30.0, (double) p.at ("sustain")->load() * 1.1); }
            bool processesInDouble() const override { return true; }

            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                inDouble (io, scratch, [this] (juce::AudioBuffer<double>& d) { render (d); });
            }

            /** For the display and tests: the strings' notes (MIDI, fractional) and their energy. */
            struct Course { double note = 0; float energy = 0; };
            std::vector<Course> courses() const
            {
                std::vector<Course> r;
                const int n = shownCount.load();
                for (int i = 0; i < n; ++i) r.push_back ({ shownNote[(size_t) i].load(), shownEnergy[(size_t) i].load() });
                return r;
            }
            /** Listen mode: the pitch classes it hears (bit mask). */
            int heardMask() const { return heard.load(); }

            std::unique_ptr<juce::Component> createPanel() override;
            std::map<juce::String, std::atomic<float>*> p;

        private:
            std::array<std::array<StringVoice, 2>, maxCourses> voices;
            int count = 0;
            bool tuned = false;
            juce::String lastTuneKey;
            std::array<std::atomic<double>, maxCourses> shownNote {};
            std::array<std::atomic<float>, maxCourses> shownEnergy {};
            std::atomic<int> shownCount { 0 }, heard { 0 };
            std::array<std::atomic<float>*, 12> notes {};
            std::array<double, maxCourses> pan {};
            std::unique_ptr<acoustics::Fft> chromaFft;
            std::vector<double> chromaIn;
            int chromaPos = 0;
            std::array<double, 12> chroma {};
            int listenMask = 0b000010010001;          // until it has heard something: C major triad
            Biquad exciteLo, exciteHi;
            std::array<std::array<Biquad, 2>, 2> toneF {};
            double env = 0;
            std::vector<std::vector<double>> scratch;

            int mask() const
            {
                const int mode = (int) p.at ("mode")->load();
                if (mode == 1) return listenMask;
                if (mode == 2)
                {
                    int m = 0;
                    for (int i = 0; i < 12; ++i) if (notes[(size_t) i]->load() > 0.5f) m |= 1 << i;
                    return m != 0 ? m : 1;
                }
                const int key = (int) p.at ("key")->load();
                const int sm = scaleMask ((int) p.at ("scale")->load());
                int m = 0;
                for (int i = 0; i < 12; ++i) if (sm & (1 << i)) m |= 1 << ((i + key) % 12);
                return m;
            }

            /** The notes for the strings: every note of the set within the range, thinned evenly to the string count. */
            std::vector<int> chooseNotes() const
            {
                const int lo = (int) p.at ("low")->load(), hi = juce::jmax (lo, (int) p.at ("high")->load());
                const int m = mask(), want = (int) p.at ("courses")->load();
                std::vector<int> all;
                for (int n = lo; n <= hi; ++n) if (m & (1 << (n % 12))) all.push_back (n);
                if ((int) all.size() <= want) return all;
                std::vector<int> r;
                for (int k = 0; k < want; ++k) r.push_back (all[(size_t) std::lround ((double) k * (all.size() - 1) / juce::jmax (1, want - 1))]);
                r.erase (std::unique (r.begin(), r.end()), r.end());
                return r;
            }

            void retune (bool immediate)
            {
                const double rate = getSampleRate() > 0 ? getSampleRate() : 48000.0;
                const auto chosen = chooseNotes();
                const double bright = p.at ("brightness")->load() * 0.01;
                const double lossA = 0.85 * (1.0 - bright);
                const double disp = p.at ("stiffness")->load() * 0.01 * 0.6;
                const double cents = p.at ("detune")->load();
                const double t60 = p.at ("sustain")->load();
                count = (int) chosen.size();
                for (int k = 0; k < count; ++k)
                {
                    for (int s = 0; s < 2; ++s)
                    {
                        const double note = chosen[(size_t) k] + (s == 0 ? -0.5 : 0.5) * cents * 0.01;
                        const double f0 = juce::jlimit (20.0, rate * 0.2, midiHz (note));
                        auto& v = voices[(size_t) k][(size_t) s];
                        v.lossA = lossA;
                        v.disp = disp;
                        v.target = StringVoice::tunedLength (f0, rate, lossA, disp);
                        if (immediate) v.length = v.target;
                        // the fundamental decays by 60 dB in 'sustain': the loss filter's own attenuation at f0 made up
                        const double w = 2 * pi * f0 / rate;
                        const double lossMag = (1.0 - lossA) / std::abs (1.0 - lossA * std::polar (1.0, -w));
                        v.gain = juce::jmin (0.99999, std::pow (10.0, -3.0 / (f0 * juce::jmax (0.05, t60))) / lossMag);
                    }
                    shownNote[(size_t) k] = chosen[(size_t) k];
                    // across the stereo field: alternate sides, wider as the notes rise
                    pan[(size_t) k] = (k % 2 == 0 ? -1.0 : 1.0) * (0.25 + 0.75 * (double) k / juce::jmax (1, count - 1));
                }
                shownCount = count;
            }

            void listen (const double* mono, int n, double rate)
            {
                const double memory = p.at ("memory")->load();
                for (int i = 0; i < n; ++i)
                {
                    chromaIn[(size_t) chromaPos++] = mono[i];
                    if (chromaPos < 4096) continue;
                    // a Hann-windowed frame; its spectrum folded onto the 12 pitch classes (60 Hz - 2 kHz)
                    std::vector<double> w (4096);
                    for (int k = 0; k < 4096; ++k) w[(size_t) k] = chromaIn[(size_t) k] * (0.5 - 0.5 * std::cos (2 * pi * k / 4095.0));
                    std::vector<acoustics::cd> X (2049);
                    chromaFft->forward (w.data(), X.data());
                    std::array<double, 12> c {};
                    for (int k = 1; k < 2049; ++k)
                    {
                        const double f = k * rate / 4096.0;
                        if (f < 60.0 || f > 2000.0) continue;
                        const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
                        c[(size_t) (((int) std::lround (midi) % 12 + 12) % 12)] += std::norm (X[(size_t) k]);
                    }
                    const double decay = std::exp (-2048.0 / (rate * memory));
                    double top = 0;
                    for (int k = 0; k < 12; ++k) { chroma[(size_t) k] = chroma[(size_t) k] * decay + c[(size_t) k]; top = juce::jmax (top, chroma[(size_t) k]); }
                    if (top > 1e-6)
                    {
                        // the strongest pitch classes, up to seven, at least a third of the strongest
                        std::array<int, 12> order;
                        for (int k = 0; k < 12; ++k) order[(size_t) k] = k;
                        std::sort (order.begin(), order.end(), [this] (int a, int b) { return chroma[(size_t) a] > chroma[(size_t) b]; });
                        int m = 0;
                        for (int k = 0; k < 7; ++k) if (chroma[(size_t) order[(size_t) k]] > top / 3.0) m |= 1 << order[(size_t) k];
                        listenMask = m;
                        heard = m;
                    }
                    std::copy (chromaIn.begin() + 2048, chromaIn.end(), chromaIn.begin());
                    chromaPos = 2048;
                }
            }

            void render (juce::AudioBuffer<double>& io)
            {
                const double rate = getSampleRate() > 0 ? getSampleRate() : 48000.0;
                const int n = io.getNumSamples(), ch = io.getNumChannels();
                double* L = io.getWritePointer (0);
                double* R = ch > 1 ? io.getWritePointer (1) : nullptr;
                std::vector<double> mono ((size_t) n);
                for (int i = 0; i < n; ++i) mono[(size_t) i] = R ? 0.5 * (L[i] + R[i]) : L[i];

                if ((int) p.at ("mode")->load() == 1) listen (mono.data(), n, rate);
                juce::String tk;
                for (auto id : { "mode", "key", "scale", "low", "high", "courses", "sustain", "brightness", "stiffness", "detune" }) tk << p.at (id)->load() << ";";
                tk << mask();
                if (tk != lastTuneKey) { retune (! tuned); tuned = true; lastTuneKey = tk; }

                const double tilt = p.at ("excite")->load();
                exciteLo.set (Biquad::Kind::lowShelf, 300.0, 0.7071, -tilt * 0.5, rate);
                exciteHi.set (Biquad::Kind::highShelf, 3000.0, 0.7071, tilt * 0.5, rate);
                const double tone = p.at ("tone")->load();
                for (auto& t : toneF)
                {
                    t[0].set (Biquad::Kind::lowShelf, 300.0, 0.7071, -tone * 0.5, rate);
                    t[1].set (Biquad::Kind::highShelf, 3000.0, 0.7071, tone * 0.5, rate);
                }
                const double mix = p.at ("mix")->load() * 0.01, spread = p.at ("spread")->load() * 0.01, duck = p.at ("duck")->load() * 0.01;
                const double norm = 2.5 / std::sqrt ((double) juce::jmax (1, count));
                const double att = std::exp (-1.0 / (0.005 * rate)), rel = std::exp (-1.0 / (0.3 * rate));
                std::array<double, maxCourses> gl {}, gr {};
                for (int k = 0; k < count; ++k)
                {
                    const double a = (pan[(size_t) k] * spread + 1.0) * 0.25 * pi;   // equal-power
                    gl[(size_t) k] = std::cos (a); gr[(size_t) k] = std::sin (a);
                }
                for (int i = 0; i < n; ++i)
                {
                    const double x = exciteHi.process (exciteLo.process (mono[(size_t) i]));
                    double wl = 0, wr = 0;
                    for (int k = 0; k < count; ++k)
                    {
                        double s = 0;
                        for (auto& v : voices[(size_t) k]) s += v.process (x * (1.0 - v.gain) * 4.0);
                        wl += s * gl[(size_t) k];
                        wr += s * gr[(size_t) k];
                    }
                    // duck: the strings step back while the input is loud
                    const double a = std::abs (mono[(size_t) i]);
                    env = a > env ? att * env + (1 - att) * a : rel * env + (1 - rel) * a;
                    const double envDb = 20.0 * std::log10 (env + 1e-9);
                    const double dg = duck > 0 ? std::pow (10.0, -juce::jlimit (0.0, 24.0 * duck, (envDb + 36.0) * duck) / 20.0) : 1.0;
                    wl = toneF[0][1].process (toneF[0][0].process (wl)) * norm * dg;
                    wr = toneF[1][1].process (toneF[1][0].process (wr)) * norm * dg;
                    L[i] = L[i] * (1.0 - mix) + wl * mix;
                    if (R != nullptr) R[i] = R[i] * (1.0 - mix) + wr * mix;
                }
                for (int k = 0; k < count; ++k)
                { shownEnergy[(size_t) k] = (float) std::sqrt (voices[(size_t) k][0].energy + voices[(size_t) k][1].energy); tell (k, shownEnergy[(size_t) k].load()); }
                for (int k = count; k < maxCourses; ++k) tell (k, 0);
            }
        };

        //==============================================================================
        // Panels
        class ReverbPanel : public juce::Component
        {
        public:
            explicit ReverbPanel (Reverb& r) : proc (r), space ("Space"), colour ("Colour"), balance ("Balance")
            {
                for (auto* s : { &space, &colour, &balance }) addAndMakeVisible (*s);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (r, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (r, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                g1 = { k ("size", "Size"), k ("predelay", "Pre-delay"), k ("decay", "Decay"), k ("diffusion", "Diffusion"), k ("modulation", "Modulation") };
                g2 = { k ("lowMult", "Low x"), k ("lowCross", "Low at"), k ("highMult", "High x"), k ("highCross", "High at"), k ("lowCut", "Low cut"), k ("highCut", "High cut") };
                g3 = { k ("early", "Early"), k ("late", "Late"), k ("width", "Width"), k ("mix", "Mix"), t ("freeze", "Freeze") };
                addAndMakeVisible (curve);
                curve.proc = &r;
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                curve.setBounds (r.removeFromTop (110));
                r.removeFromTop (6);
                const int h = (r.getHeight() - 12) / 3;
                layoutSection (space, r.removeFromTop (h), g1); r.removeFromTop (6);
                layoutSection (colour, r.removeFromTop (h), g2); r.removeFromTop (6);
                layoutSection (balance, r, g3);
            }

        private:
            Reverb& proc;
            Section space, colour, balance;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            std::vector<juce::Component*> g1, g2, g3;

            /** Decay time across frequency (the three bands and their crossovers). */
            struct Curve : public juce::Component, private juce::Timer
            {
                Reverb* proc = nullptr;
                Curve() { startTimerHz (10); }
                void timerCallback() override { repaint(); }
                void paint (juce::Graphics& g) override
                {
                    auto r = getLocalBounds().toFloat();
                    g.setColour (col::bg); g.fillRoundedRectangle (r, 4);
                    if (proc == nullptr) return;
                    const auto q = proc->current();
                    const double maxRt = juce::jmax (0.5, q.decay * juce::jmax (1.0, q.lowMult) * 1.15);
                    auto x = [&] (double f) { return r.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * r.getWidth(); };
                    auto y = [&] (double rt) { return r.getBottom() - 8 - (float) (rt / maxRt) * (r.getHeight() - 22); };
                    juce::Path p;
                    for (double f = 20; f <= 20000; f *= 1.05)
                    {
                        // the absorption filters' crossover shape between the three decay times
                        const double wl = 1.0 / (1.0 + std::pow (f / q.lowCross, 2)), wh = 1.0 / (1.0 + std::pow (q.highCross / f, 2));
                        const double rt = q.decay * (wl * q.lowMult + wh * q.highMult + (1 - wl - wh));
                        if (f == 20) p.startNewSubPath (x (f), y (rt)); else p.lineTo (x (f), y (rt));
                    }
                    const auto hues = [&] (float alpha) { return spectral::octaves (r.getX(), r.getRight(), 20.0, 20000.0, col::bg, alpha); };
                    if (spectral::inSpectra()) { auto fill = p; fill.lineTo (r.getRight(), fill.getCurrentPosition().y); fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath(); juce::Graphics::ScopedSaveState s (g); juce::Path well; well.addRoundedRectangle (r, 4.0f); g.reduceClipRegion (well); g.setGradientFill (hues (0.5f)); g.fillPath (fill); }
                    g.setColour (col::accent);
                    g.strokePath (p, juce::PathStrokeType (2.0f));
                    g.setColour (col::textDim);
                    g.setFont (tonkori::ui::font (11.0f));
                    g.drawText (q.freeze ? juce::String ("Frozen: the tail holds") : "Decay " + juce::String (q.decay, 2) + " s at mid; " + juce::String (q.decay * q.lowMult, 2)
                                + " s lows, " + juce::String (q.decay * q.highMult, 2) + " s highs", r.reduced (8, 4), juce::Justification::topLeft);
                }
            } curve;
        };

        class SpacePanel : public juce::Component, private juce::Timer
        {
        public:
            explicit SpacePanel (Space& s) : proc (s), shape ("Response"), out ("Output"), surfaces ("Room surfaces"), placing ("Room size and placement")
            {
                for (auto* x : { &shape, &out, &surfaces, &placing }) addAndMakeVisible (*x);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (s, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (s, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto* c = choices.add (new Choice (s, "ir"));
                addAndMakeVisible (c);
                choice = c;
                g1 = { k ("predelay", "Pre-delay"), k ("length", "Length"), k ("damping", "Damping"), k ("early", "Early"), k ("late", "Late"), t ("reverse", "Reverse") };
                g2 = { k ("lowCut", "Low cut"), k ("highCut", "High cut"), k ("width", "Width"), k ("mix", "Mix") };
                auto ch = [&] (const char* id) { auto* x = choices.add (new Choice (s, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                g3 = { ch ("floor"), ch ("floorCover"), ch ("walls"), ch ("wallCover"), ch ("ceiling"), ch ("mics") };
                g4 = { k ("roomLength", "Length"), k ("roomWidth", "Width"), k ("roomHeight", "Height"), k ("floorCoverage", "Floor covered"),
                       k ("wallCoverage", "Walls covered"), k ("distance", "Distance"), k ("sources", "Source spread"), k ("humidity", "Humidity") };
                const char* tips[] { "Floor", "Floor cover (seats, audience, rugs)", "Walls", "Wall cover (windows, panels, curtains, openings)", "Ceiling", "Microphones" };
                for (size_t i = 0; i < g3.size(); ++i) dynamic_cast<juce::ComboBox*> (g3[i])->setTooltip (juce::String ("Room simulator: ") + tips[i]);
                load.setButtonText ("Load IR...");
                load.onClick = [this] { showLoadMenu(); };
                addAndMakeVisible (load);
                status.setFont (tonkori::ui::font (12.0f));
                status.setColour (juce::Label::textColourId, col::textDim);
                addAndMakeVisible (status);
                startTimerHz (5);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (26);
                choice->setBounds (top.removeFromLeft (200)); top.removeFromLeft (8);
                load.setBounds (top.removeFromLeft (110)); top.removeFromLeft (10);
                status.setBounds (top);
                r.removeFromTop (6);
                envArea = r.removeFromTop (110);
                r.removeFromTop (6);
                layoutSection (surfaces, r.removeFromTop (56), g3); r.removeFromTop (6);
                const int h = (r.getHeight() - 12) / 3;
                layoutSection (placing, r.removeFromTop (h), g4); r.removeFromTop (6);
                layoutSection (shape, r.removeFromTop (h), g1); r.removeFromTop (6);
                layoutSection (out, r, g2);
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (col::bg);
                g.fillRoundedRectangle (envArea.toFloat(), 4);
                const auto e = proc.envelope();
                if (e.empty()) return;
                float top = 1e-9f;
                for (auto v : e) top = juce::jmax (top, v);
                auto r = envArea.toFloat().reduced (6);
                juce::Path p;
                p.startNewSubPath (r.getX(), r.getBottom());
                for (size_t i = 0; i < e.size(); ++i)
                {
                    const float db = juce::jlimit (-72.0f, 0.0f, 20.0f * std::log10 (e[i] / top + 1e-9f));
                    p.lineTo (r.getX() + r.getWidth() * (float) i / (float) (e.size() - 1), r.getBottom() - (db + 72.0f) / 72.0f * r.getHeight());
                }
                p.lineTo (r.getRight(), r.getBottom());
                p.closeSubPath();
                // the space as a waveform has it: each moment of it in the colour of what still rings (the highs go first)
                if (const auto regions = proc.envelopeRegions(); spectral::inSpectra() && regions.size() == e.size())
                {
                    juce::ColourGradient hues; hues.point1 = r.getTopLeft(); hues.point2 = r.getTopRight(); hues.isRadial = false;
                    for (size_t i = 0; i < regions.size(); ++i) hues.addColour ((double) i / (double) (regions.size() - 1), (regions[i] < 0.0f ? col::textFaint : spectral::regionOn (regions[i], col::bg)).withAlpha (0.65f));
                    g.setGradientFill (hues);
                }
                else g.setColour (col::accent.withAlpha (0.35f));
                g.fillPath (p);
                g.setColour (col::accent);
                g.strokePath (p, juce::PathStrokeType (1.2f));
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::font (10.5f));
                g.drawText ("impulse response, 72 dB", r, juce::Justification::topRight);
            }

            static std::function<void()>& captureHook() { static std::function<void()> f; return f; }

        private:
            Space& proc;
            Section shape, out, surfaces, placing;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            Choice* choice = nullptr;
            std::vector<juce::Component*> g1, g2, g3, g4;
            juce::TextButton load;
            juce::Label status;
            juce::Rectangle<int> envArea;
            std::unique_ptr<juce::FileChooser> chooser;

            void timerCallback() override
            {
                status.setText (proc.status(), juce::dontSendNotification);
                repaint (envArea);
                // the room's controls work when the Space menu is on Room Simulator
                const bool room = (int) proc.p.at ("ir")->load() == roomSimulatorIndex();
                for (auto* c : g3) c->setEnabled (room);
                for (auto* c : g4) c->setEnabled (room);
                for (auto* x : { &surfaces, &placing }) x->setAlpha (room ? 1.0f : 0.5f);
            }

            void showLoadMenu()
            {
                juce::PopupMenu m;
                m.addItem (1, "Choose an IR file...");
                auto lib = irLibrary();
                juce::Array<juce::File> files;
                if (lib.isDirectory()) files = lib.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac");
                files.sort();
                juce::PopupMenu libMenu;
                for (int i = 0; i < files.size() && i < 200; ++i) libMenu.addItem (100 + i, files[i].getFileNameWithoutExtension());
                m.addSubMenu ("Library (" + lib.getFullPathName() + ")", libMenu, ! files.isEmpty());
                if (captureHook()) m.addItem (2, "Capture a Space with the DAW's sweep...");
                m.addItem (3, "Show the library folder");
                m.addSeparator();
                m.addItem (4, "Save This Response as an IR File...");
                m.addItem (5, "Write the Tonkori Room Library (" + juce::String ((int) room::library().size()) + " rooms) to the Library Folder");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&load),
                    [safe = juce::Component::SafePointer<SpacePanel> (this), files] (int r)
                    {
                        if (safe == nullptr || r == 0) return;
                        if (r == 1)
                        {
                            safe->chooser = std::make_unique<juce::FileChooser> ("Impulse response", irLibrary(), "*.wav;*.aif;*.aiff;*.flac");
                            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                [safe] (const juce::FileChooser& fc) { if (safe != nullptr && fc.getResult().existsAsFile()) safe->proc.loadFile (fc.getResult()); });
                        }
                        else if (r == 2) { if (captureHook()) captureHook()(); }
                        else if (r == 3) { irLibrary().createDirectory(); irLibrary().revealToUser(); }
                        else if (r == 4)
                        {
                            irLibrary().createDirectory();
                            safe->chooser = std::make_unique<juce::FileChooser> ("Save the response as an IR file", irLibrary().getChildFile ("Space.wav"), "*.wav");
                            safe->chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                                          | juce::FileBrowserComponent::warnAboutOverwriting,
                                [safe] (const juce::FileChooser& fc)
                                {
                                    auto f = fc.getResult();
                                    if (safe != nullptr && f != juce::File()) safe->proc.saveResponseTo (f.withFileExtension ("wav"));
                                });
                        }
                        else if (r == 5) safe->proc.writeLibraryTo (irLibrary().getChildFile ("Tonkori Rooms"));
                        else if (r >= 100 && r - 100 < files.size()) safe->proc.loadFile (files[r - 100]);
                    });
            }
        };

        class HaloPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit HaloPanel (Halo& h) : proc (h), tuning ("Tuning"), strings ("Strings"), output ("Output")
            {
                for (auto* s : { &tuning, &strings, &output }) addAndMakeVisible (*s);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (h, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (h, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                g1 = { c ("mode"), c ("key"), c ("scale"), k ("low", "Lowest"), k ("high", "Highest"), k ("courses", "Strings"), k ("memory", "Memory") };
                g2 = { k ("sustain", "Sustain"), k ("brightness", "Brightness"), k ("stiffness", "Stiffness"), k ("detune", "Detune"), k ("excite", "Excite") };
                g3 = { k ("spread", "Spread"), k ("duck", "Duck"), k ("tone", "Tone"), k ("mix", "Mix") };
                for (int i = 0; i < 12; ++i)
                {
                    auto* t = toggles.add (new Toggle (h, "n" + juce::String (i), keyNames()[i]));
                    addAndMakeVisible (t);
                    noteButtons.push_back (t);
                }
                startTimerHz (30);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                view = r.removeFromTop (juce::jmax (140, r.getHeight() - 360));          // (the sections as tall as a knob needs)
                r.removeFromTop (4);
                auto row = r.removeFromTop (22);
                const int w = row.getWidth() / 12;
                for (auto* b : noteButtons) b->setBounds (row.removeFromLeft (w).reduced (2, 0));
                r.removeFromTop (6);
                const int h = (r.getHeight() - 12) / 3;
                layoutSection (tuning, r.removeFromTop (h), g1); r.removeFromTop (6);
                layoutSection (strings, r.removeFromTop (h), g2); r.removeFromTop (6);
                layoutSection (output, r, g3);
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (col::bg);
                g.fillRoundedRectangle (view.toFloat(), 5);
                const auto cs = proc.courses();
                if (cs.empty()) return;
                auto r = view.toFloat().reduced (10, 8);
                const double lo = cs.front().note, hi = juce::jmax (lo + 1, cs.back().note);
                for (size_t i = 0; i < cs.size(); ++i)
                {
                    const float y = r.getBottom() - (float) ((cs[i].note - lo) / (hi - lo)) * r.getHeight();
                    const int pc = ((int) std::lround (cs[i].note) % 12 + 12) % 12;
                    // pitch classes round the colour wheel by fifths: neighbours in harmony sit close in hue
                    const auto colour = juce::Colour::fromHSV ((float) ((pc * 7) % 12) / 12.0f, 0.55f, 0.95f, 1.0f);
                    const float a = juce::jlimit (0.0f, 1.0f, cs[i].energy * 40.0f);
                    juce::Path s;
                    const float x0 = r.getX() + 40, x1 = r.getRight();
                    const double cycles = 2.0 + (cs[i].note - lo) / 6.0;
                    for (int k = 0; k <= 120; ++k)
                    {
                        const float t = (float) k / 120.0f;
                        const float env = std::sin (t * juce::MathConstants<float>::pi);
                        const float yy = y + a * 7.0f * env * (float) std::sin (2 * pi * (cycles * t + phase * (1 + i % 3)));
                        if (k == 0) s.startNewSubPath (x0, yy); else s.lineTo (x0 + (x1 - x0) * t, yy);
                    }
                    g.setColour (colour.withAlpha (0.25f + 0.75f * a));
                    g.strokePath (s, juce::PathStrokeType (1.0f + 1.5f * a));
                    g.setColour (col::textDim.withAlpha (0.6f + 0.4f * a));
                    g.setFont (tonkori::ui::font (10.0f));
                    g.drawText (Halo::noteText ((int) std::lround (cs[i].note)), (int) r.getX(), (int) y - 6, 36, 12, juce::Justification::left);
                }
                if ((int) proc.raw ("mode") == 1)
                {
                    juce::String heardText;
                    const int m = proc.heardMask();
                    for (int i = 0; i < 12; ++i) if (m & (1 << i)) heardText << keyNames()[i] << " ";
                    g.setColour (col::text);
                    g.setFont (tonkori::ui::font (11.5f));
                    g.drawText ("Listening: " + (heardText.isEmpty() ? juce::String ("...") : heardText), view.reduced (12, 6), juce::Justification::topRight);
                }
            }

        private:
            Halo& proc;
            Section tuning, strings, output;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> g1, g2, g3;
            std::vector<Toggle*> noteButtons;
            juce::Rectangle<int> view;
            double phase = 0;

            void timerCallback() override
            {
                phase += 0.07;
                const bool chosen = (int) proc.raw ("mode") == 2;
                for (auto* b : noteButtons) b->setEnabled (chosen);
                repaint (view);
            }
        };

        std::unique_ptr<juce::Component> Reverb::createPanel() { return std::make_unique<ReverbPanel> (*this); }
        std::unique_ptr<juce::Component> Space::createPanel()  { return std::make_unique<SpacePanel> (*this); }
        std::unique_ptr<juce::Component> Halo::createPanel()   { return std::make_unique<HaloPanel> (*this); }
    }

    std::unique_ptr<Processor> makeReverb() { return std::make_unique<Reverb>(); }   Info reverbInfo() { return Reverb::info(); }
    std::unique_ptr<Processor> makeSpace()  { return std::make_unique<Space>(); }    Info spaceInfo()  { return Space::info(); }
    std::unique_ptr<Processor> makeHalo()   { return std::make_unique<Halo>(); }     Info haloInfo()   { return Halo::info(); }

    std::function<void()>& spaceCaptureHook() { return SpacePanel::captureHook(); }
    juce::File spaceLibraryFolder() { return irLibrary(); }

    // self-test access
    std::vector<double> haloNotesForTest (Processor& p)
    {
        std::vector<double> r;
        if (auto* h = dynamic_cast<Halo*> (&p)) for (auto& c : h->courses()) r.push_back (c.note);
        return r;
    }
    int haloHeardForTest (Processor& p) { if (auto* h = dynamic_cast<Halo*> (&p)) return h->heardMask(); return 0; }
    bool spaceWaitForTest (Processor& p, int ms) { if (auto* s = dynamic_cast<Space*> (&p)) return s->waitForEngine (ms); return false; }
    int spaceRoomSimulatorIndex() { return roomSimulatorIndex(); }
    int spaceWriteRoomLibraryForTest (const juce::File& folder, double rate, juce::String& error) { return writeRoomLibrary (folder, rate, error); }
    void spaceLoadForTest (Processor& p, const juce::File& f) { if (auto* s = dynamic_cast<Space*> (&p)) s->loadFile (f); }
}
