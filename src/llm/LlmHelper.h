#pragma once

#include <JuceHeader.h>

/*  Tonkori LLM's helper program, as a process: started with a private folder of its own (its socket file and its log),
    watched, and stopped. It knows nothing of models or answers; LlmService does. POSIX, like the rest of the app's
    process code (LlmHelper.cpp). */

namespace tonkori::llm
{
    class Helper
    {
    public:
        Helper() = default;
        ~Helper() { stop(); }

        /** Starts it. `arguments` are the engine's, without --host and --parent-pid, which are added here. Empty, or
            why it could not be started. */
        juce::String start (const juce::File& program, const juce::StringArray& arguments);

        /** True while the process lives. Notices, once, that it ended by itself. */
        bool isRunning();
        int pid() const noexcept { return child.load(); }
        /** How it ended by itself, in words ("crashed (signal 11)"); empty while it runs or when it was told to stop. */
        juce::String howItEnded() const;

        juce::File socketFile() const { const juce::ScopedLock sl (lock); return folder.getChildFile ("llm.sock"); }
        /** What it has written (its start, or its end when long). */
        juce::String log() const;
        juce::String lastLine() const;                       // the log's last line that says something went wrong, or its last

        /** Told to stop, then made to: gone when this returns, and its folder with it. Safe from any thread. */
        void stop();

    private:
        std::atomic<int> child { 0 };
        mutable juce::CriticalSection lock;
        juce::String ended, keptLog;
        juce::File folder;

        void tidy();
        juce::File logFile() const { return folder.getChildFile ("log.txt"); }
        JUCE_DECLARE_NON_COPYABLE (Helper)
    };
}
