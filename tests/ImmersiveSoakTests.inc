// Included by EngineSelfTest.cpp. Tonkori Immersive: the soak (group 79), as docs/DESIGN-IMMERSIVE.md section 4 and
// docs/SPRINT-NEXT-BRANCHES.md give it. Written before the code.
//
//   1. The renderer's extent paths: the cheaper evaluation gives the same gains, bit for bit, as phase 2's full one,
//      and costs a fraction of it (a sized object is rendered every 32 samples while it moves).
//   2. The soak: 64 moving objects (polar and Cartesian, every fourth with a size that moves) to 7.1.4, at a 64-sample
//      buffer and 48 kHz, played in real time through the engine's device on a real-time thread. No dropout (no block
//      late, none missing, none silent, nothing but finite samples), no growth in memory, no allocation on the audio
//      thread. Its length: TONKORI_SOAK_MINUTES (1 when unset; 30 on demand).
//      Real time (no block late, no sample missing) is a check where TONKORI_SOAK_STRICT=1: the soak workflow, and on
//      the owner's Mac Help > Tonkori Immersive Load Test. Elsewhere it is measured and printed: on GitHub's shared Mac
//      runners the thread itself woke up to 3.66 ms late (a block is 1.33 ms), whatever the engine did (the owner's
//      choice, 11 Dec). That the audio flows, never silent, always finite, with no growth and no allocation, is checked
//      everywhere.
//   3. The CPU use of 128 objects to 7.1.4 (points; then every fourth with a size) and to binaural (when this build
//      has phase 5's binaural monitor), measured and printed for the release notes.

#include "../src/immersive/LoadTest.h"

namespace immersivesoaktest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace lt = tonkori::immersive::loadtest;

    //==============================================================================
    // 1. the renderer
    inline void rendererTests()
    {
        int compared = 0, differ = 0;
        juce::String firstOff;
        juce::Random rnd (79);
        std::map<juce::String, std::unique_ptr<im::render::ObjectRenderer>> renderers;
        auto compare = [&] (const juce::String& layoutId, const im::ObjectMeta& m)
        {
            auto& rp = renderers[layoutId];
            if (rp == nullptr) rp = std::make_unique<im::render::ObjectRenderer> (im::preset (layoutId));
            const auto& r = *rp;
            auto fast = r.makeState(), full = r.makeState();      // fresh states: each object from the start
            full->reference = true;
            std::vector<double> a ((size_t) r.channels()), b ((size_t) r.channels());
            r.gains (m, *fast, a.data());
            r.gains (m, *full, b.data());
            ++compared;
            if (std::memcmp (a.data(), b.data(), a.size() * sizeof (double)) != 0)
            {
                ++differ;
                if (firstOff.isEmpty())
                    firstOff = layoutId + (m.position.cartesian ? " Cartesian " : " polar ") + juce::String (m.position.cartesian ? m.position.x : m.position.azimuth, 3)
                               + ", size " + juce::String (m.width, 3) + " x " + juce::String (m.height, 3) + " x " + juce::String (m.depth, 3);
            }
        };
        for (auto layoutId : { "5.1", "7.1.4", "9.1.6", "22.2" })
        {
            for (int i = 0; i < 300; ++i)
            {
                im::ObjectMeta m;
                m.position.cartesian = false;
                m.position.azimuth = rnd.nextDouble() * 360.0 - 180.0;
                m.position.elevation = i % 10 == 0 ? (i % 20 == 0 ? 90.0 : -90.0) : rnd.nextDouble() * 180.0 - 90.0;
                m.position.distance = rnd.nextDouble();
                m.width = i % 3 == 0 ? rnd.nextDouble() * 360.0 : rnd.nextDouble() * 60.0;
                m.height = i % 4 == 0 ? rnd.nextDouble() * 180.0 : rnd.nextDouble() * 40.0;
                m.depth = i % 3 == 1 ? rnd.nextDouble() * 2.0 : 0.0;
                if (i % 7 == 0) { m.divergence = rnd.nextDouble(); m.divergenceRange = rnd.nextDouble() * 120.0; }
                compare (layoutId, m);
            }
            for (int i = 0; i < 300; ++i)
            {
                im::ObjectMeta m;
                m.position.cartesian = true;
                m.position.x = rnd.nextDouble() * 2.0 - 1.0;
                m.position.y = rnd.nextDouble() * 2.0 - 1.0;
                m.position.z = i % 5 == 0 ? 0.0 : rnd.nextDouble() * 2.0 - 1.0;
                m.width = rnd.nextDouble();
                m.height = i % 2 == 0 ? m.width : rnd.nextDouble();
                m.depth = i % 3 == 0 ? 0.0 : rnd.nextDouble();
                if (i % 9 == 0) m.width = m.height = m.depth = 1.0;
                if (i % 7 == 0) { m.divergence = rnd.nextDouble(); m.divergenceRange = rnd.nextDouble(); }
                compare (layoutId, m);
            }
        }
        check (compared == 2400 && differ == 0,
               "Immersive renderer: with a size, the cheaper extent paths give phase 2's gains bit for bit (" + juce::String (compared) + " objects on 5.1, 7.1.4, 9.1.6 and 22.2, polar and Cartesian, "
               + juce::String (differ) + " differ" + (firstOff.isEmpty() ? juce::String() : "; first: " + firstOff) + ")");

        // the cost of one update of a moving object with a size, on 7.1.4
        auto cost = [] (bool cartesian, bool reference)
        {
            const im::render::ObjectRenderer r (im::preset ("7.1.4"));
            auto st = r.makeState();
            st->reference = reference;
            std::vector<double> g ((size_t) r.channels());
            im::ObjectMeta m;
            m.position.cartesian = cartesian;
            if (cartesian) m.width = m.height = m.depth = 0.2;
            else { m.width = 72.0; m.height = 36.0; }
            const int calls = 3000;
            double sink = 0, us = 1.0e9;
            for (int round = 0; round < 3; ++round)                 // the best of three: the machine's interruptions left out
            {
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (int i = 0; i < calls; ++i)
                {
                    const double a = i * 0.002;
                    m.position.x = std::sin (a); m.position.y = std::cos (a); m.position.z = 0.3 * std::sin (a * 0.7);
                    m.position.azimuth = std::fmod (a * 57.0, 360.0) - 180.0; m.position.elevation = 30.0 * std::sin (a);
                    r.gains (m, *st, g.data());
                    sink += g[0];
                }
                us = std::min (us, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6 / calls);
            }
            return sink > 1.0e300 ? 0.0 : us;
        };
        // the fastest of seven, interleaved: on a shared runner another process can take the core in the middle of one
        // timing (a single timing of each on the build Mac once read the Cartesian path 1.5 times less where it reads 1.8
        // to 1.9; here, beside a busier neighbour, 1.6 to 3.5 where it is 2.0), and that only ever adds time, so each
        // path's fastest timing is its cost
        double polarFull = 1.0e30, polarFast = 1.0e30, cartFull = 1.0e30, cartFast = 1.0e30;
        for (int rep = 0; rep < 7; ++rep)
        {
            polarFull = std::min (polarFull, cost (false, true));
            polarFast = std::min (polarFast, cost (false, false));
            cartFull  = std::min (cartFull,  cost (true, true));
            cartFast  = std::min (cartFast,  cost (true, false));
        }
        std::cout << "        one update of a moving object with a size on 7.1.4: polar " << juce::String (polarFast, 2) << " us (was " << juce::String (polarFull, 2)
                  << "), Cartesian " << juce::String (cartFast, 2) << " us (was " << juce::String (cartFull, 2) << ")" << std::endl;
        // lane-soak-ci: the extents' maths itself is cheaper now (group 79, test 8, against a point object), and phase 2's full
        // evaluation, which uses the same maths, with it; what culling and sharing still save on top is checked here
        check (polarFast * 2.0 <= polarFull && cartFast <= cartFull * 1.25,
               "Immersive renderer: an object with a size, culled and shared, against evaluated in full: polar " + juce::String (polarFull / std::max (1e-9, polarFast), 1)
               + " times less (2 at least); Cartesian " + juce::String (cartFull / std::max (1e-9, cartFast), 2) + " (about the same now that its sums take no pow: within 25%)");
    }

    //==============================================================================
    // 2 and 3. the engine, played through the device as the Mac plays it
    struct Played
    {
        lt::BlockTimes times;                   // each device callback's processing time
        juce::int64 callbacks = 0, late = 0, overBudget = 0, lateWakes = 0, probeSamples = 0, silent = 0, nonFinite = 0;
        double worstWakeUs = 0;                 // how late the thread woke for a block, at worst (the machine, not the engine)
        long allocations = 0;
        std::vector<double> memory;             // footprint in bytes, every 10 seconds of the measured part
        double coresBusy = 0;                   // the process's CPU time over the wall time (all threads)
        bool flowed = false;
    };

    /** Plays the edit's loop through the hosted device in 64-sample blocks on a real-time thread, paced as the
        sound card paces it, for `seconds` after a short warm-up. With `drainMessages` false the message thread does
        not run its queue while the blocks play: each of the engine's async updates is posted once and stays pending,
        so the audio thread posts nothing more (where the time goes: the cost of the posts themselves). */
    inline Played play (te::Engine& engine, te::Edit& edit, lt::ProbePlugin& probe, double seconds, bool needSound = true, bool drainMessages = true)
    {
        Played r;
        const double rate = 48000.0;
        const int block = 64;
        auto& dm = engine.getDeviceManager();
        const double oldRate = dm.getSampleRate();
        const int oldBlock = dm.getBlockSize();
        auto& hosted = dm.getHostedAudioDeviceInterface();
        hosted.prepareToPlay (rate, block);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

        auto& transport = edit.getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (0_tp);
        transport.play (false);

        // warm-up on the message thread until the objects sound at the speaker bus (the graph of 128 tracks is built
        // on the message thread: up to 30 seconds)
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const double warmUntil = juce::Time::getMillisecondCounterHiRes() + 30000.0;
        for (int i = 0; ! r.flowed && juce::Time::getMillisecondCounterHiRes() < warmUntil; ++i)
        {
            buf.clear();
            hosted.processBlock (buf, midi);
            if (i % 4 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            r.flowed = needSound ? probe.counters().loudBlocks > 20 : probe.counters().samples > 64 * 1500;    // a silent scene: 2 s of blocks
        }

        struct AudioThread : juce::Thread
        {
            AudioThread (te::HostedAudioDeviceInterface& h, Played& p, lt::ProbePlugin& pr, juce::int64 blocks)
                : juce::Thread ("Tonkori soak audio"), hosted (h), r (p), probe (pr), total (blocks) {}

            void run() override
            {
                juce::AudioBuffer<float> buf (2, 64);
                juce::MidiBuffer midi;
                const double period = 64.0 / 48000.0;
                using clock = std::chrono::steady_clock;
                auto due = clock::now();
                const auto stopBy = due + std::chrono::duration_cast<clock::duration> (std::chrono::duration<double> (3.0 * (double) total * period + 30.0));
                const auto before = probe.counters();
                long allocs = 0;
                {
                    tonkori::testalloc::Scope counting;
                    const long a0 = tonkori::testalloc::count.load();
                    for (juce::int64 k = 0; k < total && ! threadShouldExit() && due < stopBy; ++k)     // (a scene far over the budget stops at 3 times its length)
                    {
                        std::this_thread::sleep_until (due);         // the sound card asks for the next block
                        const auto t0 = clock::now();
                        const double wakeUs = std::chrono::duration<double, std::micro> (t0 - due).count();
                        if (wakeUs > 200.0) ++r.lateWakes;
                        r.worstWakeUs = std::max (r.worstWakeUs, wakeUs);
                        buf.clear();
                        hosted.processBlock (buf, midi);
                        const auto t1 = clock::now();
                        const double took = std::chrono::duration<double> (t1 - t0).count();
                        r.times.add (took * 1.0e6);
                        ++r.callbacks;
                        if (took > period) ++r.overBudget;
                        const auto deadline = due + std::chrono::duration_cast<clock::duration> (std::chrono::duration<double> (period));
                        if (t1 > deadline) { ++r.late; due = t1; }   // a dropout: the card plays on from the next block
                        else due = deadline;
                    }
                    allocs = tonkori::testalloc::count.load() - a0;
                }
                const auto after = probe.counters();
                r.allocations = allocs;
                r.probeSamples = after.samples - before.samples;
                r.silent = after.silentBlocks - before.silentBlocks;
                r.nonFinite = after.nonFinite - before.nonFinite;
            }

            te::HostedAudioDeviceInterface& hosted;
            Played& r;
            lt::ProbePlugin& probe;
            juce::int64 total;
        };

        if (r.flowed)
        {
            const auto blocks = (juce::int64) std::llround (seconds * rate / block);
            AudioThread t (hosted, r, probe, blocks);
            const auto cpu0 = lt::processCpuSeconds();
            const auto wall0 = juce::Time::getMillisecondCounterHiRes();
            r.memory.push_back ((double) lt::memoryFootprint());
            const bool realtime = t.startRealtimeThread (juce::Thread::RealtimeOptions().withApproximateAudioProcessingTime (block, rate));
            if (! realtime) t.startThread (juce::Thread::Priority::highest);
            double nextSample = wall0 + 10000.0;
            while (t.isThreadRunning())
            {
                if (drainMessages) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the interface's timers go on as in the app
                else juce::Thread::sleep (50);              // the message thread quiet: what the audio thread posts waits, unposted again
                if (juce::Time::getMillisecondCounterHiRes() >= nextSample) { r.memory.push_back ((double) lt::memoryFootprint()); nextSample += 10000.0; }
            }
            r.memory.push_back ((double) lt::memoryFootprint());
            const double wall = (juce::Time::getMillisecondCounterHiRes() - wall0) / 1000.0;
            r.coresBusy = wall > 0 ? (lt::processCpuSeconds() - cpu0) / wall : 0.0;
            if (! realtime) std::cout << "        (no real-time thread here: played on a high-priority one)" << std::endl;
        }

        transport.stop (false, false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        hosted.prepareToPlay (oldRate > 0 ? oldRate : 48000.0, oldBlock > 0 ? oldBlock : 512);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        return r;
    }

    inline juce::String loadText (const Played& p)
    {
        const double period = 64.0 / 48000.0 * 1.0e6;
        return "mean " + juce::String (100.0 * p.times.mean() / period, 1) + "%, 99th percentile " + juce::String (100.0 * p.times.percentile (0.99) / period, 1)
               + "%, 99.9th " + juce::String (100.0 * p.times.percentile (0.999) / period, 1) + "%, peak " + juce::String (100.0 * p.times.max / period, 1)
               + "% of a 64-sample block (1.333 ms); " + juce::String (p.coresBusy, 2) + " cores busy";
    }

    struct Session
    {
        std::unique_ptr<te::Edit> edit;
        lt::ProbePlugin* probe = nullptr;
    };

    inline Session make (te::Engine& engine, const juce::File& folder, const juce::String& name, const lt::Scene& scene, const juce::File& tone)
    {
        Session s;
        s.edit = te::createEmptyEdit (engine, folder.getChildFile (name + ".tracktionedit"));
        tonkori::EngineProfile::applyToEdit (*s.edit);
        te::EditFileOperations (*s.edit).save (true, true, false);
        s.probe = lt::build (*s.edit, scene, tone);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);         // lanes copied for the audio thread
        return s;
    }

    /** The soak's growth in memory, in bytes, from its readings every 10 seconds (the first at the start). The first
        10 s are the start: the blocks touch the pages they play from (this machine, 14 Dec: 43.7 then 46.4 MB, then
        flat), so growth is judged from the reading after them. A start that takes over 16 MB counts as growth, and a
        soak under 10 s (two readings) is judged start to end. */
    inline double memoryGrowth (const std::vector<double>& readings)
    {
        constexpr double startAllowed = 16.0 * 1048576.0;
        if (readings.size() < 2) return 1.0e12;
        if (readings.size() == 2) return readings.back() - readings.front();
        const double start = readings[1] - readings.front(), grew = readings.back() - readings[1];
        return start > startAllowed ? std::max (start, grew) : grew;
    }

    /** Growth in memory, judged on readings like a soak's: a leak fails, the first blocks touching their pages doesn't. */
    inline void memoryGrowthTests()
    {
        constexpr double MB = 1048576.0;
        auto mb = [] (std::initializer_list<double> v) { std::vector<double> r; for (auto x : v) r.push_back (x * MB); return r; };
        // this machine, 14 Dec: the first 10 s touch the pages the scene plays from, then nothing moves
        check (memoryGrowth (mb ({ 43.7, 46.4, 46.6, 46.6, 46.6, 46.6, 46.6, 46.6 })) < 2.0 * MB,
               "Soak memory: the first 10 s touching their pages (43.7 then 46.4 MB, then flat) is not growth");
        check (memoryGrowth (mb ({ 40.0, 41.0, 42.0, 43.0, 44.0, 45.0, 46.0 })) >= 2.0 * MB,
               "Soak memory: a steady leak (1 MB every 10 s) is growth");
        check (memoryGrowth (mb ({ 40.0, 40.1, 40.2, 40.6, 41.1, 41.7, 42.4 })) >= 2.0 * MB,
               "Soak memory: a leak that starts late (2.3 MB after the first 10 s) is growth");
        check (memoryGrowth (mb ({ 40.0, 40.5 })) < 2.0 * MB && memoryGrowth (mb ({ 40.0, 43.0 })) >= 2.0 * MB,
               "Soak memory: a soak under 10 s (two readings) is judged start to end");
        check (memoryGrowth (mb ({ 40.0, 80.0, 80.0, 80.0 })) >= 2.0 * MB,
               "Soak memory: a start that takes over 16 MB is reported, however flat it is after");
        check (memoryGrowth (mb ({ 40.0 })) >= 2.0 * MB, "Soak memory: one reading is no soak (fails)");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        memoryGrowthTests();
        rendererTests();

        ie::registerTypes (engine);
        lt::registerTypes (engine);
        const auto folder = dir.getChildFile ("immersive-soak");
        folder.deleteRecursively(); folder.createDirectory();
        const auto tone = folder.getChildFile ("tones.wav");
        lt::Scene soak;                                         // 64 objects, every fourth sized, to 7.1.4
        check (lt::writeTones (tone, soak.seconds + 1.0, 48000.0), "Immersive soak: the objects' tones are written");

        // the scene itself: what the soak plays
        {
            auto s = make (engine, folder, "scene", soak, tone);
            int objects = 0, sized = 0, cartesian = 0, moving = 0;
            for (auto* t : te::getAudioTracks (*s.edit))
                if (auto* o = ie::rendererOn<ie::ObjectPlugin> (*t))
                {
                    ++objects;
                    if (o->sizeParam->hasAutomationPoints()) ++sized;
                    if (im::scene::objectMeta (*s.edit, t->itemID).position.cartesian) ++cartesian;
                    if (o->xParam->hasAutomationPoints() && o->yParam->hasAutomationPoints()) ++moving;
                }
            auto* bus = ie::speakerBus (*s.edit);
            check (objects == 64 && moving == 64 && sized == 16 && cartesian == 32 && bus != nullptr && s.probe != nullptr
                   && bus->pluginList.indexOf (s.probe) == bus->pluginList.size() - 1 && s.edit->getTransport().looping.get(),
                   "Immersive soak: the scene is 64 moving objects (" + juce::String (objects) + "; " + juce::String (cartesian) + " Cartesian, " + juce::String (sized)
                   + " with a size that moves) to 7.1.4, looping, with the probe last on the speaker bus");
        }

        // 2. the soak
        {
            const double minutes = std::max (0.05, juce::SystemStats::getEnvironmentVariable ("TONKORI_SOAK_MINUTES", "1").getDoubleValue());
            auto s = make (engine, folder, "soak", soak, tone);
            std::cout << "        soak: " << lt::describe (soak).toStdString() << ", " << juce::String (minutes, 1) << " minutes" << std::endl;
            const auto p = play (engine, *s.edit, *s.probe, minutes * 60.0);
            const double expectSamples = (double) p.callbacks * 64.0;
            const bool strict = juce::SystemStats::getEnvironmentVariable ("TONKORI_SOAK_STRICT", "0") == "1";
            const auto realTime = juce::String (p.late) + " late, " + juce::String ((juce::int64) expectSamples - p.probeSamples) + " samples missing at the speaker bus";
            check (p.flowed && p.callbacks > 0 && p.silent == 0 && p.nonFinite == 0,
                   "Immersive soak: " + juce::String (minutes, 1) + " minutes of 64 moving objects at a 64-sample buffer: " + juce::String (p.callbacks)
                   + " blocks played, " + juce::String (p.silent) + " silent, " + juce::String (p.nonFinite) + " not finite");
            if (strict)
                check (p.late == 0 && (double) p.probeSamples == expectSamples, "Immersive soak, in real time: no dropout: " + realTime);
            else
                std::cout << "        in real time (a check in the soak workflow and the Load Test, TONKORI_SOAK_STRICT=1; measured here): " << realTime.toStdString() << std::endl;
            std::cout << "        soak load: " << loadText (p).toStdString() << std::endl;
            std::cout << "        blocks over their 1.333 ms: " << p.overBudget << "; the thread woke over 200 us late " << p.lateWakes << " times (at worst "
                      << juce::String (p.worstWakeUs / 1000.0, 2) << " ms)" << std::endl;
            juce::String mem;
            for (auto m : p.memory) mem << juce::String (m / 1048576.0, 1) << " ";
            const double growth = memoryGrowth (p.memory);
            std::cout << "        memory every 10 s (MB): " << mem.toStdString() << std::endl;
            check (growth < 2.0 * 1048576.0,
                   "Immersive soak: no growth in memory: " + juce::String (growth / 1048576.0, 2) + " MB after the first 10 s (under 2 MB; the start under 16 MB)");
            check (p.allocations == 0, "Immersive soak: the audio thread allocated " + juce::String (p.allocations) + " times in the soak (none allowed)");
        }

        // 3. the CPU use of 128 objects
        {
            auto measure = [&] (const lt::Scene& sc, const juce::String& name)
            {
                auto s = make (engine, folder, name, sc, tone);
                const auto p = play (engine, *s.edit, *s.probe, 20.0);
                std::cout << "        " << lt::describe (sc).toStdString() << ": " << loadText (p).toStdString() << "; " << p.late << " late of " << p.callbacks << std::endl;
                return p;
            };
            lt::Scene points; points.objects = 128; points.sizedEvery = 0;
            lt::Scene sized; sized.objects = 128;
            const auto a = measure (points, "cpu-points");
            const auto b = measure (sized, "cpu-sized");

            // where the time goes on this machine (lane-soak-ci): the engine's fixed cost with no objects, and the scenes on
            // the device's thread alone (no helper threads to wake each block)
            {
                lt::Scene none; none.objects = 0;
                auto fixed = [&] (const juce::String& name)
                {
                    auto s = make (engine, folder, name, none, tone);
                    return play (engine, *s.edit, *s.probe, 10.0, false);
                };
                const int cpus = juce::SystemStats::getNumCpus(), defaultHelpers = tonkori::EngineBehaviour::helpersFor (cpus);
                const auto f = fixed ("cpu-empty");
                tonkori::EngineBehaviour::audioHelpers = 0;
                const auto f1 = fixed ("cpu-empty-1");
                const auto s1 = measure (soak, "cpu-soak-1");
                const auto p1 = measure (points, "cpu-points-1");
                const auto q1 = [&]
                {
                    auto s = make (engine, folder, "cpu-soak-quiet", soak, tone);
                    return play (engine, *s.edit, *s.probe, 20.0, true, false);
                }();
                tonkori::EngineBehaviour::audioHelpers = 1;
                const auto s2 = measure (soak, "cpu-soak-2");
                tonkori::EngineBehaviour::audioHelpers = std::max (0, cpus - 1);
                const auto sn = measure (soak, "cpu-soak-n");
                tonkori::EngineBehaviour::audioHelpers = -1;
                std::cout << "        the speaker bus alone (no objects): " << loadText (f).toStdString() << "; on the device's thread alone: " << loadText (f1).toStdString() << std::endl;
                std::cout << "        on the device's thread alone: 64 objects " << loadText (s1).toStdString() << "; 128 points " << loadText (p1).toStdString() << std::endl;
                std::cout << "        64 objects with 1 helper: " << loadText (s2).toStdString() << "; with " << (cpus - 1) << " (every core but the device's): "
                          << loadText (sn).toStdString() << std::endl;
                std::cout << "        64 objects on the device's thread alone, the message thread quiet (the engine's updates for the lanes "
                             "posted once, not every block): " << loadText (q1).toStdString() << std::endl;
                std::cout << "        this machine: " << cpus << " cores; the app's default is the device's thread and " << defaultHelpers << " helper(s)" << std::endl;
                // the device's thread alone, with the message thread quiet, keeps at most one core busy (run 119: 2.00 for
                // "the device's thread alone", as the engine's "minus one" wrapped round to every helper)
                check (f.flowed && f1.flowed && s1.flowed && p1.flowed && s2.flowed && sn.flowed && q1.flowed && s1.nonFinite == 0 && p1.nonFinite == 0
                        && q1.coresBusy < 1.25,
                       "Immersive CPU, where the time goes: the speaker bus alone " + loadText (f) + "; 64 objects on the device's thread alone " + loadText (s1)
                       + "; with the message thread quiet " + loadText (q1));
            }
            check (a.flowed && b.flowed && a.callbacks > 0 && b.callbacks > 0 && a.nonFinite == 0 && b.nonFinite == 0,
                   "Immersive CPU, 128 objects to 7.1.4 at 64 samples: points " + loadText (a) + "; every fourth with a size " + loadText (b));
            if (lt::haveBinaural)
            {
                lt::Scene bi = points; bi.binaural = true;
                const auto c = measure (bi, "cpu-binaural");
                check (c.flowed && c.callbacks > 0 && c.nonFinite == 0, "Immersive CPU, 128 objects to binaural (7.1.4 through the HRTFs) at 64 samples: " + loadText (c));
            }
            else std::cout << "        binaural: this build has no binaural monitor yet (phase 5); measured when it does" << std::endl;
        }
    }
}
