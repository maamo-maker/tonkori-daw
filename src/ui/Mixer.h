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
        /** How tall the Classic Console's strips are with every knob shown, plus a scroll bar across: the height the mixer
            wants (it scrolls when shorter). 0 while the desk shows. */
        int consoleHeightNeeded() const;
        /** Lays out the view the settings ask for now, rather than on the next tick. */
        void rebuildNow() { rebuild(); }
        /** For the robot: the desk's bands laid out as if the desk were this many points tall (0: as it is), the column
            scrolling in what the window shows. The robot's desk steps were written for a 1400 x 1040 window; the build
            Mac's screen is shorter, and a window cannot be taller than its screen (Build 70). A shorter room lets the
            robot fold bands for room on any screen. */
        void setDeskRoomForRobot (int pointsTall);
        /** The desk's bands as the settings have them: a band opened by hand while the window was short (its Fold
            button) is let go, and folds for room again where the window is short. */
        void deskBandsAsTheyCome();

    private:
        ViewState& vs;
        juce::Viewport viewport;
        juce::TextButton addBus;
        juce::Component strips;
        juce::OwnedArray<ChannelStrip> channelStrips;
        std::unique_ptr<ChannelStrip> master;
        juce::Array<te::AudioTrack*> shown;
        bool shownConsole = false;
        float shownGrowth = 1.0f;          // the text size the desk was last drawn for (Build 67)
        int hiddenTicks = 0;
        int shownLongHeight = 0;           // the long strips' height, as last laid out
        int longestStrip() const;
        juce::Rectangle<int> badge;           // the console's badge, by the master
        std::unique_ptr<DeskLayout> deskView;     // the desk (Build 67), unless the Classic Console is on
        static inline int deskRoomForRobot = 0;   // see setDeskRoomForRobot: for the process, so a mixer the app builds
                                                  // again (a colour scheme, the text size) keeps it (Build 70)
        std::unique_ptr<tonkori::panlaw::Keeper> panLawKeeper;   // the session's pan law on tracks added later, in either view
        void paintBadge (juce::Graphics&);

        void timerCallback() override;
        void rebuild();
    };
}
