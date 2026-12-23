#pragma once

#include <JuceHeader.h>
#include "../immersive/ImmersivePlugins.h"
#include "ImmersiveHeadphonesRow.h"           // lane D: headphones beside the speakers
#include "Theme.h"

namespace te = tracktion;

/*  Tonkori Immersive, phase 6 (Build 54): the monitor section, for the Monitor on the speaker bus.

    The speaker set monitored (the output layout, or a fold-down down its tables' chain); bass management (on, its
    crossover, the LFE channel's gain); a solo per speaker; and the fold-down tables, every gain editable (each edit one
    Undo step), with a button back to the documented ones. */

namespace tonkori::ui
{
    class ImmersiveMonitorSection : public juce::Component, private juce::Timer
    {
    public:
        using Monitor = tonkori::immersive::engine::MonitorPlugin;

        explicit ImmersiveMonitorSection (Monitor& m) : keepAlive (&m), monitor (&m)
        {
            addAndMakeVisible (summary);
            summary.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (setLabel);
            setLabel.setText ("Speaker set", juce::dontSendNotification);
            addAndMakeVisible (sets);
            sets.onChange = [this] { if (monitor != nullptr && sets.getSelectedItemIndex() >= 0) monitor->setSpeakerSet (setIds[sets.getSelectedItemIndex()]); rebuild(); };

            addAndMakeVisible (bassOn);
            bassOn.setButtonText ("Bass management");
            bassOn.onClick = [this] { applyBass(); };
            for (auto* s : { &crossover, &lfeGain })
            {
                addAndMakeVisible (*s);
                s->setSliderStyle (juce::Slider::LinearHorizontal);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                s->onValueChange = [this] { applyBass(); };
            }
            crossover.setRange (40.0, 200.0, 1.0);
            crossover.setTextValueSuffix (" Hz");
            crossover.setSkewFactorFromMidPoint (90.0);
            lfeGain.setRange (-10.0, 10.0, 0.5);
            lfeGain.setTextValueSuffix (" dB LFE");
            addAndMakeVisible (clearSolo);
            clearSolo.setButtonText ("Clear Solo");
            clearSolo.onClick = [this] { if (monitor != nullptr) monitor->setSolo ({}); rebuild(); };
            addAndMakeVisible (reset);
            reset.setButtonText ("Back to the Documented Tables");
            reset.onClick = [this]
            {
                if (monitor == nullptr) return;
                monitor->edit.getUndoManager().beginNewTransaction ("Fold-down tables reset");
                monitor->resetTables();
                rebuild();
            };
            addAndMakeVisible (viewport);
            viewport.setViewedComponent (&grid, false);
            headphones = std::make_unique<ImmersiveHeadphonesRow> (m.edit);       // lane D
            addAndMakeVisible (*headphones);
            setSize (760, 560);
            rebuild();
            startTimerHz (4);
        }

        /** Whether the section shows this gain (for the robot and the tests). */
        juce::String gainShown (const juce::String& from, const juce::String& to, const juce::String& toLabel, const juce::String& fromLabel) const
        {
            for (auto* c : grid.cells) if (c->from == from && c->to == to && c->toLabel == toLabel && c->fromLabel == fromLabel) return c->getText();
            return {};
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            summary.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            auto row = r.removeFromTop (26);
            setLabel.setBounds (row.removeFromLeft (90));
            sets.setBounds (row.removeFromLeft (260));
            r.removeFromTop (6);
            row = r.removeFromTop (26);
            bassOn.setBounds (row.removeFromLeft (160));
            crossover.setBounds (row.removeFromLeft (260));
            lfeGain.setBounds (row.removeFromLeft (260));
            r.removeFromTop (6);
            // the solo buttons, in as many rows as the layout's speakers need, beside Clear Solo
            row = r.removeFromTop (26);
            clearSolo.setBounds (row.removeFromRight (100));
            row.removeFromRight (8);
            const int perRow = juce::jmax (1, (row.getWidth() + 2) / 54);
            for (int i = 0; i < soloButtons.size(); ++i)
            {
                if (i > 0 && i % perRow == 0) { r.removeFromTop (2); row = r.removeFromTop (26).withWidth (row.getWidth()); }
                soloButtons[i]->setBounds (row.getX() + (i % perRow) * 54, row.getY(), 52, row.getHeight());
            }
            r.removeFromTop (6);
            if (headphones != nullptr) headphones->setBounds (r.removeFromTop (26));
            r.removeFromTop (8);
            reset.setBounds (r.removeFromBottom (26).removeFromLeft (240));
            r.removeFromBottom (6);
            viewport.setBounds (r);
            grid.setSize (juce::jmax (r.getWidth() - 14, grid.wanted.x), grid.wanted.y);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::bg); }

        /** The scheme changed: the cells are drawn again in its colours. */
        void lookAndFeelChanged() override { shownKey.clear(); }

    private:
        //==============================================================================
        struct Cell : juce::Label
        {
            juce::String from, to, toLabel, fromLabel;
        };

        /** The tables of the chain monitored (or every table the output layout reaches): rows the smaller layout's speakers. */
        struct Grid : juce::Component
        {
            juce::OwnedArray<Cell> cells;
            juce::OwnedArray<juce::Label> heads;
            juce::Point<int> wanted { 400, 200 };
            void paint (juce::Graphics& g) override { g.fillAll (colours::lane); }
        } grid;

        te::Plugin::Ptr keepAlive;          // the Monitor stays while its section is open
        Monitor* monitor;
        juce::Label summary, setLabel;
        juce::ComboBox sets;
        juce::StringArray setIds;
        juce::ToggleButton bassOn;
        juce::Slider crossover, lfeGain;
        juce::TextButton clearSolo, reset;
        juce::OwnedArray<juce::TextButton> soloButtons;
        juce::Viewport viewport;
        juce::String shownKey;
    public:
        std::unique_ptr<ImmersiveHeadphonesRow> headphones;     // lane D: the Headphones output (ImmersiveHeadphonesRow.h)
    private:

        void applyBass()
        {
            if (monitor != nullptr) monitor->setBassManagement (bassOn.getToggleState(), crossover.getValue(), lfeGain.getValue());
            summary.setText (monitor != nullptr ? monitor->describe() : juce::String(), juce::dontSendNotification);
        }

        juce::String stateKey() const
        {
            if (monitor == nullptr) return {};
            juce::String k = tonkori::immersive::scene::outputLayout (monitor->edit).id + "|" + monitor->speakerSet.get() + "|" + monitor->soloMask.get()
                             + "|" + juce::String ((int) monitor->bassOn.get()) + juce::String (monitor->crossoverHz.get()) + juce::String (monitor->lfeGainDb.get());
            for (auto& t : monitor->tables()) for (auto& r : t.gains) for (double g : r) k << "," << juce::String (g, 6);
            return k;
        }

        void timerCallback() override { if (stateKey() != shownKey) rebuild(); }

        void rebuild()
        {
            if (monitor == nullptr) return;
            shownKey = stateKey();
            namespace im = tonkori::immersive;
            const auto layout = im::scene::outputLayout (monitor->edit);
            summary.setText (monitor->describe(), juce::dontSendNotification);

            // the speaker sets
            setIds.clear();
            sets.clear (juce::dontSendNotification);
            const auto avail = monitor->speakerSets();
            for (int i = 0; i < avail.size(); ++i)
            {
                setIds.add (i == 0 ? juce::String() : avail[i]);
                sets.addItem (i == 0 ? avail[i] + " (every speaker)" : avail[i] + " (fold-down)", i + 1);
            }
            const int current = monitor->speakerSet.get().isEmpty() ? 0 : avail.indexOf (monitor->speakerSet.get());
            sets.setSelectedItemIndex (juce::jmax (0, current), juce::dontSendNotification);

            bassOn.setToggleState (monitor->bassOn.get(), juce::dontSendNotification);
            crossover.setValue (monitor->crossoverHz.get(), juce::dontSendNotification);
            lfeGain.setValue (monitor->lfeGainDb.get(), juce::dontSendNotification);

            // a solo button per speaker of the output layout
            soloButtons.clear();
            juce::StringArray solo;
            solo.addTokens (monitor->soloMask.get(), ",", {});
            for (int i = 0; i < layout.channels(); ++i)
            {
                auto* b = soloButtons.add (new juce::TextButton (layout.speakers[(size_t) i].label));
                b->setClickingTogglesState (true);
                b->setToggleState (solo.contains (juce::String (i)), juce::dontSendNotification);
                b->setColour (juce::TextButton::buttonOnColourId, colours::warn);
                b->onClick = [this]
                {
                    juce::Array<int> s;
                    for (int k = 0; k < soloButtons.size(); ++k) if (soloButtons[k]->getToggleState()) s.add (k);
                    monitor->setSolo (s);
                    summary.setText (monitor->describe(), juce::dontSendNotification);
                };
                addAndMakeVisible (b);
            }

            // the tables of the chain monitored, or all the output layout reaches
            const auto tables = monitor->tables();
            std::vector<const im::fold::Table*> shown;
            if (monitor->speakerSet.get().isNotEmpty()) shown = im::fold::path (tables, layout.id, monitor->speakerSet.get());
            if (shown.empty())
                for (auto& t : tables) if (avail.contains (t.from) && avail.contains (t.to)) shown.push_back (&t);
            grid.cells.clear();
            grid.heads.clear();
            int y = 0, widest = 0;
            for (auto* t : shown)
            {
                const auto& from = im::preset (t->from);
                const auto& to = im::preset (t->to);
                auto* title = grid.heads.add (new juce::Label ({}, t->from + "  to  " + t->to + (t->from == "5.1" && t->to == "2.0" ? "   (ITU-R BS.775)" : "   (documented)")));
                title->setBounds (0, y, 400, 20);
                title->setFont (juce::FontOptions (13.0f, juce::Font::bold));
                grid.addAndMakeVisible (title);
                y += 22;
                for (int c = 0; c < from.channels(); ++c)
                {
                    auto* h = grid.heads.add (new juce::Label ({}, from.speakers[(size_t) c].label));
                    h->setBounds (70 + c * 58, y, 56, 18);
                    h->setJustificationType (juce::Justification::centred);
                    grid.addAndMakeVisible (h);
                }
                y += 20;
                for (int r = 0; r < to.channels(); ++r)
                {
                    auto* h = grid.heads.add (new juce::Label ({}, to.speakers[(size_t) r].label));
                    h->setBounds (0, y, 66, 20);
                    grid.addAndMakeVisible (h);
                    for (int c = 0; c < from.channels(); ++c)
                    {
                        auto* cell = grid.cells.add (new Cell());
                        cell->from = t->from; cell->to = t->to;
                        cell->toLabel = to.speakers[(size_t) r].label; cell->fromLabel = from.speakers[(size_t) c].label;
                        const double g = t->gains[(size_t) r][(size_t) c];
                        cell->setText (g == 0.0 ? juce::String ("0") : juce::String (g, 4), juce::dontSendNotification);
                        cell->setEditable (false, true, false);
                        cell->setJustificationType (juce::Justification::centred);
                        cell->setColour (juce::Label::backgroundColourId, g != 0.0 ? colours::clipBody (colours::trackColour (0), colours::panel) : colours::panelHi);
                        cell->setColour (juce::Label::textColourId, g != 0.0 ? colours::text : colours::textDim);
                        cell->setColour (juce::Label::outlineColourId, colours::line);
                        cell->onTextChange = [this, cell]
                        {
                            const double v = cell->getText().trim().getDoubleValue();
                            monitor->edit.getUndoManager().beginNewTransaction ("Fold-down gain");
                            monitor->setTableGain (cell->from, cell->to, cell->toLabel, cell->fromLabel, juce::jlimit (-4.0, 4.0, v));
                        };
                        cell->setBounds (70 + c * 58, y, 56, 20);
                        grid.addAndMakeVisible (cell);
                    }
                    y += 22;
                }
                widest = juce::jmax (widest, 70 + from.channels() * 58);
                y += 10;
            }
            grid.wanted = { widest, juce::jmax (40, y) };
            resized();
            repaint();
        }
    };
}
