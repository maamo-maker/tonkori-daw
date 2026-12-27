#pragma once

#include "midi/MidiEditorCore.h"
#include "midi/MidiEdits.h"

/*  The first page of the panel at the MIDI editor's left (editing feel, 2): the selected notes' velocity, chance, pitch and
    time, each with its numbers and its buttons. The buttons work on every note when none is selected. */

namespace tonkori::midiedit
{
    /** A number in a box: drag it up or down, or double-click it to type. */
    class NumberBox : public juce::Label
    {
    public:
        NumberBox (double lowest, double highest, double each, double start, juce::String unit = {}, int places = 0)
            : lo (lowest), hi (highest), step (each), value (start), suffix (std::move (unit)), decimals (places)
        {
            setEditable (false, true, false);
            setJustificationType (juce::Justification::centred);
            setFont (mono (11.5f));
            setColour (juce::Label::backgroundColourId, colours::bg);
            setColour (juce::Label::outlineColourId, colours::line);
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            setWantsKeyboardFocus (false);
            show();
        }
        std::function<void()> onStart;                      // a drag, or a typed number, is about to change it
        std::function<void (double)> onValue;

        double get() const { return value; }
        void set (double v, bool tell)
        {
            v = juce::jlimit (lo, hi, lo + std::round ((v - lo) / step) * step);
            if (v == value) { show(); return; }
            value = v;
            show();
            if (tell && onValue) onValue (value);
        }
        /** As typed in. */
        void type (const juce::String& text) { if (onStart) onStart(); set (text.getDoubleValue(), true); }

        void mouseDown (const juce::MouseEvent& e) override { juce::Label::mouseDown (e); from = value; started = false; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || isBeingEdited() || (! started && std::abs (e.getDistanceFromDragStartY()) < 3)) return;
            if (! started && onStart) onStart();
            started = true;
            // the whole range in three hundred pixels, or a step for each four when there are few steps
            set (from - e.getDistanceFromDragStartY() * juce::jmax ((hi - lo) / 300.0, step / 4.0) * (e.mods.isShiftDown() ? 0.2 : 1.0), true);
        }

    protected:
        void textWasEdited() override { type (getText()); }

    private:
        void show() { setText ((showSign && value > 0 ? "+" : "") + juce::String (value, decimals) + suffix, juce::dontSendNotification); }
        double lo, hi, step, value, from = 0;
        juce::String suffix;
        int decimals;
        bool started = false;
    public:
        bool showSign = false;
    };

    class NotesPanel : public juce::Component
    {
    public:
        explicit NotesPanel (EditorState& st) : s (st)
        {
            namespace mt = tonkori::midi;
            view.setViewedComponent (&page, false);
            view.setScrollBarsShown (true, false);
            view.setScrollBarThickness (7);
            addAndMakeVisible (view);

            heading ("Velocity");
            slider ("notes.velocity", "Velocity", 1, 127, [] (te::MidiNote& n) { return (double) n.getVelocity(); }, [this] (te::MidiNote& n, double v) { n.setVelocity ((int) v, s.um()); }, {});
            slider ("notes.range", "Velocity range (how far it may differ each time)", -127, 127, [] (te::MidiNote& n) { return (double) notevar::velRangeOf (n); },
                    [this] (te::MidiNote& n, double v) { notevar::setVelRange (n, (int) v, s.um()); }, {});
            slider ("notes.release", "Release velocity", 0, 127, [] (te::MidiNote& n) { return (double) n.getNoteOffVelocity(); }, [this] (te::MidiNote& n, double v) { n.setNoteOffVelocity ((int) v, s.um()); }, {});
            auto* spread = number ("notes.randomiseBy", 1, 64, 1, amounts().velocity, {}, "How far up or down each may go", [] (double v) { amounts().velocity = v; });
            spread->showSign = true; spread->set (amounts().velocity, false);
            row ({ { button ("notes.randomise", "Randomise", "Each velocity up or down by chance, as far as the number at most", "Randomise velocity",
                             [this] { mt::randomiseVelocity (*s.clip, sel(), (int) amounts().velocity, juce::Random::getSystemRandom().nextInt()); }), 1.0f }, { spread, 0.0f } });
            auto* rampFrom = number ("notes.rampFrom", 1, 127, 1, amounts().from, {}, "The first note's velocity", [] (double v) { amounts().from = v; });
            auto* rampTo = number ("notes.rampTo", 1, 127, 1, amounts().to, {}, "The last note's velocity", [] (double v) { amounts().to = v; });
            row ({ { button ("notes.ramp", "Ramp", "Velocities from the first number to the second, evenly in time", "Velocity ramp",
                             [this] { mt::rampVelocity (*s.clip, sel(), (int) amounts().from, (int) amounts().to); }), 1.0f }, { rampFrom, 0.0f }, { rampTo, 0.0f } });

            heading ("Chance");
            slider ("notes.chance", "Chance to be played", 0, 100, [] (te::MidiNote& n) { return notevar::chanceOf (n) * 100.0; }, [this] (te::MidiNote& n, double v) { mt::setChanceWithGroup (*s.clip, n, v / 100.0); }, " %");
            row ({ { button ("notes.randomiseChance", "Randomise", "Each note's chance lowered at random, by the number at most", "Randomise chance",
                             [this] { mt::randomiseChance (*s.clip, sel(), amounts().chance / 100.0, juce::Random::getSystemRandom().nextInt()); s.variationChanged(); }), 1.0f },
                   { number ("notes.randomiseChanceBy", 5, 100, 5, amounts().chance, " %", "How much lower each may get", [] (double v) { amounts().chance = v; }), 0.0f } });
            row ({ { button ("notes.groupOne", "Group: one", "Of these notes one plays each time, by their chances (Cmd+G makes the kind made last)", "Group notes", [this] { group (true, false); }), 1.0f },
                   { button ("notes.groupAll", "Group: all", "These notes all play or none does, by one chance", "Group notes", [this] { group (true, true); }), 1.0f } });
            row ({ { button ("notes.ungroup", "Ungroup", "Each by its own chance again (Shift+Cmd+G)", "Ungroup notes", [this] { group (false, false); }), 1.0f } });

            heading ("Pitch");
            up = number ("notes.transpose", -48, 48, 1, 0, {}, "Up or down from where they were when they were selected: semitones, or steps of the scale when one is set", {});
            up->showSign = true;
            up->onStart = [this] { s.begin ("Transpose"); };
            up->onValue = [this] (double v)
            {
                const int by = (int) v - std::exchange (moved, (int) v);
                s.together = 2;                                 // (the step of Undo is begun once, as the hand takes hold)
                s.inEach ([&] { s.together = 2; if (inScale()) mt::transposeInScale (*s.clip, sel(), by, s.scale); else mt::transpose (*s.clip, sel(), by); done(); });
                s.together = 0;
            };
            row ({ { label ("Transpose"), 1.0f }, { up, 0.0f } });
            fit = button ("notes.fitToScale", "Fit to Scale", "Notes outside the scale to the nearest that is in it", "Fit to scale", [this] { mt::snapToScale (*s.clip, sel(), s.scale); });
            row ({ { fit, 1.0f }, { button ("notes.invert", "Invert", "The highest and the lowest change places, and all between: in steps of the scale when one is set", "Invert",
                                            [this] { if (inScale()) mt::invertInScale (*s.clip, sel(), s.scale); else mt::invert (*s.clip, sel()); }), 1.0f } });
            auto* size = number ("notes.interval", -24, 24, 1, amounts().interval, {}, "How far above (or below) each note: semitones, or steps of the scale when one is set", [] (double v) { amounts().interval = v; });
            size->showSign = true; size->set (amounts().interval, false);
            row ({ { button ("notes.addInterval", "Add Interval", "To each note another, so far from it. The new ones are selected after: press again for a third voice", "Add interval", [this]
                             {
                                 const auto made = mt::addInterval (*s.clip, sel(), (int) amounts().interval, inScale() ? &s.scale : nullptr);
                                 if (! made.empty()) s.selected = { made.begin(), made.end() };
                             }), 1.0f }, { size, 0.0f } });

            heading ("Time");
            row ({ { button ("notes.stretch", "Stretch", "The notes this many times as long, from the first one's start", "Stretch notes", [this] { stretch (amounts().stretch); }), 1.0f },
                   { number ("notes.stretchBy", 0.05, 8.0, 0.01, amounts().stretch, " x", "How many times as long", [] (double v) { amounts().stretch = v; }, 2), 0.0f } });
            row ({ { button ("notes.half", "/2", "Twice as fast", "Notes twice as fast", [this] { stretch (0.5); }), 1.0f }, { button ("notes.double", "x2", "Half as fast", "Notes half as fast", [this] { stretch (2.0); }), 1.0f } });
            lengths = std::make_unique<juce::ComboBox>();
            lengths->setComponentID ("notes.length");
            lengths->addItem ("Grid", 1);
            lengths->addItem ("Time selection", 2);
            for (size_t i = 0; i < mt::grids().size(); ++i) if (mt::grids()[i].beats > 0) lengths->addItem (mt::grids()[i].name, 10 + (int) i);
            lengths->setSelectedId (amounts().length, juce::dontSendNotification);
            lengths->setWantsKeyboardFocus (false);
            lengths->setTooltip ("How long Set Length makes each note");
            lengths->onChange = [this] { amounts().length = lengths->getSelectedId(); };
            page.addAndMakeVisible (*lengths);
            row ({ { button ("notes.setLength", "Set Length", "Every note as long as chosen here", "Note length", [this]
                             {
                                 const int id = amounts().length;
                                 const double beats = id == 2 && s.timeSel ? s.timeSel->getLength() : id >= 10 ? mt::grids()[(size_t) (id - 10)].beats : s.grid();
                                 mt::fixedLength (*s.clip, sel(), juce::jmax (1.0 / 64.0, beats));
                             }), 1.0f }, { lengths.get(), 1.0f } });
            row ({ { button ("notes.humanise", "Humanise", "Each start a little early or late by chance, up to this much of a grid step", "Humanise", [this]
                             { mt::humanise (*s.clip, sel(), amounts().human / 100.0 * s.grid(), 0, juce::Random::getSystemRandom().nextInt()); }), 1.0f },
                   { number ("notes.humaniseBy", 1, 100, 1, amounts().human, " %", "Of a grid step", [] (double v) { amounts().human = v; }), 0.0f } });
            row ({ { button ("notes.reverse", "Reverse", "Back to front", "Reverse", [this] { mt::reverse (*s.clip, sel()); }), 1.0f },
                   { button ("notes.legato", "Legato", "Each note to the next (L)", "Legato", [this] { mt::legato (*s.clip, sel()); }), 1.0f } });

            heading ("Clip");
            loop = button ("clip.loop", "Repeat", "The clip repeats a part of itself for as long as it lies in the arrangement", "Clip loop", [] {});
            loop->onClick = [this] { s.toggleLoop(); };
            loopFrom = number ("clip.loopStart", 0, 4096, 0.25, 0, {}, "Where the part that repeats begins, in beats of the clip", [this] (double v) { if (auto l = mt::loopOf (*s.clip)) s.placeLoop (l->movedToStartAt (v)); }, 2);
            loopLong = number ("clip.loopLength", 0.25, 4096, 0.25, 4, {}, "How long the part that repeats is, in beats", [this] (double v) { if (auto l = mt::loopOf (*s.clip)) s.placeLoop (l->withLength (v)); }, 2);
            for (auto* b : { loopFrom, loopLong }) b->onStart = [this] { s.begin ("Clip loop"); };
            row ({ { loop, 1.0f }, { loopFrom, 0.0f }, { loopLong, 0.0f } });
            twice = button ("clip.doubleLoop", "Double Loop", "The part that repeats twice as long, with its notes again (Cmd+D when the loop is clicked in the ruler)", "Double the loop", [] {});
            twice->onClick = [this] { s.doubleLoop(); };
            auto* crop = button ("clip.crop", "Crop", "Only the time selected is kept, or with none what is heard (Shift+Cmd+J)", "Crop clip", [] {});
            crop->onClick = [this] { s.crop(); };
            row ({ { twice, 1.0f }, { crop, 1.0f } });
            refresh();
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (colours::textDim);
            g.setFont (font (11.0f));
            g.drawText (summary, getLocalBounds().removeFromTop (18).withTrimmedLeft (2), juce::Justification::left, true);
        }

        void resized() override
        {
            view.setBounds (getLocalBounds().withTrimmedTop (20));
            const int w = view.getWidth() - 9;
            int y = 0;
            for (auto& r : rows)
            {
                if (r.gapAbove) y += 6;
                auto area = juce::Rectangle<int> (0, y, w, r.height);
                // the numbers and labels their own width; the rest shares what is left
                float share = 0;
                int fixed = 0;
                for (auto& [c, weight] : r.cells) { if (weight > 0) share += weight; else fixed += 58; }
                const int free = w - fixed - 4 * ((int) r.cells.size() - 1);
                for (auto& [c, weight] : r.cells)
                {
                    c->setBounds (area.removeFromLeft (weight > 0 ? juce::roundToInt ((float) free * weight / share) : 58));
                    area.removeFromLeft (4);
                }
                y += r.height + 3;
            }
            page.setSize (w, y);
        }

        /** Shows the selection's numbers. */
        void refresh()
        {
            const auto now = s.selectionAll();
            const std::set<te::MidiNote*> set (now.begin(), now.end());
            if (set != shownFor) { shownFor = set; moved = 0; up->set (0, false); }
            const auto was = std::exchange (summary, now.empty() ? juce::String ("No notes selected: the buttons work on all")
                                                                 : juce::String ((int) now.size()) + (now.size() == 1 ? " note selected" : " notes selected"));
            for (auto& [sl, get] : values)
            {
                sl->setEnabled (! now.empty());
                if (sl->isMouseButtonDown() || now.empty()) continue;
                double sum = 0;
                for (auto* n : now) sum += get (*n);
                sl->setValue (sum / (double) now.size(), juce::dontSendNotification);
            }
            fit->setEnabled (s.scale.type != 0);
            const auto l = tonkori::midi::loopOf (*s.clip);
            loop->setToggleState (l.has_value(), juce::dontSendNotification);
            for (auto* c : std::initializer_list<juce::Component*> { loopFrom, loopLong, twice }) c->setEnabled (l.has_value());
            if (l) { loopFrom->set (l->getStart(), false); loopLong->set (l->getLength(), false); }
            if (summary != was) repaint (0, 0, getWidth(), 18);
        }

    private:
        struct NoteRow : public juce::Component
        {
            juce::Label name;
            juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
            NoteRow() { addAndMakeVisible (name); addAndMakeVisible (slider); }
            void resized() override { name.setBounds (0, 0, getWidth(), 14); slider.setBounds (0, 15, getWidth(), 21); }
        };
        struct Row { std::vector<std::pair<juce::Component*, float>> cells; int height = 23; bool gapAbove = false; };

        /** What the boxes say, for every editor this session. */
        struct Amounts { double velocity = 12, from = 40, to = 115, chance = 50, interval = 4, stretch = 1.5, human = 15; int length = 1; };
        static Amounts& amounts() { static Amounts a; return a; }

        tonkori::midi::Notes sel() const { return tonkori::midi::orAll (*s.clip, s.selection()); }
        bool inScale() const { return s.scale.type != 0 && s.highlightScale; }
        void stretch (double by) { if (by > 0) tonkori::midi::stretchWhole (*s.clip, sel(), by); }

        void group (bool on, bool all)
        {
            const auto notes = s.selection();
            const int g = on ? notevar::nextGroup (s.seq()) : 0;
            const double chance = notes.empty() ? 1.0 : notevar::chanceOf (*notes.front());
            for (auto* n : notes) { notevar::setGroup (*n, g, s.um(), all); if (on && all) notevar::setChance (*n, chance, s.um()); }
            if (on) EditorState::groupsPlayAll = all;
            s.variationChanged();
        }
        /** After a change: notes at one pitch no longer over one another, and every view told. */
        void done()
        {
            const auto notes = s.selection();
            if (! notes.empty()) tonkori::midi::settleOverlaps (*s.clip, { notes.begin(), notes.end() });
            s.changed();
        }

        void row (std::vector<std::pair<juce::Component*, float>> cells) { rows.push_back ({ std::move (cells) }); }
        juce::Label* label (const juce::String& text)
        {
            auto* l = new juce::Label ({}, text);
            l->setFont (font (11.5f));
            l->setColour (juce::Label::textColourId, colours::textDim);
            page.addAndMakeVisible (owned.add (l));
            return l;
        }
        void heading (const juce::String& text)
        {
            auto* l = label (text);
            l->setFont (font (12.0f, true));
            l->setColour (juce::Label::textColourId, colours::text);
            rows.push_back ({ { { l, 1.0f } }, 18, ! rows.empty() });
        }
        void slider (const juce::String& id, const juce::String& name, double lo, double hi, std::function<double (te::MidiNote&)> get, std::function<void (te::MidiNote&, double)> set, const juce::String& unit)
        {
            auto* r = new NoteRow();
            r->name.setText (name, juce::dontSendNotification);
            r->name.setFont (font (11.0f));
            r->name.setColour (juce::Label::textColourId, colours::textDim);
            auto* sl = &r->slider;
            sl->setComponentID (id);
            sl->setRange (lo, hi, 1);
            sl->setTextValueSuffix (unit);
            sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
            sl->setWantsKeyboardFocus (false);
            sl->onDragStart = [this, name] { s.begin ("Notes: " + name.upToFirstOccurrenceOf (" (", false, false)); };
            sl->onValueChange = [this, sl, set, name]
            {
                if (! sl->isMouseButtonDown()) s.begin ("Notes: " + name.upToFirstOccurrenceOf (" (", false, false));      // typed in: a step of its own
                for (auto* n : s.selectionAll()) set (*n, sl->getValue());
                s.variationChanged();
                s.changed();
            };
            values.push_back ({ sl, std::move (get) });
            page.addAndMakeVisible (owned.add (r));
            rows.push_back ({ { { r, 1.0f } }, 37 });
        }
        juce::TextButton* button (const juce::String& id, const juce::String& text, const juce::String& tip, const juce::String& undo, std::function<void()> f)
        {
            auto* b = new juce::TextButton (text);
            b->setComponentID (id);
            b->setTooltip (tip);
            b->setWantsKeyboardFocus (false);
            b->onClick = [this, undo, f] { s.inEach ([&] { s.begin (undo); f(); done(); }); };
            page.addAndMakeVisible (owned.add (b));
            return b;
        }
        NumberBox* number (const juce::String& id, double lo, double hi, double step, double value, const juce::String& unit, const juce::String& tip, std::function<void (double)> set, int places = 0)
        {
            auto* n = new NumberBox (lo, hi, step, value, unit, places);
            n->setComponentID (id);
            n->setTooltip (tip + " (drag, or double-click to type)");
            n->onValue = std::move (set);
            page.addAndMakeVisible (owned.add (n));
            return n;
        }

        EditorState& s;
        juce::Component page;
        juce::Viewport view;
        juce::OwnedArray<juce::Component> owned;
        std::unique_ptr<juce::ComboBox> lengths;
        std::vector<Row> rows;
        std::vector<std::pair<juce::Slider*, std::function<double (te::MidiNote&)>>> values;
        juce::TextButton *fit = nullptr, *loop = nullptr, *twice = nullptr;
        NumberBox *up = nullptr, *loopFrom = nullptr, *loopLong = nullptr;
        int moved = 0;                                      // how far the selection has been transposed since it was made
        std::set<te::MidiNote*> shownFor;
        juce::String summary;
    };
}
