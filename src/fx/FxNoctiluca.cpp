#include "Miniature.h"
#include "FxProcessors.h"
#include "NoctilucaDsp.h"

/*  Noctiluca (Tonkori Miniatures): sixteen things that happen only while you hold them. The DSP is NoctilucaDsp.h;
    this is the processor and its stage: the last bar it kept, drawn as it passed, with where it is playing from now;
    and the sixteen pads, which glow while held, as the sea does where something moves through it. */

namespace tonkori::fx
{
    namespace
    {
        namespace nc = noctiluca;
        namespace col = tonkori::ui::colours;

        class Noctiluca : public Miniature
        {
        public:
            static constexpr int history = 400;      // the input's peak every 10 ms: 4 s

            Noctiluca() : Miniature (info(), layout())
            {
                rateP = rawPtr ("rate"); depthP = rawPtr ("depth"); toneP = rawPtr ("tone"); mixP = rawPtr ("mix");
                for (int p = 0; p < nc::padCount; ++p) padP[(size_t) p] = rawPtr (nc::padId (p));
            }

            static Info info()
            {
                Info i { "fx.noctiluca", "Noctiluca", Miniature::category, "Tonkori original",
                         "Sixteen things that happen only while you hold them, locked to the tempo: repeats, speeds, octaves, sweeps, a throw" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("rate", "Rate", { "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar" }, 2));
                l.add (floatParam ("depth", "Depth", { 0.0f, 100.0f, 0.1f }, 70.0f, pctText, "%"));
                l.add (floatParam ("tone", "Tone", { -100.0f, 100.0f, 0.1f }, 0.0f, [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("flat") : (v < 0 ? "darker " : "brighter ") + tonkori::numbers::upTo (std::abs (v), 1) + " %"; }, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                for (int p = 0; p < nc::padCount; ++p) l.add (boolParam (nc::padId (p), nc::padName (p), false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "depth", "tone", "rate", "mix" }; }
            juce::StringArray lidIds() const override { return { "exact" }; }
            std::vector<Hand> hands() const override
            {
                static const char* keys = "1234qwerasdfzxcv";
                static const char* what[] {
                    "Loops the last Rate", "Loops the last Rate at twice the speed", "Plays on at half the speed", "Plays backwards from here",
                    "Slows to a stop over two Rates", "Holds the last 60 ms as a sustained sound", "The last bar's sixteenths, in this instance's order",
                    "An octave down, in time", "An octave up, in time", "A lowpass closing over four Rates", "A highpass opening over four Rates",
                    "Ducks each Rate and lets it swell back", "Gates each Rate on and off", "Fewer bits and a lower rate", "Turns around the stereo field",
                    "Sends to an echo a Rate long while held; what was thrown echoes on" };
                std::vector<Hand> h;
                for (int p = 0; p < nc::padCount; ++p)
                    h.push_back ({ nc::padId (p), nc::padName (p), what[p], (juce::juce_wchar) keys[p], 0.01, p != nc::toss });
                return h;
            }
            const std::vector<mini::Tolerance>& tolerances() const override { static const std::vector<mini::Tolerance> t; return t; }
            juce::String serialSetsAlso() const override { return "the order Shuffle plays the bar's sixteen sixteenths in"; }
            bool handsOnStage() const override { return true; }

            void prepareMiniature (double r, int, int) override { engine.prepare (r); stepSamples = std::max (1, (int) std::lround (r * 0.01)); }
            void resetState() override { engine.reset(); }
            double getTailLengthSeconds() const override { return 8.0; }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                nc::Controls c;
                c.rate = juce::roundToInt (rateP->load());
                c.depth = (double) depthP->load() * 0.01;
                c.tone = (double) toneP->load() * 0.01;
                c.mix = (double) mixP->load() * 0.01;
                c.bpm = bpm();
                std::uint32_t mask = 0;
                for (int p = 0; p < nc::padCount; ++p) { c.held[(size_t) p] = padP[(size_t) p]->load() > 0.5f || midiHolds (p); if (c.held[(size_t) p]) mask |= 1u << p; }
                c.seed = seed();
                engine.setControls (c);
                int done = 0;
                while (done < n)
                {
                    const int m = std::min (n - done, stepSamples - phase);
                    for (int k = 0; k < std::min (ch, 2); ++k)
                    {
                        const auto mm = io.findMinMax (k, done, m);
                        peakNow = std::max ({ peakNow, std::abs (mm.getStart()), std::abs (mm.getEnd()) });
                    }
                    engine.process (io.getWritePointer (0) + done, ch > 1 ? io.getWritePointer (1) + done : nullptr, m);
                    done += m; phase += m;
                    if (phase >= stepSamples)
                    {
                        phase = 0;
                        const int at = (written.load (std::memory_order_relaxed) + 1) % history;
                        peaks[(size_t) at].store (peakNow, std::memory_order_relaxed);
                        peakNow = 0.0;
                        written.store (at, std::memory_order_release);
                    }
                }
                shown[0].store (engine.lastHead); shown[1].store (engine.lastLoop); shown[2].store (engine.lastStep);
                shown[3].store (engine.lastEngaged); shown[4].store ((double) mask);
            }

            std::vector<double> stageNumbers() const override
            {
                const int at = written.load();
                return { shown[0].load(), shown[1].load(), shown[2].load(), shown[3].load(), shown[4].load(), peaks[(size_t) at].load() };
            }
            /** Which are held, by a hand or by a note. */
            void tellFigure (std::array<float, 32>& to) const override { to.fill (0.0f); for (int k = 0; k < nc::padCount && k < 32; ++k) to[(size_t) k] = (float) handActivity (k); }
            double handHeardAfter (int index) const override { return index == nc::toss ? shown[2].load() : 0.0; }    // Throw: its echo, a Rate later
            double handActivity (int index) const override
            {
                if (index < 0 || index >= nc::padCount) return 0.0;
                return padP[(size_t) index]->load() > 0.5f || midiHolds (index) ? 1.0 : 0.0;
            }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;
            bool stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase) override;

        private:
            std::atomic<float>* rateP = nullptr, * depthP = nullptr, * toneP = nullptr, * mixP = nullptr;
            std::array<std::atomic<float>*, nc::padCount> padP {};
            nc::Engine engine;
            std::array<std::atomic<double>, 5> shown {};
            std::array<std::atomic<double>, history> peaks {};
            std::atomic<int> written { 0 };
            double peakNow = 0.0;
            int stepSamples = 480, phase = 0;
            // the pads' own state on the screen (message thread)
            std::array<bool, nc::padCount> latched {};
            int mouseHeld = -1;

            juce::Rectangle<float> padArea (juce::Rectangle<float> area) const
            {
                auto r = area.reduced (12.0f);
                return r.removeFromRight (std::min (r.getHeight(), r.getWidth() * 0.55f));
            }
            juce::Rectangle<float> padRect (juce::Rectangle<float> area, int p) const
            {
                const auto a = padArea (area);
                const float w = a.getWidth() / 4.0f, h = a.getHeight() / 4.0f;
                return juce::Rectangle<float> (a.getX() + (p % 4) * w, a.getY() + (p / 4) * h, w, h).reduced (4.0f);
            }
        };

        void Noctiluca::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            // the last bar as it passed, the place it is playing from, the loop
            auto left = area.reduced (12.0f);
            left.removeFromRight (padArea (area).getWidth() + 14.0f);
            const double barSeconds = 4.0 * 60.0 / 120.0;     // drawn as 2 s: a bar at 120 BPM
            const int shownCount = (int) (barSeconds / 0.01);
            const int at = written.load (std::memory_order_acquire);
            auto wave = left.withTrimmedTop (26.0f).withTrimmedBottom (14.0f);
            g.setColour (col::panel);
            g.fillRoundedRectangle (wave, 4.0f);
            const float mid = wave.getCentreY();
            for (int k = 0; k < shownCount; ++k)
            {
                const int idx = (at - (shownCount - 1 - k) + history) % history;
                const float v = (float) std::min (1.0, peaks[(size_t) idx].load (std::memory_order_relaxed));
                const float x = wave.getX() + wave.getWidth() * (float) k / shownCount;
                g.setColour (col::textDim);
                g.drawVerticalLine ((int) x, mid - v * wave.getHeight() * 0.45f, mid + v * wave.getHeight() * 0.45f + 1.0f);
            }
            auto xBack = [&] (double secondsBack) { return wave.getRight() - (float) (secondsBack / barSeconds) * wave.getWidth(); };
            const double head = shown[0].load(), loop = shown[1].load(), engaged = shown[3].load();
            if (loop > 0.0)
            {
                g.setColour (miniui::roleColour (2).withAlpha (0.22f));
                const float x0 = xBack (head + loop), x1 = xBack (head);
                g.fillRect (juce::Rectangle<float> (std::min (x0, x1), wave.getY(), std::abs (x1 - x0), wave.getHeight()));
            }
            g.setColour (engaged > 0.0 ? col::text : col::textFaint);
            const float hx = xBack (head);
            g.drawVerticalLine ((int) hx, wave.getY(), wave.getBottom());
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText ("Rate " + tonkori::numbers::whole (shown[2].load() * 1000.0) + " ms" + (head > 0.0 ? "   playing from " + juce::String (head, 2) + " s back" : juce::String()),
                        juce::Rectangle<float> (left.getX(), left.getY(), left.getWidth(), 18.0f).toNearestInt(), juce::Justification::centredLeft);

            // the pads: each glows while held
            const auto mask = (std::uint32_t) shown[4].load();
            for (int p = 0; p < nc::padCount; ++p)
            {
                const auto rr = padRect (area, p);
                const bool lit = (mask >> p) & 1u;
                if (lit)
                {
                    juce::ColourGradient glow (miniui::roleColour (1).withAlpha (0.55f), rr.getCentre(), miniui::roleColour (1).withAlpha (0.0f), rr.getCentre().translated (rr.getWidth() * 0.75f, 0.0f), true);
                    g.setGradientFill (glow);
                    g.fillRoundedRectangle (rr.expanded (5.0f), 9.0f);
                }
                g.setColour (lit ? col::text : col::panelHi);
                g.fillRoundedRectangle (rr, 6.0f);
                g.setColour (latched[(size_t) p] ? col::text : col::lineStrong);
                g.drawRoundedRectangle (rr, 6.0f, latched[(size_t) p] ? 1.8f : 1.0f);
                g.setColour (lit ? col::bg : col::textDim);
                g.setFont (tonkori::ui::font (11.0f, true));
                g.drawFittedText (nc::padName (p), rr.reduced (4.0f).toNearestInt(), juce::Justification::centred, 2);
                g.setColour (lit ? col::bg.withAlpha (0.6f) : col::textFaint);
                g.setFont (tonkori::ui::mono (9.0f));
                g.drawText (juce::String::charToString ((juce::juce_wchar) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) "1234qwerasdfzxcv"[p])),
                            rr.reduced (5.0f, 3.0f).toNearestInt(), juce::Justification::topRight);
            }
        }

        bool Noctiluca::stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase)
        {
            if (phase == 0)
            {
                for (int p = 0; p < nc::padCount; ++p)
                    if (padRect (area, p).contains (e.position))
                    {
                        if (e.mods.isShiftDown()) { latched[(size_t) p] = ! latched[(size_t) p]; hold (nc::padId (p), latched[(size_t) p]); return true; }
                        if (! latched[(size_t) p]) { hold (nc::padId (p), true); mouseHeld = p; }
                        return true;
                    }
                return false;
            }
            if (phase == 2 && mouseHeld >= 0)
            {
                if (! latched[(size_t) mouseHeld]) hold (nc::padId (mouseHeld), false);
                mouseHeld = -1;
                return true;
            }
            return mouseHeld >= 0;
        }
    }

    std::unique_ptr<Processor> makeNoctiluca() { return std::make_unique<Noctiluca>(); }
    Info noctilucaInfo()                       { return Noctiluca::info(); }
}
