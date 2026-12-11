#pragma once

#include <JuceHeader.h>
#include "Theme.h"

namespace te = tracktion;

/*  Hardware insert (Build 52): an outboard unit in a track's chain. The track's signal goes out of a pair of hardware
    outputs at this point of the chain, and what comes back on a pair of inputs carries on down the chain. The round
    trip (the driver's reported output and input latency, plus the extra delay set here for the converters and the unit)
    is reported to delay compensation, so the track stays in time with the others. It is the engine's Insert, with a
    panel of its own. Physical routing stays with TotalMix FX. */

namespace tonkori::hwinsert
{
    /** The extra round-trip delay in ms for a measured loopback, given what the driver reports (both in samples). */
    inline double extraMsFor (int measuredSamples, int reportedSamples, double sampleRate)
    {
        return sampleRate > 0 ? 1000.0 * (measuredSamples - reportedSamples) / sampleRate : 0.0;
    }

    /** What the insert reports to delay compensation, in samples: the driver's output and input latency (for the sides
        that are audio devices) plus the extra delay, never negative. */
    inline int reportedSamples (double extraMs, int outputLatency, int inputLatency, bool sendIsAudio, bool returnIsAudio, double sampleRate)
    {
        const int extra = (int) std::floor (extraMs / 1000.0 * sampleRate);
        return std::max (0, extra + (sendIsAudio ? outputLatency : 0) + (returnIsAudio ? inputLatency : 0));
    }

    inline juce::String describe (te::InsertPlugin& p)
    {
        const auto out = p.outputDevice.get(), in = p.inputDevice.get();
        if (out.isEmpty() && in.isEmpty()) return "Hardware insert: choose its send and return";
        return "Hardware insert: out " + (out.isEmpty() ? juce::String ("-") : out) + ", back " + (in.isEmpty() ? juce::String ("-") : in);
    }

    class Panel : public te::Plugin::EditorComponent, private juce::Timer
    {
    public:
        explicit Panel (te::InsertPlugin& p) : plugin (p)
        {
            setComponentID ("hardware.insert");
            auto label = [this] (juce::Label& l, const juce::String& t)
            {
                l.setText (t, juce::dontSendNotification);
                l.setColour (juce::Label::textColourId, tonkori::ui::colours::textDim);
                addAndMakeVisible (l);
            };
            label (sendL, "Send (to the unit)");
            label (returnL, "Return (from the unit)");
            label (delayL, "Extra round-trip delay (ms)");
            fill (send, false);
            fill (ret, true);
            send.onChange = [this] { set (plugin.outputDevice, send); };
            ret.onChange = [this] { set (plugin.inputDevice, ret); };
            addAndMakeVisible (send);
            addAndMakeVisible (ret);
            delay.setInputRestrictions (9, "-0123456789.");
            delay.setText (juce::String (plugin.manualAdjustMs.get(), 3), false);
            delay.onReturnKey = delay.onFocusLost = [this]
            {
                auto& um = plugin.edit.getUndoManager();
                um.beginNewTransaction ("Hardware insert delay");
                plugin.manualAdjustMs = juce::jlimit (-100.0, 2000.0, delay.getText().getDoubleValue());
                plugin.edit.restartPlayback();
            };
            addAndMakeVisible (delay);
            note.setFont (tonkori::ui::font (11.5f));
            note.setColour (juce::Label::textColourId, tonkori::ui::colours::textFaint);
            note.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (note);
            info.setFont (tonkori::ui::mono (12.0f));
            info.setColour (juce::Label::textColourId, tonkori::ui::colours::text);
            addAndMakeVisible (info);
            note.setText ("The track goes out of the send here and carries on with what comes back on the return. The round trip is compensated: "
                          "the driver's latency, plus the extra delay (the difference Settings > Latency & sync measures through the same path).",
                          juce::dontSendNotification);
            timerCallback();
            startTimerHz (4);
            setSize (420, 230);
        }

        bool allowWindowResizing() override { return false; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override { return nullptr; }

        void paint (juce::Graphics& g) override { g.fillAll (tonkori::ui::colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto row = [&r] (juce::Label& l, juce::Component& c)
            {
                auto line = r.removeFromTop (26);
                l.setBounds (line.removeFromLeft (190));
                c.setBounds (line);
                r.removeFromTop (6);
            };
            row (sendL, send);
            row (returnL, ret);
            row (delayL, delay);
            info.setBounds (r.removeFromTop (22));
            r.removeFromTop (4);
            note.setBounds (r);
        }

    private:
        te::InsertPlugin& plugin;
        juce::Label sendL, returnL, delayL, note, info;
        juce::ComboBox send, ret;
        juce::TextEditor delay;

        void fill (juce::ComboBox& box, bool forInput)
        {
            juce::StringArray devices, aliases;
            juce::BigInteger audio, midi;
            te::InsertPlugin::getPossibleDeviceNames (plugin.engine, devices, aliases, audio, midi, forInput);
            box.clear (juce::dontSendNotification);
            box.addItem ("None", 1);
            int id = 2;
            const auto now = forInput ? plugin.inputDevice.get() : plugin.outputDevice.get();
            box.setSelectedId (1, juce::dontSendNotification);
            for (int i = 0; i < devices.size(); ++i)
            {
                if (! audio[i]) continue;                       // an audio unit: MIDI devices are not offered
                box.addItem (devices[i], id);
                if (devices[i] == now) box.setSelectedId (id, juce::dontSendNotification);
                ++id;
            }
        }

        void set (juce::CachedValue<juce::String>& value, juce::ComboBox& box)
        {
            auto& um = plugin.edit.getUndoManager();
            um.beginNewTransaction ("Hardware insert routing");
            value = box.getSelectedId() <= 1 ? juce::String() : box.getText();
            plugin.edit.restartPlayback();
        }

        void timerCallback() override
        {
            const double rate = plugin.engine.getDeviceManager().getSampleRate();
            const int n = plugin.getLatencyNumSamples();
            info.setText ("Compensated: " + juce::String (n) + " samples (" + juce::String (rate > 0 ? 1000.0 * n / rate : 0.0, 2) + " ms)", juce::dontSendNotification);
        }
    };
}
