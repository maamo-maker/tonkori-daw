#include "DynCore.h"
#include "FxProcessors.h"

/*  MS Encoder (L/R to M/S with per-input polarity, level and pan; or M/S to L/R with width)
    and Spot Aligner (PanNoir): places a spot microphone inside the main pair's picture by giving
    it, for each of the pair's capsules, the delay and level that capsule would have picked the
    source up with; Learn measures the delays from the recording itself (the main pair on the key
    input) and works out where the spot is. */

namespace tonkori::fx
{
    namespace
    {
        constexpr double invSqrt2 = 0.70710678118654752440;

        class MsEncoder : public Processor
        {
        public:
            MsEncoder() : Processor (info(), layout())
            {
                for (auto id : { "mode", "l.phase", "l.level", "l.pan", "r.phase", "r.level", "r.pan", "mid", "side", "solo" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "spatial.ms", "MS Encoder", "Stereo & Space", "Pyramix MS Encoder",
                         "L/R to M/S (per input polarity, level, pan) or M/S back to L/R with width" };
                i.width = 720; i.height = 250;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("mode", "Mode", { "Encode L/R to M/S", "Decode M/S to L/R" }, 0));
                l.add (boolParam ("l.phase", "Left polarity", false));
                l.add (dbParam ("l.level", "Left level", -24.0f, 12.0f, 0.0f));
                l.add (floatParam ("l.pan", "Left pan", { -100.0f, 100.0f, 1.0f }, -100.0f, [] (float v, int) { return v < -0.5f ? "L" + juce::String (juce::roundToInt (-v)) : (v > 0.5f ? "R" + juce::String (juce::roundToInt (v)) : juce::String ("C")); }));
                l.add (boolParam ("r.phase", "Right polarity", false));
                l.add (dbParam ("r.level", "Right level", -24.0f, 12.0f, 0.0f));
                l.add (floatParam ("r.pan", "Right pan", { -100.0f, 100.0f, 1.0f }, 100.0f, [] (float v, int) { return v < -0.5f ? "L" + juce::String (juce::roundToInt (-v)) : (v > 0.5f ? "R" + juce::String (juce::roundToInt (v)) : juce::String ("C")); }));
                l.add (dbParam ("mid", "Mid level", -24.0f, 12.0f, 0.0f));
                l.add (dbParam ("side", "Side level (width)", -48.0f, 12.0f, 0.0f));
                l.add (choiceParam ("solo", "Listen", { "Both", "Mid only", "Side only" }, 0));
                return l;
            }

            void prepare (double, int, int) override {}

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                if (io.getNumChannels() < 2) return;
                const int n = io.getNumSamples();
                auto* a = io.getWritePointer (0);
                auto* b = io.getWritePointer (1);
                const int solo = (int) p.at ("solo")->load();
                const double mg = dsp::dbToGain (p.at ("mid")->load());
                const double sg = p.at ("side")->load() <= -47.9f ? 0.0 : dsp::dbToGain (p.at ("side")->load());

                if (p.at ("mode")->load() < 0.5f)
                {
                    auto panGains = [] (double pan, double& gl, double& gr)
                    {
                        const double t = (pan + 100.0) / 200.0 * dsp::pi * 0.5;   // constant power
                        gl = std::cos (t); gr = std::sin (t);
                        if (std::abs (gl) < 1e-12) gl = 0; if (std::abs (gr) < 1e-12) gr = 0;
                    };
                    double lL, lR, rL, rR;
                    panGains (p.at ("l.pan")->load(), lL, lR);
                    panGains (p.at ("r.pan")->load(), rL, rR);
                    const double gl = dsp::dbToGain (p.at ("l.level")->load()) * (p.at ("l.phase")->load() > 0.5f ? -1.0 : 1.0);
                    const double gr = dsp::dbToGain (p.at ("r.level")->load()) * (p.at ("r.phase")->load() > 0.5f ? -1.0 : 1.0);
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = (double) a[i] * gl, y = (double) b[i] * gr;
                        const double L = x * lL + y * rL, R = x * lR + y * rR;
                        double M = (L + R) * invSqrt2 * mg, S = (L - R) * invSqrt2 * sg;
                        if (solo == 1) S = 0; else if (solo == 2) M = 0;
                        a[i] = (T) M; b[i] = (T) S;
                    }
                }
                else
                {
                    for (int i = 0; i < n; ++i)
                    {
                        double M = (double) a[i] * mg, S = (double) b[i] * sg;
                        if (solo == 1) S = 0; else if (solo == 2) M = 0;
                        a[i] = (T) ((M + S) * invSqrt2); b[i] = (T) ((M - S) * invSqrt2);
                    }
                }
            }

            std::unique_ptr<juce::Component> createPanel() override
            {
                struct Panel : public juce::Component
                {
                    Panel (MsEncoder& m) : modeS ("Mode"), inL ("Left input"), inR ("Right input"), out ("Mid / Side")
                    {
                        for (auto* s : { &modeS, &inL, &inR, &out }) addAndMakeVisible (*s);
                        auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (m, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (m, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                        auto c = [&] (const char* id) { auto* x = choices.add (new Choice (m, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                        g0 = { c ("mode"), c ("solo") };
                        g1 = { t ("l.phase", "Polarity"), k ("l.level", "Level"), k ("l.pan", "Pan") };
                        g2 = { t ("r.phase", "Polarity"), k ("r.level", "Level"), k ("r.pan", "Pan") };
                        g3 = { k ("mid", "Mid"), k ("side", "Side / width") };
                        note.setText ("Encode: left in -> Mid out (left), Side out (right). Decode reverses it exactly.", juce::dontSendNotification);
                        note.setFont (font (11.0f)); note.setColour (juce::Label::textColourId, col::textFaint);
                        addAndMakeVisible (note);
                    }
                    void resized() override
                    {
                        auto r = getLocalBounds().reduced (10);
                        note.setBounds (r.removeFromBottom (18));
                        layoutSection (modeS, r.removeFromLeft (170), g0); r.removeFromLeft (8);
                        layoutSection (inL, r.removeFromLeft (180), g1); r.removeFromLeft (8);
                        layoutSection (inR, r.removeFromLeft (180), g2); r.removeFromLeft (8);
                        layoutSection (out, r, g3);
                        // the two choices stacked
                        auto c = modeS.contentInParent();
                        g0[0]->setBounds (c.removeFromTop (24)); c.removeFromTop (8);
                        g0[1]->setBounds (c.removeFromTop (24));
                    }
                    Section modeS, inL, inR, out;
                    juce::OwnedArray<Knob> knobs;
                    juce::OwnedArray<Toggle> toggles;
                    juce::OwnedArray<Choice> choices;
                    std::vector<juce::Component*> g0, g1, g2, g3;
                    juce::Label note;
                };
                return std::make_unique<Panel> (*this);
            }

            std::map<juce::String, std::atomic<float>*> p;
        };

        //==============================================================================
        struct PairPreset { const char* name; float spacing, angle; int pattern; };
        const PairPreset pairPresets[] {
            { "AB omni, 60 cm", 0.6f, 0.0f, 0 },
            { "AB omni, 1 m", 1.0f, 0.0f, 0 },
            { "Wide AB omni, 2 m", 2.0f, 0.0f, 0 },
            { "ORTF (17 cm, 110 deg, cardioid)", 0.17f, 110.0f, 2 },
            { "NOS (30 cm, 90 deg, cardioid)", 0.30f, 90.0f, 2 },
            { "DIN (20 cm, 90 deg, cardioid)", 0.20f, 90.0f, 2 },
            { "XY (coincident, 90 deg, cardioid)", 0.0f, 90.0f, 2 },
            { "Blumlein (coincident, 90 deg, figure-8)", 0.0f, 90.0f, 5 },
        };

        inline double patternAlpha (int p)
        {
            static const double a[] { 0.0, 0.3, 0.5, 0.63, 0.75, 1.0 };
            return a[juce::jlimit (0, 5, p)];
        }

        struct Geometry
        {
            double dL = 1, dR = 1, gL = 1, gR = 1, azimuth = 0;   // metres, linear, degrees

            static Geometry compute (double spacing, double angleDeg, int pattern, double sx, double sy, double sz, double srcDist, double c)
            {
                Geometry g;
                const double a = spacing * 0.5, half = angleDeg * 0.5 * dsp::pi / 180.0, alpha = patternAlpha (pattern);
                auto capsule = [&] (double cx, double aim, double& d, double& gain)
                {
                    const double vx = sx - cx, vy = sy, vz = sz;
                    d = std::sqrt (vx * vx + vy * vy + vz * vz);
                    // aim: angle from +y towards +x
                    const double ax = std::sin (aim), ay = std::cos (aim);
                    const double cosT = d > 1e-9 ? (vx * ax + vy * ay) / d : 1.0;
                    gain = (1.0 - alpha) + alpha * cosT;
                    gain /= juce::jmax (0.05, d);
                };
                capsule (-a, -half, g.dL, g.gL);
                capsule (a, half, g.dR, g.gR);
                const double m = juce::jmax (std::abs (g.gL), std::abs (g.gR), 1e-9);
                g.gL /= m; g.gR /= m;
                g.dL = juce::jmax (0.0, g.dL - srcDist); g.dR = juce::jmax (0.0, g.dR - srcDist);
                g.azimuth = std::atan2 (sx, sy) * 180.0 / dsp::pi;
                juce::ignoreUnused (c);
                return g;
            }
        };

        class SpotAligner : public Processor
        {
        public:
            SpotAligner() : Processor (info(), layout())
            {
                for (auto id : { "spacing", "angle", "pattern", "x", "y", "z", "src", "input", "width", "level", "trim", "polarity",
                                 "delayOn", "levelOn", "temp" })
                    p[id] = rawPtr (id);
            }

            static Info info()
            {
                Info i { "spatial.spot", "Spot Aligner", "Stereo & Space", "Merging PanNoir",
                         "Places a spot mic in the main pair's picture: delay and level per capsule" };
                i.sidechain = true;
                i.width = 980; i.height = 470;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("spacing", "Pair spacing", { 0.0f, 4.0f, 0.005f }, 0.6f, [] (float v, int) { return juce::String (v * 100.0f, 1) + " cm"; }, "m"));
                l.add (floatParam ("angle", "Pair angle", { 0.0f, 180.0f, 1.0f }, 0.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " deg"; }));
                l.add (choiceParam ("pattern", "Pair pattern", { "Omni", "Subcardioid", "Cardioid", "Supercardioid", "Hypercardioid", "Figure-8" }, 0));
                l.add (floatParam ("x", "Spot left / right", { -30.0f, 30.0f, 0.01f }, -1.5f, [] (float v, int) { return juce::String (v, 2) + " m"; }, "m"));
                l.add (floatParam ("y", "Spot distance in front", { 0.0f, 50.0f, 0.01f }, 4.0f, [] (float v, int) { return juce::String (v, 2) + " m"; }, "m"));
                l.add (floatParam ("z", "Height difference", { -10.0f, 10.0f, 0.01f }, -1.5f, [] (float v, int) { return juce::String (v, 2) + " m"; }, "m"));
                l.add (floatParam ("src", "Spot to source", { 0.0f, 3.0f, 0.01f }, 0.3f, [] (float v, int) { return tonkori::numbers::upTo (v * 100.0f, 1) + " cm"; }, "m"));
                l.add (choiceParam ("input", "Spot input", { "Mono (sum)", "Left", "Right", "Stereo spot" }, 0));
                l.add (floatParam ("width", "Stereo spot width", { 0.0f, 6.0f, 0.01f }, 1.0f, [] (float v, int) { return juce::String (v, 2) + " m"; }, "m"));
                l.add (dbParam ("level", "Spot level", -24.0f, 12.0f, 0.0f));
                l.add (floatParam ("trim", "Delay trim", { -5.0f, 5.0f, 0.001f }, 0.0f, msText, "ms"));
                l.add (boolParam ("polarity", "Polarity", false));
                l.add (boolParam ("delayOn", "Delay", true));
                l.add (boolParam ("levelOn", "Level difference", true));
                l.add (floatParam ("temp", "Temperature", { 0.0f, 40.0f, 0.1f }, 20.0f, [] (float v, int) { return juce::String (v, 1) + " C"; }));
                return l;
            }

            double soundSpeed() const { return 331.3 + 0.606 * p.at ("temp")->load(); }

            Geometry geometryFor (double xOffset = 0.0) const
            {
                return Geometry::compute (p.at ("spacing")->load(), p.at ("angle")->load(), (int) p.at ("pattern")->load(),
                                          p.at ("x")->load() + xOffset, p.at ("y")->load(), p.at ("z")->load(), p.at ("src")->load(), soundSpeed());
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = ch;
                line.prepare (2, (int) (0.2 * r) + 16);   // up to ~60 m
                curDelay.fill (-1.0);
                learnBuf.setSize (3, (int) (learnSeconds * r));
                learnPos = 0;
                juce::ignoreUnused (maxBlock);
            }

            void resetState() override { line.clear(); curDelay.fill (-1.0); }      // as prepare(): the delays start on their targets

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override   { run (io, key); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override { run (io, key); }
            template<typename T> void run (juce::AudioBuffer<T>& io, const juce::AudioBuffer<T>* key)
            {
                if (io.getNumChannels() < 2) return;
                const int n = io.getNumSamples();
                const int input = (int) p.at ("input")->load();
                const bool stereoSpot = input == 3;
                const double c = soundSpeed();
                const double trim = p.at ("trim")->load() * 0.001;
                const bool delayOn = p.at ("delayOn")->load() > 0.5f, levelOn = p.at ("levelOn")->load() > 0.5f;
                const double lvl = dsp::dbToGain (p.at ("level")->load()) * (p.at ("polarity")->load() > 0.5f ? -1.0 : 1.0);
                const double w = p.at ("width")->load() * 0.5;

                // per source (1 or 2) and output: delay (samples) and gain
                std::array<Geometry, 2> geo { geometryFor (stereoSpot ? -w : 0.0), geometryFor (stereoSpot ? w : 0.0) };
                std::array<double, 4> target {}, gains {};
                for (int s = 0; s < 2; ++s)
                {
                    target[(size_t) s * 2]     = delayOn ? juce::jmax (0.0, (geo[(size_t) s].dL / c + trim) * sampleRate) : 0.0;
                    target[(size_t) s * 2 + 1] = delayOn ? juce::jmax (0.0, (geo[(size_t) s].dR / c + trim) * sampleRate) : 0.0;
                    gains[(size_t) s * 2]      = (levelOn ? geo[(size_t) s].gL : 1.0) * lvl;
                    gains[(size_t) s * 2 + 1]  = (levelOn ? geo[(size_t) s].gR : 1.0) * lvl;
                }
                const double maxD = (double) line.size - 8.0;
                const double glide = 1.0 - std::exp (-1.0 / (0.08 * sampleRate));

                auto* a = io.getWritePointer (0);
                auto* b = io.getWritePointer (1);

                // learn: capture the spot and the main pair (key)
                if (learning.load() && key != nullptr && key->getNumChannels() >= 2 && learnPos < learnBuf.getNumSamples())
                {
                    const int take = juce::jmin (n, learnBuf.getNumSamples() - learnPos);
                    // (the capture feeds a delay measurement, not the audio: kept in 32-bit)
                    for (int i = 0; i < take; ++i)
                    {
                        learnBuf.setSample (0, learnPos + i, (float) (0.5 * ((double) a[i] + (double) b[i])));
                        learnBuf.setSample (1, learnPos + i, (float) key->getSample (0, i));
                        learnBuf.setSample (2, learnPos + i, (float) key->getSample (1, i));
                    }
                    learnPos += take;
                    if (learnPos >= learnBuf.getNumSamples()) { learning = false; learnReady = true; }
                }

                for (int i = 0; i < n; ++i)
                {
                    const double ai = (double) a[i], bi = (double) b[i];
                    double src0 = 0.5 * (ai + bi), src1 = src0;
                    if (input == 1) src0 = src1 = ai;
                    else if (input == 2) src0 = src1 = bi;
                    else if (stereoSpot) { src0 = ai; src1 = bi; }

                    // stored at full precision (before 16 Dec each sample was rounded to 32-bit on the way in)
                    line.buf[0][(size_t) line.pos] = src0;
                    line.buf[1][(size_t) line.pos] = src1;
                    double outL = 0, outR = 0;
                    for (int s = 0; s < (stereoSpot ? 2 : 1); ++s)
                        for (int o = 0; o < 2; ++o)
                        {
                            auto& cur = curDelay[(size_t) (s * 2 + o)];
                            const double t = juce::jlimit (0.0, maxD, target[(size_t) (s * 2 + o)]);
                            cur = cur < 0 ? t : cur + (t - cur) * glide;
                            const double v = (cur < 1.0 ? line.buf[(size_t) s][(size_t) line.pos] * (1.0 - cur) + line.read (s, 1.0) * cur
                                                        : line.read (s, cur + 0.0)) * gains[(size_t) (s * 2 + o)];
                            (o == 0 ? outL : outR) += v;
                        }
                    a[i] = (T) outL; b[i] = (T) outR;
                    line.advance();
                }
            }

            // Learn ----------------------------------------------------------------------------
            static constexpr double learnSeconds = 6.0;
            std::atomic<bool> learning { false }, learnReady { false };
            int learnPos = 0;
            juce::AudioBuffer<float> learnBuf;

            void startLearn() { learnPos = 0; learnReady = false; learning = true; }

            /** GCC-PHAT delay (samples, positive = main lags the spot) between the spot and one main channel. */
            static double measureLag (const float* spot, const float* main, int n, double rate, double maxSeconds, double& confidence, SpotWork* reuse = nullptr)
            {
                int order = 1;
                while ((1 << order) < 2 * n) ++order;
                const int N = 1 << order;
                SpotWork own;
                auto& work = reuse != nullptr ? *reuse : own;
                if (work.fft == nullptr || work.fft->getSize() != N) work.fft = std::make_unique<juce::dsp::FFT> (order);
                auto& fft = *work.fft;
                auto &A = work.a, &B = work.b;
                A.assign ((size_t) N * 2, 0.0f);
                B.assign ((size_t) N * 2, 0.0f);
                for (int i = 0; i < n; ++i) { A[(size_t) i * 2] = spot[i]; B[(size_t) i * 2] = main[i]; }
                auto* ca = reinterpret_cast<juce::dsp::Complex<float>*> (A.data());
                auto* cb = reinterpret_cast<juce::dsp::Complex<float>*> (B.data());
                auto &fa = work.fa, &fb = work.fb, &r = work.r, &out = work.out;
                for (auto* v : { &fa, &fb, &r, &out }) v->resize ((size_t) N);
                fft.perform (ca, fa.data(), false);
                fft.perform (cb, fb.data(), false);
                for (int k = 0; k < N; ++k)
                {
                    auto x = std::conj (fa[(size_t) k]) * fb[(size_t) k];
                    const float m = std::abs (x);
                    r[(size_t) k] = m > 1e-12f ? x / m : juce::dsp::Complex<float> (0, 0);
                }
                fft.perform (r.data(), out.data(), true);
                const int maxLag = juce::jmin (N / 2 - 1, (int) (maxSeconds * rate));
                int best = 0; float bv = -1e9f; double sum = 0;
                for (int lag = 0; lag <= maxLag; ++lag)
                {
                    const float v = out[(size_t) lag].real();
                    sum += std::abs (v);
                    if (v > bv) { bv = v; best = lag; }
                }
                confidence = bv / (sum / (maxLag + 1) + 1e-12);
                // parabolic refinement
                double frac = 0;
                if (best > 0 && best < maxLag)
                {
                    const double y0 = out[(size_t) best - 1].real(), y1 = bv, y2 = out[(size_t) best + 1].real();
                    const double den = y0 - 2 * y1 + y2;
                    if (std::abs (den) > 1e-12) frac = 0.5 * (y0 - y2) / den;
                }
                return best + frac;
            }

            /** Where the spot is, from its distances to the pair's left and right capsules (a: half the spacing; z: the
                height difference). x and y come in as the current position: a coincident pair only gives the distance,
                so the direction is kept. */
            static void solvePosition (double dL, double dR, double a, double z, double& x, double& y)
            {
                if (a > 0.02)
                {
                    x = (dL * dL - dR * dR) / (4.0 * a);
                    const double yy = dL * dL - (x + a) * (x + a) - z * z;
                    y = std::sqrt (juce::jmax (0.01, yy));
                }
                else
                {
                    const double az = std::atan2 (x, juce::jmax (0.01, y));
                    const double d = std::sqrt (juce::jmax (0.0, 0.5 * (dL + dR) * 0.5 * (dL + dR) - z * z));
                    x = d * std::sin (az); y = d * std::cos (az);
                }
            }

            /** Sets the spot position from the learnt delays; returns a description. */
            juce::String finishLearn()
            {
                learnReady = false;
                const int n = learnBuf.getNumSamples();
                double confL = 0, confR = 0;
                const double lagL = measureLag (learnBuf.getReadPointer (0), learnBuf.getReadPointer (1), n, sampleRate, 0.15, confL);
                const double lagR = measureLag (learnBuf.getReadPointer (0), learnBuf.getReadPointer (2), n, sampleRate, 0.15, confR);
                if (juce::jmin (confL, confR) < 8.0)
                    return "No clear match between the spot and the main pair (play a passage where the spot's instrument is heard in both).";
                const double c = soundSpeed(), src = p.at ("src")->load();
                const double dL = lagL / sampleRate * c + src, dR = lagR / sampleRate * c + src;
                double x = p.at ("x")->load(), y = p.at ("y")->load();
                solvePosition (dL, dR, p.at ("spacing")->load() * 0.5, p.at ("z")->load(), x, y);
                setParam ("x", (float) juce::jlimit (-30.0, 30.0, x));
                setParam ("y", (float) juce::jlimit (0.0, 50.0, y));
                return "Measured " + juce::String (1000.0 * lagL / sampleRate, 2) + " ms (left) and " + juce::String (1000.0 * lagR / sampleRate, 2)
                       + " ms (right): spot placed " + juce::String (x, 2) + " m across, " + juce::String (y, 2) + " m out.";
            }

            void setParam (const juce::String& id, float v)
            {
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::map<juce::String, std::atomic<float>*> p;

        private:
            int numCh = 2;
            dsp::DelayLine line;
            std::array<double, 4> curDelay {};
        };

        //==============================================================================
        /** Top view: the main pair at the bottom, the spot (drag it), distances and delays. */
        class StageMap : public juce::Component, private juce::Timer
        {
        public:
            explicit StageMap (SpotAligner& s) : proc (s) { startTimerHz (15); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::bg.darker (0.15f));
                g.fillRoundedRectangle (r, 5.0f);
                updateScale();

                // grid every metre (or every 5)
                const double step = span > 20 ? 5.0 : 1.0;
                g.setFont (mono (9.0f));
                for (double m = 0; m <= span * 1.2; m += step)
                {
                    const float y = toScreen (0, m).y;
                    g.setColour (col::line.withAlpha (0.5f));
                    g.drawHorizontalLine (juce::roundToInt (y), r.getX(), r.getRight());
                    g.setColour (col::textFaint);
                    g.drawText (tonkori::numbers::upTo (m, 1) + " m", juce::Rectangle<float> (r.getX() + 4, y - 12, 40, 11), juce::Justification::left);
                }
                for (double m = -span; m <= span; m += step)
                {
                    const float x = toScreen (m, 0).x;
                    g.setColour (col::line.withAlpha (std::abs (m) < 1e-6 ? 0.9f : 0.35f));
                    g.drawVerticalLine (juce::roundToInt (x), r.getY(), r.getBottom());
                }

                // capsules
                const double a = proc.raw ("spacing") * 0.5, half = proc.raw ("angle") * 0.5 * dsp::pi / 180.0;
                for (int k = 0; k < 2; ++k)
                {
                    const double cx = k == 0 ? -a : a, aim = k == 0 ? -half : half;
                    auto c = toScreen (cx, 0);
                    g.setColour (k == 0 ? juce::Colour (0xff5b9df0) : juce::Colour (0xffe5697a));
                    g.fillEllipse (c.x - 5, c.y - 5, 10, 10);
                    g.drawLine (c.x, c.y, c.x + 24.0f * (float) std::sin (aim), c.y - 24.0f * (float) std::cos (aim), 2.0f);
                }

                // spot(s) and paths
                const bool stereo = (int) proc.raw ("input") == 3;
                const double w = stereo ? proc.raw ("width") * 0.5 : 0.0;
                for (int s = 0; s < (stereo ? 2 : 1); ++s)
                {
                    const double sx = proc.raw ("x") + (stereo ? (s == 0 ? -w : w) : 0.0), sy = proc.raw ("y");
                    auto sp = toScreen (sx, sy);
                    g.setColour (col::textDim.withAlpha (0.5f));
                    g.drawDashedLine ({ sp, toScreen (-a, 0) }, std::array<float, 2> { 4, 4 }.data(), 2, 1.0f);
                    g.drawDashedLine ({ sp, toScreen (a, 0) }, std::array<float, 2> { 4, 4 }.data(), 2, 1.0f);
                    g.setColour (col::warn);
                    g.fillEllipse (sp.x - 7, sp.y - 7, 14, 14);
                    g.setColour (col::bg);
                    g.setFont (font (9.0f, true));
                    g.drawText (stereo ? (s == 0 ? "L" : "R") : "S", juce::Rectangle<float> (sp.x - 7, sp.y - 7, 14, 14), juce::Justification::centred);
                }

                // readout
                const auto geo = proc.geometryFor();
                const double c = proc.soundSpeed();
                auto line = [&] (double d, double gain) { return juce::String (d, 2) + " m   " + juce::String (1000.0 * d / c, 2) + " ms   " + dbText ((float) dsp::gainToDb (std::abs (gain)), 0); };
                g.setFont (mono (11.0f));
                g.setColour (col::text);
                auto tr = r.reduced (10, 8);
                g.drawText ("Left capsule   " + line (geo.dL, geo.gL), tr.removeFromTop (15), juce::Justification::topRight);
                g.drawText ("Right capsule  " + line (geo.dR, geo.gR), tr.removeFromTop (15), juce::Justification::topRight);
                g.drawText ("Azimuth " + juce::String (geo.azimuth, 1) + " deg", tr.removeFromTop (15), juce::Justification::topRight);
                if (message.isNotEmpty())
                {
                    g.setColour (col::warn);
                    g.drawFittedText (message, r.reduced (10, 8).removeFromBottom (32).toNearestInt(), juce::Justification::bottomLeft, 2);
                }
            }

            void mouseDown (const juce::MouseEvent& e) override { drag (e); }
            void mouseDrag (const juce::MouseEvent& e) override { drag (e); }

            juce::String message;

        private:
            SpotAligner& proc;
            double span = 6;

            void updateScale()
            {
                const double need = juce::jmax (3.0, std::abs ((double) proc.raw ("x")) + 1.0, (double) proc.raw ("y") * 0.6 + 1.0, proc.raw ("spacing") + 1.0);
                span = std::ceil (need);
            }

            juce::Point<float> toScreen (double x, double y) const
            {
                auto r = getLocalBounds().toFloat().reduced (20, 16);
                const double sc = juce::jmin (r.getWidth() / (2.0 * span), r.getHeight() / (span * 1.7));
                return { (float) (r.getCentreX() + x * sc), (float) (r.getBottom() - 10 - y * sc) };
            }

            void drag (const juce::MouseEvent& e)
            {
                auto r = getLocalBounds().toFloat().reduced (20, 16);
                const double sc = juce::jmin (r.getWidth() / (2.0 * span), r.getHeight() / (span * 1.7));
                const double x = (e.position.x - r.getCentreX()) / sc, y = (r.getBottom() - 10 - e.position.y) / sc;
                proc.setParam ("x", (float) juce::jlimit (-30.0, 30.0, x));
                proc.setParam ("y", (float) juce::jlimit (0.0, 50.0, y));
                repaint();
            }

            void timerCallback() override
            {
                if (proc.learnReady.load()) message = proc.finishLearn();
                repaint();
            }
        };

        class SpotPanel : public juce::Component
        {
        public:
            explicit SpotPanel (SpotAligner& s) : proc (s), map (s), pairS ("Main pair"), spotS ("Spot"), trimS ("Trim")
            {
                addAndMakeVisible (map);
                for (auto* x : { &pairS, &spotS, &trimS }) addAndMakeVisible (*x);
                auto k = [&] (const char* id, const char* label) { auto* x = knobs.add (new Knob (s, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto t = [&] (const char* id, const char* label) { auto* x = toggles.add (new Toggle (s, id, label)); addAndMakeVisible (x); return (juce::Component*) x; };
                auto c = [&] (const char* id) { auto* x = choices.add (new Choice (s, id)); addAndMakeVisible (x); return (juce::Component*) x; };
                g1 = { c ("pattern"), k ("spacing", "Spacing"), k ("angle", "Angle") };
                g2 = { c ("input"), k ("x", "Across"), k ("y", "Out"), k ("z", "Height"), k ("src", "To source"), k ("width", "Width") };
                g3 = { k ("level", "Level"), k ("trim", "Delay trim"), k ("temp", "Temp"), t ("polarity", "Polarity"), t ("delayOn", "Delay"), t ("levelOn", "Levels") };

                directivity.setTextWhenNothingSelected ("Directivity preset (Neumann)...");
                directivity.setTooltip ("Sets the main pair's pattern to the microphone's published polar pattern");
                for (int i = 0; i < (int) neumannDirectivity().size(); ++i) directivity.addItem (neumannDirectivity()[(size_t) i].model, i + 1);
                directivity.onChange = [this]
                {
                    const int i = directivity.getSelectedId() - 1;
                    if (i >= 0) proc.setParam ("pattern", (float) neumannDirectivity()[(size_t) i].pattern);
                };
                addAndMakeVisible (directivity);

                presets.setTextWhenNothingSelected ("Main pair preset...");
                for (int i = 0; i < (int) std::size (pairPresets); ++i) presets.addItem (pairPresets[i].name, i + 1);
                presets.onChange = [this]
                {
                    const int i = presets.getSelectedId() - 1;
                    if (i < 0) return;
                    proc.setParam ("spacing", pairPresets[i].spacing);
                    proc.setParam ("angle", pairPresets[i].angle);
                    proc.setParam ("pattern", (float) pairPresets[i].pattern);
                };
                addAndMakeVisible (presets);

                learn.setButtonText ("Learn from the recording");
                learn.setTooltip ("Put the main pair on the key input (bar below), play a passage for 6 seconds: the delays are measured and the spot placed");
                learn.onClick = [this]
                {
                    proc.startLearn();
                    map.message = "Listening for 6 seconds: play a passage where the spot's instrument is clearly heard...";
                };
                addAndMakeVisible (learn);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto left = r.removeFromLeft (440);
                map.setBounds (left);
                r.removeFromLeft (8);
                auto top = r.removeFromTop (28);
                presets.setBounds (top.removeFromLeft (top.getWidth() / 2 - 4));
                top.removeFromLeft (8);
                learn.setBounds (top);
                r.removeFromTop (6);
                directivity.setBounds (r.removeFromTop (26).removeFromLeft (r.getWidth() / 2 - 4));
                r.removeFromTop (8);
                const int h = (r.getHeight() - 16) / 3;
                layoutSection (pairS, r.removeFromTop (h), g1); r.removeFromTop (8);
                layoutSection (spotS, r.removeFromTop (h), g2); r.removeFromTop (8);
                layoutSection (trimS, r, g3);
            }

        private:
            SpotAligner& proc;
            StageMap map;
            Section pairS, spotS, trimS;
            juce::OwnedArray<Knob> knobs;
            juce::OwnedArray<Toggle> toggles;
            juce::OwnedArray<Choice> choices;
            std::vector<juce::Component*> g1, g2, g3;
            juce::ComboBox presets, directivity;
            juce::TextButton learn;
        };

        std::unique_ptr<juce::Component> SpotAligner::createPanel() { return std::make_unique<SpotPanel> (*this); }
    }

    std::unique_ptr<Processor> makeMsEncoder()   { return std::make_unique<MsEncoder>(); }
    std::unique_ptr<Processor> makeSpotAligner() { return std::make_unique<SpotAligner>(); }
    Info msEncoderInfo()   { return MsEncoder::info(); }
    Info spotAlignerInfo() { return SpotAligner::info(); }

    const std::vector<DirectivityPreset>& neumannDirectivity()
    {
        // each model by the polar pattern its data sheet gives (index into the Spot Aligner's Pair pattern list:
        // 0 omni, 1 subcardioid / wide cardioid, 2 cardioid, 3 supercardioid, 4 hypercardioid, 5 figure-8)
        static const std::vector<DirectivityPreset> list {
            { "Neumann KM 183 (omni)", 0 },          { "Neumann KM 143 (wide cardioid)", 1 }, { "Neumann KM 184 (cardioid)", 2 },
            { "Neumann KM 185 (hypercardioid)", 4 }, { "Neumann KM 120 (figure-8)", 5 },      { "Neumann KMS 105 (supercardioid)", 3 },
            { "Neumann M 150 Tube (omni)", 0 },      { "Neumann TLM 103 (cardioid)", 2 },
            { "Neumann U 87 Ai (omni)", 0 },         { "Neumann U 87 Ai (cardioid)", 2 },     { "Neumann U 87 Ai (figure-8)", 5 },
            { "Neumann TLM 170 R (omni)", 0 },       { "Neumann TLM 170 R (wide cardioid)", 1 }, { "Neumann TLM 170 R (cardioid)", 2 },
            { "Neumann TLM 170 R (hypercardioid)", 4 }, { "Neumann TLM 170 R (figure-8)", 5 } };
        return list;
    }

    SpotPlacement computeSpotPosition (const float* spot, const float* mainL, const float* mainR, int n, double rate,
                                       double spacing, double heightDiff, double tempC, SpotWork* work)
    {
        SpotPlacement r;
        double cl = 0, cr = 0;
        SpotWork own;                           // both capsules with the same memory
        if (work == nullptr) work = &own;
        const double lagL = SpotAligner::measureLag (spot, mainL, n, rate, 0.2, cl, work);
        const double lagR = SpotAligner::measureLag (spot, mainR, n, rate, 0.2, cr, work);
        r.confidence = juce::jmin (cl, cr);
        if (r.confidence < 8.0 || lagL < 0 || lagR < 0)
        {
            r.why = "no clear test signal in the time selection (a clap or click made at the spot mic, heard on the main pair; match "
                  + juce::String (r.confidence, 1) + ", lags " + juce::String (lagL, 1) + " / " + juce::String (lagR, 1) + " samples)";
            return r;
        }
        const double c = 331.3 + 0.606 * tempC;
        r.dL = lagL / rate * c;           // the test signal is made at the spot mic: its delay to each capsule is that distance
        r.dR = lagR / rate * c;
        r.x = 0; r.y = 1;
        SpotAligner::solvePosition (r.dL, r.dR, spacing * 0.5, heightDiff, r.x, r.y);
        r.x = juce::jlimit (-30.0, 30.0, r.x);
        r.y = juce::jlimit (0.0, 50.0, r.y);
        r.ok = true;
        return r;
    }

    double spotPatternGainForTest (int pattern, double offAxisDegrees)
    {
        const double a = patternAlpha (pattern);
        return (1.0 - a) + a * std::cos (offAxisDegrees * dsp::pi / 180.0);
    }

    // test access
    double spotLagForTest (const float* spot, const float* main, int n, double rate, double& confidence)
    {
        return SpotAligner::measureLag (spot, main, n, rate, 0.15, confidence);
    }
}
