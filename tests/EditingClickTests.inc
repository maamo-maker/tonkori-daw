// Included by EngineSelfTest.cpp. No click while editing (group 236): the owner, 20 Dec, "When I switch tools while
// editing there is an audible click. Fix this." The tools robot (--robot tools) found where it came from, on Build 81:
// choosing a tool is silent, but an edit to the clip being heard dropped its sound for 5 to 20 ms (two edits in three,
// -10 dB), and a jump of the playhead and a stop cut the sound in mid-wave (-31 to -44 dB).
//
//   A pure tone of 441.7 Hz plays from the engine's own device on a thread of its own, at the pace of a sound card. A
//   pure tone obeys x[n] = 2 cos(w) x[n-1] - x[n-2]; what breaks that is a click, by the size of the step in it.

namespace editingclicktest
{
    static constexpr double rate = 48000.0, hz = 441.7, level = 0.3;
    static constexpr int block = 256;

    /** Plays the session as a sound card would, on its own thread, and keeps what came out. */
    struct Card : juce::Thread
    {
        Card (te::HostedAudioDeviceInterface& h) : Thread ("test sound card"), hosted (h), out (48000 * 90)
        {
            // as a sound card's own thread is: the system keeps its time for it. (An ordinary thread's short sleeps can be
            // drawn out by the system, on the Mac by more than 45 ms, as soon as nothing plays)
            if (! startRealtimeThread (RealtimeOptions().withApproximateAudioProcessingTime (block, rate))) startThread (Priority::highest);
        }
        ~Card() override { stopThread (2000); }
        void run() override
        {
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double next = juce::Time::getMillisecondCounterHiRes();
            last = next;
            while (! threadShouldExit())
            {
                const double began = juce::Time::getMillisecondCounterHiRes();
                if (began - last.load() > gap.load()) gap.store (began - last.load());
                last.store (began);
                buf.clear();
                hosted.processBlock (buf, midi);
                int k = written.load();
                for (int i = 0; i < block && k < (int) out.size(); ++i) out[(size_t) k++] = buf.getSample (0, i);
                written.store (k);
                next += block * 1000.0 / rate;
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (next > now) std::this_thread::sleep_for (std::chrono::microseconds ((juce::int64) ((next - now) * 1000.0)));
                else next = now;
            }
        }
        te::HostedAudioDeviceInterface& hosted;
        std::vector<float> out;
        std::atomic<int> written { 0 };
        std::atomic<double> gap { 0.0 }, last { 0.0 };        // the longest wait between two of its blocks since this was last cleared, in ms; when the last one began
        double longestWait() const { return std::max (gap.load(), juce::Time::getMillisecondCounterHiRes() - last.load()); }        // (the one it is in counted)
    };

    /** The largest step out of the tone between two samples of what was kept. */
    inline double worstStep (const std::vector<float>& x, int from, int to)
    {
        const double c = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * hz / rate);
        double w = 0.0;
        for (int i = std::max (2, from); i < to; ++i) w = std::max (w, std::abs ((double) x[(size_t) i] - c * x[(size_t) i - 1] + x[(size_t) i - 2]));
        return w;
    }
    inline juce::String db (double v) { return juce::String (juce::Decibels::gainToDecibels (v, -200.0), 1) + " dB"; }
    inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** Something else on the sound card's thread, that takes its time. */
    struct Busy : juce::AudioIODeviceCallback
    {
        std::atomic<int> once { 0 }, every { 0 };                    // ms: in the next block, and in each
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
            if (const int m = std::max (once.exchange (0), every.load()); m > 0) std::this_thread::sleep_for (std::chrono::milliseconds (m));
        }
        void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
        void audioDeviceStopped() override {}
    };

    /** The session is built again after most edits, and handed to the sound card's thread while it plays. The player looked to its
        threads first, under the lock its block needs, though they were all there: a block that came at that moment was left out
        whole. The moment is short unless the app is held up in it, as it is on a busy machine; here it is 2 ms long (engine
        patch 0044). */
    inline void handedOverTests()
    {
        namespace tg = tracktion::graph;
        struct One : tg::Node
        {
            tg::NodeProperties getNodeProperties() override { tg::NodeProperties p; p.hasAudio = true; p.numberOfChannels = 1; return p; }
            bool isReadyToProcess() override { return true; }
            void process (ProcessContext& pc) override
            {
                auto v = pc.buffers.audio;
                for (choc::buffer::FrameCount i = 0; i < v.getNumFrames(); ++i) v.getSample (0, i) = 1.0;
            }
        };
        struct Pool : tg::LockFreeMultiThreadedNodePlayer::ThreadPool
        {
            using ThreadPool::ThreadPool;
            void createThreads (size_t, juce::AudioWorkgroup) override { std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
            void clearThreads() override                                { signalShouldExit(); }
            void signalOne() override {}
            void signal (int) override {}
            void signalAll() override {}
            void waitForFinalNode() override {}
        };
        tg::LockFreeMultiThreadedNodePlayer player ([] (auto& p) { return std::make_unique<Pool> (p); });
        player.setNode (std::make_unique<One>(), 48000.0, 64);
        std::atomic<bool> stop { false };
        std::atomic<int> played { 0 }, leftOut { 0 };
        std::thread card ([&]
        {
            juce::AudioBuffer<tg::AudioSampleType> out (1, 64);
            te::MidiMessageArray midi;
            for (juce::int64 at = 0; ! stop; at += 64)
            {
                out.clear();
                midi.clear();
                tg::Node::ProcessContext pc { 64u, { at, at + 64 }, { tg::toBufferView (out), midi } };
                player.process (pc);
                ++(out.getSample (0, 0) == 1.0 ? played : leftOut);
                std::this_thread::sleep_for (std::chrono::microseconds (300));
            }
        });
        while (played < 20) std::this_thread::yield();
        for (int i = 0; i < 100; ++i) { player.setNode (std::make_unique<One>(), 48000.0, 64); std::this_thread::sleep_for (std::chrono::milliseconds (2)); }
        stop = true;
        card.join();
        check (leftOut == 0, "No click: the session built again a hundred times while it plays leaves no block out (" + juce::String (leftOut.load()) + " of " + juce::String (played + leftOut) + ")");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        handedOverTests();
        const auto folder = dir.getChildFile ("editing-click");
        folder.deleteRecursively();
        folder.createDirectory();
        // -56.5 dBFS, under a tone at -10 dBFS. The 2 ms fade of a jump, a raised cosine, bends this tone by -65 dB (-58
        // through the live stretcher); the clicks measured -31 to -44 dB and the dropouts -10 to -29
        const double limit = 0.0015;

        auto edit = newEdit (engine, folder, "editing-click", 2);
        auto tracks = te::getAudioTracks (*edit);
        juce::AudioBuffer<float> tone (2, (int) (rate * 60.0));
        for (int i = 0; i < tone.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) tone.setSample (c, i, (float) (level * std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / rate)));
        const auto file = folder.getChildFile ("steady.wav");
        writeWav (file, tone, rate, 32);
        auto clip = tracks[0]->insertWaveClip ("Steady", file, { { 0_tp, te::TimePosition::fromSeconds (60.0) }, {} }, false);
        if (clip == nullptr) { check (false, "Editing clicks: the clip was made"); return; }
        recordfromtest::prepareDevice (engine, *edit);
        engine.getDeviceManager().getHostedAudioDeviceInterface().prepareToPlay (rate, block);
        pump (100);
        edit->getTransport().ensureContextAllocated (true);
        recordfromtest::settle (*edit);

        auto& transport = edit->getTransport();
        transport.looping = false;
        auto* um = &edit->getUndoManager();
        juce::ignoreUnused (um);

        for (const bool proxy : { true, false })
        {
            clip->setUsesProxy (proxy);
            recordfromtest::settle (*edit);
            const juce::String kind = proxy ? "a plain clip" : "a clip played through the live stretcher";
            Card card (engine.getDeviceManager().getHostedAudioDeviceInterface());

            auto play = [&] (double from)
            {
                transport.setPosition (te::TimePosition::fromSeconds (from));
                transport.play (false);
                pump (400);
            };
            /** Does something while it plays; the largest step in the third of a second from then. */
            auto during = [&] (std::function<void()> act)
            {
                const int from = card.written.load();
                act();
                pump (330);
                return worstStep (card.out, from, card.written.load());
            };

            // first the sound with nothing done to it, which has to be steady before anything is judged by it. A read that the
            // disk answers late leaves a hole of silence (run 474's second try: one, half a second after Play, in the first
            // passage of all): it is told, and the passage is heard again. The edits below get no second chance: a hole after
            // an edit is the very fault this is about.
            play (5.0);
            double nothing = 0.0;
            juce::String unsteady;
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                const int from = card.written.load();
                nothing = during ([] {});
                if (nothing < limit) break;
                int longest = 0, run = 0, at = 0;
                for (int i = from; i < card.written.load(); ++i) { run = card.out[(size_t) i] == 0.0f ? run + 1 : 0; if (run > longest) { longest = run; at = i - run + 1 - from; } }
                unsteady << "; not steady at first: " << db (nothing) << ", a hole of " << longest << " samples, " << at << " into the passage, the card's longest wait " << juce::String (card.longestWait(), 1) << " ms";
                card.gap = 0.0;
            }

            // a busy moment: one block takes 60 ms of its 5.3, then one takes 400. The next ones are in time, and are heard. (The
            // engine silenced them, cut off in mid-wave, for as long as its smoothed load was over 98 %: EngineProfile.h). Then every block takes three
            // times its own time for a second, and none is left out either
            {
                Busy busy;
                auto& adm = engine.getDeviceManager().deviceManager;
                adm.addAudioCallback (&busy);
                pump (100);
                juce::StringArray steps;
                double worst = 0.0;
                for (const int ms : { 60, 400 })
                {
                    const int from = card.written.load();
                    busy.once = ms;
                    pump (ms + 500);
                    const double step = worstStep (card.out, from, card.written.load());
                    worst = std::max (worst, step);
                    steps.add (juce::String (ms) + " ms: " + db (step));
                }
                {
                    const int from = card.written.load();
                    busy.every = 16;
                    pump (1000);
                    busy.every = 0;
                    pump (300);
                    const double step = worstStep (card.out, from, card.written.load());
                    worst = std::max (worst, step);
                    steps.add ("16 ms in each for a second: " + db (step));
                }
                check (worst < limit && busy.once == 0, "No click: a busy moment on the sound card's thread silences nothing after it: " + kind + " (the largest step, " + steps.joinIntoString (", ") + ")");

                adm.removeAudioCallback (&busy);
                pump (300);
            }

            // edits to the clip that is heard, far from the playhead
            double edits = 0.0; int clicked = 0, trimmed = 0;
            for (int round = 0; round < 8; ++round)
            {
                const double a = during ([&] { clip->setFadeOut (te::TimeDuration::fromSeconds (0.5 + 0.1 * round)); });
                const double b = during ([&] { clip->setEnd (te::TimePosition::fromSeconds (58.0 - 0.25 * round), true); });     // (true: trimmed, not moved)
                for (double v : { a, b }) { edits = std::max (edits, v); if (v > limit) ++clicked; }
                if (std::abs (clip->getPosition().getEnd().inSeconds() - (58.0 - 0.25 * round)) < 1.0e-6 && clip->getPosition().getStart() == 0_tp) ++trimmed;
            }
            check (nothing < limit && edits < limit && trimmed == 8,
                   "No click: " + kind + " trimmed and faded at its end while it is heard: the sound carries on (16 edits, " + juce::String (clicked)
                       + " clicked, the largest step " + db (edits) + "; nothing done " + db (nothing) + unsteady + ")");

            // jumps: inside the clip, out of it, and back
            double jumps = 0.0;
            for (double to : { 12.345, 21.237, 7.111, 33.931 })
                jumps = std::max (jumps, during ([&] { transport.setPosition (te::TimePosition::fromSeconds (to)); }));
            const double away = during ([&] { transport.setPosition (te::TimePosition::fromSeconds (70.0)); });
            const int quietFrom = card.written.load() - 2048;
            float still = 0.0f;
            for (int i = quietFrom; i < quietFrom + 2048; ++i) still = std::max (still, std::abs (card.out[(size_t) i]));
            const double back = during ([&] { transport.setPosition (te::TimePosition::fromSeconds (14.777)); });
            check (jumps < limit && away < limit && back < limit && still == 0.0f,
                   "No click: the playhead sent elsewhere while playing " + kind + " (within it " + db (jumps) + ", out of it " + db (away) + ", back into it " + db (back) + ")");

            // after a jump the sound is the one at the new place, to the sample: the playhead and the tone agree
            {
                const int k = card.written.load() - 4096;
                double sn = 0, cs = 0;
                for (int i = 0; i < 2048; ++i)
                {
                    const double ph = 2.0 * juce::MathConstants<double>::pi * hz * i / rate;
                    sn += card.out[(size_t) (k + i)] * std::sin (ph); cs += card.out[(size_t) (k + i)] * std::cos (ph);
                }
                const double amp = 2.0 * std::sqrt (sn * sn + cs * cs) / 2048.0;
                check (std::abs (amp - level) < 0.01, "No click: after the jumps the tone is back at its level (" + juce::String (amp, 3) + ")");
            }

            // stop, and play from the middle
            // (a stop waits 60 ms at most for the block that fades out: a card that has stalled for as long has dropped out
            // already, so a stop during such a stall says nothing and is done again. Run 456: the build Mac stood still)
            double stops = 0.0, plays = 0.0, waited = 0.0;
            int stalled = 0;
            for (int i = 0; i < 4; ++i)
            {
                card.gap = 0.0;
                double wait = 0.0;                    // while the stop waited for its last block; what the card does afterwards is silence
                const double stop = during ([&] { transport.stop (false, false); wait = card.longestWait(); transport.setPosition (te::TimePosition::fromSeconds (i % 2 == 0 ? 70.0 : 3.0)); });
                const bool stopped = ! transport.isPlaying();
                if (wait > 45.0 && stalled < 12) { ++stalled; --i; play (9.0); continue; }
                waited = std::max (waited, wait);
                stops = std::max (stops, stop);
                plays = std::max (plays, during ([&] { transport.setPosition (te::TimePosition::fromSeconds (9.731 + i)); transport.play (false); }));
                if (! stopped) stops = 1.0;
            }
            check (stops < limit && plays < limit, "No click: Stop, with the playhead sent back as the app does, and Play from the middle of " + kind
                       + " (stop " + db (stops) + ", its last block at most " + juce::String (waited, 1) + " ms after the one before; play " + db (plays) + (stalled > 0 ? "; " + juce::String (stalled) + " done again, the card having stalled" : juce::String()) + ")");

            // audio that is late: the file let go of while it plays; a gap no code can fill, but it must come back faded in
            const double late = during ([&] { engine.getAudioFileManager().releaseFile (te::AudioFile (engine, file)); });
            check (late < 0.03, "No click: sound that was late from the disk comes back faded in, not all at once: " + kind + " (the largest step " + db (late) + ", at most -30.5 dB)");

            transport.stop (false, false);
            pump (100);
        }

        // played from its very start, a clip's first transient is whole
        {
            juce::AudioBuffer<float> hit (2, (int) rate);
            for (int i = 0; i < hit.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) hit.setSample (c, i, 0.5f * std::exp (-(float) i / 2000.0f));
            const auto hitFile = folder.getChildFile ("hit.wav");
            writeWav (hitFile, hit, rate, 32);
            auto* second = tracks[1];
            second->insertWaveClip ("Hit", hitFile, { { te::TimePosition::fromSeconds (80.0), te::TimePosition::fromSeconds (81.0) }, {} }, false);
            recordfromtest::settle (*edit);
            Card card (engine.getDeviceManager().getHostedAudioDeviceInterface());
            pump (100);
            float first = 0.0f;
            for (int go = 0; go < 2; ++go)
            {
                transport.setPosition (te::TimePosition::fromSeconds (80.0));
                pump (100);
                const int from = card.written.load();
                transport.play (false);
                pump (200);
                first = 0.0f;
                for (int i = from; i < card.written.load(); ++i) if (card.out[(size_t) i] != 0.0f) { first = card.out[(size_t) i]; break; }
                transport.stop (false, false);
                pump (100);
            }
            check (std::abs (first - 0.5f) < 0.01f, "No click: played from a clip's very start, its first sample is whole (" + juce::String (first, 3) + " of 0.500)");
        }
        edit->getTransport().freePlaybackContext();
    }
}
