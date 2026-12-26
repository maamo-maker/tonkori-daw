#include "Instrument.h"
#include "FxProcessors.h"
#include "QuintileDsp.h"

/*  Quintile (Tonkori Miniatures, stage 2): plucked strings over one hollow body, with five open strings that ring in
    sympathy. The DSP is QuintileDsp.h; this is the instrument and its stage: the strings seen along their length,
    each drawn as the shape its waveguide holds now, the five open strings above the played ones. */

namespace tonkori::fx
{
    namespace
    {
        namespace qt = quintile;
        namespace col = tonkori::ui::colours;

        class Quintile : public Instrument
        {
        public:
            static constexpr int voicesMax = 8, points = 48;

            Quintile() : Instrument (info(), layout(), voicesMax)
            {
                pluckP = rawPtr ("pluck"); bodyP = rawPtr ("body"); sympathyP = rawPtr ("sympathy"); decayP = rawPtr ("decay");
                tuningP = rawPtr ("tuning"); keyP = rawPtr ("key"); strumP = rawPtr ("strum");
            }

            static Info info()
            {
                Info i { "inst.quintile", "Quintile", Instrument::category, "Tonkori original",
                         "Plucked strings over one hollow body, with five open strings that ring in sympathy" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Guitar & Strings";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("body", "Body", { 0.0f, 100.0f, 0.1f }, 45.0f, pctText, "%"));
                l.add (floatParam ("pluck", "Pluck", { 0.0f, 100.0f, 0.1f }, 35.0f, [] (float v, int)
                {
                    return v < 8.0f ? juce::String ("thumb, middle") : v > 92.0f ? juce::String ("nail, bridge") : juce::String (v, 1) + " %";
                }, {}));
                l.add (floatParam ("decay", "Decay", juce::NormalisableRange<float> (0.3f, 20.0f, 0.01f, 0.4f), 4.0f,
                                   [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }, "s"));
                l.add (floatParam ("sympathy", "Sympathy", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                juce::StringArray names;
                for (auto& t : qt::tunings()) names.add (t.name);
                l.add (choiceParam ("tuning", "Open strings", names, 0));
                l.add (floatParam ("key", "Key", { -12.0f, 12.0f, 1.0f }, 0.0f, [] (float v, int)
                {
                    const int k = juce::roundToInt (v);
                    return k == 0 ? juce::String ("as tuned") : (k > 0 ? "+" : "") + juce::String (k) + " st";
                }, "st"));
                l.add (boolParam ("strum", "Strum", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "body", "pluck", "decay", "sympathy" }; }
            juce::StringArray lidIds() const override { return { "tuning", "key", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "strum", "Strum", "Strums the five open strings, low to high, and lets them ring while you hold it; let go and they are damped",
                           's', qt::strumRestSeconds, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "The strings' stiffness", "", 0.15, 0.20, true },
                    { "Open string 1's tuning", "cent", 0.0, 2.0, false },
                    { "Open string 2's tuning", "cent", 0.0, 2.0, false },
                    { "Open string 3's tuning", "cent", 0.0, 2.0, false },
                    { "Open string 4's tuning", "cent", 0.0, 2.0, false },
                    { "Open string 5's tuning", "cent", 0.0, 2.0, false },
                    { "The body's air mode", "Hz", qt::airModeHz, 0.03, true },
                };
                return t;
            }

            double getTailLengthSeconds() const override { return (double) decayP->load() * 2.0; }

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (int o = 0; o < qt::openStrings; ++o) v.push_back (openLevel[(size_t) o].load());
                v.push_back ((double) soundingVoices());
                v.push_back (shownStrum.load());
                return v;
            }
            double handActivity (int index) const override { return index == 0 ? shownStrum.load() : 0.0; }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

            /** The self-test reads how much each open string is ringing (its peak over the last block). */
            double openStringLevel (int o) const { return openLevel[(size_t) juce::jlimit (0, qt::openStrings - 1, o)].load(); }

        protected:
            void prepareInstrument (double rate, int) override
            {
                fs = rate;
                for (auto& s : strings) s.prepare (rate);
                for (auto& o : open) o.prepare (rate);
                // the controls first: the open strings were tuned with the defaults, not this serial's tolerances, and
                // kept so until the tuning, key or serial changed; after the engine's reset they took the tolerances,
                // so an export differed from a fresh instance by up to -92 dBFS (group 224)
                readControls();
                tuneOpen (true);
                setBody();
            }

            void resetInstrument() override
            {
                for (auto& s : strings) s.clear();
                for (auto& o : open) o.clear();
                for (auto& m : body) m.clear();
                strumAt = -1; strumClock = 0; strumWasHeld = false; restLeft = 0;      // the strum's clock too (group 224)
                tuneOpen (true);
            }

            void voiceStart (int slot, int note, double velocity) override
            {
                readControls();
                auto& s = strings[(size_t) slot];
                s.clear();
                s.tune (fs, noteHz (voiceNote (slot)), c.stiffness, qt::lossFor (c.pluck), qt::decayAt (c.decay, noteHz (note)));
                s.pluck (qt::pluckPosition (c.pluck), 0.25 * velocity, qt::pluckRound (c.pluck));
                const double pan = juce::jlimit (-0.6, 0.6, (note - 60) / 36.0 * 0.35);
                gainL[(size_t) slot] = std::cos ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
                gainR[(size_t) slot] = std::sin ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
                slotNote[(size_t) slot].store (note);
            }

            void voiceRelease (int slot) override { strings[(size_t) slot].setDecay (fs, qt::releaseSeconds); }

            bool voiceRender (int slot, double* l, double* r, int n) override
            {
                auto& s = strings[(size_t) slot];
                const double gl = gainL[(size_t) slot], gr = gainR[(size_t) slot];
                double peak = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    const double y = s.tick (0.0);
                    l[k] += y * gl; r[k] += y * gr;
                    peak = std::max (peak, std::abs (y));
                }
                slotLevel[(size_t) slot].store (peak);
                // silent: under -180 dB over a block, with the key up (a held key's string keeps its slot)
                return voiceGate (slot) || peak > 1.0e-9;
            }

            void voiceReset (int slot) override
            {
                strings[(size_t) slot].clear();
                slotLevel[(size_t) slot].store (0.0);
                slotNote[(size_t) slot].store (-1);
            }

            void controlsMoved() override
            {
                // a bend retunes every sounding string (its decay kept)
                for (int i = 0; i < (int) strings.size(); ++i)
                    if (slotNote[(size_t) i].load() >= 0)
                        strings[(size_t) i].tune (fs, noteHz (voiceNote (i)), c.stiffness, qt::lossFor (c.pluck),
                                                  voiceGate (i) ? qt::decayAt (c.decay, noteHz (voiceNote (i))) : qt::releaseSeconds);
            }

            void renderShared (double* l, double* r, int n) override
            {
                readControls();
                handleStrum (n);
                // a drive at an open string's own partial builds up by about 1 / (1 - its loop gain), a few hundred times
                const double couple = 0.0025 * c.sympathy, heard = 1.2 * c.sympathy;
                const double B = c.body;
                std::array<double, qt::openStrings> peak {};
                for (int k = 0; k < n; ++k)
                {
                    const double bridge = 0.5 * (l[k] + r[k]);
                    double o = 0.0;
                    for (int s = 0; s < qt::openStrings; ++s)
                    {
                        const double y = open[(size_t) s].tick (couple * bridge);
                        o += y;
                        peak[(size_t) s] = std::max (peak[(size_t) s], std::abs (y));
                    }
                    ++strumClock;
                    const double in = bridge + heard * o;
                    double b = 0.0;
                    for (auto& m : body) b += m.tick (in);
                    l[k] = (1.0 - 0.6 * B) * (l[k] + heard * o) + B * b;
                    r[k] = (1.0 - 0.6 * B) * (r[k] + heard * o) + B * b;
                }
                for (int s = 0; s < qt::openStrings; ++s) openLevel[(size_t) s].store (peak[(size_t) s]);
                publishShapes();
            }

        private:
            double fs = 48000.0;
            std::array<qt::String, 2 * voicesMax> strings;
            std::array<qt::String, qt::openStrings> open;
            std::array<qt::Mode, 8> body;
            std::array<double, 2 * voicesMax> gainL {}, gainR {};
            qt::Controls c;
            std::atomic<float>* pluckP = nullptr, * bodyP = nullptr, * sympathyP = nullptr, * decayP = nullptr,
                              * tuningP = nullptr, * keyP = nullptr, * strumP = nullptr;
            int tunedWith = -999, keyWith = -999;
            std::uint32_t tunedEpoch = 0;
            double airWith = 0.0;

            // the strum: when each open string is plucked, counted from the press
            juce::int64 strumAt = -1, strumClock = 0;
            bool strumWasHeld = false;
            juce::int64 restLeft = 0;

            std::array<std::atomic<double>, qt::openStrings> openLevel {};
            std::array<std::atomic<double>, 2 * voicesMax> slotLevel {};
            std::array<std::atomic<int>, 2 * voicesMax> slotNote {};
            std::atomic<double> shownStrum { 0.0 };
            std::array<std::array<std::atomic<float>, points>, qt::openStrings> openShape {};
            std::array<std::array<std::atomic<float>, points>, 2 * voicesMax> slotShape {};

            void readControls()
            {
                c.pluck = (double) pluckP->load() * 0.01;
                c.body = (double) bodyP->load() * 0.01;
                c.sympathy = (double) sympathyP->load() * 0.01;
                c.decay = (double) decayP->load();
                c.tuning = juce::jlimit (0, (int) qt::tunings().size() - 1, juce::roundToInt (tuningP->load()));
                c.key = juce::roundToInt (keyP->load());
                c.strum = strumP->load() > 0.5f || midiHolds (0);
                c.stiffness = tolerance (0);
                for (int o = 0; o < qt::openStrings; ++o) c.openCents[(size_t) o] = tolerance (1 + o);
                c.airScale = tolerance (6) / qt::airModeHz;
                if (c.tuning != tunedWith || c.key != keyWith || serialEpoch() != tunedEpoch) tuneOpen (false);
                if (std::abs (c.airScale - airWith) > 1e-12) setBody();
            }

            void tuneOpen (bool fresh)
            {
                const auto& t = qt::tunings()[(size_t) juce::jlimit (0, (int) qt::tunings().size() - 1, c.tuning)];
                for (int o = 0; o < qt::openStrings; ++o)
                {
                    const double note = t.notes[(size_t) o] + c.key + c.openCents[(size_t) o] * 0.01;
                    if (fresh) open[(size_t) o].clear();
                    open[(size_t) o].tune (fs, noteHz (note), 0.5 * c.stiffness, 0.08, qt::decayAt (qt::openT60, qt::referenceHz));
                }
                tunedWith = c.tuning; keyWith = c.key; tunedEpoch = serialEpoch();
            }

            void setBody()
            {
                const auto& modes = qt::bodyModes();
                for (size_t i = 0; i < body.size(); ++i)
                    body[i].set (fs, qt::airModeHz * c.airScale * modes[i].ratio, modes[i].q, modes[i].gain);
                airWith = c.airScale;
            }

            /** The Strum hand: plucks the open strings in turn from the press; let go, they are damped for a moment. */
            void handleStrum (int n)
            {
                const juce::int64 gap = (juce::int64) std::llround (qt::strumGapSeconds * fs);
                if (c.strum && ! strumWasHeld)
                {
                    strumAt = strumClock; restLeft = 0;
                    for (auto& o : open) o.setDecay (fs, qt::decayAt (qt::openT60, qt::referenceHz));
                }
                if (! c.strum && strumWasHeld)
                {
                    strumAt = -1;
                    restLeft = (juce::int64) std::llround (qt::strumRestSeconds * fs);
                    for (auto& o : open) o.setDecay (fs, qt::strumRestSeconds / 3.0);     // damped: -60 dB well inside the rest
                }
                strumWasHeld = c.strum;
                if (strumAt >= 0)
                    for (int s = 0; s < qt::openStrings; ++s)
                    {
                        const juce::int64 due = strumAt + s * gap;
                        if (due >= strumClock && due < strumClock + n) open[(size_t) s].pluck (0.22, 0.22, 0.02);
                    }
                if (restLeft > 0)
                {
                    restLeft -= n;
                    if (restLeft <= 0) for (auto& o : open) o.setDecay (fs, qt::decayAt (qt::openT60, qt::referenceHz));
                }
                // held: 1; let go: how much of the damping is still to run (0 once the open strings are at rest)
                const double restAll = qt::strumRestSeconds * fs;
                shownStrum.store (c.strum ? 1.0 : (restLeft > 0 ? (double) restLeft / restAll : 0.0));
            }

            void publishShapes()
            {
                for (int o = 0; o < qt::openStrings; ++o)
                    open[(size_t) o].shape ([&] (int i, double v) { openShape[(size_t) o][(size_t) i].store ((float) v, std::memory_order_relaxed); }, points);
                for (int s = 0; s < 2 * voicesMax; ++s)
                    if (slotNote[(size_t) s].load() >= 0)
                        strings[(size_t) s].shape ([&] (int i, double v) { slotShape[(size_t) s][(size_t) i].store ((float) v, std::memory_order_relaxed); }, points);
            }
        };

        //==============================================================================
        void Quintile::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const auto& t = qt::tunings()[(size_t) juce::jlimit (0, (int) qt::tunings().size() - 1, juce::roundToInt (tuningP->load()))];
            const int key = juce::roundToInt (keyP->load());
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText ("Open strings: " + juce::String (t.name) + (key != 0 ? (key > 0 ? "  +" : "  ") + juce::String (key) : juce::String()),
                        juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth() - 120.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::mono (11.0f));
            g.drawText (juce::String (soundingVoices()) + " sounding", juce::Rectangle<float> (r.getRight() - 120.0f, r.getY(), 120.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredRight);

            auto lane = r.withTrimmedTop (26.0f);
            const float x0 = lane.getX() + 56.0f, x1 = lane.getRight() - 8.0f;
            // the bridge and the nut
            g.setColour (col::lineStrong);
            g.fillRect (juce::Rectangle<float> (3.0f, lane.getHeight()).withPosition (x0 - 6.0f, lane.getY()));
            g.fillRect (juce::Rectangle<float> (3.0f, lane.getHeight()).withPosition (x1, lane.getY()));

            auto drawString = [&] (float y, const std::array<std::atomic<float>, points>& shape, double level, const juce::String& label, bool openOne)
            {
                juce::Path p;
                for (int i = 0; i <= points; ++i)
                {
                    const float u = (float) i / points;
                    // the string's shape, held to zero at both ends, its height scaled to be seen at any level
                    const float v = i == 0 || i == points ? 0.0f : shape[(size_t) (i % points)].load (std::memory_order_relaxed);
                    const float env = std::sin (u * juce::MathConstants<float>::pi);
                    const float yy = y - juce::jlimit (-9.0f, 9.0f, v * 40.0f) * env;
                    const float x = x0 + (x1 - x0) * u;
                    if (i == 0) p.startNewSubPath (x, yy); else p.lineTo (x, yy);
                }
                const float a = (float) juce::jlimit (0.25, 1.0, 0.25 + level * 12.0);
                g.setColour ((openOne ? col::textDim : col::text).withAlpha (a));
                g.strokePath (p, juce::PathStrokeType (openOne ? 1.0f : 1.4f));
                g.setColour (openOne ? col::textFaint : col::textDim);
                g.setFont (tonkori::ui::mono (10.0f));
                g.drawText (label, juce::Rectangle<float> (lane.getX(), y - 7.0f, 48.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft);
            };

            const float openTop = lane.getY() + 6.0f, openGap = 14.0f;
            for (int o = 0; o < qt::openStrings; ++o)
                drawString (openTop + o * openGap, openShape[(size_t) o], openLevel[(size_t) o].load(),
                            juce::MidiMessage::getMidiNoteName (t.notes[(size_t) o] + key, true, true, 4), true);

            const float playTop = openTop + qt::openStrings * openGap + 16.0f;
            int row = 0;
            for (int s = 0; s < 2 * voicesMax && row < voicesMax; ++s)
            {
                const int note = slotNote[(size_t) s].load();
                if (note < 0) continue;
                drawString (playTop + row * 16.0f, slotShape[(size_t) s], slotLevel[(size_t) s].load(), juce::MidiMessage::getMidiNoteName (note, true, true, 4), false);
                ++row;
            }
            if (const double strum = shownStrum.load(); strum > 0.0)
            {
                // held: the word in full; let go: fading with the damping
                g.setColour (miniui::roleColour (0).withMultipliedAlpha ((float) juce::jlimit (0.25, 1.0, strum)));
                g.setFont (tonkori::ui::font (12.0f, true));
                g.drawText (strum >= 1.0 ? "STRUM" : "DAMPED", juce::Rectangle<float> (r.getRight() - 80.0f, lane.getY(), 80.0f, 16.0f).toNearestInt(), juce::Justification::centredRight);
            }
        }
    }

    std::unique_ptr<Processor> makeQuintile() { return std::make_unique<Quintile>(); }
    Info quintileInfo()                       { return Quintile::info(); }
    double quintileOpenStringLevelForTest (Processor& p, int o)
    {
        if (auto* q = dynamic_cast<Quintile*> (&p)) return q->openStringLevel (o);
        return -1.0;
    }
}
