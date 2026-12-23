#pragma once

#include <JuceHeader.h>
#include <vector>

/*  Settings > Appearance: five groups of options in one column, however low the window. When they do not all fit at
    their own height, first the gaps between them close up, then every row gives a little. (The last group used to be
    drawn flat, with nothing left to click.) */
namespace tonkori::ui::fit
{
    struct Group { int count, rowHeight; };

    struct Rows
    {
        std::vector<int> rowHeight;                         // of each group's rows
        int title = 22, under = 4, between = 4, after = 14;
        int total = 0, least = 0;                           // the whole column, and its lowest row
    };

    inline constexpr int lowestRow = 18;

    inline Rows rows (const std::vector<Group>& groups, int height)
    {
        auto at = [&] (float gaps, float row)
        {
            Rows f;
            f.title   = juce::roundToInt (18.0f + 4.0f * gaps);
            f.under   = juce::jmax (1, juce::roundToInt (4.0f * gaps));
            f.between = juce::jmax (1, juce::roundToInt (4.0f * gaps));
            f.after   = juce::jmax (3, juce::roundToInt (14.0f * gaps));
            f.least = 1000;
            for (auto& g : groups)
            {
                const int h = juce::jmax (lowestRow, juce::roundToInt ((float) g.rowHeight * row));
                f.rowHeight.push_back (h);
                f.least = juce::jmin (f.least, h);
                f.total += f.title + f.under + g.count * (h + f.between) + f.after;
            }
            return f;
        };
        auto f = at (1.0f, 1.0f);
        for (int i = 1; f.total > height && i <= 10; ++i) f = at (1.0f - 0.08f * (float) i, 1.0f);
        for (int i = 1; f.total > height && f.least > lowestRow && i <= 60; ++i) f = at (0.2f, 1.0f - 0.01f * (float) i);
        return f;
    }
}
