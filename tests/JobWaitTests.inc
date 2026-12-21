// Self-test group 167: what must wait for a job behind its progress window does (chaos run 251: a session opened while
// Export Stems rendered freed the tracks the export was rendering). The File menu robot opens a session during an
// export; this group checks the count it relies on (ui/ProgressJob.h).

namespace jobwaittest
{
    inline void tests()
    {
        const auto before = tonkori::afterJobs();
        int after = 0;
        tonkori::afterJobs() = [&after] { ++after; };

        const bool idle = ! tonkori::jobRunning();
        bool inside = false, nested = false, stillInside = false;
        {
            tonkori::JobScope a;
            inside = tonkori::jobRunning();
            {
                tonkori::JobScope b;
                nested = tonkori::jobDepth() == 2;
            }
            stillInside = tonkori::jobRunning() && after == 0;
        }
        check (idle && inside && nested && stillInside && after == 1 && ! tonkori::jobRunning(),
               "Jobs behind a progress window are counted: running inside one, two when nested, and what waits runs once, when the last ends ("
               + juce::String (after) + " time)");

        // a ThreadWithProgressWindow job run the app's way: its own thread sees a job running
        struct Probe : public juce::ThreadWithProgressWindow
        {
            Probe() : ThreadWithProgressWindow ("Probe", false, false) {}
            void run() override { seen = tonkori::jobRunning(); }
            std::atomic<bool> seen { false };
        };
        Probe probe;
        after = 0;
        const bool finished = tonkori::runCancellable (probe);
        check (finished && probe.seen && after == 1 && ! tonkori::jobRunning(),
               "A job run with its progress window counts as running while it runs, and what waits runs once after it");

        tonkori::afterJobs() = before;
    }
}
