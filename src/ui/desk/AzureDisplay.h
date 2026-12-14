#pragma once

#include "DeskLook.h"

// The backlit display (Build 67). Stub.
namespace tonkori::ui::desk
{
    namespace azure
    {
        inline juce::Colour ink() { return {}; }
        inline juce::Colour panel() { return {}; }
        inline juce::Colour signalInk() { return {}; }
        inline juce::Colour signalPanel() { return {}; }
        inline juce::Colour reversedInk() { return {}; }
        inline bool belongs (juce::Colour, bool) { return false; }
    }

    class AzureDisplay : public juce::Component
    {
    public:
        struct Run { juce::String text; bool warning = false; };
        struct Line { std::vector<Run> runs; bool large = false; };
        explicit AzureDisplay (const juce::String& title) { setTitle (title); }
        void setLines (std::vector<Line>) {}
        static juce::Rectangle<int> panelBounds (juce::Rectangle<int> r) { return r; }
        juce::Rectangle<int> runBounds (int, int) const { return {}; }
    };

    inline void markRegion (juce::Component&, const juce::String&) {}
    inline void markStrip (juce::Component&) {}
    inline bool isDisplay (const juce::Component&) { return false; }
    inline bool isControl (const juce::Component&) { return true; }
    inline juce::StringArray displayRuleProblems (juce::Component&) { return {}; }
}
