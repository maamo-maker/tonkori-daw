// Included by EngineSelfTest.cpp after ImmersiveSoakTests.inc: group 79's cost tests (lane-soak-ci, Build 53). Written
// before the code. The soak on the Mac runner put 64 moving objects at a mean of 101% of a 64-sample block; these hold
// the cheaper object to what phase 3's evaluation gave, and count the work it does.
//
//   1. The object plug-in's audio loop: a float ramp over each grid step instead of a division and two checks per sample
//      per speaker. The same audio within 1e-6 of the signal's peak, every sample finite, at under 40% of the cost.
//   2. An object that has not moved since the last grid point keeps its gains: no render.
//   3. A moving object is rendered every 64 samples of session time (750 times a second at 48 kHz), not every 32.
//   4. The polar extent skips whole rows of virtual sources out of the extent's reach: the same gains bit for bit (the
//      comparison in ImmersiveSoakTests.inc covers it), at a fraction of the cost for an object a little inside the sphere.
//   5. The engine's threads (run 119: 2 cores busy and a 64-object block at 1.42 ms on the 3-core runner, with the
//      "device's thread alone" figures the same as the default's): the engine is asked for the device's thread plus its
//      helpers, never 0, and a machine with under 4 cores plays on the device's thread alone.
//   6. The message thread (run 119's 1.59 cores busy with no helper, the audio thread being 0.57 of them): an object copies
//      its lanes when a lane changes, not each time the engine writes a playing lane's value back to the object's state.
//   7. The audio thread's posts: while an object's lane plays, the engine marks its value for the message thread instead
//      of posting two async updates per parameter per block (engine patch 0025); the object hands the marked values on
//      at the interface's rate, and the last one arrives.
//   8. The extents' maths: one update of a moving object with a size costs at most 16 point objects' updates (it was 25
//      to 28 polar, 22 to 25 Cartesian): the polar weights from dot products, asin or acos only in the fade, and with
//      pw 6 the Cartesian sums by multiplication, not pow.
//   9. Clips at the device's rate are copied, not interpolated (engine patch 0026): the same samples bit for bit with the
//      interpolator, through a loop whose end falls inside a block, for less than a resampled clip costs. A block the
//      file cache missed (its 3 ms read timeout, in this unpaced playback) is left out and counted (run 151: one).

namespace immersivesoakcosttest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;

    constexpr double rate = 48000.0;
    constexpr double unityShare = 0.90;          // test 9's bound: a clip at the device's rate against a resampled one
                                                 // (the interpolator at both: 99 to 105% here; copied: 74 to 79%)
    constexpr double extentPoints = 16.0;        // test 8's bound: how many point objects' updates one with a size may cost
                                                 // (before: polar 25 to 28, Cartesian 22 to 25; here now 12 and 5)

    /** An object on its own track in a 7.1.4 session; `moving` gives it an orbit and a size that changes. */
    inline ie::ObjectPlugin* object (te::Engine& engine, std::unique_ptr<te::Edit>& e, const juce::String& name, bool cartesian, bool moving)
    {
        ie::registerTypes (engine);
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk-soakcost-" + name + ".tracktionedit");
        f.deleteFile();
        e = te::createEmptyEdit (engine, f);
        im::scene::setOutputLayout (*e, im::preset ("7.1.4"), nullptr);
        e->ensureNumberOfAudioTracks (1);
        im::ObjectMeta m;
        m.position.cartesian = cartesian;
        auto* obj = ie::makeObject (*e, *te::getAudioTracks (*e)[0], m, nullptr);
        if (obj == nullptr) return nullptr;
        if (moving)
            for (double s = 0; s <= 61.0; s += 0.25)
            {
                const double a = 2.0 * juce::MathConstants<double>::pi * s / 4.0;
                obj->xParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.9 * std::sin (a)), 0.0f, nullptr);
                obj->yParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.9 * std::cos (a)), 0.0f, nullptr);
                obj->sizeParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.1 + 0.1 * std::sin (a * 0.7)), 0.0f, nullptr);
            }
        else
        {
            obj->xParam->setParameter (0.4f, juce::dontSendNotification);
            obj->yParam->setParameter (0.7f, juce::dontSendNotification);
        }
        obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);          // its lanes copied
        return obj;
    }

    /** Plays `seconds` through the object in 64-sample blocks into `out` (12 channels), from a 1 kHz tone with an edge or two. */
    inline double play (ie::ObjectPlugin& obj, double seconds, juce::AudioBuffer<float>& out)
    {
        const int total = (int) (seconds * rate);
        out.setSize (12, total, false, true, true);
        out.clear();
        juce::AudioBuffer<float> buf (12, 64);
        double spent = 0;
        for (juce::int64 pos = 0; pos + 64 <= total; pos += 64)
        {
            buf.clear();
            for (int i = 0; i < 64; ++i)
            {
                const auto n = pos + i;
                float v = 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) n / rate);
                if (n == 4800) v = std::numeric_limits<float>::quiet_NaN();          // the edges: a NaN, an infinity, a denormal
                if (n == 4801) v = std::numeric_limits<float>::infinity();
                if (n == 4802) v = 1.0e-40f;
                buf.setSample (0, i, v);
            }
            te::PluginRenderContext rc (&buf, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (pos, rate), te::TimePosition::fromSamples (pos + 64, rate) }, true, false, false, false);
            const auto t0 = juce::Time::getHighResolutionTicks();
            obj.applyToBuffer (rc);
            spent += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            for (int c = 0; c < 12; ++c) out.copyFrom (c, (int) pos, buf, c, 0, 64);
        }
        return spent;
    }

    inline void tests (te::Engine& engine)
    {
        // 1. the loop: the same audio as phase 3's evaluation, for a moving Cartesian object with a size and a polar one
        {
            double worst = 0, peak = 0;
            bool finite = true;
            for (bool cartesian : { true, false })
            {
                std::unique_ptr<te::Edit> e;
                auto* obj = object (engine, e, cartesian ? "loop-cart" : "loop-polar", cartesian, true);
                if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
                juce::AudioBuffer<float> fast, ref;
                ie::ObjectPlugin::referenceEvaluation = true;
                play (*obj, 10.0, ref);
                ie::ObjectPlugin::referenceEvaluation = false;
                obj->baseClassDeinitialise();
                obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
                play (*obj, 10.0, fast);
                for (int c = 0; c < 12; ++c)
                {
                    peak = std::max (peak, (double) ref.getMagnitude (c, 0, ref.getNumSamples()));
                    for (int i = 0; i < ref.getNumSamples(); ++i)
                    {
                        const float a = fast.getSample (c, i), b = ref.getSample (c, i);
                        finite = finite && std::isfinite (a);
                        worst = std::max (worst, (double) std::abs (a - b));
                    }
                }
                obj->baseClassDeinitialise();
            }
            check (peak > 0.1 && worst <= 1e-6 * peak && finite,
                   "Immersive object cost: the faster audio loop plays what phase 3's evaluation plays, within 1e-6 of the peak ("
                   + juce::String (worst, 10) + " of " + juce::String (peak, 3) + "), Cartesian and polar, moving with a size; NaN, infinite and denormal input give finite samples");
        }

        // 1 (cost) and 2. a still object: the loop, and no render while it stays where it is
        {
            std::unique_ptr<te::Edit> e;
            auto* obj = object (engine, e, "still", true, false);
            if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
            juce::AudioBuffer<float> out;
            auto timed = [&] (bool reference, double seconds)
            {
                ie::ObjectPlugin::referenceEvaluation = reference;
                obj->baseClassDeinitialise();
                obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
                const double spent = play (*obj, seconds, out);
                ie::ObjectPlugin::referenceEvaluation = false;
                return spent;
            };
            const auto renders0 = obj->renders();
            timed (false, 20.0);
            const auto renders = obj->renders() - renders0;
            // the two take turns, and each is judged by its quickest turn: whatever else the machine does only ever adds time
            // (run 466: one pass of each, and the build Mac's other work fell on one of them)
            double refTime = 1e9, fastTime = 1e9;
            for (int turn = 0; turn < 5; ++turn)
            {
                refTime = std::min (refTime, timed (true, 20.0));
                fastTime = std::min (fastTime, timed (false, 20.0));
            }
            std::cout << "        a still object, 20 s at 64 samples: " << juce::String (fastTime * 1000.0, 2) << " ms (phase 3's evaluation "
                      << juce::String (refTime * 1000.0, 2) << " ms), " << renders << " renders" << std::endl;
            check (fastTime * 2.5 <= refTime,
                   "Immersive object cost: a still object costs under 40% of phase 3's evaluation (" + juce::String (refTime / std::max (1e-9, fastTime), 1) + " times less)");
            check (renders <= 2, "Immersive object cost: an object that does not move is rendered once, not every grid step (" + juce::String (renders) + " renders in 20 s)");
            obj->baseClassDeinitialise();
        }

        // 3. a moving object: rendered every 64 samples of session time
        {
            std::unique_ptr<te::Edit> e;
            auto* obj = object (engine, e, "grid", false, true);
            if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
            juce::AudioBuffer<float> out;
            const auto renders0 = obj->renders();
            play (*obj, 10.0, out);
            const auto renders = obj->renders() - renders0;
            check (renders >= 7500 && renders <= 7502 && ie::gridSamples == 64,
                   "Immersive object cost: a moving object is rendered every 64 samples (" + juce::String (renders) + " renders in 10 s; 7,500 expected)");
            obj->baseClassDeinitialise();
        }

        // 4. the polar extent's row skip, for objects a little inside the sphere (BS.2127 widens them towards the listener)
        {
            const im::render::ObjectRenderer r (im::preset ("7.1.4"));
            auto cost = [&r] (bool reference)
            {
                auto st = r.makeState();
                st->reference = reference;
                std::vector<double> g ((size_t) r.channels());
                im::ObjectMeta m;
                m.position.cartesian = false;
                double sink = 0;
                const int calls = 4000;
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (int i = 0; i < calls; ++i)
                {
                    m.position.azimuth = std::fmod (i * 0.1, 360.0) - 180.0;
                    m.position.elevation = 20.0 * std::sin (i * 0.003);
                    m.position.distance = 0.92 + 0.05 * std::sin (i * 0.01);
                    r.gains (m, *st, g.data());
                    sink += g[0];
                }
                const double us = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6 / calls;
                return sink > 1.0e300 ? 0.0 : us;
            };
            // the fastest of seven, interleaved, as group 79's comparison does: on a shared runner another process can
            // take the core in the middle of one timing, which only ever adds time (#68's run 264 read 4.6 times less
            // from one timing of each, where #31's runs read 8.3 and 10.2), so each path's fastest timing is its cost
            double full = 1.0e30, fast = 1.0e30;
            for (int rep = 0; rep < 7; ++rep)
            {
                full = std::min (full, cost (true));
                fast = std::min (fast, cost (false));
            }
            std::cout << "        a polar object a little inside the sphere, one render: " << juce::String (fast, 2) << " us (phase 2: " << juce::String (full, 2) << " us)" << std::endl;
            check (fast * 5.0 <= full, "Immersive object cost: an object a little inside the sphere renders at a fifth of phase 2's cost at most ("
                                       + juce::String (full / std::max (1e-9, fast), 1) + " times less)");
        }

        // 6. the lanes are copied when a lane changes, not when the engine writes a playing lane's value back to the
        //    plug-in's state (run 119's message thread: 64 objects copied their 4 lanes at every write-back, a core busy)
        {
            std::unique_ptr<te::Edit> e1, e2;
            auto* obj = object (engine, e1, "copies", false, true);
            auto* still = object (engine, e2, "copies-still", false, false);
            if (obj == nullptr || still == nullptr) check (false, "Immersive object cost: the objects for the lane copies are made");
            else
            {
                auto* mm = juce::MessageManager::getInstance();
                const auto c0 = obj->curveCopies();
                for (int i = 0; i < 400; ++i)          // the write-backs as the lanes play: X, Y, Z and Size on the plug-in's state
                {
                    const float v = (float) (0.5 * std::sin (i * 0.05));
                    obj->state.setProperty ("x", v, nullptr);
                    obj->state.setProperty ("y", -v, nullptr);
                    obj->state.setProperty ("z", i + 1 < 400 ? 0.5f * v : 0.0f, nullptr);
                    obj->state.setProperty ("size", 0.1f + 0.05f * v, nullptr);
                    if (i % 20 == 0) mm->runDispatchLoopUntil (2);
                }
                mm->runDispatchLoopUntil (50);
                const auto c1 = obj->curveCopies();
                // a lane edited: copied again, and the audio follows it (the lanes made still where the still object is)
                for (auto* p : { obj->xParam.get(), obj->yParam.get(), obj->sizeParam.get() }) p->getCurve().clear (nullptr);
                obj->xParam->getCurve().addPoint (te::TimePosition(), 0.4f, 0.0f, nullptr);
                obj->yParam->getCurve().addPoint (te::TimePosition(), 0.7f, 0.0f, nullptr);
                obj->sizeParam->getCurve().addPoint (te::TimePosition(), 0.0f, 0.0f, nullptr);
                mm->runDispatchLoopUntil (50);
                const auto c2 = obj->curveCopies();
                juce::AudioBuffer<float> a, b;
                play (*obj, 1.0, a);
                play (*still, 1.0, b);
                double diff = 0;
                for (int c = 0; c < 12; ++c)
                    for (int i = 0; i < a.getNumSamples(); ++i)
                        diff = std::max (diff, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
                std::cout << "        lane copies: " << (c1 - c0) << " for 1,600 write-backs, " << (c2 - c1) << " for a lane edited" << std::endl;
                check (c1 == c0, "Immersive object cost: the engine writing a playing lane's value back to the object (1,600 times) copies no lane ("
                                 + juce::String (c1 - c0) + " copies)");
                check (c2 > c1 && diff < 1.0e-6, "Immersive object cost: a lane edited is copied again, and the object plays the new lane ("
                                 + juce::String (c2 - c1) + " copies; " + juce::String (diff, 9) + " from the still object)");
            }
        }

        // 7. what the audio thread posts (run 119; here the 64-object block 22% cheaper with the message thread quiet):
        //    while an object's lane plays, its value reaches the message thread at the interface's rate (30 a second),
        //    not as two posts from the audio thread every block; the last value still arrives, in the parameter's state
        {
            std::unique_ptr<te::Edit> e;
            auto* obj = object (engine, e, "posts", false, true);
            struct Count : te::AutomatableParameter::Listener
            {
                int calls = 0;
                void curveHasChanged (te::AutomatableParameter&) override {}
                void currentValueChanged (te::AutomatableParameter&) override   { ++calls; }
            } count;
            if (obj == nullptr) check (false, "Immersive object cost: the object for the posts is made");
            else
            {
                obj->xParam->addListener (&count);
                auto* mm = juce::MessageManager::getInstance();
                const int blocks = 750;                         // a second of session time, played in real time on its own thread
                std::atomic<bool> done { false };
                std::thread audio ([obj, &done]
                {
                    juce::AudioBuffer<float> buf (12, 64);
                    using clock = std::chrono::steady_clock;
                    auto due = clock::now();
                    for (juce::int64 pos = 0; pos < (juce::int64) blocks * 64; pos += 64)
                    {
                        std::this_thread::sleep_until (due);
                        due += std::chrono::duration_cast<clock::duration> (std::chrono::duration<double> (64.0 / rate));
                        buf.clear();
                        te::PluginRenderContext rc (&buf, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (pos, rate), te::TimePosition::fromSamples (pos + 64, rate) }, true, false, false, false);
                        obj->applyToBufferWithAutomation (rc);
                    }
                    done = true;
                });
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                while (! done.load())
                    mm->runDispatchLoopUntil (5);               // the message thread runs as it does in the app
                audio.join();
                const double wall = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
                const int during = count.calls;
                // the last value arrives with the interface's next tick (30 a second). On a loaded build machine the message
                // thread runs late (#79's run 50805489360: 16 ticks in the second, and a fixed 150 ms wait looked before the
                // tick came), so the value is given up to 2 s to arrive, looked for every 10 ms, and the wait is reported; a
                // value that never arrives still fails
                float now = obj->xParam->getCurrentValue(), stored = (float) obj->state.getProperty ("x");
                double waited = 0.0;
                const double w0 = juce::Time::getMillisecondCounterHiRes();
                while (std::abs (now - stored) >= 1.0e-6f && waited < 2000.0)
                {
                    mm->runDispatchLoopUntil (10);
                    now = obj->xParam->getCurrentValue();
                    stored = (float) obj->state.getProperty ("x");
                    waited = juce::Time::getMillisecondCounterHiRes() - w0;
                }
                obj->xParam->removeListener (&count);
                const int allowed = blocks / 10;                // the interface's rate (30 a second), well under once a block
                                                                // (75 in the second; JUCE may run a due timer twice in a headless loop)
                std::cout << "        a lane playing " << blocks << " blocks in real time (" << juce::String (wall, 2) << " s): its value reached the message thread "
                          << during << " times (" << allowed << " allowed)" << std::endl;
                check (during > 0 && during <= allowed, "Immersive object cost: a playing lane's value reaches the message thread at the interface's rate, "
                                                       "not every block (" + juce::String (during) + " times in " + juce::String (blocks)
                                                       + " blocks; a tenth of them at most)");
                std::cout << "        its last value reached the parameter's state " << juce::String (waited, 0) << " ms after the lane stopped" << std::endl;
                check (std::abs (now - stored) < 1.0e-6f, "Immersive object cost: the lane's last value arrives in the parameter's state (parameter "
                                                         + juce::String (now, 6) + ", state " + juce::String (stored, 6) + ", within 2 s of the lane stopping)");
            }
        }

        // 8. the extents' maths (run 142: the sized objects over half the soak's instructions; pow, atan2, acos, asin):
        //    one update of a moving object with a size, against a moving point object's on the same machine
        {
            // The three are timed in turns, a round of each after the other, nine times, and each is judged by its quickest
            // round. Timed one after the other (each the best of three in a row), whatever the machine did during one
            // object's turn fell on that object alone: the Mac moving the test to a slower core, or the runner's other work,
            // gave polar 18.4 (run 435) where the same build had measured 14.3 (run 432) and 12 is the code's own figure.
            struct Kind
            {
                explicit Kind (int kind)                        // 0 a point, 1 a polar object 72 x 36 degrees, 2 a Cartesian one 0.2 a side
                    : r (im::preset ("7.1.4")), st (r.makeState()), g ((size_t) r.channels())
                {
                    m.position.cartesian = kind == 2;
                    if (kind == 1) { m.width = 72.0; m.height = 36.0; }
                    if (kind == 2) m.width = m.height = m.depth = 0.2;
                }
                double round (double& sink)                     // microseconds for one update, over 2000 moving ones
                {
                    const int calls = 2000;
                    const auto t0 = juce::Time::getHighResolutionTicks();
                    for (int i = 0; i < calls; ++i)
                    {
                        const double a = i * 0.002;
                        m.position.x = std::sin (a); m.position.y = std::cos (a); m.position.z = 0.3 * std::sin (a * 0.7);
                        m.position.azimuth = std::fmod (a * 57.0, 360.0) - 180.0; m.position.elevation = 30.0 * std::sin (a);
                        r.gains (m, *st, g.data());
                        sink += g[0];
                    }
                    return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6 / calls;
                }
                const im::render::ObjectRenderer r;
                std::unique_ptr<im::render::ObjectRenderer::State> st;
                std::vector<double> g;
                im::ObjectMeta m;
            };
            Kind kinds[3] { Kind (0), Kind (1), Kind (2) };
            double best[3] = { 1.0e9, 1.0e9, 1.0e9 }, sink = 0;
            for (int round = 0; round < 9; ++round)
                for (int k = 0; k < 3; ++k)                     // the order turns each round, so none is always first
                {
                    const int kind = (round + k) % 3;
                    best[kind] = std::min (best[kind], kinds[kind].round (sink));
                }
            if (sink > 1.0e300) best[0] = 0.0;                  // keeps the work from being optimised away
            const double point = best[0], polar = best[1], cartesian = best[2];
            std::cout << "        one update of a moving object on 7.1.4: a point " << juce::String (point, 2) << " us, polar 72 x 36 degrees "
                      << juce::String (polar, 2) << " us (" << juce::String (polar / point, 1) << " points), Cartesian 0.2 a side "
                      << juce::String (cartesian, 2) << " us (" << juce::String (cartesian / point, 1) << " points)" << std::endl;
            check (polar <= extentPoints * point && cartesian <= extentPoints * point,
                   "Immersive object cost: an object with a size updates at the cost of " + juce::String (extentPoints, 0) + " point objects at most "
                   "(polar " + juce::String (polar / point, 1) + ", Cartesian " + juce::String (cartesian / point, 1) + ")");
        }

        // 9. reading a clip at the device's rate (engine patch 0026; run 142's profile: the clips' Lagrange interpolation,
        //    12% of the soak's instructions, at ratio 1 where it gives the samples back as they are)
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk-soakcost-clips");
            dir.createDirectory();
            auto noise = [&dir, &engine] (const juce::String& name, double sr)
            {
                auto f = dir.getChildFile (name);
                f.deleteFile();
                juce::Random rnd (79);
                juce::AudioBuffer<float> b (1, (int) (3.0 * sr));
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * (rnd.nextFloat() * 2.0f - 1.0f));
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
                if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 32, {}, 0)); w != nullptr)
                {
                    os.release();
                    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
                engine.getAudioFileManager().forceFileUpdate (te::AudioFile (engine, f));     // the new file known before a clip reads it
                return f;
            };
            const auto at48 = noise ("noise-48k.wav", 48000.0), at44 = noise ("noise-44k.wav", 44100.0);

            auto& dm = engine.getDeviceManager();
            auto& hosted = dm.getHostedAudioDeviceInterface();
            const double oldRate = dm.getSampleRate();
            const int oldBlock = dm.getBlockSize();
            hosted.prepareToPlay (rate, 64);
            auto* mm = juce::MessageManager::getInstance();
            mm->runDispatchLoopUntil (100);                     // the device's new rate and block size taken up first

            // tracks of the clip, the first at -6 dB, looping over 2 s and 37 samples so that the loop's end falls inside a
            // block (short sections, the interpolator taking over and handing back)
            auto session = [&engine, &dir] (const juce::File& clip, int tracks, const juce::String& name)
            {
                auto f = dir.getChildFile (name + ".tracktionedit");
                f.deleteFile();
                auto e = te::createEmptyEdit (engine, f);
                e->ensureNumberOfAudioTracks (tracks);
                tonkori::EngineProfile::applyToEdit (*e);
                te::EditFileOperations (*e).save (true, true, false);
                for (auto* t : te::getAudioTracks (*e))
                    if (auto c = t->insertWaveClip ("noise", clip, { { {}, te::TimePosition::fromSeconds (3.0) }, {} }, false))
                        if (t == te::getAudioTracks (*e)[0]) c->setGainDB (-6.0f);
                auto& transport = e->getTransport();
                transport.setLoopRange ({ te::TimePosition::fromSeconds (0.25), te::TimePosition::fromSeconds (2.25) + te::TimeDuration::fromSamples (37, rate) });
                transport.looping = true;
                return e;
            };
            // plays `blocks` blocks unpaced after the clips sound; channel 0 into `out`; the time per block in microseconds
            auto playBlocks = [&] (te::Edit& e, int blocks, std::vector<float>* out)
            {
                auto& transport = e.getTransport();
                transport.ensureContextAllocated();
                transport.setPosition (te::TimePosition::fromSeconds (0.25));
                transport.play (false);
                juce::AudioBuffer<float> buf (2, 64);
                juce::MidiBuffer midi;
                bool sounding = false;
                for (int i = 0; i < 20000 && ! sounding; ++i)
                {
                    buf.clear();
                    hosted.processBlock (buf, midi);
                    if (i % 4 == 0) mm->runDispatchLoopUntil (1);
                    sounding = buf.getMagnitude (0, 0, 64) > 0.0f;
                }
                // the median block: a block whose read from the file cache waits (it spins for up to 3 ms while the
                // cache's thread maps the next section, which this unpaced playback outruns) costs 40 times a block's
                // work, and run 157's means put the copy above the interpolator (75.2 against 69.4 us) where run 151's
                // put it below (65.1 against 73.3); the median is the work
                std::vector<double> times;
                times.reserve ((size_t) blocks);
                for (int k = 0; k < blocks; ++k)
                {
                    buf.clear();
                    const auto t0 = juce::Time::getHighResolutionTicks();
                    hosted.processBlock (buf, midi);
                    times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0));
                    if (out != nullptr)
                    {
                        out->insert (out->end(), buf.getReadPointer (0), buf.getReadPointer (0) + 64);
                        // a capture, not a timing: let the file cache's thread keep up with this unpaced playback now
                        // and then, so fewer of its reads miss (outside the timed call, so no timing changes). Paced at the
                        // device's rate instead (PR #80's run 339), it still missed twice on the build Mac: pacing is not it
                        if (k % 16 == 15) juce::Thread::sleep (1);
                    }
                }
                transport.stop (false, false);
                mm->runDispatchLoopUntil (20);
                if (! sounding || times.empty()) return -1.0;
                std::nth_element (times.begin(), times.begin() + (long) times.size() / 2, times.end());
                return times[times.size() / 2] * 1.0e6;
            };

            // the same audio, bit for bit, with the copy and with the interpolator: two loops' worth of each (the loop is 2 s
            // and 37 samples), lined up where the copy's samples from 1,000 on recur in the interpolator's (each starts at its
            // first sounding block, which the graph's building moves), and compared over the whole overlap
            // The engine goes silent, and its playhead waits, while the processor load it measures is above a limit. This
            // unpaced playback has no real load, but one 3 ms wait for the file cache in a 1.3 ms block could pass the limit
            // for a few blocks: all that followed was then late against the other capture (main's run 452, by 192 samples; run
            // 50830536237 and PR #80's run 339 the same way). So the limit is lifted while the two captures are made.
            dm.setCpuLimitBeforeMuting (1.0e9);
            std::vector<float> copied, interpolated;
            {
                auto e = session (at48, 1, "clips-same");
                playBlocks (*e, 3200, &copied);
            }
            tonkori::EngineBehaviour::clipsCopiedAtUnity = false;
            {
                auto e = session (at48, 1, "clips-same-lagrange");
                playBlocks (*e, 3200, &interpolated);
            }
            tonkori::EngineBehaviour::clipsCopiedAtUnity = true;
            dm.setCpuLimitBeforeMuting (tonkori::EngineProfile::neverSilenced);        // as the app has it
            long shift = -1;
            if (copied.size() > 1064 && interpolated.size() > 64)
                for (size_t j = 0; j + 64 <= interpolated.size() && shift < 0; ++j)
                    if (std::equal (copied.begin() + 1000, copied.begin() + 1064, interpolated.begin() + (long) j))
                        shift = (long) j - 1000;
            // A block whose read from the file cache missed its 3 ms timeout (the playback here is unpaced, far faster
            // than real time, and on the 3-core runner the cache's thread can fall behind: run 151, one block of 6,400)
            // plays the clip as a fade to silence: over 2 ms since patch 0035, which is the whole of a 64-sample block. That
            // is the file cache, not the copy or the interpolator, so such a block (a run of 16 or more samples each within
            // 0.01 of the one before: a fade or a silence, which the noise never has) is left out in both captures,
            // with the block after it (faded in from that silence) and the block before it (the
            // interpolator reads ahead of what it plays, and the fade into the silence can begin there: #55's run 313
            // missed at copy block 1 and differed only at copy block 0), and counted.
            auto missed = [] (const std::vector<float>& v)
            {
                std::vector<bool> m (v.size() / 64 + 2, false);
                for (size_t b = 0; b * 64 + 64 <= v.size(); ++b)
                {
                    int run = 0, longest = 0;
                    for (size_t i = b * 64 + 1; i < b * 64 + 64; ++i) { run = std::abs (v[i] - v[i - 1]) < 0.01f ? run + 1 : 0; longest = std::max (longest, run); }
                    if (longest >= 16) { m[b] = true; m[b + 1] = true; if (b > 0) m[b - 1] = true; }
                }
                return m;
            };
            {
                // the search itself: a block that fades out and the one after it are found in noise of this level, and nothing else is
                juce::Random r (7);
                std::vector<float> noise (64 * 40);
                for (auto& s : noise) s = 0.5f * (r.nextFloat() - 0.5f);
                const auto clean = missed (noise);
                for (size_t i = 0; i < 64; ++i) noise[64 * 20 + i] = noise[64 * 20 - 1] * (float) (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * ((double) i + 0.5) / 64.0));
                const auto found = missed (noise);
                check (std::count (clean.begin(), clean.end(), true) == 0 && std::count (found.begin(), found.end(), true) == 3 && found[19] && found[20] && found[21],
                       "Immersive object cost: a block the file cache missed is found by its fade, and noise is never taken for one");
            }
            const auto missedCopy = missed (copied), missedLagrange = missed (interpolated);
            int misses = 0;
            juce::StringArray missedAt;
            for (size_t b = 0; b + 1 < missedCopy.size(); ++b)
                if (missedCopy[b] && (b == 0 || ! missedCopy[b - 1])) { ++misses; missedAt.add ("copy " + juce::String ((int) b)); }
            for (size_t b = 0; b + 1 < missedLagrange.size(); ++b)
                if (missedLagrange[b] && (b == 0 || ! missedLagrange[b - 1])) { ++misses; missedAt.add ("interpolated " + juce::String ((int) b)); }
            size_t compared = 0, differ = 0;
            juce::StringArray where;
            if (shift > -1000000)
                for (size_t i = 0; i < copied.size(); ++i)
                {
                    const long k = (long) i + shift;
                    if (k < 0 || k >= (long) interpolated.size()) continue;
                    if (missedCopy[i / 64] || missedLagrange[(size_t) k / 64]) continue;
                    ++compared;
                    if (copied[i] != interpolated[(size_t) k])
                    {
                        ++differ;
                        if (where.size() < 4) where.addIfNotAlreadyThere ("copy block " + juce::String ((int) (i / 64)) + ", interpolated block " + juce::String ((int) (k / 64)));
                    }
                }
            // What follows the first difference (main's run 50830536237 and PR #80's run 339 differed from three blocks after
            // a miss to the end, through later loop wraps, which a miss alone cannot do: the block after a miss reads the
            // file afresh). Where the copy's samples two blocks on are found in the interpolated capture, and elsewhere in
            // the copy (one loop away is the loop repeating), with both blocks' peaks: a shift means the playback after the
            // miss moved in time; nowhere means it played something else. The check below is unchanged
            juce::String after;
            if (differ > 0)
            {
                constexpr long none = std::numeric_limits<long>::min();
                size_t first = copied.size();
                for (size_t i = 0; i < copied.size() && first == copied.size(); ++i)
                {
                    const long k = (long) i + shift;
                    if (k >= 0 && k < (long) interpolated.size() && ! missedCopy[i / 64] && ! missedLagrange[(size_t) k / 64] && copied[i] != interpolated[(size_t) k])
                        first = i;
                }
                const size_t at = (first / 64 + 2) * 64;
                if (at + 64 <= copied.size() && (long) at + shift >= 0 && (long) at + shift + 64 <= (long) interpolated.size())
                {
                    auto findIn = [&] (const std::vector<float>& v, bool skipSelf)
                    {
                        for (size_t j = 0; j + 64 <= v.size(); ++j)
                            if (! (skipSelf && j == at) && std::equal (copied.begin() + (long) at, copied.begin() + (long) at + 64, v.begin() + (long) j))
                                return (long) j - (long) at;
                        return none;
                    };
                    auto blockPeak = [] (const std::vector<float>& v, size_t from)
                    {
                        float p = 0.0f;
                        for (size_t i = from; i < from + 64; ++i) p = std::max (p, std::abs (v[i]));
                        return p;
                    };
                    // a shift as the nearest one within the loop (2 s and 37 samples): the first match may be a pass earlier
                    const long loopLen = 2 * 48000 + 37;
                    auto inLoop = [loopLen] (long d) { d %= loopLen; if (d > loopLen / 2) d -= loopLen; if (d < -loopLen / 2) d += loopLen; return d; };
                    const long inLagrange = findIn (interpolated, false), inCopy = findIn (copied, true);
                    after << "; from copy sample " << (int) first << " on: copy block " << (int) (at / 64) << " (peak " << juce::String (blockPeak (copied, at), 3)
                          << ", the interpolated block it is aligned with " << juce::String (blockPeak (interpolated, (size_t) ((long) at + shift)), 3) << ") is in the interpolated capture "
                          << (inLagrange == none ? juce::String ("nowhere") : juce::String (inLoop (inLagrange - shift)) + " samples from where it is aligned")
                          << ", and in the copy " << (inCopy == none ? juce::String ("nowhere else") : juce::String (inLoop (inCopy)) + " samples from where it repeats")
                          << " (shifts within the loop of 96,037 samples)";
                }
            }
            double peak = 0;
            for (auto v : copied) peak = std::max (peak, (double) std::abs (v));
            std::cout << "        copy against interpolation: aligned at " << shift << " samples; " << misses << " block(s) the file cache missed, left out"
                      << (missedAt.isEmpty() ? juce::String() : " (" + missedAt.joinIntoString (", ") + ")")
                      << (where.isEmpty() ? juce::String() : "; differences at " + where.joinIntoString ("; ")) << after << std::endl;
            check (shift > -1000000 && compared >= 96037 && differ == 0 && peak > 0.1 && misses <= 8,
                   "Immersive object cost: a clip at the device's rate plays the same samples copied as interpolated, bit for bit, through a loop "
                   "whose end falls inside a block (" + juce::String ((int) compared) + " samples compared, " + juce::String ((int) differ) + " differ, peak "
                   + juce::String (peak, 3) + "; " + juce::String (misses) + " block(s) the file cache missed, 8 allowed)");

            // its cost against a clip that is resampled (44.1 kHz on 48 kHz), 64 tracks each: the median block, the best of
            // four rounds (run 151 had 88.9% against 90% from the mean of two; run 157, the mean of four, 108%: on the
            // runner the file cache's waits, not the reading, set the mean). Each side's best round is its cost with the
            // least of the machine's other work in it; over the limit after four, eight more look for that (run 556: 91%,
            // where the five runs before it had 76 to 84, with five of these machines at work at once); and over it after twelve,
            // twelve more with ten seconds between (2 Jan: 94% and 86% of the same commit)
            double unity = 1.0e9, resampled = 1.0e9;
            for (int round = 0; round < 4 || (round < 24 && unity > unityShare * resampled); ++round)
            {
                if (round >= 12) juce::Thread::sleep (10000);
                { auto e = session (at48, 64, "clips-48"); unity = std::min (unity, playBlocks (*e, 1500, nullptr)); }
                { auto e = session (at44, 64, "clips-44"); resampled = std::min (resampled, playBlocks (*e, 1500, nullptr)); }
            }
            hosted.prepareToPlay (oldRate > 0 ? oldRate : 48000.0, oldBlock > 0 ? oldBlock : 512);
            std::cout << "        64 clips, the median block: at the device's rate " << juce::String (unity, 1) << " us, resampled " << juce::String (resampled, 1) << " us" << std::endl;
            check (unity > 0 && resampled > 0 && unity <= unityShare * resampled,
                   "Immersive object cost: 64 clips at the device's rate cost under " + juce::String (unityShare * 100.0, 0) + "% of 64 resampled ("
                   + juce::String (100.0 * unity / std::max (1e-9, resampled), 0) + "%)");
        }

        // 5. the engine's threads (run 119): the engine plays its graph on getNumberOfCPUsToUseForAudio() threads, the
        //    device's own and helpers, and takes the device's thread off in a size_t, so 0 wrapped round to every core but
        //    one (the soak's "device's thread alone" kept 2 helpers). Under 4 cores the device's thread works alone.
        {
            using B = tonkori::EngineBehaviour;
            const int was = B::audioHelpers.load();
            bool contract = true;
            for (int h : { 0, 1, 2, 7 })
            {
                B::audioHelpers = h;
                contract = contract && engine.getEngineBehaviour().getNumberOfCPUsToUseForAudio() == h + 1;
            }
            B::audioHelpers = -1;
            const int cpus = juce::SystemStats::getNumCpus();
            contract = contract && engine.getEngineBehaviour().getNumberOfCPUsToUseForAudio() == B::helpersFor (cpus) + 1;
            B::audioHelpers = was;
            check (contract, "Immersive engine threads: the engine is asked for the device's thread plus its helpers (1 with no helper), "
                             "so the engine's own \"minus one\" never wraps round to every core");
            check (B::helpersFor (1) == 0 && B::helpersFor (2) == 0 && B::helpersFor (3) == 0
                    && B::helpersFor (4) == 3 && B::helpersFor (10) == 9 && B::helpersFor (24) == 23,
                   "Immersive engine threads: under 4 cores the device's thread works alone (the 3-core Mac runner); from 4, every core "
                   "but the device's has a helper (this machine: " + juce::String (cpus) + " cores, "
                   + juce::String (B::helpersFor (cpus)) + " helpers)");
        }
    }
}
