#include "Miniature.h"
#include "FxProcessors.h"
#include "PalimpsestDsp.h"

/*  Palimpsest (Tonkori Miniatures): it remembers the last minutes, recorded or not. The DSP is PalimpsestDsp.h; this is
    the processor (the memory's life: made, resized away from the audio, handed over, collected), Lift to Timeline,
    and its stage: the whole memory drawn as it was written, now at the right, with Back and Length on it. Drag along
    it to move Back. */

namespace tonkori::fx
{
    namespace
    {
        namespace ps = palimpsest;
        namespace col = tonkori::ui::colours;

        class Palimpsest : public Miniature, private juce::Timer
        {
        public:
            static constexpr int overviewSize = 18000;     // a peak every 100 ms: 30 minutes

            Palimpsest() : Miniature (info(), layout())
            {
                backP = rawPtr ("back"); lengthP = rawPtr ("length"); speedP = rawPtr ("speed"); mixP = rawPtr ("mix");
                loopP = rawPtr ("loop"); driftP = rawPtr ("drift"); memoryP = rawPtr ("memory");
                startTimerHz (4);
            }
            ~Palimpsest() override
            {
                stopTimer();
                delete engine.pending.exchange (nullptr);
                delete engine.retired.exchange (nullptr);
                delete engine.memory;
            }

            static Info info()
            {
                Info i { "fx.palimpsest", "Palimpsest", Miniature::category, "Tonkori original",
                         "It remembers the last minutes, recorded or not: wind Back to any of it, loop it, drift through it, lift it onto the timeline" };
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                juce::NormalisableRange<float> back (0.0f, 1800.0f);
                back.setSkewForCentre (30.0f);
                l.add (floatParam ("back", "Back", back, 0.0f, [] (float v, int) { return timeText ((double) v); }, "s"));
                l.add (floatParam ("length", "Length", logRange (0.05f, 30.0f, 2.0f), 2.0f, [] (float v, int) { return juce::String (v, v < 10.0f ? 2 : 1) + " s"; }, "s"));
                l.add (floatParam ("speed", "Speed", logRange (0.25f, 2.0f, 1.0f), 1.0f, [] (float v, int) { return juce::String (v, 2) + " x"; }, "x"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (boolParam ("loop", "Loop", false));
                l.add (boolParam ("drift", "Drift", false));
                l.add (floatParam ("memory", "Memory", { 2.0f, 30.0f, 1.0f }, 2.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " min"; }, "min"));
                return l;
            }

            static juce::String timeText (double s)
            {
                if (s < 60.0) return juce::String (s, s < 10.0 ? 2 : 1) + " s";
                const int m = (int) (s / 60.0);
                return juce::String (m) + " min " + tonkori::numbers::whole (s - 60.0 * m) + " s";
            }

            std::array<juce::String, 4> faceIds() const override { return { "back", "speed", "length", "mix" }; }
            juce::StringArray lidIds() const override { return { "memory", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return {
                    { "loop", "Loop", "Plays the stretch Length long that ends Back ago, round and round at Speed", 'l', 0.03, true },
                    { "drift", "Drift", "A slow drone out of fragments of the memory, chosen by this instance's serial", 'd', 0.06, true },
                };
            }
            const std::vector<mini::Tolerance>& tolerances() const override { static const std::vector<mini::Tolerance> t; return t; }
            juce::String serialSetsAlso() const override { return "which fragments of the memory Drift chooses"; }
            std::vector<Action> actions() override
            {
                return { { "lift", "Lift to Timeline", "Puts the stretch Length long that ends Back ago on this track as an audio clip, where it played (or at the insert marker)",
                           [this] { liftToTimeline(); } } };
            }

            void prepareMiniature (double r, int, int) override
            {
                engine.prepare (r);
                const auto want = samplesFor (memoryP->load(), r);
                if (engine.memory == nullptr || engine.memory->cap != want || r != madeAt)
                {
                    delete engine.pending.exchange (nullptr);
                    delete engine.memory;
                    engine.memory = new ps::Memory (want);
                    madeAt = r;
                }
            }
            void resetState() override { engine.reset(); }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;
                ps::Controls c;
                c.back = (double) backP->load();
                c.length = (double) lengthP->load();
                c.speed = (double) speedP->load();
                c.mix = (double) mixP->load() * 0.01;
                c.loop = loopP->load() > 0.5f || midiHolds (0);
                c.drift = driftP->load() > 0.5f || midiHolds (1);
                c.seed = seed();
                c.timeline = -1.0;
                if (auto* ph = getPlayHead())
                    if (auto pos = ph->getPosition())
                        if (pos->getIsPlaying())
                            if (auto t = pos->getTimeInSeconds()) c.timeline = *t;
                engine.setControls (c);
                // the overview: a peak every 100 ms
                const int step = std::max (1, (int) std::lround (rate() * 0.1));
                for (int i = 0; i < n; ++i)
                {
                    for (int k = 0; k < std::min (ch, 2); ++k) peakNow = std::max (peakNow, (float) std::abs (io.getSample (k, i)));
                    if (++phase >= step)
                    {
                        phase = 0;
                        const auto at = (overviewAt.load (std::memory_order_relaxed) + 1);
                        overview[(size_t) (at % overviewSize)].store (peakNow, std::memory_order_relaxed);
                        overviewAt.store (at, std::memory_order_release);
                        peakNow = 0.0f;
                    }
                }
                engine.process (io.getWritePointer (0), ch > 1 ? io.getWritePointer (1) : nullptr, n);
                shown[0].store (engine.lastBack); shown[1].store (engine.lastLoop); shown[2].store (engine.lastDrift);
            }

            /** What the window says the memory holds: the bytes it has, exactly. */
            double memoryBytes() const { return engine.memory != nullptr ? (double) engine.memory->bytes() : 0.0; }
            double heldSeconds() const { return engine.memory != nullptr ? (double) engine.memory->held() / std::max (1.0, rate()) : 0.0; }

            std::vector<double> stageNumbers() const override
            {
                return { shown[0].load(), shown[1].load(), shown[2].load(), memoryBytes(), heldSeconds(), (double) overview[(size_t) (overviewAt.load() % overviewSize)].load() };
            }
            void tellFigure (std::array<float, 32>& to) const override { to.fill (0.0f); for (size_t k = 0; k < 3; ++k) to[k] = (float) shown[k].load(); }      // (not how much it holds: that is the memory's, and the memory may be remade)
            double handActivity (int index) const override
            {
                if (index == 0) return loopP->load() > 0.5f || midiHolds (0) ? 1.0 : 0.0;
                if (index == 1) return driftP->load() > 0.5f || midiHolds (1) ? 1.0 : 0.0;
                return 0.0;
            }

            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;
            bool stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase) override;

            /** The stretch Lift to Timeline takes: Length long, ending Back ago; and where it played (negative: unknown). */
            juce::AudioBuffer<float> stretch (double& timeline) const
            {
                timeline = -1.0;
                auto* m = engine.memory;
                if (m == nullptr) return {};
                const auto now = m->count.load (std::memory_order_acquire);
                const double sr = rate();
                const auto held = std::min (now, m->cap) - (std::int64_t) (sr * 0.5);   // a margin from the oldest, which is being overwritten
                const auto back = std::min ((std::int64_t) std::llround ((double) backP->load() * sr), std::max<std::int64_t> (0, held));
                const auto len = std::min ((std::int64_t) std::llround ((double) lengthP->load() * sr), std::max<std::int64_t> (0, held - back));
                if (len <= 0) return {};
                const auto from = now - back - len;
                juce::AudioBuffer<float> b (ps::channels, (int) len);
                for (int c = 0; c < ps::channels; ++c)
                    for (std::int64_t k = 0; k < len; ++k) b.setSample (c, (int) k, (float) m->at (c, from + k));
                // where it played: the transport running, without a break, through the whole stretch
                const auto first = from / ps::markEvery, last = (from + len - 1) / ps::markEvery;
                const auto msz = (std::int64_t) m->marks.size();
                double t0 = m->marks[(size_t) (first % msz)];
                bool continuous = t0 >= 0.0 && from - first * ps::markEvery >= 0;
                for (auto k = first + 1; continuous && k <= last; ++k)
                {
                    const double t = m->marks[(size_t) (k % msz)];
                    continuous = t >= 0.0 && std::abs (t - (t0 + (double) ((k - first) * ps::markEvery) / sr)) < 1.0e-6 + 1.0 / sr;
                }
                if (continuous) timeline = t0 + (double) (from - first * ps::markEvery) / sr;
                return b;
            }

            void liftToTimeline()
            {
                double timeline = -1.0;
                const auto audio = stretch (timeline);
                if (audio.getNumSamples() == 0) { lastStatus = "Nothing to lift yet: Palimpsest has not heard that far back"; return; }
                if (auto& hook = liftToTimelineHook()) lastStatus = hook (*this, audio, rate(), timeline, "Palimpsest " + timeText ((double) backP->load()) + " back");
            }
            juce::String lastStatus;

        private:
            std::atomic<float>* backP = nullptr, * lengthP = nullptr, * speedP = nullptr, * mixP = nullptr, * loopP = nullptr, * driftP = nullptr, * memoryP = nullptr;
            ps::Engine engine;
            double madeAt = 0.0;
            std::array<std::atomic<double>, 3> shown {};
            std::array<std::atomic<float>, overviewSize> overview {};
            std::atomic<std::int64_t> overviewAt { 0 };
            float peakNow = 0.0f;
            int phase = 0;
            int dragging = 0;

            static std::int64_t samplesFor (float minutes, double sr) { return (std::int64_t) std::llround (juce::jlimit (2.0, 30.0, (double) juce::roundToInt (minutes)) * 60.0 * sr); }

            /** On the message thread: a Memory change built away from the audio; an old memory collected. */
            void timerCallback() override
            {
                delete engine.retired.exchange (nullptr);
                if (engine.memory == nullptr || rate() <= 0.0) return;
                const auto want = samplesFor (memoryP->load(), rate());
                const auto* waiting = engine.pending.load();
                const auto current = waiting != nullptr ? waiting->cap : engine.memory->cap;
                if (want == current) return;
                auto fresh = engine.memory->resized (want);
                delete engine.pending.exchange (fresh.release());
            }
        };

        void Palimpsest::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (14.0f, 10.0f);
            auto strip = r.withTrimmedTop (44.0f).withTrimmedBottom (24.0f);
            g.setColour (col::panel);
            g.fillRoundedRectangle (strip, 4.0f);
            const double held = heldSeconds();
            const double capSeconds = engine.memory != nullptr ? (double) engine.memory->cap / std::max (1.0, rate()) : 120.0;
            auto xBack = [&] (double s) { return strip.getRight() - (float) (s / capSeconds) * strip.getWidth(); };
            // the memory as it was written: one column per pixel, the loudest 100 ms in it
            const auto at = overviewAt.load (std::memory_order_acquire);
            const int width = (int) strip.getWidth();
            const double perPixel = capSeconds / width / 0.1;    // overview entries per pixel
            for (int px = 0; px < width; ++px)
            {
                const double secondsBack = (double) (width - 1 - px) / width * capSeconds;
                if (secondsBack > held) continue;
                float v = 0.0f;
                const auto first = at - (std::int64_t) (secondsBack / 0.1);
                for (int k = 0; k < std::max (1, (int) perPixel); ++k)
                {
                    const auto idx = first - k;
                    if (idx < 0 || at - idx >= overviewSize) break;
                    v = std::max (v, overview[(size_t) (idx % overviewSize)].load (std::memory_order_relaxed));
                }
                v = std::min (1.0f, v);
                g.setColour (col::textDim);
                g.drawVerticalLine ((int) strip.getX() + px, strip.getCentreY() - v * strip.getHeight() * 0.45f, strip.getCentreY() + v * strip.getHeight() * 0.45f + 1.0f);
            }
            // Back, and the stretch Length long that ends there
            const double back = (double) backP->load(), len = (double) lengthP->load();
            g.setColour (miniui::roleColour (2).withAlpha (0.25f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xBack (back + len), strip.getY(), xBack (back), strip.getBottom()));
            g.setColour (miniui::roleColour (0));
            g.drawVerticalLine ((int) xBack (shown[0].load()), strip.getY() - 6.0f, strip.getBottom() + 6.0f);
            if (shown[1].load() >= 0.0)
            {
                g.setColour (col::text);
                g.drawVerticalLine ((int) xBack (shown[1].load() / std::max (1.0, rate())), strip.getY(), strip.getBottom());
            }
            // the words
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText (back <= 0.0 ? juce::String ("Now") : timeText (back) + " back", juce::Rectangle<float> (r.getX(), r.getY(), 240.0f, 18.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (tonkori::ui::font (11.5f));
            g.drawText ("holds " + timeText (held) + " of " + timeText (capSeconds) + "   " + juce::String (memoryBytes() / 1.0e6, 1) + " MB"
                            + (shown[2].load() > 0.0 ? juce::String ("   DRIFT") : juce::String()) + (shown[1].load() >= 0.0 ? juce::String ("   LOOP") : juce::String()),
                        juce::Rectangle<float> (r.getX(), r.getY() + 20.0f, r.getWidth(), 16.0f).toNearestInt(), juce::Justification::centredLeft);
            if (lastStatus.isNotEmpty())
                g.drawText (lastStatus, juce::Rectangle<float> (r.getX(), r.getBottom() - 18.0f, r.getWidth(), 16.0f).toNearestInt(), juce::Justification::centredLeft);
            g.setColour (col::textFaint);
            g.setFont (tonkori::ui::mono (10.0f));
            g.drawText ("now", juce::Rectangle<float> (strip.getRight() - 40.0f, strip.getBottom() + 4.0f, 40.0f, 12.0f).toNearestInt(), juce::Justification::centredRight);
        }

        bool Palimpsest::stageMouse (const juce::MouseEvent& e, juce::Rectangle<float> area, int phase)
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter ("back"));
            if (p == nullptr) return false;
            const auto strip = area.reduced (14.0f, 10.0f).withTrimmedTop (44.0f).withTrimmedBottom (24.0f);
            if (phase == 0) { if (! strip.expanded (0.0f, 10.0f).contains (e.position)) return false; p->beginChangeGesture(); dragging = 1; }
            if (dragging == 0) return false;
            const double capSeconds = engine.memory != nullptr ? (double) engine.memory->cap / std::max (1.0, rate()) : 120.0;
            const double s = juce::jlimit (0.0, std::min (capSeconds, heldSeconds()), (strip.getRight() - e.position.x) / strip.getWidth() * capSeconds);
            p->setValueNotifyingHost (p->convertTo0to1 ((float) s));
            if (phase == 2) { p->endChangeGesture(); dragging = 0; }
            return true;
        }
    }

    std::unique_ptr<Processor> makePalimpsest() { return std::make_unique<Palimpsest>(); }
    Info palimpsestInfo()                       { return Palimpsest::info(); }
}
