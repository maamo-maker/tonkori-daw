#pragma once

#include <JuceHeader.h>
#include "ui/ContextMenu.h"
#include "Theme.h"
#include "Material.h"
#include "Logo.h"
#include "ViewState.h"
#include "../model/ClipFades.h"

namespace tonkori::ui
{
    /** Command IDs the toolbar triggers (defined by MainComponent). */
    struct ToolbarCommands
    {
        juce::CommandID toStart, playStop, record, loop, punch, metronome, follow,
                        inspector, mixer, audioSettings, plugins, importAudio, exportAudio, autoFade, collapseAll;
    };

    //==============================================================================
    /** Two rows. Top: transport, counters, tempo/meter, panels. Bottom: tools, edit mode,
        grid, auto-fades, selection readout. Every control has a tooltip with its key. */
    class Toolbar : public juce::Component, private juce::Timer, private juce::ChangeListener
    {
    public:
        Toolbar (ViewState& v, juce::ApplicationCommandManager& cm, ToolbarCommands ids)
            : vs (v), commands (cm), cmd (ids)
        {
            auto wire = [this] (juce::Button& b, juce::CommandID id, const juce::String& tip)
            {
                b.setTooltip (tip);
                b.setWantsKeyboardFocus (false);
                b.onClick = [this, id] { commands.invokeDirectly (id, true); };
                addAndMakeVisible (b);
            };

            wire (toStart, cmd.toStart, "Insert marker to start (Home)");
            wire (play, cmd.playStop, "Play from insert marker / Stop (Space).  Shift+Space continues");
            wire (rec, cmd.record, "Record (F9)");
            wire (loop, cmd.loop, "Loop (Cmd+L).  Drag in the ruler's top strip to set the range");
            wire (punch, cmd.punch, "Punch in/out on the loop range (Cmd+Shift+P)");
            wire (click, cmd.metronome, "Metronome (O)");
            wire (follow, cmd.follow, "Follow playhead (Cmd+Shift+F)");
            wire (collapseBtn, cmd.collapseAll, "Collapse every track to one thin row; again, each back to its own height (Opt-U). "
                                                "Drag a track's bottom edge to size it; the selected tracks size together; with Option, every track");

            for (auto* b : { &inspectorBtn, &mixerBtn, &audioBtn, &pluginsBtn, &importBtn, &exportBtn, &autoFadeBtn })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            inspectorBtn.setTooltip ("Inspector (Cmd+Opt+I)");
            mixerBtn.setTooltip ("Mixer (Cmd+Opt+M)");
            audioBtn.setTooltip ("Audio settings (Cmd+,)");
            pluginsBtn.setTooltip ("Plug-in manager: scan AU / VST3");
            importBtn.setTooltip ("Import audio or DSD (Cmd+Shift+O)");
            exportBtn.setTooltip ("Export audio (Cmd+Shift+R)");
            autoFadeBtn.setTooltip ("Session auto-fades: a minimum edge fade on every clip, live (Shift+F).  Length/shape in the Inspector");
            inspectorBtn.onClick = [this] { commands.invokeDirectly (cmd.inspector, true); };
            mixerBtn.onClick = [this] { commands.invokeDirectly (cmd.mixer, true); };
            audioBtn.onClick = [this] { commands.invokeDirectly (cmd.audioSettings, true); };
            pluginsBtn.onClick = [this] { commands.invokeDirectly (cmd.plugins, true); };
            importBtn.onClick = [this] { commands.invokeDirectly (cmd.importAudio, true); };
            exportBtn.onClick = [this] { commands.invokeDirectly (cmd.exportAudio, true); };
            autoFadeBtn.onClick = [this] { commands.invokeDirectly (cmd.autoFade, true); };

            // Counters
            counter.setFont (mono (22.0f, true));
            counter.setJustificationType (juce::Justification::centredLeft);
            counter.setColour (juce::Label::textColourId, colours::text);
            counter.setEditable (false, true, false);
            counter.setTooltip ("Click: change display  -  Double-click: type a position to locate");
            counter.onTextChange = [this]
            {
                if (auto t = vs.parse (counter.getText()))
                {
                    if (! vs.edit.getTransport().isRecording()) vs.insertMarker = *t;
                    vs.locate (*t);
                    vs.changed();
                }
            };
            counter.addMouseListener (this, false);
            addAndMakeVisible (counter);

            secondary.setFont (mono (12.0f));
            secondary.setColour (juce::Label::textColourId, colours::textDim);
            secondary.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (secondary);

            formatLabel.setFont (font (10.0f, true));
            formatLabel.setColour (juce::Label::textColourId, colours::textFaint);
            formatLabel.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (formatLabel);

            tempo.setFont (mono (14.0f, true));
            tempo.setEditable (false, true, false);
            tempo.setJustificationType (juce::Justification::centred);
            tempo.setTooltip ("Tempo - double-click to type");
            tempo.onTextChange = [this]
            {
                const double bpm = tempo.getText().getDoubleValue();
                if (bpm >= 20.0 && bpm <= 400.0) { vs.edit.getUndoManager().beginNewTransaction ("Tempo"); vs.edit.tempoSequence.getTempo (0)->setBpm (bpm); }
            };
            addAndMakeVisible (tempo);

            meterSig.setFont (mono (14.0f, true));
            meterSig.setJustificationType (juce::Justification::centred);
            meterSig.setTooltip ("Meter (edit in the Inspector with nothing selected)");
            addAndMakeVisible (meterSig);

            // Tools / modes (segmented)
            auto names = toolNames();
            const char* toolTips[] = { "Smart tool (S or 1): top corners fade, edges trim, upper half selects time, lower half moves; with several clips selected, a trim or fade acts on all of them",
                                       "Range (R or 2): select time across tracks", "Grab (G or 3): move clips (all the selected ones)",
                                       "Trim (T or 4): trim clip edges; with several clips selected, all of them by the same amount",
                                       "Fade (F or 5): drag fades from either half; Opt-drag shapes the curve; with several clips selected, the same fade on all",
                                       "Cut (C or 6): click to cut a clip in two; with several clips selected, all of them at that point",
                                       "Audition (A or 7): drag to hear the audio under the mouse, forwards or backwards" };
            for (int i = 0; i < names.size(); ++i)
            {
                auto* b = tools.add (new juce::TextButton (names[i]));
                b->setRadioGroupId (101);
                b->setClickingTogglesState (true);
                b->setWantsKeyboardFocus (false);
                b->setTooltip (toolTips[i]);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < names.size() - 1 ? juce::Button::ConnectedOnRight : 0));
                b->onClick = [this, i] { if (tools[i]->getToggleState()) { vs.tool = (Tool) i; vs.changed(); } };
                addAndMakeVisible (b);
            }

            auto modes = editModeNames();
            const char* modeTips[] = { "Slip (Opt+1): free, sample-accurate", "Grid (Opt+2 / Cmd+4): snap to grid",
                                       "Shuffle (Opt+3): moves, trims and deletes close gaps", "Spot (Opt+4): type exact positions" };
            for (int i = 0; i < modes.size(); ++i)
            {
                auto* b = modeButtons.add (new juce::TextButton (modes[i]));
                b->setRadioGroupId (102);
                b->setClickingTogglesState (true);
                b->setWantsKeyboardFocus (false);
                b->setTooltip (modeTips[i]);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < modes.size() - 1 ? juce::Button::ConnectedOnRight : 0));
                b->onClick = [this, i] { if (modeButtons[i]->getToggleState()) { vs.mode = (EditMode) i; vs.changed(); } };
                addAndMakeVisible (b);
            }

            for (auto& g : gridDivisions()) grid.addItem (g.name, grid.getNumItems() + 1);
            grid.setComponentID ("toolbar.grid");
            grid.addSeparator();
            grid.addItem ("Free", freeId);
            grid.setTooltip ("The grid (Cmd+1 narrower, Cmd+2 wider), or Free: nothing snaps (Cmd+4). Hold Cmd while dragging to be free of it for that drag");
            grid.onChange = [this]
            {
                // Free is Slip; a value is Grid. In Shuffle and Spot a value is only the value
                if (grid.getSelectedId() == freeId) vs.mode = EditMode::slip;
                else { vs.gridIndex = grid.getSelectedId() - 1; if (vs.mode == EditMode::slip) vs.mode = EditMode::grid; }
                vs.changed();
            };
            addAndMakeVisible (grid);

            triplet.setTooltip ("Triplet grid (Cmd+3)");
            triplet.setWantsKeyboardFocus (false);
            triplet.onClick = [this] { vs.triplet = ! vs.triplet; vs.changed(); };
            addAndMakeVisible (triplet);

            selection.setFont (mono (11.5f));
            selection.setColour (juce::Label::textColourId, colours::textDim);
            selection.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (selection);

            vs.addChangeListener (this);
            refresh();
            startTimerHz (20);
        }

        ~Toolbar() override { vs.removeChangeListener (this); }

        void paint (juce::Graphics& g) override
        {
            material::fill (g, *this, getLocalBounds(), colours::panel, colours::schemeName);
            if (relief::on())
            {
                // the roof: lit along its upper edge; the ribbon below it is one step down
                g.setColour (relief::lit (1.0f));
                g.fillRect (0.0f, 0.0f, (float) getWidth(), 1.0f);
                relief::jointH (g, 0.0f, (float) topHeight, (float) getWidth());
                relief::cast (g, { 0.0f, (float) topHeight + 2.0f, (float) getWidth(), 8.0f }, relief::From::above, 6.0f, 0.5f);
            }
            else
            {
                g.setColour (colours::line);
                g.drawHorizontalLine (topHeight, 0.0f, (float) getWidth());
            }
            // the lower edge is a perforated screen (Zumthor's Kolumba): light comes through it
            // while the session plays, warm while it records
            const auto light = transportGlow == 2 ? colours::record : colours::lightEdge;
            material::perforatedRule (g, { 0.0f, (float) getHeight() - 3.0f, (float) getWidth(), 3.0f }, colours::lineStrong,
                                      light, transportGlow == 0 ? 0.0f : (transportGlow == 2 ? 0.55f : 0.45f));

            drawTreeMark (g, logoArea.toFloat(), colours::text);

            // counter well
            if (relief::on())
            {
                // the counter is a window: the figures are lit inside it
                relief::well (g, counterWell.toFloat().withTrimmedBottom (1.0f), 5.0f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.05f) : juce::Colour (0xff090908));
                auto sep = [&] (juce::Component& c) { relief::jointV (g, (float) c.getX() - 8.0f, 9.0f, (float) topHeight - 18.0f); };
                sep (loop); sep (click);
            }
            else
            {
                g.setColour (colours::bg);
                g.fillRoundedRectangle (counterWell.toFloat(), 5.0f);
                g.setColour (colours::line);
                g.drawRoundedRectangle (counterWell.toFloat(), 5.0f, 1.0f);

                auto sep = [&] (juce::Component& c) { g.drawVerticalLine (c.getX() - 8, 8.0f, (float) topHeight - 8); };
                g.setColour (colours::line);
                sep (loop); sep (click);
            }
        }

        /** Right-click anywhere on the toolbar: tools, modes, grid, transport options, settings. */
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu()) return;
            juce::PopupMenu m;
            m.addSubMenu ("Tool", vs.commandMenu ({ "Smart Tool", "Range Tool", "Grab Tool", "Trim Tool", "Fade Tool", "Cut Tool", "Audition Tool" }));
            m.addSubMenu ("Edit mode", vs.commandMenu ({ "Slip Mode", "Grid Mode", "Shuffle Mode", "Spot Mode" }));
            m.addSubMenu ("Grid", vs.commandMenu ({ "Snap to Grid", "Narrow Grid", "Widen Grid", "Triplet Grid" }));
            m.addSeparator();
            vs.addCommands (m, { "Metronome", "Count-In On/Off", "Pre-Roll On/Off", "Post-Roll On/Off", "Punch In/Out", "Loop Selection" });
            m.addSeparator();
            vs.addCommands (m, { "Settings...", "Keyboard Shortcuts...", "Latency & Sync..." });
            tonkori::ui::showMenu ("toolbar", m, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto top = r.removeFromTop (topHeight).reduced (10, 7);
            auto bottom = r.reduced (10, 5);

            auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int w, int gap = 4) { c.setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap); };

            logoArea = top.removeFromLeft (26).reduced (0, 2);
            top.removeFromLeft (12);
            place (top, toStart, 34); place (top, play, 40); place (top, rec, 34, 16);
            place (top, loop, 34); place (top, punch, 34, 16);
            place (top, click, 34); place (top, follow, 34, 16);

            counterWell = top.removeFromLeft (300);
            top.removeFromLeft (12);
            auto cw = counterWell.reduced (10, 2);
            formatLabel.setBounds (cw.removeFromTop (11));
            auto cRow = cw;
            counter.setBounds (cRow.removeFromLeft (170));
            secondary.setBounds (cRow);

            tempo.setBounds (top.removeFromLeft (88)); top.removeFromLeft (4);
            meterSig.setBounds (top.removeFromLeft (44));

            pluginsBtn.setBounds (top.removeFromRight (68)); top.removeFromRight (4);
            audioBtn.setBounds (top.removeFromRight (56)); top.removeFromRight (12);
            mixerBtn.setBounds (top.removeFromRight (58)); top.removeFromRight (4);
            inspectorBtn.setBounds (top.removeFromRight (78));

            for (auto* b : tools) place (bottom, *b, 52, 0);
            bottom.removeFromLeft (14);
            for (auto* b : modeButtons) place (bottom, *b, 58, 0);
            bottom.removeFromLeft (14);
            place (bottom, grid, 78); place (bottom, triplet, 30, 14);
            place (bottom, autoFadeBtn, 116, 14);

            exportBtn.setBounds (bottom.removeFromRight (62)); bottom.removeFromRight (4);
            collapseBtn.setBounds (bottom.removeFromRight (70)); bottom.removeFromRight (4);
            importBtn.setBounds (bottom.removeFromRight (62)); bottom.removeFromRight (12);
            selection.setBounds (bottom);
        }

        static constexpr int topHeight = measure::toolbarTop, totalHeight = measure::toolbarTop + measure::toolbarBottom;   // 53 + 33

    private:
        ViewState& vs;
        juce::ApplicationCommandManager& commands;
        ToolbarCommands cmd;

        IconButton toStart { "start", icons::toStart }, play { "play", icons::play, colours::play },
                   rec { "rec", icons::record, colours::record }, loop { "loop", icons::loop }, punch { "punch", icons::punch, colours::record },
                   click { "click", icons::metronome }, follow { "follow", icons::follow };
        juce::TextButton inspectorBtn { "Inspector" }, mixerBtn { "Mixer" }, audioBtn { "Audio" }, pluginsBtn { "Plug-ins" },
                         importBtn { "Import" }, exportBtn { "Export" }, autoFadeBtn { "Auto-fade" }, triplet { "3" }, collapseBtn { "Collapse" };
        juce::Label counter, secondary, formatLabel, tempo, meterSig, selection;
        juce::OwnedArray<juce::TextButton> tools, modeButtons;
        juce::ComboBox grid;
        juce::Rectangle<int> counterWell, logoArea;

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.eventComponent == &counter && e.getNumberOfClicks() == 1 && ! e.mouseWasDraggedSinceMouseDown())
            {
                vs.timeFormat = (TimeFormat) (((int) vs.timeFormat + 1) % 4);
                vs.secondaryFormat = vs.timeFormat == TimeFormat::barsBeats ? TimeFormat::timecode : TimeFormat::barsBeats;
                vs.changed();
            }
        }

        void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
        void timerCallback() override
        {
            refreshTransport();
            auto& t = vs.edit.getTransport();
            const int glow = t.isRecording() ? 2 : (t.isPlaying() ? 1 : 0);
            if (glow != transportGlow) { transportGlow = glow; repaint (0, getHeight() - 3, getWidth(), 3); }
        }
        int transportGlow = 0;
        static constexpr int freeId = 100;           // the grid menu's Free

        void refresh()
        {
            for (int i = 0; i < tools.size(); ++i) tools[i]->setToggleState ((int) vs.tool == i, juce::dontSendNotification);
            for (int i = 0; i < modeButtons.size(); ++i) modeButtons[i]->setToggleState ((int) vs.mode == i, juce::dontSendNotification);
            grid.setSelectedId (vs.mode == EditMode::slip ? freeId : vs.gridIndex + 1, juce::dontSendNotification);
            triplet.setToggleState (vs.triplet, juce::dontSendNotification);
            follow.setToggleState (vs.isFollowing(), juce::dontSendNotification);
            follow.setTooltip (vs.followPaused ? "Follow paused: you moved the view, or edited, while playing. Click (or press Stop) to follow again"
                                               : "Follow playhead (Opt+Shift+F)");
            inspectorBtn.setToggleState (vs.showInspector, juce::dontSendNotification);
            mixerBtn.setToggleState (vs.showMixer, juce::dontSendNotification);
            collapseBtn.setToggleState (tonkori::heights::allCollapsed (vs.edit), juce::dontSendNotification);   // lit while every track is collapsed

            const bool af = fades::isAutoFadeOn (vs.edit);
            autoFadeBtn.setToggleState (af, juce::dontSendNotification);
            autoFadeBtn.setButtonText ("Auto-fade " + juce::String (fades::getAutoFadeMs (vs.edit), 1) + " ms");

            static const char* names[] = { "BARS | BEATS", "TIMECODE", "MIN:SEC", "SAMPLES" };
            formatLabel.setText (juce::String (names[(int) vs.timeFormat])
                                   + (vs.timeFormat == TimeFormat::timecode ? "  " + juce::String (tonkori::tc::rateOf (vs.edit).name) + " fps" : juce::String()),
                                 juce::dontSendNotification);

            if (vs.timeSelection)
                selection.setText ("Selection  " + vs.format (vs.timeSelection->getStart()) + "  >  " + vs.format (vs.timeSelection->getEnd())
                                     + "   (" + vs.formatDuration (vs.timeSelection->getLength()) + ")", juce::dontSendNotification);
            else
                selection.setText ("Insert  " + vs.format (vs.insertMarker), juce::dontSendNotification);
            refreshTransport();
        }

        void refreshTransport()
        {
            auto& t = vs.edit.getTransport();
            play.setToggleState (t.isPlaying(), juce::dontSendNotification);
            rec.setToggleState (t.isRecording(), juce::dontSendNotification);
            loop.setToggleState (t.looping.get(), juce::dontSendNotification);
            punch.setToggleState (vs.edit.recordingPunchInOut.get(), juce::dontSendNotification);
            click.setToggleState (vs.edit.clickTrackEnabled.get(), juce::dontSendNotification);

            // Live: when stopped, the position *is* the insert marker.
            const auto pos = t.isPlaying() ? t.getPosition() : vs.insertMarker;
            if (! counter.isBeingEdited()) counter.setText (vs.format (pos), juce::dontSendNotification);
            secondary.setText (vs.format (pos, vs.timeFormat == TimeFormat::barsBeats ? TimeFormat::timecode : TimeFormat::barsBeats), juce::dontSendNotification);
            if (! tempo.isBeingEdited()) tempo.setText (juce::String (vs.edit.tempoSequence.getBpmAt (pos), 2) + " bpm", juce::dontSendNotification);
            auto& ts = vs.edit.tempoSequence.getTimeSigAt (pos);
            meterSig.setText (juce::String (ts.numerator.get()) + "/" + juce::String (ts.denominator.get()), juce::dontSendNotification);
        }
    };
}
