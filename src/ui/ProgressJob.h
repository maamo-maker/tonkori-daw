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

    /** Hands a job's progress from its worker thread to the message thread: report() from any thread stores the value;
        a timer on the message thread passes the latest one on (a value overtaken before the timer fires is skipped).
        Made, used for delivery and destroyed on the message thread. */
    class ProgressRelay : private juce::Timer
    {
    public:
        explicit ProgressRelay (std::function<void (double)> toMessageThread, int intervalMs = 50)
            : deliver (std::move (toMessageThread)) { startTimer (intervalMs); }
        ~ProgressRelay() override { stopTimer(); }

        /** Any thread. */
        void report (double p) noexcept
        {
            latest.store (p, std::memory_order_relaxed);
            pending.store (true, std::memory_order_release);
        }

    private:
        void timerCallback() override
        {
            if (pending.exchange (false, std::memory_order_acquire) && deliver)
                deliver (latest.load (std::memory_order_relaxed));
        }

        std::function<void (double)> deliver;
        std::atomic<double> latest { 0.0 };
        std::atomic<bool> pending { false };
    };

    /** JUCE's progress window, with a setProgress the job's own thread may call. JUCE's writes a plain double that the
        window's bar reads on the message thread: a data race (the thread sanitizer, Build 80: 56 of its 77 reports).
        This one goes through a ProgressRelay, so the window only ever changes on the message thread.
        Every job behind a progress window derives from this, never from juce::ThreadWithProgressWindow itself. */
    class ProgressWindow : public juce::ThreadWithProgressWindow
    {
    public:
        using juce::ThreadWithProgressWindow::ThreadWithProgressWindow;

        /** Any thread: reaches the window on the message thread. */
        void setProgress (double p) noexcept { relay.report (p); }

    private:
        ProgressRelay relay { [this] (double p) { juce::ThreadWithProgressWindow::setProgress (p); } };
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
        struct Job : public ProgressWindow
        {
            Job (const juce::String& t, std::function<bool (std::function<bool (double)>)> w) : ProgressWindow (t, true, true), fn (std::move (w)) {}
            void run() override { ok = fn ([this] (double p) { setProgress (p); return ! threadShouldExit(); }); }
            std::function<bool (std::function<bool (double)>)> fn;
            bool ok = false;
        };
        Job job (title, std::move (work));
        const bool finished = runCancellable (job);
        return finished && job.ok;
    }
}
