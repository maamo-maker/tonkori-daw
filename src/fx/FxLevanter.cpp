#include "Instrument.h"
#include "FxProcessors.h"
#include "LevanterDsp.h"

/*  Levanter (Tonkori Miniatures, stage 2): one breath in one pipe. The DSP is LevanterDsp.h. One note at a time,
    legato: a key pressed while another is held moves the pipe to it without a new breath; let it go and the pipe goes
    back to the one still held. The stage: the pipe from the side, its outline from straight to cone as Bore turns, its
    bell, the pressure wave standing in it now, the reed at the mouth, and Breath against the threshold where the reed
    starts to speak. */

namespace tonkori::fx
{
    namespace
    {
        namespace lv = levanter;
        namespace col = tonkori::ui::colours;

        class Levanter : public Instrument
        {
        public:
            static constexpr int voicesMax = 8, points = 64, segment = 32;

            Levanter() : Instrument (info(), layout(), voicesMax)
            {
                breathP = rawPtr ("breath"); biteP = rawPtr ("bite"); boreP = rawPtr ("bore"); bellP = rawPtr ("bell");
                glideP = rawPtr ("glide"); airP = rawPtr ("air"); blowP = rawPtr ("blow");
                straight.sign = -1.0; cone.sign = 1.0;
            }

            static Info info()
            {
                Info i { "inst.levanter", "Levanter", Instrument::category, "Tonkori original", "One breath in one pipe" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Other instruments";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("breath", "Breath", { 0.0f, 100.0f, 0.1f }, 85.0f, pctText, "%"));
                l.add (floatParam ("bite", "Bite", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("bore", "Bore", { 0.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int)
                {
                    return v < 2.0f ? juce::String ("straight") : v > 98.0f ? juce::String ("cone") : juce::String (v, 1) + " % cone";
                }, "%"));
                l.add (floatParam ("bell", "Bell", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("glide", "Glide", juce::NormalisableRange<float> (0.0f, 400.0f, 0.1f, 0.5f), 18.0f,
                                   [] (float v, int) { return v < 0.5f ? juce::String ("none") : tonkori::numbers::upTo (v, 1) + " ms"; }, "ms"));
                l.add (floatParam ("air", "Air", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (boolParam ("blow", "Breath", false));
                return l;
            }
            /** Where the reed starts to speak, in Breath %, for the picture: Smith's small-signal estimate, the loop's gain
                at 1 (m = (1 / loss - offset) / 0.6), less 0.033 for the straight bore and plus 0.005 for the cone, as measured
                (tools: the self-test's group 161 measures each preset's own). */
            static float threshold (double bite01, double bore01)
            {
                const double m = (1.0 / lv::boreLoss - lv::offsetFor (bite01)) / 0.6;
                const double straightM = m - 0.033, coneM = m + 0.005;
                const double speaks = bore01 > 0.999 ? coneM : straightM;
                return (float) juce::jlimit (0.0, 100.0, (speaks - lv::mouthFor (0.0)) / (lv::mouthFor (1.0) - lv::mouthFor (0.0)) * 100.0);
            }

            std::array<juce::String, 4> faceIds() const override { return { "breath", "bite", "bore", "bell" }; }
            juce::StringArray lidIds() const override { return { "glide", "air", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "blow", "Breath", "Blows at full breath while you hold it: the note held, or the last one played; let go and the breath is the keys' again (or stops)",
                           'b', breathOffSeconds + 0.12, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t { { "The reed's stiffness", "", 1.0, 0.03, true } };
                return t;
            }

            double getTailLengthSeconds() const override { return 0.5; }

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                return { shownMouth.load(), shownLevel.load(), shownHz.load(), (double) soundingVoices() };
            }
            /** The hand's own breath: 1 while held; let go, what is left of the breath it added over the keys'. */
            double handActivity (int) const override { return blowing.load() ? 1.0 : handBreath.load(); }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            static constexpr double breathOnSeconds = 0.025, breathOffSeconds = 0.06;

            void prepareInstrument (double rate, int) override
            {
                fs = rate;
                straight.prepare (rate); cone.prepare (rate);
                resetInstrument();
            }

            void resetInstrument() override
            {
                straight.clear(); cone.clear();
                heldCount = 0;
                mouth = 0.0; hzNow = targetHz = 261.6255653; lastNote = 60; counter = 0;
                blockX = blockY = 0.0; airLp = 0.0; noise = 0x5EEDu;
                retune (true);
            }

            void beginBlock (int) override
            {
                readControls();
                blowing.store (c.blow);
            }

            void voiceStart (int slot, int note, double velocity) override
            {
                readControls();
                removeHeld (slot);
                if (heldCount < (int) held.size()) held[(size_t) heldCount++] = slot;
                lastNote = note;
                attack = juce::jlimit (0.006, 0.04, 0.04 - 0.034 * velocity);
                targetHz = noteHz (voiceNote (slot));
                if (mouth < 1.0e-6) { hzNow = targetHz; retune (false); }     // a fresh breath starts on its note; a held one glides
            }

            void voiceRelease (int slot) override
            {
                removeHeld (slot);
                if (heldCount > 0) targetHz = noteHz (voiceNote (held[(size_t) heldCount - 1]));   // legato back to the one still held
            }

            bool voiceRender (int slot, double*, double*, int) override { return voiceGate (slot); }    // the pipe sounds in renderShared

            void voiceReset (int slot) override { removeHeld (slot); }

            void controlsMoved() override
            {
                if (heldCount > 0) targetHz = noteHz (voiceNote (held[(size_t) heldCount - 1]));
            }

            void renderShared (double* l, double* r, int n) override
            {
                const bool on = heldCount > 0 || c.blow;
                if (on && heldCount == 0) targetHz = noteHz ((double) lastNote);    // the hand alone: the last note played
                const double keys = heldCount > 0 ? lv::mouthFor (c.breath) : 0.0;
                const double target = c.blow ? lv::mouthFor (1.0) : keys;
                const double rise = 1.0 / (attack * fs), fall = 1.0 / (breathOffSeconds * fs);
                const double glideStep = c.glideMs < 0.5 ? 1.0 : 1.0 - std::exp (-(double) segment / (c.glideMs * 0.001 * fs));
                const double xStraight = std::cos (c.bore * juce::MathConstants<double>::halfPi), xCone = std::sin (c.bore * juce::MathConstants<double>::halfPi);
                const double offset = lv::offsetFor (c.bite), slope = lv::reedSlope * c.stiffness;
                double peak = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    if (++counter >= segment)
                    {
                        counter = 0;
                        if (std::abs (targetHz - hzNow) > 1.0e-9) { hzNow += glideStep * (targetHz - hzNow); retune (false); }
                    }
                    mouth = target > mouth ? std::min (target, mouth + rise) : std::max (target, mouth - fall);
                    double y = 0.0;
                    if (mouth > 0.0 || std::abs (straight.last) + std::abs (cone.last) > 1.0e-12)
                    {
                        if (xStraight > 1.0e-6) y += xStraight * straight.tick (mouth, offset, slope);
                        if (xCone > 1.0e-6) y += xCone * cone.tick (mouth, offset, slope);
                    }
                    // what leaves the bell: the pressure, its steady part blocked; and the air, under the tone and alone below it
                    const double out = y - blockX + 0.9995 * blockY; blockX = y; blockY = out;
                    noise = noise * 1664525u + 1013904223u;
                    const double n0 = (double) (noise >> 8) / 8388608.0 - 1.0;
                    airLp += 0.35 * (n0 - airLp);
                    const double air = c.air * 0.04 * (mouth / lv::mouthFor (1.0)) * (n0 - airLp);
                    const double v = 0.45 * out + air;
                    l[k] += v; r[k] += v;
                    peak = std::max (peak, std::abs (out));
                }
                shownMouth.store (mouth / lv::mouthFor (1.0));
                handBreath.store (std::max (0.0, mouth - keys) / lv::mouthFor (1.0));
                shownLevel.store (peak);
                shownHz.store (hzNow);
                publishWave();
            }

        private:
            double fs = 48000.0;
            lv::Pipe straight, cone;
            std::array<int, 2 * voicesMax> held {};      // the keys held, oldest first (no allocation on the audio thread)
            int heldCount = 0, lastNote = 60, counter = 0;
            double mouth = 0.0, attack = 0.02, hzNow = 261.6255653, targetHz = 261.6255653;
            double blockX = 0.0, blockY = 0.0, airLp = 0.0;
            std::uint32_t noise = 0x5EEDu;
            struct Controls { double breath = 0.85, bite = 0.5, bore = 0.0, bell = 0.5, glideMs = 18.0, air = 0.3, stiffness = 1.0; bool blow = false; } c;
            std::atomic<float>* breathP = nullptr, * biteP = nullptr, * boreP = nullptr, * bellP = nullptr, * glideP = nullptr, * airP = nullptr, * blowP = nullptr;
            std::atomic<bool> blowing { false };
            std::atomic<double> shownMouth { 0.0 }, shownLevel { 0.0 }, shownHz { 261.6255653 }, handBreath { 0.0 };
            std::array<std::atomic<float>, points> wave {};

            void removeHeld (int slot)
            {
                int w = 0;
                for (int i = 0; i < heldCount; ++i) if (held[(size_t) i] != slot) held[(size_t) w++] = held[(size_t) i];
                heldCount = w;
            }

            void readControls()
            {
                c.breath = (double) breathP->load() * 0.01;
                c.bite = (double) biteP->load() * 0.01;
                c.bore = (double) boreP->load() * 0.01;
                const double bell = (double) bellP->load() * 0.01;
                if (std::abs (bell - c.bell) > 1.0e-9) { c.bell = bell; retune (false); }
                c.glideMs = (double) glideP->load();
                c.air = (double) airP->load() * 0.01;
                c.blow = blowP->load() > 0.5f || midiHolds (0);
                c.stiffness = tolerance (0);
            }

            void retune (bool)
            {
                straight.tune (fs, hzNow, c.bell);
                cone.tune (fs, hzNow, c.bell);
            }

            /** The pressure standing in the bore now, from the reed to the bell (the straight pipe's, or the cone's). */
            void publishWave()
            {
                const auto& p = c.bore < 0.5 ? straight : cone;
                for (int i = 0; i < points; ++i)
                {
                    const int at = (p.pos + (int) ((double) i * p.length / points)) % std::max (1, p.length);
                    wave[(size_t) i].store ((float) p.line[(size_t) at], std::memory_order_relaxed);
                }
            }
        };

        //==============================================================================
        void Levanter::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const float bore = boreP->load() * 0.01f, bell = bellP->load() * 0.01f, breath = breathP->load();
            const double hz = shownHz.load();
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            const juce::String boreName = bore < 0.02f ? "straight bore: odd harmonics" : bore > 0.98f ? "cone: every harmonic" : "between straight and cone";
            g.drawText (boreName, juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth() - 160.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::mono (11.0f));
            g.drawText (juce::MidiMessage::getMidiNoteName ((int) std::lround (69.0 + 12.0 * std::log2 (hz / 440.0)), true, true, 4) + "  " + juce::String (hz, 1) + " Hz",
                        juce::Rectangle<float> (r.getRight() - 160.0f, r.getY(), 160.0f, 18.0f).toNearestInt(), juce::Justification::centredRight);

            auto body = r.withTrimmedTop (30.0f);
            auto meter = body.removeFromRight (54.0f);
            const float x0 = body.getX() + 30.0f, x1 = body.getRight() - 40.0f, yc = body.getCentreY();
            // the bore's outline: a cylinder's straight walls opening into a cone's as Bore turns, the bell at the end
            const float h0 = 10.0f, h1 = 10.0f + 26.0f * bore;
            juce::Path top, bottom;
            const int steps = 60;
            for (int i = 0; i <= steps; ++i)
            {
                const float u = (float) i / steps;
                float h = h0 + (h1 - h0) * u;
                const float flare = juce::jmax (0.0f, (u - 0.82f) / 0.18f);
                h += (8.0f + 22.0f * bell) * flare * flare;
                const float x = x0 + (x1 - x0) * u;
                if (i == 0) { top.startNewSubPath (x, yc - h); bottom.startNewSubPath (x, yc + h); }
                else { top.lineTo (x, yc - h); bottom.lineTo (x, yc + h); }
            }
            g.setColour (col::text);
            g.strokePath (top, juce::PathStrokeType (1.3f));
            g.strokePath (bottom, juce::PathStrokeType (1.3f));
            // the pressure standing in the bore now
            juce::Path wavePath;
            float most = 1.0e-6f;
            for (auto& w : wave) most = std::max (most, std::abs (w.load (std::memory_order_relaxed)));
            for (int i = 0; i < points; ++i)
            {
                const float u = (float) i / (points - 1);
                const float h = h0 + (h1 - h0) * u;
                const float x = x0 + (x1 - x0) * 0.82f * u;
                const float y = yc - 0.8f * h * wave[(size_t) i].load (std::memory_order_relaxed) / most;
                if (i == 0) wavePath.startNewSubPath (x, y); else wavePath.lineTo (x, y);
            }
            const double level = shownLevel.load();
            g.setColour (miniui::roleColour (2).withAlpha (level > 1.0e-4 ? 0.95f : 0.25f));
            g.strokePath (wavePath, juce::PathStrokeType (1.1f));
            // the reed at the mouth, and the breath going in
            const float m = (float) shownMouth.load();
            g.setColour (col::text);
            g.drawLine (x0 - 22.0f, yc - h0 + 2.0f, x0, yc - h0 + 2.0f + 4.0f * (1.0f - (float) std::min (1.0, level * 3.0)), 1.4f);
            g.setColour (miniui::roleColour (0).withAlpha (0.2f + 0.8f * m));
            for (int k = 0; k < 5; ++k)
            {
                const float y = yc - 6.0f + 3.0f * k;
                g.drawLine (body.getX(), y, body.getX() + 6.0f + 18.0f * m, y, 0.8f);
            }
            // Breath against the threshold where the reed speaks
            const auto gauge = meter.withTrimmedLeft (22.0f).reduced (0.0f, 4.0f);
            g.setColour (col::lineStrong);
            g.drawRect (gauge, 1.0f);
            const float fill = gauge.getHeight() * breath * 0.01f;
            g.setColour (miniui::roleColour (0).withAlpha (0.55f));
            g.fillRect (gauge.withTop (gauge.getBottom() - fill).reduced (2.0f, 0.0f));
            const float ty = gauge.getBottom() - gauge.getHeight() * threshold (biteP->load() * 0.01, bore) * 0.01f;
            g.setColour (col::text);
            g.drawLine (gauge.getX() - 6.0f, ty, gauge.getRight() + 2.0f, ty, 1.0f);
            g.setFont (tonkori::ui::mono (9.0f));
            g.drawText ("reed", juce::Rectangle<float> (meter.getX() - 8.0f, ty - 13.0f, 30.0f, 11.0f).toNearestInt(), juce::Justification::centredRight);
            g.drawText ("air", juce::Rectangle<float> (meter.getX() - 8.0f, ty + 2.0f, 30.0f, 11.0f).toNearestInt(), juce::Justification::centredRight);
        }
    }

    std::unique_ptr<Processor> makeLevanter() { return std::make_unique<Levanter>(); }
    Info levanterInfo()                       { return Levanter::info(); }
}
