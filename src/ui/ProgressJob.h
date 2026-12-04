#pragma once

#include <JuceHeader.h>

namespace tonkori
{
    /** Runs work on a thread behind a modal progress window (with Cancel) and waits for it.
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
        job.runThread();
        return job.ok;
    }
}
