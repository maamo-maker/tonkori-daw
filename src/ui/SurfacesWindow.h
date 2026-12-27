#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"
#include "surfaces/Surfaces.h"

/*  Transport > Control Surfaces...: the surfaces on this Mac, a row each: on, the protocol (HUI, Mackie Control,
    Mackie Control Extender), the MIDI input and output. Add Surface, Remove, and Apply (the surfaces open, and the
    line under the list says how each went). Ports a surface uses stop reaching tracks. */

namespace tonkori::ui
{
    class SurfacesPanel : public juce::Component
    {
    public:
        struct Host
        {
            std::function<std::vector<surfaces::Config>()> load;
            std::function<juce::StringArray (const std::vector<surfaces::Config>&)> apply;   // saves, opens, reports
        };

        explicit SurfacesPanel (Host h) : host (std::move (h))
        {
            setComponentID ("surfaces.panel");
            configs = host.load ? host.load() : std::vector<surfaces::Config> {};
            for (auto* b : { &add, &remove, &applyButton }) addAndMakeVisible (b);
            add.onClick = [this] { configs.push_back ({}); rebuild(); };
            remove.onClick = [this] { if (! configs.empty()) { configs.pop_back(); rebuild(); } };
            applyButton.onClick = [this] { applyNow(); };
            addAndMakeVisible (status);
            status.setColour (juce::Label::textColourId, colours::textDim);
            status.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
            note.setColour (juce::Label::textColourId, colours::textFaint);
            note.setText ("HUI or Mackie Control over MIDI. A surface's MIDI input stops reaching tracks. EUCON, Avid Control and Oasis aren't supported "
                          "(they need vendor agreements).", juce::dontSendNotification);
            rebuild();
            setSize (760, 360);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            note.setBounds (r.removeFromBottom (34));
            status.setBounds (r.removeFromBottom (60));
            auto bottom = r.removeFromBottom (30);
            add.setBounds (bottom.removeFromLeft (120)); bottom.removeFromLeft (8);
            remove.setBounds (bottom.removeFromLeft (100));
            applyButton.setBounds (bottom.removeFromRight (100));
            r.removeFromBottom (8);
            for (auto* row : rows) row->setBounds (r.removeFromTop (30));
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        // for the robot
        void setAll (const std::vector<surfaces::Config>& c) { configs = c; rebuild(); }
        void applyNow()
        {
            if (host.apply) status.setText (host.apply (configs).joinIntoString ("\n"), juce::dontSendNotification);
        }
        juce::String statusText() const { return status.getText(); }

    private:
        struct Row : public juce::Component
        {
            Row (surfaces::Config& c, std::function<void()> changed) : config (c)
            {
                addAndMakeVisible (on);
                on.setToggleState (c.on, juce::dontSendNotification);
                on.onClick = [this, changed] { config.on = on.getToggleState(); changed(); };
                addAndMakeVisible (type);
                type.addItem ("HUI", 1); type.addItem ("Mackie Control", 2); type.addItem ("Mackie Control Extender", 3);
                type.setSelectedId (c.type == "hui" ? 1 : c.type == "mcu-xt" ? 3 : 2, juce::dontSendNotification);
                type.onChange = [this, changed] { config.type = type.getSelectedId() == 1 ? "hui" : type.getSelectedId() == 3 ? "mcu-xt" : "mcu"; changed(); };
                for (auto* b : { &in, &out }) addAndMakeVisible (b);
                int id = 1;
                for (auto& d : juce::MidiInput::getAvailableDevices()) in.addItem (d.name, id++);
                id = 1;
                for (auto& d : juce::MidiOutput::getAvailableDevices()) out.addItem (d.name, id++);
                in.setText (c.input, juce::dontSendNotification);
                out.setText (c.output, juce::dontSendNotification);
                in.setTextWhenNothingSelected ("MIDI input");
                out.setTextWhenNothingSelected ("MIDI output");
                in.onChange = [this, changed] { config.input = in.getText(); changed(); };
                out.onChange = [this, changed] { config.output = out.getText(); changed(); };
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (0, 2);
                on.setBounds (r.removeFromLeft (40));
                type.setBounds (r.removeFromLeft (210)); r.removeFromLeft (8);
                const int w = (r.getWidth() - 8) / 2;
                in.setBounds (r.removeFromLeft (w)); r.removeFromLeft (8);
                out.setBounds (r);
            }
            surfaces::Config& config;
            juce::ToggleButton on;
            juce::ComboBox type, in, out;
        };

        Host host;
        std::vector<surfaces::Config> configs;
        juce::OwnedArray<Row> rows;
        juce::TextButton add { "Add Surface" }, remove { "Remove" }, applyButton { "Apply" };
        juce::Label status, note;

        void rebuild()
        {
            rows.clear();
            for (auto& c : configs) addAndMakeVisible (rows.add (new Row (c, [] {})));
            resized();
        }
    };
}
