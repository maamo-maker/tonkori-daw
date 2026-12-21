#include "Instrument.h"
#include "FxProcessors.h"
#include "NodalineDsp.h"

/*  Nodaline (Tonkori Miniatures, stage 2): bars, plates, bowls and bells, struck or bowed. The DSP is NodalineDsp.h,
    the shapes NodalineShapes.h (generated, with sources). The stage: the object itself, drawn as it moves (a bar bends
    by the modes ringing in it now), its nodes, and where the mallet lands; beside it, the ladder of its modes, each at
    its ratio, as loud as it rings. */

namespace tonkori::fx
{
    namespace
    {
        namespace nd = nodaline;
        namespace col = tonkori::ui::colours;

        class Nodaline : public Instrument
        {
        public:
            static constexpr int voicesMax = 8;

            Nodaline() : Instrument (info(), layout(), voicesMax)
            {
                materialP = rawPtr ("material"); shapeP = rawPtr ("shape"); strikeP = rawPtr ("strike"); ringP = rawPtr ("ring");
                malletP = rawPtr ("mallet"); bowForceP = rawPtr ("bowforce"); bowP = rawPtr ("bow");
            }

            static Info info()
            {
                Info i { "inst.nodaline", "Nodaline", Instrument::category, "Tonkori original", "Bars, plates, bowls and bells, struck or bowed" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Other instruments";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("material", "Material", { 0.0f, 100.0f, 0.1f }, 60.0f, [] (float v, int)
                {
                    return v < 15.0f ? juce::String ("wood") : v > 85.0f ? juce::String ("bronze")
                         : (v > 42.0f && v < 58.0f) ? juce::String ("glass") : juce::String (v, 1) + " %";
                }, "%"));
                juce::StringArray names;
                for (auto& s : nd::shapes()) names.add (s.name);
                l.add (choiceParam ("shape", "Shape", names, 1));
                l.add (floatParam ("strike", "Strike", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("ring", "Ring", juce::NormalisableRange<float> (0.2f, 20.0f, 0.01f, 0.4f), 3.0f,
                                   [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }, "s"));
                l.add (floatParam ("mallet", "Mallet", { 0.0f, 100.0f, 0.1f }, 45.0f, [] (float v, int)
                {
                    return v < 10.0f ? juce::String ("soft yarn") : v > 90.0f ? juce::String ("hard") : juce::String (v, 1) + " %";
                }, "%"));
                l.add (floatParam ("bowforce", "Bow force", { 0.0f, 100.0f, 0.1f }, 70.0f, pctText, "%"));
                l.add (boolParam ("bow", "Bow", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "material", "shape", "strike", "ring" }; }
            juce::StringArray lidIds() const override { return { "mallet", "bowforce", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "bow", "Bow", "Bows every note you hold: struck notes keep singing, new ones start bowed; let go and they ring on as struck",
                           'b', nd::bowRestSeconds, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "The next mode's frequency", "%", 0.0, 0.5, false },
                    { "The 3rd mode's frequency", "%", 0.0, 0.5, false },
                    { "The 4th mode's frequency", "%", 0.0, 0.5, false },
                    { "The 5th mode's frequency", "%", 0.0, 0.5, false },
                    { "The 6th mode's frequency", "%", 0.0, 0.5, false },
                    { "The 7th mode's frequency", "%", 0.0, 0.5, false },
                    { "The 8th mode's frequency", "%", 0.0, 0.5, false },
                };
                return t;
            }

            double getTailLengthSeconds() const override { return (double) ringP->load() * 2.0; }

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (int k = 0; k < nd::maxModes; ++k) v.push_back (modeLevel[(size_t) k].load());
                v.push_back ((double) soundingVoices());
                v.push_back (shownBow.load());
                return v;
            }
            double handActivity (int index) const override { return index == 0 ? shownBow.load() : 0.0; }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            void prepareInstrument (double rate, int) override
            {
                fs = rate;
                for (auto& v : voices) v.clear();
            }

            void resetInstrument() override
            {
                for (auto& v : voices) v.clear();
                bowWasHeld = false;
            }

            void beginBlock (int) override
            {
                readControls();
                // the Bow hand: every held note bowed from this block on; let go, the bow lifts (each voice ramps)
                const bool held = c.bow;
                for (int s = 0; s < 2 * voicesMax; ++s)
                    if (slotNote[(size_t) s].load (std::memory_order_relaxed) >= 0)
                        voices[(size_t) s].bowTarget = held && voiceGate (s) ? c.bowForce : 0.0;
                bowWasHeld = held;
            }

            void voiceStart (int slot, int note, double velocity) override
            {
                readControls();
                auto& v = voices[(size_t) slot];
                v.clear();
                const auto& shape = nd::shapes()[(size_t) c.shape];
                std::array<double, nd::maxModes> detune {};
                for (int k = 0, t = 0; k < nd::maxModes; ++k)
                    if (k != shape.tonic) detune[(size_t) k] = t < 7 ? tolerance (t++) * 0.01 : 0.0;
                v.set (shape, fs, noteHz (voiceNote (slot)), detune, c.strike, c.ring, c.material);
                v.noise = 0x9E3779B9u ^ (std::uint32_t) (note * 2654435761u) ^ (std::uint32_t) slot;
                if (c.bow) v.bowTarget = c.bowForce;
                else v.strike (0.35 * velocity, nd::contactTime (c.mallet, velocity));
                const double pan = juce::jlimit (-0.6, 0.6, (note - 66) / 36.0 * 0.35);
                gainL[(size_t) slot] = std::cos ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
                gainR[(size_t) slot] = std::sin ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
                slotNote[(size_t) slot].store (note);
                slotShape[(size_t) slot] = c.shape;
            }

            void voiceRelease (int slot) override
            {
                auto& v = voices[(size_t) slot];
                v.bowTarget = 0.0;
                v.setDecayAll (fs, nd::releaseSeconds);
            }

            bool voiceRender (int slot, double* l, double* r, int n) override
            {
                auto& v = voices[(size_t) slot];
                const double gl = gainL[(size_t) slot], gr = gainR[(size_t) slot];
                const double up = 1.0 / (nd::bowRiseSeconds * fs), down = 1.0 / (nd::bowRestSeconds * fs), grow = 1.0 / (nd::bowGrowSeconds * fs);
                double peak = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    const double y = v.tick (up, down, grow);
                    l[k] += y * gl; r[k] += y * gr;
                    peak = std::max (peak, std::abs (y));
                }
                slotLevel[(size_t) slot].store (peak);
                return voiceGate (slot) || v.bow > 0.0 || peak > 1.0e-9;
            }

            void voiceReset (int slot) override
            {
                voices[(size_t) slot].clear();
                slotLevel[(size_t) slot].store (0.0);
                slotNote[(size_t) slot].store (-1);
            }

            void controlsMoved() override
            {
                // a bend retunes every sounding note, each mode in its ratio
                for (int i = 0; i < 2 * voicesMax; ++i)
                    if (slotNote[(size_t) i].load() >= 0) voices[(size_t) i].retune (fs, noteHz (voiceNote (i)));
            }

            void renderShared (double*, double*, int) override
            {
                // the picture: each mode's level and velocity summed over the sounding notes of the shape on show
                std::array<double, nd::maxModes> lv {}, vel {};
                double bowNow = 0.0;
                for (int s = 0; s < 2 * voicesMax; ++s)
                {
                    if (slotNote[(size_t) s].load (std::memory_order_relaxed) < 0) continue;
                    const auto& v = voices[(size_t) s];
                    bowNow = std::max (bowNow, v.bow);
                    if (slotShape[(size_t) s] != c.shape) continue;
                    for (int k = 0; k < v.modes; ++k) { lv[(size_t) k] += v.level (k); vel[(size_t) k] += v.z[(size_t) k].real(); }
                }
                for (int k = 0; k < nd::maxModes; ++k)
                {
                    modeLevel[(size_t) k].store (lv[(size_t) k], std::memory_order_relaxed);
                    modeVelocity[(size_t) k].store ((float) vel[(size_t) k], std::memory_order_relaxed);
                }
                shownBow.store (bowNow);
            }

        private:
            double fs = 48000.0;
            std::array<nd::Voice, 2 * voicesMax> voices;
            std::array<double, 2 * voicesMax> gainL {}, gainR {};
            std::array<int, 2 * voicesMax> slotShape {};
            struct Controls { double material = 0.6, strike = 0.3, ring = 3.0, mallet = 0.45, bowForce = 0.7; int shape = 1; bool bow = false; } c;
            std::atomic<float>* materialP = nullptr, * shapeP = nullptr, * strikeP = nullptr, * ringP = nullptr,
                              * malletP = nullptr, * bowForceP = nullptr, * bowP = nullptr;
            bool bowWasHeld = false;

            std::array<std::atomic<double>, nd::maxModes> modeLevel {};
            std::array<std::atomic<float>, nd::maxModes> modeVelocity {};
            std::array<std::atomic<double>, 2 * voicesMax> slotLevel {};
            std::array<std::atomic<int>, 2 * voicesMax> slotNote {};
            std::atomic<double> shownBow { 0.0 };

            void readControls()
            {
                c.material = (double) materialP->load() * 0.01;
                c.shape = juce::jlimit (0, (int) nd::shapes().size() - 1, juce::roundToInt (shapeP->load()));
                c.strike = (double) strikeP->load() * 0.01;
                c.ring = (double) ringP->load();
                c.mallet = (double) malletP->load() * 0.01;
                c.bowForce = (double) bowForceP->load() * 0.01;
                c.bow = bowP->load() > 0.5f || midiHolds (0);
            }
        };

        //==============================================================================
        void Nodaline::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const int shapeIndex = juce::jlimit (0, (int) nd::shapes().size() - 1, juce::roundToInt (shapeP->load()));
            const auto& sh = nd::shapes()[(size_t) shapeIndex];
            const float strike = juce::jlimit (0.0f, 1.0f, strikeP->load() * 0.01f);
            const float mat = materialP->load() * 0.01f;

            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            const juce::String matName = mat < 0.15f ? "wood" : mat > 0.85f ? "bronze" : (mat > 0.42f && mat < 0.58f) ? "glass" : "between";
            g.drawText (juce::String (sh.name) + ", " + matName, juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth() - 140.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::mono (11.0f));
            g.drawText (juce::String (soundingVoices()) + " sounding", juce::Rectangle<float> (r.getRight() - 140.0f, r.getY(), 140.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredRight);

            auto body = r.withTrimmedTop (28.0f);
            auto ladder = body.removeFromRight (body.getWidth() * 0.34f).withTrimmedLeft (14.0f);
            auto object = body.reduced (4.0f, 6.0f);

            // the loudest mode: its nodes are the ones drawn
            int loud = 0;
            double loudLevel = 0.0, total = 0.0;
            for (int k = 0; k < sh.modes; ++k)
            {
                const double lv = modeLevel[(size_t) k].load (std::memory_order_relaxed);
                total += lv;
                if (lv > loudLevel) { loudLevel = lv; loud = k; }
            }
            const auto modeCol = [&] (int k) { return miniui::roleColour (k % 4); };

            const auto strikeMark = [&] (juce::Point<float> at)
            {
                g.setColour (col::text);
                g.drawEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (at), 1.2f);
                g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (at));
            };

            if (shapeIndex <= 2)
            {
                // a bar or a tine, seen from the side, bending by the modes in it now (exaggerated to be seen)
                const bool tine = shapeIndex == 2;
                const float y0 = object.getCentreY(), x0 = object.getX() + (tine ? 26.0f : 6.0f), x1 = object.getRight() - 6.0f;
                if (tine)
                {
                    g.setColour (col::lineStrong);
                    g.fillRect (juce::Rectangle<float> (x0 - 20.0f, y0 - 22.0f, 16.0f, 44.0f));
                }
                const int steps = 96;
                // a mode's shape anywhere along the object, from the path (bars: the half mirrored, odd modes reversed)
                auto shapeAlong = [&] (int k, float u)
                {
                    if (! tine)
                    {
                        const float half = u <= 0.5f ? u : 1.0f - u;
                        const double v = nd::shapeAt (sh, k, half / 0.5f);
                        return (u > 0.5f && (k % 2) == 1) ? -v : v;
                    }
                    const float path = juce::jlimit (0.0f, 1.0f, (u - 0.15f) / 0.85f);
                    return u < 0.15f ? nd::shapeAt (sh, k, 0.0) * (u / 0.15f) : nd::shapeAt (sh, k, path);
                };
                const double scale = 14.0 / std::max (0.02, total);
                juce::Path top, bottom;
                for (int i = 0; i <= steps; ++i)
                {
                    const float u = (float) i / steps;
                    double d = 0.0;
                    for (int k = 0; k < sh.modes; ++k) d += modeVelocity[(size_t) k].load (std::memory_order_relaxed) * shapeAlong (k, u);
                    const float dy = (float) juce::jlimit (-12.0, 12.0, d * scale);
                    const float x = x0 + (x1 - x0) * u;
                    if (i == 0) { top.startNewSubPath (x, y0 - 7.0f + dy); bottom.startNewSubPath (x, y0 + 7.0f + dy); }
                    else { top.lineTo (x, y0 - 7.0f + dy); bottom.lineTo (x, y0 + 7.0f + dy); }
                }
                g.setColour (col::text);
                g.strokePath (top, juce::PathStrokeType (1.3f));
                g.strokePath (bottom, juce::PathStrokeType (1.3f));
                // the loudest mode's nodes, and the first mode's, as fine ticks
                for (int k : { 0, loud })
                {
                    g.setColour (modeCol (k).withAlpha (k == loud ? 0.95f : 0.55f));
                    for (double nodeAt : sh.nodes[(size_t) k])
                    {
                        if (nodeAt < 0.0) break;
                        const float x = x0 + (x1 - x0) * (float) nodeAt;
                        g.drawLine (x, y0 - 22.0f, x, y0 - 13.0f, 1.0f);
                        g.drawLine (x, y0 + 13.0f, x, y0 + 22.0f, 1.0f);
                    }
                }
                const float su = tine ? 0.15f + 0.85f * strike : 0.5f * strike;
                strikeMark ({ x0 + (x1 - x0) * su, y0 - 30.0f });
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::mono (10.0f));
                g.drawText ("nodes of mode " + juce::String (loud + 1) + (loud != 0 ? " and 1" : juce::String()),
                            juce::Rectangle<float> (x0, y0 + 26.0f, 220.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft);
            }
            else if (shapeIndex == 3)
            {
                // the plate from above: the loudest mode's nodal diameters and circles
                const float rad = std::min (object.getWidth(), object.getHeight()) * 0.42f;
                const auto ctr = object.getCentre();
                g.setColour (col::text);
                g.drawEllipse (juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (ctr), 1.3f);
                g.setColour (modeCol (loud).withAlpha (0.9f));
                const int dia = nd::plateDiameters[(size_t) loud];
                for (int d = 0; d < dia; ++d)
                {
                    const float a = juce::MathConstants<float>::pi * ((float) d / dia + 0.5f / dia);
                    g.drawLine (ctr.x - rad * std::cos (a), ctr.y - rad * std::sin (a), ctr.x + rad * std::cos (a), ctr.y + rad * std::sin (a), 1.0f);
                }
                for (double c : sh.nodes[(size_t) loud])
                {
                    if (c < 0.0) break;
                    g.drawEllipse (juce::Rectangle<float> (2.0f * rad * (float) c, 2.0f * rad * (float) c).withCentre (ctr), 1.0f);
                }
                strikeMark ({ ctr.x + rad * strike, ctr.y });
            }
            else if (shapeIndex == 4)
            {
                // the bowl in profile, and from above its loudest mode's nodal meridians
                const float w = object.getWidth() * 0.55f, h = object.getHeight() * 0.62f;
                const auto prof = juce::Rectangle<float> (w, h).withCentre ({ object.getX() + object.getWidth() * 0.36f, object.getCentreY() });
                juce::Path bowl;
                bowl.startNewSubPath (prof.getX(), prof.getY());
                bowl.cubicTo (prof.getX(), prof.getBottom(), prof.getRight(), prof.getBottom(), prof.getRight(), prof.getY());
                g.setColour (col::text);
                g.strokePath (bowl, juce::PathStrokeType (1.3f));
                g.drawLine (prof.getX() - 6.0f, prof.getY(), prof.getX() + 6.0f, prof.getY(), 1.0f);
                // the strike: on the wall's curve, from low on it (Strike 0) to the rim (100)
                {
                    const float u = 0.38f * (1.0f - strike), v = 1.0f - u;
                    const juce::Point<float> p0 (prof.getX(), prof.getY()), p1 (prof.getX(), prof.getBottom()),
                                             p2 (prof.getRight(), prof.getBottom()), p3 (prof.getRight(), prof.getY());
                    const auto on = p0 * (v * v * v) + p1 * (3.0f * v * v * u) + p2 * (3.0f * v * u * u) + p3 * (u * u * u);
                    strikeMark (on.translated (-8.0f, 0.0f));
                }
                const float rad = std::min (object.getWidth() * 0.18f, object.getHeight() * 0.36f);
                const juce::Point<float> top (object.getRight() - rad - 6.0f, object.getCentreY());
                g.setColour (col::textDim);
                g.drawEllipse (juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (top), 1.0f);
                const int n = nd::bowlOrder[(size_t) loud];
                g.setColour (modeCol (loud).withAlpha (0.9f));
                for (int m = 0; m < 2 * n; ++m)
                {
                    const float a = juce::MathConstants<float>::twoPi * (m + 0.5f) / (2.0f * n);
                    g.drawLine (top.x + 0.72f * rad * std::cos (a), top.y + 0.72f * rad * std::sin (a), top.x + rad * std::cos (a), top.y + rad * std::sin (a), 1.0f);
                }
            }
            else
            {
                // the bell in profile: crown, waist, sound bow, lip
                const float w = object.getHeight() * 0.95f, h = object.getHeight() * 0.86f;
                const auto b = juce::Rectangle<float> (w, h).withCentre (object.getCentre());
                juce::Path bell;
                bell.startNewSubPath (b.getCentreX() - w * 0.18f, b.getY());
                bell.quadraticTo (b.getCentreX() - w * 0.30f, b.getY() + h * 0.35f, b.getCentreX() - w * 0.34f, b.getY() + h * 0.70f);
                bell.quadraticTo (b.getCentreX() - w * 0.40f, b.getY() + h * 0.92f, b.getX(), b.getBottom());
                bell.lineTo (b.getRight(), b.getBottom());
                bell.quadraticTo (b.getCentreX() + w * 0.40f, b.getY() + h * 0.92f, b.getCentreX() + w * 0.34f, b.getY() + h * 0.70f);
                bell.quadraticTo (b.getCentreX() + w * 0.30f, b.getY() + h * 0.35f, b.getCentreX() + w * 0.18f, b.getY());
                bell.closeSubPath();
                g.setColour (col::text);
                g.strokePath (bell, juce::PathStrokeType (1.3f));
                const float y = b.getY() + h * (0.45f + 0.5f * strike);
                const float x = b.getCentreX() + w * (0.31f + 0.17f * strike * strike);
                strikeMark ({ x + 8.0f, y });
            }

            // the ladder: each mode at its ratio (log), as loud as it rings, the note's own mode marked
            const double top = sh.ratio[(size_t) (sh.modes - 1)] / sh.ratio[(size_t) sh.tonic], bottom = sh.ratio[0] / sh.ratio[(size_t) sh.tonic];
            const double span = std::log (std::max (top, 1.01)) - std::log (bottom);
            static const char* bellNames[] { "hum", "prime", "tierce", "quint", "nominal", "deciem", "undeciem", "duodeciem" };
            for (int k = 0; k < sh.modes; ++k)
            {
                const double ratio = sh.ratio[(size_t) k] / sh.ratio[(size_t) sh.tonic];
                const float y = ladder.getBottom() - 8.0f - (float) ((std::log (ratio) - std::log (bottom)) / span) * (ladder.getHeight() - 16.0f);
                const double lv = modeLevel[(size_t) k].load (std::memory_order_relaxed);
                const float db = (float) juce::jlimit (-60.0, 0.0, 20.0 * std::log10 (std::max (1.0e-6, lv / 0.3)));
                const float len = (ladder.getWidth() - 74.0f) * (db + 60.0f) / 60.0f;
                g.setColour (col::lineStrong);
                g.drawLine (ladder.getX() + 70.0f, y, ladder.getRight(), y, 0.6f);
                g.setColour (modeCol (k).withAlpha (lv > 1.0e-6 ? 0.95f : 0.35f));
                g.fillRect (juce::Rectangle<float> (ladder.getX() + 70.0f, y - 1.5f, std::max (1.0f, len), 3.0f));
                g.setColour (k == sh.tonic ? col::text : col::textDim);
                g.setFont (tonkori::ui::mono (10.0f));
                const juce::String label = shapeIndex == 5 ? juce::String (bellNames[k]) : "x" + juce::String (ratio, ratio < 10.0 ? 3 : 2);
                g.drawText (label, juce::Rectangle<float> (ladder.getX(), y - 6.0f, 66.0f, 12.0f).toNearestInt(), juce::Justification::centredRight);
            }

            if (const double bow = shownBow.load(); bow > 0.0)
            {
                g.setColour (miniui::roleColour (0).withMultipliedAlpha ((float) juce::jlimit (0.25, 1.0, bow)));
                g.setFont (tonkori::ui::font (12.0f, true));
                g.drawText ("BOW", juce::Rectangle<float> (r.getRight() - 140.0f, r.getY() + 16.0f, 140.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
            }
        }
    }

    std::unique_ptr<Processor> makeNodaline() { return std::make_unique<Nodaline>(); }
    Info nodalineInfo()                       { return Nodaline::info(); }
}
