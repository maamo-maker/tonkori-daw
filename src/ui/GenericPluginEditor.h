#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Logo.h"
#include "HardwareInsertPanel.h"
#include "../model/Routing.h"
#include "../util/NumberText.h"

namespace te = tracktion;

/*  Editor for the engine's classics (EQ, compressor, reverb, delay, ...), which
    have no GUI of their own: one row per parameter with a slider and a typed value,
    double-click resets, the bypass switch on top, and "Load IR..." for the convolver.
    Chorus and Phaser keep their settings as plain properties, which nothing showed: they have rows too
    (kept with the session, one Undo step a move; they cannot be automated).
    Edits are undoable and heard live. */

namespace tonkori::ui
{
    /** The name a plug-in's window carries: the menu's name for the Hardware Insert ("Insert Plugin" to the engine). */
    inline juce::String windowTitleFor (te::Plugin& p) { return dynamic_cast<te::InsertPlugin*> (&p) != nullptr ? juce::String ("Hardware Insert") : p.getName(); }

    /** A setting a classic keeps as a property of its state. */
    struct StateControl
    {
        juce::Identifier id;
        juce::String name;
        double lo, hi, standard, middle;            // its range, its default, and what stands in the middle of the slider
        double shown;                               // what the number is multiplied by to be read ("0.5" is "50 %")
        int decimals;
        juce::String unit;
        juce::String text (double v) const          { return tonkori::numbers::upTo (v * shown, decimals) + unit; }
    };
    inline std::vector<StateControl> stateControls (te::Plugin& p)
    {
        if (dynamic_cast<te::ChorusPlugin*> (&p) != nullptr)
            return { { te::IDs::speedHz, "Speed", 0.05, 10.0, 1.0, 1.0, 1.0, 2, " Hz" }, { te::IDs::depthMs, "Depth", 0.0, 20.0, 3.0, 5.0, 1.0, 1, " ms" },
                     { te::IDs::width, "Width", 0.0, 1.0, 0.5, 0.5, 100.0, 0, " %" }, { te::IDs::mixProportion, "Mix", 0.0, 1.0, 0.5, 0.5, 100.0, 0, " %" } };
        if (dynamic_cast<te::PhaserPlugin*> (&p) != nullptr)
            return { { te::IDs::rate, "Speed", 0.02, 10.0, 0.4, 0.8, 1.0, 2, " Hz" }, { te::IDs::depth, "Depth", 0.0, 8.0, 5.0, 4.0, 1.0, 1, " octaves" },
                     { te::IDs::feedback, "Feedback", 0.0, 0.95, 0.7, 0.475, 100.0, 0, " %" } };
        return {};
    }

    class GenericPluginEditor : public te::Plugin::EditorComponent, private juce::Timer
    {
    public:
        explicit GenericPluginEditor (te::Plugin& p) : plugin (&p)
        {
            title.setText (p.getName(), juce::dontSendNotification);
            title.setFont (font (14.0f, true));
            title.setColour (juce::Label::textColourId, colours::text);
            addAndMakeVisible (title);

            bypass.setButtonText ("Bypass");
            bypass.setClickingTogglesState (true);
            bypass.setToggleState (! p.isEnabled(), juce::dontSendNotification);
            bypass.setColour (juce::TextButton::buttonOnColourId, colours::warn.darker (0.3f));
            bypass.onClick = [this] { if (plugin) plugin->setEnabled (! bypass.getToggleState()); };
            addAndMakeVisible (bypass);

            if (auto* ir = dynamic_cast<te::ImpulseResponsePlugin*> (&p))
            {
                loadIR.setButtonText ("Load IR...");
                loadIR.onClick = [this, ir]
                {
                    chooser = std::make_shared<juce::FileChooser> ("Impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
                    te::Plugin::Ptr keep (ir);
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                          [this, keep, ir] (const juce::FileChooser& fc)
                                          {
                                              if (fc.getResult().existsAsFile() && keep != nullptr)
                                              {
                                                  ir->loadImpulseResponse (fc.getResult());
                                                  irName.setText (fc.getResult().getFileName(), juce::dontSendNotification);
                                              }
                                          });
                };
                addAndMakeVisible (loadIR);
                irName.setFont (font (11.5f));
                irName.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (irName);
            }

            for (auto* param : p.getAutomatableParameters())
            {
                auto* row = rows.add (new Row (*param, p.edit.getUndoManager()));
                addAndMakeVisible (row);
            }

            for (auto& c : stateControls (p))
            {
                auto* row = stateRows.add (new StateRow (p, c));
                addAndMakeVisible (row);
            }

            setSize (420, 64 + (rows.size() + stateRows.size()) * 28 + (loadIR.isVisible() ? 30 : 0));
            startTimerHz (15);
        }

        bool allowWindowResizing() override                          { return false; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            // the Tonkori tree, left of the name, as on every Tonkori plug-in
            drawPluginMark (g, { 12.0f, 7.0f, 22.0f, 28.0f }, colours::text.withAlpha (0.82f), relief::on() ? relief::amount() : 0.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 8);
            auto top = r.removeFromTop (26);
            bypass.setBounds (top.removeFromRight (70));
            top.removeFromLeft (30);                     // the mark
            title.setBounds (top);
            r.removeFromTop (6);
            if (loadIR.isVisible())
            {
                auto row = r.removeFromTop (24);
                loadIR.setBounds (row.removeFromLeft (90));
                row.removeFromLeft (8);
                irName.setBounds (row);
                r.removeFromTop (6);
            }
            for (auto* row : rows) { row->setBounds (r.removeFromTop (24)); r.removeFromTop (4); }
            for (auto* row : stateRows) { row->setBounds (r.removeFromTop (24)); r.removeFromTop (4); }
        }

    private:
        struct Row : public juce::Component
        {
            Row (te::AutomatableParameter& p, juce::UndoManager& um) : param (&p), undo (um)
            {
                name.setText (p.getParameterName(), juce::dontSendNotification);
                name.setFont (font (12.0f));
                name.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (name);

                const auto range = p.getValueRange();
                slider.setSliderStyle (juce::Slider::LinearBar);
                slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                slider.setRange (range.getStart(), range.getEnd(), p.isDiscrete() ? 1.0 : 0.0);
                slider.setValue (p.getCurrentValue(), juce::dontSendNotification);
                if (auto d = p.getDefaultValue()) slider.setDoubleClickReturnValue (true, *d);
                slider.onDragStart = [this] { undo.beginNewTransaction ("Plug-in parameter"); };
                slider.onValueChange = [this] { if (param) param->setParameter ((float) slider.getValue(), juce::sendNotification); };
                addAndMakeVisible (slider);

                value.setFont (mono (11.5f));
                value.setJustificationType (juce::Justification::centredRight);
                value.setEditable (false, true, false);
                value.setColour (juce::Label::textColourId, colours::text);
                value.onTextChange = [this]
                {
                    if (param == nullptr) return;
                    undo.beginNewTransaction ("Plug-in parameter");
                    const auto r = param->getValueRange();
                    param->setParameter (juce::jlimit (r.getStart(), r.getEnd(), value.getText().getFloatValue()), juce::sendNotification);
                };
                addAndMakeVisible (value);
                refresh();
            }

            void refresh()
            {
                if (param == nullptr) return;
                if (! slider.isMouseButtonDown()) slider.setValue (param->getCurrentValue(), juce::dontSendNotification);
                if (! value.isBeingEdited()) value.setText (tonkori::numbers::tidy (param->getCurrentValueAsStringWithLabel()), juce::dontSendNotification);
            }

            void resized() override
            {
                auto r = getLocalBounds();
                name.setBounds (r.removeFromLeft (130));
                value.setBounds (r.removeFromRight (90));
                slider.setBounds (r.reduced (4, 3));
            }

            te::AutomatableParameter::Ptr param;
            juce::UndoManager& undo;
            juce::Label name, value;
            tonkori::ui::FineSlider slider;
        };

        /** A row for a setting kept as a property. */
        struct StateRow : public juce::Component
        {
            StateRow (te::Plugin& p, const StateControl& c) : plugin (&p), control (c)
            {
                name.setText (c.name, juce::dontSendNotification);
                name.setFont (font (12.0f));
                name.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (name);
                slider.setSliderStyle (juce::Slider::LinearBar);
                slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                slider.setRange (c.lo, c.hi, 0.0);
                slider.setSkewFactorFromMidPoint (c.middle);
                slider.setDoubleClickReturnValue (true, c.standard);
                slider.onDragStart = [this] { plugin->edit.getUndoManager().beginNewTransaction (control.name); };
                slider.onValueChange = [this] { write (slider.getValue()); };
                addAndMakeVisible (slider);
                value.setFont (mono (11.5f));
                value.setJustificationType (juce::Justification::centredRight);
                value.setEditable (false, true, false);
                value.setColour (juce::Label::textColourId, colours::text);
                value.onTextChange = [this]
                {
                    plugin->edit.getUndoManager().beginNewTransaction (control.name);
                    write (juce::jlimit (control.lo, control.hi, value.getText().getDoubleValue() / control.shown));
                };
                addAndMakeVisible (value);
                refresh();
            }
            double read() const { return (double) plugin->state.getProperty (control.id, control.standard); }
            void write (double v) { if (std::abs (v - read()) > 1.0e-9) plugin->state.setProperty (control.id, v, &plugin->edit.getUndoManager()); refresh(); }
            void refresh()
            {
                if (! slider.isMouseButtonDown()) slider.setValue (read(), juce::dontSendNotification);
                if (! value.isBeingEdited()) value.setText (control.text (read()), juce::dontSendNotification);
            }
            void resized() override
            {
                auto r = getLocalBounds();
                name.setBounds (r.removeFromLeft (130));
                value.setBounds (r.removeFromRight (90));
                slider.setBounds (r.reduced (4, 3));
            }
            te::Plugin::Ptr plugin;
            StateControl control;
            juce::Label name, value;
            tonkori::ui::FineSlider slider;
        };

        te::Plugin::Ptr plugin;
        juce::Label title, irName;
        juce::TextButton bypass, loadIR;
        juce::OwnedArray<Row> rows;
        juce::OwnedArray<StateRow> stateRows;
        std::shared_ptr<juce::FileChooser> chooser;

        void timerCallback() override
        {
            for (auto* r : rows) r->refresh();
            for (auto* r : stateRows) r->refresh();
            if (plugin) bypass.setToggleState (! plugin->isEnabled(), juce::dontSendNotification);
        }
    };

    /** Window content for a Tonkori processor: its editor, plus the key (sidechain) source bar
        for the ones that have a key input. Choosing a track also switches the processor's key
        to the key input; choosing none switches it back to the track itself. */
    class TonkoriProcessorEditor : public te::Plugin::EditorComponent, private juce::ComponentListener
    {
    public:
        explicit TonkoriProcessorEditor (te::ExternalPlugin& p) : plugin (&p)
        {
            if (auto* inst = p.getAudioPluginInstance())
            {
                juce::AudioProcessorEditor* created = nullptr;
                if (p.guarded ("opening its editor", [&] { created = inst->createEditorIfNeeded(); }))
                    editor.reset (created);
            }
            if (editor != nullptr)
            {
                addAndMakeVisible (*editor);
                editor->addComponentListener (this);
            }
            hasKey = p.canSidechain();
            if (hasKey)
            {
                keyLabel.setText ("Key input from", juce::dontSendNotification);
                keyLabel.setFont (font (12.0f));
                keyLabel.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (keyLabel);
                refreshSources();
                sources.onChange = [this]
                {
                    if (plugin == nullptr) return;
                    const auto name = sources.getText();
                    const auto before = plugin->getSidechainSourceID();
                    plugin->setSidechainSourceByName (sources.getSelectedItemIndex() <= 0 ? juce::String() : name);
                    // a key from a track this plug-in's own track already reaches (that records it, say) would be a loop
                    if (auto* owner = plugin->getOwnerTrack())
                        if (auto* key = te::findTrackForID (plugin->edit, plugin->getSidechainSourceID()))
                            if (key != owner && tonkori::routing::feeds (*owner, *key))
                            {
                                plugin->setSidechainSourceID (before);
                                refreshSources();
                                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Key input",
                                    key->getName() + " already hears " + owner->getName() + ", so " + owner->getName() + " would hear itself. Its key stays as it was.");
                                return;
                            }
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get()); ext != nullptr)
                    if (auto* fx = ext->getAudioPluginInstance())
                        for (auto* prm : fx->getParameters())
                            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() == "sc.src")
                                rp->setValueNotifyingHost (sources.getSelectedItemIndex() <= 0 ? 0.0f : 1.0f);
                };
                addAndMakeVisible (sources);
            }
            fit();
        }

        ~TonkoriProcessorEditor() override
        {
            if (editor != nullptr) editor->removeComponentListener (this);
            editor = nullptr;
        }

        bool allowWindowResizing() override { return false; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void abandonAfterCrash() override
        {
            if (editor != nullptr)
            {
                editor->removeComponentListener (this);
                editor->setVisible (false);
                removeChildComponent (editor.get());
                (void) editor.release();
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();
            if (hasKey)
            {
                auto bar = r.removeFromBottom (32).reduced (10, 4);
                keyLabel.setBounds (bar.removeFromLeft (110));
                sources.setBounds (bar.removeFromLeft (260));
            }
            if (editor != nullptr) editor->setTopLeftPosition (0, 0);
        }

        void mouseEnter (const juce::MouseEvent&) override { refreshSources(); }

    private:
        te::Plugin::Ptr plugin;
        std::unique_ptr<juce::AudioProcessorEditor> editor;
        juce::Label keyLabel;
        juce::ComboBox sources;
        bool hasKey = false;

        void refreshSources()
        {
            if (! hasKey || plugin == nullptr) return;
            auto names = plugin->getSidechainSourceNames (true);
            const auto current = plugin->getSidechainSourceName();
            sources.clear (juce::dontSendNotification);
            sources.addItemList (names, 1);
            int sel = 0;
            for (int i = 1; i < names.size(); ++i)
                if (current.isNotEmpty() && names[i].endsWith (". " + current)) sel = i;
            sources.setSelectedItemIndex (sel, juce::dontSendNotification);
        }

        void fit()
        {
            const int w = editor != nullptr ? editor->getWidth() : 400;
            const int h = (editor != nullptr ? editor->getHeight() : 100) + (hasKey ? 32 : 0);
            setSize (w, h);
        }

        void componentMovedOrResized (juce::Component&, bool, bool wasResized) override { if (wasResized) fit(); }
    };

    inline std::unique_ptr<te::Plugin::EditorComponent> createEditorFor (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
            if (auto* inst = ext->getAudioPluginInstance())
                if (inst->getPluginDescription().pluginFormatName == "Tonkori")
                    return std::make_unique<TonkoriProcessorEditor> (*ext);
        if (auto* ins = dynamic_cast<te::InsertPlugin*> (&p)) return std::make_unique<tonkori::hwinsert::Panel> (*ins);    // Build 52
        if (auto e = p.createEditor()) return e;
        if (dynamic_cast<te::ExternalPlugin*> (&p) != nullptr) return {};
        return std::make_unique<GenericPluginEditor> (p);
    }
}
