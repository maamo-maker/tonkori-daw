#pragma once

#include <JuceHeader.h>
#include "Theme.h"

/*  Floating windows: the mixer and the transport in their own windows, and the rule that keeps
    every window but the main one (those two, plug-in editors, tool windows) above the main window
    while Tonkori is the active application. When another application comes forward they drop to
    the normal level, so it can cover them; their order above the main window stays. */

namespace tonkori::ui
{
    class FloatingWindow : public juce::DocumentWindow
    {
    public:
        /** stateKey: where its position and size are kept (in props). onClose: the owner hides or
            deletes it (the close button only reports). */
        FloatingWindow (const juce::String& title, juce::String stateKey, juce::PropertiesFile& props,
                        juce::KeyListener* shortcuts, std::function<void()> onClose)
            : juce::DocumentWindow (title, colours::panel, juce::DocumentWindow::closeButton),
              key (std::move (stateKey)), properties (props), closed (std::move (onClose))
        {
            setUsingNativeTitleBar (true);
            setResizable (true, false);
            if (shortcuts != nullptr) addKeyListener (shortcuts);   // space plays, and the rest, from this window too
        }

        ~FloatingWindow() override { saveState(); }

        /** Shows it where it was last, if that is still on a screen; else centred at this size. */
        void open (int defaultWidth, int defaultHeight)
        {
            const auto state = properties.getValue (key);
            bool placed = state.isNotEmpty() && restoreWindowStateFromString (state);
            if (placed)
            {
                const auto& displays = juce::Desktop::getInstance().getDisplays();
                const auto* d = displays.getDisplayForRect (getBounds());
                placed = d != nullptr && d->userArea.intersects (getBounds().withHeight (30));   // its title bar reachable
            }
            if (! placed) centreWithSize (defaultWidth, defaultHeight);
            setVisible (true);
            toFront (false);
        }

        void saveState()
        {
            if (isOnDesktop() && getWidth() > 0) properties.setValue (key, getWindowStateAsString());
        }

        void closeButtonPressed() override
        {
            saveState();
            if (closed) closed();
        }

    private:
        juce::String key;
        juce::PropertiesFile& properties;
        std::function<void()> closed;
    };

    //==============================================================================
    class FloatingLevels : private juce::Timer
    {
    public:
        explicit FloatingLevels (juce::Component& mainContent) : main (mainContent) { startTimer (200); }

    private:
        juce::Component& main;

        void timerCallback() override
        {
            const bool foreground = juce::Process::isForegroundProcess();
            auto* mainWindow = main.getTopLevelComponent();
            for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
                if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i))
                    if (w != mainWindow && w->isVisible() && dynamic_cast<juce::AlertWindow*> (w) == nullptr
                        && w->isAlwaysOnTop() != foreground)
                        w->setAlwaysOnTop (foreground);
        }
    };
}
