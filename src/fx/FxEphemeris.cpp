#include "Miniature.h"
#include "FxProcessors.h"
#include "EphemerisDsp.h"

/*  Ephemeris (Tonkori Miniatures, stage 2): planets circle; a note sounds each time one crosses a line. A note tool:
    it sits before an instrument on a MIDI track and plays it. The keys held become planets, the lowest innermost;
    Year is the inner planet's period in bars; Spacing sets the others' periods (1, 1 + s, 1 + 2s, ...); Eccentricity
    swings each one fast near the sun and slow far from it; the Lines are where they sound. The timing is
    EphemerisDsp.h. Its audio passes through untouched. The stage: the orbits to scale (each one's size from its period
    by Kepler's third law), the sun at their focus, the Lines, and the planets where they are now. */

namespace tonkori::fx
{
    namespace
    {
        namespace ep = ephemeris;
        namespace col = tonkori::ui::colours;

        class Ephemeris : public Miniature
        {
        public:
            static constexpr int planetsMax = 12;

            Ephemeris() : Miniature (info(), layout())
            {
                yearP = rawPtr ("year"); spacingP = rawPtr ("spacing"); eccP = rawPtr ("ecc"); linesP = rawPtr ("lines");
                lengthP = rawPtr ("length"); nearP = rawPtr ("near"); holdP = rawPtr ("hold");
                bypassP = rawPtr ("bypass");
            }

            static Info info()
            {
                Info i { "note.ephemeris", "Ephemeris", "Instruments", "Tonkori original", "Planets circle; a note sounds each time one crosses a line" };
                i.hasInOut = false;             // notes have no level in or out, and the audio passes untouched (as Nomos)
                i.kind = Info::Kind::noteTool;
                i.width = faceWidth; i.height = faceHeight;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("year", "Year", juce::NormalisableRange<float> (0.25f, 16.0f, 0.25f, 0.5f), 1.0f, [] (float v, int)
                {
                    return tonkori::numbers::fixed (v, v < 1.0f ? 2 : (std::abs (v - std::round (v)) < 0.01f ? 0 : 2)) + (std::abs (v - 1.0f) < 0.01f ? " bar" : " bars");
                }, "bars"));
                l.add (floatParam ("spacing", "Spacing", { 0.0f, 2.0f, 0.01f }, 1.0f, [] (float v, int)
                {
                    return "1 : " + juce::String (1.0f + v, 2) + " : " + juce::String (1.0f + 2.0f * v, 2);
                }, {}));
                l.add (floatParam ("ecc", "Eccentricity", { 0.0f, 0.9f, 0.001f }, 0.3f, [] (float v, int) { return juce::String (v, 3); }, {}));
                l.add (floatParam ("lines", "Lines", { 1.0f, 12.0f, 1.0f }, 4.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)); }, {}));
                l.add (floatParam ("length", "Length", juce::NormalisableRange<float> (10.0f, 2000.0f, 0.1f, 0.4f), 120.0f,
                                   [] (float v, int) { return tonkori::numbers::upTo (v, 1) + " ms"; }, "ms"));
                l.add (floatParam ("near", "Near and far", { 0.0f, 100.0f, 0.1f }, 30.0f, pctText, "%"));
                l.add (boolParam ("hold", "Hold", false));
                return l;
            }

            std::array<juce::String, 4> faceIds() const override { return { "year", "spacing", "ecc", "lines" }; }
            juce::StringArray lidIds() const override { return { "length", "near", "exact" }; }
            std::vector<Hand> hands() const override
            {
                return { { "hold", "Hold", "Keeps the planets circling when the keys lift; let go and those whose keys are up stop", 'h', 0.0, false } };
            }
            const std::vector<mini::Tolerance>& tolerances() const override { static const std::vector<mini::Tolerance> t; return t; }
            juce::String serialSetsAlso() const override { return "where each planet starts on its orbit"; }
            bool notesHoldHands() const override { return false; }      // here the notes are planets

            //==============================================================================
            std::vector<double> stageNumbers() const override
            {
                std::vector<double> v { (double) shownCount.load() };
                for (int k = 0; k < planetsMax; ++k) v.push_back (shownAnomaly[(size_t) k].load());
                return v;
            }
            /** How many; then ten angles, ten distances (the farthest is 1), ten flashes. */
            void tellFigure (std::array<float, 32>& to) const override { to.fill (0.0f); const int n = juce::jmin (10, shownCount.load()); to[0] = (float) n; double most = 1.0; for (int k = 0; k < n; ++k) most = juce::jmax (most, std::pow (shownRatio[(size_t) k].load(), 2.0 / 3.0)); for (int k = 0; k < n; ++k) { to[(size_t) (1 + k)] = (float) shownAnomaly[(size_t) k].load(); to[(size_t) (11 + k)] = (float) (std::pow (shownRatio[(size_t) k].load(), 2.0 / 3.0) / most); to[(size_t) (21 + k)] = (float) shownFlash[(size_t) k].load(); } }
            double handActivity (int) const override { return holdP->load() > 0.5f ? 1.0 : 0.0; }
            void drawStage (juce::Graphics& g, juce::Rectangle<float> area, double) override;

        protected:
            void prepareMiniature (double rate, int, int) override
            {
                fs = rate;
                kept.ensureSize (8192);
                resetState();
            }

            void resetState() override
            {
                count = 0;
                keysDown.fill (false);
                clock = 0;
                shownCount.store (0);
            }

            void render (juce::AudioBuffer<double>& io) override
            {
                const int n = io.getNumSamples();
                auto* midi = blockMidi();
                readControls();
                if (bypassP->load() > 0.5f)
                {
                    // bypassed: what sounds is let go, the planets go, and the keys reach the instrument as they came
                    if (count > 0 && midi != nullptr) for (int k = 0; k < count; ++k) if (planets[(size_t) k].offIn >= 0) midi->addEvent (juce::MidiMessage::noteOff (1, planets[(size_t) k].note), 0);
                    count = 0; keysDown.fill (false); holdWas = false;
                    publish();
                    return;
                }
                // the transport's tempo and metre, if it has them (120 and 4/4 otherwise)
                if (auto* ph = getPlayHead())
                    if (auto pos = ph->getPosition())
                    {
                        if (auto bpm = pos->getBpm()) if (*bpm > 1.0) tempo = *bpm;
                        if (auto ts = pos->getTimeSignature()) if (ts->numerator > 0 && ts->denominator > 0) beatsPerBar = ts->numerator * 4.0 / ts->denominator;
                    }
                kept.clear();
                int pos = 0;
                if (midi != nullptr)
                {
                    for (const auto meta : *midi)
                    {
                        const auto m = meta.getMessage();
                        const int at = juce::jlimit (0, n, meta.samplePosition);
                        if (m.isNoteOn() || m.isNoteOff())
                        {
                            if (at > pos) { advance (pos, at); pos = at; }
                            if (m.isNoteOn()) press (m.getNoteNumber(), m.getFloatVelocity(), at);
                            else lift (m.getNoteNumber(), at);
                        }
                        else kept.addEvent (m, at);       // the pitch wheel, controllers and the rest go on to the instrument
                    }
                }
                if (pos < n) advance (pos, n);
                if (holdWas && ! c.hold)
                    for (int k = count - 1; k >= 0; --k) if (! keysDown[(size_t) planets[(size_t) k].note]) remove (k, n - 1);
                holdWas = c.hold;
                if (midi != nullptr) { midi->clear(); midi->addEvents (kept, 0, n, 0); }
                clock += n;
                publish();
                juce::ignoreUnused (io);       // the audio passes through as it came
            }

        private:
            struct Planet
            {
                int note = 60;
                double velocity = 0.8, M = 0.0, step = 0.0;    // mean anomaly now, and per sample
                int offIn = -1;                                // samples until its sounding note is let go (-1: none)
                int nextLine = 0;
                bool justSounded = false;                      // sounded as its key went down, on the line it started on
            };

            double fs = 48000.0, tempo = 120.0, beatsPerBar = 4.0;
            std::array<Planet, planetsMax> planets {};
            int count = 0;
            std::array<bool, 128> keysDown {};
            juce::MidiBuffer kept;
            juce::int64 clock = 0;
            bool holdWas = false;
            int linesWas = 4;
            struct Controls { double year = 1.0, spacing = 1.0, ecc = 0.3, lengthMs = 120.0, nearFar = 0.3; int lines = 4; bool hold = false; } c;
            std::atomic<float>* yearP = nullptr, * spacingP = nullptr, * eccP = nullptr, * linesP = nullptr, * lengthP = nullptr, * nearP = nullptr, * holdP = nullptr, * bypassP = nullptr;
            std::atomic<int> shownCount { 0 };
            std::array<std::atomic<double>, planetsMax> shownAnomaly {}, shownRatio {}, shownFlash {};
            std::array<std::atomic<int>, planetsMax> shownNote {};

            void readControls()
            {
                c.year = (double) yearP->load();
                c.spacing = (double) spacingP->load();
                c.ecc = juce::jlimit (0.0, 0.9, (double) eccP->load());
                c.lines = juce::jlimit (1, 12, juce::roundToInt (linesP->load()));
                c.lengthMs = (double) lengthP->load();
                c.nearFar = (double) nearP->load() * 0.01;
                c.hold = holdP->load() > 0.5f || midiHolds (0);
            }

            /** The lines' mean anomalies: line j at true anomaly 2 pi j / L, the first through perihelion. */
            double lineMean (int j) const { return j == 0 ? 0.0 : ep::meanAt (ep::twoPi * j / c.lines, c.ecc); }

            void setSteps()
            {
                const double inner = c.year * beatsPerBar * 60.0 / tempo * fs;      // the inner planet's period, in samples
                for (int k = 0; k < count; ++k) planets[(size_t) k].step = ep::twoPi / (inner * ep::periodRatio (k, c.spacing));
            }

            /** The first line at or ahead of mean anomaly M. */
            int firstLineFrom (double M) const
            {
                for (int j = 0; j < c.lines; ++j) if (lineMean (j) >= M - 1.0e-12) return j;
                return 0;
            }

            void press (int note, double velocity, int at)
            {
                keysDown[(size_t) juce::jlimit (0, 127, note)] = true;
                for (int k = 0; k < count; ++k) if (planets[(size_t) k].note == note) { planets[(size_t) k].velocity = velocity; return; }
                if (count >= planetsMax) return;
                // a new planet: its place in the order by pitch, the lowest innermost
                int k = count;
                while (k > 0 && planets[(size_t) k - 1].note > note) { planets[(size_t) k] = planets[(size_t) k - 1]; --k; }
                Planet p;
                p.note = note; p.velocity = velocity;
                p.M = exact() ? 0.0 : ep::wrap (ep::pi * (1.0 + mini::bipolar (mini::hash (serial(), 300u + (std::uint64_t) note))));
                p.nextLine = firstLineFrom (p.M);
                planets[(size_t) k] = p;
                ++count;
                setSteps();
                // on a line as it starts (with Exact, at perihelion): it sounds at once
                auto& q = planets[(size_t) k];
                if (std::abs (lineMean (q.nextLine) - q.M) < 1.0e-12) { sound (k, at, at); q.nextLine = (q.nextLine + 1) % c.lines; q.justSounded = true; }
            }

            void lift (int note, int at)
            {
                keysDown[(size_t) juce::jlimit (0, 127, note)] = false;
                if (c.hold) return;
                for (int k = 0; k < count; ++k) if (planets[(size_t) k].note == note) { remove (k, at); return; }
            }

            void remove (int k, int at)
            {
                if (planets[(size_t) k].offIn >= 0) kept.addEvent (juce::MidiMessage::noteOff (1, planets[(size_t) k].note), at);
                for (int i = k; i + 1 < count; ++i) planets[(size_t) i] = planets[(size_t) i + 1];
                --count;
                setSteps();
            }

            /** Planet k sounds at sample `at` (its note-off owed counted from sample `from`), at mean anomaly M. */
            void sound (int k, int at, int from, double M = -1.0)
            {
                auto& p = planets[(size_t) k];
                if (p.offIn >= 0) { kept.addEvent (juce::MidiMessage::noteOff (1, p.note), at); p.offIn = -1; }
                // nearer the sun, louder, by Near and far (at perihelion r = 1 - e, at aphelion 1 + e)
                const double r = ep::radiusAt (ep::trueAt (M < 0.0 ? p.M : M, c.ecc), c.ecc);
                const double vel = juce::jlimit (0.05, 1.0, p.velocity * (1.0 + c.nearFar * (1.0 - r)));
                kept.addEvent (juce::MidiMessage::noteOn (1, p.note, (float) vel), at);
                p.offIn = (at - from) + juce::jmax (1, (int) std::lround (c.lengthMs * 0.001 * fs));
                shownFlash[(size_t) k].store (1.0);
            }

            /** The planets move from sample `from` to `to` of the block: each crossing sounds on the first sample at or
                after it, each note let go after its length (or as its planet next sounds). */
            void advance (int from, int to)
            {
                setSteps();
                if (c.lines != linesWas)
                {
                    for (int k = 0; k < count; ++k) planets[(size_t) k].nextLine = firstLineFrom (planets[(size_t) k].M);
                    linesWas = c.lines;
                }
                // a crossing a millionth of a sample late by rounding is on its sample: the same allowance where a note
                // is placed and where one already passed is skipped, so none is played twice or lost at a block's edge
                constexpr double late = 1.0e-6;
                for (int k = 0; k < count; ++k)
                {
                    auto& p = planets[(size_t) k];
                    const double base = p.M;               // the mean anomaly at sample `from`
                    double lastTarget = -1.0;
                    for (int guard = 0; guard < 512; ++guard)
                    {
                        double target = lineMean (p.nextLine);
                        if (lastTarget < 0.0)
                        {
                            while ((target - base) / p.step < -late) target += ep::twoPi;
                            if (p.justSounded && (target - base) / p.step < 0.5) target += ep::twoPi;   // the line it was pressed on
                        }
                        else { while (target <= lastTarget + 1.0e-12) target += ep::twoPi; }
                        const double t = (target - base) / p.step;          // samples after `from`
                        const int at = from + juce::jmax (0, (int) std::ceil (t - late));
                        if (at >= to) break;
                        if (p.offIn >= 0 && from + p.offIn <= at) { kept.addEvent (juce::MidiMessage::noteOff (1, p.note), from + p.offIn); p.offIn = -1; }
                        sound (k, juce::jmax (from, at), from, ep::wrap (target));
                        p.nextLine = (p.nextLine + 1) % c.lines;
                        lastTarget = target;
                    }
                    // the release owed within this stretch, or carried on
                    if (p.offIn >= 0)
                    {
                        if (from + p.offIn < to) { kept.addEvent (juce::MidiMessage::noteOff (1, p.note), from + p.offIn); p.offIn = -1; }
                        else p.offIn -= (to - from);
                    }
                    p.M = ep::wrap (base + p.step * (to - from));
                    p.justSounded = false;
                }
            }

            void publish()
            {
                shownCount.store (count);
                for (int k = 0; k < planetsMax; ++k)
                {
                    if (k < count)
                    {
                        shownAnomaly[(size_t) k].store (ep::trueAt (planets[(size_t) k].M, c.ecc));
                        shownRatio[(size_t) k].store (ep::periodRatio (k, c.spacing));
                        shownNote[(size_t) k].store (planets[(size_t) k].note);
                    }
                    shownFlash[(size_t) k].store (shownFlash[(size_t) k].load() * 0.8);
                }
            }
        };

        //==============================================================================
        void Ephemeris::drawStage (juce::Graphics& g, juce::Rectangle<float> area, double)
        {
            const auto r = area.reduced (18.0f, 12.0f);
            const double e = juce::jlimit (0.0, 0.9, (double) eccP->load());
            const int lines = juce::jlimit (1, 12, juce::roundToInt (linesP->load()));
            const int n = shownCount.load();
            g.setColour (col::text);
            g.setFont (tonkori::ui::fontMedium (14.0f));
            g.drawText (juce::String (n) + (n == 1 ? " planet, " : " planets, ") + juce::String (lines) + (lines == 1 ? " line" : " lines") + ", e " + juce::String (e, 2)
                            + (holdP->load() > 0.5f ? "  (held)" : ""),
                        juce::Rectangle<float> (r.getX(), r.getY(), r.getWidth(), 18.0f).toNearestInt(), juce::Justification::centredLeft);
            auto body = r.withTrimmedTop (26.0f);
            // the largest orbit fills the stage: semi-major axes go as period^(2/3) (Kepler's third law)
            double largest = 1.0;
            for (int k = 0; k < n; ++k) largest = std::max (largest, std::pow (shownRatio[(size_t) k].load(), 2.0 / 3.0));
            const float scale = (float) (std::min (body.getWidth() / (2.0 * (1.0 + e)), body.getHeight() / (2.0 * std::sqrt (1.0 - e * e))) * 0.92 / largest);
            const juce::Point<float> sun (body.getCentreX(), body.getCentreY());
            // the Lines: rays from the sun, the first through perihelion (to the right)
            g.setColour (col::lineStrong);
            for (int j = 0; j < lines; ++j)
            {
                const float a = (float) (ep::twoPi * j / lines);
                const float len = (float) (largest * (1.0 + e)) * scale;
                g.drawLine (sun.x, sun.y, sun.x + len * std::cos (a), sun.y - len * std::sin (a), j == 0 ? 1.2f : 0.8f);
            }
            g.setColour (miniui::roleColour (0));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (sun));
            for (int k = 0; k < n; ++k)
            {
                const double a = std::pow (shownRatio[(size_t) k].load(), 2.0 / 3.0);
                // the orbit: r(v) = a (1 - e^2) / (1 + e cos v), the sun at its focus
                juce::Path orbit;
                for (int i = 0; i <= 96; ++i)
                {
                    const double v = ep::twoPi * i / 96.0;
                    const float rr = (float) (a * ep::radiusAt (v, e)) * scale;
                    const float x = sun.x + rr * (float) std::cos (v), y = sun.y - rr * (float) std::sin (v);
                    if (i == 0) orbit.startNewSubPath (x, y); else orbit.lineTo (x, y);
                }
                g.setColour (col::textDim.withAlpha (0.7f));
                g.strokePath (orbit, juce::PathStrokeType (0.9f));
                const double v = shownAnomaly[(size_t) k].load();
                const float rr = (float) (a * ep::radiusAt (v, e)) * scale;
                const juce::Point<float> at (sun.x + rr * (float) std::cos (v), sun.y - rr * (float) std::sin (v));
                const float flash = (float) shownFlash[(size_t) k].load();
                g.setColour (miniui::roleColour (1 + k % 3));
                g.fillEllipse (juce::Rectangle<float> (6.0f + 6.0f * flash, 6.0f + 6.0f * flash).withCentre (at));
                g.setColour (col::text);
                g.setFont (tonkori::ui::mono (9.0f));
                g.drawText (juce::MidiMessage::getMidiNoteName (shownNote[(size_t) k].load(), true, true, 4),
                            juce::Rectangle<float> (at.x + 6.0f, at.y - 12.0f, 34.0f, 10.0f).toNearestInt(), juce::Justification::centredLeft);
            }
            if (n == 0)
            {
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::font (12.0f, false));
                g.drawText ("Hold keys: each becomes a planet", body.toNearestInt(), juce::Justification::centredBottom);
            }
        }
    }

    std::unique_ptr<Processor> makeEphemeris() { return std::make_unique<Ephemeris>(); }
    Info ephemerisInfo()                       { return Ephemeris::info(); }
}
