#include "Instrument.h"
#include "FxProcessors.h"
#include "VoleryDsp.h"

/*  Volery (Tonkori Miniatures, stage 2): a flock of small tones that gathers on the note you play. The DSP is
    VoleryDsp.h. The stage: each sounding note's flock as points in pitch (up the page, cents from the note) and place
    (across), the note's own line through them, Pull drawn as how close they gather. */

namespace tonkori::fx
{
    namespace
    {
        namespace vo = volery;
        namespace col = tonkori::ui::colours;

        class Volery : public Instrument
        {
        public:
            static constexpr int voicesMax = 8, shownTones = vo::maxTones;

            Volery() : Instrument (info(), layout(), voicesMax)
            {
                flockP = rawPtr ("flock"); pullP = rawPtr ("pull"); scatterP = rawPtr ("scatter"); windP = rawPtr ("wind");
                attackP = rawPtr ("attack"); releaseP = rawPtr ("release"); startleP = rawPtr ("startle");
            }

            static Info info()
            {
                Info i { "inst.volery", "Volery", Instrument::category, "Tonkori original", "A flock of small tones that gathers on the note you play" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Synth";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("flock", "Flock", { 1.0f, 64.0f, 1.0f }, 16.0f, [] (float v, int)
                {
                    const int n = juce::roundToInt (v);
                    return juce::String (n) + (n == 1 ? " tone" : " tones");
                }, {}));
                l.add (floatParam ("pull", "Pull", { 0.0f, 100.0f, 0.1f }, 60.0f, [] (float v, int)
                {
                    return v > 99.5f ? juce::String ("unison") : v < 0.5f ? juce::String ("a cloud") : juce::String (v, 1) + " %";
                }, "%"));
                l.add (floatParam ("scatter", "Scatter", { 0.0f, 100.0f, 0.1f }, 40.0f, pctText, "%"));
                l.add (floatParam ("wind", "Wind", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("attack", "Attack", juce::NormalisableRange<float> (1.0f, 2000.0f, 0.1f, 0.4f), 40.0f,
                                   [] (float v, int) { return tonkori::numbers::upTo (v, 1) + " ms"; }, "ms"));
                l.add (floatParam ("release", "Release", juce::NormalisableRange<float> (10.0f, 4000.0f, 0.1f, 0.4f), 400.0f,
                                   [] (float v, int) { return tonkori::numbers::upTo (v, 1) + " ms"; }, "ms"));
                l.add (boolParam ("startle", "Startle", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "flock", "pull", "scatter", "wind" }; }
            juce::StringArray lidIds() const override { return { "attack", "release", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "startle", "Startle", "Throws every flock apart while you hold it; let go and they gather again under Pull", 's', startleRestSeconds, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override { static const std::vector<mini::Tolerance> t; return t; }
            juce::String serialSetsAlso() const override { return "where each tone of a flock starts, in pitch and in place, and its phase"; }

            double getTailLengthSeconds() const override { return (double) releaseP->load() * 0.001 * 2.0; }

            /** For the self-test: how far the farthest tone of any sounding flock is from its note, in cents. */
            double widest() const { return shownWidest.load(); }
            int tonesSounding() const { for (auto& c2 : shownCount) if (c2.load() > 0) return c2.load(); return 0; }

            //==============================================================================
            std::vector<double> stageNumbers() const override { return { shownWidest.load(), (double) soundingVoices(), shownStartle.load() }; }
            double handActivity (int) const override { return shownStartle.load(); }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            static constexpr double startleRestSeconds = 1.0;     // the startle's own force fades this long after it is let go

            void prepareInstrument (double rate, int) override
            {
                fs = rate;
                for (auto& f : flocks) f.setRate (rate);
                resetInstrument();
            }

            void resetInstrument() override
            {
                for (auto& f : flocks) f.tones = 0;
                for (auto& n : slotNote) n.store (-1);
                startleNow = 0.0; moveCount.fill (0); renorm.fill (0);
            }

            void beginBlock (int n) override
            {
                c.flock = juce::jlimit (1, vo::maxTones, juce::roundToInt (flockP->load()));
                c.pull = (double) pullP->load() * 0.01;
                c.scatter = (double) scatterP->load() * 0.01;
                c.wind = (double) windP->load() * 0.01;
                c.attack = (double) attackP->load() * 0.001;
                c.release = (double) releaseP->load() * 0.001;
                c.startle = startleP->load() > 0.5f || midiHolds (0);
                // the startle's force: full while held, fading over a second once let go
                startleNow = c.startle ? 1.0 : std::max (0.0, startleNow - (double) n / (startleRestSeconds * fs));
            }

            void voiceStart (int slot, int note, double velocity) override
            {
                auto& f = flocks[(size_t) slot];
                // the serial (one fixed seed under Exact) sets where the flock starts; each note's own place in it so two notes are not alike
                f.start (noteHz (voiceNote (slot)), c.flock, seed() ^ ((std::uint64_t) note * 0x9E3779B97F4A7C15ull), c.scatter);
                f.move (vo::segment / fs, c.pull, c.scatter, c.wind, 0.0, fs);
                amp[(size_t) slot] = 0.0;
                moveCount[(size_t) slot] = 0; renorm[(size_t) slot] = 0;
                ampTarget[(size_t) slot] = 0.25 + 0.75 * velocity;
                slotNote[(size_t) slot].store (note);
            }

            void voiceRelease (int slot) override { ampTarget[(size_t) slot] = 0.0; }

            bool voiceRender (int slot, double* l, double* r, int n) override
            {
                auto& f = flocks[(size_t) slot];
                const double up = 1.0 - std::exp (-1.0 / (std::max (0.001, c.attack) * fs)), down = 1.0 - std::exp (-1.0 / (std::max (0.01, c.release) * fs));
                double peak = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    // the flock moves every segment, in step with its own sound (so a hand acts in the block it is held)
                    if (++moveCount[(size_t) slot] >= vo::segment)
                    {
                        moveCount[(size_t) slot] = 0;
                        f.move (vo::segment / fs, c.startle ? 0.0 : c.pull, c.scatter, c.wind, startleNow * (0.3 + c.scatter), fs);
                        if (++renorm[(size_t) slot] >= 4096) { renorm[(size_t) slot] = 0; f.renormalise(); }
                    }
                    double a = 0.0, b = 0.0;
                    f.tick (a, b);
                    amp[(size_t) slot] += (ampTarget[(size_t) slot] > amp[(size_t) slot] ? up : down) * (ampTarget[(size_t) slot] - amp[(size_t) slot]);
                    const double g = 0.3 * amp[(size_t) slot];
                    l[k] += a * g; r[k] += b * g;
                    peak = std::max (peak, amp[(size_t) slot]);
                }
                return voiceGate (slot) || peak > 1.0e-5;
            }

            void voiceReset (int slot) override { flocks[(size_t) slot].tones = 0; slotNote[(size_t) slot].store (-1); amp[(size_t) slot] = 0.0; }

            void controlsMoved() override
            {
                for (int s = 0; s < 2 * voicesMax; ++s)
                    if (slotNote[(size_t) s].load() >= 0) flocks[(size_t) s].baseHz = noteHz (voiceNote (s));
            }

            void renderShared (double*, double*, int) override
            {
                double widest = 0.0;
                for (int s = 0; s < 2 * voicesMax; ++s)
                    if (slotNote[(size_t) s].load (std::memory_order_relaxed) >= 0 && flocks[(size_t) s].tones > 0) widest = std::max (widest, flocks[(size_t) s].spread());
                shownWidest.store (widest);
                shownStartle.store (startleNow);
                publish();
            }

        private:
            double fs = 48000.0;
            std::array<vo::Flock, 2 * voicesMax> flocks;
            std::array<double, 2 * voicesMax> amp {}, ampTarget {};
            std::array<std::atomic<int>, 2 * voicesMax> slotNote {};
            struct Controls { int flock = 16; double pull = 0.6, scatter = 0.4, wind = 0.3, attack = 0.04, release = 0.4; bool startle = false; } c;
            std::atomic<float>* flockP = nullptr, * pullP = nullptr, * scatterP = nullptr, * windP = nullptr, * attackP = nullptr, * releaseP = nullptr, * startleP = nullptr;
            double startleNow = 0.0;
            std::array<int, 2 * voicesMax> moveCount {}, renorm {};
            std::atomic<double> shownWidest { 0.0 }, shownStartle { 0.0 };
            // the picture: up to four flocks, each tone's pitch and place
            static constexpr int shownFlocks = 4;
            std::array<std::array<std::atomic<float>, shownTones>, shownFlocks> shownCents {}, shownPan {};
            std::array<std::atomic<int>, shownFlocks> shownCount {}, shownNote {};

            void publish()
            {
                int f = 0;
                for (int s = 0; s < 2 * voicesMax && f < shownFlocks; ++s)
                {
                    const int note = slotNote[(size_t) s].load (std::memory_order_relaxed);
                    if (note < 0 || flocks[(size_t) s].tones == 0) continue;
                    const auto& fl = flocks[(size_t) s];
                    for (int i = 0; i < fl.tones; ++i)
                    {
                        shownCents[(size_t) f][(size_t) i].store ((float) fl.cents[(size_t) i], std::memory_order_relaxed);
                        shownPan[(size_t) f][(size_t) i].store ((float) fl.pan[(size_t) i], std::memory_order_relaxed);
                    }
                    shownCount[(size_t) f].store (fl.tones);
                    shownNote[(size_t) f].store (note);
                    ++f;
                }
                for (; f < shownFlocks; ++f) shownCount[(size_t) f].store (0);
            }
        };

        //==============================================================================
        void Volery::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const float pull = pullP->load();
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText (juce::String (juce::roundToInt (flockP->load())) + " tones a note, " + (pull > 99.5f ? juce::String ("gathered in unison")
                                                                                                  : pull < 0.5f ? juce::String ("a cloud") : "Pull " + tonkori::numbers::whole (pull) + " %"),
                        juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth() - 150.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::mono (11.0f));
            g.drawText ("widest " + juce::String (shownWidest.load(), 1) + " cents", juce::Rectangle<float> (r.getRight() - 150.0f, r.getY(), 150.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredRight);

            auto body = r.withTrimmedTop (28.0f);
            const int flocksShown = [&] { int n = 0; for (auto& c2 : shownCount) n += c2.load() > 0 ? 1 : 0; return std::max (1, n); }();
            const float laneW = body.getWidth() / flocksShown;
            int lane = 0;
            for (int f = 0; f < shownFlocks; ++f)
            {
                const int count = shownCount[(size_t) f].load();
                if (count <= 0) continue;
                const auto box = juce::Rectangle<float> (body.getX() + lane * laneW, body.getY(), laneW, body.getHeight()).reduced (8.0f, 4.0f);
                ++lane;
                // the note's line, and +-600 cents above and below it
                const float yc = box.getCentreY();
                g.setColour (col::lineStrong);
                g.drawHorizontalLine ((int) yc, box.getX(), box.getRight());
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::mono (9.0f));
                g.drawText ("+600", juce::Rectangle<float> (box.getX(), box.getY(), 40.0f, 10.0f).toNearestInt(), juce::Justification::centredLeft);
                g.drawText ("-600", juce::Rectangle<float> (box.getX(), box.getBottom() - 10.0f, 40.0f, 10.0f).toNearestInt(), juce::Justification::centredLeft);
                g.setColour (col::text);
                g.drawText (juce::MidiMessage::getMidiNoteName (shownNote[(size_t) f].load(), true, true, 4), juce::Rectangle<float> (box.getRight() - 40.0f, yc - 12.0f, 40.0f, 10.0f).toNearestInt(),
                            juce::Justification::centredRight);
                for (int i = 0; i < count; ++i)
                {
                    const float cents = juce::jlimit (-600.0f, 600.0f, shownCents[(size_t) f][(size_t) i].load (std::memory_order_relaxed));
                    const float pan = shownPan[(size_t) f][(size_t) i].load (std::memory_order_relaxed);
                    const float x = box.getCentreX() + pan * box.getWidth() * 0.45f;
                    const float y = yc - cents / 600.0f * box.getHeight() * 0.48f;
                    g.setColour (miniui::roleColour (i % 4).withAlpha (0.85f));
                    g.fillEllipse (juce::Rectangle<float> (3.2f, 3.2f).withCentre ({ x, y }));
                }
            }
            if (const double s = shownStartle.load(); s > 0.0)
            {
                g.setColour (miniui::roleColour (0).withMultipliedAlpha ((float) juce::jlimit (0.25, 1.0, s)));
                g.setFont (tonkori::ui::font (12.0f, true));
                g.drawText ("STARTLE", juce::Rectangle<float> (r.getRight() - 150.0f, r.getY() + 16.0f, 150.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
            }
        }
    }

    std::unique_ptr<Processor> makeVolery() { return std::make_unique<Volery>(); }
    Info voleryInfo()                       { return Volery::info(); }
    double voleryWidestForTest (Processor& p)
    {
        if (auto* v = dynamic_cast<Volery*> (&p)) return v->widest();
        return -1.0;
    }
    int voleryTonesForTest (Processor& p)
    {
        if (auto* v = dynamic_cast<Volery*> (&p)) return v->tonesSounding();
        return -1;
    }
}
