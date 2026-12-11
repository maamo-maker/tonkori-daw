#pragma once

#include <JuceHeader.h>
#include <atomic>
#include "../ui/ProgressJob.h"

namespace te = tracktion;

/*  Build 50 (found by the soak test): a reversed clip, or a stretched one, plays from a copy the engine makes in
    the background (a proxy), started by a timer on the message thread. A render waits until every clip's audio is
    ready before each block. A render begun while a copy was still to be made could wait for it forever, the
    thread that starts it being the one the render had taken. So before Tonkori renders, the copies are made first:
    the message thread runs (behind a progress window with Cancel, in the app) until every clip has its audio. The
    engine itself now gives that wait a limit too (patch 0014), so nothing can wait forever. */

namespace tonkori::renderready
{
    /** Audio clips whose playback file (a reversed or stretched copy) is still to be made. */
    inline juce::Array<te::AudioClipBase*> pending (te::Edit& e)
    {
        juce::Array<te::AudioClipBase*> r;
        for (auto* t : te::getAudioTracks (e))
            for (auto* c : t->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                    if (! ac->getPlaybackFile().isValid() && ac->isGeneratingPlaybackFile()) r.add (ac);
        return r;
    }

    /** Makes the copies a render will need and waits for them, up to `seconds`. With a window (the app) it shows
        a progress window with Cancel; without (tests) it runs the message loop itself. Returns the names of the
        clips still not ready: empty means ready to render. */
    inline juce::StringArray waitFor (te::Edit& e, bool withWindow, double seconds = 20.0)
    {
        auto names = [] (const juce::Array<te::AudioClipBase*>& clips)
        {
            juce::StringArray r;
            for (auto* c : clips) r.addIfNotAlreadyThere (c->getName());
            return r;
        };
        auto now = pending (e);
        if (now.isEmpty()) return {};
        for (auto* c : now) c->beginRenderingNewProxyIfNeeded();

        const auto start = juce::Time::getMillisecondCounterHiRes();
        if (! withWindow)
        {
            while (! (now = pending (e)).isEmpty() && juce::Time::getMillisecondCounterHiRes() - start < seconds * 1000.0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            return names (now);
        }

        // the window's own loop runs the message thread, so the engine's timers make the copies meanwhile
        std::atomic<bool> ready { false };
        struct Poll : private juce::Timer
        {
            Poll (te::Edit& ed, std::atomic<bool>& r) : edit (ed), done (r) { startTimer (50); }
            ~Poll() override { stopTimer(); }
            void timerCallback() override { if (pending (edit).isEmpty()) done = true; }
            te::Edit& edit;
            std::atomic<bool>& done;
        } poll (e, ready);
        tonkori::runWithProgress ("Preparing reversed and stretched clips for the render...", [&] (std::function<bool (double)> progress)
        {
            while (! ready)
            {
                const double elapsed = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
                if (elapsed > seconds || ! progress (elapsed / seconds)) return false;
                juce::Thread::sleep (30);
            }
            return true;
        });
        return names (pending (e));
    }
}
