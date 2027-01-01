#include "Fx64.h"
#include "FxProcessors.h"
#include "BenthosDsp.h"
#include "BenthosPanel.h"

/*  Rumbling in the Benthos (a Tonkori original): a piece of sea bed that answers. The sound strikes it, the ground carries the wave
    slowly to nine burrows, and in each somebody feels it and rumbles back. Where a burrow lies is when one hears it. The sound is
    BenthosDsp.h; this is the processor: its controls and the song's time. Its window is the sea bed itself, on a stand
    (BenthosFigure.h, BenthosPanel.h). */

namespace tonkori::fx
{
    namespace
    {
        namespace be = benthos;

        class Benthos : public Wide64
        {
        public:
            Benthos() : Wide64 (info(), layout()) {}

            static Info info()
            {
                Info i { "fx.benthos", "Rumbling in the Benthos", "Creative & Multi-FX", "Tonkori original",
                         "A piece of sea bed that answers: nine burrows rumble back at what strikes the ground, each when the wave gets to it" };
                i.width = benthos3d::Panel::width; i.height = benthos3d::Panel::height;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                auto level = [] (float v, int) { return v <= -59.95f ? juce::String ("Off") : dbText (v, 0); };
                auto ms = [] (float v, int) { return msText (v, 0); };
                auto metres = [] (float v, int) { return tonkori::numbers::fixed (v, 2) + " m"; };
                auto steps = [] (float v, int) { return (v > 0.0f ? "+" : "") + tonkori::numbers::upTo (v, 2) + " st"; };
                juce::StringArray time, every ("Its own"); for (auto* n : be::timeName) time.add (n); for (int k = 1; k < be::times; ++k) every.add (be::timeName[k]);
                // the ground
                l.add (floatParam ("own", "The sound itself", { -60.0f, 6.0f, 0.1f, 2.6f }, 0.0f, level, "dB"));
                l.add (floatParam ("ground", "The ground", { -60.0f, 12.0f, 0.1f, 2.4f }, -12.0f, level, "dB"));
                l.add (floatParam ("voices", "The rumbles", { -60.0f, 12.0f, 0.1f, 2.4f }, -3.0f, level, "dB"));
                l.add (floatParam ("shake", "Strikes", { -24.0f, 24.0f, 0.1f }, 0.0f, dbText, "dB"));
                l.add (floatParam ("soil", "Soil", { 0.0f, 100.0f, 0.1f }, 45.0f, [] (float v, int) { const auto s = be::Soil::of (v * 0.01); return juce::String (juce::roundToInt (s.c60)) + " m/s"; }));
                l.add (choiceParam ("time", "A ring is", time, 3));
                l.add (floatParam ("height", "Height of the ears", { -1.5f, 1.5f, 0.01f }, 0.0f, metres, "m"));
                l.add (floatParam ("apart", "Ears apart", { 0.0f, 4.0f, 0.01f }, 1.4f, metres, "m"));
                l.add (floatParam ("mono", "One ear below", { 20.0f, 200.0f, 0.1f }, 70.0f, [] (float v, int) { return v <= 20.05f ? juce::String ("Off") : hzText (v, 0); }, "Hz"));
                // the colony
                l.add (floatParam ("eager", "Eager", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("chorus", "Chorus", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (floatParam ("turns", "Take turns", { 0.0f, 100.0f, 0.1f }, 80.0f, pctText, "%"));
                l.add (floatParam ("give", "Give way", { 0.0f, 100.0f, 0.1f }, 60.0f, pctText, "%"));
                l.add (floatParam ("unasked", "Unasked", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (std::make_unique<FloatParam> (juce::ParameterID { "hour", 1 }, "Hour", juce::NormalisableRange<float> (0.0f, 24.0f, 0.01f), 18.25f,
                                                     juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { const int m = juce::roundToInt (v * 60.0f); return juce::String (m / 60) + ":" + juce::String (m % 60).paddedLeft ('0', 2); })
                                                                                         .withValueFromStringFunction ([] (const juce::String& s) { return (float) s.getIntValue() + (s.containsChar (':') ? s.fromFirstOccurrenceOf (":", false, false).getFloatValue() / 60.0f : s.getFloatValue() - (float) s.getIntValue()); })));
                l.add (floatParam ("colony", "Colony", { 1.0f, 99.0f, 1.0f }, 1.0f, [] (float v, int) { return "No. " + juce::String (juce::roundToInt (v)); }));
                // the voice
                l.add (floatParam ("pitch", "Pitch", logRange (20.0f, 200.0f, 60.0f), 55.0f, hzText, "Hz"));
                l.add (floatParam ("fall", "Falls", { 0.0f, 24.0f, 0.01f }, 2.0f, [] (float v, int) { return tonkori::numbers::upTo (v, 2) + " st"; }, "st"));
                l.add (floatParam ("length", "Length", logRange (30.0f, 2000.0f, 200.0f), 140.0f, ms, "ms"));
                l.add (floatParam ("gap", "Between", logRange (10.0f, 1000.0f, 120.0f), 120.0f, ms, "ms"));
                l.add (choiceParam ("gaps", "From one to the next", every, 3));
                l.add (floatParam ("count", "Rumbles", { 0.0f, 8.0f, 1.0f }, 0.0f, [] (float v, int) { const int n = juce::roundToInt (v); return n == 0 ? juce::String ("2 to 4") : juce::String (n); }));
                l.add (floatParam ("tube", "Tube", { 0.0f, 100.0f, 0.1f }, 50.0f, pctText, "%"));
                l.add (floatParam ("rattle", "Rattle", { 0.0f, 100.0f, 0.1f }, 20.0f, pctText, "%"));
                // where all is, metres from the middle
                const auto across = juce::NormalisableRange<float> (-0.5f * (float) be::wide, 0.5f * (float) be::wide, 0.0001f), along = juce::NormalisableRange<float> (-0.5f * (float) be::deep, 0.5f * (float) be::deep, 0.0001f);
                l.add (floatParam ("sx", "Where it strikes, across", across, source[0], metres, "m"));
                l.add (floatParam ("sy", "Where it strikes, back", along, source[1], metres, "m"));
                l.add (floatParam ("ex", "The ears, across", across, ears[0], metres, "m"));
                l.add (floatParam ("ey", "The ears, back", along, ears[1], metres, "m"));
                for (int b = 0; b < be::burrows; ++b)
                {
                    const juce::String name = "Burrow " + juce::String (b + 1); const auto at = lies (b);
                    l.add (floatParam (benthos3d::Bed::id (b, 0), name + ", across", across, at[0], metres, "m"));
                    l.add (floatParam (benthos3d::Bed::id (b, 1), name + ", back", along, at[1], metres, "m"));
                    l.add (floatParam (benthos3d::Bed::id (b, 2), name + ", voice", { -12.0f, 36.0f, 0.01f }, colony[(size_t) b].voice, steps, "st"));
                    l.add (boolParam (benthos3d::Bed::id (b, 3), name + ", somebody at home", colony[(size_t) b].home));
                }
                return l;
            }

            void prepare (double r, int maxBlock, int chans) override
            {
                rate_ = r; numCh = juce::jmin (chans, maxChannels); widen.prepare (numCh, 1, maxBlock);
                engine.set (asked (tempo())); engine.prepare (r, numCh); resetState();
            }
            void resetState() override { engine.set (asked (tempo())); engine.reset(); live.knocks.store (0); }
            double getTailLengthSeconds() const override
            {
                // the furthest way there is, the longest answer, and those that answer it
                const double u = be::secondsToRing (juce::roundToInt (v ("time")), 120.0), furthest = 2.0 * std::hypot (be::wide, be::deep), way = u > 0.0 ? furthest / be::ring * u : furthest / be::Soil::of (v ("soil") * 0.01).group (800.0);
                const double count = v ("count") > 0.5f ? (double) v ("count") : 4.0, says = 1.8 * v ("length") * 0.001 * count + count * 0.5; return juce::jmin (60.0, 2.0 + way + says * (1.0 + 0.06 * v ("chorus") + 0.04 * v ("turns")));
            }

            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || chans <= 0) return;
                const auto c = asked (tempo()); engine.set (c); live.unit.store ((float) c.unit, std::memory_order_relaxed);
                // (a burrow knocked at in the window)
                if (const int knocks = live.knocks.exchange (0); knocks != 0) for (int b = 0; b < be::burrows; ++b) if (knocks & (1 << b)) engine.knock (b);

                std::array<double*, maxChannels> at {}; for (int k = 0; k < chans; ++k) at[(size_t) k] = io.getWritePointer (k);
                const auto from = engine.time(); engine.saids = 0; engine.process (at.data(), chans, n);

                // for the window: what has begun, and how loud each is
                const double clock = live.clock.load (std::memory_order_relaxed);
                for (int k = 0; k < engine.saids; ++k) { const auto& s = engine.said[(size_t) k]; live.mark (clock + (s.at - (double) from) / rate_, s.who, (float) s.lasts, (float) s.loud); }
                const auto s = engine.state(); for (size_t b = 0; b < (size_t) be::burrows; ++b) live.loud[b].store ((float) s.sounding[b], std::memory_order_relaxed);
                live.clock.store (clock + n / rate_, std::memory_order_relaxed);
            }

            std::unique_ptr<juce::Component> createPanel() override { return std::make_unique<benthos3d::Panel> (*this, live); }
            be::State now() const { return engine.state(); }

            benthos3d::Live live;

        private:
            /** The colony it begins with: on which ring, in which direction from between weight and ears (degrees, 0 to the right, 90 to the back), how high a voice. */
            struct Lies { double ring, degrees; float voice; bool home; };
            static constexpr std::array<Lies, be::burrows> colony { { { 3, 205, 0.0f, true }, { 6, 158, 12.0f, true }, { 4, 62, 7.0f, true }, { 7, 35, 15.0f, true }, { 5, 242, 10.0f, true }, { 6, 334, 3.0f, true }, { 7, 214, -5.0f, false }, { 5, 308, 19.0f, false }, { 5, 118, 5.0f, false } } };
            static constexpr std::array<float, 2> source { -0.9f, 0.4359f }, ears { 0.9f, -0.4359f };      // (two metres: the ground itself is heard on the first ring)
            static std::array<float, 2> lies (int b)
            {
                const auto& c = colony[(size_t) b]; const double dx = std::cos (c.degrees * be::pi / 180.0), dy = std::sin (c.degrees * be::pi / 180.0); double a = 0.0, z = 12.0;
                for (int i = 0; i < 50; ++i) { const double m = 0.5 * (a + z); (be::way (source[0], source[1], ears[0], ears[1], m * dx, m * dy) < c.ring * be::ring ? a : z) = m; }
                return { (float) (a * dx), (float) (a * dy) };
            }
            double tempo() const { if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) return juce::jlimit (20.0, 400.0, *b); return 120.0; }
            be::Controls asked (double bpm) const
            {
                auto gain = [] (float db) { return db <= -59.95f ? 0.0 : std::abs (db) < 0.05f ? 1.0 : std::pow (10.0, db / 20.0); }; auto part = [this] (const char* id) { return v (id) * 0.01; };
                be::Controls c; c.own = gain (v ("own")); c.ground = gain (v ("ground")); c.voices = gain (v ("voices")); c.shake = gain (v ("shake")); c.soil = part ("soil"); c.unit = be::secondsToRing (juce::roundToInt (v ("time")), bpm);
                c.sourceX = v ("sx"); c.sourceY = v ("sy"); c.earsX = v ("ex"); c.earsY = v ("ey"); c.apart = v ("apart"); c.height = std::abs (v ("height")) < 0.005f ? 0.0 : v ("height"); c.monoUnder = v ("mono") <= 20.05f ? 1.0 : v ("mono");
                c.eager = part ("eager"); c.chorus = part ("chorus"); c.turns = part ("turns"); c.giveWay = part ("give"); c.unasked = part ("unasked"); c.hour = v ("hour"); c.colony = juce::roundToInt (v ("colony"));
                c.pitch = v ("pitch"); c.fall = v ("fall"); c.length = v ("length") * 0.001; const int gaps = juce::roundToInt (v ("gaps")); c.gap = gaps > 0 ? be::secondsToRing (gaps, bpm) : v ("gap") * 0.001; c.gapInTime = gaps > 0;
                c.count = juce::roundToInt (v ("count")); c.tube = part ("tube"); c.rattle = part ("rattle");
                for (int b = 0; b < be::burrows; ++b) { const auto k = (size_t) b; c.x[k] = v (benthos3d::Bed::id (b, 0)); c.y[k] = v (benthos3d::Bed::id (b, 1)); c.voice[k] = std::abs (v (benthos3d::Bed::id (b, 2))) < 0.005f ? 0.0 : v (benthos3d::Bed::id (b, 2)); c.home[k] = v (benthos3d::Bed::id (b, 3)) > 0.5f; }
                return c;
            }
            be::Engine engine; double rate_ = 48000.0;
        };
    }

    std::unique_ptr<Processor> makeBenthos() { return std::make_unique<Benthos>(); }
    Info benthosInfo() { return Benthos::info(); }
    bool benthosStateForTest (Processor& p, benthos::State& s) { auto* m = dynamic_cast<Benthos*> (&p); if (m == nullptr) return false; s = m->now(); return true; }
}
