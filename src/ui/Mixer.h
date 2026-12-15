#pragma once

#include <JuceHeader.h>
#include "ViewState.h"

namespace tonkori::panlaw { class Keeper; }

namespace tonkori::ui
{
    class ChannelStrip;
    class DeskLayout;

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

        /** The desk's view options (Build 67), for Window > Mixer Layout: fold the tracks, the buses or the outputs band, wide
            strips, fold every strip's inserts or sends, RMS read with the +3 dB alignment (numbered as in DeskLayout). */
        bool deskOption (int option) const;
        void setDeskOption (int option, bool on);
        int deskOverSamples() const;
        void setDeskOverSamples (int n);
        /** The desk, for the robot (null while the Classic Console shows). */
        juce::Component* deskComponent() const;
        /** Lays the desk out at least this size, past the window's edge when the window is smaller: for the robot on a
            screen shorter than the desk (the build Mac's), whose steps check the full layout. {} lays it out in the window. */
        void setDeskLayoutAtLeast (juce::Point<int> size)   { deskAtLeast = size; resized(); }
        /** How tall the Classic Console's strips are with every knob shown, plus a scroll bar across: the height the mixer
            wants (it scrolls when shorter). 0 while the desk shows. */
        int consoleHeightNeeded() const;
        /** Lays out the view the settings ask for now, rather than on the next tick. */
        void rebuildNow() { rebuild(); }

    private:
        ViewState& vs;
        juce::Viewport viewport;
        juce::TextButton addBus;
        juce::Component strips;
        juce::OwnedArray<ChannelStrip> channelStrips;
        std::unique_ptr<ChannelStrip> master;
        juce::Array<te::AudioTrack*> shown;
        bool shownConsole = false;
        juce::Point<int> deskAtLeast;       // setDeskLayoutAtLeast: none
        float shownGrowth = 1.0f;          // the text size the desk was last drawn for (Build 67)
        int hiddenTicks = 0;
        int shownLongHeight = 0;           // the long strips' height, as last laid out
        int longestStrip() const;
        juce::Rectangle<int> badge;           // the console's badge, by the master
        std::unique_ptr<DeskLayout> deskView;     // the desk (Build 67), unless the Classic Console is on
        std::unique_ptr<tonkori::panlaw::Keeper> panLawKeeper;   // the session's pan law on tracks added later, in either view
        void paintBadge (juce::Graphics&);

        void timerCallback() override;
        void rebuild();
    };
}
