#pragma once

#include <JuceHeader.h>

/*  A wheel or a trackpad moving a view (editing feel, 7). A trackpad gives its distance in pixels (JUCE: 512ths), and the
    view goes that far, as everywhere else on the system; a wheel with notches goes a set distance for each. What is less than
    a whole pixel (or row) waits for the next step: cut off, a slow scroll never moved at all. */

namespace tonkori::ui
{
    inline double wheelPixels (float delta, const juce::MouseWheelDetails& w, double perNotch) { return delta * (w.isSmooth ? 512.0 : perNotch); }

    struct WheelSteps
    {
        int take (double by)
        {
            if (by * rest < 0.0) rest = 0.0;             // turned back
            rest += by;
            const int whole = (int) rest;
            rest -= whole;
            return whole;
        }
        double rest = 0.0;
    };
}
