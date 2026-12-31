#pragma once

#include <JuceHeader.h>
#include "ViewState.h"
#include "Motion.h"

namespace tonkori::ui
{
    class Ruler;
    class TrackHeaderList;
    class ArrangeCanvas;

    /** The Edit window's arrangement: ruler, track headers, clip canvas and scrollbars.
        Everything is editable while playing or recording. */
    class ArrangeView : public juce::Component,
                        public juce::FileDragAndDropTarget,
                        private juce::ChangeListener,
                        private juce::ValueTree::Listener,
                        private juce::AsyncUpdater,
                        private juce::Timer,
                        private juce::ScrollBar::Listener
    {
    public:
        explicit ArrangeView (ViewState&);
        ~ArrangeView() override;

        void resized() override;
        void paint (juce::Graphics&) override;

        /** Fired on double-click/Cmd+F over a fade, or from the clip menu. */
        std::function<void (te::AudioClipBase&, bool isFadeIn, juce::Rectangle<int> screenArea)> onOpenFadeEditor;
        /** Spot mode: ask for an exact clip start. */
        std::function<void (te::Clip&)> onSpotClip;

        /** Files dragged in from Finder: dropped at the pointer's time and track. */
        std::function<void (const juce::StringArray&, te::TimePosition, te::AudioTrack*)> onFilesDropped;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray&, int x, int y) override;

        void fitToSession();
        /** The view moved, if it must, so that a track (a time) chosen with a key can be seen. */
        void showTrack (te::Track&);
        void showTime (te::TimePosition);
        juce::Rectangle<int> getScreenBoundsOfClip (te::Clip&) const;
        /** For tests: what shows by the pointer while something is dragged ("" when nothing does), and where the lit line is. */
        juce::String dragLabel() const;
        std::optional<te::TimePosition> dragLine() const;
        int timesDrawn() const;
        /** The lanes of the clips' layers: the stretch that is chosen in one, and what is done to it (LayerLanes.h). */
        class LayerLanes& layerLanes();
        /** Where a layer of a clip lies on the canvas; empty when it is not shown. */
        juce::Rectangle<int> boundsOfLayer (te::AudioClipBase&, int layer) const;
        std::optional<juce::Point<int>> getScreenPointOfAutomation (te::AutomatableParameter&, te::TimePosition, float value) const;
        std::optional<juce::Point<int>> getScreenPointOfClipEnvelope (te::Clip&, te::TimePosition, float value) const;

        static constexpr int headerWidth = 226;                          // measure::header (blue ladder)
        static constexpr int rulerBaseHeight = 53, tempoStripHeight = 33, cdStripHeight = 27;   // Modulor ladders (see Theme.h measure)
        /** The CD strip asks for the CD / DDP window (a track index, or -1). */
        std::function<void (int track)> onOpenCdWindow;
        int rulerHeight() const;

    private:
        ViewState& vs;
        std::unique_ptr<Ruler> ruler;
        std::unique_ptr<TrackHeaderList> headers;
        std::unique_ptr<ArrangeCanvas> canvas;
        juce::ScrollBar hScroll { false }, vScroll { true };
        juce::Label cornerLabel;
        int idleTicks = 0;
        // Build 63: the playhead moves on the display's own refresh, gliding between the transport's reports; only the
        // strips it leaves and enters are redrawn each frame
        motion::Glide playGlide;
        std::unique_ptr<juce::VBlankAttachment> vblank;
        float lastPlayX = -1.0f;
        double lastFrame = 0.0;
        bool wasPlaying = false;
        void playheadFrame (double now);

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override        { triggerAsyncUpdate(); }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { triggerAsyncUpdate(); }
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
        void valueTreeChildOrderChanged (juce::ValueTree&, int, int) override         { triggerAsyncUpdate(); }
        void handleAsyncUpdate() override;
        void timerCallback() override;
        void scrollBarMoved (juce::ScrollBar*, double) override;
        void updateScrollBars();

        friend class ArrangeCanvas;
        friend class TrackHeaderList;
        friend class Ruler;
    };
}
