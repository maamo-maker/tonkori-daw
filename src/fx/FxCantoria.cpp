#include "Instrument.h"
#include "FxProcessors.h"
#include "CantoriaDsp.h"
#include <complex>

/*  Cantoria (Tonkori Miniatures, stage 2): up to six singers who share out the chord you hold. The DSP and the tables
    are CantoriaDsp.h. The keys held are the chord; the singers sing it (see voiceLead there). The stage: each singer's
    range on one pitch axis, the note they sing now and the step they took to it; beside them, the vowel's formants. */

namespace tonkori::fx
{
    namespace
    {
        namespace ca = cantoria;
        namespace col = tonkori::ui::colours;

        class Cantoria : public Instrument
        {
        public:
            static constexpr int keysMax = 16, segment = 32;

            Cantoria() : Instrument (info(), layout(), keysMax)
            {
                vowelP = rawPtr ("vowel"); singersP = rawPtr ("singers"); airP = rawPtr ("air"); ensembleP = rawPtr ("ensemble");
                glideP = rawPtr ("glide"); vibratoP = rawPtr ("vibrato"); humP = rawPtr ("hum");
                for (auto& n : notes) n = -1;
                for (auto& n : last) n = -1;
            }

            static Info info()
            {
                Info i { "inst.cantoria", "Cantoria", Instrument::category, "Tonkori original", "Up to six singers who share out the chord you hold" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Other instruments";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("vowel", "Vowel", { 0.0f, 4.0f, 0.001f }, 0.0f, [] (float v, int)
                {
                    const int i = juce::jlimit (0, 4, (int) std::floor (v + 0.5f));
                    const float off = std::abs (v - (float) i);
                    if (off < 0.02f) return juce::String (ca::vowelName (i));
                    const int a = juce::jlimit (0, 3, (int) std::floor (v));
                    return juce::String (ca::vowelName (a)) + " to " + ca::vowelName (a + 1);
                }, {}));
                l.add (floatParam ("singers", "Singers", { 1.0f, 6.0f, 1.0f }, 4.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }, {}));
                l.add (floatParam ("air", "Air", { 0.0f, 100.0f, 0.1f }, 8.0f, [] (float v, int)
                {
                    return v > 99.5f ? juce::String ("whisper") : juce::String (v, 1) + " %";
                }, "%"));
                l.add (floatParam ("ensemble", "Ensemble", { 0.0f, 100.0f, 0.1f }, 40.0f, pctText, "%"));
                l.add (floatParam ("glide", "Glide", juce::NormalisableRange<float> (0.0f, 600.0f, 0.1f, 0.5f), 60.0f,
                                   [] (float v, int) { return v < 0.5f ? juce::String ("none") : tonkori::numbers::upTo (v, 1) + " ms"; }, "ms"));
                l.add (floatParam ("vibrato", "Vibrato", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (boolParam ("hum", "Hum", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "vowel", "singers", "air", "ensemble" }; }
            juce::StringArray lidIds() const override { return { "glide", "vibrato", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "hum", "Hum", "Closes every mouth while you hold it: the singers hum the chord; let go and the vowel opens again", 'h', humRestSeconds, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t = []
                {
                    std::vector<mini::Tolerance> v;
                    static const char* vib[ca::singers] { "The bass's vibrato", "The baritone's vibrato", "The tenor's vibrato", "The countertenor's vibrato", "The alto's vibrato", "The soprano's vibrato" };
                    static const char* fmt[ca::singers] { "The bass's formants", "The baritone's formants", "The tenor's formants", "The countertenor's formants", "The alto's formants", "The soprano's formants" };
                    for (int s = 0; s < ca::singers; ++s) v.push_back ({ vib[s], "%", 0.0, 3.0, false });
                    for (int s = 0; s < ca::singers; ++s) v.push_back ({ fmt[s], "%", 0.0, 3.0, false });
                    return v;
                }();
                return t;
            }

            double getTailLengthSeconds() const override { return 0.6; }

            /** For the self-test: the note each voice (bass to soprano) is singing, -1 if silent; and one voice alone. */
            std::array<int, ca::singers> singing() const
            {
                std::array<int, ca::singers> out {};
                for (int v = 0; v < ca::singers; ++v) out[(size_t) v] = shownNote[(size_t) v].load();
                return out;
            }
            void solo (int voice) { soloVoice.store (voice); }

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (int s = 0; s < ca::singers; ++s) { v.push_back ((double) shownNote[(size_t) s].load()); v.push_back (shownLevel[(size_t) s].load()); }
                v.push_back (shownHum.load());
                return v;
            }
            double handActivity (int) const override { return shownHum.load(); }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            static constexpr double humRestSeconds = 0.12;

            void prepareInstrument (double rate, int) override { fs = rate; resetInstrument(); }

            void resetInstrument() override
            {
                heldCount = 0;
                for (int v = 0; v < ca::singers; ++v)
                {
                    auto& s = sing[(size_t) v];
                    s = {};
                    s.noise = 0x9E37u + (std::uint32_t) v * 7919u;
                    last[(size_t) v] = notes[(size_t) v] = -1;
                    shownNote[(size_t) v].store (-1);
                }
                humNow = 0.0; counter = 0; chordChanged = false;
            }

            void beginBlock (int) override { readControls(); }

            void voiceStart (int slot, int note, double velocity) override
            {
                removeHeld (slot);
                if (heldCount < (int) held.size()) { held[(size_t) heldCount] = slot; heldNote[(size_t) heldCount] = note; heldVel[(size_t) heldCount] = velocity; ++heldCount; }
                chordChanged = true;
            }
            void voiceRelease (int slot) override { removeHeld (slot); chordChanged = true; }
            bool voiceRender (int slot, double*, double*, int) override { return voiceGate (slot); }    // the singers sing in renderShared
            void voiceReset (int slot) override { removeHeld (slot); chordChanged = true; }

            void renderShared (double* l, double* r, int n) override
            {
                if (chordChanged || singersNow != c.singers) { relead(); chordChanged = false; }
                const double humTarget = c.hum ? 1.0 : 0.0, humStep = 1.0 / (0.06 * fs);
                const double glideStep = c.glideMs < 0.5 ? 1.0 : 1.0 - std::exp (-(double) segment / (c.glideMs * 0.001 * fs));
                const int solo = soloVoice.load();
                const double offset = pitchOffsetCents();
                std::array<double, ca::singers> peak {};
                for (int k = 0; k < n; ++k)
                {
                    humNow = humTarget > humNow ? std::min (humTarget, humNow + humStep) : std::max (humTarget, humNow - humStep);
                    if (++counter >= segment) { counter = 0; tickSegment (glideStep); }
                    double outL = 0.0, outR = 0.0;
                    for (int v = 0; v < ca::singers; ++v)
                    {
                        auto& s = sing[(size_t) v];
                        if (s.amp <= 0.0 && s.target <= 0.0) continue;
                        if (s.delay > 0) { --s.delay; continue; }
                        s.amp += (s.target > s.amp ? attackStep : releaseStep) * (s.target - s.amp);
                        if (s.target <= 0.0 && s.amp < 1.0e-6) { s.amp = 0.0; for (auto& f : s.tract) f.clear(); continue; }
                        // the source: a band-limited sawtooth at the singer's pitch, with vibrato; and breath
                        s.vibPhase += s.vibRate / fs;
                        if (s.vibPhase >= 1.0) s.vibPhase -= 1.0;
                        const double hz = s.hz * std::exp2 ((s.vibDepth * std::sin (2.0 * ca::pi * s.vibPhase) + s.detune + offset) / 1200.0);
                        const double dt = hz / fs;
                        s.phase += dt;
                        if (s.phase >= 1.0) s.phase -= 1.0;
                        const double voiced = (2.0 * s.phase - 1.0) - ca::blep (s.phase, dt);
                        s.noise = s.noise * 1664525u + 1013904223u;
                        const double breath = (double) (s.noise >> 8) / 8388608.0 - 1.0;
                        double x = (1.0 - c.air) * voiced * 0.5 + c.air * breath * 0.7;
                        for (auto& f : s.tract) x = f.tick (x);
                        const double y = (solo >= 0 && solo != v) ? 0.0 : x * s.amp * (1.0 - 0.35 * humNow);
                        outL += y * s.panL; outR += y * s.panR;
                        peak[(size_t) v] = std::max (peak[(size_t) v], std::abs (y));
                    }
                    l[k] += 0.4 * outL; r[k] += 0.4 * outR;
                }
                for (int v = 0; v < ca::singers; ++v) shownLevel[(size_t) v].store (peak[(size_t) v]);
                shownHum.store (humNow);
            }

        private:
            struct Singer
            {
                std::array<ca::Resonator, ca::formants> tract;
                double hz = 220.0, targetHz = 220.0, phase = 0.0, amp = 0.0, target = 0.0;
                double vibPhase = 0.0, vibRate = 5.5, vibDepth = 30.0, detune = 0.0, formantScale = 1.0;
                double panL = 0.707, panR = 0.707;
                int delay = 0;
                std::uint32_t noise = 1;
                std::array<double, ca::formants> fHz {}, fBw {};
            };

            double fs = 48000.0;
            std::array<Singer, ca::singers> sing;
            std::array<int, ca::singers> notes {}, last {};      // by voice: the note now, and before
            std::array<int, 2 * keysMax> held {}, heldNote {};
            std::array<double, 2 * keysMax> heldVel {};
            int heldCount = 0, counter = 0, singersNow = 0;
            bool chordChanged = false;
            double humNow = 0.0;
            double attackStep = 0.002, releaseStep = 0.001;
            struct Controls { double vowel = 0.0, air = 0.08, ensemble = 0.4, glideMs = 60.0, vibrato = 0.5; int singers = 4; bool hum = false; } c;
            std::atomic<float>* vowelP = nullptr, * singersP = nullptr, * airP = nullptr, * ensembleP = nullptr, * glideP = nullptr, * vibratoP = nullptr, * humP = nullptr;
            std::atomic<int> soloVoice { -1 };
            std::array<std::atomic<int>, ca::singers> shownNote {};
            std::array<std::atomic<double>, ca::singers> shownLevel {};
            std::atomic<double> shownHum { 0.0 };

            void removeHeld (int slot)
            {
                int w = 0;
                for (int i = 0; i < heldCount; ++i)
                    if (held[(size_t) i] != slot) { held[(size_t) w] = held[(size_t) i]; heldNote[(size_t) w] = heldNote[(size_t) i]; heldVel[(size_t) w] = heldVel[(size_t) i]; ++w; }
                heldCount = w;
            }

            void readControls()
            {
                c.vowel = (double) vowelP->load();
                c.singers = juce::jlimit (1, ca::singers, juce::roundToInt (singersP->load()));
                c.air = (double) airP->load() * 0.01;
                c.ensemble = (double) ensembleP->load() * 0.01;
                c.glideMs = (double) glideP->load();
                c.vibrato = (double) vibratoP->load() * 0.01;
                c.hum = humP->load() > 0.5f || midiHolds (0);
                attackStep = 1.0 - std::exp (-1.0 / (0.05 * fs));
                releaseStep = 1.0 - std::exp (-1.0 / (0.12 * fs));
            }

            /** The chord changed (or the number of singers): share it out again, each singer by the least movement. */
            void relead()
            {
                singersNow = c.singers;
                int pcs[12], count = 0;
                // the chord's pitch classes, the lowest held note's first
                int order[2 * keysMax];
                for (int i = 0; i < heldCount; ++i) order[i] = i;
                std::sort (order, order + heldCount, [this] (int a, int b) { return heldNote[(size_t) a] < heldNote[(size_t) b]; });
                double vel = 0.0;
                for (int i = 0; i < heldCount; ++i)
                {
                    const int pc = ((heldNote[(size_t) order[i]] % 12) + 12) % 12;
                    bool seen = false;
                    for (int k = 0; k < count; ++k) seen = seen || pcs[k] == pc;
                    if (! seen && count < 12) pcs[count++] = pc;
                    vel = std::max (vel, heldVel[(size_t) order[i]]);
                }
                int voices[ca::singers], now[ca::singers], out[ca::singers];
                for (int s = 0; s < c.singers; ++s) { voices[s] = ca::voiceOf (c.singers, s); now[s] = last[(size_t) voices[s]]; }
                ca::voiceLead (voices, now, c.singers, pcs, count, out);
                std::array<bool, ca::singers> singingNow {};
                for (int s = 0; s < c.singers; ++s)
                {
                    const int v = voices[s];
                    singingNow[(size_t) v] = out[s] >= 0;
                    auto& g = sing[(size_t) v];
                    if (out[s] >= 0)
                    {
                        const bool fresh = g.amp <= 0.0 && g.target <= 0.0;
                        g.targetHz = noteHz (out[s]);
                        if (fresh || c.glideMs < 0.5) g.hz = g.targetHz;
                        if (fresh)
                        {
                            setSinger (v);
                            g.delay = (int) (c.ensemble * 0.03 * fs * spread (v, 2));
                            for (auto& f : g.tract) f.clear();
                            setTract (v, true);
                        }
                        g.target = 0.3 + 0.7 * vel;
                        last[(size_t) v] = notes[(size_t) v] = out[s];
                    }
                }
                for (int v = 0; v < ca::singers; ++v)
                    if (! singingNow[(size_t) v]) { sing[(size_t) v].target = 0.0; notes[(size_t) v] = -1; }
                for (int v = 0; v < ca::singers; ++v) shownNote[(size_t) v].store (notes[(size_t) v]);
            }

            /** A fixed number from -1 to 1 for a voice (the ensemble's spread), from the serial: the same every time.
                Under Exact, one fixed spread, the same in every instance (seed()), so Ensemble still spreads. */
            double spread (int voice, int what) const
            {
                std::uint64_t x = seed() * 0x9E3779B97F4A7C15ull + (std::uint64_t) (voice * 31 + what * 7 + 1);
                x ^= x >> 31; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 29;
                return (double) (x >> 11) / 4503599627370496.0 - 1.0;
            }

            void setSinger (int v)
            {
                auto& g = sing[(size_t) v];
                const double vib = 1.0 + tolerance (v) * 0.01;
                g.vibRate = 5.5 * vib;
                g.vibDepth = 35.0 * c.vibrato * vib;
                g.formantScale = 1.0 + tolerance (ca::singers + v) * 0.01;
                g.detune = c.ensemble * 8.0 * spread (v, 1);
                g.vibPhase = 0.5 + 0.5 * spread (v, 3);
                const double pan = (v - 2.5) / 2.5 * 0.45;
                g.panL = std::cos ((pan + 1.0) * ca::pi * 0.25); g.panR = std::sin ((pan + 1.0) * ca::pi * 0.25);
            }

            /** The singer's tract for the vowel now (and the hum), its formants moved there smoothly. */
            void setTract (int v, bool at)
            {
                auto& g = sing[(size_t) v];
                const auto want = ca::vowelAt (v, c.vowel, humNow);
                for (int k = 0; k < ca::formants; ++k)
                {
                    const double hz = want[(size_t) k].hz * g.formantScale, bw = want[(size_t) k].bw;
                    g.fHz[(size_t) k] = at ? hz : g.fHz[(size_t) k] + 0.25 * (hz - g.fHz[(size_t) k]);
                    g.fBw[(size_t) k] = at ? bw : g.fBw[(size_t) k] + 0.25 * (bw - g.fBw[(size_t) k]);
                    g.tract[(size_t) k].set (fs, g.fHz[(size_t) k], g.fBw[(size_t) k]);
                }
            }

            void tickSegment (double glideStep)
            {
                for (int v = 0; v < ca::singers; ++v)
                {
                    auto& g = sing[(size_t) v];
                    if (g.amp <= 0.0 && g.target <= 0.0) continue;
                    g.hz += glideStep * (g.targetHz - g.hz);
                    g.vibDepth = 35.0 * c.vibrato * (1.0 + tolerance (v) * 0.01);
                    setTract (v, false);
                }
            }
        };

        //==============================================================================
        void Cantoria::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const double vowel = (double) vowelP->load();
            const int count = juce::jlimit (1, ca::singers, juce::roundToInt (singersP->load()));
            const double hum = shownHum.load();
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            const juce::String vowelText = hum > 0.5 ? juce::String ("hum (mouths closed)") : "vowel " + juce::String (ca::vowelName ((int) std::lround (vowel)));
            g.drawText (juce::String (count) + (count == 1 ? " singer, " : " singers, ") + vowelText,
                        juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth(), 18.0f).toNearestInt(), juce::Justification::centredLeft);

            auto body = r.withTrimmedTop (28.0f);
            auto ranges = body.removeFromLeft (body.getWidth() * 0.55f);
            auto envelope = body.withTrimmedLeft (16.0f);
            // the ranges: E2 (40) at the bottom to C6 (84) at the top
            const auto yOf = [&] (double note) { return ranges.getBottom() - 6.0f - (float) ((note - 40.0) / 44.0) * (ranges.getHeight() - 12.0f); };
            g.setFont (tonkori::ui::mono (9.0f));
            for (int oct : { 40, 48, 60, 72, 84 })
            {
                g.setColour (col::lineStrong.withAlpha (0.5f));
                g.drawHorizontalLine ((int) yOf (oct), ranges.getX() + 24.0f, ranges.getRight());
                g.setColour (col::textFaint);
                g.drawText (juce::MidiMessage::getMidiNoteName (oct, true, true, 4), juce::Rectangle<float> (ranges.getX(), yOf (oct) - 6.0f, 22.0f, 12.0f).toNearestInt(),
                            juce::Justification::centredLeft);
            }
            static const char* shortName[ca::singers] { "B", "Bar", "T", "Ct", "A", "S" };
            const float colW = (ranges.getWidth() - 28.0f) / ca::singers;
            std::array<bool, ca::singers> in {};
            for (int s = 0; s < count; ++s) in[(size_t) ca::voiceOf (count, s)] = true;
            for (int v = 0; v < ca::singers; ++v)
            {
                const float x = ranges.getX() + 28.0f + colW * (v + 0.5f);
                const auto rg = ca::range (v);
                g.setColour ((in[(size_t) v] ? col::textDim : col::textFaint).withAlpha (in[(size_t) v] ? 0.9f : 0.35f));
                g.fillRect (juce::Rectangle<float> (3.0f, yOf (rg[0]) - yOf (rg[1])).withPosition (x - 1.5f, yOf (rg[1])));
                g.setFont (tonkori::ui::mono (9.0f));
                g.drawText (shortName[v], juce::Rectangle<float> (x - 14.0f, ranges.getBottom() - 2.0f, 28.0f, 11.0f).toNearestInt(), juce::Justification::centred);
                const int note = shownNote[(size_t) v].load();
                if (note >= 0)
                {
                    const double lvl = shownLevel[(size_t) v].load();
                    g.setColour (miniui::roleColour (v % 4).withAlpha ((float) juce::jlimit (0.4, 1.0, 0.4 + lvl * 8.0)));
                    g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x, yOf (note) }));
                    g.setColour (col::text);
                    g.drawText (juce::MidiMessage::getMidiNoteName (note, true, true, 4), juce::Rectangle<float> (x + 6.0f, yOf (note) - 6.0f, 34.0f, 12.0f).toNearestInt(),
                                juce::Justification::centredLeft);
                }
            }
            // the vowel's formants for the highest singer: the tract's response from 100 Hz to 5 kHz
            const int top = ca::voiceOf (count, count - 1);
            const auto set = ca::vowelAt (top, vowel, hum);
            juce::Path p;
            const int steps = 120;
            double most = 1.0e-9;
            std::array<double, 121> mag {};
            for (int i = 0; i <= steps; ++i)
            {
                const double hz = 100.0 * std::pow (50.0, (double) i / steps);
                double m = 1.0;
                for (auto& f : set)
                {
                    const double rr = std::exp (-ca::pi * f.bw / fs), w0 = 2.0 * ca::pi * f.hz / fs, w = 2.0 * ca::pi * hz / fs;
                    const std::complex<double> z = std::polar (1.0, -w);
                    const double a1 = 2.0 * rr * std::cos (w0), a2 = -rr * rr;
                    m *= std::abs ((1.0 - a1 - a2) / (1.0 - a1 * z - a2 * z * z));
                }
                mag[(size_t) i] = m; most = std::max (most, m);
            }
            for (int i = 0; i <= steps; ++i)
            {
                const float x = envelope.getX() + envelope.getWidth() * (float) i / steps;
                const float db = (float) juce::jlimit (-60.0, 0.0, 20.0 * std::log10 (mag[(size_t) i] / most));
                const float y = envelope.getY() + 8.0f + (envelope.getHeight() - 24.0f) * (-db / 60.0f);
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (miniui::roleColour (1));
            g.strokePath (p, juce::PathStrokeType (1.2f));
            g.setFont (tonkori::ui::mono (9.0f));
            for (int k = 0; k < ca::formants; ++k)
            {
                const float x = envelope.getX() + envelope.getWidth() * (float) (std::log (set[(size_t) k].hz / 100.0) / std::log (50.0));
                g.setColour (col::textFaint);
                g.drawVerticalLine ((int) x, envelope.getBottom() - 16.0f, envelope.getBottom() - 10.0f);
                g.setColour (col::textDim);
                g.drawText ("F" + juce::String (k + 1), juce::Rectangle<float> (x - 10.0f, envelope.getBottom() - 10.0f, 20.0f, 10.0f).toNearestInt(), juce::Justification::centred);
            }
            g.setColour (col::textFaint);
            g.drawText (juce::String (ca::voiceName (top)) + "'s tract, 100 Hz to 5 kHz", juce::Rectangle<float> (envelope.getX(), envelope.getY(), envelope.getWidth(), 10.0f).toNearestInt(),
                        juce::Justification::centredLeft);
        }
    }

    std::unique_ptr<Processor> makeCantoria() { return std::make_unique<Cantoria>(); }
    Info cantoriaInfo()                       { return Cantoria::info(); }
    std::array<int, 6> cantoriaSingingForTest (Processor& p)
    {
        if (auto* c = dynamic_cast<Cantoria*> (&p)) return c->singing();
        return { -1, -1, -1, -1, -1, -1 };
    }
    void cantoriaSoloForTest (Processor& p, int voice) { if (auto* c = dynamic_cast<Cantoria*> (&p)) c->solo (voice); }
}
