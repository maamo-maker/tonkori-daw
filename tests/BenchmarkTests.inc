// Included by EngineSelfTest.cpp: group 204 (Branch 1, the smoothness pass), the one-click benchmark
// (src/engine/Benchmark.h; docs/AUDIT-SPEED.md, section 4.2). Written before it: the paragraph says every figure, the
// runs are kept (newest first, 20 at most), and the offline part makes, opens and renders the stress session.

#include "../src/engine/Benchmark.h"
#include "../src/ui/BenchmarkPanel.h"

namespace benchtest
{
    namespace bm = tonkori::bench;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // the paragraph
        bm::Result r;
        r.build = "Build 70 (test)"; r.machine = "a test machine"; r.device = "Test Card: 64 samples at 48.0 kHz"; r.when = "14 Dec 2026 21:00";
        r.channels = 128; r.makeSeconds = 3.2; r.openSeconds = 0.41; r.renderedSeconds = 30.0; r.renderSeconds = 2.8;
        r.played = true; r.playedSeconds = 20.0; r.meanLoad = 0.34; r.worstLoad = 0.88; r.deadlineMs = 1.333; r.windowsOver = 0; r.windows = 600; r.late = 0;
        r.refreshesHz = 60.0; r.onTime = 0.996; r.worstStallMs = 38.0;
        const auto p = bm::paragraph (r);
        std::cout << "        " << p.replace ("\n", "\n        ") << std::endl;
        bool all = true;
        for (auto* s : { "Build 70 (test)", "a test machine", "Test Card", "128-track", "3.2 s", "0.41 s", "30 s", "2.8 s", "10.7 times", "34 %", "88 %", "1.33 ms",
                         "late blocks 0", "60 refreshes", "99.6 %", "38 ms" })
            all = all && p.contains (s);
        check (all, "Benchmark: the paragraph names the build, the machine, the card and every figure (make, open, render and its speed, audio load, late blocks, drawing)");
        r.played = false;
        check (bm::paragraph (r).contains ("not played") && ! bm::paragraph (r).contains ("late blocks"), "Benchmark: without a sound card the paragraph says it was not played");

        // the runs are kept, newest first, 20 at most
        const auto f = dir.getChildFile ("benchmarks-test.json");
        f.deleteFile();
        for (int i = 1; i <= 25; ++i) bm::remember (f, "run " + juce::String (i) + "\nsecond line", 20);
        const auto h = bm::history (f);
        check (h.size() == 20 && h[0] == "run 25\nsecond line" && h[19] == "run 6\nsecond line",
               "Benchmark: runs are kept in a file, newest first, the last 20 (" + juce::String (h.size()) + " kept, the newest \"" + h[0].replace ("\n", " / ") + "\")");
        check (bm::historyFile().getFileName() == "Benchmarks.json", "Benchmark: kept in the app's own folder (" + bm::historyFile().getFullPathName() + ")");

        // the window: the renderer lets the message loop run while it works (its progress window), and the window's
        // timer must not start the offline part again inside itself. In the app it did: each run made another 128-track
        // session until memory ran out (the speed robot was killed there)
        {
            tonkori::ui::BenchmarkPanel panel (engine, {});
            int runs = 0, depth = 0, deepest = 0;
            panel.offline = [&] (std::unique_ptr<te::Edit>*)
            {
                ++runs;
                deepest = juce::jmax (deepest, ++depth);
                if (depth < 3) juce::MessageManager::getInstance()->runDispatchLoopUntil (400);   // as the render's window does
                --depth;
                return bm::Result();                                       // nothing made: the window stops
            };
            panel.startWith (1.0, 1.0, 1.0);
            for (int i = 0; i < 40 && panel.running(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            check (runs == 1 && deepest == 1 && ! panel.running(),
                   "Benchmark window: the offline part runs once, though the message loop runs while it renders ("
                   + juce::String (runs) + " runs, " + juce::String (deepest) + " inside each other)");
        }

        // the offline part, on one minute of the stress session
        tonkori::stress::Spec spec;
        spec.minutes = 1.0;
        spec.clipSeconds = 10.0;
        const auto folder = dir.getChildFile ("Benchmark Run");
        folder.deleteRecursively();
        const auto o = bm::runOffline (engine, folder, spec, 3.0);
        tonkori::speed::untilIdle();                           // what the sessions it opened and closed posted runs here, not in the next group
        std::cout << "        offline: made in " << o.makeSeconds << " s, opened in " << o.openSeconds << " s, " << o.renderedSeconds << " s rendered in " << o.renderSeconds << " s" << std::endl;
        check (o.channels == 128 && o.makeSeconds > 0.0 && o.openSeconds > 0.0 && o.renderedSeconds == 3.0 && o.renderSeconds > 0.0,
               "Benchmark: the offline part makes the 128-track session, opens it again and renders it, each timed");
        check (o.build.isNotEmpty() && o.machine.isNotEmpty() && o.when.isNotEmpty(), "Benchmark: a run names its build, its machine and when");
    }
}
