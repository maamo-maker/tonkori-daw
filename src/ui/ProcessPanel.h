#pragma once

#include <JuceHeader.h>
#include "Theme.h"

/*  Clip > Process with Plug-in: the small window beside the plug-in's own while it is being set. Process renders the
    selected clips through it as it is set; Cancel (or closing it) lets the plug-in go. It is not modal: the plug-in's
    window stays in reach. */

namespace tonkori::ui
{
    class ProcessPanel : public juce::Component, private juce::ComponentListener
    {
    public:
        ProcessPanel (const juce::String& what, bool canRunElsewhere, std::function<void (bool ownProcess)> onProcess, std::function<void()> onCancel)
            : processFn (std::move (onProcess)), cancelFn (std::move (onCancel))
        {
            setComponentID ("process.panel");
            text.setText (what + ". Set the plug-in in its window, then Process: each clip gets a new file and keeps its place, fades and gain. "
                          "The original stays in the Clip List; Undo, or Clip > Revert to Unprocessed, puts it back.", juce::dontSendNotification);
            text.setFont (font (12.5f));
            text.setColour (juce::Label::textColourId, colours::text);
            text.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (text);
            own.setButtonText ("Run it in a process of its own (a crash stops only the processing)");
            own.setToggleState (canRunElsewhere, juce::dontSendNotification);
            own.setEnabled (canRunElsewhere);
            addAndMakeVisible (own);
            go.setButtonText ("Process");
            go.onClick = [this] { run(); };
            cancel.setButtonText ("Cancel");
            cancel.onClick = [this] { dismiss(); };
            addAndMakeVisible (go);
            addAndMakeVisible (cancel);
            setSize (460, 150);
        }

        ~ProcessPanel() override
        {
            if (watched != nullptr) watched->removeComponentListener (this);
            if (! finished && cancelFn) cancelFn();
        }

        // its window's close button hides the window: that is Cancel
        void parentHierarchyChanged() override
        {
            if (watched != nullptr) watched->removeComponentListener (this);
            watched = findParentComponentOfClass<juce::DialogWindow>();
            if (watched != nullptr) watched->addComponentListener (this);
        }
        void componentVisibilityChanged (juce::Component& c) override { if (! c.isVisible() && ! finished) dismiss(); }

        /** Process, as the button does (the robot presses it this way). */
        void run()
        {
            finished = true;
            auto fn = processFn;
            const bool elsewhere = own.getToggleState();
            close();
            if (fn) fn (elsewhere);
        }

        void dismiss()
        {
            finished = true;
            auto fn = cancelFn;
            close();
            if (fn) fn();
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 12);
            auto b = r.removeFromBottom (28);
            go.setBounds (b.removeFromRight (100));
            b.removeFromRight (8);
            cancel.setBounds (b.removeFromRight (90));
            r.removeFromBottom (8);
            own.setBounds (r.removeFromBottom (24));
            text.setBounds (r);
        }

    private:
        std::function<void (bool)> processFn;
        std::function<void()> cancelFn;
        juce::Label text;
        juce::ToggleButton own;
        juce::TextButton go, cancel;
        bool finished = false;
        juce::Component::SafePointer<juce::Component> watched;

        void close()
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::DialogWindow> (dw)] { delete w.getComponent(); });
        }
    };

    /** Shows the panel, not modal, in front. */
    inline juce::DialogWindow* showProcessPanel (std::unique_ptr<ProcessPanel> panel)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (panel.release());
        o.dialogTitle = "Process with Plug-in";
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        auto* dw = o.create();
        dw->setAlwaysOnTop (true);
        dw->setVisible (true);
        dw->toFront (true);
        return dw;
    }
}
