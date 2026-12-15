#pragma once

#include <JuceHeader.h>

namespace tonkori
{
    /** True when the last progress window (any job: render, export, import, conversion) ended
        with Cancel or Esc. Set by every progress window on the message thread; a caller reads it
        right after its job to tell "cancelled" from "failed". */
    inline bool& progressCancelledFlag() { static bool cancelled = false; return cancelled; }
    inline bool progressWasCancelled() { return progressCancelledFlag(); }

    /** True once the app has been asked to quit and the quit is on its way (JUCE's quit message has been sent). */
    inline bool appIsQuitting()
    {
        auto* mm = juce::MessageManager::getInstanceWithoutCreating();
        return mm != nullptr && mm->hasStopMessageBeenSent();
    }

    /** How many jobs are running behind a progress window right now. Their windows keep the message loop going, so
        anything can happen meanwhile (a menu command, a file opened from the Finder, the robot's next step), yet the
        job still holds the session: opening another then frees what the job is using (chaos run 251: Export Stems).
        What must wait for the jobs checks jobRunning(), and afterJobs() runs when the last one ends. */
    inline int& jobDepth() { static int n = 0; return n; }
    inline bool jobRunning() { return jobDepth() > 0; }
    inline std::function<void()>& afterJobs() { static std::function<void()> f; return f; }

    struct JobScope
    {
        JobScope()  { ++jobDepth(); }
        ~JobScope() { if (--jobDepth() == 0 && afterJobs()) afterJobs()(); }
        JobScope (const JobScope&) = delete;
        JobScope& operator= (const JobScope&) = delete;
    };

    /** Runs a ThreadWithProgressWindow job and records whether it was cancelled. True if it ran to its end.
        Not started once the app is quitting: after JUCE's quit message the message loop handles nothing, so the job's
        window could never close and its loop would spin for good (a quit, then an export whose file dialog finished
        just after it, froze the app this way). Such a job counts as cancelled. */
    inline bool runCancellable (juce::ThreadWithProgressWindow& job)
    {
        if (appIsQuitting()) { progressCancelledFlag() = true; return false; }
        JobScope running;
        const bool finished = job.runThread();
        progressCancelledFlag() = ! finished;
        return finished;
    }

    /** Runs work on a thread behind a modal progress window (with Cancel; Esc too) and waits for it.
        The work gets a callback taking 0..1 that returns false once the user cancels. */
    inline bool runWithProgress (const juce::String& title, std::function<bool (std::function<bool (double)>)> work)
    {
        struct Job : public juce::ThreadWithProgressWindow
        {
            Job (const juce::String& t, std::function<bool (std::function<bool (double)>)> w) : ThreadWithProgressWindow (t, true, true), fn (std::move (w)) {}
            void run() override { ok = fn ([this] (double p) { setProgress (p); return ! threadShouldExit(); }); }
            std::function<bool (std::function<bool (double)>)> fn;
            bool ok = false;
        };
        Job job (title, std::move (work));
        const bool finished = runCancellable (job);
        return finished && job.ok;
    }
}
