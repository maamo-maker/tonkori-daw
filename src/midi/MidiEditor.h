#pragma once
// MIDI editor, part 3: the editor itself (toolbar, views, MIDI tools, keys) and its window.

#include "midi/MidiEditorViews.h"

namespace tonkori::midiedit
{
    class MidiEditor : public juce::Component, private juce::ChangeListener, private juce::Timer
    {
    public:
        MidiEditor (te::MidiClip& clip, View startView) : state (clip), ruler (state), keys (state), grid (state), lane (state),
                                                          drumLabels (state), drums (state), score (state)
        {
            state.view = startView;
            state.addChangeListener (this);
            setWantsKeyboardFocus (true);

            const char* viewNames[] = { "Piano Roll", "Drums", "Score" };
            for (int i = 0; i < 3; ++i)
            {
                auto* b = viewButtons.add (new juce::TextButton (viewNames[i]));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (11);
                b->setWantsKeyboardFocus (false);
                b->onClick = [this, i] { state.view = (View) i; layoutViews(); state.changed(); };
                addAndMakeVisible (b);
            }
            const char* toolNames[] = { "Select", "Draw", "Erase", "Split" };
            const char* toolTips[] = { "Select, move, resize (1). Opt-drag duplicates. Cmd-click draws.", "Draw notes (2)", "Erase notes (3)", "Split notes (4)" };
            for (int i = 0; i < 4; ++i)
            {
                auto* b = toolButtons.add (new juce::TextButton (toolNames[i]));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (12);
                b->setWantsKeyboardFocus (false);
                b->setTooltip (toolTips[i]);
                b->onClick = [this, i] { state.tool = (Tool) i; };
                addAndMakeVisible (b);
            }
            toolButtons[0]->setToggleState (true, juce::dontSendNotification);

            for (auto& gd : mt::grids()) gridBox.addItem (gd.name, gridBox.getNumItems() + 1);
            gridBox.setSelectedItemIndex (state.gridIndex, juce::dontSendNotification);
            gridBox.onChange = [this] { state.gridIndex = gridBox.getSelectedItemIndex(); state.changed(); };
            gridBox.setTooltip ("Grid: for drawing, moving, quantising and the drum steps");
            snapButton.setClickingTogglesState (true);
            snapButton.setToggleState (true, juce::dontSendNotification);
            snapButton.onClick = [this] { state.snap = snapButton.getToggleState(); };
            snapButton.setTooltip ("Snap to the grid (hold Cmd while dragging for free movement)");
            keyBox.addItemList ({ "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 1);
            keyBox.setSelectedItemIndex (0, juce::dontSendNotification);
            scaleBox.addItemList (notes::Scale::types(), 1);
            scaleBox.setSelectedItemIndex (0, juce::dontSendNotification);
            keyBox.onChange = scaleBox.onChange = [this] { state.scale.root = keyBox.getSelectedItemIndex(); state.scale.type = scaleBox.getSelectedItemIndex(); state.changed(); };
            keyBox.setTooltip ("Key: shades the scale's rows, and is used by Snap to Scale, chords and the score's key signature");
            foldButton.setClickingTogglesState (true);
            foldButton.onClick = [this] { state.fold = foldButton.getToggleState(); state.changed(); };
            foldButton.setTooltip ("Show only the pitches (or drums) in use");
            ghostButton.setClickingTogglesState (true);
            ghostButton.setToggleState (true, juce::dontSendNotification);
            ghostButton.onClick = [this] { state.ghosts = ghostButton.getToggleState(); state.changed(); };
            ghostButton.setTooltip ("Show the notes of the track's other clips, faintly");
            toolsButton.onClick = [this] { showToolsMenu(); };
            toolsButton.setTooltip ("MIDI tools: quantise, humanise, legato, transpose, velocity, chords, arpeggiate and more");
            laneBox.onChange = [this]
            {
                static const int types[] = { -1, 1, 11, 64, 7, 10, 74, 2, te::MidiControllerEvent::pitchWheelType, te::MidiControllerEvent::channelPressureType };
                state.lane = types[juce::jlimit (0, 9, laneBox.getSelectedItemIndex())];
                state.changed();
            };
            for (int t : { -1, 1, 11, 64, 7, 10, 74, 2, (int) te::MidiControllerEvent::pitchWheelType, (int) te::MidiControllerEvent::channelPressureType })
                laneBox.addItem (ControllerLane::laneName (t), laneBox.getNumItems() + 1);
            laneBox.setSelectedItemIndex (0, juce::dontSendNotification);
            laneBox.setTooltip ("What the lane under the notes shows and edits");
            for (auto* c : std::initializer_list<juce::Component*> { &gridBox, &snapButton, &keyBox, &scaleBox, &foldButton, &ghostButton, &toolsButton, &info, &laneBox })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (c);
            }
            info.setFont (mono (11.0f));
            info.setColour (juce::Label::textColourId, colours::textDim);
            info.setJustificationType (juce::Justification::centredRight);

            grid.onContextMenu = drums.onContextMenu = [this] (const juce::MouseEvent&) { showToolsMenu (true); };
            drums.onScroll = [this] (int r) { drumLabels.scrollRows = r; drumLabels.repaint(); };
            for (auto* c : std::initializer_list<juce::Component*> { &ruler, &keys, &grid, &lane, &drumLabels, &drums, &score }) addChildComponent (c);
            viewButtons[(int) state.view]->setToggleState (true, juce::dontSendNotification);
            layoutViews();
            setSize (1240, 680);
            startTimerHz (24);
        }

        ~MidiEditor() override { state.removeChangeListener (this); }

        te::MidiClip* getClip() const { return state.clip.get(); }
        void showView (View v) { viewButtons[(int) v]->triggerClick(); }

        void paint (juce::Graphics& g) override
        {
            if (! relief::on())
            {
                g.fillAll (colours::panel);
                g.setColour (colours::lineStrong);
                g.drawHorizontalLine (toolbarH, 0.0f, (float) getWidth());
                return;
            }
            // the toolbar is the plate's top band, lit along its edge, a shadow joint under it
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            g.setColour (relief::lit (0.8f));
            g.fillRect (0, 0, getWidth(), 1);
            relief::jointH (g, 0.0f, (float) toolbarH - 1.0f, (float) getWidth());
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto bar = r.removeFromTop (toolbarH).reduced (6, 5);
            for (auto* b : viewButtons) { b->setBounds (bar.removeFromLeft (74)); bar.removeFromLeft (1); }
            bar.removeFromLeft (10);
            for (auto* b : toolButtons) { b->setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (1); }
            bar.removeFromLeft (10);
            gridBox.setBounds (bar.removeFromLeft (92)); bar.removeFromLeft (3);
            snapButton.setBounds (bar.removeFromLeft (46)); bar.removeFromLeft (10);
            keyBox.setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (3);
            scaleBox.setBounds (bar.removeFromLeft (118)); bar.removeFromLeft (8);
            foldButton.setBounds (bar.removeFromLeft (44)); bar.removeFromLeft (3);
            ghostButton.setBounds (bar.removeFromLeft (56)); bar.removeFromLeft (10);
            toolsButton.setBounds (bar.removeFromLeft (92)); bar.removeFromLeft (10);
            laneBox.setBounds (bar.removeFromLeft (150));
            info.setBounds (bar);
            content = r;
            layoutViews();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            auto sel = state.selection();
            const auto mods = k.getModifiers();
            const int code = k.getKeyCode();
            auto act = [this] (const juce::String& what, std::function<void()> f) { state.begin (what); f(); return true; };
            if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
                return act ("Delete notes", [this, sel] { for (auto* n : sel) state.seq().removeNote (*n, state.um()); });
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
                return act ("Transpose", [this, sel, code, mods]
                {
                    mt::transpose (*state.clip, sel, (code == juce::KeyPress::upKey ? 1 : -1) * (mods.isShiftDown() ? 12 : 1));
                    if (! sel.empty()) state.audition (sel.front()->getNoteNumber(), sel.front()->getVelocity(), 160);
                });
            if ((code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) && ! sel.empty())
            {
                const double step = (mods.isShiftDown() ? state.barBeats() : state.grid()) * (code == juce::KeyPress::leftKey ? -1 : 1);
                if (mods.isAltDown())
                    return act ("Note length", [this, sel, step] { for (auto* n : sel) mt::set (*state.clip, n, mt::start (n), juce::jmax (state.grid() * 0.25, mt::length (n) + step)); });
                return act ("Nudge notes", [this, sel, step] { for (auto* n : sel) mt::set (*state.clip, n, mt::start (n) + step, mt::length (n)); });
            }
            if (mods.isCommandDown() && code == 'A') { state.selectAll(); return true; }
            if (mods.isCommandDown() && code == 'D') return act ("Duplicate notes", [this] { duplicate(); });
            if (mods.isCommandDown() && code == 'C') { copy(); return true; }
            if (mods.isCommandDown() && code == 'X') { copy(); return act ("Cut notes", [this, sel] { for (auto* n : sel) state.seq().removeNote (*n, state.um()); }); }
            if (mods.isCommandDown() && code == 'V') return act ("Paste notes", [this] { paste(); });
            if (mods.isCommandDown() && code == 'Z') { mods.isShiftDown() ? state.edit.getUndoManager().redo() : state.edit.getUndoManager().undo(); return true; }
            if (! mods.isAnyModifierKeyDown())
            {
                if (code == 'Q') return act ("Quantise", [this, sel] { mt::QuantiseOptions o; o.grid = state.grid(); mt::quantise (*state.clip, sel, o); });
                if (code == 'L') return act ("Legato", [this, sel] { mt::legato (*state.clip, sel); });
                if (code == 'G') return act ("Glue", [this, sel] { mt::glue (*state.clip, sel); });
                if (code >= '1' && code <= '4') { toolButtons[code - '1']->triggerClick(); return true; }
                if (code == 'B') { toolButtons[state.tool == Tool::draw ? 0 : 1]->triggerClick(); return true; }
                if (code == juce::KeyPress::spaceKey)
                {
                    auto& t = state.edit.getTransport();
                    if (t.isPlaying()) t.stop (false, false); else t.play (false);
                    return true;
                }
            }
            return false;
        }

    private:
        EditorState state;
        Ruler ruler;
        Keyboard keys;
        NoteGrid grid;
        ControllerLane lane;
        DrumLabels drumLabels;
        DrumGrid drums;
        ScoreView score;
        juce::OwnedArray<juce::TextButton> viewButtons, toolButtons;
        juce::ComboBox gridBox, keyBox, scaleBox, laneBox;
        juce::TextButton snapButton { "Snap" }, foldButton { "Fold" }, ghostButton { "Ghosts" }, toolsButton { "MIDI Tools" };
        juce::Label info;
        juce::Rectangle<int> content;
        static constexpr int toolbarH = 36, laneH = 110, rulerH = 22;
        struct Clip { int pitch; double start, length; int velocity; };
        static std::vector<Clip>& clipboard() { static std::vector<Clip> c; return c; }

        void layoutViews()
        {
            auto r = content;
            const bool piano = state.view == View::piano, drumView = state.view == View::drums, scoreView = state.view == View::score;
            const int leftW = drumView ? 150 : 58;
            ruler.setVisible (! scoreView); keys.setVisible (piano); grid.setVisible (piano);
            drumLabels.setVisible (drumView); drums.setVisible (drumView); lane.setVisible (! scoreView); laneBox.setVisible (! scoreView);
            score.setVisible (scoreView);
            foldButton.setButtonText (drumView ? "Used" : "Fold");
            if (scoreView) { score.setBounds (r); return; }
            auto top = r.removeFromTop (rulerH);
            ruler.setBounds (top.withTrimmedLeft (leftW));
            auto bottom = r.removeFromBottom (laneH);
            lane.setBounds (bottom.withTrimmedLeft (leftW));
            if (piano) { keys.setBounds (r.removeFromLeft (leftW)); grid.setBounds (r); }
            else { drumLabels.setBounds (r.removeFromLeft (leftW)); drums.setBounds (r); }
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            for (auto* c : std::initializer_list<juce::Component*> { &ruler, &keys, &grid, &lane, &drumLabels, &drums, &score }) if (c->isVisible()) c->repaint();
            auto sel = state.selection();
            if (sel.size() == 1)
            {
                auto* n = sel.front();
                const auto bb = state.edit.tempoSequence.toBarsAndBeats (state.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (state.editBeatOf (mt::start (n)))));
                info.setText (notes::noteName (n->getNoteNumber()) + "   vel " + juce::String (n->getVelocity()) + "   at " + juce::String (bb.bars + 1) + "."
                              + juce::String (bb.getWholeBeats() + 1) + "   len " + juce::String (mt::length (n), 3), juce::dontSendNotification);
            }
            else info.setText (sel.empty() ? juce::String (state.seq().getNumNotes()) + " notes" : juce::String ((int) sel.size()) + " selected", juce::dontSendNotification);
        }

        void timerCallback() override
        {
            if (state.edit.getTransport().isPlaying())
            {
                // follow the playhead when it leaves the view
                const double ph = state.playheadEditBeat();
                const double w = (double) juce::jmax (100, grid.getWidth()) / state.pxPerBeat;
                if (ph > state.viewStart + w * 0.95 || ph < state.viewStart) state.viewStart = ph - w * 0.05;
                state.changed();
            }
        }

        //==============================================================================
        void copy()
        {
            auto sel = state.selection();
            clipboard().clear();
            if (sel.empty()) return;
            double s0 = 1e12;
            for (auto* n : sel) s0 = juce::jmin (s0, mt::start (n));
            for (auto* n : sel) clipboard().push_back ({ n->getNoteNumber(), mt::start (n) - s0, mt::length (n), n->getVelocity() });
        }

        void paste()
        {
            if (clipboard().empty()) return;
            // at the playhead when it is inside the clip, else after the selection
            double at = state.contentBeatOf (state.snapEditBeat (state.playheadEditBeat(), true));
            if (! state.clipBeats().contains (state.playheadEditBeat()))
                at = mt::span (state.selection()).getEnd();
            std::set<te::MidiNote*> made;
            for (auto& c : clipboard())
                if (auto* n = state.seq().addNote (c.pitch, te::BeatPosition::fromBeats (at + c.start), te::BeatDuration::fromBeats (c.length), c.velocity, 0, state.um()))
                    made.insert (n);
            state.selected = made;
            state.changed();
        }

        void duplicate()
        {
            auto sel = state.selection();
            if (sel.empty()) return;
            const auto sp = mt::span (sel);
            // repeat after itself, rounded up to the grid
            const double len = std::ceil (sp.getLength() / state.grid() - 1e-9) * state.grid();
            std::set<te::MidiNote*> made;
            for (auto* n : sel)
                if (auto* c = state.seq().addNote (n->getNoteNumber(), te::BeatPosition::fromBeats (mt::start (n) + len), n->getLengthBeats(), n->getVelocity(), n->getColour(), state.um()))
                    made.insert (c);
            state.selected = made;
            state.changed();
        }

        //==============================================================================
        void showToolsMenu (bool atMouse = false)
        {
            auto& c = *state.clip;
            auto sel = state.selection();
            auto run = [this] (const juce::String& what, std::function<void (te::MidiClip&, const mt::Notes&)> f)
            {
                return [this, what, f]
                {
                    state.begin (what);
                    f (*state.clip, state.selection());
                    state.changed();
                };
            };
            juce::ignoreUnused (c);
            const double g = state.grid();
            juce::PopupMenu m, q, str, sw, hu, len, tr, vel, shape, chords, arp, cut, select;
            m.addSectionHeader (sel.empty() ? "All notes" : juce::String ((int) sel.size()) + " selected notes");

            q.addItem ("Quantise starts  (Q)", run ("Quantise", [g] (auto& cl, auto& s) { mt::QuantiseOptions o; o.grid = g; mt::quantise (cl, s, o); }));
            q.addItem ("Quantise starts and ends", run ("Quantise", [g] (auto& cl, auto& s) { mt::QuantiseOptions o; o.grid = g; o.ends = true; mt::quantise (cl, s, o); }));
            for (int pc : { 75, 50, 25 })
                str.addItem (juce::String (pc) + " %", run ("Quantise", [g, pc] (auto& cl, auto& s) { mt::QuantiseOptions o; o.grid = g; o.strength = pc / 100.0; mt::quantise (cl, s, o); }));
            q.addSubMenu ("Quantise gently", str);
            for (int pc : { 25, 50, 66, 100 })
                sw.addItem ("Swing " + juce::String (pc) + " %", run ("Swing", [g, pc] (auto& cl, auto& s) { mt::QuantiseOptions o; o.grid = g; o.swing = pc / 100.0; mt::quantise (cl, s, o); }));
            q.addSubMenu ("Swing (on the grid)", sw);
            m.addSubMenu ("Quantise", q);

            hu.addItem ("Light (5 ms, velocity 6)", run ("Humanise", [this] (auto& cl, auto& s) { mt::humanise (cl, s, beatsFromMs (5), 6, juce::Random::getSystemRandom().nextInt()); }));
            hu.addItem ("Medium (12 ms, velocity 12)", run ("Humanise", [this] (auto& cl, auto& s) { mt::humanise (cl, s, beatsFromMs (12), 12, juce::Random::getSystemRandom().nextInt()); }));
            hu.addItem ("Loose (25 ms, velocity 20)", run ("Humanise", [this] (auto& cl, auto& s) { mt::humanise (cl, s, beatsFromMs (25), 20, juce::Random::getSystemRandom().nextInt()); }));
            m.addSubMenu ("Humanise", hu);

            len.addItem ("Legato  (L)", run ("Legato", [] (auto& cl, auto& s) { mt::legato (cl, s); }));
            len.addItem ("Legato with a little overlap", run ("Legato", [] (auto& cl, auto& s) { mt::legato (cl, s, 0.03); }));
            len.addItem ("Grid length", run ("Fixed length", [g] (auto& cl, auto& s) { mt::fixedLength (cl, s, g); }));
            for (auto [name, b] : std::vector<std::pair<const char*, double>> { { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 bar", 4.0 } })
                len.addItem (juce::String ("Fixed ") + name, run ("Fixed length", [b = b] (auto& cl, auto& s) { mt::fixedLength (cl, s, b); }));
            len.addItem ("Staccato (half length)", run ("Staccato", [] (auto& cl, auto& s) { for (auto* n : mt::orAll (cl, s)) mt::set (cl, n, mt::start (n), mt::length (n) * 0.5); }));
            m.addSubMenu ("Length", len);

            for (auto [name, st] : std::vector<std::pair<const char*, int>> { { "Up a semitone", 1 }, { "Down a semitone", -1 }, { "Up an octave", 12 }, { "Down an octave", -12 },
                                                                              { "Up a fifth", 7 }, { "Down a fourth", -5 } })
                tr.addItem (name, run ("Transpose", [st = st] (auto& cl, auto& s) { mt::transpose (cl, s, st); }));
            tr.addSeparator();
            tr.addItem ("Snap to the scale (" + keyBox.getText() + " " + scaleBox.getText() + ")", state.scale.type != 0, false,
                        run ("Snap to scale", [this] (auto& cl, auto& s) { mt::snapToScale (cl, s, state.scale); }));
            tr.addItem ("Invert (mirror the pitches)", run ("Invert", [] (auto& cl, auto& s) { mt::invert (cl, s); }));
            m.addSubMenu ("Pitch", tr);

            for (int v : { 127, 100, 80, 64, 40 }) vel.addItem ("Set to " + juce::String (v), run ("Velocity", [v] (auto& cl, auto& s) { mt::setVelocity (cl, s, v); }));
            vel.addSeparator();
            vel.addItem ("+10", run ("Velocity", [] (auto& cl, auto& s) { mt::offsetVelocity (cl, s, 10); }));
            vel.addItem ("-10", run ("Velocity", [] (auto& cl, auto& s) { mt::offsetVelocity (cl, s, -10); }));
            vel.addItem ("Compress (halve the differences)", run ("Compress velocity", [] (auto& cl, auto& s) { mt::scaleVelocity (cl, s, 0.5); }));
            vel.addItem ("Expand (more contrast)", run ("Expand velocity", [] (auto& cl, auto& s) { mt::scaleVelocity (cl, s, 1.5); }));
            vel.addItem ("Crescendo 40 to 115", run ("Crescendo", [] (auto& cl, auto& s) { mt::rampVelocity (cl, s, 40, 115); }));
            vel.addItem ("Diminuendo 115 to 40", run ("Diminuendo", [] (auto& cl, auto& s) { mt::rampVelocity (cl, s, 115, 40); }));
            vel.addItem ("Randomise +/- 12", run ("Randomise velocity", [] (auto& cl, auto& s) { mt::randomiseVelocity (cl, s, 12, juce::Random::getSystemRandom().nextInt()); }));
            m.addSubMenu ("Velocity", vel);

            shape.addItem ("Reverse (retrograde)", run ("Reverse", [] (auto& cl, auto& s) { mt::reverse (cl, s); }));
            shape.addItem ("Twice as long", run ("Stretch", [] (auto& cl, auto& s) { mt::stretch (cl, s, 2.0); }));
            shape.addItem ("Twice as fast", run ("Stretch", [] (auto& cl, auto& s) { mt::stretch (cl, s, 0.5); }));
            shape.addItem ("Strum down (1/64)", run ("Strum", [] (auto& cl, auto& s) { mt::strum (cl, s, 1.0 / 16.0, true); }));
            shape.addItem ("Strum up (1/64)", run ("Strum", [] (auto& cl, auto& s) { mt::strum (cl, s, 1.0 / 16.0, false); }));
            shape.addItem ("Slow strum down (1/32)", run ("Strum", [] (auto& cl, auto& s) { mt::strum (cl, s, 1.0 / 8.0, true); }));
            m.addSubMenu ("Time and shape", shape);

            const auto ct = mt::chordTypeNames();
            for (int i = 0; i < ct.size(); ++i)
                chords.addItem ("Add " + ct[i].toLowerCase() + " on each note", run ("Make chords", [this, i] (auto& cl, auto& s) { mt::chordify (cl, s, (mt::ChordType) i, state.scale); }));
            const auto ap = mt::arpPatternNames();
            for (int i = 0; i < ap.size(); ++i)
                arp.addItem (ap[i] + " at the grid", run ("Arpeggiate", [g, i] (auto& cl, auto& s) { mt::arpeggiate (cl, s, g, (mt::ArpPattern) i, juce::Random::getSystemRandom().nextInt()); }));
            chords.addSubMenu ("Arpeggiate chords", arp);
            m.addSubMenu ("Chords and arpeggios", chords);

            cut.addItem ("Chop at the grid (rolls)", run ("Chop", [g] (auto& cl, auto& s) { mt::chop (cl, s, g); }));
            cut.addItem ("Split at the playhead", run ("Split", [this] (auto& cl, auto& s) { mt::splitAt (cl, s, state.contentBeatOf (state.playheadEditBeat())); }));
            cut.addItem ("Glue same-pitch neighbours  (G)", run ("Glue", [] (auto& cl, auto& s) { mt::glue (cl, s); }));
            cut.addItem ("Remove doubles and overlaps", run ("Clean up", [] (auto& cl, auto& s) { mt::cleanUp (cl, s); }));
            cut.addItem ("Remove notes shorter than 1/64", run ("Clean up", [] (auto& cl, auto& s) { mt::cleanUp (cl, s, 1.0 / 16.0); }));
            m.addSubMenu ("Split and join", cut);

            select.addItem ("All  (Cmd A)", [this] { state.selectAll(); });
            select.addItem ("None", [this] { state.clearSelection(); });
            select.addItem ("Invert selection", [this] { std::set<te::MidiNote*> n; for (auto* x : state.seq().getNotes()) if (! state.isSelected (x)) n.insert (x); state.selected = n; state.changed(); });
            select.addItem ("Same pitches as selected", [this]
            {
                std::set<int> p; for (auto* x : state.selection()) p.insert (x->getNoteNumber());
                for (auto* x : state.seq().getNotes()) if (p.count (x->getNoteNumber())) state.selected.insert (x);
                state.changed();
            });
            select.addItem ("Top note of each chord", [this] { selectChordVoice (true); });
            select.addItem ("Bottom note of each chord", [this] { selectChordVoice (false); });
            select.addItem ("Every second note", [this] { selectEvery (2); });
            select.addItem ("Every third note", [this] { selectEvery (3); });
            select.addItem ("Out of the scale", state.scale.type != 0, false, [this]
            {
                state.selected.clear(); for (auto* x : state.seq().getNotes()) if (! state.inScale (x->getNoteNumber())) state.selected.insert (x); state.changed();
            });
            select.addItem ("Loud (velocity above 100)", [this] { state.selected.clear(); for (auto* x : state.seq().getNotes()) if (x->getVelocity() > 100) state.selected.insert (x); state.changed(); });
            select.addItem ("Soft (velocity below 50)", [this] { state.selected.clear(); for (auto* x : state.seq().getNotes()) if (x->getVelocity() < 50) state.selected.insert (x); state.changed(); });
            m.addSubMenu ("Select", select);

            m.addSeparator();
            m.addItem ("Copy  (Cmd C)", ! sel.empty(), false, [this] { copy(); });
            m.addItem ("Paste  (Cmd V)", ! clipboard().empty(), false, [this] { state.begin ("Paste notes"); paste(); });
            m.addItem ("Duplicate  (Cmd D)", ! sel.empty(), false, [this] { state.begin ("Duplicate notes"); duplicate(); });
            m.addItem ("Delete", ! sel.empty(), false, [this] { state.begin ("Delete notes"); for (auto* n : state.selection()) state.seq().removeNote (*n, state.um()); });
            m.showMenuAsync (atMouse ? juce::PopupMenu::Options().withMousePosition() : juce::PopupMenu::Options().withTargetComponent (&toolsButton));
        }

        double beatsFromMs (double ms)
        {
            const double bpm = state.edit.tempoSequence.getBpmAt (state.clip->getPosition().getStart());
            return ms / 1000.0 * bpm / 60.0;
        }

        void selectEvery (int n)
        {
            auto all = mt::allNotes (*state.clip);
            mt::sortByTime (all);
            state.selected.clear();
            for (size_t i = 0; i < all.size(); i += (size_t) n) state.selected.insert (all[i]);
            state.changed();
        }

        void selectChordVoice (bool top)
        {
            auto all = mt::allNotes (*state.clip);
            std::map<long long, te::MidiNote*> pick;
            for (auto* n : all)
            {
                const auto key = (long long) std::llround (mt::start (n) * 960.0);
                auto it = pick.find (key);
                if (it == pick.end() || (top ? n->getNoteNumber() > it->second->getNoteNumber() : n->getNoteNumber() < it->second->getNoteNumber())) pick[key] = n;
            }
            state.selected.clear();
            for (auto& [k, n] : pick) state.selected.insert (n);
            state.changed();
        }
    };

    //==============================================================================
    /** The editor's window: one at a time, retargeted to whichever MIDI clip is opened. */
    class MidiEditorWindow : public juce::DocumentWindow
    {
    public:
        MidiEditorWindow (te::MidiClip& clip, View v, juce::KeyListener* transportKeys)
            : juce::DocumentWindow ("MIDI Editor", colours::panel, juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setResizable (true, false);
            setResizeLimits (640, 360, 4000, 3000);
            open (clip, v);
            centreWithSize (1240, 700);
            juce::ignoreUnused (transportKeys);
        }

        void open (te::MidiClip& clip, View v)
        {
            if (editor == nullptr || editor->getClip() != &clip)
            {
                editor = new MidiEditor (clip, v);
                setContentOwned (editor, false);
            }
            else editor->showView (v);
            setName ("MIDI Editor  -  " + clip.getName() + (clip.getTrack() ? "  (" + clip.getTrack()->getName() + ")" : juce::String()));
            setVisible (true);
            toFront (true);
            editor->grabKeyboardFocus();
        }

        void closeButtonPressed() override { setVisible (false); }

        te::MidiClip* getClip() const { return editor != nullptr ? editor->getClip() : nullptr; }

    private:
        MidiEditor* editor = nullptr;   // owned by the window
    };
}
