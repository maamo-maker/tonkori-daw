#pragma once

#include <JuceHeader.h>
#include "ViewState.h"

namespace tonkori::ui
{
    class ChannelStrip;

    /** For the robot: a console module (found by its component ID, console.eq or console.dyn) given another processor
        of the roster, or switched in or out. */
    bool chooseForModule (juce::Component& module, const juce::String& processorId);
    void toggleModule (juce::Component& module);

    /** Bottom mixer: a strip per audio track (inserts, pan, fader, meter, M/S/R) and the master. */
    class Mixer : public juce::Component, private juce::Timer
    {
    public:
        explicit Mixer (ViewState&);
        ~Mixer() override;

        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        ViewState& vs;
        juce::Viewport viewport;
        juce::TextButton addBus;
        juce::Component strips;
        juce::OwnedArray<ChannelStrip> channelStrips;
        std::unique_ptr<ChannelStrip> master;
        juce::Array<te::AudioTrack*> shown;
        bool shownConsole = false;
        int hiddenTicks = 0;
        juce::Rectangle<int> badge;           // the console's badge, by the master
        void paintBadge (juce::Graphics&);

        void timerCallback() override;
        void rebuild();
    };
}
