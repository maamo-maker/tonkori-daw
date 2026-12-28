#pragma once
// MIDI editor, part 3: the editor itself (toolbar, views, MIDI tools, keys) and its window.

#include "midi/MidiEditorViews.h"
#include "ui/ContextMenu.h"
#include "midi/MidiToolsPanel.h"
#include "midi/NoteFilter.h"
#include "midi/ExpressionLane.h"
#include "music/ScoreEdit.h"            // Build 61: the score view's keys

namespace tonkori::midiedit
{
    class MidiEditor : public juce::Component, private juce::ChangeListener, private juce::Timer,
                       private te::MidiInputDevice::MidiKeyChangeDispatcher::Listener
    {
    public:
        MidiEditor (te::MidiClip& clip, View startView) : state (clip), ruler (state), keys (state), grid (state), chordStrip (state), shapeButton (state),
                                                          drumLabels (state), drums (state), score (state), panel (state)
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
                b->onClick = [this, i] { if (viewButtons[i]->getToggleState()) { state.view = (View) i; layoutViews(); state.changed(); } };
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
            gridBox.setComponentID ("midi.grid");
            gridBox.addSeparator();
            gridBox.addItem ("Adaptive", adaptiveId);
            gridBox.addItem ("Free", freeId);
            showGridValue();
            gridBox.onChange = [this]
            {
                state.snap = gridBox.getSelectedId() != freeId;
                state.adaptive = gridBox.getSelectedId() == adaptiveId;
                state.adaptiveStep = 0;
                if (state.snap && ! state.adaptive) state.gridIndex = gridBox.getSelectedId() - 1;
                snapButton.setToggleState (state.snap, juce::dontSendNotification);
                state.changed();
            };
            gridBox.setTooltip ("Grid: for drawing, moving, quantising and the drum steps; or Free: nothing snaps (Cmd+4)");
            snapButton.setClickingTogglesState (true);
            snapButton.setToggleState (true, juce::dontSendNotification);
            snapButton.onClick = [this] { state.snap = snapButton.getToggleState(); showGridValue(); };
            snapButton.setTooltip ("Snap to the grid (hold Cmd while dragging for free movement)");
            keyBox.addItemList ({ "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 1);
            keyBox.setSelectedItemIndex (state.scale.root, juce::dontSendNotification);
            scaleBox.addItemList (notes::Scale::types(), 1);
            scaleBox.setSelectedItemIndex (state.scale.type, juce::dontSendNotification);
            keyBox.onChange = scaleBox.onChange = [this] { state.setScale (keyBox.getSelectedItemIndex(), scaleBox.getSelectedItemIndex()); };
            keyBox.setTooltip ("The clip's key, kept with it (a new clip begins with the last one chosen): shades the scale's rows, and is used by Snap to Scale, chords and the score's key signature");
            foldButton.setClickingTogglesState (true);
            foldButton.setToggleState (EditorState::fold, juce::dontSendNotification);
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
                const auto types = laneTypes();
                state.lane = types[(size_t) juce::jlimit (0, (int) types.size() - 1, laneBox.getSelectedItemIndex())];
                layoutViews();
                state.changed();
            };
            for (int t : laneTypes())
                laneBox.addItem (ControllerLane::laneName (t), laneBox.getNumItems() + 1);
            laneBox.setSelectedItemIndex (0, juce::dontSendNotification);
            laneBox.setTooltip ("What the lane under the notes shows and edits");
            panelButton.setClickingTogglesState (true);
            panelButton.setToggleState (true, juce::dontSendNotification);
            panelButton.setTooltip ("The panel at the left: the selected notes' numbers, and the tools that transform notes and make them");
            panelButton.onClick = [this] { panel.setVisible (panelButton.getToggleState()); resized(); };
            popButton.setTooltip ("Open the editor in a window of its own, or dock it under the arrangement (Cmd-Opt-E: larger)");
            popButton.onClick = [this] { if (onPopOut) onPopOut(); };
            scaleKeyButton.setClickingTogglesState (true);
            scaleKeyButton.setToggleState (true, juce::dontSendNotification);
            scaleKeyButton.setTooltip ("Highlight the scale's rows (K). Fold to the scale: G");
            scaleKeyButton.onClick = [this] { state.highlightScale = scaleKeyButton.getToggleState(); state.changed(); };
            panel.onApplied = [this] { state.showSelection(); grab(); };
            stepButton.setClickingTogglesState (true);
            stepButton.setTooltip ("Step input: notes played on the keyboard are written at the step cursor, a grid step each; "
                                   "a chord goes in together. Right arrow: a rest; left arrow: back a step");
            stepButton.onClick = [this] { setStepInput (stepButton.getToggleState()); };
            addAndMakeVisible (stepButton);
            previewButton.setClickingTogglesState (true);
            previewButton.setToggleState (EditorState::preview, juce::dontSendNotification);
            previewButton.setTooltip ("Preview: notes clicked, drawn and moved, and the keys, are heard");
            previewButton.setComponentID ("midi.preview");
            previewButton.setWantsKeyboardFocus (false);
            previewButton.onClick = [this] { EditorState::preview = previewButton.getToggleState(); };
            addAndMakeVisible (previewButton);
            for (auto* l : { &lane, &laneTwo })
            {
                auto* head = l == &lane ? &laneHead : &laneTwoHead;
                l->onReadout = [head] (const juce::String& v) { head->say (v); };
                l->onResize = [this] (double by) { setLaneHeight (laneH + juce::roundToInt (by)); };
                l->onWheel = [this] (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { grid.mouseWheelMove (e.getEventRelativeTo (&grid), w); };
                l->onHover = [this] (te::MidiNote* n)
                {
                    if (! hoverRect.isEmpty()) grid.repaint (hoverRect);
                    hoverRect = n != nullptr ? grid.noteRect (n).expanded (4.0f).getSmallestIntegerContainer() : juce::Rectangle<int>();
                    if (! hoverRect.isEmpty()) grid.repaint (hoverRect);
                };
                head->name = [this, l] { return ControllerLane::laneName (l == &lane ? state.lane : state.lane2); };
                head->onClick = [this, l] { chooseLane (l == &lane); };
            }
            for (auto* l : { &ownLane, &ownLaneTwo })
            {
                const bool first = l == &ownLane;
                auto& like = first ? lane : laneTwo;
                l->onReadout = like.onReadout; l->onHover = like.onHover; l->onResize = like.onResize; l->onWheel = like.onWheel;
                l->onContextMenu = [this, first] (const juce::MouseEvent&) { showLaneMenu (first); };
                addChildComponent (l);
            }
            addAndMakeVisible (laneHead);
            addChildComponent (laneTwo);
            addChildComponent (laneTwoHead);
            addAndMakeVisible (divider);
            keys.onWheel = [this] (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { grid.mouseWheelMove (e.getEventRelativeTo (&grid), w); };
            stepButton.setWantsKeyboardFocus (false);
            keyDispatcher->listeners.add (this);
            addAndMakeVisible (panel);
            for (auto* c : std::initializer_list<juce::Component*> { &panelButton, &popButton, &scaleKeyButton })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (c);
            }
            for (auto* c : std::initializer_list<juce::Component*> { &gridBox, &snapButton, &keyBox, &scaleBox, &foldButton, &ghostButton, &toolsButton, &info, &laneBox })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (c);
            }
            info.setFont (mono (11.0f));
            info.setColour (juce::Label::textColourId, colours::textDim);
            info.setJustificationType (juce::Justification::centredRight);

            grid.onContextMenu = drums.onContextMenu = [this] (const juce::MouseEvent&) { showToolsMenu (true); };
            lane.onContextMenu = [this] (const juce::MouseEvent&) { showLaneMenu (true); };
            laneTwo.onContextMenu = [this] (const juce::MouseEvent&) { showLaneMenu (false); };
            filters.onClose = [this] { showFilters (false); };
            filters.onLayout = [this] { layoutViews(); };
            chordStrip.onHide = [this] { showChordNames (false); };
            drums.onScroll = [this] (int r) { drumLabels.scrollRows = r; drumLabels.repaint(); };
            for (auto* c : std::initializer_list<juce::Component*> { &filters, &clipBars, &overview, &ruler, &chordStrip, &keys, &grid, &lane, &shapeButton, &drumLabels, &drums, &score }) addChildComponent (c);
            viewButtons[(int) state.view]->setToggleState (true, juce::dontSendNotification);
            layoutViews();
            setSize (1240, 680);
            // Build 63: the playhead glides on the display's own refresh and only its strips are redrawn; Follow's page
            // turns ease
            vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double now) { frame (now); });
        }

        ~MidiEditor() override
        {
            keyDispatcher->listeners.remove (this);
            routeKeyboard (false);
            state.removeChangeListener (this);
        }

        /** Notes played on a MIDI keyboard (the engine gathers those that come together, as a chord). */
        /** Step input on or off (the Step button). The cursor starts at the playhead if it is in the clip, else at
            the clip's start. */
        void setStepInput (bool on)
        {
            stepButton.setToggleState (on, juce::dontSendNotification);
            state.stepInput = on;
            routeKeyboard (on);
            held.clear();
            lastEntered.clear();
            if (on)
            {
                const auto cb = state.heardBeats();
                const double ph = state.playheadEditBeat();
                state.stepCursor = state.snapEditBeat (cb.contains (ph) ? ph : cb.getStart(), true);
            }
            state.changed();
            grab();
        }

        /** Notes played on a MIDI keyboard (the engine gathers those that come together, as a chord). With Step on,
            each chord goes in at the step cursor, a grid step long, and the cursor moves on (Logic, Cubase). */
        void midiKeyStateChanged (te::AudioTrack* track, const juce::Array<int>& notesOn, const juce::Array<int>& vels, const juce::Array<int>& notesOff) override
        {
            if (! state.stepInput || state.clip == nullptr) return;
            if (track != nullptr && track != state.clip->getTrack()) return;     // once, for the clip's own track
            for (int n : notesOff) held.erase (n);
            if (notesOn.isEmpty()) return;
            state.begin ("Step input");
            const double len = state.grid();
            const double at = state.contentBeatOf (state.stepCursor);
            lastEntered.clear();
            for (int i = 0; i < notesOn.size(); ++i)
            {
                state.seq().addNote (notesOn[i], te::BeatPosition::fromBeats (at), te::BeatDuration::fromBeats (len * stepFill),
                                     juce::jlimit (1, 127, vels[i]), 0, state.um());
                held.insert (notesOn[i]);
                lastEntered.push_back (notesOn[i]);
            }
            lastEnteredAt = at;
            moveStepCursor (len);
            state.changed();
        }
        /** Right-click in the lane: what it shows, what a drag draws, and what can be done to its values. */
        void showLaneMenu (bool first = true)
        {
            const int shows = first ? state.lane : state.lane2;
            juce::PopupMenu m, show, draw;
            m.addSectionHeader (ControllerLane::laneName (shows));
            const auto types = laneTypes();
            for (size_t i = 0; i < types.size(); ++i)
                show.addItem (ControllerLane::laneName (types[i]), true, types[i] == shows, [this, first, t = types[i]] { showInLane (first, t); });
            show.addSeparator();
            show.addItem ("A second lane", true, twoLanes, [this] { showSecondLane (! twoLanes); });
            m.addSubMenu ("Show in the lane", show);
            if (ExpressionLane::shows (shows))
            {
                auto& own = first ? ownLane : ownLaneTwo;
                const auto kind = ExpressionLane::kindOf (shows);
                namespace ex = tonkori::expression;
                m.addSeparator();
                if (const auto v = own.menuValue()) m.addItem ("This point: " + own.said (*v) + "...", [this, &own, v = *v, kind] { askValue (own, v, kind); });
                const bool some = ! state.selection().empty();
                m.addItem (juce::String ("Clear ") + juce::String (ex::nameOf (kind)).toLowerCase() + (some ? " of the selected notes" : " of all notes"),
                           [this, kind] { state.inEach ([&] { state.begin ("Clear " + juce::String (ex::nameOf (kind)).toLowerCase()); for (auto* n : mt::orAll (*state.clip, state.selection())) ex::write (*n, kind, {}, state.um()); }); state.changed(); });
                m.addItem (some ? "Clear bend, slide and pressure of the selected notes" : "Clear bend, slide and pressure of all notes",
                           [this] { state.inEach ([&] { state.begin ("Clear expression"); for (auto* n : mt::orAll (*state.clip, state.selection())) ex::clear (*n, state.um()); }); state.changed(); });
                if (kind == ex::Kind::bend)
                {
                    juce::PopupMenu far;
                    far.addItem ("As far as the bends go", true, ExpressionLane::bendRange == 0, [this] { ExpressionLane::bendRange = 0; state.changed(); });
                    for (int r : { 2, 7, 12, 24, 48 }) far.addItem (juce::String (r) + " semitones", true, ExpressionLane::bendRange == r, [this, r] { ExpressionLane::bendRange = r; state.changed(); });
                    m.addSubMenu ("The lane shows", far);
                }
                m.addSeparator();
                m.addItem ("Play as MPE", true, state.clip->getMPEMode(), [this] { state.begin ("Play as MPE"); state.clip->setMPEMode (! state.clip->getMPEMode()); state.changed(); });
                tonkori::ui::showMenu ("midi.lane", m, juce::PopupMenu::Options().withTargetComponent (&own).withMousePosition());
                return;
            }
            for (auto k : { mt::DrawShape::free, mt::DrawShape::line, mt::DrawShape::curve, mt::DrawShape::sine,
                            mt::DrawShape::triangle, mt::DrawShape::square, mt::DrawShape::saw })
                draw.addItem (mt::drawShapeName (k), true, state.drawShape == k, [this, k] { state.drawShape = k; state.changed(); });
            m.addSubMenu ("Draw", draw);
            m.addSeparator();
            const auto sel = state.selection();
            auto run = [this] (const juce::String& what, std::function<void (te::MidiClip&, const mt::Notes&)> f)
            {
                return [this, what, f]
                {
                    state.begin (what);
                    auto notes = state.selection();
                    if (notes.empty()) notes = mt::allNotes (*state.clip);
                    f (*state.clip, notes);
                    state.changed();
                };
            };
            const juce::String which = sel.empty() ? "all notes" : juce::String ((int) sel.size()) + " selected";
            if (shows == EditorState::laneVelocity)
            {
                m.addItem ("Compress the velocities (" + which + ")", run ("Compress velocity", [] (auto& c, auto& n) { mt::scaleVelocity (c, n, 0.5); }));
                m.addItem ("Expand the velocities (" + which + ")", run ("Expand velocity", [] (auto& c, auto& n) { mt::scaleVelocity (c, n, 1.5); }));
                m.addItem ("Humanise the velocities, +/- 8 (" + which + ")",
                           run ("Humanise velocity", [] (auto& c, auto& n) { mt::humanise (c, n, 0.0, 8, juce::Random::getSystemRandom().nextInt()); }));
                m.addItem ("All to 100 (" + which + ")", run ("Velocity 100", [] (auto& c, auto& n) { mt::setVelocity (c, n, 100); }));
            }
            else if (shows == EditorState::laneChance)
            {
                m.addItem ("Chance back to 100 % (" + which + ")", run ("Chance 100 %", [this] (auto&, auto& n)
                {
                    for (auto* x : n) mt::setChanceWithGroup (*state.clip, *x, 1.0);
                    state.variationChanged();
                }));
            }
            else if (shows >= 0)
            {
                auto clearIn = [this, shows] (std::optional<juce::Range<double>> span)
                {
                    state.begin ("Clear " + ControllerLane::laneName (shows));
                    std::vector<te::MidiControllerEvent*> kill;
                    for (auto* c : state.seq().getControllerEvents())
                        if (c->getType() == shows
                             && (! span || span->contains (state.editBeatOf (c->getBeatPosition().inBeats())))) kill.push_back (c);
                    for (auto* c : kill) state.seq().removeControllerEvent (*c, state.um());
                    state.changed();
                };
                m.addItem ("Clear it in the time selection", state.timeSel.has_value(), false, [clearIn, this] { clearIn (state.timeSel); });
                m.addItem ("Clear it in the whole clip", [clearIn] { clearIn (std::nullopt); });
            }
            tonkori::ui::showMenu ("midi.lane", m, juce::PopupMenu::Options().withTargetComponent (first ? &lane : &laneTwo).withMousePosition());
        }

        /** Note colours: 0 the track's colour by velocity, 1 a velocity heat scale, 2 a hue per pitch class. */
        void setNoteColours (int mode)
        {
            EditorState::colourMode = juce::jlimit (0, 2, mode);
            state.changed();
        }

        /** The chord names strip over the notes. */
        void showChordNames (bool show)
        {
            EditorState::showChords = show;
            layoutViews();
            state.changed();
        }

        ChordStrip& getChordStrip() { return chordStrip; }
        ClipBars& getClipBars() { return clipBars; }
        Keyboard& getKeys()         { return keys; }
        Ruler& getRuler()           { return ruler; }
        NoteGrid& getGrid()         { return grid; }

        te::MidiClip* getClip() const { return state.clip.get(); }
        void showView (View v) { viewButtons[(int) v]->triggerClick(); }
        EditorState& getState() { return state; }
        ControllerLane& getLane() { return lane; }
        ToolsPanel& getPanel() { return panel; }
        ControllerLane& getSecondLane() { return laneTwo; }
        LaneHead& getLaneHead() { return laneHead; }
        ExpressionLane& getOwnLane() { return ownLane; }
        /** What a lane shows: the first, or the second under it. */
        void showInLane (bool first, int what)
        {
            const auto types = laneTypes();
            if (first) laneBox.setSelectedItemIndex ((int) std::distance (types.begin(), std::find (types.begin(), types.end(), what)), juce::sendNotificationSync);
            else { state.lane2 = what; layoutViews(); state.changed(); }
        }
        void showSecondLane (bool show) { twoLanes = show; layoutViews(); state.changed(); }
        int getLaneHeight() const { return laneH; }
        void setLaneHeight (int h) { laneH = juce::jlimit (36, 320, h); layoutViews(); }

        /** Live's multi-clip editing: more clips shown (and edited) with this one, up to eight. */
        void addClips (const std::vector<te::MidiClip*>& more)
        {
            for (auto* c : more)
                if (c != nullptr) state.open (*c);
            layoutViews();
            state.changed();
        }

        /** The host's: move the editor between its dock and a window. */
        std::function<void()> onPopOut;
        /** The host's: Cmd-Opt-E, the docked editor larger or back. */
        std::function<void()> onMaximise;
        void setDocked (bool d) { popButton.setButtonText (d ? "Window" : "Dock"); }

        void grab() { grid.grabKeyboardFocus(); }

        /** Shows the clip as it opens: its length across, its notes down (Live opens on the clip). */
        void fitOnOpen()
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MidiEditor> (this)]
            {
                if (safe == nullptr) return;
                safe->state.fitTime();
                safe->state.fitPitches();
            });
        }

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
            panelButton.setBounds (bar.removeFromLeft (52)); bar.removeFromLeft (6);
            popButton.setBounds (bar.removeFromRight (64)); bar.removeFromRight (6);
            stepButton.setBounds (bar.removeFromRight (48)); bar.removeFromRight (6);
            for (auto* b : viewButtons) { b->setBounds (bar.removeFromLeft (74)); bar.removeFromLeft (1); }
            bar.removeFromLeft (10);
            for (auto* b : toolButtons) { b->setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (1); }
            bar.removeFromLeft (10);
            gridBox.setBounds (bar.removeFromLeft (92)); bar.removeFromLeft (3);
            snapButton.setBounds (bar.removeFromLeft (46)); bar.removeFromLeft (10);
            keyBox.setBounds (bar.removeFromLeft (54)); bar.removeFromLeft (3);
            scaleBox.setBounds (bar.removeFromLeft (118)); bar.removeFromLeft (3);
            scaleKeyButton.setBounds (bar.removeFromLeft (26)); bar.removeFromLeft (8);
            foldButton.setBounds (bar.removeFromLeft (44)); bar.removeFromLeft (3);
            ghostButton.setBounds (bar.removeFromLeft (56)); bar.removeFromLeft (10);
            toolsButton.setBounds (bar.removeFromLeft (92)); bar.removeFromLeft (10);
            laneBox.setBounds (bar.removeFromLeft (150));
            info.setBounds (bar.withTrimmedLeft (8));
            info.setVisible (bar.getWidth() >= 140);           // a cut-off readout is noise: it shows when it fits
            if (panel.isVisible()) panel.setBounds (r.removeFromLeft (232));
            content = r;
            layoutViews();
        }

        /** Live 12's keys in its MIDI note editor, and a few from Logic and Cubase where Live has none. */
        bool keyPressed (const juce::KeyPress& k) override
        {
            // several clips open: what is done to notes is done in each clip that has some selected (or in all, when none is)
            if (state.edited().size() > 1 && worksOnNotes (k))
            {
                const auto number = typed;
                bool done = false;
                state.inEach ([&] { typed = number; done = key (k) || done; });
                return done;
            }
            return key (k);
        }
        /** Whether a key changes the selected notes, clip by clip (choosing, drawing, looking and copying go over them all). */
        bool worksOnNotes (const juce::KeyPress& k) const
        {
            const auto mods = k.getModifiers();
            const int code = k.getKeyCode();
            const bool cmd = mods.isCommandDown(), shift = mods.isShiftDown(), opt = mods.isAltDown();
            if (state.picked != EditorState::Held::none || state.stepInput) return false;
            if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) return ! cmd && ! state.selected.empty();
            if (code == juce::KeyPress::returnKey) return typed.isNotEmpty() || (cmd && ! shift && ! opt);
            const bool upDown = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey, across = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
            if (upDown) return ! (opt && ! cmd) && chopped.parts == 0 && (! state.selected.empty() || cmd);
            if (across) return ! opt && ! state.selected.empty();
            const auto chr = juce::CharacterFunctions::toUpperCase (cmd && code > 32 && code < 127 ? (juce::juce_wchar) code : k.getTextCharacter());
            if (cmd) return (chr == 'E' && ! shift && ! opt && ! state.selected.empty()) || (chr == 'J' && ! shift) || (chr == 'U' && ! shift) || chr == 'G' || (chr == 'D' && ! shift && ! state.selected.empty());
            return ! opt && (chr == 'Q' || chr == 'L' || chr == '0') && typed.isEmpty();
        }
        bool key (const juce::KeyPress& k)
        {
            namespace mt = tonkori::midi;
            auto sel = state.selection();
            const auto mods = k.getModifiers();
            const int code = k.getKeyCode();
            const bool cmd = mods.isCommandDown(), shift = mods.isShiftDown(), opt = mods.isAltDown();
            auto act = [this] (const juce::String& what, std::function<void()> f) { state.begin (what); f(); state.changed(); return true; };
            // (with Opt or Cmd held the character is another one, or none: the key itself says which it is)
            const auto chr = juce::CharacterFunctions::toUpperCase ((opt || cmd) && code > 32 && code < 127 ? (juce::juce_wchar) code : k.getTextCharacter());
            const bool up = code == juce::KeyPress::upKey, down = code == juce::KeyPress::downKey, left = code == juce::KeyPress::leftKey, right = code == juce::KeyPress::rightKey;
            const auto afterChop = std::exchange (chopped, {});

            // (first in that view: there the figures are note values and the letters are notes)
            if (state.view == View::score) { state.begin ("Score"); if (tonkori::scoreedit::handleKey (state, k)) { state.changed(); return true; } }   // Build 61: score entry
            // a number typed with notes selected, then Return: their velocity
            if (typed.isNotEmpty() || (! sel.empty() && ! mods.isAnyModifierKeyDown() && chr >= '1' && chr <= '9'))
            {
                if (! mods.isAnyModifierKeyDown() && chr >= '0' && chr <= '9') { if (typed.length() < 3) typed << juce::String::charToString (chr); showTyped(); return true; }
                const int v = std::exchange (typed, {}).getIntValue();
                if (code == juce::KeyPress::returnKey) return act ("Velocity", [this, sel, v] { mt::setVelocity (*state.clip, sel, juce::jlimit (1, 127, v)); });
                state.notesChanged();                                    // (the readout again)
                if (code == juce::KeyPress::escapeKey || code == juce::KeyPress::backspaceKey) return true;
            }

            if (state.picked != EditorState::Held::none && ! opt)
            {
                using H = EditorState::Held;
                if (code == juce::KeyPress::escapeKey) { state.picked = H::none; state.changed(); return true; }
                const double g = state.grid();
                if (const auto l = mt::loopOf (*state.clip); state.picked == H::loop && l && ! shift)
                {
                    const double len = l->getLength(), a = l->getStart(), dir = right || up ? 1.0 : -1.0;
                    if (cmd && chr == 'D') { state.doubleLoop(); return true; }
                    if (left || right || up || down)
                    {
                        state.begin ("Clip loop");
                        if (cmd && (up || down)) state.placeLoop (l->withLength (juce::jmax (1.0 / 16.0, up ? len * 2.0 : len * 0.5)));
                        else if (cmd)            state.placeLoop (l->withLength (juce::jmax (1.0 / 16.0, len + dir * g)));
                        else                     state.placeLoop (l->movedToStartAt (juce::jmax (0.0, a + dir * (up || down ? len : g))));
                        return true;
                    }
                }
                if ((state.picked == H::start || state.picked == H::end) && (left || right) && ! cmd && ! shift)
                {
                    const bool start = state.picked == H::start;
                    state.begin (start ? "Clip start" : "Clip end");
                    state.placeEdge (start, (start ? state.clipBeats().getStart() : state.clipBeats().getEnd()) + (right ? g : -g));
                    return true;
                }
            }

            if (cmd && shift && ! opt && (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)) { state.deleteTime(); return true; }
            if (code == juce::KeyPress::escapeKey) { state.clearSelection(); state.timeSel.reset(); state.changed(); return true; }
            if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
                return act ("Delete notes", [this, sel] { for (auto* n : sel) state.seq().removeNote (*n, state.um()); });

            if (code == juce::KeyPress::returnKey && ! mods.isAnyModifierKeyDown()) { timeOrNotes(); return true; }
            if (code == juce::KeyPress::returnKey && cmd && ! shift && ! opt && panel.isVisible() && panel.applyNow()) return true;

            // Opt with the arrows: the nearest note, then the one before or after it in time; left and right, in its own row;
            // with Shift it is added to those selected
            if (opt && ! cmd && (up || down || ((left || right) && ! sel.empty()))) { stepToNote (up || right ? 1 : -1, left || right, shift); return true; }

            if (up || down)
            {
                const int dir = up ? 1 : -1;
                if (cmd && afterChop.parts > 0 && ! opt) { chopAgain (afterChop, dir, shift); return true; }
                // Cmd: velocity; with Shift, how far it may differ each time; with Opt, the chance to be played
                if (cmd && opt)   return act ("Chance", [this, sel, dir] { for (auto* n : mt::orAll (*state.clip, sel)) mt::setChanceWithGroup (*state.clip, *n, juce::jlimit (0.0, 1.0, notevar::chanceOf (*n) + 0.1 * dir)); state.variationChanged(); });
                if (cmd && shift) return act ("Velocity range", [this, sel, dir] { for (auto* n : mt::orAll (*state.clip, sel)) notevar::setVelRange (*n, notevar::velRangeOf (*n) + 5 * dir, state.um()); state.variationChanged(); });
                if (cmd)          return act ("Velocity", [this, sel, dir] { mt::offsetVelocity (*state.clip, sel, dir * 5); });
                // by themselves they transpose (a scale degree when a scale is set and shown); with Shift, an octave
                return act ("Transpose", [this, sel, dir, shift]
                {
                    if (shift) mt::transpose (*state.clip, sel, 12 * dir);
                    else if (state.scale.type != 0 && state.highlightScale) mt::transposeInScale (*state.clip, sel, dir, state.scale);
                    else mt::transpose (*state.clip, sel, dir);
                    if (! sel.empty()) { state.audition (sel.front()->getNoteNumber(), sel.front()->getVelocity(), 160); mt::settleOverlaps (*state.clip, state.selected); }
                });
            }
            if (state.stepInput && ! mods.isAnyModifierKeyDown() && (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey))
            {
                const double g = state.grid();
                const bool holding = ! held.empty() && ! lastEntered.empty();
                if (code == juce::KeyPress::rightKey && holding)
                {
                    // Live: keys still held, Right makes the notes just played a step longer
                    state.begin ("Step input: longer");
                    for (auto* n : enteredNotes())
                        n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (n->getLengthBeats().inBeats() + g), state.um());
                    moveStepCursor (g);
                }
                else if (code == juce::KeyPress::leftKey && holding)
                {
                    // Live: keys still held, Left takes the notes just played out again
                    state.begin ("Step input: take back");
                    for (auto* n : enteredNotes()) state.seq().removeNote (*n, state.um());
                    state.stepCursor = state.editBeatOf (lastEnteredAt);
                    lastEntered.clear();
                }
                else state.stepCursor = juce::jmax (state.heardBeats().getStart(), state.stepCursor + (code == juce::KeyPress::rightKey ? g : -g));     // a rest, or back
                state.changed();
                return true;
            }
            if (left || right)
            {
                const double dir = left ? -1.0 : 1.0, step = cmd ? state.grid() / 16.0 : state.grid();
                if (! sel.empty())
                {
                    // the selected notes: moved by the grid; with Shift longer or shorter; with Cmd by a sixteenth of it
                    if (shift) return act ("Note length", [this, sel, dir, step] { for (auto* n : sel) mt::set (*state.clip, n, mt::start (n), juce::jmax (state.grid() / 16.0, mt::length (n) + dir * step)); mt::settleOverlaps (*state.clip, state.selected); });
                    return act ("Nudge notes", [this, sel, step, dir] { for (auto* n : sel) mt::set (*state.clip, n, juce::jmax (mt::earliest (*state.clip), mt::start (n) + dir * step), mt::length (n)); mt::settleOverlaps (*state.clip, state.selected); });
                }
                // none: the cursor, by the grid, or with Opt to where a note begins or ends; with Shift, time selected from it
                auto from = [&] (double b) -> double
                {
                    if (opt) return state.editBeatOf (mt::nextEdge (*state.clip, state.contentBeatOf (b), (int) dir).value_or (state.contentBeatOf (b)));
                    if (cmd) return b + dir * step;
                    return (dir > 0 ? std::floor (b / step + 1.0e-6) + 1.0 : std::ceil (b / step - 1.0e-6) - 1.0) * step;
                };
                if (shift) extendTime (from);
                else { state.timeSel.reset(); state.cursorTo (from (state.cursorBeat())); }
                state.changed();
                return true;
            }
            if (code == juce::KeyPress::homeKey || code == juce::KeyPress::endKey)
            {
                const auto cb = state.heardBeats();
                state.cursorTo (code == juce::KeyPress::homeKey ? cb.getStart() : cb.getEnd());
                state.changed();
                return true;
            }
            if (code == juce::KeyPress::pageUpKey || code == juce::KeyPress::pageDownKey)
            {
                // an octave, with Shift a row, with Cmd across by most of the view
                const int dir = code == juce::KeyPress::pageUpKey ? 1 : -1;
                if (cmd) state.viewStart -= dir * state.viewWidth / state.pxPerBeat * 0.8;
                else state.topPitch = juce::jlimit (8, 127, state.topPitch + dir * (shift ? 1 : 12));
                state.hand();
                state.changed();
                return true;
            }

            if (cmd && opt && chr == 'E') { if (onMaximise) onMaximise(); return true; }
            if (cmd)
            {
                switch (chr)
                {
                    case 'A':
                        if (shift) { std::set<te::MidiNote*> rest; for (auto* n : state.seq().getNotes()) if (! state.isSelected (n)) rest.insert (n); state.selected.swap (rest); state.notesChanged(); }
                        else state.selectAll();
                        return true;
                    case 'D': if (shift) { state.duplicateTime(); return true; }
                              return act ("Duplicate notes", [this] { duplicate(); });
                    case 'C': copy(); return true;
                    case 'X': copy(); return act ("Cut notes", [this] { for (auto* n : state.selectionAll()) state.removeNote (*n); });
                    case 'V': return act ("Paste notes", [this] { paste(); });
                    case 'Z': shift ? state.edit.getUndoManager().redo() : state.edit.getUndoManager().undo(); return true;
                    case 'J':
                        if (shift) { state.crop(); return true; }
                        if (opt) return act ("Fit to time range", [this, sel] { fitToTimeRange (sel); });
                        return act ("Join notes", [this, sel] { mt::join (*state.clip, sel); });
                    case 'I': if (shift) break;
                              state.insertTime(); return true;
                    case 'E': if (shift) { splitClip(); return true; }
                              return act ("Split notes", [this, sel] { splitNotes (sel); });
                    case 'U':
                        if (shift) { showQuantiseSettings(); return true; }
                        return act ("Quantise", [this, sel] { quantiseWithSettings (sel); });
                    case 'G':
                        return act (shift ? "Ungroup notes" : "Group notes", [this, sel, shift]
                        {
                            const int g = shift ? 0 : notevar::nextGroup (state.seq());
                            for (auto* n : sel) notevar::setGroup (*n, g, state.um(), EditorState::groupsPlayAll);
                            state.variationChanged();
                        });
                    case 'F': showFindAndSelect(); return true;
                    case '1': if (state.adaptive) --state.adaptiveStep; else state.gridIndex = narrowerGrid (state.gridIndex); showGridValue(); state.changed(); return true;
                    case '2': if (state.adaptive) ++state.adaptiveStep; else state.gridIndex = widerGrid (state.gridIndex); showGridValue(); state.changed(); return true;
                    case '3': state.adaptive = false; state.gridIndex = tripletOf (state.gridIndex); showGridValue(); state.changed(); return true;
                    case '4': snapButton.triggerClick(); return true;
                    case '5': state.adaptive = ! state.adaptive; state.adaptiveStep = 0; showGridValue(); state.changed(); return true;
                    default: break;
                }
                return false;
            }

            if (opt && ! shift && (chr == '=' || chr == '+' || chr == '-'))
            {
                // the rows taller or shorter, about the middle of the view
                const int mid = state.topIndex() + (int) (state.viewHeight / state.rowH * 0.5f);
                state.rowH = juce::jlimit (5.0f, 40.0f, state.rowH * (chr == '-' ? 1.0f / 1.25f : 1.25f));
                const auto& rows = state.rows();
                state.topPitch = rows[(size_t) juce::jlimit (0, (int) rows.size() - 1, mid - (int) (state.viewHeight / state.rowH * 0.5f))];
                state.changed();
                return true;
            }

            if (! opt && ! mods.isCtrlDown())
            {
                switch (chr)
                {
                    case 'B': holdKey ('B', Tool::draw); return true;          // draw, and back; held, only while it is held
                    case 'E': holdKey ('E', Tool::split); return true;         // split, the same
                    case '0': return act ("Deactivate notes", [this, sel] { mt::toggleDeactivated (*state.clip, sel); });
                    case 'F': foldButton.triggerClick(); return true;
                    case 'K': scaleKeyButton.triggerClick(); return true;
                    case 'G': state.foldToScale = ! state.foldToScale; state.changed(); return true;
                    case 'N': holdKey ('N', state.tool); return true;                                  // Focus: only the front clip
                    case 'Z': state.keepZoom(); state.zoomToSelection(); return true;
                    case 'X': state.zoomBack(); return true;
                    case 'W': state.keepZoom(); state.fitTime(); return true;                          // the clip's length, its notes' height
                    case 'H': state.keepZoom(); state.fitPitches(); return true;
                    case '+': case '=': state.zoomBy (1.4, zoomAnchor()); return true;
                    case '-': state.zoomBy (1.0 / 1.4, zoomAnchor()); return true;
                    case 'Q': return act ("Quantise", [this, sel] { quantiseWithSettings (sel); });
                    case 'L': return act ("Legato", [this, sel] { mt::legato (*state.clip, sel); });
                    case '1': case '2': case '3': case '4': toolButtons[chr - '1']->triggerClick(); return true;
                    default: break;
                }
                // (Space is the app's own Play and Stop, here as everywhere: it started from wherever the playhead was, and a
                // take stopped by it was neither filed nor saved)
            }
            return false;
        }

        struct Whole { int pitch; double start, length; };
        struct Chopped { std::vector<Whole> from; int parts = 0; };

        /** Cmd-E: the selected notes cut on the grid (Cmd Up and Down then make it more or fewer parts); with none selected, the
            notes under the edges of the time selection, else under the cursor, split there. */
        /** The clip itself split in the arrangement: at both ends of the time selected, or at the cursor. */
        void splitClip()
        {
            state.begin ("Split clip");
            auto cut = [this] (double editBeat) { te::SelectableList l; l.add (state.clip.get()); te::splitClips (l, state.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (editBeat))); };
            if (state.timeSel) { const auto r = *state.timeSel; cut (r.getEnd()); cut (r.getStart()); }          // (this clip keeps its left part each time)
            else cut (state.cursorBeat());
            state.changed();
        }

        void splitNotes (const mt::Notes& sel)
        {
            if (sel.empty())
            {
                const auto all = mt::allNotes (*state.clip);
                if (! state.timeSel) { mt::splitAt (*state.clip, all, state.contentBeatOf (state.cursorBeat())); return; }
                mt::splitAt (*state.clip, all, state.contentBeatOf (state.timeSel->getStart()));
                mt::splitAt (*state.clip, mt::allNotes (*state.clip), state.contentBeatOf (state.timeSel->getEnd()));
                return;
            }
            Chopped c;
            double longest = 0.0;
            for (auto* n : sel) { c.from.push_back ({ n->getNoteNumber(), mt::start (n), mt::length (n) }); longest = juce::jmax (longest, mt::length (n)); }
            c.parts = juce::jlimit (2, 64, juce::roundToInt (longest / state.grid()));
            const bool onGrid = longest > state.grid() * 1.001;
            const auto before = mt::allNotes (*state.clip);
            if (onGrid) mt::chop (*state.clip, sel, state.grid()); else mt::cutInto (*state.clip, sel, 2);
            std::set<te::MidiNote*> made (sel.begin(), sel.end());
            for (auto* n : mt::allNotes (*state.clip)) if (std::find (before.begin(), before.end(), n) == before.end()) made.insert (n);
            state.selected = made;
            chopped = c;
        }

        /** Cmd Up and Down right after a chop: one part more or fewer; with Shift, twice as many or half. */
        void chopAgain (const Chopped& was, int dir, bool doubled)
        {
            Chopped c = was;
            c.parts = juce::jlimit (1, 64, doubled ? (dir > 0 ? c.parts * 2 : c.parts / 2) : c.parts + dir);
            auto& um = state.edit.getUndoManager();
            um.undo();                                                    // (the last chop: the notes are whole again)
            mt::Notes whole;
            for (auto& f : c.from)
                for (auto* n : mt::allNotes (*state.clip))
                    if (n->getNoteNumber() == f.pitch && std::abs (mt::start (n) - f.start) < 1.0e-6 && std::abs (mt::length (n) - f.length) < 1.0e-6) { whole.push_back (n); break; }
            if (whole.empty()) return;
            state.begin ("Chop notes");
            const auto made = mt::cutInto (*state.clip, whole, juce::jmax (1, c.parts));
            state.selected = { made.begin(), made.end() };
            state.changed();
            chopped = c;
        }

        /** Return: what is selected as notes is selected as the time they fill, or the other way round. */
        void timeOrNotes()
        {
            const auto sel = state.selection();
            if (! sel.empty())
            {
                const auto sp = mt::span (sel);
                if (! state.timeSel) state.timeSel = juce::Range<double> (state.editBeatOf (sp.getStart()), state.editBeatOf (sp.getEnd()));
                state.selected.clear();
            }
            else if (state.timeSel)
                for (auto* n : mt::allNotes (*state.clip))
                    if (const double b = state.editBeatOf (mt::start (n)); b >= state.timeSel->getStart() - 1.0e-6 && b < state.timeSel->getEnd() - 1.0e-6) state.selected.insert (n);
            state.changed();
        }

        /** The nearest note to the cursor, or from the one selected last, the next; heard, and brought into view. */
        void stepToNote (int dir, bool sameRow, bool add)
        {
            const auto sel = state.selection();
            te::MidiNote* from = nullptr;
            if (! sel.empty())
            {
                from = state.isSelected (steppedTo) ? steppedTo : dir > 0 ? sel.back() : sel.front();
            }
            auto* to = mt::neighbour (*state.clip, from, state.contentBeatOf (state.cursorBeat()), dir, sameRow);
            if (to == nullptr) return;
            if (! add) state.selected.clear();
            state.selected.insert (to);
            steppedTo = to;
            state.audition (to->getNoteNumber(), to->getVelocity(), 160);
            const double b = state.editBeatOf (mt::start (to)), wide = state.viewWidth / state.pxPerBeat;
            const bool out = b < state.viewStart || b > state.viewStart + wide;
            if (out) state.viewStart = juce::jmax (0.0, b - wide * 0.25);
            const int row = state.rowIndexOf (to->getNoteNumber()) - state.topIndex(), shown = (int) (state.viewHeight / state.rowH);
            if (row < 0 || row >= shown) state.topPitch = juce::jlimit (0, 127, to->getNoteNumber() + shown / 2);
            if (out || row < 0 || row >= shown) state.changed(); else state.notesChanged();
        }

        /** Shift with Left and Right: time selected from the cursor on. */
        void extendTime (const std::function<double (double)>& next)
        {
            const double near = 1.0e-6;
            if (! state.timeSel || ! (std::abs (extendFrom - state.timeSel->getStart()) < near || std::abs (extendFrom - state.timeSel->getEnd()) < near))
                extendFrom = state.timeSel ? state.timeSel->getStart() : state.cursorBeat();
            const double edge = ! state.timeSel ? extendFrom : std::abs (extendFrom - state.timeSel->getStart()) < near ? state.timeSel->getEnd() : state.timeSel->getStart();
            const double to = juce::jmax (0.0, next (edge));
            if (std::abs (to - extendFrom) < near) state.timeSel.reset(); else state.timeSel = juce::Range<double>::between (extendFrom, to);
            state.cursorTo (state.timeSel ? state.timeSel->getStart() : extendFrom);
        }

        /** + and - zoom about what is selected, else about the middle of the view. */
        double zoomAnchor()
        {
            if (const auto sel = state.selection(); ! sel.empty()) { const auto sp = mt::span (sel); return state.editBeatOf ((sp.getStart() + sp.getEnd()) * 0.5); }
            if (state.timeSel) return (state.timeSel->getStart() + state.timeSel->getEnd()) * 0.5;
            return state.viewStart + state.viewWidth / state.pxPerBeat * 0.5;
        }

        void showTyped() { info.setText ("Velocity " + typed + "   (Return)", juce::dontSendNotification); info.setVisible (true); }

        /** B, E and N: the first press changes over, the next changes back. Held while the mouse works, or for longer than a
            tap, the change lasts as long as the key is held. */
        void holdKey (int key, Tool to)
        {
            if (keyHeld.key == key) return;                               // (the key repeating)
            keyHeld = { key, state.tool, state.focus, juce::Time::getMillisecondCounterHiRes() };
            if (key == 'N') { state.focus = ! state.focus; state.changed(); return; }
            chooseTool (state.tool == to ? Tool::select : to);
        }
        void chooseTool (Tool t) { toolButtons[(int) t]->setToggleState (true, juce::dontSendNotification); state.tool = t; }
        bool keyStateChanged (bool) override
        {
            if (keyHeld.key == 0 || juce::KeyPress::isKeyCurrentlyDown (keyHeld.key)) return false;
            letGoOfKey();
            return true;
        }
        /** The held key has gone up: back to what was, unless it was only a tap. */
        void letGoOfKey()
        {
            const auto h = std::exchange (keyHeld, {});
            if (h.key == 0 || juce::Time::getMillisecondCounterHiRes() - h.since < 300.0) return;
            if (h.key == 'N') { state.focus = h.focus; state.changed(); }
            else chooseTool (h.tool);
        }

        /** Cmd-Opt-J: the notes fill the time selection. */
        void fitToTimeRange (const mt::Notes& sel)
        {
            if (! state.timeSel) return;
            mt::fitToRange (*state.clip, sel, { state.contentBeatOf (state.timeSel->getStart()), state.contentBeatOf (state.timeSel->getEnd()) });
        }

        void quantiseWithSettings (const mt::Notes& sel)
        {
            mt::QuantiseOptions o;
            const auto& q = state.quantise;
            o.grid = q.gridIndex < 0 ? state.grid() : mt::grids()[(size_t) q.gridIndex].beats;
            o.starts = q.starts; o.ends = q.ends; o.strength = q.amount; o.swing = q.swing;
            mt::quantise (*state.clip, sel, o);
        }

        static int narrowerGrid (int i) { static const int next[] = { 1, 2, 3, 4, 5, 6, 6, 8, 9, 9, 3, 4, 5 }; return next[juce::jlimit (0, 12, i)]; }
        static int widerGrid (int i)    { static const int prev[] = { 0, 0, 1, 2, 3, 4, 5, 7, 7, 8, 1, 2, 3 }; return prev[juce::jlimit (0, 12, i)]; }
        static int tripletOf (int i)    { static const int t[] = { 7, 7, 7, 8, 9, 9, 9, 2, 3, 4, 7, 8, 9 }; return t[juce::jlimit (0, 12, i)]; }

        /** Cmd-Shift-U: Live's quantise settings: grid, starts / ends, amount, swing. */
        void showQuantiseSettings()
        {
            auto* aw = new juce::AlertWindow ("Quantise Settings", "Cmd-U quantises the selection (or every note) with these.", juce::MessageBoxIconType::NoIcon, this);
            juce::StringArray grids { "The editor's grid" };
            for (auto& g : mt::grids()) grids.add (g.name);
            aw->addComboBox ("grid", grids, "Grid");
            aw->getComboBoxComponent ("grid")->setSelectedItemIndex (state.quantise.gridIndex + 1);
            aw->addComboBox ("what", { "Note starts", "Note ends", "Starts and ends" }, "Quantise");
            aw->getComboBoxComponent ("what")->setSelectedItemIndex (state.quantise.starts && state.quantise.ends ? 2 : state.quantise.ends ? 1 : 0);
            aw->addTextEditor ("amount", juce::String (juce::roundToInt (state.quantise.amount * 100.0)), "Amount (%)");
            aw->addTextEditor ("swing", juce::String (juce::roundToInt (state.quantise.swing * 100.0)), "Swing (%)");
            aw->addButton ("Quantise", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Keep", 2);
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MidiEditor> (this), aw] (int r)
            {
                if (r == 0 || safe == nullptr) return;
                auto& q = safe->state.quantise;
                q.gridIndex = aw->getComboBoxComponent ("grid")->getSelectedItemIndex() - 1;
                const int what = aw->getComboBoxComponent ("what")->getSelectedItemIndex();
                q.starts = what != 1; q.ends = what >= 1;
                q.amount = juce::jlimit (0, 100, aw->getTextEditorContents ("amount").getIntValue()) / 100.0;
                q.swing = juce::jlimit (0, 100, aw->getTextEditorContents ("swing").getIntValue()) / 100.0;
                if (r == 1)
                {
                    safe->state.begin ("Quantise");
                    safe->quantiseWithSettings (safe->state.selection());
                    safe->state.changed();
                }
            }), true);
        }

        /** Find and select: a bar of filters over the ruler, on or off. */
        void showFindAndSelect() { showFilters (! filters.isVisible()); }
        void showFilters (bool show)
        {
            filters.setVisible (show);
            layoutViews();
            if (show) filters.apply();
        }
        FilterBar& getFilters() { return filters; }
        Overview& getOverview() { return overview; }

        /** The piano keys at the editor's side (the robot reads how far each is down). */
        Keyboard& keyboard() { return keys; }

    private:
        EditorState state;
        Ruler ruler;
        Keyboard keys;
        NoteGrid grid;
        ControllerLane lane { state, state.lane };
        ControllerLane laneTwo { state, state.lane2 };
        ExpressionLane ownLane { state, state.lane }, ownLaneTwo { state, state.lane2 };       // in their places, when they show what each note does by itself
        LaneHead laneHead, laneTwoHead;
        juce::Rectangle<int> hoverRect;                      // the note lit in the rows because its cap is under the mouse
        /** The line between the rows and the lanes: drag it for taller or shorter lanes. */
        struct Divider : juce::Component
        {
            explicit Divider (MidiEditor& e) : editor (e) { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void mouseDown (const juce::MouseEvent&) override { from = editor.laneH; }
            void mouseDrag (const juce::MouseEvent& e) override { editor.setLaneHeight (from - e.getDistanceFromDragStartY()); }
            MidiEditor& editor;
            int from = 0;
        } divider { *this };
        static inline bool twoLanes = false;                 // kept for every editor this session, as the lanes' height is
        ChordStrip chordStrip;
        ClipBars clipBars { state };
        FilterBar filters { state };
        Overview overview { state };
        static inline bool showOverview = true;              // the strip of the whole clip, for every editor this session
        ShapeButton shapeButton;
        DrumLabels drumLabels;
        DrumGrid drums;
        ScoreView score;
        juce::OwnedArray<juce::TextButton> viewButtons, toolButtons;
        juce::ComboBox gridBox, keyBox, scaleBox, laneBox;
        static constexpr int freeId = 100;           // the grid menu's Free: Snap off
        static constexpr int adaptiveId = 101;       // and its Adaptive: the grid follows the zoom
        void askValue (ExpressionLane& own, float v, tonkori::expression::Kind kind)
        {
            const bool bend = kind == tonkori::expression::Kind::bend;
            auto* aw = new juce::AlertWindow (tonkori::expression::nameOf (kind), bend ? "Semitones, up or down" : "0 to 127", juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("v", bend ? juce::String (v, 2) : juce::String (juce::roundToInt (v * 127.0f)));
            aw->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<ExpressionLane> (&own), aw, bend] (int r)
            {
                if (r == 0 || safe == nullptr) return;
                const auto x = (float) aw->getTextEditorContents ("v").getDoubleValue();
                safe->setMenuValue (bend ? x : x / 127.0f);
            }), true);
        }
        /** From a lane's own head: what it shows, and whether there is a second. */
        void chooseLane (bool first)
        {
            juce::PopupMenu m;
            for (int t : laneTypes())
                m.addItem (ControllerLane::laneName (t), true, t == (first ? state.lane : state.lane2), [this, t, first] { showInLane (first, t); });
            m.addSeparator();
            m.addItem ("A second lane", true, twoLanes, [this] { showSecondLane (! twoLanes); });
            tonkori::ui::showMenu ("midi.lane.shows", m, juce::PopupMenu::Options().withTargetComponent (first ? laneHead : laneTwoHead));
        }

        void showGridValue() { gridBox.setSelectedId (! state.snap ? freeId : state.adaptive ? adaptiveId : state.gridIndex + 1, juce::dontSendNotification); }
        juce::TextButton previewButton { "Hear" };
        juce::TextButton snapButton { "Snap" }, foldButton { "Fold" }, ghostButton { "Ghosts" }, toolsButton { "MIDI Tools" };
        juce::TextButton panelButton { "Notes" }, popButton { "Window" }, scaleKeyButton { "K" }, stepButton { "Step" };
        juce::SharedResourcePointer<te::MidiInputDevice::MidiKeyChangeDispatcher> keyDispatcher;

        // While Step is on, a MIDI keyboard plays the clip's track (if nothing does yet): the engine passes on only
        // the notes of inputs that play a track. Put back as it was when Step goes off.
        juce::String routedInput;
        te::EditItemID routedTrack;
        void routeKeyboard (bool on)
        {
            if (! on)
            {
                if (routedInput.isNotEmpty())
                    for (auto* in : state.edit.getAllInputDevices())
                        if (in->getInputDevice().getName() == routedInput) [[maybe_unused]] auto r = in->removeTarget (routedTrack, nullptr);
                routedInput = {};
                return;
            }
            auto* track = state.clip == nullptr ? nullptr : dynamic_cast<te::AudioTrack*> (state.clip->getTrack());
            if (track == nullptr || routedInput.isNotEmpty()) return;
            auto isMidi = [] (te::InputDeviceInstance* in)
            {
                const auto t = in->getInputDevice().getDeviceType();
                return t == te::InputDevice::physicalMidiDevice || t == te::InputDevice::virtualMidiDevice;
            };
            for (auto* in : state.edit.getAllInputDevices())
                if (isMidi (in) && in->getTargets().contains (track->itemID)) return;      // already played from a keyboard
            te::InputDeviceInstance* chosen = nullptr;
            for (auto* in : state.edit.getAllInputDevices())            // the input that hears every keyboard, else a keyboard
                if (in->getInputDevice().getDeviceType() == te::InputDevice::virtualMidiDevice) { chosen = in; break; }
            if (chosen == nullptr)
                for (auto* in : state.edit.getAllInputDevices())
                    if (in->getInputDevice().getDeviceType() == te::InputDevice::physicalMidiDevice) { chosen = in; break; }
            if (chosen != nullptr && chosen->setTarget (track->itemID, false, nullptr, 0))
            {
                routedInput = chosen->getInputDevice().getName();
                routedTrack = track->itemID;
            }
        }

        // step input: keys down now, the notes the last chord put in (pitches at a content beat)
        static constexpr double stepFill = 0.95;          // a step's note leaves a breath before the next
        std::set<int> held;
        std::vector<int> lastEntered;
        double lastEnteredAt = 0.0;

        mt::Notes enteredNotes()
        {
            mt::Notes out;
            for (auto* n : state.seq().getNotes())
                if (std::abs (n->getStartBeat().inBeats() - lastEnteredAt) < 1.0e-6
                     && std::find (lastEntered.begin(), lastEntered.end(), n->getNoteNumber()) != lastEntered.end()) out.push_back (n);
            return out;
        }

        void moveStepCursor (double by)
        {
            state.stepCursor += by;
            // the view follows the cursor
            const double w = state.viewWidth / state.pxPerBeat;
            if (state.stepCursor > state.viewStart + w * 0.9) state.viewStart = state.stepCursor - w * 0.5;
            // the clip grows to take the notes, a bar at a time
            if (state.stepCursor > state.heardBeats().getEnd())
                state.clip->setEnd (state.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (std::ceil (state.stepCursor / state.barBeats()) * state.barBeats())), true);
        }

    public:
        /** For tests: notes pressed and let go, as the engine would pass them on. */
        void playNotes (const juce::Array<int>& on, const juce::Array<int>& vel, const juce::Array<int>& off = {}) { midiKeyStateChanged (nullptr, on, vel, off); }
        juce::TextButton& getStepButton() { return stepButton; }

    private:
        ToolsPanel panel;

        static std::vector<int> laneTypes()
        {
            return { EditorState::laneVelocity, EditorState::laneChance, EditorState::laneRelease,
                     EditorState::laneBend, EditorState::laneSlide, EditorState::lanePressure, 1, 11, 64, 7, 10, 74, 2,
                     (int) te::MidiControllerEvent::pitchWheelType, (int) te::MidiControllerEvent::channelPressureType,
                     (int) te::MidiControllerEvent::aftertouchType };
        }
        juce::Label info;
        juce::Rectangle<int> content;
        static constexpr int toolbarH = 36, rulerH = 22, chordH = 20;
        static inline int laneH = 110;
        struct Clip { int pitch; double start, length; int velocity; juce::ValueTree note; };   // the note itself: MPE expression goes with it
        static std::vector<Clip>& clipboard() { static std::vector<Clip> c; return c; }

        void layoutViews()
        {
            auto r = content;
            const bool piano = state.view == View::piano, drumView = state.view == View::drums, scoreView = state.view == View::score;
            const int leftW = drumView ? 150 : 58;
            ruler.setVisible (! scoreView); keys.setVisible (piano); grid.setVisible (piano);
            drumLabels.setVisible (drumView); drums.setVisible (drumView); lane.setVisible (! scoreView && ! ExpressionLane::shows (state.lane)); ownLane.setVisible (! scoreView && ExpressionLane::shows (state.lane)); laneBox.setVisible (! scoreView);
            laneHead.setVisible (! scoreView); divider.setVisible (! scoreView); laneTwo.setVisible (! scoreView && twoLanes && ! ExpressionLane::shows (state.lane2)); ownLaneTwo.setVisible (! scoreView && twoLanes && ExpressionLane::shows (state.lane2)); laneTwoHead.setVisible (! scoreView && twoLanes);
            shapeButton.setVisible (! scoreView);
            chordStrip.setVisible (piano && EditorState::showChords);
            previewButton.setVisible (! scoreView);
            previewButton.setToggleState (EditorState::preview, juce::dontSendNotification);
            score.setVisible (scoreView);
            foldButton.setButtonText (drumView ? "Used" : "Fold");
            if (scoreView) { score.setBounds (r); return; }
            if (filters.isVisible()) { filters.setBounds (r.removeFromTop (filters.wantedHeight (r.getWidth()))); filters.resized(); }
            clipBars.setVisible (! state.others.empty() && ! scoreView);
            if (clipBars.isVisible()) clipBars.setBounds (r.removeFromTop (clipBars.wantedHeight()).withTrimmedLeft (leftW));
            overview.setVisible (showOverview && ! scoreView && r.getHeight() > 220);
            if (overview.isVisible()) overview.setBounds (r.removeFromTop (Overview::height).withTrimmedLeft (leftW));
            auto top = r.removeFromTop (rulerH);
            ruler.setBounds (top.withTrimmedLeft (leftW));
            previewButton.setBounds (top.withWidth (leftW).reduced (3, 2));
            if (chordStrip.isVisible()) chordStrip.setBounds (r.removeFromTop (chordH).withTrimmedLeft (leftW));
            // the lanes: one or two, never so tall that fewer than four rows are left
            const int each = juce::jlimit (36, juce::jmax (36, (r.getHeight() - 64) / (twoLanes ? 2 : 1)), laneH);
            auto second = twoLanes ? r.removeFromBottom (each) : juce::Rectangle<int>();
            auto bottom = r.removeFromBottom (each);
            divider.setBounds (bottom.withHeight (5).translated (0, -3));
            divider.toFront (false);
            lane.setBounds (bottom.withTrimmedLeft (leftW));
            auto head = bottom.removeFromLeft (leftW);
            shapeButton.setBounds (head.removeFromTop (34).reduced (8, 0).withTrimmedTop (8));
            laneHead.setBounds (head.withTrimmedTop (4));
            laneTwo.setBounds (second.withTrimmedLeft (leftW));
            ownLane.setBounds (lane.getBounds()); ownLaneTwo.setBounds (laneTwo.getBounds());
            shapeButton.setVisible (shapeButton.isVisible() && ! ExpressionLane::shows (state.lane));
            laneTwoHead.setBounds (second.removeFromLeft (leftW).withTrimmedTop (6));
            if (piano) { keys.setBounds (r.removeFromLeft (leftW)); grid.setBounds (r); }
            else { drumLabels.setBounds (r.removeFromLeft (leftW)); drums.setBounds (r); }
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            const auto redraw = state.takeRedraw();
            auto show = [&] (auto& view) { if (view.isVisible()) { if (redraw.everything) view.refreshAll(); else view.refresh(); } };
            show (clipBars); show (overview); show (ruler); show (chordStrip); show (keys); show (grid); show (drums);
            for (auto* l : { &lane, &laneTwo }) if (l->isVisible()) { if (redraw.everything) l->refreshAll(); else l->refresh (redraw.controllers); }
            for (auto* l : { &ownLane, &ownLaneTwo }) l->refresh();
            if (redraw.everything) { laneHead.repaint(); laneTwoHead.repaint(); }
            if (redraw.everything && shapeButton.isVisible()) shapeButton.repaint();
            for (auto* c : std::initializer_list<juce::Component*> { &drumLabels, &score }) if (c->isVisible()) c->repaint();
            keyBox.setSelectedItemIndex (state.scale.root, juce::dontSendNotification);
            scaleBox.setSelectedItemIndex (state.scale.type, juce::dontSendNotification);
            auto sel = state.selection();
            if (sel.size() == 1)
            {
                auto* n = sel.front();
                const auto bb = state.edit.tempoSequence.toBarsAndBeats (state.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (state.editBeatOf (mt::start (n)))));
                info.setText (state.nameOf (n->getNoteNumber()) + "   vel " + juce::String (n->getVelocity()) + "   at " + juce::String (bb.bars + 1) + "."
                              + juce::String (bb.getWholeBeats() + 1) + "   len " + juce::String (mt::length (n), 3), juce::dontSendNotification);
            }
            else info.setText (sel.empty() ? juce::String (state.seq().getNumNotes()) + " notes" : juce::String ((int) sel.size()) + " selected", juce::dontSendNotification);
        }

        void timerCallback() override {}

        tonkori::ui::motion::Glide playGlide;
        tonkori::ui::motion::ViewEase pageTurn;
        std::unique_ptr<juce::VBlankAttachment> vblank;
        double lastFrame = 0.0;
        static constexpr float notDrawn = -1.0e9f;
        float lastPlayX = notDrawn;

    public:
        /** One frame of the display (public for the tests, which have no display). */
        void frame (double now)
        {
            const double dt = lastFrame > 0.0 ? juce::jlimit (0.0, 0.1, now - lastFrame) : 1.0 / 60.0;
            lastFrame = now;
            grid.cue.frame (dt);
            auto& t = state.edit.getTransport();
            const bool playing = t.isPlaying();
            playGlide.update (t.getPosition().inSeconds(), now, playing, 1.0);
            bool viewMoved = false;
            if (pageTurn.active())
            {
                double pps = state.pxPerBeat, start = state.viewStart;
                pageTurn.step (dt, pps, start);
                state.viewStart = start;
                viewMoved = true;
            }
            state.drawnPlayhead = playing ? playGlide.at (now) : -1.0;
            const double ph = state.playheadEditBeat();
            if (playing)
            {
                // follow the playhead when it leaves the view: an eased page turn
                const double w = (double) juce::jmax (100, grid.getWidth()) / state.pxPerBeat;
                if ((! state.following || state.following()) && ! pageTurn.active() && (ph > state.viewStart + w * 0.95 || ph < state.viewStart))
                    pageTurn.scrollTo (state.viewStart, juce::jmax (0.0, ph - w * 0.05));
            }
            if (viewMoved) { state.changed(); lastPlayX = notDrawn; return; }
            // (stopped too: a click in the arrangement moves the playhead here as well)
            const float x = (float) ((ph - state.viewStart) * state.pxPerBeat);
            if (std::abs (x - lastPlayX) < 0.25f) return;
            auto strip = [] (juce::Component& c, float a, float b)
            {
                if (! c.isVisible()) return;
                const int l = (int) std::floor (juce::jmin (a, b)) - 3, r = (int) std::ceil (juce::jmax (a, b)) + 4;
                c.repaint (l, 0, r - l, c.getHeight());
            };
            if (lastPlayX > notDrawn && ! score.isVisible())        // the score lays its bars out its own way: it is redrawn whole
                for (juce::Component* c : std::initializer_list<juce::Component*> { &ruler, &grid, &lane, &drums })
                    strip (*c, lastPlayX, x);
            else state.changed();
            lastPlayX = x;
        }

    private:
        //==============================================================================
        void copy()
        {
            const auto sel = state.selectionAll();
            clipboard().clear();
            if (sel.empty()) return;
            double s0 = 1e12;
            for (auto* n : sel) s0 = juce::jmin (s0, state.beatOf (*n));
            for (auto* n : sel) clipboard().push_back ({ n->getNoteNumber(), state.beatOf (*n) - s0, mt::length (n), n->getVelocity(), n->state.createCopy() });
        }

        void paste()
        {
            if (clipboard().empty()) return;
            // at the cursor when it is inside the clip, else after the selection
            // (each note goes into the open clip that reaches where it falls, else into the one in front)
            double at = state.cursorBeat();
            if (const auto& here = state.clipAt (at); ! state.heardBeats().contains (at) && &here == state.clip.get())
                at = state.editBeatOf (mt::span (state.selection()).getEnd());
            std::set<te::MidiNote*> made;
            for (auto& c : clipboard())
            {
                te::MidiNote* n = nullptr;
                auto& in = state.clipAt (at + c.start);
                const auto place = te::BeatPosition::fromBeats (at + c.start - mt::contentStart (in));
                if (c.note.isValid() && tonkori::mpe::hasExpression (te::MidiNote (c.note)))
                    n = tonkori::mpe::copyNote (in.getSequence(), te::MidiNote (c.note), place, state.um());
                else n = in.getSequence().addNote (c.pitch, place, te::BeatDuration::fromBeats (c.length), c.velocity, 0, state.um());
                if (n != nullptr) made.insert (n);
            }
            grid.settle (made);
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
                if (auto* c = tonkori::mpe::copyNote (state.seq(), *n, te::BeatPosition::fromBeats (mt::start (n) + len), state.um()))
                    made.insert (c);
            mt::settleOverlaps (*state.clip, made);
            state.selected = made;
            state.changed();
        }

        // what the last chop was made of, for Cmd Up and Down after it
        Chopped chopped;
        juce::String typed;                          // a velocity being typed
        te::MidiNote* steppedTo = nullptr;           // the note Opt and an arrow went to last (compared, never read)
        double extendFrom = 0.0;                     // where Shift with the arrows began to select time
        struct HeldKey { int key = 0; Tool tool = Tool::select; bool focus = false; double since = 0.0; } keyHeld;

        //==============================================================================
        void showToolsMenu (bool atMouse = false)
        {
            auto& c = *state.clip;
            auto sel = state.selection();
            auto run = [this] (const juce::String& what, std::function<void (te::MidiClip&, const mt::Notes&)> f)
            {
                return [this, what, f] { state.inEach ([&] { state.begin (what); f (*state.clip, state.selection()); state.changed(); }); };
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
            const bool byScale = state.scale.type != 0 && state.highlightScale;
            tr.addItem (byScale ? "Invert (in steps of the scale)" : "Invert (mirror the pitches)", run ("Invert", [this, byScale] (auto& cl, auto& s) { if (byScale) mt::invertInScale (cl, s, state.scale); else mt::invert (cl, s); }));
            tr.addSeparator();
            tr.addItem ("Draw at one pitch (as the drag began)", true, EditorState::pitchLock, [] { EditorState::pitchLock = ! EditorState::pitchLock; });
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
            shape.addItem ("Twice as long", run ("Stretch", [] (auto& cl, auto& s) { mt::stretchWhole (cl, s, 2.0); }));
            shape.addItem ("Twice as fast", run ("Stretch", [] (auto& cl, auto& s) { mt::stretchWhole (cl, s, 0.5); }));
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
            cut.addItem ("Glue same-pitch neighbours", run ("Glue", [] (auto& cl, auto& s) { mt::glue (cl, s); }));
            cut.addItem ("Join the selected notes of a pitch  (Cmd J)", ! sel.empty(), false, run ("Join notes", [] (auto& cl, auto& s) { mt::join (cl, s); }));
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
            m.addItem ("Delete", ! sel.empty(), false, [this] { state.begin ("Delete notes"); for (auto* n : state.selectionAll()) state.removeNote (*n); });

            m.addSeparator();
            juce::PopupMenu colourMenu;
            const char* colourNames[] = { "Track colour, by velocity", "Velocity: blue soft to red loud", "Pitch: a hue for each note name" };
            for (int i = 0; i < 3; ++i)
                colourMenu.addItem (colourNames[i], true, EditorState::colourMode == i, [this, i] { setNoteColours (i); });
            m.addSubMenu ("Note colours", colourMenu);
            m.addItem ("The whole clip in a strip", true, showOverview, [this] { showOverview = ! showOverview; layoutViews(); state.changed(); });
            m.addItem ("Find and select notes  (Cmd F)", true, filters.isVisible(), [this] { showFindAndSelect(); });
            m.addItem ("Chord names over the notes", true, EditorState::showChords, [this] { showChordNames (! EditorState::showChords); });
            tonkori::ui::showMenu ("midi.notes", m, atMouse ? juce::PopupMenu::Options().withMousePosition() : juce::PopupMenu::Options().withTargetComponent (&toolsButton));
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
    /** Live's clip view: the editor docked under the arrangement, its top edge dragged to make it taller. */
    class ClipDock : public juce::Component
    {
    public:
        ClipDock() { addAndMakeVisible (handle); handle.dock = this; }

        void setEditor (std::unique_ptr<MidiEditor> e)
        {
            editor = std::move (e);
            if (editor != nullptr) { addAndMakeVisible (*editor); editor->setDocked (true); }
            resized();
        }
        MidiEditor* getEditor() const { return editor.get(); }

        /** The host's: the dock asks for a height (it is dragged). */
        std::function<void (int)> onHeightChange;

        void resized() override
        {
            auto r = getLocalBounds();
            handle.setBounds (r.removeFromTop (6));
            if (editor != nullptr) editor->setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

    private:
        struct Handle : public juce::Component
        {
            ClipDock* dock = nullptr;
            int startH = 0;
            void paint (juce::Graphics& g) override
            {
                g.fillAll (colours::panelHi);
                g.setColour (colours::lineStrong);
                g.drawHorizontalLine (0, 0.0f, (float) getWidth());
                g.setColour (colours::textFaint);
                g.fillRoundedRectangle (getLocalBounds().toFloat().withSizeKeepingCentre (36.0f, 2.0f), 1.0f);
            }
            void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void mouseDown (const juce::MouseEvent&) override { startH = dock->getHeight(); }
            void mouseDrag (const juce::MouseEvent& e) override { if (dock->onHeightChange) dock->onHeightChange (startH - e.getDistanceFromDragStartY()); }
        } handle;
        std::unique_ptr<MidiEditor> editor;
    };

    //==============================================================================
    /** The editor's window: one at a time, retargeted to whichever MIDI clip is opened. */
    class MidiEditorWindow : public juce::DocumentWindow
    {
    public:
        MidiEditorWindow (te::MidiClip& clip, View v, juce::KeyListener* transportKeys, std::function<void()> dockIt = {})
            : juce::DocumentWindow ("MIDI Editor", colours::panel, juce::DocumentWindow::allButtons), dock (std::move (dockIt))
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
                editor->setDocked (false);
                editor->onPopOut = [this] { if (dock) juce::MessageManager::callAsync ([d = dock] { d(); }); };
                setContentOwned (editor, false);
                editor->fitOnOpen();
            }
            else editor->showView (v);
            setName ("MIDI Editor  -  " + clip.getName() + (clip.getTrack() ? "  (" + clip.getTrack()->getName() + ")" : juce::String()));
            setVisible (true);
            toFront (true);
            editor->grabKeyboardFocus();
        }

        void closeButtonPressed() override { setVisible (false); }

        te::MidiClip* getClip() const { return editor != nullptr ? editor->getClip() : nullptr; }
        MidiEditor* getEditor() const { return editor; }

    private:
        MidiEditor* editor = nullptr;   // owned by the window
        std::function<void()> dock;
    };
}
