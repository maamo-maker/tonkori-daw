#include "Instrument.h"
#include "FxProcessors.h"
#include "DrumlinDsp.h"

/*  Drumlin (Tonkori Miniatures, stage 2): eight drums from one membrane. The DSP is DrumlinDsp.h, the membrane
    DrumlinMembrane.h (generated). MIDI C1 to G1 (and each octave after) play drums 1 to 8; the eight hands are their
    pads. Each drum keeps its own Size, Bend, Rattle and Damp (automatable, saved); the face shows the chosen drum's
    four and moves them. The stage: the eight heads, each as large as its drum, ringing with the nodal lines of the
    mode loudest in it now. */

namespace tonkori::fx
{
    namespace
    {
        namespace dr = drumlin;
        namespace col = tonkori::ui::colours;

        constexpr const char* kinds[4] { "size", "bend", "rattle", "damp" };

        class Drumlin : public Instrument, private juce::AudioProcessorValueTreeState::Listener
        {
        public:
            static constexpr int voicesMax = 16;

            Drumlin() : Instrument (info(), layout(), voicesMax)
            {
                for (int d = 0; d < dr::drums; ++d)
                {
                    const auto n = juce::String (d + 1);
                    sizeP[(size_t) d] = rawPtr (("size" + n).toRawUTF8()); bendP[(size_t) d] = rawPtr (("bend" + n).toRawUTF8());
                    rattleP[(size_t) d] = rawPtr (("rattle" + n).toRawUTF8()); dampP[(size_t) d] = rawPtr (("damp" + n).toRawUTF8());
                    padP[(size_t) d] = rawPtr (("pad" + n).toRawUTF8());
                }
                hitP = rawPtr ("hit"); drumP = rawPtr ("drum");
                apvts.addParameterListener ("drum", this);
                for (auto* k : kinds)
                {
                    apvts.addParameterListener (k, this);
                    for (int d = 0; d < dr::drums; ++d) apvts.addParameterListener (juce::String (k) + juce::String (d + 1), this);
                }
            }
            ~Drumlin() override
            {
                apvts.removeParameterListener ("drum", this);
                for (auto* k : kinds)
                {
                    apvts.removeParameterListener (k, this);
                    for (int d = 0; d < dr::drums; ++d) apvts.removeParameterListener (juce::String (k) + juce::String (d + 1), this);
                }
            }

            static Info info()
            {
                Info i { "inst.drumlin", "Drumlin", Instrument::category, "Tonkori original", "Eight drums from one membrane" };
                i.kind = Info::Kind::instrument;
                i.libraryCategory = "Drums & Beats";
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            // the kit as it opens: a low drum, a snare, four toms, a small drum with a little rattle, a large one
            static constexpr std::array<float, dr::drums> kitSize   { 22.0f, 14.0f, 10.0f, 12.0f, 14.0f, 16.0f, 8.0f, 18.0f };
            static constexpr std::array<float, dr::drums> kitBend   { 1.5f, 0.5f, 3.0f, 3.0f, 2.5f, 2.0f, 1.0f, 1.0f };
            static constexpr std::array<float, dr::drums> kitRattle { 0.0f, 70.0f, 0.0f, 0.0f, 0.0f, 0.0f, 30.0f, 0.0f };
            static constexpr std::array<float, dr::drums> kitDamp   { 0.5f, 0.35f, 0.9f, 1.0f, 1.2f, 1.4f, 0.4f, 2.0f };

            static Layout layout()
            {
                Layout l;
                auto sizeText = [] (float v, int) { return juce::String (v, 1) + " in, " + tonkori::numbers::whole (dr::sizeToHz (v)) + " Hz"; };
                auto bendText = [] (float v, int) { return v < 0.05f ? juce::String ("none") : "+" + juce::String (v, 2) + " st at full"; };
                auto dampText = [] (float v, int) { return juce::String (v, 2) + " s"; };
                const juce::NormalisableRange<float> sizeR (6.0f, 28.0f, 0.1f), bendR (0.0f, 12.0f, 0.01f), rattleR (0.0f, 100.0f, 0.1f),
                                                     dampR (0.05f, 4.0f, 0.001f, 0.45f);
                // the face: the chosen drum's four
                l.add (floatParam ("size", "Size", sizeR, kitSize[0], sizeText, "in"));
                l.add (floatParam ("bend", "Bend", bendR, kitBend[0], bendText, "st"));
                l.add (floatParam ("rattle", "Rattle", rattleR, kitRattle[0], pctText, "%"));
                l.add (floatParam ("damp", "Damp", dampR, kitDamp[0], dampText, "s"));
                juce::StringArray drumNames;
                for (int d = 0; d < dr::drums; ++d) drumNames.add ("Drum " + juce::String (d + 1));
                l.add (choiceParam ("drum", "Drum", drumNames, 0));
                l.add (floatParam ("hit", "Hit point", { 0.0f, 100.0f, 0.1f }, 60.0f, [] (float v, int)
                {
                    return v < 3.0f ? juce::String ("centre") : v > 97.0f ? juce::String ("rim") : juce::String (v, 1) + " % out";
                }, "%"));
                // each drum's own
                for (int d = 0; d < dr::drums; ++d)
                {
                    const auto n = juce::String (d + 1);
                    l.add (floatParam ("size" + n, "Drum " + n + " size", sizeR, kitSize[(size_t) d], sizeText, "in"));
                    l.add (floatParam ("bend" + n, "Drum " + n + " bend", bendR, kitBend[(size_t) d], bendText, "st"));
                    l.add (floatParam ("rattle" + n, "Drum " + n + " rattle", rattleR, kitRattle[(size_t) d], pctText, "%"));
                    l.add (floatParam ("damp" + n, "Drum " + n + " damp", dampR, kitDamp[(size_t) d], dampText, "s"));
                }
                for (int d = 0; d < dr::drums; ++d) l.add (boolParam ("pad" + juce::String (d + 1), "Pad " + juce::String (d + 1), false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "size", "bend", "rattle", "damp" }; }
            juce::StringArray lidIds() const override { return { "drum", "hit", "exact" }; }
            std::vector<Hand> hands() const override
            {
                std::vector<Hand> h;
                for (int d = 0; d < dr::drums; ++d)
                    h.push_back ({ "pad" + juce::String (d + 1), "Pad " + juce::String (d + 1), "Hits drum " + juce::String (d + 1) + " firmly; it rings on as hit",
                                   (juce::juce_wchar) ('1' + d), 0.0, false });
                return h;
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "Drum 1's mode spread", "%", 0.0, 1.0, false }, { "Drum 2's mode spread", "%", 0.0, 1.0, false },
                    { "Drum 3's mode spread", "%", 0.0, 1.0, false }, { "Drum 4's mode spread", "%", 0.0, 1.0, false },
                    { "Drum 5's mode spread", "%", 0.0, 1.0, false }, { "Drum 6's mode spread", "%", 0.0, 1.0, false },
                    { "Drum 7's mode spread", "%", 0.0, 1.0, false }, { "Drum 8's mode spread", "%", 0.0, 1.0, false },
                };
                return t;
            }

            double getTailLengthSeconds() const override { return 8.0; }

            static int drumForNote (int note) { return ((note - dr::firstNote) % dr::drums + dr::drums) % dr::drums; }

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v;
                for (int d = 0; d < dr::drums; ++d) v.push_back (drumLevel[(size_t) d].load());
                v.push_back ((double) soundingVoices());
                return v;
            }
            double handActivity (int index) const override
            {
                return index >= 0 && index < dr::drums && padP[(size_t) index]->load() > 0.5f ? 1.0 : 0.0;
            }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            void prepareInstrument (double rate, int) override { fs = rate; for (auto& h : hits) h.clear(); }
            void resetInstrument() override { for (auto& h : hits) h.clear(); padWas.fill (false); hitsSoFar = 0; }

            void beginBlock (int) override
            {
                // the pads: pressed, a firm hit on its drum from this block's first sample
                for (int d = 0; d < dr::drums; ++d)
                {
                    const bool down = padP[(size_t) d]->load() > 0.5f;
                    if (down != padWas[(size_t) d]) handNote (dr::firstNote + d, down ? 0.8 : 0.0, down);
                    padWas[(size_t) d] = down;
                }
            }

            void voiceStart (int slot, int note, double velocity) override
            {
                const int d = drumForNote (note);
                auto& h = hits[(size_t) slot];
                h.start (fs, dr::sizeToHz ((double) sizeP[(size_t) d]->load()), tolerance (d) * 0.01, (double) hitP->load() * 0.01, velocity,
                         (double) bendP[(size_t) d]->load(), (double) dampP[(size_t) d]->load(), (double) rattleP[(size_t) d]->load() * 0.01,
                         0xC0FFEEu ^ (std::uint32_t) (++hitsSoFar * 2654435761u), noteHz (voiceNote (slot)) / noteHz (note));
                slotNoteNum[(size_t) slot] = note;
                slotDrum[(size_t) slot].store (d);
                const double pan = (d - 3.5) / 3.5 * 0.4;
                gainL[(size_t) slot] = std::cos ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
                gainR[(size_t) slot] = std::sin ((pan + 1.0) * juce::MathConstants<double>::pi * 0.25);
            }

            void voiceRelease (int) override {}      // a drum rings on as hit

            bool voiceRender (int slot, double* l, double* r, int n) override
            {
                auto& h = hits[(size_t) slot];
                const double gl = gainL[(size_t) slot], gr = gainR[(size_t) slot];
                double peak = 0.0;
                for (int k = 0; k < n; ++k)
                {
                    const double y = h.tick();
                    l[k] += y * gl; r[k] += y * gr;
                    peak = std::max (peak, std::abs (y));
                }
                return peak > 1.0e-9;
            }

            void voiceReset (int slot) override { hits[(size_t) slot].clear(); slotDrum[(size_t) slot].store (-1); }

            void controlsMoved() override
            {
                // the pitch wheel moves every sounding drum
                for (int i = 0; i < 2 * voicesMax; ++i)
                {
                    if (slotDrum[(size_t) i].load() < 0) continue;
                    auto& h = hits[(size_t) i];
                    h.pitchFactor = noteHz (voiceNote (i)) / noteHz (slotNoteNum[(size_t) i]);
                    h.setGlide();
                }
            }

            void renderShared (double*, double*, int) override
            {
                std::array<double, dr::drums> lv {};
                std::array<int, dr::drums> loud {};
                std::array<double, dr::drums> loudLevel {};
                std::array<double, dr::drums> glide {};
                for (int s = 0; s < 2 * voicesMax; ++s)
                {
                    const int d = slotDrum[(size_t) s].load (std::memory_order_relaxed);
                    if (d < 0) continue;
                    const auto& h = hits[(size_t) s];
                    lv[(size_t) d] = std::max (lv[(size_t) d], h.level (0));
                    glide[(size_t) d] = std::max (glide[(size_t) d], h.glideNow);
                    for (int k = 0; k < h.modes; ++k)
                        if (h.level (k) > loudLevel[(size_t) d]) { loudLevel[(size_t) d] = h.level (k); loud[(size_t) d] = k; }
                }
                for (int d = 0; d < dr::drums; ++d)
                {
                    drumLevel[(size_t) d].store (lv[(size_t) d], std::memory_order_relaxed);
                    drumMode[(size_t) d].store (loud[(size_t) d], std::memory_order_relaxed);
                    drumGlide[(size_t) d].store (glide[(size_t) d], std::memory_order_relaxed);
                }
            }

        private:
            double fs = 48000.0;
            std::array<dr::Hit, 2 * voicesMax> hits;
            std::array<double, 2 * voicesMax> gainL {}, gainR {};
            std::array<int, 2 * voicesMax> slotNoteNum {};
            std::array<std::atomic<int>, 2 * voicesMax> slotDrum {};
            std::array<std::atomic<float>*, dr::drums> sizeP {}, bendP {}, rattleP {}, dampP {}, padP {};
            std::atomic<float>* hitP = nullptr, * drumP = nullptr;
            std::array<bool, dr::drums> padWas {};
            std::uint32_t hitsSoFar = 0;
            bool syncing = false;

            std::array<std::atomic<double>, dr::drums> drumLevel {}, drumGlide {};
            std::array<std::atomic<int>, dr::drums> drumMode {};

            int chosen() const { return juce::jlimit (0, dr::drums - 1, juce::roundToInt (drumP->load())); }

            void setPlain (const juce::String& id, float plain)
            {
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
                    if (std::abs (rp->convertFrom0to1 (rp->getValue()) - plain) > 1.0e-6f) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
            }

            /** The face follows the chosen drum, and moves it: the drum's own values are the ones played. */
            void parameterChanged (const juce::String& id, float value) override
            {
                if (syncing) return;
                const juce::ScopedValueSetter<bool> guard (syncing, true);
                const int d = id == "drum" ? juce::jlimit (0, dr::drums - 1, juce::roundToInt (value)) : chosen();
                const auto n = juce::String (d + 1);
                if (id == "drum")
                {
                    for (auto* k : kinds) setPlain (k, apvts.getRawParameterValue (juce::String (k) + n)->load());
                    return;
                }
                for (auto* k : kinds)
                {
                    if (id == k) { setPlain (juce::String (k) + n, value); return; }
                    if (id == juce::String (k) + n) { setPlain (k, value); return; }
                }
            }
        };

        //==============================================================================
        void Drumlin::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const int sel = chosen();
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText ("Drum " + juce::String (sel + 1) + " on the face", juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth() - 140.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::mono (11.0f));
            g.drawText (juce::String (soundingVoices()) + " ringing", juce::Rectangle<float> (r.getRight() - 140.0f, r.getY(), 140.0f, 18.0f).toNearestInt(),
                        juce::Justification::centredRight);

            auto grid = r.withTrimmedTop (26.0f);
            const float cellW = grid.getWidth() / 4.0f, cellH = grid.getHeight() / 2.0f;
            for (int d = 0; d < dr::drums; ++d)
            {
                const auto cell = juce::Rectangle<float> (grid.getX() + (d % 4) * cellW, grid.getY() + (d / 4) * cellH, cellW, cellH).reduced (6.0f);
                const float inches = sizeP[(size_t) d]->load();
                const float maxR = std::min (cell.getWidth(), cell.getHeight() - 26.0f) * 0.5f;
                const float rad = maxR * (0.45f + 0.55f * (inches - 6.0f) / 22.0f);
                const auto ctr = juce::Point<float> (cell.getCentreX(), cell.getY() + maxR + 2.0f);
                const double lv = drumLevel[(size_t) d].load (std::memory_order_relaxed);
                const float glow = (float) juce::jlimit (0.0, 1.0, std::sqrt (lv / 0.06));
                const bool held = padP[(size_t) d]->load() > 0.5f;
                // the head, lit as it rings
                g.setColour (miniui::roleColour (d % 4).withAlpha (0.10f + 0.35f * glow));
                g.fillEllipse (juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (ctr));
                g.setColour (d == sel ? col::text : col::textDim);
                g.drawEllipse (juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (ctr), d == sel ? 1.8f : 1.0f);
                if (held) g.drawEllipse (juce::Rectangle<float> (2.0f * rad + 6.0f, 2.0f * rad + 6.0f).withCentre (ctr), 1.0f);
                // the loudest mode's nodal diameters and circles while it rings
                if (lv > 1.0e-5)
                {
                    const auto& m = dr::membrane()[(size_t) drumMode[(size_t) d].load (std::memory_order_relaxed)];
                    g.setColour (col::text.withAlpha (0.35f + 0.5f * glow));
                    for (int k = 0; k < m.diameters; ++k)
                    {
                        const float a = juce::MathConstants<float>::pi * ((float) k / m.diameters + 0.25f);
                        g.drawLine (ctr.x - rad * std::cos (a), ctr.y - rad * std::sin (a), ctr.x + rad * std::cos (a), ctr.y + rad * std::sin (a), 0.8f);
                    }
                    for (double c : m.nodes)
                    {
                        if (c < 0.0) break;
                        g.drawEllipse (juce::Rectangle<float> (2.0f * rad * (float) c, 2.0f * rad * (float) c).withCentre (ctr), 0.8f);
                    }
                }
                // the snares, when it has them: fine lines across its lower half
                const float rattle = rattleP[(size_t) d]->load() * 0.01f;
                if (rattle > 0.0f)
                {
                    g.setColour (col::textFaint.withAlpha (0.4f + 0.5f * rattle));
                    for (int k = -2; k <= 2; ++k)
                    {
                        const float x = ctr.x + k * rad * 0.18f;
                        const float h = std::sqrt (std::max (0.0f, rad * rad - (x - ctr.x) * (x - ctr.x)));
                        g.drawLine (x, ctr.y + h * 0.2f, x, ctr.y + h * 0.92f, 0.7f);
                    }
                }
                // its name, size and pitch; the glide while it bends
                g.setColour (d == sel ? col::text : col::textDim);
                g.setFont (tonkori::ui::mono (10.0f));
                const double glide = drumGlide[(size_t) d].load (std::memory_order_relaxed);
                const juce::String bendNow = lv > 1.0e-5 && glide > 1.0005 ? "  +" + juce::String (12.0 * std::log2 (glide), 2) + " st" : juce::String();
                g.drawText (juce::String (d + 1) + "  " + juce::String (inches, 1) + " in  " + tonkori::numbers::whole (dr::sizeToHz (inches)) + " Hz" + bendNow,
                            juce::Rectangle<float> (cell.getX(), cell.getBottom() - 14.0f, cell.getWidth(), 14.0f).toNearestInt(), juce::Justification::centred);
            }
        }
    }

    std::unique_ptr<Processor> makeDrumlin() { return std::make_unique<Drumlin>(); }
    Info drumlinInfo()                       { return Drumlin::info(); }
}
