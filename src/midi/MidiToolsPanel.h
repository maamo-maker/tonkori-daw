#pragma once
// MIDI editor, part 4: the panel at the editor's left: the selected notes (NotesPanel.h), the tools that transform notes and
// those that make them. Each tool shows its numbers as sliders, menus, steps to switch, a line to draw or chords to arrange,
// and by default is applied again at every change, each time in place of the last.

#include "midi/MidiEditorCore.h"
#include "midi/MidiTools12.h"
#include "midi/MidiTransforms.h"
#include "midi/NotesPanel.h"

namespace tonkori::midiedit
{
    /** One parameter of a tool: a slider; with choices a menu; with steps so many switches; joined, a box beside the one before. */
    struct ParamSpec
    {
        juce::String name;
        double min = 0, max = 1, value = 0, step = 0;
        juce::StringArray choices;           // a menu instead of a slider
        juce::String suffix;
        bool joined = false;
        int steps = 0;
    };

    /** A tool: its parameters and what it does with them to the notes in question (or into the time in question). */
    struct ToolSpec
    {
        juce::String name;
        std::vector<ParamSpec> params;
        std::function<void (EditorState&, const ToolSpec&)> run;
        bool generator = false;
        tonkori::midi::Curve curve;                          // a line to draw, when the tool has one
        int curveFrom = -1;                                  // the parameter whose choices are its presets
        std::vector<tonkori::midi::ChordCell> cells;         // chords to arrange, when it has them
        int cellsFrom = -1;
        double operator[] (size_t i) const { return params[i].value; }
        int at (size_t i) const { return (int) params[i].value; }
    };

    /** The notes a tool works on: those selected, else those that begin in the time selected, else all that are heard. */
    inline tonkori::midi::Notes toolNotes (EditorState& s, te::MidiClip& c)
    {
        tonkori::midi::Notes sel;
        for (auto* n : c.getSequence().getNotes()) if (s.isSelected (n)) sel.push_back (n);
        if (! sel.empty() || ! s.selected.empty()) return sel;
        auto r = tonkori::midi::heard (c);
        if (s.timeSel) r = *s.timeSel - tonkori::midi::contentStart (c);
        for (auto* n : tonkori::midi::allNotes (c)) if (tonkori::midi::start (n) >= r.getStart() - 1.0e-9 && tonkori::midi::start (n) < r.getEnd() - 1.0e-9) sel.push_back (n);
        return sel;
    }
    inline tonkori::midi::Notes toolNotes (EditorState& s) { return toolNotes (s, *s.clip); }
    /** The scale the tools step in, when one is set and shown. */
    inline const notes::Scale* toolScale (EditorState& s) { return s.scale.type != 0 && s.highlightScale ? &s.scale : nullptr; }

    inline const juce::StringArray& toolRates() { static const juce::StringArray a { "1/2", "1/4", "1/8", "1/16", "1/32", "1/8 triplet", "1/16 triplet" }; return a; }
    inline double toolRate (int i) { static const double b[] = { 2.0, 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 }; return b[juce::jlimit (0, 6, i)]; }

    inline std::vector<ToolSpec> transformTools()
    {
        namespace mt = tonkori::midi;
        using S = EditorState; using T = const ToolSpec;
        const ParamSpec seed { "Seed", 1, 99, 1, 1 };
        std::vector<ToolSpec> t;
        t.push_back ({ "Arpeggiate", { { "Style", 0, 17, 0, 1, mt::arpStyleNames() }, { "Rate", 0, 6, 3, 1, toolRates() }, { "Gate", 5, 200, 95, 1, {}, " %" },
                                       { "Distance", -24, 24, 12, 1 }, { "Times", 0, 8, 0, 1, {}, {}, true }, seed },
            [] (S& s, T& v)
            {
                mt::ArpOptions o; o.style = (mt::ArpStyle) v.at (0); o.rate = toolRate (v.at (1)); o.gate = v[2] / 100.0; o.repeats = v.at (4); o.seed = v.at (5);
                o.distance = v.at (3);
                mt::arpeggio (*s.clip, toolNotes (s), o, toolScale (s));
            } });
        t.push_back ({ "Chop", { { "Parts", 2, 64, 4, 1 }, { "Pattern: which parts sound", 0, 65535, 65535, 1, {}, {}, false, 8 }, { "Emphasis of the first", 0, 100, 0, 1, {}, " %" },
                                 { "First part longer", -100, 100, 0, 1, {}, " %" }, { "Variation", 0, 100, 0, 1, {}, " %" }, seed },
            [] (S& s, T& v)
            {
                mt::ChopOptions o; o.parts = v.at (0); o.patternLength = 8; o.on = (juce::uint32) v[1]; o.emphasis = v[2] / 100.0; o.stretch = v[3] / 100.0 * 2.0; o.variation = v[4] / 100.0; o.seed = v.at (5);
                const auto left = mt::chopInto (*s.clip, toolNotes (s), o);
                s.selected = { left.begin(), left.end() };
            } });
        t.push_back ({ "Connect", { { "Rate", 0, 6, 3, 1, toolRates() }, { "Spread", 0, 24, 0, 1 }, { "Density", 0, 100, 100, 1, {}, " %" }, { "Velocity", 10, 100, 80, 1, {}, " %" }, { "Tie", 0, 1, 0, 1, { "No", "Yes" } }, seed },
            [] (S& s, T& v)
            {
                mt::ConnectOptions o; o.rate = toolRate (v.at (0)); o.density = v[2] / 100.0; o.velocityScale = v[3] / 100.0; o.tie = v[4] > 0.5; o.seed = v.at (5);
                mt::connectSpread (*s.clip, toolNotes (s), o, v.at (1), s.scale);
            } });
        t.push_back ({ "Ornament", { { "Kind", 0, 3, 0, 1, { "Flam", "Grace notes from above", "Grace notes from below", "Grace notes at the pitch" } }, { "Notes", 1, 8, 1, 1 }, { "Apart", 0, 3, 1, 1, { "1/16", "1/32", "1/64", "1/128" } },
                                     { "Velocity", 10, 100, 60, 1, {}, " %" }, { "Chance", 0, 100, 100, 1, {}, " %" }, seed },
            [] (S& s, T& v)
            {
                static const double off[] = { 0.25, 0.125, 0.0625, 0.03125 };
                mt::OrnamentOptions o; o.kind = v.at (0) == 1 ? mt::OrnamentKind::graceAbove : v.at (0) == 2 ? mt::OrnamentKind::graceBelow : mt::OrnamentKind::flam;
                o.count = v.at (1); o.offset = off[v.at (2)]; o.velocityScale = v[3] / 100.0;
                if (const auto some = mt::ornamentSome (*s.clip, toolNotes (s), v[4] / 100.0, v.at (5)); ! some.empty()) mt::ornament (*s.clip, some, o, s.scale);
            } });
        t.push_back ({ "Quantize", { { "Grid", 0, (double) mt::grids().size() - 1, 4, 1, [] { juce::StringArray a; for (auto& g : mt::grids()) a.add (g.name); return a; }() },
                                     { "Amount", 0, 100, 100, 1, {}, " %" }, { "Swing", 0, 100, 0, 1, {}, " %" }, { "Ends too", 0, 1, 0, 1, { "No", "Yes" } } },
            [] (S& s, T& v)
            {
                mt::QuantiseOptions o; o.grid = mt::grids()[(size_t) v.at (0)].beats; o.strength = v[1] / 100.0; o.swing = v[2] / 100.0; o.ends = v[3] > 0.5;
                mt::quantise (*s.clip, toolNotes (s), o);
            } });
        t.push_back ({ "Recombine", { { "What", 0, 3, 0, 1, { "Pitch", "Length", "Velocity", "Position" } }, { "How", 0, 2, 0, 1, { "Rotate", "Mirror", "Shuffle" } }, { "Rotate by", -16, 16, 1, 1 },
                                      { "Rotate positions", 0, 1, 0, 1, { "From note to note", "By grid steps" } }, seed },
            [] (S& s, T& v)
            {
                if (v.at (0) == 3) mt::recombinePlaces (*s.clip, toolNotes (s), (mt::RecombineMode) v.at (1), v.at (2), v[3] > 0.5, s.grid(), v.at (4));
                else mt::recombine (*s.clip, toolNotes (s), (mt::Dimension) v.at (0), (mt::RecombineMode) v.at (1), v.at (2), v.at (4));
            } });
        t.push_back ({ "Span", { { "Mode", 0, 2, 0, 1, { "Legato", "Tenuto", "Staccato" } }, { "Length (tenuto)", 0.0625, 4.0, 0.5, 0.0625, {}, " beats" }, { "Fraction (staccato)", 5, 100, 40, 1, {}, " %" },
                                { "Variation", 0, 100, 0, 1, {}, " %" }, { "Overlap (legato)", -0.25, 0.25, 0, 0.01, {}, " beats" }, seed },
            [] (S& s, T& v)
            {
                mt::SpanOptions o; o.mode = (mt::SpanMode) v.at (0); o.length = v[1]; o.fraction = v[2] / 100.0; o.variation = v[3] / 100.0; o.offset = v[4]; o.seed = v.at (5);
                mt::spanLengths (*s.clip, toolNotes (s), o);
            } });
        t.push_back ({ "Strum", { { "Low notes later", -100, 100, 0, 1, {}, " ms" }, { "High notes later", -100, 100, 30, 1, {}, " ms" }, { "Tension", -100, 100, 0, 1, {}, " %" } },
            [] (S& s, T& v)
            {
                const double beat = s.edit.tempoSequence.getBpmAt (s.clip->getPosition().getStart()) / 60000.0;
                mt::strumEnds (*s.clip, toolNotes (s), v[0] * beat, v[1] * beat, v[2] / 100.0);
            } });
        t.push_back ({ "Time Warp", { { "Keep the length", 0, 1, 1, 1, { "No", "Yes" } }, { "Note ends too", 0, 1, 1, 1, { "No", "Yes" } }, { "Starts on the grid", 0, 1, 0, 1, { "No", "Yes" } } },
            [] (S& s, T& v)
            {
                mt::WarpOptions o; o.speed = v.curve; o.keepRange = v[0] > 0.5; o.ends = v[1] > 0.5; o.quantise = v[2] > 0.5 ? s.grid() : 0.0;
                mt::warpBySpeed (*s.clip, toolNotes (s), o);
            }, false, { { 0.0, 0.35 }, { 1.0, 0.65 } } });
        t.push_back ({ "Velocity Shaper", { { "Shape", 0, 6, 2, 1, mt::shapeNames() }, { "Low", 1, 127, 50, 1 }, { "High", 1, 127, 115, 1 }, { "Cycles", 1, 16, 1, 1 }, { "Rotate", 0, 100, 0, 1, {}, " %" },
                                            { "Each cycle", 0, 5, 0, 1, { "By the number of cycles", "1 beat", "2 beats", "1 bar", "2 bars", "4 bars" } } },
            [] (S& s, T& v)
            {
                const double b = s.barBeats(), every[] = { 0.0, 1.0, 2.0, b, b * 2.0, b * 4.0 };
                mt::velocityFrom (*s.clip, toolNotes (s), v.curve, v.at (1), v.at (2), v.at (3), v[4] / 100.0, every[v.at (5)]);
            }, false, mt::curveOf (mt::Shape::arch), 0 });
        t.push_back ({ "Chords", { { "Chord", 0, 4, 0, 1, mt::chordTypeNames() } }, [] (S& s, T& v) { mt::chordify (*s.clip, toolNotes (s), (mt::ChordType) v.at (0), s.scale); } });
        t.push_back ({ "Glide", { { "From: how far into the note", 0, 98, 50, 1, {}, " %" }, { "Curve", -100, 100, 0, 1, {}, " %" } },
            [] (S& s, T& v)
            {
                if (tonkori::expression::glide (*s.clip, toolNotes (s), v[0] / 100.0, (float) v[1] / 100.0f, s.um()) > 0) s.clip->setMPEMode (true);
            } });
        t.push_back ({ "Wave", { { "Of each note's", 0, 2, 0, 1, { "Bend", "Slide", "Pressure" } }, { "Wave", 0, 5, 0, 1, { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" } }, { "Rate", 0, 6, 3, 1, toolRates() },
                                 { "Amount", 0, 100, 40, 1, {}, " %" }, { "About", -100, 100, 0, 1, {}, " %" }, { "Grows in over", 0, 100, 30, 1, {}, " %" }, { "Dies away over", 0, 100, 0, 1, {}, " %" },
                                 { "Begins at", 0, 100, 0, 1, {}, " %" }, seed },
            [] (S& s, T& v)
            {
                namespace ex = tonkori::expression;
                ex::WaveOptions o; o.kind = v.at (0) == 0 ? ex::Kind::bend : v.at (0) == 1 ? ex::Kind::slide : ex::Kind::pressure;
                o.wave = (ex::Wave) v.at (1); o.beats = toolRate (v.at (2)); o.attack = v[5] / 100.0; o.decay = v[6] / 100.0; o.shift = v[7] / 100.0; o.seed = v.at (8);
                const bool bend = o.kind == ex::Kind::bend;
                o.amount = (float) v[3] / 100.0f * (bend ? 2.0f : 0.5f);                    // (a bend up to two semitones each way)
                o.base = bend ? (float) v[4] / 100.0f * 2.0f : 0.5f + (float) v[4] / 200.0f;
                ex::wave (toolNotes (s), o, s.um());
                s.clip->setMPEMode (true);
            } });
        t.push_back ({ "Humanize", { { "Timing", 0, 40, 10, 1, {}, " ms" }, { "Velocity", 0, 40, 10, 1 }, seed },
            [] (S& s, T& v)
            {
                const double bpm = s.edit.tempoSequence.getBpmAt (s.clip->getPosition().getStart());
                mt::humanise (*s.clip, toolNotes (s), v[0] / 1000.0 * bpm / 60.0, v.at (1), v.at (2));
            } });
        return t;
    }

    inline const std::vector<std::vector<int>>& progressions()
    {
        static const std::vector<std::vector<int>> p { { 1, 6, 4, 5 }, { 1, 5, 6, 4 }, { 2, 5, 1 }, { 6, 4, 1, 5 }, { 1, 4, 5, 4 }, { 1, 6, 3, 7 } };
        return p;
    }

    inline std::vector<ToolSpec> generateTools()
    {
        namespace mt = tonkori::midi;
        using S = EditorState; using T = const ToolSpec;
        // into the time selected, else the part heard
        auto range = [] (S& s) { return s.chosenTime().value_or (mt::heard (*s.clip)); };
        const ParamSpec seed { "Seed", 1, 99, 1, 1 };
        std::vector<ToolSpec> t;
        t.push_back ({ "Rhythm", { { "Pitch", 0, 127, 36, 1 }, { "Steps", 1, 16, 8, 1, {}, {}, true }, { "Pattern", 1, 32, 1, 1 }, { "Hits", 0, 16, 4, 1, {}, {}, true }, { "Shift", -16, 16, 0, 1, {}, {}, true }, { "Step", 0, 6, 3, 1, toolRates() },
                                   { "Split a step in two", 0, 100, 0, 1, {}, " %" }, { "Velocity", 1, 127, 80, 1 }, { "Accent", 1, 127, 112, 1, {}, {}, true }, { "Accent every", 0, 16, 4, 1 }, { "from step", 0, 15, 0, 1, {}, {}, true }, seed },
            [range] (S& s, T& v)
            {
                mt::PatternOptions o; o.pitch = v.at (0); o.steps = v.at (1); o.pattern = v.at (2); o.density = v.at (3); o.shift = v.at (4); o.rate = toolRate (v.at (5)); o.split = v[6] / 100.0;
                o.velocity = v.at (7); o.accent = v.at (8); o.accentEvery = v.at (9); o.accentFrom = v.at (10); o.seed = v.at (11);
                mt::pattern (*s.clip, range (s), o);
            }, true });
        t.push_back ({ "Seed", { { "Lowest", 0, 127, 60, 1 }, { "Highest", 0, 127, 72, 1, {}, {}, true }, { "Shortest", 0.0625, 4.0, 0.25, 0.0625, {}, " beats" }, { "Longest", 0.0625, 8.0, 1.0, 0.0625, {}, " beats" },
                                 { "Softest", 1, 127, 70, 1 }, { "Loudest", 1, 127, 110, 1, {}, {}, true }, { "Voices", 1, 4, 1, 1 }, { "Density", 0, 100, 50, 1, {}, " %" }, seed },
            [range] (S& s, T& v)
            {
                mt::SeedOptions o; o.low = (int) juce::jmin (v[0], v[1]); o.high = (int) juce::jmax (v[0], v[1]); o.minLength = juce::jmin (v[2], v[3]); o.maxLength = juce::jmax (v[2], v[3]);
                o.minVel = (int) juce::jmin (v[4], v[5]); o.maxVel = (int) juce::jmax (v[4], v[5]); o.seed = v.at (8); o.grid = s.grid();
                mt::seedVoices (*s.clip, range (s), o, v.at (6), v[7] / 100.0, s.scale);
            }, true });
        t.push_back ({ "Shape", { { "Shape", 0, 6, 2, 1, mt::shapeNames() }, { "Lowest", 0, 127, 60, 1 }, { "Highest", 0, 127, 79, 1, {}, {}, true }, { "Rate", 0, 6, 2, 1, toolRates() }, { "Density", 0, 100, 100, 1, {}, " %" },
                                  { "Tie", 0, 100, 0, 1, {}, " %" }, { "Jitter", 0, 100, 0, 1, {}, " %" }, { "Velocity", 1, 127, 100, 1 }, seed },
            [range] (S& s, T& v)
            {
                mt::LineOptions o; o.line = v.curve; o.low = v.at (1); o.high = v.at (2); o.rate = toolRate (v.at (3)); o.density = v[4] / 100.0; o.tie = v[5] / 100.0; o.jitter = v[6] / 100.0; o.velocity = v.at (7); o.seed = v.at (8);
                mt::melodyFrom (*s.clip, range (s), o, s.scale);
            }, true, mt::curveOf (mt::Shape::arch), 0 });
        std::vector<mt::ChordCell> first;
        for (int d : progressions()[0]) first.push_back ({ d });
        t.push_back ({ "Stacks", { { "Progression", 0, 5, 0, 1, { "I vi IV V", "I V vi IV", "ii V I", "vi IV I V", "I IV V IV", "i VI III VII (minor)" } }, { "Centre", 36, 84, 60, 1 }, { "Velocity", 1, 127, 96, 1, {}, {}, true } },
            [range] (S& s, T& v) { mt::progression (*s.clip, range (s), v.cells, v.at (1), v.at (2), s.scale); }, true, {}, -1, first, 0 });
        t.push_back ({ "Euclidean", { { "Voice 1: pitch, hits, turn", 0, 127, 36, 1 }, { "", 0, 32, 4, 1, {}, {}, true }, { "", 0, 31, 0, 1, {}, {}, true }, { "Voice 2", 0, 127, 38, 1 }, { "", 0, 32, 3, 1, {}, {}, true }, { "", 0, 31, 0, 1, {}, {}, true },
                                      { "Voice 3", 0, 127, 42, 1 }, { "", 0, 32, 7, 1, {}, {}, true }, { "", 0, 31, 0, 1, {}, {}, true }, { "Voice 4", 0, 127, 46, 1 }, { "", 0, 32, 0, 1, {}, {}, true }, { "", 0, 31, 0, 1, {}, {}, true },
                                      { "Steps", 2, 32, 16, 1 }, { "Step", 0, 6, 3, 1, toolRates() }, { "Velocity", 1, 127, 100, 1 } },
            [range] (S& s, T& v)
            {
                std::vector<mt::EuclidVoice> voices;
                for (size_t k = 0; k < 4; ++k) voices.push_back ({ v.at (k * 3), juce::jmin (v.at (12), v.at (k * 3 + 1)), v.at (12), v.at (k * 3 + 2), juce::jlimit (1, 127, v.at (14) - (int) k * 8) });
                mt::euclidean (*s.clip, range (s), voices, toolRate (v.at (13)));
            }, true });
        return t;
    }

    //==============================================================================
    /** A line drawn by its points: drag one, double-click to put one in or take one out. */
    class CurveBox : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        CurveBox() { setTooltip ("Drag a point. Double-click the line to add one, a point to take it out"); setComponentID ("tool.curve"); }
        std::function<void (bool ended)> onChange;
        void show (const tonkori::midi::Curve& c) { curve = c; repaint(); }
        const tonkori::midi::Curve& get() const { return curve; }

        void paint (juce::Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (colours::bg); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (colours::line); g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.drawHorizontalLine (getHeight() / 2, r.getX(), r.getRight());
            if (curve.empty()) return;
            juce::Path p;
            p.startNewSubPath (place ({ 0.0, tonkori::midi::valueOn (curve, 0.0) }));
            for (auto& q : curve) p.lineTo (place (q));
            p.lineTo (place ({ 1.0, tonkori::midi::valueOn (curve, 1.0) }));
            g.setColour (colours::accent);
            g.strokePath (p, juce::PathStrokeType (1.5f));
            for (size_t i = 0; i < curve.size(); ++i)
            {
                g.setColour ((int) i == over ? colours::text : colours::accent);
                g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (place (curve[i])));
            }
        }
        void mouseMove (const juce::MouseEvent& e) override { const int n = near (e.position); if (n != over) { over = n; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override { held = over = near (e.position); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (held < 0) return;
            auto [u, v] = value (e.position);
            const auto i = (size_t) held;
            // a point keeps its place among the others; the first and the last stay at the ends
            u = i == 0 ? curve.front().first : i + 1 == curve.size() ? curve.back().first : juce::jlimit (curve[i - 1].first + 0.001, curve[i + 1].first - 0.001, u);
            curve[i] = { u, v };
            repaint();
            if (onChange) onChange (false);
        }
        void mouseUp (const juce::MouseEvent&) override { if (std::exchange (held, -1) >= 0 && onChange) onChange (true); }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            held = -1;
            if (const int n = near (e.position); n > 0 && n + 1 < (int) curve.size()) curve.erase (curve.begin() + n);
            else if (n < 0) { const auto q = value (e.position); curve.insert (std::upper_bound (curve.begin(), curve.end(), q, [] (auto& a, auto& b) { return a.first < b.first; }), q); }
            repaint();
            if (onChange) onChange (true);
        }
        juce::Point<float> place (std::pair<double, double> q) const { return { 5.0f + (float) q.first * ((float) getWidth() - 10.0f), (float) getHeight() - 5.0f - (float) q.second * ((float) getHeight() - 10.0f) }; }

    private:
        std::pair<double, double> value (juce::Point<float> p) const
        {
            return { juce::jlimit (0.0, 1.0, (double) (p.x - 5.0f) / (getWidth() - 10.0)), juce::jlimit (0.0, 1.0, (double) ((float) getHeight() - 5.0f - p.y) / (getHeight() - 10.0)) };
        }
        int near (juce::Point<float> p) const
        {
            int best = -1; float d = 8.0f;
            for (size_t i = 0; i < curve.size(); ++i) if (const float q = place (curve[i]).getDistanceFrom (p); q < d) { d = q; best = (int) i; }
            return best;
        }
        tonkori::midi::Curve curve;
        int over = -1, held = -1;
    };

    /** Steps switched on and off: a press switches one, and a drag the others it crosses the same way. */
    class StepBox : public juce::Component
    {
    public:
        StepBox (int howMany, juce::uint32 start) : count (howMany), on (start) {}
        std::function<void (juce::uint32)> onChange;
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < count; ++i)
            {
                g.setColour (((on >> i) & 1u) ? colours::accent : colours::bg);
                g.fillRoundedRectangle (cell (i), 2.0f);
                g.setColour (colours::line);
                g.drawRoundedRectangle (cell (i), 2.0f, 1.0f);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override { const int i = at (e.position); set = ! ((on >> i) & 1u); put (i); }
        void mouseDrag (const juce::MouseEvent& e) override { put (at (e.position)); }
    private:
        int at (juce::Point<float> p) const { return juce::jlimit (0, count - 1, (int) (p.x / (float) getWidth() * (float) count)); }
        juce::Rectangle<float> cell (int i) const { const float w = (float) getWidth() / (float) count; return juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).reduced (1.0f); }
        void put (int i) { const auto was = on; if (set) on |= 1u << i; else on &= ~(1u << i); if (on != was) { repaint(); if (onChange) onChange (on); } }
        int count;
        juce::uint32 on;
        bool set = true;
    };

    /** Chords in a row: click one to change it below; + puts one in after it, - takes it out. */
    class ChordBox : public juce::Component
    {
    public:
        explicit ChordBox (std::vector<tonkori::midi::ChordCell>& c) : cells (c)
        {
            auto box = [this] (double lo, double hi, double step, const juce::String& tip, int places, std::function<void (tonkori::midi::ChordCell&, double)> f)
            {
                auto* n = boxes.add (new NumberBox (lo, hi, step, lo, {}, places));
                n->setTooltip (tip + " (drag, or double-click to type)");
                n->onValue = [this, f] (double v) { f (cells[(size_t) chosen], v); repaint(); if (onChange) onChange(); };
                addAndMakeVisible (n);
            };
            box (1, 7, 1, "Which degree of the scale the chord stands on", 0, [] (auto& k, double v) { k.degree = (int) v; });
            box (-3, 3, 1, "Inversion: which of its notes is the lowest", 0, [] (auto& k, double v) { k.inversion = (int) v; });
            box (0.25, 16, 0.25, "How many beats it lasts", 2, [] (auto& k, double v) { k.beats = v; });
            box (0, 4, 0.25, "How many beats late it begins", 2, [] (auto& k, double v) { k.late = v; });
            kind.addItemList (tonkori::midi::chordKindNames(), 1);
            kind.setWantsKeyboardFocus (false);
            kind.setTooltip ("What the chord is made of");
            kind.onChange = [this] { cells[(size_t) chosen].kind = kind.getSelectedItemIndex(); if (onChange) onChange(); };
            addAndMakeVisible (kind);
            for (auto* b : { &more, &less }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
            more.setTooltip ("Another chord after this one"); less.setTooltip ("Take this chord out");
            more.onClick = [this] { if (cells.size() >= 8) return; cells.insert (cells.begin() + chosen + 1, cells[(size_t) chosen]); ++chosen; read(); if (onChange) onChange(); };
            less.onClick = [this] { if (cells.size() <= 1) return; cells.erase (cells.begin() + chosen); chosen = juce::jmin (chosen, (int) cells.size() - 1); read(); if (onChange) onChange(); };
            read();
        }
        std::function<void()> onChange;
        void read()
        {
            chosen = juce::jlimit (0, juce::jmax (0, (int) cells.size() - 1), chosen);
            const auto& k = cells[(size_t) chosen];
            boxes[0]->set (k.degree, false); boxes[1]->set (k.inversion, false); boxes[2]->set (k.beats, false); boxes[3]->set (k.late, false);
            kind.setSelectedItemIndex (k.kind, juce::dontSendNotification);
            repaint();
        }
        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (28);
            less.setBounds (top.removeFromRight (22).reduced (1, 2)); more.setBounds (top.removeFromRight (22).reduced (1, 2));
            pads = top;
            r.removeFromTop (17);
            auto row = r.removeFromTop (22);
            const int w = (row.getWidth() - 9) / 4;
            for (auto* b : boxes) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (3); }
            r.removeFromTop (4);
            kind.setBounds (r.removeFromTop (22));
        }
        void paint (juce::Graphics& g) override
        {
            static const char* roman[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
            for (int i = 0; i < (int) cells.size(); ++i)
            {
                const auto c = pad (i);
                g.setColour (i == chosen ? colours::accent : colours::panelHi);
                g.fillRoundedRectangle (c, 3.0f);
                g.setColour (colours::line); g.drawRoundedRectangle (c, 3.0f, 1.0f);
                g.setColour (i == chosen ? colours::bg : colours::text);
                g.setFont (font (11.0f));
                g.drawText (roman[juce::jlimit (0, 6, cells[(size_t) i].degree - 1)], c, juce::Justification::centred);
            }
            g.setColour (colours::textDim);
            g.setFont (font (10.0f));
            static const char* names[] = { "Degree", "Invert", "Beats", "Late" };
            for (int i = 0; i < 4; ++i) g.drawText (names[i], boxes[i]->getBounds().translated (0, -15).withHeight (14), juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent& e) override { for (int i = 0; i < (int) cells.size(); ++i) if (pad (i).contains (e.position)) { chosen = i; read(); } }
        static constexpr int height = 93;

    private:
        juce::Rectangle<float> pad (int i) const { const float w = (float) pads.getWidth() / (float) juce::jmax (1, (int) cells.size()); return juce::Rectangle<float> ((float) pads.getX() + w * (float) i, (float) pads.getY(), w, (float) pads.getHeight()).reduced (1.0f, 2.0f); }
        std::vector<tonkori::midi::ChordCell>& cells;
        int chosen = 0;
        juce::Rectangle<int> pads;
        juce::OwnedArray<NumberBox> boxes;
        juce::ComboBox kind;
        juce::TextButton more { "+" }, less { "-" };
    };

    //==============================================================================
    /** The left panel: Notes, Transform, Generate. */
    class ToolsPanel : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit ToolsPanel (EditorState& st) : s (st), transforms (transformTools()), generators (generateTools()), firstTransforms (transforms), firstGenerators (generators)
        {
            for (auto [i, name] : std::vector<std::pair<int, const char*>> { { 0, "Notes" }, { 1, "Transform" }, { 2, "Generate" } })
            {
                auto* b = tabs.add (new juce::TextButton (name));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (31);
                b->setWantsKeyboardFocus (false);
                b->onClick = [this, i = i] { if (tabs[i]->getToggleState()) showTab (i); };         // (the one switched off is told of the click too)
                addAndMakeVisible (b);
            }
            tabs[0]->setToggleState (true, juce::dontSendNotification);
            toolBox.onChange = [this] { toolIndex = toolBox.getSelectedItemIndex(); rebuildParams(); };
            toolBox.setWantsKeyboardFocus (false);
            toolBox.setComponentID ("tool.which");
            addChildComponent (toolBox);
            addChildComponent (notes);
            view.setViewedComponent (&page, false);
            view.setScrollBarsShown (true, false);
            view.setScrollBarThickness (7);
            addChildComponent (view);
            apply.setComponentID ("tool.apply");
            apply.setTooltip ("Applies the tool (Cmd+Return)");
            apply.onClick = [this] { applyNow(); };
            autoApply.setClickingTogglesState (true);
            autoApply.setToggleState (autoOn, juce::dontSendNotification);
            autoApply.setComponentID ("tool.auto");
            autoApply.setTooltip ("Apply at every change, each time in place of the last. Turned off, what it last did is taken back");
            autoApply.onClick = [this]
            {
                autoOn = autoApply.getToggleState();
                if (! autoOn && standing()) { takeBack(); s.changed(); }
                previewName.clear();
            };
            reset.setComponentID ("tool.reset");
            reset.setTooltip ("The tool's numbers as they were at first");
            reset.onClick = [this]
            {
                current()[(size_t) toolIndex] = (tab == 1 ? firstTransforms : firstGenerators)[(size_t) toolIndex];
                rebuildParams (false);
                changedParam();
            };
            for (auto* b : { &apply, &autoApply, &reset }) { b->setWantsKeyboardFocus (false); addChildComponent (b); }
            s.addChangeListener (this);
            rebuild();
        }
        ~ToolsPanel() override { s.removeChangeListener (this); }

        void showTab (int which) { tab = which; tabs[which]->setToggleState (true, juce::dontSendNotification); rebuild(); }
        int getTab() const { return tab; }
        int timesBuilt = 0;                             // (for the tests: once for each click on a tab)
        void showTool (const juce::String& name)
        {
            for (int which : { 1, 2 })
                for (size_t i = 0; i < (which == 1 ? transforms : generators).size(); ++i)
                    if ((which == 1 ? transforms : generators)[i].name == name) { toolIndex = (int) i; showTab (which); return; }
        }
        ToolSpec& tool() { return current()[(size_t) toolIndex]; }
        /** A parameter by its place, as a hand on its control sets it. */
        void setParam (size_t i, double v) { tool().params[i].value = v; presetChosen (i); rebuildParams (false); changedParam(); }
        /** The Apply button, or Cmd and Return in the notes. */
        bool applyNow() { if (tab == 0) return false; runTool (autoOn); return true; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::lineStrong);
            g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 6);
            auto top = r.removeFromTop (22);
            const int w = top.getWidth() / 3;
            for (auto* b : tabs) b->setBounds (top.removeFromLeft (w).reduced (1, 0));
            r.removeFromTop (6);
            if (tab == 0) { notes.setBounds (r); return; }
            toolBox.setBounds (r.removeFromTop (24));
            auto b = r.removeFromBottom (26);
            reset.setBounds (b.removeFromLeft (54)); b.removeFromLeft (4);
            autoApply.setBounds (b.removeFromLeft (50)); b.removeFromLeft (4);
            apply.setBounds (b);
            r.removeFromBottom (6); r.removeFromTop (8);
            view.setBounds (r);
            layoutPage();
        }

        std::function<void()> onApplied;

    private:
        EditorState& s;
        std::vector<ToolSpec> transforms, generators;
        const std::vector<ToolSpec> firstTransforms, firstGenerators;
        juce::OwnedArray<juce::TextButton> tabs;
        int tab = 0, toolIndex = 0;
        static inline bool autoOn = true;
        juce::ComboBox toolBox;
        juce::TextButton apply { "Apply" }, autoApply { "Auto" }, reset { "Reset" };
        juce::Component page;
        juce::Viewport view;
        struct Cell { std::unique_ptr<juce::Label> name; std::unique_ptr<juce::Component> editor; int height = 22; bool joined = false; };
        std::vector<Cell> cells;
        CurveBox* curveBox = nullptr;
        ChordBox* chordBox = nullptr;
        NotesPanel notes { s };
        juce::String previewName;

        struct Snap { int p; double st, len; int v; };
        std::vector<Snap> previewSelection;

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (tab == 0) notes.refresh();
        }

        std::vector<ToolSpec>& current() { return tab == 1 ? transforms : generators; }

        void rebuild()
        {
            ++timesBuilt;
            previewName.clear();
            notes.setVisible (tab == 0);
            for (auto* c : std::initializer_list<juce::Component*> { &toolBox, &apply, &autoApply, &reset, &view }) c->setVisible (tab != 0);
            if (tab == 0) { notes.refresh(); resized(); repaint(); return; }
            toolBox.clear (juce::dontSendNotification);
            for (auto& t : current()) toolBox.addItem (t.name, toolBox.getNumItems() + 1);
            toolIndex = juce::jlimit (0, (int) current().size() - 1, toolIndex);
            toolBox.setSelectedItemIndex (toolIndex, juce::dontSendNotification);
            apply.setButtonText (tab == 2 ? "Generate" : "Apply");
            rebuildParams();
        }

        void presetChosen (size_t i)
        {
            auto& t = tool();
            if ((int) i == t.curveFrom) { t.curve = tonkori::midi::curveOf ((tonkori::midi::Shape) t.at (i)); if (curveBox != nullptr) curveBox->show (t.curve); }
            if ((int) i == t.cellsFrom)
            {
                t.cells.clear();
                for (int d : progressions()[(size_t) t.at (i)]) t.cells.push_back ({ d });
                if (chordBox != nullptr) chordBox->read();
            }
        }

        void rebuildParams (bool another = true)
        {
            curveBox = nullptr; chordBox = nullptr;
            cells.clear();
            if (another) previewName.clear();
            if (tab == 0) return;
            auto& t = tool();
            auto add = [this] (const juce::String& name, std::unique_ptr<juce::Component> c, int height, bool joined)
            {
                Cell cell;
                cell.name = std::make_unique<juce::Label> (juce::String(), name);
                cell.name->setFont (font (11.0f));
                cell.name->setColour (juce::Label::textColourId, colours::textDim);
                cell.editor = std::move (c); cell.height = height; cell.joined = joined;
                page.addAndMakeVisible (*cell.name);
                page.addAndMakeVisible (*cell.editor);
                cells.push_back (std::move (cell));
            };
            for (size_t i = 0; i < t.params.size(); ++i)
            {
                auto& p = t.params[i];
                const bool boxes = p.joined || (i + 1 < t.params.size() && t.params[i + 1].joined);
                const auto id = "tool.p" + juce::String ((int) i);
                if (! p.choices.isEmpty())
                {
                    auto cb = std::make_unique<juce::ComboBox>();
                    cb->addItemList (p.choices, 1);
                    cb->setSelectedItemIndex ((int) p.value, juce::dontSendNotification);
                    cb->setWantsKeyboardFocus (false);
                    cb->setComponentID (id);
                    cb->onChange = [this, i, c = cb.get()] { tool().params[i].value = c->getSelectedItemIndex(); presetChosen (i); changedParam(); };
                    add (p.name, std::move (cb), 22, p.joined);
                }
                else if (p.steps > 0)
                {
                    auto b = std::make_unique<StepBox> (p.steps, (juce::uint32) p.value);
                    b->setComponentID (id);
                    b->onChange = [this, i] (juce::uint32 on) { tool().params[i].value = on; changedParam(); };
                    add (p.name, std::move (b), 22, false);
                }
                else if (boxes)
                {
                    auto b = std::make_unique<NumberBox> (p.min, p.max, p.step, p.value, p.suffix);
                    b->setComponentID (id);
                    b->onValue = [this, i] (double v) { tool().params[i].value = v; changedParam(); };
                    add (p.name, std::move (b), 22, p.joined);
                }
                else
                {
                    auto sl = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                    sl->setRange (p.min, p.max, p.step);
                    sl->setValue (p.value, juce::dontSendNotification);
                    sl->setTextValueSuffix (p.suffix);
                    sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                    sl->setWantsKeyboardFocus (false);
                    sl->setComponentID (id);
                    sl->onValueChange = [this, i, c = sl.get()] { tool().params[i].value = c->getValue(); changedParam(); };
                    add (p.name, std::move (sl), 22, false);
                }
                if ((int) i == t.curveFrom) addCurve (add);
                if ((int) i == t.cellsFrom)
                {
                    auto b = std::make_unique<ChordBox> (t.cells);
                    chordBox = b.get();
                    b->onChange = [this] { changedParam(); };
                    add ("Chords", std::move (b), ChordBox::height, false);
                }
            }
            if (t.curveFrom < 0 && ! t.curve.empty()) addCurve (add);
            resized();
            repaint();
        }
        template <typename Add> void addCurve (Add& add)
        {
            auto b = std::make_unique<CurveBox>();
            curveBox = b.get();
            b->show (tool().curve);
            b->onChange = [this] (bool) { tool().curve = curveBox->get(); changedParam(); };
            add (tool().name == "Time Warp" ? "Speed: slower below the line, faster above" : "Its line", std::move (b), 84, false);
        }

        void layoutPage()
        {
            const int w = view.getWidth() - 9;
            int y = 0;
            for (size_t i = 0; i < cells.size();)
            {
                size_t j = i + 1;
                while (j < cells.size() && cells[j].joined) ++j;
                const int each = (w - 4 * (int) (j - i - 1)) / (int) (j - i);
                for (size_t k = i; k < j; ++k)
                {
                    const int x = (int) (k - i) * (each + 4);
                    // (a row's one name may run over the boxes beside it)
                    const bool alone = k == i && j > i + 1 && cells[i + 1].name->getText().isEmpty();
                    cells[k].name->setBounds (x, y, alone ? w : each, 14);
                    cells[k].editor->setBounds (x, y + 14, each, cells[k].height);
                }
                y += 14 + cells[i].height + 4;
                i = j;
            }
            page.setSize (w, y);
        }

        void changedParam() { if (autoOn) runTool (true); }

        /** What the tool last did is still the last step of Undo. */
        bool standing() const { return previewName.isNotEmpty() && s.edit.getUndoManager().getUndoDescription() == previewName; }
        void takeBack()
        {
            s.edit.getUndoManager().undo();
            // the notes came back as new objects: find the selection again by what the notes were
            s.selected.clear();
            for (auto* c : s.edited()) for (auto* n : c->getSequence().getNotes())
                for (auto& p : previewSelection)
                    if (n->getNoteNumber() == p.p && std::abs (mt::start (n) - p.st) < 1e-9 && std::abs (mt::length (n) - p.len) < 1e-9 && n->getVelocity() == p.v)
                        s.selected.insert (n);
        }

        /** Applies the tool. A preview (Auto) takes back the previous one first, then applies to the same notes. */
        void runTool (bool preview)
        {
            auto& t = tool();
            auto& um = s.edit.getUndoManager();
            const auto name = "MIDI Tool: " + t.name;
            if (preview && previewName == name && standing()) takeBack();
            else
            {
                previewSelection.clear();
                for (auto* n : s.selectionAll()) previewSelection.push_back ({ n->getNoteNumber(), mt::start (n), mt::length (n), n->getVelocity() });
            }
            bool any = t.generator;
            if (! any) for (auto* c : s.edited()) any = any || ! toolNotes (s, *c).empty();
            if (! any) { s.changed(); previewName.clear(); return; }
            um.beginNewTransaction (name);
            if (t.generator)
            {
                if (const auto r = s.chosenTime()) tonkori::midi::clearRange (*s.clip, *r);
                const auto before = mt::allNotes (*s.clip);
                t.run (s, t);
                s.selected.clear();                                          // what it made is selected, for the next tool
                const std::set<te::MidiNote*> were (before.begin(), before.end());
                for (auto* n : mt::allNotes (*s.clip)) if (! were.count (n)) s.selected.insert (n);
            }
            else { s.inEach ([&] { s.together = 2; if (! toolNotes (s).empty()) t.run (s, t); }); s.together = 0; }
            previewName = preview ? name : juce::String();
            s.dropVanishedFromSelection();
            s.changed();
            if (onApplied) onApplied();
        }
    };
}
