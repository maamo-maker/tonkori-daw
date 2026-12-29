#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "ProgressJob.h"
#include "../model/TimePitch.h"

namespace te = tracktion;

/*  The offline Time and Pitch window (Pyramix ZTX Pro): new length as a percentage, a length in
    seconds or a tempo change; pitch in semitones and cents; formants; quality; time / frequency
    localisation. Process renders in the background, then the clip plays the result. */

namespace tonkori::ui
{
    class TimePitchDialog : public juce::Component
    {
    public:
        TimePitchDialog (te::AudioClipBase& c, std::function<void()> onDone) : clip (&c), done (std::move (onDone))
        {
            const auto cur = timepitch::currentSettings (c);
            baseLength = c.getPosition().getLength().inSeconds() / timepitch::currentStretch (c);

            auto label = [this] (juce::Label& l, const juce::String& t)
            {
                l.setText (t, juce::dontSendNotification);
                l.setFont (font (12.0f));
                l.setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (l);
            };
            label (lenL, "Length"); label (secL, "or seconds"); label (tempoL, "or tempo from / to");
            label (pitchL, "Pitch"); label (centsL, "cents"); label (qualL, "Quality"); label (locL, "Localisation");

            percent.setRange (25.0, 400.0, 0.01);
            percent.setSkewFactorFromMidPoint (100.0);
            percent.setTextValueSuffix (" %");
            percent.setValue (cur.stretch * 100.0, juce::dontSendNotification);
            percent.setDoubleClickReturnValue (true, 100.0);
            percent.onValueChange = [this] { syncFromPercent(); };
            addAndMakeVisible (percent);

            for (auto* t : { &seconds, &tempoFrom, &tempoTo })
            {
                t->setFont (mono (13.0f));
                t->setJustification (juce::Justification::centred);
                addAndMakeVisible (*t);
            }
            seconds.onReturnKey = seconds.onFocusLost = [this]
            {
                const double s = seconds.getText().getDoubleValue();
                if (s > 0) percent.setValue (100.0 * s / baseLength);
            };
            auto tempoChanged = [this]
            {
                const double a = tempoFrom.getText().getDoubleValue(), b = tempoTo.getText().getDoubleValue();
                if (a > 0 && b > 0) percent.setValue (100.0 * a / b);
            };
            tempoFrom.onReturnKey = tempoFrom.onFocusLost = tempoChanged;
            tempoTo.onReturnKey = tempoTo.onFocusLost = tempoChanged;
            const double bpm = c.edit.tempoSequence.getBpmAt (c.getPosition().getStart());
            tempoFrom.setText (juce::String (bpm, 2), false);
            tempoTo.setText (juce::String (bpm, 2), false);

            semis.setRange (-24, 24, 1);
            semis.setTextValueSuffix (" st");
            semis.setValue (std::trunc (cur.semitones), juce::dontSendNotification);
            semis.setDoubleClickReturnValue (true, 0.0);
            cents.setRange (-100, 100, 1);
            cents.setTextValueSuffix (" ct");
            cents.setValue (std::round ((cur.semitones - std::trunc (cur.semitones)) * 100.0), juce::dontSendNotification);
            cents.setDoubleClickReturnValue (true, 0.0);
            for (auto* s : { &percent, &semis, &cents })
            {
                s->setSliderStyle (juce::Slider::LinearHorizontal);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 22);
            }
            addAndMakeVisible (semis); addAndMakeVisible (cents);

            formants.setButtonText ("Keep formants (voices keep their character)");
            formants.setToggleState (cur.formants, juce::dontSendNotification);
            addAndMakeVisible (formants);

            quality.addItemList ({ "Good (fast)", "Better", "Best" }, 1);
            quality.setSelectedItemIndex (juce::jlimit (0, 2, cur.quality), juce::dontSendNotification);
            addAndMakeVisible (quality);

            loc.setRange (1, 5, 1);
            loc.setValue (juce::jlimit (1, 5, cur.localisation), juce::dontSendNotification);
            loc.setSliderStyle (juce::Slider::LinearHorizontal);
            loc.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 22);
            addAndMakeVisible (loc);
            label (locLeft, "time (attacks)");
            label (locRight, "frequency (tones)");
            locRight.setJustificationType (juce::Justification::centredRight);

            process.setButtonText ("Process");
            process.onClick = [this] { run(); };
            cancel.setButtonText ("Cancel");
            cancel.onClick = [this] { close(); };
            restoreBtn.setButtonText ("Restore original");
            restoreBtn.setEnabled (c.state.hasProperty (timepitch::sourceProp));
            restoreBtn.onClick = [this]
            {
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get())) timepitch::restore (*ac);
                if (done) done();
                close();
            };
            for (auto* b : { &process, &cancel, &restoreBtn }) addAndMakeVisible (*b);
            syncFromPercent();
            setSize (520, 330);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16, 12);
            auto row = [&] (int h) { auto x = r.removeFromTop (h); r.removeFromTop (8); return x; };
            auto a = row (26); lenL.setBounds (a.removeFromLeft (110)); percent.setBounds (a);
            auto b = row (26); secL.setBounds (b.removeFromLeft (110)); seconds.setBounds (b.removeFromLeft (110));
            b.removeFromLeft (16); tempoL.setBounds (b.removeFromLeft (120)); tempoFrom.setBounds (b.removeFromLeft (60)); b.removeFromLeft (6); tempoTo.setBounds (b.removeFromLeft (60));
            auto c = row (26); pitchL.setBounds (c.removeFromLeft (110)); semis.setBounds (c.removeFromLeft (190)); c.removeFromLeft (8); cents.setBounds (c);
            auto d = row (24); d.removeFromLeft (110); formants.setBounds (d);
            auto e = row (26); qualL.setBounds (e.removeFromLeft (110)); quality.setBounds (e.removeFromLeft (180));
            auto f = row (26); locL.setBounds (f.removeFromLeft (110)); loc.setBounds (f);
            auto f2 = row (16); f2.removeFromLeft (110); locLeft.setBounds (f2.removeFromLeft (f2.getWidth() / 2)); locRight.setBounds (f2.withTrimmedRight (48));
            auto buttons = r.removeFromBottom (28);
            process.setBounds (buttons.removeFromRight (100)); buttons.removeFromRight (8);
            cancel.setBounds (buttons.removeFromRight (90));
            restoreBtn.setBounds (buttons.removeFromLeft (130));
        }

    private:
        te::Selectable::WeakRef clip;              // (not held: the dialog may outlive its session)
        std::function<void()> done;
        double baseLength = 1.0;
        juce::Label lenL, secL, tempoL, pitchL, centsL, qualL, locL, locLeft, locRight;
        tonkori::ui::FineSlider percent, semis, cents, loc;
        juce::TextEditor seconds, tempoFrom, tempoTo;
        juce::ToggleButton formants;
        juce::ComboBox quality;
        juce::TextButton process, cancel, restoreBtn;

        void syncFromPercent()
        {
            seconds.setText (juce::String (baseLength * percent.getValue() / 100.0, 3), false);
        }

        void close()
        {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0);
        }

        void run()
        {
            auto* ac = dynamic_cast<te::AudioClipBase*> (clip.get());
            if (ac == nullptr) return;
            timepitch::Settings s;
            s.stretch = percent.getValue() / 100.0;
            s.semitones = semis.getValue() + cents.getValue() / 100.0;
            s.formants = formants.getToggleState();
            s.quality = quality.getSelectedItemIndex();
            s.localisation = (int) loc.getValue();
            const double previous = timepitch::currentStretch (*ac);

            struct Job : public tonkori::ProgressWindow
            {
                Job (timepitch::Plan p, juce::AudioFormatManager& f, te::Clip* c, double prev, std::function<void()> d)
                    : ProgressWindow ("Time and pitch...", true, true, -1), plan (std::move (p)), fm (f), clip (c), previous (prev), done (std::move (d)) {}
                void run() override
                {
                    result = timepitch::renderFile (plan, fm, [this] (double v) { setProgress (v); return ! threadShouldExit(); });
                }
                void threadComplete (bool cancelled) override
                {
                    const bool said = stoppedForMemory();
                    // cancelled or failed: the clip is as it was, and nothing of the new file stayed (StretchFile.h)
                    if (auto* a = dynamic_cast<te::AudioClipBase*> (clip.get()); a != nullptr && result && ! cancelled && ! said) timepitch::finish (*a, plan, previous);
                    if (! said && result.why.isNotEmpty())
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Time and pitch", result.why + " The clip is as it was.");
                    if (done) done();
                    delete this;
                }
                timepitch::Plan plan;
                juce::AudioFormatManager& fm;
                te::Selectable::WeakRef clip;          // (not held: a session closed while this renders takes its clips with it)
                double previous;
                std::function<void()> done;
                stretch::Result result;
            };
            auto pl = timepitch::plan (*ac, s);
            (new Job (pl, ac->edit.engine.getAudioFileFormatManager().readFormatManager, ac, previous, done))->launch();
            close();
        }
    };

    inline void showTimePitchDialog (te::AudioClipBase& clip, std::function<void()> done)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new TimePitchDialog (clip, std::move (done)));
        o.dialogTitle = "Time and Pitch: " + clip.getName();
        o.dialogBackgroundColour = colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;
        o.launchAsync();
    }
}
