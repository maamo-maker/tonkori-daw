// Included by EngineSelfTest.cpp. Crash containment: a test plug-in that faults on demand
// (bad memory access, abort, exception) at each point the host calls into it, hosted by the
// engine like any third-party plug-in. The session must survive every one.

namespace crasht
{
    enum class Where { none, process, prepare, saveState, loadState, editor, construct, exception };

    struct Config
    {
        Where where = Where::none;
        int afterBlocks = 8;
        bool useAbort = false;
    };

    inline Config& config() { static Config c; return c; }
    inline std::atomic<int>& destroyed() { static std::atomic<int> n { 0 }; return n; }

    [[gnu::noinline]] inline void fault (bool useAbort)
    {
        if (useAbort) std::abort();
        volatile int* p = nullptr;
        *p = 42;                                  // SIGSEGV (SIGBUS on some Macs)
    }

    class CrashPlugin : public juce::AudioPluginInstance
    {
    public:
        CrashPlugin() : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo()))
        {
            if (config().where == Where::construct) fault (config().useAbort);
        }
        ~CrashPlugin() override { ++destroyed(); }

        const juce::String getName() const override { return "Crash Test"; }
        void prepareToPlay (double, int) override { if (config().where == Where::prepare) fault (config().useAbort); blocks = 0; }
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
        {
            if (++blocks > config().afterBlocks)
            {
                if (config().where == Where::process) { b.applyGain (1000.0f); fault (config().useAbort); }
                if (config().where == Where::exception) throw std::runtime_error ("plug-in bug");
            }
            b.applyGain (0.5f);                   // audible: -6 dB while it works
        }
        double getTailLengthSeconds() const override { return 0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override
        {
            if (config().where == Where::editor) fault (config().useAbort);
            return new juce::GenericAudioProcessorEditor (*this);
        }
        bool hasEditor() const override { return true; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock& m) override
        {
            if (config().where == Where::saveState) fault (config().useAbort);
            m.append ("crash-test-state", 16);
        }
        void setStateInformation (const void*, int) override { if (config().where == Where::loadState) fault (config().useAbort); }
        void fillInPluginDescription (juce::PluginDescription& d) const override
        {
            d.name = "Crash Test"; d.pluginFormatName = "CrashTest"; d.fileOrIdentifier = "crash-test"; d.uniqueId = 0x7e57;
            d.numInputChannels = 2; d.numOutputChannels = 2; d.manufacturerName = "Tonkori tests"; d.category = "Test";
        }

    private:
        int blocks = 0;
    };

    class Format : public juce::AudioPluginFormat
    {
    public:
        juce::String getName() const override { return "CrashTest"; }
        void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& out, const juce::String&) override;
        bool fileMightContainThisPluginType (const juce::String& f) override { return f == "crash-test"; }
        juce::String getNameOfPluginFromIdentifier (const juce::String&) override { return "Crash Test"; }
        bool pluginNeedsRescanning (const juce::PluginDescription&) override { return false; }
        bool doesPluginStillExist (const juce::PluginDescription&) override { return true; }
        bool canScanForPlugins() const override { return false; }
        bool isTrivialToScan() const override { return true; }
        juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return { "crash-test" }; }
        juce::FileSearchPath getDefaultLocationsToSearch() override { return {}; }
        bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }
        void createPluginInstance (const juce::PluginDescription&, double rate, int block, PluginCreationCallback cb) override
        {
            auto p = std::make_unique<CrashPlugin>();
            p->setRateAndBufferSizeDetails (rate, block);
            cb (std::move (p), {});
        }
    };

    inline juce::PluginDescription description()
    {
        juce::PluginDescription d;
        d.name = "Crash Test"; d.pluginFormatName = "CrashTest"; d.fileOrIdentifier = "crash-test"; d.uniqueId = 0x7e57;
        d.numInputChannels = 2; d.numOutputChannels = 2;
        return d;
    }

    inline void Format::findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& out, const juce::String&)
    {
        out.add (new juce::PluginDescription (description()));
    }

    // Recursion that can't be turned into a loop: overflows the stack.
    inline int (*volatile recurseFn) (int);
    [[gnu::noinline]] inline int recurse (int depth)
    {
        volatile char pad[4096];
        pad[0] = (char) depth;
        return recurseFn (depth + 1) + pad[0];
    }
}

static const char* const crashChildFlag = "--tonkori-crash-child";

/** The self-test relaunched as a child: faults in sequence on the main thread. */
static int crashChildMain()
{
    using namespace crasht;
    te::PluginCrashGuard::installHandlers();
    const bool segv = ! te::PluginCrashGuard::call ([] { fault (false); });
    const bool abrt = ! te::PluginCrashGuard::call ([] { fault (true); });
    stack_t ss {};
    sigaltstack (nullptr, &ss);
    std::cout << "bad access caught: " << segv << ", abort caught: " << abrt
              << ", still marked on the signal stack: " << ((ss.ss_flags & SS_ONSTACK) != 0 ? "yes" : "no") << std::endl;
    recurseFn = recurse;
    int got = 0;
    const bool overflow = ! te::PluginCrashGuard::call ([&got] { got = recurseFn (0); });
    std::cout << (overflow ? "overflow caught" : "overflow NOT caught") << std::endl;
    const bool after = ! te::PluginCrashGuard::call ([] { fault (false); });
    const bool fine = te::PluginCrashGuard::call ([] {});
    std::cout << "fault after overflow caught: " << after << ", normal call: " << fine << std::endl;
    return segv && abrt && overflow && after && fine ? 0 : 1;
}

static void crashGuardTests (te::Engine& engine, const juce::File& dir)
{
    using namespace crasht;
    te::PluginCrashGuard::installHandlers();
    static bool registered = false;
    if (! registered)
    {
        engine.getPluginManager().pluginFormatManager.addFormat (std::make_unique<crasht::Format>());
        engine.getPluginManager().knownPluginList.addType (description());
        registered = true;
    }

    int callbacks = 0;
    te::ExternalPlugin::crashCallback() = [&callbacks] (te::ExternalPlugin&) { ++callbacks; };
    auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

    // the guard itself: fast, and nested calls unwind to the right frame
    {
        const auto t0 = juce::Time::getHighResolutionTicks();
        int n = 0;
        for (int i = 0; i < 200000; ++i) te::PluginCrashGuard::call ([&n] { ++n; });
        const double ns = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1e9 / 200000.0;
        check (n == 200000 && ns < 400.0, "Crash guard costs " + juce::String (ns, 1) + " ns a call (it wraps every plug-in block)");
        bool inner = true, outer = te::PluginCrashGuard::call ([&inner] { inner = te::PluginCrashGuard::call ([] { fault (false); }); });
        check (! inner && outer, "A fault inside a nested guarded call returns to the inner guard; the outer one is untouched");
        check (! te::PluginCrashGuard::call ([] { throw std::runtime_error ("x"); }), "An exception escaping a plug-in is caught");

        // abort() (on the Mac it blocks every other signal first), then a bad access on the same thread
        const bool aborted = te::PluginCrashGuard::call ([] { fault (true); });
        const bool afterAbort = te::PluginCrashGuard::call ([] { fault (false); });
        sigset_t mask; pthread_sigmask (SIG_SETMASK, nullptr, &mask);
        check (! aborted && ! afterAbort && sigismember (&mask, SIGSEGV) == 0 && sigismember (&mask, SIGBUS) == 0,
               "After a plug-in aborts, faults on that thread are still caught (its signal mask is restored)");

        // Stack overflow, in a child process (if it weren't caught, it would end this test run):
        // a bad access, an abort, then the overflow, then another fault, all on one thread.
        juce::ChildProcess child;
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        const bool started = child.start (juce::StringArray { exe, crashChildFlag }, juce::ChildProcess::wantStdOut);
        const auto out = started ? child.readAllProcessOutput() : juce::String();
        const bool finished = started && child.waitForProcessToFinish (60000);
        const auto code = finished ? (int) child.getExitCode() : -1;
        check (code == 0 && out.contains ("overflow caught"),
               "A plug-in overflowing its stack is caught, after earlier faults on the same thread, and the thread carries on"
               + (code == 0 ? juce::String() : " (child exit " + juce::String (code) + ": " + out.trim().replace ("\n", " / ") + ")"));
    }

    // the safety net's pieces
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "quarantine-test"; o.filenameSuffix = ".settings"; o.folderName = dir.getFullPathName();
        juce::PropertiesFile props (dir.getChildFile ("q.settings"), o);
        tonkori::safety::Quarantine q (props);
        q.add ("VST3-Bad-1234", "Bad Synth", "crashed while processing audio (a bad memory access (SIGSEGV))");
        q.add ("AU-Other-99", "Other", "crashed while loading (an abort (SIGABRT))");
        q.add ("VST3-Bad-1234", "Bad Synth", "crashed while opening its editor (a trap (SIGTRAP))");
        juce::PropertiesFile reread (dir.getChildFile ("q.settings"), o);
        tonkori::safety::Quarantine q2 (reread);
        check (q2.entries().size() == 2 && q2.contains ("VST3-Bad-1234") && q2.find ("VST3-Bad-1234").contains ("opening its editor")
               && ! q2.contains ("VST3-Good-1"),
               "Crashed plug-ins are remembered across launches, one entry each, latest crash kept");
        q2.remove ("AU-Other-99");
        juce::PropertiesFile reread2 (dir.getChildFile ("q.settings"), o);
        check (! tonkori::safety::Quarantine (reread2).contains ("AU-Other-99"), "Loading one anyway clears it from the list");

        const auto session = dir.getChildFile ("Song.tki");
        check (tonkori::safety::autosaveFor (session) == dir.getChildFile ("Session File Backups/Song (autosave).tki"),
               "Autosaves go beside the backups, never over the session: Session File Backups/Song (autosave).tki");
        session.replaceWithText ("<EDIT/>");
        auto autosave = tonkori::safety::autosaveFor (session);
        autosave.getParentDirectory().createDirectory();
        autosave.replaceWithText ("<EDIT/>");
        autosave.setLastModificationTime (session.getLastModificationTime() + juce::RelativeTime::seconds (30));
        const bool newer = tonkori::safety::autosaveIsNewer (session);
        autosave.setLastModificationTime (session.getLastModificationTime() - juce::RelativeTime::seconds (30));
        check (newer && ! tonkori::safety::autosaveIsNewer (session), "Recovery is offered only when the autosave is newer than the saved session");

        const int keep = tonkori::safety::detail::numCrumbs;
        for (int i = 0; i < keep + 10; ++i) tonkori::safety::note ("action " + juce::String (i));
        const auto crumbs = tonkori::safety::recentActions();
        check (crumbs.size() == keep && crumbs[0].endsWith ("action 10") && crumbs[keep - 1].endsWith ("action " + juce::String (keep + 9)),
               "Breadcrumbs keep the last " + juce::String (keep) + " actions, oldest first");

        const auto report = dir.getChildFile ("crash report.txt");
        report.getFullPathName().copyToUTF8 (tonkori::safety::detail::reportPath, sizeof (tonkori::safety::detail::reportPath));
        juce::String ("Tonkori DAW test").copyToUTF8 (tonkori::safety::detail::versionText, sizeof (tonkori::safety::detail::versionText));
        tonkori::safety::writeCrashReport (SIGSEGV, nullptr, nullptr);
        const auto text = report.loadFileAsString();
        check (text.contains ("Tonkori DAW test") && text.contains ("Signal: " + juce::String (SIGSEGV)) && text.contains ("action " + juce::String (keep + 9))
               && text.contains ("Thread: main") && text.contains ("Stack (most recent call first):")
               && text.fromFirstOccurrenceOf ("Stack (most recent call first):", false, false).trim().isNotEmpty(),
               "Crash report: version, signal, thread, last actions and stack, written without allocating");
    }

    // a session with a tone, the crash plug-in on its track, rendered
    const double rate = 48000.0;
    auto tone = dir.getChildFile ("crash-tone.wav");
    {
        juce::AudioBuffer<float> b (2, (int) (2.0 * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate));
        writeWav (tone, b, rate, 32);
    }

    struct Case { const char* name; Where where; bool useAbort; };
    const Case cases[] {
        { "processing audio (bad memory access)", Where::process, false },
        { "processing audio (abort)", Where::process, true },
        { "processing audio (exception)", Where::exception, false },
        { "preparing to play", Where::prepare, false },
        { "saving its state", Where::saveState, false },
    };

    for (auto& cs : cases)
    {
        config() = { cs.where, 8, cs.useAbort };
        callbacks = 0;
        const int destroyedBefore = destroyed().load();
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("crash.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* track = te::getAudioTracks (*edit).getFirst();
        track->insertWaveClip ("tone", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);
        auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, description());
        track->pluginList.insertPlugin (plugin, 0, nullptr);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());

        bool saved = true;
        if (cs.where == Where::saveState)
        {
            ext->flushPluginStateToValueTree();
            te::EditFileOperations (*edit).save (false, true, false);
            saved = edit->state.toXmlString().isNotEmpty();
        }

        auto out = renderEdit (engine, *edit, dir.getChildFile ("crash-render.wav"), rate, 2.0);
        pump (200);
        const bool crashed = ext != nullptr && ext->hasCrashed();

        // after the crash the track plays on: the input passes unprocessed (0.25 peak, not 0.125)
        float lastPeak = 0;
        if (out.getNumSamples() > 0)
            lastPeak = out.getMagnitude (0, out.getNumSamples() - 4800, 4800);
        const bool passesThrough = cs.where == Where::saveState ? true : std::abs (lastPeak - 0.25f) < 0.02f;

        plugin->deleteFromParent();
        plugin = nullptr;
        edit = nullptr;
        pump (300);
        const bool leaked = destroyed().load() == destroyedBefore;      // never destroyed: it may hold locks

        check (crashed && callbacks == 1 && passesThrough && leaked && saved && out.getNumSamples() > 0,
               juce::String ("Plug-in crash while ") + cs.name + ": the session survives, the plug-in is switched off and reported once"
               + (cs.where == Where::saveState ? ", the session still saves" : ", audio passes through (peak " + juce::String (lastPeak, 3) + ")")
               + ", the dead instance is never destroyed");
    }

    // crashes on the message thread: opening the editor, and loading
    {
        config() = { Where::editor, 8, false };
        callbacks = 0;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("crash-ui.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto plugin = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, description());
        te::getAudioTracks (*edit).getFirst()->pluginList.insertPlugin (plugin, 0, nullptr);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        auto editor = plugin->createEditor();
        pump (100);
        check (ext->hasCrashed() && callbacks == 1 && ext->getAudioPluginInstance() == nullptr,
               "A plug-in crashing as its editor opens is switched off (the window just doesn't open)");
        editor = nullptr;
        plugin = nullptr;
        edit = nullptr;

        config() = { Where::construct, 8, false };
        callbacks = 0;
        edit = te::createEmptyEdit (engine, dir.getChildFile ("crash-load.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto p2 = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, description());
        te::getAudioTracks (*edit).getFirst()->pluginList.insertPlugin (p2, 0, nullptr);
        auto* e2 = dynamic_cast<te::ExternalPlugin*> (p2.get());
        pump (100);
        check (e2 != nullptr && e2->hasCrashed() && e2->getAudioPluginInstance() == nullptr && e2->getLoadError().contains ("crashed"),
               "A plug-in crashing while it loads stays unloaded: '" + (e2 ? e2->getLoadError() : juce::String()) + "'");
        p2 = nullptr;
        edit = nullptr;
    }

    // During playback, on a separate audio thread, as on a real rig: a plug-in is inserted while
    // playing, crashes after a moment, and playback carries on while clips move and plug-ins come and go.
    {
        const double liveRate = 48000.0;
        const int block = 512;
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        hosted.prepareToPlay (liveRate, block);
        pump (50);

        auto d = makeDcEdit (engine, dir, "crash-live", liveRate, 30.0, 0.5f);
        auto& transport = d.edit->getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (0_tp);
        transport.play (false);

        std::atomic<float> last { 0.0f };
        std::atomic<int> blocksDone { 0 };
        std::atomic<bool> stop { false };
        std::thread audio ([&]
        {
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            while (! stop.load())
            {
                buf.clear();
                hosted.processBlock (buf, midi);
                last.store (buf.getSample (0, block - 1));
                ++blocksDone;
                std::this_thread::sleep_for (std::chrono::microseconds (2000));
            }
        });

        auto waitUntil = [&] (std::function<bool()> cond, int ms)
        {
            for (int i = 0; i < ms / 5; ++i) { pump (5); if (cond()) return true; }
            return false;
        };

        const bool flowing = waitUntil ([&] { return std::abs (last.load() - 0.5f) < 1e-4f; }, 5000);

        config() = { Where::process, 150, false };
        callbacks = 0;
        auto* track = te::getAudioTracks (*d.edit).getFirst();
        auto plugin = d.edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, description());
        track->pluginList.insertPlugin (plugin, 0, nullptr);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin.get());
        const bool processing = waitUntil ([&] { return std::abs (last.load() - 0.25f) < 1e-4f; }, 5000);
        const bool crashed = waitUntil ([&] { return ext->hasCrashed() && callbacks == 1; }, 8000);
        const bool recovered = waitUntil ([&] { return std::abs (last.load() - 0.5f) < 1e-4f; }, 3000);

        // keep working while it plays: move the clip, add and remove a working plug-in, delete the dead one
        config() = {};
        d.clip->setStart (te::TimePosition::fromSeconds (0.25), false, true);
        auto good = d.edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, description());
        track->pluginList.insertPlugin (good, 1, nullptr);
        const bool goodRuns = waitUntil ([&] { return std::abs (last.load() - 0.25f) < 1e-4f; }, 5000);
        plugin->deleteFromParent();
        good->deleteFromParent();
        const int before = blocksDone.load();
        const bool stillRunning = waitUntil ([&] { return blocksDone.load() > before + 50 && std::abs (last.load() - 0.5f) < 1e-4f; }, 5000);

        stop = true;
        audio.join();
        transport.stop (false, true);
        plugin = nullptr;
        good = nullptr;
        d.edit = nullptr;
        pump (200);

        check (flowing && processing && crashed && recovered && goodRuns && stillRunning,
               "During playback on the audio thread: a plug-in inserted while playing crashes; the audio carries on unprocessed, "
               "clips still move and other plug-ins still load and play");
    }

    // Background recording while the audio device restarts (channel count and rate changing),
    // the audio thread never stopping: the ring is never reallocated under a block being written.
    {
        tonkori::bgrec::Recorder rec;
        tonkori::bgrec::Recorder::Settings st;
        st.folder = dir.getChildFile ("bgrec-race");
        st.minutesToKeep = 0.05;
        st.segmentSeconds = 1.0;
        rec.prepare (48000.0, 2);
        rec.startRecording (st);

        std::atomic<bool> stop { false };
        std::atomic<int> blocks { 0 };
        std::thread audio ([&]
        {
            std::vector<std::vector<float>> data (8, std::vector<float> (256, 0.25f));
            const float* ptrs[8];
            for (int c = 0; c < 8; ++c) ptrs[c] = data[(size_t) c].data();
            while (! stop.load())
            {
                rec.process (ptrs, 8, 256);
                ++blocks;
                std::this_thread::yield();
            }
        });

        const int channelCounts[] { 2, 8, 1, 6, 3, 8, 2 };
        for (int i = 0; i < 200; ++i)
            rec.prepare (i % 3 == 0 ? 44100.0 : 48000.0, channelCounts[i % 7]);

        const int before = blocks.load();
        juce::Thread::sleep (50);
        const bool stillRecording = rec.isRecording() && blocks.load() > before;
        stop = true;
        audio.join();
        rec.stopRecording();
        const auto segs = rec.getSegments();
        check (stillRecording && ! segs.empty() && segs.back().file.existsAsFile(),
               "Background recording survives 200 audio device restarts (1 to 8 channels) with the audio thread running");
    }

    // More inputs than JUCE's buffer writer takes (256): a MADI rig, or a device reporting many
    {
        tonkori::bgrec::Recorder rec;
        tonkori::bgrec::Recorder::Settings st;
        st.folder = dir.getChildFile ("bgrec-wide");
        st.folder.deleteRecursively();
        rec.prepare (48000.0, 300);
        rec.startRecording (st);
        std::vector<std::vector<float>> data (300, std::vector<float> (512, 0.1f));
        std::vector<const float*> ptrs;
        for (auto& d : data) ptrs.push_back (d.data());
        for (int b = 0; b < 200; ++b) rec.process (ptrs.data(), 300, 512);
        rec.flushNow();
        rec.stopRecording();
        int channels = 0;
        juce::int64 frames = 0;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (auto& seg : rec.getSegments())
            if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (seg.file)); r != nullptr)
            {
                channels = (int) r->numChannels;
                frames += r->lengthInSamples;
            }
        check (channels == 300 && frames == 200 * 512, "Background recording of 300 inputs writes every channel ("
               + juce::String (channels) + " channels, " + juce::String (frames) + " frames)");
    }

    // The drive filling: recording gives up its oldest history, then stops, and says so
    {
        tonkori::bgrec::Recorder rec;
        tonkori::bgrec::Recorder::Settings st;
        st.folder = dir.getChildFile ("bgrec-full");
        juce::String message;
        rec.onProblem = [&message] (const juce::String& m) { message = m; };
        rec.prepare (48000.0, 2);
        rec.startRecording (st);
        std::vector<float> d (512, 0.1f);
        const float* ptrs[2] { d.data(), d.data() };
        for (int b = 0; b < 50; ++b) rec.process (ptrs, 2, 512);
        rec.flushNow();
        const bool wasRecording = rec.isRecording();
        rec.testReserve = st.folder.getBytesFreeOnVolume() + (juce::int64) 1'000'000'000'000;   // the drive is "full"
        for (int i = 0; i < 300 && rec.isRecording(); ++i) { rec.process (ptrs, 2, 512); pump (10); }
        pump (100);
        rec.stopRecording();
        check (wasRecording && ! rec.isRecording() && message.contains ("stopped") && message.contains ("disk is nearly full"),
               "Background recording stops itself before the disk fills, and says why: \"" + message.upToFirstOccurrenceOf (".", true, false) + "\"");
    }

    config() = {};
    te::ExternalPlugin::crashCallback() = nullptr;
}
