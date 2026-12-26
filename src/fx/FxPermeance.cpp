#include "Miniature.h"
#include "FxProcessors.h"
#include "PermeanceDsp.h"

/*  Permeance (Tonkori Miniatures): a tape machine whose reels you hold. The DSP is PermeanceDsp.h; this is the
    processor and its stage: two reels turning at their true rates (the tape's speed over each pack's radius, so the
    full one slowly and the near-empty one fast), the tape between them over the heads. Drag a reel to scrub. */

namespace tonkori::fx
{
    namespace
    {
        namespace pm = permeance;
        namespace col = tonkori::ui::colours;

        juce::Point<float> reelCentre (juce::Rectangle<float> r, int which)
        {
            return { r.getCentreX() + (which == 0 ? -0.26f : 0.26f) * r.getWidth(), r.getY() + r.getHeight() * 0.44f };
        }
        float pxPerCm (juce::Rectangle<float> r) { return std::min (r.getHeight() * 0.40f, r.getWidth() * 0.22f) / 8.9f; }

        class Permeance : public Miniature
        {
        public:
            // a 7-inch reel: hub and packs, in cm
            static constexpr double hubCm = 3.0, fullCm = 8.0, takeCm = 4.6;

            Permeance() : Miniature (info(), layout())
            {
                speedP = rawPtr ("speed"); wearP = rawPtr ("wear"); levelP = rawPtr ("level"); mixP = rawPtr ("mix");
                brakeP = rawPtr ("brake"); reverseP = rawPtr ("reverse"); halfP = rawPtr ("half"); loopP = rawPtr ("loop"); loopLenP = rawPtr ("looplen");
            }

            static Info info()
            {
                Info i { "fx.permeance", "Permeance", Miniature::category, "Tonkori original",
                         "A tape machine whose reels you hold: speed, wear and how hard the tape is hit; brake it, reverse it, halve it, loop it" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("speed", "Speed", logRange ((float) pm::minSpeed, (float) pm::maxSpeed, 13.47f), 19.05f,
                                   [] (float v, int) { return juce::String (v, 2) + " cm/s"; }, "cm/s"));
                l.add (floatParam ("wear", "Wear", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("level", "Level", { -12.0f, 18.0f, 0.01f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (boolParam ("brake", "Brake", false));
                l.add (boolParam ("reverse", "Reverse", false));
                l.add (boolParam ("half", "Half", false));
                l.add (boolParam ("loop", "Loop", false));
                l.add (floatParam ("looplen", "Loop length", logRange (0.05f, 4.0f, 0.6f), 1.0f, [] (float v, int) { return juce::String (v, 2) + " s"; }, "s"));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "level", "wear", "speed", "mix" }; }
            juce::StringArray lidIds() const override { return { "looplen", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return {
                    { "brake", "Brake", "The reels coast to a stop in 0.8 s; let go and they spin back up in 0.25 s", 'b', 0.30, true },
                    { "reverse", "Reverse", "The tape runs backwards from where it is, at its speed", 'r', 0.03, true },
                    { "half", "Half", "The tape at half speed: one octave down", 'h', 0.03, true },
                    { "loop", "Loop", "The last stretch (Loop length, under the lid) round and round", 'l', 0.03, true },
                };
            }
            const std::vector<mini::Tolerance>& tolerances() const override
            {
                static const std::vector<mini::Tolerance> t {
                    { "Wow rate", "Hz", pm::wowHz, 0.05, true },
                    { "Head bump at 19.05 cm/s", "Hz", pm::headBumpHz (19.05), 0.05, true },
                    { "Azimuth error", "arc-minutes", 0.0, 4.0, false },
                };
                return t;
            }
            juce::String serialSetsAlso() const override { return "where the wow and flutter start, the hiss and where the drop-outs fall"; }

            void prepareMiniature (double r, int, int ch) override
            {
                engine.prepare (r);
                late.assign ((size_t) std::max (ch, 2), std::vector<double> ((size_t) engine.latency(), 0.0));
                latePos.assign (late.size(), 0);
            }
            int currentLatency() const override { return engine.latency(); }
            void resetState() override { engine.reset(); }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                pm::Controls c;
                c.speed = juce::jlimit (pm::minSpeed, pm::maxSpeed, (double) speedP->load());
                c.wear = (double) wearP->load() * 0.01;
                c.levelDb = (double) levelP->load();
                c.mix = (double) mixP->load() * 0.01;
                c.brake = brakeP->load() > 0.5f || midiHolds (0); c.reverse = reverseP->load() > 0.5f || midiHolds (1);
                c.half = halfP->load() > 0.5f || midiHolds (2); c.loop = loopP->load() > 0.5f || midiHolds (3);
                c.scrubbing = scrubbing.load(); c.scrub = scrub.load();
                c.loopSeconds = (double) loopLenP->load();
                c.wowRate = tolerance (0);
                c.bumpScale = tolerance (1) / pm::headBumpHz (19.05);
                c.azimuthArcmin = tolerance (2);
                c.seed = seed();
                engine.setControls (c);
                engine.process (io.getWritePointer (0), ch > 1 ? io.getWritePointer (1) : nullptr, n);
                // channels past the pair: the input, as late as the pair
                for (int k = 2; k < ch; ++k) passLate (io, k, n);
                shownSpeed.store (engine.lastSpeed);
                shownFree.store (engine.lastActivity);
                shownWobble.store (engine.lastWobble);
                double pk = 0.0;
                for (int k = 0; k < ch; ++k) { const auto mm = io.findMinMax (k, 0, n); pk = std::max ({ pk, std::abs (mm.getStart()), std::abs (mm.getEnd()) }); }
                shownLevel.store (pk);
            }

            std::vector<double> stageNumbers() const override { return { shownSpeed.load(), shownFree.load(), shownWobble.load(), shownLevel.load(), (double) speedP->load() }; }
            double handActivity (int index) const override
            {
                const std::array<std::atomic<float>*, 4> ps { brakeP, reverseP, halfP, loopP };
                if (index < 0 || index >= 4) return 0.0;
                return ps[(size_t) index]->load() > 0.5f ? 1.0 : (shownFree.load() > 0.0 && index == 0 && std::abs (shownSpeed.load()) < 1.0 ? shownFree.load() : 0.0);
            }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double seconds) override;
            bool stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase) override;

        private:
            std::atomic<float>* speedP = nullptr, * wearP = nullptr, * levelP = nullptr, * mixP = nullptr, * brakeP = nullptr, * reverseP = nullptr,
                              * halfP = nullptr, * loopP = nullptr, * loopLenP = nullptr;
            pm::Engine engine;
            std::atomic<double> shownSpeed { 1.0 }, shownFree { 0.0 }, shownWobble { 0.0 }, shownLevel { 0.0 };
            std::atomic<bool> scrubbing { false };
            std::atomic<double> scrub { 0.0 };
            std::vector<std::vector<double>> late;
            std::vector<int> latePos;
            // the picture's own state (message thread)
            double angleL = 0.0, angleR = 0.0, lastClock = -1.0, dragAngle = 0.0, dragTime = 0.0;
            int dragReel = -1;

            void passLate (juce::AudioBuffer<double>& io, int k, int n)
            {
                if ((int) late.size() <= k) return;            // (prepared for the pair only: extra channels pass as they are)
                auto& line = late[(size_t) k];
                auto* d = io.getWritePointer (k);
                const int L = (int) line.size();
                int& p = latePos[(size_t) k];
                for (int i = 0; i < n; ++i) { const double x = d[i]; d[i] = line[(size_t) p]; line[(size_t) p] = x; p = (p + 1) % L; }
            }

        };

        void Permeance::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double seconds)
        {
            const auto r = area.reduced (14.0f, 10.0f);
            const double v = (double) speedP->load() * shownSpeed.load();          // the tape's speed now, cm/s
            const double dt = lastClock < 0.0 ? 0.0 : juce::jlimit (0.0, 0.1, seconds - lastClock);
            lastClock = seconds;
            // each reel turns at the tape's speed over its pack's radius
            angleL += dt * v / fullCm;
            angleR += dt * v / takeCm;
            const float s = pxPerCm (r);
            const auto cl = reelCentre (r, 0), cr = reelCentre (r, 1);

            auto reel = [&] (juce::Point<float> c, double packCm, double angle)
            {
                const float flange = 8.9f * s, pack = (float) packCm * s, hub = (float) hubCm * s;
                g.setColour (col::panel);
                g.fillEllipse (juce::Rectangle<float> (flange * 2, flange * 2).withCentre (c));
                g.setColour (col::lineStrong);
                g.drawEllipse (juce::Rectangle<float> (flange * 2, flange * 2).withCentre (c), 1.2f);
                g.setColour (col::trackColour (1).withMultipliedSaturation (0.6f).withMultipliedBrightness (0.55f));
                g.fillEllipse (juce::Rectangle<float> (pack * 2, pack * 2).withCentre (c));
                g.setColour (col::lane);
                g.fillEllipse (juce::Rectangle<float> (hub * 2, hub * 2).withCentre (c));
                // three windows in the flange, turning with the reel
                g.setColour (col::text.withAlpha (0.85f));
                for (int k = 0; k < 3; ++k)
                {
                    const float a = (float) angle + k * juce::MathConstants<float>::twoPi / 3.0f;
                    const auto p1 = c + juce::Point<float> (std::cos (a), std::sin (a)) * (hub * 0.45f);
                    const auto p2 = c + juce::Point<float> (std::cos (a), std::sin (a)) * (hub * 0.95f);
                    g.drawLine ({ p1, p2 }, 2.2f);
                }
                g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c));
            };
            reel (cl, fullCm, angleL);
            reel (cr, takeCm, angleR);

            // the tape: from the bottom of the full pack, over the heads, to the bottom of the small one
            const float headY = r.getBottom() - 26.0f;
            const auto headC = juce::Point<float> (r.getCentreX(), headY);
            g.setColour (col::trackColour (1).withMultipliedBrightness (0.8f));
            juce::Path tape;
            tape.startNewSubPath (cl.x - (float) fullCm * s * 0.15f, cl.y + (float) fullCm * s);
            tape.lineTo (headC.x - 60.0f, headY);
            tape.lineTo (headC.x + 60.0f, headY);
            tape.lineTo (cr.x + (float) takeCm * s * 0.15f, cr.y + (float) takeCm * s);
            g.strokePath (tape, juce::PathStrokeType (2.0f));
            // three heads: erase, record, play
            g.setFont (tonkori::ui::font (9.5f, true));
            const char* heads[] { "E", "R", "P" };
            for (int k = 0; k < 3; ++k)
            {
                auto h = juce::Rectangle<float> (16.0f, 14.0f).withCentre ({ headC.x - 34.0f + 34.0f * k, headY + 9.0f });
                g.setColour (col::lineStrong);
                g.fillRoundedRectangle (h, 2.0f);
                g.setColour (col::text);
                g.drawText (heads[k], h.toNearestInt(), juce::Justification::centred);
            }
            // what the machine is doing, written between the reels
            const auto words = permeanceWords (area);
            auto write = [&] (size_t k, const juce::String& t, juce::Colour c, juce::Font f, int lines = 1)
            {
                g.setColour (c);
                g.setFont (f);
                g.drawFittedText (t, words[k].toNearestInt(), juce::Justification::centred, lines, 0.8f);
            };
            write (0, juce::String ((double) speedP->load(), 2) + " cm/s", col::text, tonkori::ui::fontMedium (14.0f));
            const double wear = (double) wearP->load() * 0.01;
            write (1, "wow and flutter " + juce::String (pm::wowFlutterRms (wear) * 100.0, 3) + " % rms", col::textDim, tonkori::ui::font (11.5f));
            write (2, "hiss " + (wear <= 0.0 ? juce::String ("none") : tonkori::numbers::whole (pm::hissDb (wear)) + " dBFS"), col::textDim, tonkori::ui::font (11.5f));
            write (3, "tape " + juce::String (v, 2) + " cm/s", col::textFaint, tonkori::ui::font (11.0f));
            juce::StringArray state;
            if (brakeP->load() > 0.5f) state.add ("BRAKE");
            if (reverseP->load() > 0.5f) state.add ("REVERSE");
            if (halfP->load() > 0.5f) state.add ("HALF");
            if (loopP->load() > 0.5f) state.add ("LOOP");
            if (scrubbing.load()) state.add ("SCRUB");
            write (4, state.joinIntoString ("  "), col::text, tonkori::ui::font (12.0f, true), 2);
        }

        bool Permeance::stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase)
        {
            const auto r = area.reduced (14.0f, 10.0f);
            const float s = pxPerCm (r);
            const auto pos = e.position;
            if (phase == 0)
            {
                dragReel = -1;
                for (int k = 0; k < 2; ++k)
                    if (pos.getDistanceFrom (reelCentre (r, k)) < 8.9f * s) dragReel = k;
                if (dragReel < 0) return false;
                const auto c = reelCentre (r, dragReel);
                dragAngle = std::atan2 (pos.y - c.y, pos.x - c.x);
                dragTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
                scrub.store (0.0);
                scrubbing.store (true);
                return true;
            }
            if (dragReel < 0) return false;
            if (phase == 1)
            {
                const auto c = reelCentre (r, dragReel);
                const double a = std::atan2 (pos.y - c.y, pos.x - c.x);
                double da = a - dragAngle;
                if (da > mini::pi) da -= mini::twoPi;
                if (da < -mini::pi) da += mini::twoPi;
                const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
                const double dt = std::max (0.005, now - dragTime);
                const double cmPerSecond = da / dt * (dragReel == 0 ? fullCm : takeCm);
                const double target = juce::jlimit (-4.0, 4.0, cmPerSecond / std::max (1.0, (double) speedP->load()));
                scrub.store (0.6 * scrub.load() + 0.4 * target);
                dragAngle = a; dragTime = now;
                return true;
            }
            scrubbing.store (false);
            scrub.store (0.0);
            dragReel = -1;
            return true;
        }
    }

    std::unique_ptr<Processor> makePermeance() { return std::make_unique<Permeance>(); }
    Info permeanceInfo()                       { return Permeance::info(); }

    std::vector<juce::Rectangle<float>> permeanceReels (juce::Rectangle<float> stage)
    {
        const auto r = stage.reduced (14.0f, 10.0f);
        const float d = 2.0f * 8.9f * pxPerCm (r);
        return { juce::Rectangle<float> (d, d).withCentre (reelCentre (r, 0)), juce::Rectangle<float> (d, d).withCentre (reelCentre (r, 1)) };
    }
    std::vector<juce::Rectangle<float>> permeanceWords (juce::Rectangle<float> stage)
    {
        const auto reels = permeanceReels (stage);
        auto c = juce::Rectangle<float>::leftTopRightBottom (reels[0].getRight() + 8.0f, reels[0].getCentreY() - 58.0f, reels[1].getX() - 8.0f, reels[0].getCentreY() + 58.0f);
        std::vector<juce::Rectangle<float>> w { c.removeFromTop (22.0f), c.removeFromTop (18.0f), c.removeFromTop (18.0f), c.removeFromTop (18.0f) };
        c.removeFromTop (4.0f);
        w.push_back (c.removeFromTop (34.0f));
        return w;
    }
}
