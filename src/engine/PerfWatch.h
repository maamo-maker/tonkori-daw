#pragma once

#include <JuceHeader.h>
#include <deque>

/*  The performance display's measurements (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.1).

    Test first: this stub measures nothing; group 203 says what it must do. */

namespace tonkori::perf
{
    /** One column of the audio chart: the blocks of one short window (a poll of the display, about 33 ms). */
    struct AudioColumn { double meanLoad = 0, worstLoad = 0; juce::int64 blocks = 0; };

    class AudioHistory
    {
    public:
        explicit AudioHistory (int columnsKept = 300) : capacity (columnsKept) {}
        /** A window's blocks: how many ran, their mean and longest time in seconds, and a block's deadline in seconds. */
        void add (juce::int64, double, double, double) {}
        const std::deque<AudioColumn>& columns() const { return cols; }
        double meanLoad() const { return 0; }
        double worstLoad() const { return 0; }
        juce::int64 blocks() const { return 0; }
        void reset() {}
    private:
        int capacity;
        std::deque<AudioColumn> cols;
    };

    /** The display's refreshes, as the message thread delivers them: a late one is a stall of the drawing. */
    class FrameWatch
    {
    public:
        explicit FrameWatch (double nominalHz = 60.0, int intervalsKept = 600) : hz (nominalHz), keep (intervalsKept) {}
        void frame (double) {}
        int frames() const { return 0; }
        int late() const { return 0; }
        double worstStallMs() const { return 0; }
        double onTimeShare() const { return 0; }
        const std::deque<double>& intervals() const { return gaps; }
        void reset() {}
    private:
        double hz;
        int keep;
        std::deque<double> gaps;
    };
}
