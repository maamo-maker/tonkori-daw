#pragma once

#include <JuceHeader.h>
#include "ui/ProgressJob.h"

namespace te = tracktion;

/*  Tracktion hands long jobs (render/export, freeze) to UIBehaviour::runTaskWithProgressBar,
    whose default does nothing, so without this a render silently produces no file. */
namespace tonkori
{
    /** Runs a job on the calling thread until finished or cancelled. False if cancelled. */
    inline bool runJobToCompletion (te::ThreadPoolJobWithProgress& job, std::function<bool (float)> keepGoing = {})
    {
        while (job.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
        {
            if (keepGoing && ! keepGoing (job.getCurrentTaskProgress()))
            {
                job.signalJobShouldExit();
                job.runJob();   // let it observe the exit flag and clean up (a render deletes its partial file)
                return false;
            }
        }
        return true;
    }

    /** Whether the user may stop this job: a render always may (it notices at the next block,
        deletes its partial file and reports "Render cancelled"), other jobs when they say so. */
    inline bool userCanCancel (te::ThreadPoolJobWithProgress& job)
    {
        return job.canCancel() || dynamic_cast<te::Renderer::RenderTask*> (&job) != nullptr;
    }

    /** Runs a job behind a modal progress window (app), with Cancel (and Esc) where the job can
        stop. False if the user cancelled; progressWasCancelled() says so afterwards too. */
    inline bool runJobWithProgressWindow (te::ThreadPoolJobWithProgress& job)
    {
        struct Window : public juce::ThreadWithProgressWindow
        {
            Window (te::ThreadPoolJobWithProgress& j)
                : ThreadWithProgressWindow (j.getJobName(), true, userCanCancel (j)), job (j) {}

            void run() override
            {
                completed = runJobToCompletion (job, [this] (float p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
            }

            te::ThreadPoolJobWithProgress& job;
            bool completed = false;
        };

        // not started once the app is quitting (see runCancellable): asked to stop, as a cancelled job is, so it cleans
        // up after itself (a render deletes its partial file)
        if (appIsQuitting())
        {
            job.signalJobShouldExit();
            job.runJob();
            progressCancelledFlag() = true;
            return false;
        }
        Window w (job);
        JobScope running;                       // a session opened meanwhile waits for the job (ui/ProgressJob.h)
        const bool finished = w.runThread();
        progressCancelledFlag() = ! finished || ! w.completed;
        return ! progressCancelledFlag();
    }
}
