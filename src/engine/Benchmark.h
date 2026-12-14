#pragma once

#include <JuceHeader.h>
#include "StressSession.h"

/*  The one-click benchmark (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.2).

    Test first: this stub does nothing; group 204 says what it must do. */

namespace tonkori::bench
{
    struct Result
    {
        juce::String build, machine, device, when;
        double makeSeconds = 0, openSeconds = 0, renderedSeconds = 0, renderSeconds = 0;
        bool played = false;
        double playedSeconds = 0, meanLoad = 0, worstLoad = 0, deadlineMs = 0;
        int windowsOver = 0, windows = 0, late = 0;
        double refreshesHz = 0, onTime = 0, worstStallMs = 0;
        int channels = 0;
    };

    inline juce::String paragraph (const Result&) { return {}; }
    inline juce::File historyFile() { return {}; }
    inline void remember (const juce::File&, const juce::String&, int = 20) {}
    inline juce::StringArray history (const juce::File&) { return {}; }

    /** Makes the stress session in `folder`, opens it again and renders `renderSeconds` of it: the offline part. */
    inline Result runOffline (te::Engine&, const juce::File&, const tonkori::stress::Spec& = {}, double = 30.0) { return {}; }
}
