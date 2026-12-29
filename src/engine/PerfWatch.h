#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_gui_basics/juce_gui_basics.h>
#endif
#include <algorithm>
#include <deque>
#include <vector>

/*  The performance display's measurements (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.1).

    - The audio: every poll of the display (about 30 a second) reads the engine's own timing of the audio callbacks
      since the last poll (te::DeviceManager::getCPUStatistics, then restCPUStatistics): how many blocks ran, their
      mean and their longest time. Against a block's deadline (its samples at the rate) that is a column of the chart.
    - The drawing: every display refresh the message thread delivers is timed. A refresh more than half a frame late
      means the message thread was busy: a stall, as long as the interval less one frame. */

namespace tonkori::perf
{
    /** One column of the audio chart: the blocks of one short window (a poll of the display, about 33 ms). */
    struct AudioColumn { double meanLoad = 0, worstLoad = 0; juce::int64 blocks = 0; };

    class AudioHistory
    {
    public:
        explicit AudioHistory (int columnsKept = 300) : capacity (juce::jmax (1, columnsKept)) {}

        /** A window's blocks: how many ran, their mean and longest time in seconds, and a block's deadline in seconds. */
        void add (juce::int64 blocks, double meanSeconds, double maxSeconds, double deadlineSeconds)
        {
            if (blocks <= 0 || deadlineSeconds <= 0.0) return;
            cols.push_back ({ meanSeconds / deadlineSeconds, maxSeconds / deadlineSeconds, blocks });
            while ((int) cols.size() > capacity) cols.pop_front();
        }

        const std::deque<AudioColumn>& columns() const { return cols; }

        /** The mean load over what is kept, weighted by blocks. */
        double meanLoad() const
        {
            double sum = 0; juce::int64 n = 0;
            for (auto& c : cols) { sum += c.meanLoad * (double) c.blocks; n += c.blocks; }
            return n > 0 ? sum / (double) n : 0.0;
        }
        double worstLoad() const
        {
            double w = 0;
            for (auto& c : cols) w = std::max (w, c.worstLoad);
            return w;
        }
        juce::int64 blocks() const
        {
            juce::int64 n = 0;
            for (auto& c : cols) n += c.blocks;
            return n;
        }
        void reset() { cols.clear(); }

    private:
        int capacity;
        std::deque<AudioColumn> cols;
    };

    /** The display's refreshes, as the message thread delivers them: a late one is a stall of the drawing. */
    class FrameWatch
    {
    public:
        explicit FrameWatch (double nominalHz = 60.0, int intervalsKept = 600) : hz (juce::jmax (1.0, nominalHz)), keep (juce::jmax (1, intervalsKept)) {}

        /** A refresh arrived at this time (ms). */
        void frame (double nowMs)
        {
            if (last >= 0.0)
            {
                const double gap = nowMs - last, frameMs = 1000.0 / hz;
                gaps.push_back (gap);
                while ((int) gaps.size() > keep) gaps.pop_front();
                ++count;
                if (gap > frameMs * 1.5) { ++lateCount; worst = std::max (worst, gap - frameMs); }
            }
            last = nowMs;
        }

        int frames() const { return count; }
        int late() const { return lateCount; }
        double worstStallMs() const { return worst; }
        double onTimeShare() const { return count > 0 ? (double) (count - lateCount) / (double) count : 0.0; }
        double nominalHz() const { return hz; }
        /** The display's own rate, once it is known (a Mac's display can run at 60 or 120). */
        void setNominalHz (double h) { hz = juce::jlimit (24.0, 240.0, h); }

        /** The median interval of the last `n` refreshes, in ms (0 with too few). */
        double medianIntervalMs (int n = 120) const
        {
            if ((int) gaps.size() < juce::jmin (n, 30)) return 0.0;
            std::vector<double> v (gaps.end() - juce::jmin ((int) gaps.size(), n), gaps.end());
            std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
            return v[v.size() / 2];
        }
        const std::deque<double>& intervals() const { return gaps; }
        void reset() { gaps.clear(); count = lateCount = 0; worst = 0; last = -1.0; }

    private:
        double hz;
        int keep;
        std::deque<double> gaps;
        int count = 0, lateCount = 0;
        double worst = 0, last = -1.0;
    };
}

#if JUCE_MAC
 #include <mach/mach.h>
#else
 #include <unistd.h>
#endif

namespace tonkori::perf
{
    /** The app's memory now, in bytes (the Mac's own footprint figure, or the resident pages elsewhere). */
    inline size_t memoryBytes()
    {
       #if JUCE_MAC
        task_vm_info_data_t info {};
        mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
        if (task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count) == KERN_SUCCESS) return (size_t) info.phys_footprint;
        return 0;
       #else
        // (pages of files are the system's to take back: a Mac's figure leaves them out too)
        long pages = 0, resident = 0, ofFiles = 0;
        if (auto* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld %ld", &pages, &resident, &ofFiles) != 3) resident = ofFiles = 0; std::fclose (f); }
        return (size_t) (resident - ofFiles) * (size_t) sysconf (_SC_PAGESIZE);
       #endif
    }
}
