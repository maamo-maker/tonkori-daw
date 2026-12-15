#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../immersive/ImmersivePlugins.h"

/*  Track > Tonkori Immersive > Tonkori Immersive Monitor (Build 53): the output layout and its speakers. Choose a preset or edit one into
    a layout of your own (add or remove speakers, set each one's label, azimuth and elevation), and calibrate each
    speaker: trim, delay, mute, solo. Choose the device output the speakers start at; the speaker bus plays to that
    many channels from there. Every edit is one step of Edit > Undo. */

namespace tonkori::ui
{
    class ImmersiveMonitorPanel : public juce::Component, private juce::TableListBoxModel, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<te::Edit*()> edit;
            std::function<juce::StringArray()> outputs;               // the device outputs the speakers can start at
            std::function<juce::String()> currentOutput;
            std::function<void (const juce::String&)> setOutput;
            std::function<void()> changed;                            // the layout changed: the graph is rebuilt
        };

        explicit ImmersiveMonitorPanel (Host h) : host (std::move (h))
        {
            setComponentID ("immersive.monitor");
            title.setText ("Output layout", juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (title);
            int id = 1;
            for (auto& p : immersive::presets()) layoutBox.addItem (p.name, id++);
            layoutBox.addItem ("Custom", 99);
            layoutBox.onChange = [this] { choosePreset(); };
            addAndMakeVisible (layoutBox);
            outL.setText ("Speakers start at", juce::dontSendNotification);
            outL.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (outL);
            outBox.onChange = [this] { if (host.setOutput && outBox.getSelectedId() > 0) host.setOutput (outBox.getText()); };
            addAndMakeVisible (outBox);
            add.setButtonText ("Add Speaker");
            add.onClick = [this] { editLayout ([] (immersive::Layout& l) { immersive::Speaker s; s.label = "S" + juce::String (l.channels() + 1); l.speakers.push_back (s); }); };
            remove.setButtonText ("Remove Speaker");
            remove.onClick = [this]
            {
                const int row = table.getSelectedRow();
                editLayout ([row] (immersive::Layout& l) { if (row >= 0 && row < l.channels() && l.channels() > 1) l.speakers.erase (l.speakers.begin() + row); });
            };
            for (auto* b : { &add, &remove }) addAndMakeVisible (*b);
            info.setFont (font (11.5f));
            info.setColour (juce::Label::textColourId, colours::textFaint);
            addAndMakeVisible (info);

            table.setModel (this);
            auto& hd = table.getHeader();
            int c = 1;
            for (auto [name, w] : { std::pair<const char*, int> { "#", 28 }, { "Speaker", 80 }, { "Azimuth", 70 }, { "Elevation", 70 }, { "LFE", 40 },
                                    { "Trim dB", 64 }, { "Delay ms", 70 }, { "Mute", 44 }, { "Solo", 44 } })
                hd.addColumn (name, c++, w, 28, 200, juce::TableHeaderComponent::notSortable);
            table.setRowHeight (24);
            table.setColour (juce::ListBox::backgroundColourId, colours::panel.darker (0.15f));
            addAndMakeVisible (table);
            refresh();
            startTimerHz (2);
            setSize (640, 520);
        }

        void refresh()
        {
            auto* e = host.edit ? host.edit() : nullptr;
            if (e == nullptr) return;
            layout = immersive::scene::outputLayout (*e);
            int id = 99;
            for (size_t i = 0; i < immersive::presets().size(); ++i) if (samePlaces (immersive::presets()[i], layout)) id = (int) i + 1;
            layoutBox.setSelectedId (id, juce::dontSendNotification);
            outBox.clear (juce::dontSendNotification);
            if (host.outputs)
            {
                const auto outs = host.outputs();
                for (int i = 0; i < outs.size(); ++i) outBox.addItem (outs[i], i + 1);
                if (host.currentOutput) outBox.setText (host.currentOutput(), juce::dontSendNotification);
            }
            const int objects = immersive::scene::objects (*e).size(), beds = immersive::scene::beds (*e).size();
            info.setText (layout.name + ": " + juce::String (layout.channels()) + " channels. " + juce::String (objects) + " of " + juce::String (immersive::defaultObjectLimit)
                          + " objects, " + juce::String (beds) + (beds == 1 ? " bed" : " beds") + ". Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary formats.",
                          juce::dontSendNotification);
            table.updateContent();
            table.repaint();
        }

        /** For the robot: a speaker's trim. */
        void setTrim (int speaker, float db) { editLayout ([=] (immersive::Layout& l) { if (speaker >= 0 && speaker < l.channels()) l.speakers[(size_t) speaker].trimDb = db; }, false); }
        void choose (const juce::String& presetId)
        {
            for (size_t i = 0; i < immersive::presets().size(); ++i)
                if (immersive::presets()[i].id == presetId) { layoutBox.setSelectedId ((int) i + 1, juce::dontSendNotification); choosePreset(); }
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto top = r.removeFromTop (26);
            title.setBounds (top.removeFromLeft (100));
            layoutBox.setBounds (top.removeFromLeft (120));
            top.removeFromLeft (16);
            outL.setBounds (top.removeFromLeft (110));
            outBox.setBounds (top.removeFromLeft (200));
            r.removeFromTop (6);
            auto bottom = r.removeFromBottom (26);
            add.setBounds (bottom.removeFromLeft (110));
            bottom.removeFromLeft (6);
            remove.setBounds (bottom.removeFromLeft (130));
            r.removeFromBottom (4);
            info.setBounds (r.removeFromBottom (34));
            r.removeFromBottom (4);
            table.setBounds (r);
        }

    private:
        Host host;
        immersive::Layout layout;
        juce::Label title, outL, info;
        juce::ComboBox layoutBox, outBox;
        juce::TextButton add, remove;
        juce::TableListBox table;

        /** The same speakers in the same places (calibration apart). */
        static bool samePlaces (const immersive::Layout& a, const immersive::Layout& b)
        {
            if (a.speakers.size() != b.speakers.size()) return false;
            for (size_t i = 0; i < a.speakers.size(); ++i)
            {
                const auto &x = a.speakers[i], &y = b.speakers[i];
                if (x.label != y.label || x.azimuth != y.azimuth || x.elevation != y.elevation || x.lfe != y.lfe) return false;
            }
            return true;
        }

        void timerCallback() override
        {
            auto* e = host.edit ? host.edit() : nullptr;
            if (e != nullptr && immersive::scene::outputLayout (*e) != layout) refresh();
        }

        void choosePreset()
        {
            const int id = layoutBox.getSelectedId();
            if (id < 1 || id > (int) immersive::presets().size()) return;
            auto next = immersive::presets()[(size_t) id - 1];
            // keep the calibration of speakers the new layout shares with the old
            for (auto& s : next.speakers)
                if (const int i = layout.indexOf (s.label); i >= 0)
                {
                    s.trimDb = layout.speakers[(size_t) i].trimDb;
                    s.delayMs = layout.speakers[(size_t) i].delayMs;
                    s.muted = layout.speakers[(size_t) i].muted;
                }
            apply (next, true);
        }

        void editLayout (std::function<void (immersive::Layout&)> fn, bool structural = true)
        {
            auto next = layout;
            fn (next);
            if (structural)
            {
                bool preset = false;
                for (auto& p : immersive::presets()) preset = preset || samePlaces (p, next);
                if (! preset && next.id != "custom") { next.id = "custom"; next.name = "Custom"; next.bs2051.clear(); }
            }
            apply (next, structural);
        }

        void apply (const immersive::Layout& next, bool rebuild)
        {
            auto* e = host.edit ? host.edit() : nullptr;
            if (e == nullptr || next == layout) return;
            auto& um = e->getUndoManager();
            um.beginNewTransaction ("Tonkori Immersive layout");
            immersive::scene::setOutputLayout (*e, next, &um);
            layout = next;
            if (auto* bus = immersive::engine::speakerBus (*e))
                if (auto* mon = immersive::engine::rendererOn<immersive::engine::MonitorPlugin> (*bus)) mon->refresh();
            if (rebuild && host.changed) host.changed();
            refresh();
        }

        // the table
        int getNumRows() override { return layout.channels(); }

        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            if (selected) g.fillAll (colours::accent.withAlpha (0.2f));
            else if (row % 2) g.fillAll (colours::panel.darker (0.05f));
        }

        void paintCell (juce::Graphics&, int, int, int, int, bool) override {}

        juce::Component* refreshComponentForCell (int row, int column, bool, juce::Component* existing) override
        {
            delete existing;
            if (row < 0 || row >= layout.channels()) return nullptr;
            const auto& s = layout.speakers[(size_t) row];
            if (column == 1)
            {
                auto* l = new juce::Label ({}, juce::String (row + 1));
                l->setColour (juce::Label::textColourId, colours::textFaint);
                return l;
            }
            if (column == 5 || column == 8 || column == 9)
            {
                auto* b = new juce::ToggleButton();
                const bool soloed = soloOf (row);
                b->setToggleState (column == 5 ? s.lfe : column == 8 ? s.muted : soloed, juce::dontSendNotification);
                b->onClick = [this, row, column, b]
                {
                    const bool on = b->getToggleState();
                    if (column == 9) { setSolo (row, on); return; }
                    editLayout ([=] (immersive::Layout& l) { auto& sp = l.speakers[(size_t) row]; if (column == 5) sp.lfe = on; else sp.muted = on; }, column == 5);
                };
                return b;
            }
            auto* ed = new juce::Label();
            ed->setEditable (true);
            ed->setColour (juce::Label::textColourId, colours::text);
            ed->setText (column == 2 ? s.label : column == 3 ? juce::String (s.azimuth, 1) : column == 4 ? juce::String (s.elevation, 1)
                         : column == 6 ? juce::String (s.trimDb, 1) : juce::String (s.delayMs, 3), juce::dontSendNotification);
            ed->onTextChange = [this, row, column, ed]
            {
                const auto t = ed->getText();
                editLayout ([=] (immersive::Layout& l)
                {
                    auto& sp = l.speakers[(size_t) row];
                    switch (column)
                    {
                        case 2: sp.label = t.trim().isEmpty() ? sp.label : t.trim(); break;
                        case 3: sp.azimuth = juce::jlimit (-180.0, 180.0, t.getDoubleValue()); break;
                        case 4: sp.elevation = juce::jlimit (-90.0, 90.0, t.getDoubleValue()); break;
                        case 6: sp.trimDb = juce::jlimit (-40.0f, 12.0f, t.getFloatValue()); break;
                        default: sp.delayMs = juce::jlimit (0.0, 99.0, t.getDoubleValue()); break;
                    }
                }, column <= 4);
            };
            return ed;
        }

        immersive::engine::MonitorPlugin* monitor()
        {
            auto* e = host.edit ? host.edit() : nullptr;
            auto* bus = e != nullptr ? immersive::engine::speakerBus (*e) : nullptr;
            return bus != nullptr ? immersive::engine::rendererOn<immersive::engine::MonitorPlugin> (*bus) : nullptr;
        }

        bool soloOf (int row)
        {
            auto* m = monitor();
            if (m == nullptr) return false;
            juce::StringArray s;
            s.addTokens (m->soloMask.get(), ",", {});
            return s.contains (juce::String (row));
        }

        void setSolo (int row, bool on)
        {
            auto* m = monitor();
            if (m == nullptr) return;
            juce::StringArray s;
            s.addTokens (m->soloMask.get(), ",", {});
            s.removeEmptyStrings();
            if (on) s.addIfNotAlreadyThere (juce::String (row)); else s.removeString (juce::String (row));
            juce::Array<int> rows;
            for (auto& x : s) rows.add (x.getIntValue());
            m->setSolo (rows);
        }
    };
}
