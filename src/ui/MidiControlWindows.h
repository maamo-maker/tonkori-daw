#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"
#include "midi/MidiLearn.h"
#include "sync/MidiClock.h"

/*  Transport > MIDI Learn... and Transport > MIDI Clock Out...

    MIDI Learn: Learn on, then touch a fader, knob or button in Tonkori and move a control on a MIDI device (either
    order). Map To... picks a target from a menu instead of touching it (tracks' volume, pan, mute and solo, the
    master, the transport). Each mapping is a row: the control, what it moves (missing if the target is gone), its
    mode, its range, pick-up; click Mode or Range to change them, Pick-up to switch it. The mappings belong to the
    session.

    MIDI Clock Out: the MIDI outputs, each with a box for sending clock, and the offset (clock early by up to
    200 ms, or late by up to 50). These belong to the Mac, not to a session. */

namespace tonkori::ui
{
    class MidiLearnPanel : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        struct TargetChoice { juce::String menu; midictl::Target target; };   // menu: "Lead/Volume"
        struct Host
        {
            midictl::MidiLearn* learn = nullptr;
            std::function<std::vector<TargetChoice>()> targets;
        };

        explicit MidiLearnPanel (Host h) : host (std::move (h))
        {
            setComponentID ("midilearn.panel");
            addAndMakeVisible (learnButton);
            learnButton.setClickingTogglesState (true);
            learnButton.onClick = [this] { if (host.learn != nullptr) host.learn->setLearning (learnButton.getToggleState()); refresh(); };
            addAndMakeVisible (mapTo);
            mapTo.onClick = [this] { showMapTo(); };
            addAndMakeVisible (removeButton);
            removeButton.onClick = [this] { removeSelected(); };
            addAndMakeVisible (removeAll);
            removeAll.onClick = [this]
            {
                if (host.learn == nullptr || host.learn->map().size() == 0) return;
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Remove every mapping?",
                                                    "Every MIDI control mapped in this session stops moving anything.", "Remove All", "Cancel", this,
                                                    juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MidiLearnPanel> (this)] (int r)
                                                    {
                                                        if (safe != nullptr && r == 1 && safe->host.learn != nullptr) safe->host.learn->removeAll();
                                                    }));
            };
            addAndMakeVisible (statusLabel);
            statusLabel.setColour (juce::Label::textColourId, colours::textDim);
            statusLabel.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (table);
            table.setModel (this);
            table.setColour (juce::ListBox::backgroundColourId, colours::lane);
            auto& hd = table.getHeader();
            hd.addColumn ("Control", 1, 250);
            hd.addColumn ("Moves", 2, 250);
            hd.addColumn ("Mode", 3, 170);
            hd.addColumn ("Range", 4, 90);
            hd.addColumn ("Pick-up", 5, 60);
            setSize (860, 360);
            refresh();
            startTimerHz (5);
        }

        ~MidiLearnPanel() override { table.setModel (nullptr); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto top = r.removeFromTop (30);
            learnButton.setBounds (top.removeFromLeft (110));
            top.removeFromLeft (8);
            mapTo.setBounds (top.removeFromLeft (110));
            top.removeFromLeft (10);
            statusLabel.setBounds (top);
            r.removeFromTop (8);
            auto bottom = r.removeFromBottom (30);
            removeButton.setBounds (bottom.removeFromLeft (110));
            bottom.removeFromLeft (8);
            removeAll.setBounds (bottom.removeFromLeft (110));
            r.removeFromBottom (8);
            table.setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void refresh()
        {
            rows.clear();
            if (host.learn != nullptr)
                for (auto& m : host.learn->map().mappings()) rows.push_back (m);
            learnButton.setToggleState (host.learn != nullptr && host.learn->isLearning(), juce::dontSendNotification);
            learnButton.setButtonText (learnButton.getToggleState() ? "Learning..." : "Learn");
            statusLabel.setText (host.learn == nullptr ? juce::String ("No session open")
                                 : host.learn->getStatus().isNotEmpty() ? host.learn->getStatus()
                                 : juce::String ((int) rows.size()) + " mapping" + (rows.size() == 1 ? "" : "s") + " in this session. Learn, then touch a control in Tonkori and move one on your MIDI device.",
                                 juce::dontSendNotification);
            table.updateContent();
            table.repaint();
        }

        // for the robot
        int rowsShown() const { return (int) rows.size(); }
        juce::String rowText (int i) const
        {
            if (i < 0 || i >= (int) rows.size()) return {};
            auto& m = rows[(size_t) i];
            return m.control.describe() + " | " + (host.learn != nullptr && host.learn->isTargetPresent (m.target) ? host.learn->nameOf (m.target) : m.target.name + " (missing)")
                   + " | " + midictl::modeName (m.mode);
        }
        void clickLearn() { learnButton.triggerClick(); }

    private:
        Host host;
        juce::TextButton learnButton { "Learn" }, mapTo { "Map To..." }, removeButton { "Remove" }, removeAll { "Remove All" };
        juce::Label statusLabel;
        juce::TableListBox table;
        std::vector<midictl::Mapping> rows;
        size_t lastHash = 0;

        void timerCallback() override
        {
            // refresh when the map or the status changes (learning happens while this window is open)
            size_t h = 0;
            if (host.learn != nullptr)
            {
                h = std::hash<std::string>() (host.learn->getStatus().toStdString()) ^ (size_t) host.learn->map().size() * 7919u ^ (host.learn->isLearning() ? 1u : 0u);
                for (auto& m : host.learn->map().mappings()) h ^= std::hash<std::string>() ((m.id + m.control.describe() + midictl::modeKey (m.mode) + juce::String (m.min) + juce::String (m.max) + (m.pickup ? "p" : "")).toStdString()) + 0x9e3779b9 + (h << 6) + (h >> 2);
            }
            if (h != lastHash) { lastHash = h; refresh(); }
        }

        int getNumRows() override { return (int) rows.size(); }

        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? colours::selection : (row % 2 == 0 ? colours::lane : colours::laneAlt));
        }

        void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
        {
            if (row >= (int) rows.size()) return;
            auto& m = rows[(size_t) row];
            const bool present = host.learn != nullptr && host.learn->isTargetPresent (m.target);
            juce::String t;
            switch (col)
            {
                case 1: t = m.control.describe(); break;
                case 2: t = present ? host.learn->nameOf (m.target) : m.target.name + " (missing)"; break;
                case 3: t = midictl::modeName (m.mode); break;
                case 4: t = m.target.isSwitch() ? juce::String ("-") : juce::String (juce::roundToInt (m.min * 100)) + "-" + juce::String (juce::roundToInt (m.max * 100)) + " %" + (m.invert ? " inv" : ""); break;
                case 5: t = m.target.isSwitch() || m.mode != midictl::Mode::absolute ? juce::String ("-") : (m.pickup ? "On" : "Off"); break;
                default: break;
            }
            g.setColour (col == 2 && ! present ? colours::warn : colours::text);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (t, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
        }

        void cellClicked (int row, int col, const juce::MouseEvent&) override
        {
            if (row >= (int) rows.size() || host.learn == nullptr) return;
            auto m = rows[(size_t) row];
            if (col == 3)
            {
                juce::PopupMenu menu;
                int id = 1;
                for (auto mode : { midictl::Mode::absolute, midictl::Mode::relativeTwos, midictl::Mode::relativeSigned, midictl::Mode::relativeOffset,
                                   midictl::Mode::toggle, midictl::Mode::momentary })
                    menu.addItem (id++, midictl::modeName (mode), true, mode == m.mode);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&table), [this, m] (int r) mutable
                {
                    if (r <= 0 || host.learn == nullptr) return;
                    m.mode = (midictl::Mode) (r - 1);
                    host.learn->update (m);
                    refresh();
                });
            }
            if (col == 4 && ! m.target.isSwitch()) editRange (m);
            if (col == 5 && ! m.target.isSwitch() && m.mode == midictl::Mode::absolute)
            {
                m.pickup = ! m.pickup;
                host.learn->update (m);
                refresh();
            }
        }

        void editRange (midictl::Mapping m)
        {
            auto* w = new juce::AlertWindow ("Range for " + m.control.describe(), "The part of the target's range the control covers, in percent.", juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("min", juce::String (juce::roundToInt (m.min * 100)), "From (%)");
            w->addTextEditor ("max", juce::String (juce::roundToInt (m.max * 100)), "To (%)");
            w->addComboBox ("invert", { "Not inverted", "Inverted" }, "Direction");
            if (auto* c = w->getComboBoxComponent ("invert")) c->setSelectedItemIndex (m.invert ? 1 : 0);
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MidiLearnPanel> (this), w, m] (int r) mutable
            {
                if (safe == nullptr || r != 1 || safe->host.learn == nullptr) return;
                m.min = juce::jlimit (0.0, 1.0, w->getTextEditorContents ("min").getDoubleValue() / 100.0);
                m.max = juce::jlimit (0.0, 1.0, w->getTextEditorContents ("max").getDoubleValue() / 100.0);
                if (auto* c = w->getComboBoxComponent ("invert")) m.invert = c->getSelectedItemIndex() == 1;
                safe->host.learn->update (m);
                safe->refresh();
            }), true);
        }

        void removeSelected()
        {
            const int row = table.getSelectedRow();
            if (host.learn == nullptr || row < 0 || row >= (int) rows.size()) return;
            host.learn->remove (rows[(size_t) row].id);
            refresh();
        }

        void showMapTo()
        {
            if (host.learn == nullptr || ! host.targets) return;
            auto choices = std::make_shared<std::vector<TargetChoice>> (host.targets());
            juce::PopupMenu menu;
            std::map<juce::String, juce::PopupMenu> subs;
            juce::StringArray order;
            for (int i = 0; i < (int) choices->size(); ++i)
            {
                const auto& c = (*choices)[(size_t) i];
                const auto group = c.menu.upToFirstOccurrenceOf ("/", false, false);
                const auto item = c.menu.fromFirstOccurrenceOf ("/", false, false);
                if (! order.contains (group)) order.add (group);
                subs[group].addItem (i + 1, item);
            }
            for (auto& g : order) menu.addSubMenu (g, subs[g]);
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mapTo), [this, choices] (int r)
            {
                if (r <= 0 || host.learn == nullptr || r > (int) choices->size()) return;
                host.learn->setLearnTarget ((*choices)[(size_t) (r - 1)].target);
                refresh();
            });
        }
    };

    //==============================================================================
    class MidiClockPanel : public juce::Component
    {
    public:
        struct Host
        {
            std::function<juce::StringArray()> outputs;           // every MIDI output's name
            std::function<sync::clock::Settings()> load;
            std::function<void (const sync::clock::Settings&)> save;   // saves and applies
        };

        explicit MidiClockPanel (Host h) : host (std::move (h))
        {
            setComponentID ("midiclock.panel");
            settings = host.load ? host.load() : sync::clock::Settings {};
            addAndMakeVisible (title);
            title.setText ("Send MIDI beat clock (24 a quarter note, Start, Stop, Continue, Song Position) to:", juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, colours::text);
            addAndMakeVisible (offsetLabel);
            offsetLabel.setText ("Offset (ms, early):", juce::dontSendNotification);
            offsetLabel.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (offset);
            offset.setRange (-50.0, 200.0, 0.1);
            offset.setTextValueSuffix (" ms");
            offset.setSliderStyle (juce::Slider::LinearHorizontal);
            offset.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 22);
            offset.setValue (settings.offsetMs, juce::dontSendNotification);
            offset.onValueChange = [this] { settings.offsetMs = offset.getValue(); commit(); };
            addAndMakeVisible (note);
            note.setText ("Clock follows the session's tempo map, ramps included. A positive offset sends it early, for gear that plays late.", juce::dontSendNotification);
            note.setColour (juce::Label::textColourId, colours::textFaint);
            addAndMakeVisible (rescan);
            rescan.onClick = [this] { rebuild(); };
            rebuild();
            setSize (560, 320);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            title.setBounds (r.removeFromTop (24));
            auto bottom = r.removeFromBottom (30);
            rescan.setBounds (bottom.removeFromRight (120));
            note.setBounds (r.removeFromBottom (36));
            auto o = r.removeFromBottom (30);
            offsetLabel.setBounds (o.removeFromLeft (130));
            offset.setBounds (o);
            r.removeFromBottom (6);
            for (auto* b : boxes) b->setBounds (r.removeFromTop (24));
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            if (boxes.isEmpty())
            {
                g.setColour (colours::textDim);
                g.setFont (juce::FontOptions (13.0f));
                g.drawText ("No MIDI outputs. Connect one, then Rescan.", getLocalBounds().reduced (12).withTrimmedTop (36).removeFromTop (24), juce::Justification::centredLeft);
            }
        }

        // for the robot
        void setOutputOn (const juce::String& name, bool on)
        {
            for (auto* b : boxes)
                if (b->getButtonText() == name && b->getToggleState() != on) b->triggerClick();
        }
        void setOffsetMs (double ms) { offset.setValue (ms, juce::sendNotificationSync); }
        juce::StringArray outputsShown() const { juce::StringArray s; for (auto* b : boxes) s.add (b->getButtonText()); return s; }

    private:
        Host host;
        sync::clock::Settings settings;
        juce::Label title, offsetLabel, note;
        juce::Slider offset;
        juce::TextButton rescan { "Rescan" };
        juce::OwnedArray<juce::ToggleButton> boxes;

        void rebuild()
        {
            boxes.clear();
            const auto names = host.outputs ? host.outputs() : juce::StringArray();
            for (auto& n : names)
            {
                auto* b = boxes.add (new juce::ToggleButton (n));
                b->setToggleState (settings.outputs.contains (n), juce::dontSendNotification);
                b->onClick = [this, b, n]
                {
                    if (b->getToggleState()) settings.outputs.addIfNotAlreadyThere (n);
                    else settings.outputs.removeString (n);
                    commit();
                };
                addAndMakeVisible (b);
            }
            resized();
            repaint();
        }

        void commit() { if (host.save) host.save (settings); }
    };
}
