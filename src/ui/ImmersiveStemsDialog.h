#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../immersive/Stems.h"

/*  File > Export > Tonkori Immersive Stems...: which layouts (a tick each, 5.0.2 to 9.1.6), the word length and the
    range. Shown inside the dialog's own window, above its Export... and Cancel buttons. */

namespace tonkori::ui
{
    class ImmersiveStemsPanel : public juce::Component
    {
    public:
        struct Choice
        {
            juce::StringArray layouts;
            int bits = 24;
            bool timeSelection = false;
        };

        ImmersiveStemsPanel (const juce::StringArray& ticked, int bits, bool hasRange)
        {
            setComponentID ("immersivestems.panel");
            heading.setText ("Layouts (each one file, its channels in ITU-R BS.2051's order)", juce::dontSendNotification);
            for (auto* l : { &heading, &bitsL, &rangeL })
            {
                l->setFont (font (12.0f));
                l->setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (*l);
            }
            for (auto& l : immersive::stems::layouts())
            {
                auto* b = ticks.add (new juce::ToggleButton (l.id));
                b->setComponentID ("immersivestems." + l.id);
                b->setToggleState (ticked.contains (l.id), juce::dontSendNotification);
                b->setTooltip (immersive::stems::describe (l));
                addAndMakeVisible (b);
            }
            bitsL.setText ("Word length", juce::dontSendNotification);
            word.addItemList ({ "24-bit", "32-bit float" }, 1);
            word.setSelectedItemIndex (bits == 32 ? 1 : 0, juce::dontSendNotification);
            rangeL.setText ("Range", juce::dontSendNotification);
            range.addItemList (hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, 1);
            range.setSelectedItemIndex (0, juce::dontSendNotification);
            hasSelection = hasRange;
            addAndMakeVisible (word);
            addAndMakeVisible (range);
            setSize (440, 210);
        }

        Choice choice() const
        {
            Choice c;
            for (auto* b : ticks) if (b->getToggleState()) c.layouts.add (b->getButtonText());
            c.bits = word.getSelectedItemIndex() == 1 ? 32 : 24;
            c.timeSelection = hasSelection && range.getSelectedItemIndex() == 0;
            return c;
        }

        /** For the robot: the layouts ticked, the others not. */
        void setLayouts (const juce::StringArray& ids)
        {
            for (auto* b : ticks) b->setToggleState (ids.contains (b->getButtonText()), juce::dontSendNotification);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            heading.setBounds (r.removeFromTop (20));
            r.removeFromTop (4);
            auto grid = r.removeFromTop (3 * 26);
            const int columns = 4, w = grid.getWidth() / columns;
            for (int i = 0; i < ticks.size(); ++i)
                ticks[i]->setBounds (grid.getX() + (i % columns) * w, grid.getY() + (i / columns) * 26, w, 24);
            r.removeFromTop (10);
            auto row = r.removeFromTop (26);
            bitsL.setBounds (row.removeFromLeft (100));
            word.setBounds (row.removeFromLeft (160));
            r.removeFromTop (6);
            row = r.removeFromTop (26);
            rangeL.setBounds (row.removeFromLeft (100));
            range.setBounds (row.removeFromLeft (160));
        }

    private:
        juce::Label heading, bitsL, rangeL;
        juce::OwnedArray<juce::ToggleButton> ticks;
        juce::ComboBox word, range;
        bool hasSelection = false;
    };
}
