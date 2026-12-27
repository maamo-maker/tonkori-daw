#pragma once
// MIDI editor, part 4: the panel at the editor's left, as Live 12's clip view has it: the selected notes
// (velocity, range, chance), Transform and Generate (Live's MIDI Tools, with a live preview), and the scale.

#include "midi/MidiEditorCore.h"
#include "midi/MidiTools12.h"

namespace tonkori::midiedit
{
    /** One parameter of a tool: a slider (or, with choices, a menu). */
    struct ParamSpec
    {
        juce::String name;
        double min = 0, max = 1, value = 0, step = 0;
        juce::StringArray choices;           // a menu instead of a slider
        juce::String suffix;
    };

    /** A tool: its parameters and what it does with them to the selected notes (or into the time range). */
    struct ToolSpec
    {
        juce::String name;
        std::vector<ParamSpec> params;
        std::function<void (EditorState&, const std::vector<double>&)> run;
        bool generator = false;
    };

    inline const notes::Scale& scaleOrMajor (EditorState& s) { return s.scale; }

    inline std::vector<ToolSpec> transformTools()
    {
        namespace mt = tonkori::midi;
        auto sel = [] (EditorState& s) { return mt::orAll (*s.clip, s.selection()); };
        std::vector<ToolSpec> t;
        t.push_back ({ "Arpeggiate", { { "Pattern", 0, 3, 0, 1, mt::arpPatternNames() }, { "Rate", 0, 6, 4, 1, { "1/2", "1/4", "1/8", "1/16", "1/32", "1/8 triplet", "1/16 triplet" } }, { "Seed", 1, 99, 1, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                static const double rates[] = { 2.0, 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };
                mt::arpeggiate (*s.clip, sel (s), rates[(int) v[1]], (mt::ArpPattern) (int) v[0], (int) v[2]);
            } });
        t.push_back ({ "Connect", { { "Rate", 0, 4, 2, 1, { "1/4", "1/8", "1/16", "1/32", "1/8 triplet" } }, { "Density", 0, 100, 100, 1, {}, " %" }, { "Velocity", 10, 100, 80, 1, {}, " %" }, { "Tie", 0, 1, 0, 1, { "No", "Yes" } }, { "Seed", 1, 99, 1, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                static const double rates[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0 };
                mt::ConnectOptions o; o.rate = rates[(int) v[0]]; o.density = v[1] / 100.0; o.velocityScale = v[2] / 100.0; o.tie = v[3] > 0.5; o.seed = (int) v[4];
                mt::connect (*s.clip, sel (s), o, s.scale);
            } });
        t.push_back ({ "Ornament", { { "Kind", 0, 2, 0, 1, { "Flam", "Grace notes from above", "Grace notes from below" } }, { "Notes", 1, 4, 1, 1 }, { "Offset", 0, 3, 1, 1, { "1/16", "1/32", "1/64", "1/128" } }, { "Velocity", 10, 100, 60, 1, {}, " %" } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                static const double off[] = { 0.25, 0.125, 0.0625, 0.03125 };
                mt::OrnamentOptions o; o.kind = (mt::OrnamentKind) (int) v[0]; o.count = (int) v[1]; o.offset = off[(int) v[2]]; o.velocityScale = v[3] / 100.0;
                mt::ornament (*s.clip, sel (s), o, s.scale);
            } });
        t.push_back ({ "Quantize", { { "Grid", 0, (double) mt::grids().size() - 1, 4, 1, [] { juce::StringArray a; for (auto& g : mt::grids()) a.add (g.name); return a; }() },
                                     { "Amount", 0, 100, 100, 1, {}, " %" }, { "Swing", 0, 100, 0, 1, {}, " %" }, { "Ends too", 0, 1, 0, 1, { "No", "Yes" } } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                mt::QuantiseOptions o; o.grid = mt::grids()[(size_t) v[0]].beats; o.strength = v[1] / 100.0; o.swing = v[2] / 100.0; o.ends = v[3] > 0.5;
                mt::quantise (*s.clip, sel (s), o);
            } });
        t.push_back ({ "Recombine", { { "What", 0, 2, 0, 1, { "Pitch", "Length", "Velocity" } }, { "How", 0, 2, 0, 1, { "Rotate", "Mirror", "Shuffle" } }, { "Rotate by", -8, 8, 1, 1 }, { "Seed", 1, 99, 1, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v)
            { mt::recombine (*s.clip, sel (s), (mt::Dimension) (int) v[0], (mt::RecombineMode) (int) v[1], (int) v[2], (int) v[3]); } });
        t.push_back ({ "Span", { { "Mode", 0, 2, 0, 1, { "Legato", "Tenuto", "Staccato" } }, { "Length (tenuto)", 0.0625, 4.0, 0.5, 0.0625, {}, " beats" }, { "Fraction (staccato)", 5, 100, 40, 1, {}, " %" },
                                { "Variation", 0, 100, 0, 1, {}, " %" }, { "Overlap (legato)", -0.25, 0.25, 0, 0.01, {}, " beats" }, { "Seed", 1, 99, 1, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                mt::SpanOptions o; o.mode = (mt::SpanMode) (int) v[0]; o.length = v[1]; o.fraction = v[2] / 100.0; o.variation = v[3] / 100.0; o.offset = v[4]; o.seed = (int) v[5];
                mt::spanLengths (*s.clip, sel (s), o);
            } });
        t.push_back ({ "Strum", { { "Direction", 0, 1, 0, 1, { "Down (low to high)", "Up (high to low)" } }, { "Step", 0, 3, 1, 1, { "1/32", "1/64", "1/128", "1/16" } } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                static const double st[] = { 0.125, 0.0625, 0.03125, 0.25 };
                mt::strum (*s.clip, sel (s), st[(int) v[1]], v[0] < 0.5);
            } });
        t.push_back ({ "Time Warp", { { "Amount", -100, 100, 40, 1, {}, " % (+ faster, - slower)" } },
            [sel] (EditorState& s, const std::vector<double>& v) { mt::timeWarp (*s.clip, sel (s), v[0] / 100.0); } });
        t.push_back ({ "Velocity Shaper", { { "Shape", 0, 6, 2, 1, mt::shapeNames() }, { "Low", 1, 127, 50, 1 }, { "High", 1, 127, 115, 1 }, { "Cycles", 1, 16, 2, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v) { mt::velocityShape (*s.clip, sel (s), (mt::Shape) (int) v[0], (int) v[1], (int) v[2], v[3]); } });
        t.push_back ({ "Chords", { { "Chord", 0, 4, 0, 1, mt::chordTypeNames() } },
            [sel] (EditorState& s, const std::vector<double>& v) { mt::chordify (*s.clip, sel (s), (mt::ChordType) (int) v[0], s.scale); } });
        t.push_back ({ "Humanize", { { "Timing", 0, 40, 10, 1, {}, " ms" }, { "Velocity", 0, 40, 10, 1 }, { "Seed", 1, 99, 1, 1 } },
            [sel] (EditorState& s, const std::vector<double>& v)
            {
                const double bpm = s.edit.tempoSequence.getBpmAt (s.clip->getPosition().getStart());
                mt::humanise (*s.clip, sel (s), v[0] / 1000.0 * bpm / 60.0, (int) v[1], (int) v[2]);
            } });
        return t;
    }

    inline std::vector<ToolSpec> generateTools()
    {
        namespace mt = tonkori::midi;
        auto range = [] (EditorState& s)
        {
            if (s.timeSel) return juce::Range<double> (s.contentBeatOf (s.timeSel->getStart()), s.contentBeatOf (s.timeSel->getEnd()));
            const auto cb = s.clipBeats();
            return juce::Range<double> (s.contentBeatOf (cb.getStart()), s.contentBeatOf (cb.getEnd()));
        };
        juce::StringArray rates { "1/4", "1/8", "1/16", "1/32", "1/8 triplet", "1/16 triplet" };
        static const double rateBeats[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };
        std::vector<ToolSpec> t;
        t.push_back ({ "Rhythm", { { "Pitch", 0, 127, 36, 1 }, { "Rate", 0, 5, 2, 1, rates }, { "Density", 0, 100, 50, 1, {}, " %" }, { "Accent", 1, 127, 112, 1 }, { "Soft", 1, 127, 80, 1 }, { "Seed", 1, 99, 1, 1 } },
            [range] (EditorState& s, const std::vector<double>& v)
            {
                mt::RhythmOptions o; o.pitch = (int) v[0]; o.rate = rateBeats[(int) v[1]]; o.density = v[2] / 100.0; o.accent = (int) v[3]; o.soft = (int) v[4]; o.seed = (int) v[5];
                o.length = o.rate * 0.8;
                mt::rhythm (*s.clip, range (s), o);
            }, true });
        t.push_back ({ "Seed", { { "Notes", 1, 64, 8, 1 }, { "Lowest", 0, 127, 60, 1 }, { "Highest", 0, 127, 72, 1 }, { "Shortest", 0.0625, 4.0, 0.25, 0.0625, {}, " beats" },
                                 { "Longest", 0.0625, 8.0, 1.0, 0.0625, {}, " beats" }, { "Softest", 1, 127, 70, 1 }, { "Loudest", 1, 127, 110, 1 }, { "Seed", 1, 99, 1, 1 } },
            [range] (EditorState& s, const std::vector<double>& v)
            {
                mt::SeedOptions o; o.count = (int) v[0]; o.low = (int) juce::jmin (v[1], v[2]); o.high = (int) juce::jmax (v[1], v[2]); o.minLength = juce::jmin (v[3], v[4]);
                o.maxLength = juce::jmax (v[3], v[4]); o.minVel = (int) juce::jmin (v[5], v[6]); o.maxVel = (int) juce::jmax (v[5], v[6]); o.seed = (int) v[7]; o.grid = s.grid();
                mt::seedNotes (*s.clip, range (s), o, s.scale);
            }, true });
        t.push_back ({ "Shape", { { "Shape", 0, 6, 2, 1, mt::shapeNames() }, { "Lowest", 0, 127, 60, 1 }, { "Highest", 0, 127, 79, 1 }, { "Rate", 0, 5, 1, 1, rates }, { "Cycles", 1, 16, 1, 1 }, { "Velocity", 1, 127, 100, 1 } },
            [range] (EditorState& s, const std::vector<double>& v)
            { mt::shapeNotes (*s.clip, range (s), (mt::Shape) (int) v[0], (int) v[1], (int) v[2], rateBeats[(int) v[3]], v[4], s.scale, (int) v[5]); }, true });
        t.push_back ({ "Stacks", { { "Progression", 0, 5, 0, 1, { "I vi IV V", "I V vi IV", "ii V I", "vi IV I V", "I IV V IV", "i VI III VII (minor)" } },
                                   { "Chord length", 0, 3, 2, 1, { "1 beat", "2 beats", "1 bar", "2 bars" } }, { "Sevenths", 0, 1, 0, 1, { "No", "Yes" } }, { "Centre", 36, 84, 60, 1 }, { "Velocity", 1, 127, 96, 1 } },
            [range] (EditorState& s, const std::vector<double>& v)
            {
                static const std::vector<std::vector<int>> prog { { 1, 6, 4, 5 }, { 1, 5, 6, 4 }, { 2, 5, 1 }, { 6, 4, 1, 5 }, { 1, 4, 5, 4 }, { 1, 6, 3, 7 } };
                static const double lens[] = { 1.0, 2.0, 4.0, 8.0 };
                mt::StacksOptions o; o.degrees = prog[(size_t) v[0]]; o.chordLength = lens[(int) v[1]] * (lens[(int) v[1]] >= 4.0 ? s.barBeats() / 4.0 : 1.0);
                o.sevenths = v[2] > 0.5; o.centre = (int) v[3]; o.velocity = (int) v[4];
                mt::stacks (*s.clip, range (s), o, s.scale);
            }, true });
        t.push_back ({ "Euclidean", { { "Pitch 1", 0, 127, 36, 1 }, { "Hits 1", 0, 16, 4, 1 }, { "Pitch 2", 0, 127, 38, 1 }, { "Hits 2", 0, 16, 3, 1 },
                                      { "Pitch 3", 0, 127, 42, 1 }, { "Hits 3", 0, 16, 7, 1 }, { "Steps", 2, 32, 16, 1 }, { "Rotate", 0, 31, 0, 1 }, { "Rate", 0, 5, 2, 1, rates } },
            [range] (EditorState& s, const std::vector<double>& v)
            {
                const int steps = (int) v[6], rot = (int) v[7];
                mt::euclidean (*s.clip, range (s), { { (int) v[0], (int) v[1], steps, rot, 110 }, { (int) v[2], (int) v[3], steps, rot, 100 }, { (int) v[4], (int) v[5], steps, rot, 80 } },
                               rateBeats[(int) v[8]]);
            }, true });
        return t;
    }

    //==============================================================================
    /** The left panel: Notes, Transform, Generate. */
    class ToolsPanel : public juce::Component, private juce::ChangeListener
    {
    public:
        explicit ToolsPanel (EditorState& st) : s (st), transforms (transformTools()), generators (generateTools())
        {
            for (auto [i, name] : std::vector<std::pair<int, const char*>> { { 0, "Notes" }, { 1, "Transform" }, { 2, "Generate" } })
            {
                auto* b = tabs.add (new juce::TextButton (name));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (31);
                b->setWantsKeyboardFocus (false);
                b->onClick = [this, i = i] { if (tabs[i]->getToggleState()) { tab = i; rebuild(); } };         // (the one switched off is told of the click too)
                addAndMakeVisible (b);
            }
            tabs[0]->setToggleState (true, juce::dontSendNotification);
            toolBox.onChange = [this] { toolIndex = toolBox.getSelectedItemIndex(); rebuildParams(); };
            toolBox.setWantsKeyboardFocus (false);
            addChildComponent (toolBox);
            apply.setButtonText ("Apply");
            apply.onClick = [this] { runTool (false); };
            addChildComponent (apply);
            autoApply.setButtonText ("Auto");
            autoApply.setClickingTogglesState (true);
            autoApply.setTooltip ("Apply as the controls move (Live's live preview); each change replaces the last");
            addChildComponent (autoApply);
            for (auto* b : { &apply, &autoApply }) b->setWantsKeyboardFocus (false);
            s.addChangeListener (this);
            rebuild();
        }
        ~ToolsPanel() override { s.removeChangeListener (this); }

        int getTab() const { return tab; }
        int timesBuilt = 0;                             // (for the tests: once for each click on a tab)

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::lineStrong);
            g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
            if (tab == 0)
            {
                g.setColour (colours::textDim);
                g.setFont (font (11.0f));
                g.drawText (noteSummary, 10, 34, getWidth() - 20, 18, juce::Justification::left, true);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 6);
            auto top = r.removeFromTop (22);
            const int w = top.getWidth() / 3;
            for (auto* b : tabs) b->setBounds (top.removeFromLeft (w).reduced (1, 0));
            r.removeFromTop (6);
            if (tab == 0)
            {
                r.removeFromTop (22);
                for (auto* c : noteControls) { c->setBounds (r.removeFromTop (c->getProperties()["h"].isVoid() ? 24 : (int) c->getProperties()["h"])); r.removeFromTop (3); }
                return;
            }
            toolBox.setBounds (r.removeFromTop (24));
            r.removeFromTop (8);
            for (int i = 0; i < labels.size(); ++i)
            {
                auto row = r.removeFromTop (38);
                labels[i]->setBounds (row.removeFromTop (14));
                editors[i]->setBounds (row.removeFromTop (22));
            }
            r.removeFromTop (6);
            auto b = r.removeFromTop (26);
            autoApply.setBounds (b.removeFromRight (56));
            b.removeFromRight (6);
            apply.setBounds (b);
        }

        std::function<void()> onApplied;

    private:
        EditorState& s;
        std::vector<ToolSpec> transforms, generators;
        juce::OwnedArray<juce::TextButton> tabs;
        int tab = 0, toolIndex = 0;
        juce::ComboBox toolBox;
        juce::TextButton apply, autoApply;
        juce::OwnedArray<juce::Label> labels;
        juce::OwnedArray<juce::Component> editors;
        juce::OwnedArray<juce::Component> noteControls;
        juce::String noteSummary;
        juce::String previewName;

        struct Snap { int p; double st, len; int v; };
        std::vector<Snap> previewSelection;

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (tab == 0) refreshNotes();
        }

        std::vector<ToolSpec>& current() { return tab == 1 ? transforms : generators; }

        void rebuild()
        {
            ++timesBuilt;
            sliderGetters.clear();
            noteControls.clear();
            toolBox.setVisible (tab != 0);
            apply.setVisible (tab != 0);
            autoApply.setVisible (tab == 1);
            if (tab == 0) { buildNotes(); resized(); repaint(); return; }
            toolBox.clear (juce::dontSendNotification);
            for (auto& t : current()) toolBox.addItem (t.name, toolBox.getNumItems() + 1);
            toolIndex = juce::jlimit (0, (int) current().size() - 1, toolIndex);
            toolBox.setSelectedItemIndex (toolIndex, juce::dontSendNotification);
            apply.setButtonText (tab == 2 ? "Generate" : "Apply");
            rebuildParams();
        }

        void rebuildParams()
        {
            labels.clear();
            editors.clear();
            previewName.clear();
            if (tab == 0) return;
            auto& tool = current()[(size_t) toolIndex];
            for (size_t i = 0; i < tool.params.size(); ++i)
            {
                auto& p = tool.params[i];
                auto* l = labels.add (new juce::Label ({}, p.name));
                l->setFont (font (11.0f));
                l->setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (l);
                if (! p.choices.isEmpty())
                {
                    auto* cb = new juce::ComboBox();
                    cb->addItemList (p.choices, 1);
                    cb->setSelectedItemIndex ((int) p.value, juce::dontSendNotification);
                    cb->setWantsKeyboardFocus (false);
                    cb->onChange = [this, i, cb] { current()[(size_t) toolIndex].params[i].value = cb->getSelectedItemIndex(); changedParam(); };
                    editors.add (cb);
                    addAndMakeVisible (cb);
                }
                else
                {
                    auto* sl = new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
                    sl->setRange (p.min, p.max, p.step);
                    sl->setValue (p.value, juce::dontSendNotification);
                    sl->setTextValueSuffix (p.suffix);
                    sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                    sl->setWantsKeyboardFocus (false);
                    sl->onValueChange = [this, i, sl] { current()[(size_t) toolIndex].params[i].value = sl->getValue(); };
                    sl->onDragEnd = [this] { changedParam(); };
                    editors.add (sl);
                    addAndMakeVisible (sl);
                }
            }
            resized();
            repaint();
        }

        void changedParam()
        {
            if (tab == 1 && autoApply.getToggleState()) runTool (true);
        }

        /** Applies the tool. A preview (Auto) takes back the previous preview first, then applies to the same notes. */
        void runTool (bool preview)
        {
            auto& tool = current()[(size_t) toolIndex];
            auto& um = s.edit.getUndoManager();
            const auto name = "MIDI Tool: " + tool.name;
            if (preview && previewName == name && um.getUndoDescription() == name)
            {
                um.undo();
                // the notes came back as new objects: find the selection again by what the notes were
                s.selected.clear();
                for (auto* n : s.seq().getNotes())
                    for (auto& p : previewSelection)
                        if (n->getNoteNumber() == p.p && std::abs (mt::start (n) - p.st) < 1e-9 && std::abs (mt::length (n) - p.len) < 1e-9 && n->getVelocity() == p.v)
                            s.selected.insert (n);
            }
            else
            {
                previewSelection.clear();
                for (auto* n : s.selection()) previewSelection.push_back ({ n->getNoteNumber(), mt::start (n), mt::length (n), n->getVelocity() });
            }
            std::vector<double> values;
            for (auto& p : tool.params) values.push_back (p.value);
            um.beginNewTransaction (name);
            if (tool.generator && s.timeSel) tonkori::midi::clearRange (*s.clip, { s.contentBeatOf (s.timeSel->getStart()), s.contentBeatOf (s.timeSel->getEnd()) });
            tool.run (s, values);
            previewName = preview ? name : juce::String();
            s.dropVanishedFromSelection();
            s.changed();
            if (onApplied) onApplied();
        }

        //==============================================================================
        // Notes: the selection's velocity, range and chance, as numbers; and Live's note buttons
        void buildNotes()
        {
            struct NoteRow : public juce::Component
            {
                juce::Label label;
                juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
                NoteRow() { addAndMakeVisible (label); addAndMakeVisible (slider); }
                void resized() override { label.setBounds (0, 0, getWidth(), 14); slider.setBounds (0, 16, getWidth(), 22); }
            };
            auto slider = [this] (const juce::String& name, double lo, double hi, std::function<double (te::MidiNote&)> get,
                                  std::function<void (te::MidiNote&, double)> set, const juce::String& suffix)
            {
                auto* row = new NoteRow();
                row->label.setText (name, juce::dontSendNotification);
                row->label.setFont (font (11.0f));
                row->label.setColour (juce::Label::textColourId, colours::textDim);
                auto* sl = &row->slider;
                sl->setRange (lo, hi, 1);
                sl->setTextValueSuffix (suffix);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
                sl->setWantsKeyboardFocus (false);
                sl->onDragStart = [this, name] { s.begin ("Notes: " + name); };
                sl->onValueChange = [this, sl, set, name]
                {
                    if (! sl->isMouseButtonDown()) s.begin ("Notes: " + name);      // typed in: a step of its own
                    for (auto* n : s.selection()) set (*n, sl->getValue());
                    s.variationChanged();
                    s.changed();
                };
                row->getProperties().set ("h", 42);
                sliderGetters.push_back ({ sl, get });
                addAndMakeVisible (noteControls.add (row));
            };
            sliderGetters.clear();
            slider ("Velocity", 1, 127, [] (te::MidiNote& n) { return (double) n.getVelocity(); },
                    [this] (te::MidiNote& n, double v) { n.setVelocity ((int) v, s.um()); }, {});
            slider ("Velocity range (deviation)", -127, 127, [] (te::MidiNote& n) { return (double) notevar::velRangeOf (n); },
                    [this] (te::MidiNote& n, double v) { notevar::setVelRange (n, (int) v, s.um()); }, {});
            slider ("Chance", 0, 100, [] (te::MidiNote& n) { return notevar::chanceOf (n) * 100.0; },
                    [this] (te::MidiNote& n, double v) { notevar::setChance (n, v / 100.0, s.um()); }, " %");
            slider ("Release velocity", 0, 127, [] (te::MidiNote& n) { return (double) n.getNoteOffVelocity(); },
                    [this] (te::MidiNote& n, double v) { n.setNoteOffVelocity ((int) v, s.um()); }, {});

            // Live's note buttons: x2 / /2 (time), reverse, invert, legato, and the probability group
            auto button = [this] (const juce::String& text, const juce::String& tip, std::function<void()> f)
            {
                auto* b = new juce::TextButton (text);
                b->setTooltip (tip);
                b->setWantsKeyboardFocus (false);
                b->onClick = [this, text, f] { s.begin ("Notes: " + text); f(); s.changed(); };
                b->getProperties().set ("h", 24);
                addAndMakeVisible (noteControls.add (b));
            };
            namespace mt = tonkori::midi;
            button ("x2  (twice as long)", "Live's x2: the notes at half speed", [this] { mt::stretch (*s.clip, mt::orAll (*s.clip, s.selection()), 2.0); });
            button ("/2  (twice as fast)", "Live's /2", [this] { mt::stretch (*s.clip, mt::orAll (*s.clip, s.selection()), 0.5); });
            button ("Reverse", "Back to front", [this] { mt::reverse (*s.clip, mt::orAll (*s.clip, s.selection())); });
            button ("Invert", "Pitches mirrored", [this] { mt::invert (*s.clip, mt::orAll (*s.clip, s.selection())); });
            button ("Legato", "Each note to the next (L)", [this] { mt::legato (*s.clip, mt::orAll (*s.clip, s.selection())); });
            button ("Group  (Cmd-G)", "A probability group: of these notes, one plays each pass, by their chances", [this]
            {
                const int g = notevar::nextGroup (s.seq());
                for (auto* n : s.selection()) notevar::setGroup (*n, g, s.um());
                s.variationChanged();
            });
            button ("Ungroup  (Cmd-Shift-G)", "The notes play by their own chances again", [this]
            {
                for (auto* n : s.selection()) notevar::setGroup (*n, 0, s.um());
                s.variationChanged();
            });
            refreshNotes();
        }

        std::vector<std::pair<juce::Slider*, std::function<double (te::MidiNote&)>>> sliderGetters;

        void refreshNotes()
        {
            auto sel = s.selection();
            noteSummary = sel.empty() ? juce::String ("No notes selected (the buttons work on all)") : juce::String ((int) sel.size()) + (sel.size() == 1 ? " note selected" : " notes selected");
            for (auto& [sl, get] : sliderGetters)
            {
                sl->setEnabled (! sel.empty());
                if (sl->isMouseButtonDown() || sel.empty()) continue;
                double sum = 0;
                for (auto* n : sel) sum += get (*n);
                sl->setValue (sum / (double) sel.size(), juce::dontSendNotification);
            }
            repaint();
        }
    };
}
