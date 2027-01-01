#pragma once

#if __has_include(<JuceHeader.h>)
 #include <JuceHeader.h>
#else
 #include <juce_gui_basics/juce_gui_basics.h>
#endif
#include "engine/PerfWatch.h"
#include <thread>
#if JUCE_MAC
 #include <malloc/malloc.h>
#elif JUCE_LINUX
 #include <malloc.h>
#endif

/*  Keeps a long job from taking the Mac's memory (28 Dec 2026: Separate Stems on a long clip reached 129 GB on a 32 GB
    Mac, and the system restarted). While a job runs behind its progress window, a thread of its own reads what the app
    holds ten times a second; past a safe share the job is told to stop, as Cancel tells it, and the reason is said. */
namespace tonkori::memory
{
    /** What this Mac has. The self-tests give another. */
    inline std::function<juce::int64()>& total()
    {
        static std::function<juce::int64()> f = [] { return (juce::int64) juce::SystemStats::getMemorySizeInMegabytes() * 1024 * 1024; };
        return f;
    }

    /** What the app holds now. A self-test that asks what a job does at a limit says it itself: what is really held falls in its
        own time as the system takes back what was freed, and a check that waits for that fails on a busy day. */
    inline std::function<juce::int64()>& held()
    {
        static std::function<juce::int64()> f = [] { return (juce::int64) perf::memoryBytes(); };
        return f;
    }

    /** The most the app may hold while a job runs: 65 % of the Mac's memory, or three quarters of it where that is 12 GB or
        less (a small Mac's system takes a larger part, but not that much more); for a session that already holds much, a
        quarter of the Mac's memory more than it did when the job began. Never past 85 %, where the system itself runs short,
        unless the session is there already: then a twentieth more, so that small jobs still run. */
    inline juce::int64 limitFor (juce::int64 all, juce::int64 atStart)
    {
        const auto usual = juce::jmax (all / 100 * 65, juce::jmin (all / 100 * 75, (juce::int64) 12 * 1024 * 1024 * 1024));
        const auto share = juce::jmin (all / 100 * 85, juce::jmax (usual, atStart + all / 4));
        return juce::jmax (share, atStart + all / 20);
    }

    /** Asks the allocator to give the system back what it keeps of memory that was freed: after a large job that can be most of
        a gigabyte, which would count against the next one. */
    inline void handBack()
    {
       #if JUCE_MAC
        malloc_zone_pressure_relief (nullptr, 0);
       #elif JUCE_LINUX
        malloc_trim (0);
       #endif
    }

    /** "17 GB", "2.4 GB", "350 MB". */
    inline juce::String amount (juce::int64 bytes)
    {
        const double m = (double) bytes / (1024.0 * 1024.0), g = m / 1024.0;
        if (g < 0.95) return juce::String (m < 95.0 ? juce::roundToInt (m) : juce::roundToInt (m / 10.0) * 10) + " MB";
        return (g < 9.95 ? juce::String (g, 1) : juce::String (juce::roundToInt (g))) + " GB";
    }

    /** Watches while it lives; `stop` is called from its own thread when the app passes the limit, and again until the job
        has ended. */
    class Guard
    {
    public:
        explicit Guard (std::function<void()> stop)
            : all (total()()), limit (all > 0 ? limitFor (all, held()()) : 0),
              watcher ([this, stop = std::move (stop)]
              {
                  std::unique_lock<std::mutex> l (lock);
                  while (! leaving)
                  {
                      const auto now = held()();
                      if (limit > 0 && now > limit) reached = juce::jmax (reached, now);
                      if (reached > 0) stop();
                      wake.wait_for (l, std::chrono::milliseconds (100), [this] { return leaving; });
                  }
              }) {}

        ~Guard() { finish(); }

        /** Ends the watch. What the app held when the job was stopped, or 0. */
        juce::int64 finish()
        {
            { const std::lock_guard<std::mutex> l (lock); leaving = true; }
            wake.notify_all();
            if (watcher.joinable()) watcher.join();
            return reached;
        }

        juce::String words (const juce::String& job) const
        {
            return "\"" + job.trimCharactersAtEnd (". ") + "\" was stopped: Tonkori was holding " + amount (reached) + " of this Mac's " + amount (all)
                 + " of memory, and past " + amount (limit) + " the whole Mac slows down or restarts.\n\nThe session is as it was. A shorter clip or range, or fewer tracks at once, needs less.";
        }

    private:
        const juce::int64 all, limit;
        juce::int64 reached = 0;
        bool leaving = false;
        std::mutex lock;
        std::condition_variable wake;
        std::thread watcher;
    };

    /** How the reason reaches the person: a message box. The self-tests and the robot listen instead. */
    inline std::function<void (const juce::String&)>& say()
    {
        static std::function<void (const juce::String&)> f = [] (const juce::String& why)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Stopped before the memory ran out", why);
        };
        return f;
    }
}
