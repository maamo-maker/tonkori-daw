// Included by EngineSelfTest.cpp. Group 246: who gets the processor first. Playing is shared between the sound card's own
// thread and helpers the engine makes for it. On a Mac a thread that must be done by a set moment says so to the system
// ("real-time"). The engine asked for it in the wrong place, for whoever was making the helpers: the interface's thread, which
// from then on went ahead of the helpers and level with the sound card's own (engine patch 0046).
// Group 247 measures it, on request only: the same session played with the helpers as they were, as ordinary threads and as they
// are now, with the interface drawing all the while. One of the three for each run of the test (TONKORI_PRIORITY).
#if JUCE_MAC
 #include <mach/mach.h>
 #include <mach/thread_policy.h>
#endif

namespace audioprioritytest
{
    namespace tg = tracktion::graph;
    static constexpr double rate = 48000.0;

    /** A number, or the sum of what feeds it. */
    struct Adder : tg::Node
    {
        Adder (double v, std::vector<std::unique_ptr<tg::Node>> in) : value (v), inputs (std::move (in)) {}
        tg::NodeProperties getNodeProperties() override
        {
            tg::NodeProperties p;
            p.hasAudio = true;
            p.numberOfChannels = 1;
            p.nodeID = (size_t) this;
            return p;
        }
        std::vector<tg::Node*> getDirectInputNodes() override
        {
            std::vector<tg::Node*> v;
            for (auto& i : inputs) v.push_back (i.get());
            return v;
        }
        bool isReadyToProcess() override
        {
            for (auto& i : inputs) if (! i->hasProcessed()) return false;
            return true;
        }
        void process (ProcessContext& pc) override
        {
            auto out = pc.buffers.audio;
            for (choc::buffer::FrameCount i = 0; i < out.getNumFrames(); ++i)
            {
                double s = value;
                for (auto& in : inputs) s += in->getProcessedOutput().audio.getSample (0, i);
                out.getSample (0, i) = (tg::AudioSampleType) s;
            }
        }
        double value;
        std::vector<std::unique_ptr<tg::Node>> inputs;
    };

    /** 40 nodes that can be worked out side by side, and their sum: 1 + 2 + ... + 40. */
    inline std::unique_ptr<tg::Node> graph()
    {
        std::vector<std::unique_ptr<tg::Node>> in;
        for (int i = 1; i <= 40; ++i) in.push_back (std::make_unique<Adder> ((double) i, std::vector<std::unique_ptr<tg::Node>>()));
        return std::make_unique<Adder> (0.0, std::move (in));
    }

    /** Blocks whose sum came out wrong, of `blocks`. */
    inline int wrongBlocks (tg::LockFreeMultiThreadedNodePlayer& player, int blocks, int size)
    {
        juce::AudioBuffer<tg::AudioSampleType> out (1, size);
        te::MidiMessageArray midi;
        int wrong = 0;
        for (int k = 0; k < blocks; ++k)
        {
            out.clear();
            midi.clear();
            const auto at = (juce::int64) k * size;
            tg::Node::ProcessContext pc { (choc::buffer::FrameCount) size, { at, at + size }, { tg::toBufferView (out), midi } };
            player.process (pc);
            for (int i = 0; i < size; ++i) if (out.getSample (0, i) != (tg::AudioSampleType) 820) { ++wrong; break; }
        }
        return wrong;
    }

   #if JUCE_MAC
    /** What a thread has asked of the system: nothing (0), or to be done within so many ms. */
    inline double realTimeMs (thread_act_t t)
    {
        thread_time_constraint_policy_data_t p {};
        mach_msg_type_number_t n = THREAD_TIME_CONSTRAINT_POLICY_COUNT;
        boolean_t isDefault = FALSE;
        if (thread_policy_get (t, THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t) &p, &n, &isDefault) != KERN_SUCCESS || isDefault) return 0.0;
        return juce::Time::highResolutionTicksToSeconds ((juce::int64) p.constraint) * 1000.0;
    }

    /** Every thread of this process by its number in the system, with its realTimeMs. */
    inline std::map<juce::uint64, double> threads()
    {
        std::map<juce::uint64, double> out;
        thread_act_array_t list = nullptr;
        mach_msg_type_number_t count = 0;
        if (task_threads (mach_task_self(), &list, &count) != KERN_SUCCESS) return out;
        for (mach_msg_type_number_t i = 0; i < count; ++i)
        {
            thread_identifier_info_data_t id {};
            mach_msg_type_number_t n = THREAD_IDENTIFIER_INFO_COUNT;
            if (thread_info (list[i], THREAD_IDENTIFIER_INFO, (thread_info_t) &id, &n) == KERN_SUCCESS) out[id.thread_id] = realTimeMs (list[i]);
            mach_port_deallocate (mach_task_self(), list[i]);
        }
        vm_deallocate (mach_task_self(), (vm_address_t) list, count * sizeof (thread_act_t));
        return out;
    }

    inline double thisThread() { return realTimeMs (pthread_mach_thread_np (pthread_self())); }

    /** What the real-time threads in `now` that were not in `before` asked for, in ms. */
    inline std::vector<double> added (const std::map<juce::uint64, double>& before, const std::map<juce::uint64, double>& now)
    {
        std::vector<double> v;
        for (auto& [id, ms] : now) if (ms > 0.0 && before.count (id) == 0) v.push_back (ms);
        return v;
    }
    inline juce::String text (const std::vector<double>& v)
    {
        juce::StringArray s;
        for (double x : v) s.add (juce::String (x, 3) + " ms");
        return juce::String ((int) v.size()) + (s.isEmpty() ? "" : ": " + s.joinIntoString (", "));
    }
    /** Those due within `ms`: a timer started meanwhile is a real-time thread too, every 1 ms (the build Mac, 30 December). */
    inline std::vector<double> within (std::vector<double> v, double ms)
    {
        v.erase (std::remove_if (v.begin(), v.end(), [ms] (double x) { return std::abs (x - ms) >= 0.02 * ms; }), v.end());
        return v;
    }
    inline bool all (const std::vector<double>& v, size_t count, double ms)
    {
        return v.size() == count && std::all_of (v.begin(), v.end(), [ms] (double x) { return std::abs (x - ms) < 0.02 * ms; });
    }
   #endif

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        using S = tg::ThreadPoolStrategy;
        // each way the engine has of keeping helpers, live or not: the sum is right, and the helpers go when they are told to
        int wrong = 0, ways = 0;
        for (auto s : { S::conditionVariable, S::realTime, S::hybrid, S::semaphore, S::lightweightSemaphore, S::lightweightSemHybrid })
            for (const bool live : { false, true })
                for (const size_t helpers : { (size_t) 0, (size_t) 1, (size_t) 3 })
                {
                    tg::LockFreeMultiThreadedNodePlayer player (tg::getPoolCreatorFunction (s));
                    player.setPlaysLive (live);
                    player.setNumThreads (helpers);
                    player.setNode (graph(), rate, 64);
                    wrong += wrongBlocks (player, 40, 64);
                    player.setNode (graph(), rate, 64);             // the session built again, as after an edit
                    wrong += wrongBlocks (player, 40, 64);
                    player.clearNode();
                    player.setNode (graph(), 96000.0, 256);         // and at another rate and block
                    wrong += wrongBlocks (player, 40, 256);
                    ++ways;
                }
        check (wrong == 0, "Helpers: 40 nodes summed right in every block, in each of " + juce::String (ways) + " ways of keeping helpers (" + juce::String (wrong) + " wrong)");

       #if JUCE_MAC
        // everything played, rendered and exported in this run until now has been through here: on the thread the windows are drawn on
        check (thisThread() == 0.0, "Priority: the interface's thread is an ordinary one, after all this run has played and rendered (" + juce::String (thisThread(), 3) + " ms)");

        {
            const auto before = threads();
            tg::LockFreeMultiThreadedNodePlayer player (tg::getPoolCreatorFunction (S::realTime));
            player.setNumThreads (3);
            player.setNode (graph(), rate, 64);
            wrongBlocks (player, 50, 64);
            juce::Thread::sleep (20);
            check (added (before, threads()).empty() && threads().size() >= before.size() + 3,
                   "Priority: a render's helpers are ordinary threads, so what is playing goes ahead of them (" + text (added (before, threads())) + " real-time)");
        }
        {
            const auto before = threads();
            tg::LockFreeMultiThreadedNodePlayer player (tg::getPoolCreatorFunction (S::realTime));
            player.setPlaysLive (true);
            player.setNumThreads (3);
            player.setNode (graph(), rate, 64);
            wrongBlocks (player, 50, 64);
            juce::Thread::sleep (20);
            const auto first = added (before, threads());
            check (all (within (first, 64.0 / 48.0), 3, 64.0 / 48.0), "Priority: the helpers of what plays are real-time ones, due within the block, 1.333 ms (" + text (first) + ")");
            player.clearNode();
            player.setNode (graph(), 96000.0, 512);
            juce::Thread::sleep (20);
            const auto second = added (before, threads());
            check (all (within (second, 512.0 / 96.0), 3, 512.0 / 96.0), "Priority: at another rate and block they are due within that one, 5.333 ms (" + text (second) + ")");
            check (thisThread() == 0.0, "Priority: whoever makes the helpers stays an ordinary thread");
        }

        // a session of its own, played through the engine
        const auto folder = dir.getChildFile ("audio-priority");
        folder.deleteRecursively();
        folder.createDirectory();
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        const double oldRate = engine.getDeviceManager().getSampleRate();
        const int oldBlock = engine.getDeviceManager().getBlockSize();
        const int oldHelpers = tonkori::EngineBehaviour::audioHelpers.exchange (2);
        hosted.prepareToPlay (rate, 64);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        const auto before = threads();
        {
            auto edit = newEdit (engine, folder, "priority", 2);
            edit->getTransport().ensureContextAllocated (true);
            edit->getTransport().play (false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
            const auto got = added (before, threads());
            check (all (within (got, 70.0 / 48.0), 2, 70.0 / 48.0), "Priority: a session's two helpers are real-time ones, due within the card's block (64 and the tenth the engine keeps for a faster clock, 1.458 ms) (" + text (got) + ")");
            check (thisThread() == 0.0, "Priority: with the session playing, the interface's thread is an ordinary one");
            edit->getTransport().stop (false, false);
        }
        tonkori::EngineBehaviour::audioHelpers = oldHelpers;
        hosted.prepareToPlay (oldRate > 0 ? oldRate : rate, oldBlock > 0 ? oldBlock : 512);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
       #else
        juce::ignoreUnused (engine, dir);
        std::cout << "        (which threads are real-time ones is a Mac's own matter: checked there)" << std::endl;
       #endif
    }

    /** An interface with something to draw: 60 times a second, a few ms of it, and how late each came. */
    struct Drawing : juce::Timer
    {
        Drawing() : picture (juce::Image::ARGB, 1600, 900, true) { last = juce::Time::getMillisecondCounterHiRes(); startTimer (16); }
        void timerCallback() override
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            waits.push_back (now - last);
            juce::Graphics g (picture);
            for (int i = 0; i < 40; ++i)
            {
                g.setColour (juce::Colour::fromHSV ((float) i / 40.0f, 0.5f, 0.8f, 0.6f));
                g.fillEllipse ((float) (i * 30), (float) (i * 12), 380.0f, 260.0f);
            }
            took.push_back (juce::Time::getMillisecondCounterHiRes() - now);
            last = juce::Time::getMillisecondCounterHiRes();
        }
        static double at (std::vector<double> v, double share)
        {
            std::sort (v.begin(), v.end());
            return v.empty() ? 0.0 : v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) (share * (double) v.size()))];
        }
        juce::Image picture;
        double last = 0.0;
        std::vector<double> waits, took;
    };

    /** Group 247, on request. */
    inline void measure (te::Engine& engine, const juce::File& dir)
    {
        namespace lt = tonkori::immersive::loadtest;
        const auto way = juce::SystemStats::getEnvironmentVariable ("TONKORI_PRIORITY", "now");
        const int objects = juce::SystemStats::getEnvironmentVariable ("TONKORI_PRIORITY_OBJECTS", "48").getIntValue();
        const double seconds = juce::SystemStats::getEnvironmentVariable ("TONKORI_PRIORITY_SECONDS", "12").getDoubleValue();
        te::EditPlaybackContext::enableRealtimeThreads (way == "now");
        tonkori::immersive::engine::registerTypes (engine);
        lt::registerTypes (engine);
        const auto folder = dir.getChildFile ("audio-priority-measure");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto tone = folder.getChildFile ("tones.wav");
        lt::Scene scene;
        scene.objects = objects;
        check (lt::writeTones (tone, scene.seconds + 1.0, rate), "Priority, measured: the session's sound was written");
        for (const int helpers : { 0, 1, 2 })
        {
            tonkori::EngineBehaviour::audioHelpers = helpers;
            auto s = immersivesoaktest::make (engine, folder, "priority-" + juce::String (helpers), scene, tone);
            if (s.probe == nullptr) { check (false, "Priority, measured: the session was made"); break; }
            if (way == "was")           // the engine asked for it for the thread that makes the helpers, this one
                tg::tryToUpgradeCurrentThreadToRealtime (juce::Thread::RealtimeOptions().withPriority (10).withApproximateAudioProcessingTime (512, 44100.0));
            Drawing drawing;
            const auto p = immersivesoaktest::play (engine, *s.edit, *s.probe, seconds);
            drawing.stopTimer();
            std::cout << "  PRIORITY " << way << " helpers " << helpers << ": " << p.late << " late of " << p.callbacks << " blocks, " << p.lateWakes << " late starts (worst "
                      << juce::String (p.worstWakeUs, 0) << " us); " << immersivesoaktest::loadText (p) << "; the interface: a drawing takes " << juce::String (Drawing::at (drawing.took, 0.5), 1) << " ms (99 in 100 within "
                      << juce::String (Drawing::at (drawing.took, 0.99), 1) << "), comes after " << juce::String (Drawing::at (drawing.waits, 0.5), 1) << " ms (99 in 100 within "
                      << juce::String (Drawing::at (drawing.waits, 0.99), 1) << "), " << (int) drawing.took.size() << " drawn" << std::endl;
            check (p.flowed && p.callbacks > 0, "Priority, measured: the session played");
        }
        tonkori::EngineBehaviour::audioHelpers = -1;
        te::EditPlaybackContext::enableRealtimeThreads (true);
    }
}
