// Included by EngineSelfTest.cpp: group 203 (Branch 1, the smoothness pass), the performance display's measurements
// (src/engine/PerfWatch.h; docs/AUDIT-SPEED.md, section 4.1). Written before them, against made-up windows and a
// made-up clock: the audio blocks' load against their deadline, and the drawing's frames and stalls.

#include "../src/engine/PerfWatch.h"

namespace perfwatchtest
{
    namespace pf = tonkori::perf;

    inline void tests()
    {
        // the audio: 64 samples at 48 kHz is a 1.333 ms deadline
        {
            const double deadline = 64.0 / 48000.0;
            pf::AudioHistory h (300);
            for (int i = 0; i < 3; ++i) h.add (25, 0.40e-3, 0.60e-3, deadline);
            h.add (25, 0.40e-3, 1.60e-3, deadline);                                       // one late block in the fourth window
            h.add (0, 0.0, 0.0, deadline);                                                // a window with no block (stopped) adds nothing
            check (h.columns().size() == 4 && std::abs (h.worstLoad() - 1.20) < 1.0e-9 && std::abs (h.meanLoad() - 0.30) < 1.0e-9 && h.blocks() == 100,
                   "Performance: the audio load is each window's mean and worst block against the deadline (mean 30 %, worst 120 %; an empty window adds nothing)");
            const auto c = h.columns().empty() ? pf::AudioColumn() : h.columns().back();
            check (std::abs (c.worstLoad - 1.20) < 1.0e-9 && std::abs (c.meanLoad - 0.30) < 1.0e-9 && c.blocks == 25, "Performance: each column keeps its window's mean and worst");
            for (int i = 0; i < 400; ++i) h.add (10, 0.1e-3, 0.2e-3, deadline);
            check (h.columns().size() == 300 && h.worstLoad() < 0.16, "Performance: the chart keeps its last 300 windows (10 s at 30 a second), and the worst is of what it keeps");
            h.reset();
            check (h.columns().empty() && h.blocks() == 0 && h.worstLoad() == 0.0, "Performance: reset clears the audio history");
        }

        // the drawing: refreshes at 60 Hz, then a 200 ms stall
        {
            pf::FrameWatch w (60.0, 600);
            double t = 1000.0;
            for (int i = 0; i < 61; ++i) { w.frame (t); t += 1000.0 / 60.0; }
            check (w.frames() == 60 && w.late() == 0 && w.onTimeShare() == 1.0, "Performance: 60 refreshes on time are 60 frames, none late");
            t += 200.0;
            w.frame (t);
            check (w.frames() == 61 && w.late() == 1 && std::abs (w.worstStallMs() - (200.0 + 1000.0 / 60.0 - 1000.0 / 60.0)) < 0.5,
                   "Performance: a refresh 200 ms late is one late frame and a stall of 200 ms (" + juce::String (w.worstStallMs(), 1) + ")");
            check (std::abs (w.onTimeShare() - 60.0 / 61.0) < 1.0e-9, "Performance: the share of frames on time");
            w.frame (t + 1000.0 / 60.0 * 1.4);
            check (w.late() == 1, "Performance: a frame up to half a frame late is on time (a display's timing wobbles)");
            for (int i = 0; i < 700; ++i) { t += 1000.0 / 60.0; w.frame (t + 30.0); }
            check (w.intervals().size() == 600, "Performance: the drawing chart keeps its last 600 frames (10 s at 60 a second)");
            w.reset();
            check (w.frames() == 0 && w.late() == 0 && w.intervals().empty(), "Performance: reset clears the drawing history");
        }
    }
}
