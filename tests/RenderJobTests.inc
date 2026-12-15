// Lane D, stability (lane-render-job): a render job whose clip is gone. Included by tests/EngineSelfTest.cpp; group 114.
//
// The crash (Linux, groups 67 then 69 in one process): group 67's last test reverses a clip and renders while the
// message thread is busy, so the job making the reversed copy is created but its start message waits in the queue.
// The test ends, the edit goes, and the clip's job is cancelled before it ever started. The first time the message
// loop runs again (group 69's MPE test, waiting for its virtual MIDI input) the two waiting messages arrive in order:
//   - "started" gave the cancelled job to the engine's background pool, and the pool clears a job's exit flag when it
//     takes it, so a job nobody wants would run;
//   - "cancelled" freed the job as soon as it was not running at that instant, though the pool could still hold it
//     in its queue (not yet reached, or between two of its blocks). A "Pool" thread then ran the freed job:
//     a call through a null pointer in tracktion::engine::RenderManager::Job::runJob().
// Patch 0021 keeps a cancelled job out of the pool and frees a job only once the pool has let go of it.
//
// The checks hold every thread of the pool, so the order of events is the same on every run and machine, and watch
// the job from its own listener (the engine tells a job's listeners just before it frees the job).

namespace renderjobtest
{
    using namespace tracktion::literals;

    /** Holds every thread of the engine's background pool until letGo(), so a job given to the pool waits in its queue. */
    struct PoolHold
    {
        explicit PoolHold (te::Engine& e) : pool (e.getBackgroundJobs().getPool())
        {
            const int n = pool.getNumThreads();
            for (int i = 0; i < n; ++i)
                pool.addJob (new Blocker (*this), true);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (holding.load() < n && juce::Time::getMillisecondCounterHiRes() - t0 < 10000.0)
                juce::Thread::sleep (2);
            ok = holding.load() == n;
        }

        ~PoolHold() { letGo(); }

        void letGo()
        {
            release.signal();
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (holding.load() > 0 && juce::Time::getMillisecondCounterHiRes() - t0 < 10000.0)
                juce::Thread::sleep (2);
        }

        struct Blocker : public juce::ThreadPoolJob
        {
            explicit Blocker (PoolHold& h) : juce::ThreadPoolJob ("Tonkori test: hold the pool"), hold (h) {}
            JobStatus runJob() override
            {
                ++hold.holding;
                hold.release.wait (30000);
                --hold.holding;
                return jobHasFinished;
            }
            PoolHold& hold;
        };

        juce::ThreadPool& pool;
        std::atomic<int> holding { 0 };
        juce::WaitableEvent release { true };
        bool ok = false;
    };

    /** Listens to one render job: whether the pool held it when it started and when the engine let it go. */
    struct Watch : public te::RenderManager::Job::Listener
    {
        explicit Watch (te::Engine& e) : pool (e.getBackgroundJobs().getPool()) {}

        ~Watch() override
        {
            if (job != nullptr && ! finished)        // still alive (the engine frees a job only after telling its listeners)
                job->removeListener (this);
        }

        void watch (te::RenderManager::Job* j)
        {
            job = j;
            if (job != nullptr) job->addListener (this);
        }

        void jobStarted (te::RenderManager::Job& j) override
        {
            started = true;
            inPoolAtStart = pool.contains (&j);
        }

        void jobFinished (te::RenderManager::Job& j, bool) override
        {
            finished = true;
            inPoolAtFinish = pool.contains (&j);
            // the engine frees the job when this returns: without patch 0021 the pool still holds it here, so take it
            // out of the pool (checks 1 and 2), or the rest of this run would use freed memory (the crash itself)
            if (inPoolAtFinish && protect)
                pool.removeJob (&j, false, 0);
            j.removeListener (this);
        }

        juce::ThreadPool& pool;
        te::RenderManager::Job* job = nullptr;
        bool started = false, finished = false, inPoolAtStart = false, inPoolAtFinish = false;
        bool protect = true;
    };

    struct Reversed
    {
        std::unique_ptr<te::Edit> edit;
        juce::File copy;                         // the reversed copy the clip asks for
        te::RenderManager::Job* job = nullptr;   // the job making it
    };

    /** A session with one clip, just reversed: the engine creates the job for the reversed copy at once and posts its
        start message, which waits until the message loop runs. */
    inline Reversed reversedClip (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        Reversed r;
        r.edit = te::createEmptyEdit (engine, dir.getChildFile (name + ".tracktionedit"));
        r.edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*r.edit);

        // a fresh file each run, so no reversed copy of it exists yet
        const auto src = dir.getChildFile (name + "-" + juce::String (juce::Time::currentTimeMillis()) + ".wav");
        {
            juce::AudioBuffer<float> b (2, 48000);
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / 48000.0) * (float) i / 48000.0f);
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (src);
            juce::WavAudioFormat wav;
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24)))
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        auto clip = te::getAudioTracks (*r.edit)[0]->insertWaveClip (name, src, { { 0_tp, 1_tp }, {} }, false);
        if (clip == nullptr)
            return r;
        clip->setIsReversed (true);
        r.copy = clip->getCurrentSourceFile();
        auto jobs = engine.getRenderManager().getRenderJobsWithoutCreating (te::AudioFile (engine, r.copy));
        r.job = jobs.isEmpty() ? nullptr : jobs.getFirst().get();
        return r;                                // the clip and the engine keep the job; this holds no reference to it
    }

    inline void runMessages (double ms, std::function<bool()> done = {})
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (juce::Time::getMillisecondCounterHiRes() - t0 < ms && ! (done && done()))
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // 1. Group 67's case, in order: the clip goes before its job's start message arrives
        {
            PoolHold hold (engine);
            Watch w (engine);
            auto r = reversedClip (engine, dir, "rj-before-start");
            check (hold.ok && r.job != nullptr, "Render job: the pool held, and a reversed clip has a job making its copy (waiting for its start message)");
            if (r.job == nullptr) return;
            w.watch (r.job);
            r.edit.reset();                      // the session closes before the message loop runs: the job is cancelled
            runMessages (500, [&] { return w.finished; });
            check (! w.inPoolAtStart && ! w.inPoolAtFinish,
                   "Render job whose clip went before it started: the pool never takes it (it was given to the pool "
                   + juce::String (w.inPoolAtStart ? "yes" : "no") + ", still held when the engine let it go: " + juce::String (w.inPoolAtFinish ? "yes" : "no") + ")");
            check (w.finished && ! w.started, "Render job whose clip went before it started: the engine lets it go without starting it (its listeners "
                                              "are told it finished" + juce::String (w.started ? ", and before that that it started)" : ")"));
        }

        // 2. The clip goes while its job waits in the pool's queue (started, not yet reached)
        {
            PoolHold hold (engine);
            Watch w (engine);
            auto r = reversedClip (engine, dir, "rj-queued");
            if (r.job == nullptr) { check (false, "Render job: a reversed clip has a job making its copy"); return; }
            w.watch (r.job);
            runMessages (500, [&] { return w.started; });
            check (hold.ok && w.started && w.inPoolAtStart, "Render job: a started job waits in the pool's queue while the pool is busy");
            r.edit.reset();                      // the session closes while the job waits
            runMessages (400, [&] { return w.finished; });
            check (! w.finished, "Render job cancelled while it waits in the pool's queue: the engine keeps it while the pool holds it "
                                 "(it let it go with the pool still holding it: " + juce::String (w.inPoolAtFinish ? "yes" : "no") + ")");
            hold.letGo();
            runMessages (3000, [&] { return w.finished; });
            check (w.finished && ! w.inPoolAtFinish, "Render job cancelled while it waits: the engine lets it go once the pool has dropped it");
        }

        // 3. As in the self-test, with the pool free: the clip goes before the start message, then the loop runs.
        //    Without patch 0021 the pool ran the cancelled job, or the engine freed it while the pool still held it
        //    (under AddressSanitizer: heap-use-after-free in RenderManager::Job::runJob on a "Pool" thread).
        {
            int rounds = 0, given = 0, heldAtFinish = 0, unfinished = 0;
            for (int i = 0; i < 20; ++i)
            {
                Watch w (engine);
                w.protect = false;               // as the self-test met it
                auto r = reversedClip (engine, dir, "rj-free-" + juce::String (i));
                if (r.job == nullptr) continue;
                ++rounds;
                w.watch (r.job);
                r.edit.reset();
                runMessages (2000, [&] { return w.finished; });
                runMessages (50);
                if (w.started) ++given;
                if (w.inPoolAtFinish) ++heldAtFinish;
                if (! w.finished) ++unfinished;
            }
            check (rounds == 20 && given == 0 && heldAtFinish == 0 && unfinished == 0,
                   "Render job whose clip went before it started, pool free, 20 rounds: " + juce::String (given) + " given to the pool all the same, "
                   + juce::String (heldAtFinish) + " let go while the pool held them, " + juce::String (unfinished) + " never let go (of " + juce::String (rounds) + ")");
        }
    }
}
