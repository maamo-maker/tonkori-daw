#pragma once
// The two small panels of the Clip Launcher window: what a clip does once it has played (Follow Action), and the pads.

#include <JuceHeader.h>
#include "../music/FollowActions.h"
#include "../music/PadLauncher.h"
#include "Theme.h"

namespace tonkori::ui
{
    /** What a slot's clip does after it has played for a while. Every change is made at once and is one undo step, a drag too. */
    class FollowActionPanel : public juce::Component
    {
    public:
        FollowActionPanel (te::Clip& c) : clip (&c), now (launcher::follow::get (c))
        {
            title.setText (c.getName(), juce::dontSendNotification);
            for (auto* l : { &title, &after, &then, &orElse, &says }) { addAndMakeVisible (l); l->setFont (font (12.5f)); l->setColour (juce::Label::textColourId, colours::text); }
            says.setColour (juce::Label::textColourId, colours::textDim);
            says.setMinimumHorizontalScale (1.0f);
            says.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (number);
            number.setSliderStyle (juce::Slider::IncDecButtons);
            number.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 22);
            number.setRange (0.25, 256.0, 0.25);
            number.setNumDecimalPlacesToDisplay (2);
            number.textFromValueFunction = [] (double v) { return numbers::upTo (v, 2); };
            addAndMakeVisible (unit);
            unit.addItemList ({ "times round", "beats" }, 1);
            for (auto* b : { &first, &second })
            {
                addAndMakeVisible (b);
                b->addItem (b == &first ? "Nothing: go round" : "Nothing else", 1);
                b->addSeparator();
                for (int i = 0; i < (int) launcher::follow::choices().size(); ++i)
                {
                    const auto& ch = launcher::follow::choices()[(size_t) i];
                    if (ch.name == nullptr) b->addSeparator(); else b->addItem (ch.name, i + 2);
                }
                b->onChange = [this] { write(); };
            }
            addAndMakeVisible (chance);
            chance.setSliderStyle (juce::Slider::LinearHorizontal);
            chance.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
            chance.setRange (0.0, 100.0, 1.0);
            chance.setTooltip ("How often it is the second of the two");
            chance.textFromValueFunction = [] (double v) { return numbers::whole (v) + " %"; };
            show();
            number.onValueChange = [this] { write(); };
            unit.onChange = [this] { write(); };
            chance.onDragStart = [this] { begun = false; };
            chance.onValueChange = [this] { write(); };
            setSize (400, 190);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            title.setBounds (r.removeFromTop (22));
            auto row = r.removeFromTop (28).reduced (0, 2);
            after.setBounds (row.removeFromLeft (70)); number.setBounds (row.removeFromLeft (110)); row.removeFromLeft (8); unit.setBounds (row.removeFromLeft (120));
            row = r.removeFromTop (28).reduced (0, 2);
            then.setBounds (row.removeFromLeft (70)); first.setBounds (row);
            row = r.removeFromTop (28).reduced (0, 2);
            orElse.setBounds (row.removeFromLeft (70)); second.setBounds (row.removeFromLeft (190)); row.removeFromLeft (6); chance.setBounds (row);
            r.removeFromTop (6);
            says.setBounds (r);
        }

        /** As if they were chosen (the robot). */
        void choose (launcher::follow::What what, double times) { number.setValue (times, juce::sendNotificationSync); first.setSelectedId (idOf (what), juce::sendNotificationSync); }

    private:
        te::Clip::Ptr clip;
        launcher::follow::Follow now;
        bool showing = false, begun = false;
        juce::Label title, after { {}, "After" }, then { {}, "Then" }, orElse { {}, "Or" }, says;
        juce::Slider number, chance;
        juce::ComboBox unit, first, second;

        static int idOf (launcher::follow::What w)
        {
            const auto& c = launcher::follow::choices();
            for (int i = 0; i < (int) c.size(); ++i) if (c[(size_t) i].name != nullptr && c[(size_t) i].what == w) return i + 2;
            return 1;
        }

        void show()
        {
            const juce::ScopedValueSetter<bool> s (showing, true);
            number.setValue (now.after > 0.0 ? now.after : 1.0, juce::dontSendNotification);
            unit.setSelectedId (now.unit == launcher::follow::Follow::Unit::loops ? 1 : 2, juce::dontSendNotification);
            first.setSelectedId (now.actions.empty() ? 1 : idOf (now.actions[0].what), juce::dontSendNotification);
            second.setSelectedId (now.actions.size() < 2 ? 1 : idOf (now.actions[1].what), juce::dontSendNotification);
            const double total = now.actions.size() < 2 ? 0.0 : now.actions[0].chance + now.actions[1].chance;
            chance.setValue (total > 0.0 ? 100.0 * now.actions[1].chance / total : 50.0, juce::dontSendNotification);
            tell();
        }

        void tell()
        {
            const bool on = first.getSelectedId() > 1;
            for (auto* c : std::initializer_list<juce::Component*> { &number, &unit, &second }) c->setEnabled (on);
            chance.setEnabled (on && second.getSelectedId() > 1);
            says.setText (launcher::follow::describe (now) + ".\nClips that touch, with no empty slot between them, are a group.", juce::dontSendNotification);
        }

        void write()
        {
            if (showing || clip == nullptr) return;
            const auto& c = launcher::follow::choices();
            now.after = number.getValue();
            now.unit = unit.getSelectedId() == 2 ? launcher::follow::Follow::Unit::beats : launcher::follow::Follow::Unit::loops;
            now.actions.clear();
            const int a = first.getSelectedId() - 2, b = second.getSelectedId() - 2;
            if (a >= 0)
            {
                now.actions.push_back ({ c[(size_t) a].what, b >= 0 ? 1.0 - chance.getValue() / 100.0 : 1.0 });
                if (b >= 0) now.actions.push_back ({ c[(size_t) b].what, chance.getValue() / 100.0 });
            }
            auto& um = clip->edit.getUndoManager();
            if (! chance.isMouseButtonDown (true) || ! std::exchange (begun, true)) um.beginNewTransaction ("Follow Action");
            launcher::follow::set (*clip, now, &um);
            tell();
        }
    };

    /** The pads: which input, learnt by pressing them, with lights or without. */
    class PadsPanel : public juce::Component, private juce::Timer
    {
    public:
        PadsPanel (launcher::PadLauncher& l) : launcherPads (l)
        {
            addAndMakeVisible (on);
            on.onClick = [this] { launcherPads.pads.setOn (on.getToggleState()); show(); };
            for (auto* b : { &learn, &done }) addAndMakeVisible (b);
            learn.onClick = [this] { launcherPads.pads.learn(); show(); };
            done.onClick = [this] { launcherPads.pads.endLearning(); show(); };
            for (auto* x : { &says, &lightsLabel }) { addAndMakeVisible (x); x->setFont (font (12.5f)); x->setColour (juce::Label::textColourId, colours::text); }
            says.setJustificationType (juce::Justification::topLeft);
            says.setMinimumHorizontalScale (1.0f);
            addAndMakeVisible (lights);
            lights.addItemList ({ "Off", "Pads of many colours", "Pads of three colours" }, 1);
            lights.onChange = [this] { auto l2 = launcherPads.pads.getLayout(); l2.lights = (tonkori::pads::Lights) (lights.getSelectedId() - 1); launcherPads.pads.setLayout (l2); };
            setSize (330, 170);
            show();
            startTimerHz (10);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto row = r.removeFromTop (26);
            on.setBounds (row.removeFromLeft (190));
            row = r.removeFromBottom (26);
            lightsLabel.setBounds (row.removeFromLeft (54)); lights.setBounds (row.removeFromLeft (180));
            r.removeFromBottom (6);
            row = r.removeFromBottom (26);
            learn.setBounds (row.removeFromLeft (110)); row.removeFromLeft (6); done.setBounds (row.removeFromLeft (70));
            r.removeFromTop (4);
            says.setBounds (r);
        }

    private:
        launcher::PadLauncher& launcherPads;
        juce::ToggleButton on { "Pads launch the clips" };
        juce::TextButton learn { "Learn Pads" }, done { "Done" };
        juce::Label says, lightsLabel { {}, "Lights" };
        juce::ComboBox lights;

        void show()
        {
            auto& p = launcherPads.pads;
            const auto& l = p.getLayout();
            on.setToggleState (p.isOn(), juce::dontSendNotification);
            on.setEnabled (l.isSet());
            done.setEnabled (p.getStep() != tonkori::pads::LaunchPads::Step::none);
            lights.setSelectedId ((int) l.lights + 1, juce::dontSendNotification);
            juce::String s = p.problem.isNotEmpty() ? p.problem + "." : p.prompt();
            if (s.isEmpty())
                s = l.isSet() ? juce::String (l.columns) + " by " + juce::String (l.rows) + " pads on " + l.input + (l.scene.isSet() ? ", with scene buttons" : "") + (l.stopAll.isSet() ? " and Stop All" : "")
                                  + ". They play the clips, and nothing else, while this is on."
                              : juce::String ("Press Learn Pads, then three pads of your device: that is enough to know them all.");
            if (says.getText() != s) says.setText (s, juce::dontSendNotification);
        }
        void timerCallback() override { show(); }
    };
}
