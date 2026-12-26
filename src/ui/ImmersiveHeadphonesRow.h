#pragma once

#include <JuceHeader.h>
#include "../immersive/Headphones.h"
#include "Theme.h"

namespace te = tracktion;

/*  Lane D: the monitor section's Headphones row (Window > Tonkori Immersive Monitor Section).

    Headphones: Off, or a pair of the sound card's outputs: the speaker bus rendered binaurally to that pair while the
    speakers play. Headphones HRTF... opens the headphones' own Tonkori Immersive Binaural window (the HRTF set,
    Import Personal HRTF..., the speakers). Beside them, what plays and how far behind the speakers. */

namespace tonkori::ui
{
    class ImmersiveHeadphonesRow : public juce::Component, private juce::Timer
    {
    public:
        explicit ImmersiveHeadphonesRow (te::Edit& e) : edit (e)
        {
            setComponentID ("immersive.headphones");
            addAndMakeVisible (label);
            label.setText ("Headphones", juce::dontSendNotification);
            addAndMakeVisible (outputs);
            outputs.setComponentID ("immersive.headphones.output");
            outputs.onChange = [this] { choose(); };
            addAndMakeVisible (hrtf);
            hrtf.setComponentID ("immersive.headphones.hrtf");
            hrtf.onClick = [this] { showHrtf(); };
            addAndMakeVisible (info);
            lookAndFeelChanged();
            fill();
            startTimerHz (2);
        }

        ~ImmersiveHeadphonesRow() override { window = nullptr; }

        void lookAndFeelChanged() override { info.setColour (juce::Label::textColourId, colours::textDim); }

        void resized() override
        {
            auto r = getLocalBounds();
            label.setBounds (r.removeFromLeft (90));
            outputs.setBounds (r.removeFromLeft (260));
            r.removeFromLeft (8);
            hrtf.setBounds (r.removeFromLeft (170));
            r.removeFromLeft (8);
            info.setBounds (r);
        }

        /** The pairs offered, as listed (for the robot): "Off" first. */
        juce::StringArray choices() const
        {
            juce::StringArray s;
            for (int i = 0; i < outputs.getNumItems(); ++i) s.add (outputs.getItemText (i));
            return s;
        }

        /** Chooses the listed item, as a click does (for the robot). */
        void chooseItem (int index) { outputs.setSelectedItemIndex (index, juce::sendNotificationSync); }

        /** Opens the headphones' Binaural window, as Headphones HRTF... does. */
        void showHrtf()
        {
            auto* phones = immersive::headphones::find (edit);
            if (phones == nullptr) return;
            window = std::make_unique<HrtfWindow> (*phones);
        }

        bool hrtfWindowShowing() const { return window != nullptr && window->isVisible(); }
        void closeHrtf() { window = nullptr; }

        juce::String infoText() const { return info.getText(); }

    private:
        /** The headphones' own Tonkori Immersive Binaural window: its panel, the feed kept while it is open. */
        struct HrtfWindow : juce::DocumentWindow
        {
            explicit HrtfWindow (immersive::headphones::HeadphonePlugin& p)
                : juce::DocumentWindow ("Headphones: Tonkori Immersive Binaural", colours::bg, juce::DocumentWindow::closeButton),
                  keepAlive (&p)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (p.processor().createPanel().release(), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
            te::Plugin::Ptr keepAlive;
        };

        te::Edit& edit;
        juce::Label label, info;
        juce::ComboBox outputs;
        juce::TextButton hrtf { "Headphones HRTF..." };
        std::vector<int> firstChannels;
        std::unique_ptr<HrtfWindow> window;
        juce::String shownDevice;

        juce::AudioIODevice* device() const { return edit.engine.getDeviceManager().deviceManager.getCurrentAudioDevice(); }

        void fill()
        {
            outputs.clear (juce::dontSendNotification);
            firstChannels.clear();
            outputs.addItem ("Off", 1);
            int id = 2;
            for (auto& [first, name] : immersive::headphones::pairs (device()))
            {
                outputs.addItem (name, id++);
                firstChannels.push_back (first);
            }
            auto* phones = immersive::headphones::find (edit);
            const int pair = phones != nullptr ? phones->pair() : -1;
            int selected = 1;
            for (size_t i = 0; i < firstChannels.size(); ++i) if (firstChannels[i] == pair) selected = (int) i + 2;
            if (pair >= 0 && selected == 1)          // kept with the session, from another sound card
            {
                outputs.addItem ("Outputs " + juce::String (pair + 1) + "+" + juce::String (pair + 2) + " (not on this sound card)", id);
                firstChannels.push_back (pair);
                selected = id;
            }
            outputs.setSelectedId (selected, juce::dontSendNotification);
            hrtf.setEnabled (phones != nullptr);
            info.setText (immersive::headphones::describe (phones), juce::dontSendNotification);
            shownDevice = deviceKey();
        }

        void choose()
        {
            const int id = outputs.getSelectedId();
            const int first = id <= 1 || id - 2 >= (int) firstChannels.size() ? -1 : firstChannels[(size_t) (id - 2)];
            immersive::headphones::setOutput (edit, first);
            fill();
        }

        juce::String deviceKey() const
        {
            auto* d = device();
            return d == nullptr ? juce::String() : d->getName() + "|" + d->getOutputChannelNames().joinIntoString (",");
        }

        void timerCallback() override
        {
            if (deviceKey() != shownDevice) fill();
            else info.setText (immersive::headphones::describe (immersive::headphones::find (edit)), juce::dontSendNotification);
        }
    };
}
