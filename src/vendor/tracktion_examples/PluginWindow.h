#pragma once

#include "ui/GenericPluginEditor.h"
#include "model/ParamUndo.h"
#include "model/Bypass.h"
#include "safety/Safety.h"

inline bool isDPIAware (te::Plugin&)
{
	// You should keep a DB of if plugins are DPI aware or not and recall that value
	// here. You should let the user toggle the value if the plugin appears tiny
	return true;
}

//==============================================================================
/** Tonkori: the effect's Dry/Wet in the header of its window, as Ableton has on every device (the owner, 14 Dec).
    A knob and its percentage; dragging it is a gesture, so Touch and Latch record it; double-click returns to 100%. */
struct DryWetBar : public juce::Component, private juce::Timer
{
    static constexpr int height = 30;

    explicit DryWetBar (te::AutomatableParameter& p) : param (&p)
    {
        setComponentID ("plugin.drywet.bar");
        knob.setComponentID ("plugin.drywet");
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setRange (0.0, 1.0, 0.0);
        knob.setDoubleClickReturnValue (true, 1.0);
        knob.setTooltip ("Dry/Wet: how much of the effect you hear. 100% is the effect alone; drag, or double-click for 100%");
        knob.setValue (param->getCurrentValue(), juce::dontSendNotification);
        // a drag is one undo step (and a gesture, for Touch and Latch); a double-click to 100% is one too
        knob.onDragStart = [this] { gesture.begin (*param); param->parameterChangeGestureBegin(); };
        knob.onDragEnd = [this]
        {
            param->parameterChangeGestureEnd();
            auto& um = param->getEdit().getUndoManager();
            um.beginNewTransaction ("Dry/Wet");
            gesture.end (um);
        };
        knob.onValueChange = [this]
        {
            if (gesture.isActive()) param->setParameter ((float) knob.getValue(), juce::sendNotification);
            else
            {
                auto& um = param->getEdit().getUndoManager();
                um.beginNewTransaction ("Dry/Wet");
                tonkori::paramundo::set (*param, (float) knob.getValue(), um);
            }
            repaint();
        };
        addAndMakeVisible (knob);
        startTimerHz (15);
    }

    float value() const { return param->getCurrentValue(); }

    void paint (juce::Graphics& g) override
    {
        namespace c = tonkori::ui::colours;
        g.fillAll (c::panel);
        g.setColour (c::line);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        g.setColour (c::textDim);
        g.setFont (tonkori::ui::font (11.5f, true));
        g.drawText ("Dry/Wet", juce::Rectangle<int> (10, 0, 60, getHeight()), juce::Justification::centredLeft);
        g.setColour (c::text);
        g.setFont (tonkori::ui::font (11.5f));
        g.drawText (param->getCurrentValueAsString(), juce::Rectangle<int> (knob.getRight() + 6, 0, 48, getHeight()), juce::Justification::centredLeft);
    }

    void resized() override { knob.setBounds (70, (getHeight() - 24) / 2, 24, 24); }

private:
    te::AutomatableParameter::Ptr param;
    juce::Slider knob;
    tonkori::paramundo::Gesture gesture;
    float shown = -1.0f;

    void timerCallback() override
    {
        // automation, an undo or a remote moved it: the knob follows (unless it is being turned)
        const float v = param->getCurrentValue();
        if (v == shown || knob.isMouseButtonDown()) return;
        shown = v;
        knob.setValue (v, juce::dontSendNotification);
        repaint();
    }
};

//==============================================================================
/** Tonkori: an effect's window is its own editor with the Dry/Wet bar above it. */
struct DryWetFrame : public te::Plugin::EditorComponent
{
    DryWetFrame (std::unique_ptr<te::Plugin::EditorComponent> editorToShow, te::AutomatableParameter& p)
        : inner (std::move (editorToShow)), bar (p)
    {
        addAndMakeVisible (bar);
        addAndMakeVisible (*inner);
        fit();
    }

    bool allowWindowResizing() override                         { return inner->allowWindowResizing(); }
    juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return inner->getBoundsConstrainer(); }
    bool isEditorResizable() override                           { return inner->isEditorResizable(); }
    void abandonAfterCrash() override                           { inner->abandonAfterCrash(); }

    void resized() override
    {
        auto r = getLocalBounds();
        bar.setBounds (r.removeFromTop (DryWetBar::height));
        if (inner->allowWindowResizing()) inner->setBounds (r);
        else inner->setBounds (r.withSize (inner->getWidth(), inner->getHeight()));
    }

    void childBoundsChanged (juce::Component* c) override
    {
        if (c == inner.get() && ! inner->allowWindowResizing()) fit();
    }

private:
    std::unique_ptr<te::Plugin::EditorComponent> inner;
    DryWetBar bar;

    void fit() { setSize (juce::jmax (200, inner->getWidth()), inner->getHeight() + DryWetBar::height); }
};

//==============================================================================
struct AudioProcessorEditorContentComp : public te::Plugin::EditorComponent
{
    AudioProcessorEditorContentComp (te::ExternalPlugin& plug) : plugin (plug)
    {
        JUCE_AUTORELEASEPOOL
        {
            if (auto pi = plugin.getAudioPluginInstance())
            {
                editor.reset (pi->createEditorAndMakeActive());

                if (editor == nullptr)
                    editor = std::make_unique<GenericAudioProcessorEditor> (*pi);

                addAndMakeVisible (*editor);
            }
        }

        resizeToFitEditor (true);
    }

    bool allowWindowResizing() override { return false; }

    ComponentBoundsConstrainer* getBoundsConstrainer() override
    {
        if (editor == nullptr || allowWindowResizing())
            return {};

        return editor->getConstrainer();
    }

    void resized() override
    {
        if (editor != nullptr)
            editor->setBounds (getLocalBounds());
    }

    void childBoundsChanged (Component* c) override
    {
        if (c == editor.get())
        {
            plugin.edit.pluginChanged (plugin);
            resizeToFitEditor();
        }
    }

    void resizeToFitEditor (bool force = false)
    {
        if (force || ! allowWindowResizing())
            setSize (jmax (8, editor != nullptr ? editor->getWidth() : 0), jmax (8, editor != nullptr ? editor->getHeight() : 0));
    }

    te::ExternalPlugin& plugin;
    std::unique_ptr<AudioProcessorEditor> editor;

    AudioProcessorEditorContentComp() = delete;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioProcessorEditorContentComp)
};

//=============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (te::Plugin&);
    ~PluginWindow() override;

    static std::unique_ptr<Component> create (te::Plugin&);

    void show();

    void setEditor (std::unique_ptr<te::Plugin::EditorComponent>);
    te::Plugin::EditorComponent* getEditor() const         { return editor.get(); }

    void recreateEditor();
    void recreateEditorAsync();

private:
    void moved() override;
    // Tonkori: closing hides the window and keeps the plug-in's editor (see ui/PluginMenu.h)
    void userTriedToCloseWindow() override
    {
        tonkori::safety::note ("Close plug-in window: " + plugin.getName());
        if (plugin.edit.engine.getPropertyStorage().getPropertiesFile().getBoolValue ("tkPluginWindowsDestroyOnClose", false))
            plugin.windowState->closeWindowExplicitly();
        else
            setVisible (false);
    }
    void closeButtonPressed() override              { userTriedToCloseWindow(); }
    float getDesktopScaleFactor() const override    { return 1.0f; }

    std::unique_ptr<te::Plugin::EditorComponent> editor;

    te::Plugin& plugin;
    te::PluginWindowState& windowState;
    bool updateStoredBounds = false;
};

//==============================================================================
#if JUCE_LINUX
 constexpr bool shouldAddPluginWindowToDesktop = false;
#else
 constexpr bool shouldAddPluginWindowToDesktop = true;
#endif

PluginWindow::PluginWindow (te::Plugin& plug)
    : DocumentWindow (tonkori::ui::windowTitleFor (plug), Colours::black,         // Tonkori: "Hardware Insert", as the menu says
                       DocumentWindow::closeButton, shouldAddPluginWindowToDesktop),
      plugin (plug), windowState (*plug.windowState)
{
    getConstrainer()->setMinimumOnscreenAmounts (0x10000, 50, 30, 50);
    setResizeLimits (100, 50, 4000, 4000);

    recreateEditor();

    setBoundsConstrained (getLocalBounds() + plugin.windowState->choosePositionForPluginWindow());

    #if JUCE_LINUX
     setAlwaysOnTop (true);
     addToDesktop();
    #endif

     updateStoredBounds = true;
}

PluginWindow::~PluginWindow()
{
    updateStoredBounds = false;
    plugin.edit.flushPluginStateIfNeeded (plugin);
    setEditor (nullptr);
}

void PluginWindow::show()
{
    setVisible (true);
    toFront (false);
    setBoundsConstrained (getBounds());
}

void PluginWindow::setEditor (std::unique_ptr<te::Plugin::EditorComponent> newEditor)
{
    JUCE_AUTORELEASEPOOL
    {
        setConstrainer (nullptr);
        editor.reset();

        if (newEditor != nullptr)
        {
            editor = std::move (newEditor);
            setContentNonOwned (editor.get(), true);
        }

        setResizable (editor == nullptr || editor->allowWindowResizing(), false);

        if (editor != nullptr && editor->allowWindowResizing())
            setConstrainer (editor->getBoundsConstrainer());
    }
}

std::unique_ptr<Component> PluginWindow::create (te::Plugin& plugin)
{
    if (auto externalPlugin = dynamic_cast<te::ExternalPlugin*> (&plugin))
        if (externalPlugin->getAudioPluginInstance() == nullptr)
            return nullptr;

    std::unique_ptr<PluginWindow> w;

    {
        struct Blocker : public Component { void inputAttemptWhenModal() override {} };

        Blocker blocker;
        blocker.enterModalState (false);

       #if JUCE_WINDOWS && JUCE_WIN_PER_MONITOR_DPI_AWARE
        if (! isDPIAware (plugin))
        {
            ScopedDPIAwarenessDisabler disableDPIAwareness;
            w = std::make_unique<PluginWindow> (plugin);
        }
        else
       #endif
        {
            w = std::make_unique<PluginWindow> (plugin);
        }
    }

    if (w == nullptr || w->getEditor() == nullptr)
        return {};

    w->show();

    return w;
}

void PluginWindow::recreateEditor()
{
    setEditor (nullptr);
    tonkori::bypass::connect (plugin);                            // Tonkori: the window's Bypass shows the console's rest (Build 71)
    auto editorToShow = tonkori::ui::createEditorFor (plugin);   // Tonkori: built-in processors get a generic editor
    // Tonkori: an effect's Dry/Wet above its own window (the owner, 14 Dec)
    if (editorToShow != nullptr)
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&plugin); ext != nullptr && ext->hasDryWet() && ext->dryWetMix != nullptr)
            editorToShow = std::make_unique<DryWetFrame> (std::move (editorToShow), *ext->dryWetMix);
    setEditor (std::move (editorToShow));
}

void PluginWindow::recreateEditorAsync()
{
    setEditor (nullptr);

    Timer::callAfterDelay (50, [this, sp = SafePointer<Component> (this)]
                               {
                                   if (sp != nullptr)
                                       recreateEditor();
                               });
}

void PluginWindow::moved()
{
    if (updateStoredBounds)
    {
        plugin.windowState->lastWindowBounds = getBounds();
        plugin.edit.pluginChanged (plugin);
    }
}

//==============================================================================
class ExtendedUIBehaviour : public te::UIBehaviour
{
public:
    ExtendedUIBehaviour() = default;

    std::unique_ptr<Component> createPluginWindow (te::PluginWindowState& pws) override
    {
        if (auto ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
            return PluginWindow::create (ws->plugin);

        return {};
    }

    void recreatePluginWindowContentAsync (te::Plugin& p) override
    {
        if (auto* w = dynamic_cast<PluginWindow*> (p.windowState->pluginWindow.get()))
            return w->recreateEditorAsync();

        UIBehaviour::recreatePluginWindowContentAsync (p);
    }
};
