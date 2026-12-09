#pragma once

#include <JuceHeader.h>

namespace tonkori
{
    /** True when the last progress window (any job: render, export, import, conversion) ended
        with Cancel or Esc. Set by every progress window on the message thread; a caller reads it
        right after its job to tell "cancelled" from "failed". */
    inline bool& progressCancelledFlag() { static bool cancelled = false; return cancelled; }
    inline bool progressWasCancelled() { return progressCancelledFlag(); }

    /** Runs a ThreadWithProgressWindow job and records whether it was cancelled. True if it ran to its end. */
    inline bool runCancellable (juce::ThreadWithProgressWindow& job)
    {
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
