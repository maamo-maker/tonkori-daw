#pragma once

#include <JuceHeader.h>
#include "EngineProfile.h"
#include "ui/Theme.h"
#include "ui/Material.h"
#include "net/Gate.h"

namespace te = tracktion;

//==============================================================================
/** Bottom strip: timecode, bars|beats, tempo | device, rate, buffer, latency |
    engine profile, xruns, CPU. Polls at 30 Hz from the message thread. */
class StatusBar : public juce::Component,
                  private juce::Timer
{
public:
    explicit StatusBar (te::Engine& e) : engine (e)
    {
        for (auto* l : { &timeLabel, &deviceLabel, &cpuLabel })
        {
            l->setColour (juce::Label::textColourId, tonkori::ui::colours::text);
            l->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*l);
        }
        refreshFonts();
        cpuLabel.setJustificationType (juce::Justification::centredRight);
        unpluggedLabel.setText ("Unplugged", juce::dontSendNotification);
        unpluggedLabel.setComponentID ("status.unplugged");
        unpluggedLabel.setJustificationType (juce::Justification::centred);
        unpluggedLabel.setTooltip ("Nothing in Tonkori leaves this Mac (Settings > AI)");
        addChildComponent (unpluggedLabel);
        refreshFonts();
        startTimerHz (30);
    }

    /** After a text size change. */
    void refreshFonts()
    {
        for (auto* l : { &deviceLabel, &cpuLabel }) l->setFont (tonkori::ui::mono (12.0f));
        timeLabel.setFont (tonkori::ui::mono (15.5f, true));
        unpluggedLabel.setFont (tonkori::ui::fontMedium (11.5f));
        resized();
    }

    void setEdit (te::Edit* e) { edit = e; }

    /** Extra text after the transport state (timecode sync). */
    std::function<juce::String()> syncText;
    void setInsertMarkerSource (const te::TimePosition* m) { insertMarker = m; }

    /** Shows a short confirmation in place of the device line for ~3 s. */
    /** The last flashed message (the robot reads it). */
    const juce::String& lastMessage() const { return message; }

    void flashMessage (const juce::String& m)
    {
        message = m;
        messageUntil = juce::Time::getMillisecondCounter() + 3000;
    }

    void paint (juce::Graphics& g) override
    {
        namespace c = tonkori::ui::colours;
        tonkori::ui::material::fill (g, *this, getLocalBounds(), c::lightTheme ? c::panel.darker (0.06f) : c::bg.darker (0.15f), c::schemeName);
        if (tonkori::ui::relief::on())
        {
            // the plinth: its front edge catches the light
            tonkori::ui::relief::jointH (g, 0.0f, 0.0f, (float) getWidth());
            return;
        }
        g.setColour (c::lineStrong);
        g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 2);
        timeLabel.setBounds (r.removeFromLeft (400));
        cpuLabel.setBounds (r.removeFromRight (470));
        if (unpluggedLabel.isVisible()) unpluggedLabel.setBounds (r.removeFromRight (juce::roundToInt (juce::GlyphArrangement::getStringWidth (unpluggedLabel.getFont(), unpluggedLabel.getText())) + 18).reduced (0, 1));
        deviceLabel.setBounds (r);
    }

private:
    te::Engine& engine;
    te::Edit* edit = nullptr;
    const te::TimePosition* insertMarker = nullptr;
    juce::Label timeLabel, deviceLabel, cpuLabel, unpluggedLabel;
    juce::String message;
    juce::uint32 messageUntil = 0;

    static juce::String timecode (double seconds)
    {
        const auto ms = juce::roundToInt (seconds * 1000.0);
        const auto a  = std::abs (ms);
        return juce::String::formatted ("%s%02d:%02d:%02d.%03d", ms < 0 ? "-" : "",
                                        a / 3600000, (a / 60000) % 60, (a / 1000) % 60, a % 1000);
    }

    void timerCallback() override
    {
        auto& dm = engine.getDeviceManager();

        if (unpluggedLabel.isVisible() != tonkori::net::unplugged()) { unpluggedLabel.setVisible (tonkori::net::unplugged()); resized(); }
        if (unpluggedLabel.isVisible())
        {
            unpluggedLabel.setColour (juce::Label::textColourId, tonkori::ui::colours::text);
            unpluggedLabel.setColour (juce::Label::outlineColourId, tonkori::ui::colours::textFaint);
        }

        if (edit != nullptr)
        {
            auto& transport = edit->getTransport();
            const auto pos  = transport.isPlaying() || insertMarker == nullptr ? transport.getPosition() : *insertMarker;
            const auto bb   = edit->tempoSequence.toBarsAndBeats (pos);
            const auto bpm  = edit->tempoSequence.getBpmAt (pos);
            const auto beat = bb.getWholeBeats() + 1;
            const auto tick = juce::roundToInt (bb.getFractionalBeats().inBeats() * 960.0) % 960;

            juce::String state = transport.isRecording() ? "  REC" : (transport.isPlaying() ? "  PLAY" : "");
            if (syncText) state << syncText();
            timeLabel.setText (timecode (pos.inSeconds())
                                 + juce::String::formatted ("  %d|%d|%03d  ", bb.bars + 1, beat, tick)
                                 + juce::String (bpm, 2) + " bpm" + state,
                               juce::dontSendNotification);
        }

        auto* dev = dm.deviceManager.getCurrentAudioDevice();

        if (juce::Time::getMillisecondCounter() < messageUntil)
        {
            deviceLabel.setColour (juce::Label::textColourId, tonkori::ui::colours::play);
            deviceLabel.setText (message, juce::dontSendNotification);
        }
        else
        {
            deviceLabel.setColour (juce::Label::textColourId, tonkori::ui::colours::text);

            if (dev == nullptr)
            {
                deviceLabel.setText ("Audio engine off / no device", juce::dontSendNotification);
            }
            else
            {
                const auto sr = dev->getCurrentSampleRate();
                const auto lat = (double) (dev->getOutputLatencyInSamples() + dev->getCurrentBufferSizeSamples()) / sr;
                deviceLabel.setText (dev->getName() + "  " + juce::String (sr / 1000.0, 1) + " kHz  "
                                       + juce::String (dev->getCurrentBufferSizeSamples()) + " smp  out "
                                       + juce::String (lat * 1000.0, 1) + " ms",
                                     juce::dontSendNotification);
            }
        }

        const int xruns = dev != nullptr ? dev->getXRunCount() : 0;
        cpuLabel.setColour (juce::Label::textColourId, xruns > 0 ? tonkori::ui::colours::warn : tonkori::ui::colours::text);
        timeLabel.setColour (juce::Label::textColourId, tonkori::ui::colours::text);
        cpuLabel.setText (tonkori::EngineProfile::describe (engine)
                            + "  xruns " + juce::String (xruns)
                            + "  CPU " + juce::String (juce::roundToInt (dm.getCpuUsage() * 100.0f)) + "%",
                          juce::dontSendNotification);
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StatusBar)
};
