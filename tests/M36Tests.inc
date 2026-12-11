// Included by EngineSelfTest.cpp. Build 46: plug-ins in a process of their own.
//   The helper is this test program itself (as the app is its own helper). A Tonkori processor hosted in the
//   helper must sound as it does in this process, to the sample; its parameters must go both ways; its settings
//   must come back; in a session it must render like any insert; and a crash or a hang in the helper must leave
//   this process playing, the sound passing through, and Restart must bring the plug-in back with its settings.
// Build 47: on the build Mac the first of these failed in build 46 ("the helper did not answer"): the test
//   program, as a helper, left as soon as it had connected (EngineSelfTest.cpp, main). Since then a check that
//   fails here prints what the host and its helpers wrote, a hung helper's process must be gone for good, a long
//   message must go through a file, and on a Mac one of Apple's Audio Units is hosted in a helper too.

#include "ui/PluginMenu.h"

namespace sandboxtest
{
    using namespace fxt;
    using newfx::f1; using newfx::f2;
    namespace sb = tonkori::sandbox;

    inline juce::PluginDescription descOf (const char* id)
    {
        juce::PluginDescription d;
        fx::create (id)->fillInPluginDescription (d);
        return d;
    }

    inline float maxDiffOf (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float m = 0.0f;
        for (int c = 0; c < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++c)
            for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i) m = juce::jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }

    inline juce::RangedAudioParameter* paramOf (juce::AudioProcessor& p, const juce::String& id)
    {
        for (auto* prm : p.getParameters())
            if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm); h != nullptr && h->getParameterID() == id)
                return dynamic_cast<juce::RangedAudioParameter*> (prm);
        return nullptr;
    }
    inline juce::HostedAudioProcessorParameter* hostedOf (juce::AudioProcessor& p, const juce::String& id)
    {
        for (auto* prm : p.getParameters())
            if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm); h != nullptr && h->getParameterID() == id) return h;
        return nullptr;
    }

    /** A stand-in for Tonkori that dies without a word (as in a crash, or when it is force-quit) while the plug-in
        in its helper hangs: this test program, started with this flag. It writes its helper's process id to a file
        first. The helper is then nobody's, and must leave by itself. */
    inline const char* const orphanParentFlag = "--tonkori-orphan-parent";
    inline int orphanParentMain (const juce::String& pidFile)
    {
       #if TONKORI_SANDBOX
        ::setenv ("TONKORI_SANDBOX_TEST", "1", 1);
        juce::String error;
        auto remote = sb::RemoteInstance::create (descOf ("dyn.compressor"), 48000.0, 256, error);
        if (remote == nullptr) return 2;
        juce::File (pidFile).replaceWithText (juce::String (remote->helperPid()));
        remote->hangForTest();                                         // its helper's message thread is held from now on
        juce::Thread::sleep (400);
        ::_exit (0);                                                   // gone, with nothing put away
       #else
        juce::ignoreUnused (pidFile);
        return 0;
       #endif
    }

    /** Any processor, block by block (as fxt::run does for Tonkori's own). */
    inline juce::AudioBuffer<float> runAny (juce::AudioProcessor& p, const juce::AudioBuffer<float>& in, double rate, int block)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples();
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<float> out (ch, n), io (juce::jmax (ch, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
        juce::MidiBuffer midi;
        for (int s = 0; s < n; s += block)
        {
            const int len = juce::jmin (block, n - s);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), len);
            view.clear();
            for (int c = 0; c < ch; ++c) view.copyFrom (c, 0, in, c, s, len);
            p.processBlock (view, midi);
            for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
        }
        return out;
    }

    /** A plug-in for these tests only (the helper is this program, and is told of it): 2 in, 2 out, and 96 more
        outputs on a second bus, which is more than the block mapped between the two processes carries. It halves
        its input (quarters it when it has been told the host is rendering; silences it if it was not given every
        channel it has, or if the thread it runs on does not flush denormals as an audio thread must). It can take
        its time over a block, and over giving its settings. */
    struct Probe : juce::AudioPluginInstance
    {
        Probe() : juce::AudioPluginInstance (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                                              .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                                              .withOutput ("More", juce::AudioChannelSet::discreteChannels (96), true))
        {
            auto p = std::make_unique<juce::AudioParameterFloat> (juce::ParameterID ("slow", 1), "Slow", 0.0f, 1.0f, 0.0f);
            slow = p.get();
            addHostedParameter (std::move (p));
            auto q = std::make_unique<juce::AudioParameterFloat> (juce::ParameterID ("slowSettings", 1), "Slow settings", 0.0f, 1.0f, 0.0f);
            slowSettings = q.get();
            addHostedParameter (std::move (q));
        }
        static juce::PluginDescription description()
        {
            juce::PluginDescription d;
            d.name = d.descriptiveName = "Probe";
            d.pluginFormatName = "TonkoriProbe";
            d.fileOrIdentifier = "tonkori-probe";
            d.manufacturerName = "Tonkori tests";
            d.numInputChannels = 2; d.numOutputChannels = 98;
            d.uniqueId = d.deprecatedUid = 0x70726f62;
            return d;
        }
        const juce::String getName() const override { return "Probe"; }
        void fillInPluginDescription (juce::PluginDescription& d) const override { d = description(); }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
        {
            if (const int ms = juce::roundToInt (slow->get() * 1000.0f); ms > 0) juce::Thread::sleep (ms);
            const bool asItShouldBe = b.getNumChannels() >= getTotalNumOutputChannels() && juce::FloatVectorOperations::areDenormalsDisabled();
            const float gain = ! asItShouldBe ? 0.0f : (isNonRealtime() ? 0.25f : 0.5f);
            for (int c = 0; c < juce::jmin (2, b.getNumChannels()); ++c) b.applyGain (c, 0, b.getNumSamples(), gain);
            for (int c = 2; c < b.getNumChannels(); ++c) juce::FloatVectorOperations::fill (b.getWritePointer (c), 1.0f, b.getNumSamples());
        }
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock& m) override
        {
            if (const int ms = juce::roundToInt (slowSettings->get() * 1000.0f); ms > 0) juce::Thread::sleep (ms);
            m.append ("probe", 5);
        }
        void setStateInformation (const void*, int) override {}
        juce::AudioParameterFloat* slow = nullptr;
        juce::AudioParameterFloat* slowSettings = nullptr;
    };

    struct ProbeFormat : juce::AudioPluginFormat
    {
        juce::String getName() const override { return "TonkoriProbe"; }
        void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& out, const juce::String& id) override
        {
            if (id == "tonkori-probe") out.add (new juce::PluginDescription (Probe::description()));
        }
        bool fileMightContainThisPluginType (const juce::String& id) override   { return id == "tonkori-probe"; }
        juce::String getNameOfPluginFromIdentifier (const juce::String&) override { return "Probe"; }
        bool pluginNeedsRescanning (const juce::PluginDescription&) override    { return false; }
        bool doesPluginStillExist (const juce::PluginDescription&) override     { return true; }
        bool canScanForPlugins() const override                                 { return false; }
        bool isTrivialToScan() const override                                   { return true; }
        juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool, bool) override { return {}; }
        juce::FileSearchPath getDefaultLocationsToSearch() override             { return {}; }
        bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

    protected:
        void createPluginInstance (const juce::PluginDescription&, double, int, PluginCreationCallback cb) override
        {
            // TONKORI_PROBE_ELSEWHERE: the answer comes on a thread of its own, as an Audio Unit of the newer kind (AUv3) gives it
            static const bool elsewhere = juce::SystemStats::getEnvironmentVariable ("TONKORI_PROBE_ELSEWHERE", {}).isNotEmpty();
            if (! elsewhere) { cb (std::make_unique<Probe>(), {}); return; }
            std::thread ([cb] { juce::Thread::sleep (20); cb (std::make_unique<Probe>(), {}); }).detach();
        }
    };

    /** On a Mac: one of Apple's own Audio Units in a helper, as a plug-in from anyone else would be (the processors
        above are Tonkori's own). AULowpass: two parameters, a sound that is easy to tell. (Compiled everywhere, so
        that it is known to compile; called on a Mac.) */
    inline void macAudioUnit (double rate, const std::function<void (bool, const juce::String&)>& must)
    {
        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);
        juce::AudioPluginFormat* au = nullptr;
        for (auto* f : fm.getFormats()) if (f->getName() == "AudioUnit") au = f;
        // Its description is written here, not asked of the Audio Unit (asking opens it, in this process): a helper
        // finds an Audio Unit by its format and its identifier alone, as the engine does for one saved in a session.
        juce::PluginDescription desc;
        if (au != nullptr)
            for (auto& id : au->searchPathsForPlugins ({}, true, false))
                if (id.containsIgnoreCase ("aufx,lpas,appl")) { desc.fileOrIdentifier = id; break; }
        if (desc.fileOrIdentifier.isEmpty()) { check (true, "Own process (Mac): Apple's AULowpass is not on this Mac; its test is left out"); return; }
        desc.pluginFormatName = "AudioUnit";
        desc.name = "AULowpass";
        desc.descriptiveName = "AULowpass";
        desc.manufacturerName = "Apple";
        desc.category = "Effect";
        desc.numInputChannels = desc.numOutputChannels = 2;

        juce::String error;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto remote = sb::RemoteInstance::create (desc, rate, 256, error);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const int numParams = remote != nullptr ? remote->getParameters().size() : 0;
        must (remote != nullptr && remote->isRunning() && numParams >= 1,
              "Own process (Mac): Apple's " + desc.name + " (an Audio Unit) starts in a helper (" + f1 (ms) + " ms) and lists its " + juce::String (numParams)
                  + " parameters" + (error.isNotEmpty() ? ": " + error : juce::String()));
        if (remote == nullptr || numParams < 1) return;

        // its cutoff: the parameter named so, else its first
        juce::AudioProcessorParameter* cutoff = remote->getParameters()[0];
        for (auto* p : remote->getParameters()) if (p->getName (64).containsIgnoreCase ("cutoff")) { cutoff = p; break; }
        const auto tone = sine (1000.0, 0.25f, rate, 1.0);
        const int from = (int) (rate * 0.5), to = (int) rate;
        const double inDb = rmsDb (tone, 0, from, to);

        const auto open = runAny (*remote, tone, rate, 256);
        const double openDb = rmsDb (open, 0, from, to);
        cutoff->setValue (0.0f);                                         // as the engine sets a hosted parameter: its lowest
        const auto shut = runAny (*remote, tone, rate, 256);
        const double shutDb = rmsDb (shut, 0, from, to);
        must (std::abs (openDb - inDb) < 1.5 && shutDb < inDb - 30.0,
              "Own process (Mac): a 1 kHz tone passes it as it opens (" + f1 (openDb - inDb) + " dB); with \"" + cutoff->getName (64)
                  + "\" turned down from this process the helper's Audio Unit removes it (" + f1 (shutDb - inDb) + " dB)");

        // its settings out, the parameter moved away, the settings back in: the parameter returns, and the sound with it
        juce::MemoryBlock settings;
        remote->getStateInformation (settings);
        cutoff->setValue (0.5f);
        const auto openAgain = runAny (*remote, tone, rate, 256);
        const double openAgainDb = rmsDb (openAgain, 0, from, to);
        remote->setStateInformation (settings.getData(), (int) settings.getSize());
        const float cutoffBack = cutoff->getValue();
        const auto shutAgain = runAny (*remote, tone, rate, 256);
        const double shutAgainDb = rmsDb (shutAgain, 0, from, to);
        must (settings.getSize() > 0 && std::abs (openAgainDb - inDb) < 1.5 && cutoffBack < 0.05f && shutAgainDb < inDb - 30.0,
              "Own process (Mac): its settings (" + juce::String ((int) settings.getSize()) + " bytes) put back bring the parameter back (" + juce::String (cutoffBack, 3)
                  + ") and the sound with it (" + f1 (openAgainDb - inDb) + " dB open, " + f1 (shutAgainDb - inDb) + " dB with the settings back)");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
       #if ! TONKORI_SANDBOX
        juce::ignoreUnused (engine, dir);
        check (true, "Plug-ins in their own process: not on this system");
        return;
       #else
        const double rate = 48000.0;
        ::setenv ("TONKORI_SANDBOX_TEST", "1", 1);                                     // the helper may be made to crash or hang
        int stoppedCalls = 0;
        sb::RemoteInstance::onStopped() = [&] (const juce::String&) { ++stoppedCalls; };

        // what the host and its helpers write, line by line; a check that fails here prints it (on the build Mac
        // there is no other way to see what a helper did)
        const auto helperLog = dir.getChildFile ("plug-in helpers.log");
        helperLog.deleteFile();
        sb::setLogFile (helperLog);
        ::setenv ("TONKORI_SANDBOX_LOG_ALL", "1", 1);                                  // every question a helper is asked, too
        int shown = 0;
        auto must = [&] (bool ok, const juce::String& what)
        {
            check (ok, what);
            if (ok) return;
            const auto text = helperLog.loadFileAsString();
            std::cout << "        what the host and its helpers wrote" << (shown > 0 ? " since the last failure" : "") << ":" << std::endl;
            for (auto& line : juce::StringArray::fromLines (text.substring (shown)))
                if (line.isNotEmpty()) std::cout << "          " << line << std::endl;
            shown = text.length();
        };
        auto goneWithin = [] (int pid, int ms)
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (sb::Reaper::exists (pid) && juce::Time::getMillisecondCounterHiRes() - t0 < ms) juce::Thread::sleep (10);
            return sb::Reaper::exists (pid) ? -1.0 : juce::Time::getMillisecondCounterHiRes() - t0;
        };
        // (for a process that is not this one's to collect: ended, it is gone once whoever adopted it has collected it;
        // where that takes its time, as in a container, it has ended once it is a zombie)
        auto endedWithin = [] (int pid, int ms)
        {
            auto ended = [pid]
            {
                if (! sb::Reaper::exists (pid)) return true;
                const auto stat = juce::File ("/proc/" + juce::String (pid) + "/stat").loadFileAsString();
                return stat.fromLastOccurrenceOf (")", false, false).trim().startsWithChar ('Z');
            };
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            while (! ended() && juce::Time::getMillisecondCounterHiRes() - t0 < ms) juce::Thread::sleep (20);
            return ended() ? juce::Time::getMillisecondCounterHiRes() - t0 : -1.0;
        };

        // ===== the description wraps the real one, and comes back
        const auto real = descOf ("dyn.compressor");
        const auto wrapped = sb::wrap (real);
        const auto back = sb::unwrap (wrapped.fileOrIdentifier);
        check (sb::isWrapped (wrapped) && back.has_value() && back->fileOrIdentifier == real.fileOrIdentifier && back->name == real.name
                   && wrapped.uniqueId != real.uniqueId && wrapped.deprecatedUid == 0 && sb::findWrapped (wrapped.fileOrIdentifier) != nullptr
                   && sb::findWrapped (wrapped.fileOrIdentifier)->fileOrIdentifier == wrapped.fileOrIdentifier,
               "Own process: a wrapped description carries the real one and is found again from its identifier alone");

        // ===== a long message goes through a file, and only its name through the pipe (the pipe is also written
        //       by JUCE's ping thread, and only a short write is whole)
        {
            juce::ValueTree longOne ("state");
            longOne.setProperty ("data", juce::String::repeatedString ("0123456789abcdef", 6000), nullptr);          // 96 kB
            std::atomic<int> counter { 0 };
            const auto folder = dir.getChildFile ("sandbox-pack");
            folder.createDirectory();
            const auto packedLong = sb::pack (longOne, folder, "t-", counter);
            const auto packedShort = sb::pack (juce::ValueTree ("prepare").setProperty ("rate", 48000.0, nullptr), folder, "t-", counter);
            const int filesMade = folder.getNumberOfChildFiles (juce::File::findFiles);
            const auto back = sb::unpack (packedLong);
            must (packedLong.getSize() <= sb::longestInPipe && filesMade == 1 && back.isEquivalentTo (longOne)
                      && folder.getNumberOfChildFiles (juce::File::findFiles) == 0 && sb::unpack (packedShort).hasType ("prepare"),
                  "Own process: a long message (96 kB) goes through a file and arrives whole; " + juce::String ((int) packedLong.getSize())
                      + " bytes go through the pipe (at most " + juce::String ((int) sb::longestInPipe) + "), and the file is removed");
        }

        // ===== the same sound, to the sample
        {
            juce::String error;
            const auto started = juce::Time::getMillisecondCounterHiRes();
            auto remote = sb::RemoteInstance::create (real, rate, 256, error);
            const double startMs = juce::Time::getMillisecondCounterHiRes() - started;
            must (remote != nullptr && remote->isRunning() && remote->getParameters().size() > 4 && remote->helperPid() > 0,
                   "Own process: a Compressor starts in a helper (" + f1 (startMs) + " ms) and lists its " + juce::String (remote != nullptr ? remote->getParameters().size() : 0)
                       + " parameters" + (error.isNotEmpty() ? ": " + error : juce::String())
                       + (remote != nullptr ? juce::String (remote->helperAudioIsRealtime() ? "; its audio thread is realtime" : "; its audio thread was not granted realtime priority") : juce::String()));
            if (remote == nullptr) return;

            auto local = fx::create ("dyn.compressor");
            for (auto* p : { (juce::AudioProcessor*) remote.get(), (juce::AudioProcessor*) local.get() })
            {
                if (auto* t = paramOf (*p, "thr")) t->setValueNotifyingHost (t->convertTo0to1 (-30.0f));
                if (auto* r = paramOf (*p, "ratio")) r->setValueNotifyingHost (r->convertTo0to1 (4.0f));
                if (auto* m = paramOf (*p, "autoMakeup")) m->setValueNotifyingHost (0.0f);
            }
            // the remote's parameters are not RangedAudioParameters: set them as the engine would, by their normalised value
            if (auto* t = hostedOf (*remote, "thr")) if (auto* lt = paramOf (*local, "thr")) t->setValue (lt->getValue());
            if (auto* r = hostedOf (*remote, "ratio")) if (auto* lr = paramOf (*local, "ratio")) r->setValue (lr->getValue());
            if (auto* m = hostedOf (*remote, "autoMakeup")) m->setValue (0.0f);
            if (auto* lm = paramOf (*local, "autoMakeup")) lm->setValueNotifyingHost (0.0f);
            auto in = sine (220.0, 0.5f, rate, 1.0);
            for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (0, i, in.getSample (0, i) * (i < 24000 ? 1.0f : 0.25f));
            const auto a = runAny (*local, in, rate, 256), b = runAny (*remote, in, rate, 256);
            const float diff = maxDiffOf (a, b);
            must (diff == 0.0f && rmsDb (b, 0, 4800, 24000) < rmsDb (in, 0, 4800, 24000) - 3.0,
                   "Own process: the helper's Compressor gives the same samples as one in this process (largest difference " + juce::String (diff, 9) + ")");

            // the cost of the trip: blocks of 128 samples
            juce::AudioBuffer<float> small (2, 128);
            juce::MidiBuffer midi;
            remote->prepareToPlay (rate, 128);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 2000; ++i) { small.clear(); remote->processBlock (small, midi); }
            const double perBlockUs = (juce::Time::getMillisecondCounterHiRes() - t0) * 1000.0 / 2000.0;
            std::cout << "        a block's trip to the helper and back: " << juce::String (perBlockUs, 1) << " us (a 128-sample block lasts 2667 us)" << std::endl;
            must (perBlockUs < 1500.0, "Own process: a 128-sample block goes to the helper and back in " + f1 (perBlockUs) + " microseconds");

            // the helper's own window moving a parameter reaches this process (as a change heard by the engine's listeners)
            struct Heard : juce::AudioProcessorParameter::Listener
            {
                std::atomic<int> n { 0 };
                void parameterValueChanged (int, float) override { ++n; }
                void parameterGestureChanged (int, bool) override {}
            } heard;
            auto* thr = hostedOf (*remote, "thr");
            if (thr != nullptr) thr->addListener (&heard);
            juce::MemoryBlock state;
            remote->getStateInformation (state);
            auto local2 = fx::create ("dyn.compressor");
            local2->setStateInformation (state.getData(), (int) state.getSize());
            const float thrLocal = paramOf (*local2, "thr") != nullptr ? paramOf (*local2, "thr")->convertFrom0to1 (paramOf (*local2, "thr")->getValue()) : 0.0f;
            must (state.getSize() > 0 && std::abs (thrLocal + 30.0f) < 0.05f,
                   "Own process: the settings the helper gives are the plug-in's own (its threshold reads " + f1 (thrLocal) + " dB in this process)");

            // new settings in: the helper takes them, and says what its parameters now are
            if (auto* lt = paramOf (*local2, "thr")) lt->setValueNotifyingHost (lt->convertTo0to1 (-12.0f));
            juce::MemoryBlock state2;
            local2->getStateInformation (state2);
            remote->setStateInformation (state2.getData(), (int) state2.getSize());
            const float thrNow = thr != nullptr && paramOf (*local2, "thr") != nullptr ? paramOf (*local2, "thr")->convertFrom0to1 (thr->getValue()) : 0.0f;
            must (std::abs (thrNow + 12.0f) < 0.05f && heard.n.load() > 0,
                   "Own process: settings put in reach the helper, and its parameters come back changed (threshold " + f1 (thrNow) + " dB), as changes the engine hears");
            // what the plug-in changes by itself (its own window moves the threshold to -20 dB): the engine hears the
            // parameter at once, and two seconds later the helper sends its settings unasked, so a crash after that
            // loses nothing that was set before it
            {
                int thrIndex = -1;
                for (int i = 0; i < remote->getParameters().size(); ++i)
                    if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (remote->getParameters()[i]); h != nullptr && h->getParameterID() == "thr") thrIndex = i;
                auto* lt = paramOf (*local2, "thr");
                const float wanted = lt != nullptr ? lt->convertTo0to1 (-20.0f) : 0.5f;
                const int heardBefore = heard.n.load();
                auto thresholdIn = [&] (const juce::MemoryBlock& settings)
                {
                    auto probe = fx::create ("dyn.compressor");
                    probe->setStateInformation (settings.getData(), (int) settings.getSize());
                    auto* p = paramOf (*probe, "thr");
                    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
                };
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                remote->moveParamForTest (thrIndex, wanted);
                double heardMs = -1.0, settingsMs = -1.0;
                while (juce::Time::getMillisecondCounterHiRes() - t0 < 6000.0 && settingsMs < 0.0)
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    const auto now = juce::Time::getMillisecondCounterHiRes() - t0;
                    if (heardMs < 0.0 && heard.n.load() > heardBefore && thr != nullptr && std::abs (thr->getValue() - wanted) < 1.0e-4f) heardMs = now;
                    if (std::abs (thresholdIn (remote->lastKnownState()) + 20.0f) < 0.05f) settingsMs = now;
                }
                must (thrIndex >= 0 && heardMs >= 0.0 && heardMs < 1000.0 && settingsMs >= 1500.0,
                      "Own process: what the plug-in changes by itself reaches the engine (the threshold, after " + juce::String (juce::roundToInt (heardMs))
                          + " ms) and its settings follow unasked (after " + juce::String (juce::roundToInt (settingsMs)) + " ms)");
            }
            if (thr != nullptr) thr->removeListener (&heard);

            // a crash: this process plays on, the sound passes through, Restart brings it back with its settings
            remote->prepareToPlay (rate, 256);
            // (a parameter the host sets after the settings were last given, as automation or a knob in Tonkori would: ratio 8)
            if (auto* r = hostedOf (*remote, "ratio")) if (auto* lr = paramOf (*local2, "ratio")) r->setValue (lr->convertTo0to1 (8.0f));
            { juce::AudioBuffer<float> one (2, 256); one.clear(); remote->processBlock (one, midi); }      // it goes to the helper with a block
            const int crashedPid = remote->helperPid();
            remote->crashForTest();
            for (int i = 0; i < 50 && remote->isRunning(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            auto through = sine (440.0, 0.3f, rate, 0.1);
            const auto copy = through;
            remote->processBlock (through, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            must (! remote->isRunning() && maxDiffOf (through, copy) == 0.0f && stoppedCalls >= 1,
                   "Own process: the helper crashes; this process plays on, the insert passes its sound through untouched, and the app is told");
            // (on a Mac the system writes its crash report first, which can take seconds; it is waited for)
            const double crashedGone = goneWithin (crashedPid, 30000);
            // (which fault a write to nowhere is called differs between systems: any is a crash)
            const bool logged = helperLog.loadFileAsString().contains ("its plug-in crashed it (");
            must (crashedPid > 0 && crashedGone >= 0.0 && logged && remote->howItStopped().startsWith ("it crashed ("),
                  "Own process: the crashed helper ends at once and is collected" + (crashedGone >= 0.0 ? " (" + juce::String (juce::roundToInt (crashedGone)) + " ms)" : juce::String (" (it is still there after 30 s)"))
                      + "; the insert says \"" + remote->howItStopped() + "\", and so does the log");
            const bool restarted = remote->restart();
            // what the new helper has, asked of it (not what this process remembers)
            juce::MemoryBlock afterRestart;
            remote->getStateInformation (afterRestart);
            auto local3 = fx::create ("dyn.compressor");
            local3->setStateInformation (afterRestart.getData(), (int) afterRestart.getSize());
            auto realOf = [&] (const char* id) { auto* p = paramOf (*local3, id); return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f; };
            const float thrAfter = realOf ("thr"), ratioAfter = realOf ("ratio");
            const auto again = runAny (*remote, in, rate, 256);
            must (restarted && remote->isRunning() && std::abs (thrAfter + 20.0f) < 0.05f && std::abs (ratioAfter - 8.0f) < 0.05f && maxDiffOf (again, in) > 0.01f,
                   "Own process: Restart starts a new helper with the settings it last gave (threshold " + f1 (thrAfter) + " dB) and the parameter set since (ratio "
                       + f1 (ratioAfter) + "), and it compresses again");

            // a hang: the block that does not come back costs a quarter of a second, once; then the sound passes through
            remote->prepareToPlay (rate, 256);
            const int hungPid = remote->helperPid();
            remote->hangForTest();
            juce::Thread::sleep (100);
            juce::AudioBuffer<float> b1 (2, 256), b2 (2, 256);
            b1.clear(); b2.clear();
            const auto h0 = juce::Time::getMillisecondCounterHiRes();
            remote->processBlock (b1, midi);
            const double firstMs = juce::Time::getMillisecondCounterHiRes() - h0;
            const auto h1 = juce::Time::getMillisecondCounterHiRes();
            remote->processBlock (b2, midi);
            const double secondMs = juce::Time::getMillisecondCounterHiRes() - h1;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            must (! remote->isRunning() && firstMs < 1000.0 && secondMs < 50.0 && remote->howItStopped().contains ("hung"),
                   "Own process: a helper that hangs is let go after " + juce::String (juce::roundToInt (firstMs)) + " ms, and the next block passes through in "
                       + f2 (secondMs) + " ms");
            // That helper holds its own message thread too, as a plug-in stuck in a loop would: nothing it does by itself
            // would ever end it (asked to leave, it could not). Its process must be gone all the same.
            const double hungGone = goneWithin (hungPid, 5000);
            must (hungPid > 0 && hungGone >= 0.0, "Own process: the hung helper's process is ended and collected"
                                                     + (hungGone >= 0.0 ? " (" + juce::String (juce::roundToInt (hungGone)) + " ms later)" : juce::String (": it is still there after 5 s")));

            // a helper that is let go in good order (its insert removed) leaves by itself, well before it would be made to
            remote->restart();
            const int lastPid = remote->helperPid();
            remote = nullptr;
            const double leftAfter = goneWithin (lastPid, 2600);
            must (lastPid > 0 && leftAfter >= 0.0 && leftAfter < 2500.0,
                  "Own process: a helper that is let go leaves by itself" + (leftAfter >= 0.0 ? " (" + juce::String (juce::roundToInt (leftAfter)) + " ms; it would be ended after 3 s)"
                                                                                               : juce::String (": it is still there after 2.6 s")));
        }

        // ===== a helper that is gone the moment it has connected, before its hello: the start says so at once, and why
        //       (the host marked the helper alive only after the launch, so a loss during the launch went unseen and the
        //       start went on to ask a helper that was no longer there)
        {
            ::setenv ("TONKORI_SANDBOX_TEST", "goneAtOnce", 1);
            juce::String error;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            auto none = sb::RemoteInstance::create (Probe::description(), rate, 256, error);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            ::setenv ("TONKORI_SANDBOX_TEST", "1", 1);
            must (none == nullptr && error.contains ("as soon as it started") && ms < 5000.0,
                  "Own process: a helper gone the moment it connects is reported at once (" + juce::String (juce::roundToInt (ms)) + " ms): " + error);
        }

        // ===== a plug-in whose answer comes on another thread (an Audio Unit of the newer kind gives it on the system's):
        //       the helper takes it on its message thread, and the plug-in plays
        {
            ::setenv ("TONKORI_PROBE_ELSEWHERE", "1", 1);
            juce::String error;
            auto probe = sb::RemoteInstance::create (Probe::description(), rate, 256, error);
            ::unsetenv ("TONKORI_PROBE_ELSEWHERE");
            float worst = 1.0f;
            if (probe != nullptr)
            {
                const auto in = sine (440.0, 0.4f, rate, 0.1);
                const auto out = runAny (*probe, in, rate, 256);
                worst = 0.0f;
                for (int i = 0; i < in.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (out.getSample (0, i) - 0.5f * in.getSample (0, i)));
            }
            const auto said = helperLog.loadFileAsString();
            must (probe != nullptr && probe->isRunning() && said.contains ("taken on the message thread") && ! said.contains ("taken on the wrong thread") && worst == 0.0f,
                  "Own process: a plug-in that answers on another thread is taken on the helper's message thread, and plays (largest difference "
                      + juce::String (worst, 9) + ")" + (error.isNotEmpty() ? ": " + error : juce::String()));
        }

        // ===== a plug-in with more channels than the block mapped between the two processes carries; and one that takes
        //       its time over a block: waited for while the host renders, given up after a quarter of a second while it plays
        {
            juce::String error;
            auto probe = sb::RemoteInstance::create (Probe::description(), rate, 256, error);
            must (probe != nullptr && probe->isRunning() && probe->getParameters().size() == 2,
                  "Own process: a plug-in with 98 output channels (the mapped block carries " + juce::String (sb::shm::maxChannels) + ") starts in a helper"
                      + (error.isNotEmpty() ? ": " + error : juce::String()));
            if (probe != nullptr)
            {
                const auto in = sine (440.0, 0.4f, rate, 0.2);
                const auto out = runAny (*probe, in, rate, 256);
                float worst = 0.0f;
                for (int i = 0; i < in.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (out.getSample (0, i) - 0.5f * in.getSample (0, i)));
                must (worst == 0.0f && probe->isRunning(),
                      "Own process: it is given every channel it has, on a thread that flushes denormals as the engine's does, and its main output comes back as it made it (largest difference "
                          + juce::String (worst, 9) + ")");

                juce::MidiBuffer midi;
                juce::AudioBuffer<float> one (2, 256);
                auto fill = [&] { for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill (one.getWritePointer (c), 0.5f, 256); };

                // its settings take 400 ms to read (a plug-in with a great deal to write): asked for while the session plays,
                // the blocks keep coming back in time, and the plug-in is not taken for hung
                {
                    probe->getParameters()[1]->setValue (0.4f);
                    fill(); probe->processBlock (one, midi);                  // (the parameter goes with a block)
                    juce::MemoryBlock settings;
                    std::atomic<bool> asked { false };
                    std::thread asker ([&] { probe->getStateInformation (settings); asked = true; });
                    double slowest = 0.0;
                    int blocks = 0;
                    const auto s0 = juce::Time::getMillisecondCounterHiRes();
                    while (! asked.load() && juce::Time::getMillisecondCounterHiRes() - s0 < 3000.0)
                    {
                        fill();
                        const auto b0 = juce::Time::getMillisecondCounterHiRes();
                        probe->processBlock (one, midi);
                        slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - b0);
                        ++blocks;
                        juce::Thread::sleep (2);
                    }
                    asker.join();
                    const double took = juce::Time::getMillisecondCounterHiRes() - s0;
                    must (probe->isRunning() && took > 350.0 && blocks > 20 && slowest < 240.0 && settings.getSize() == 5 && one.getSample (0, 100) == 0.25f,
                          "Own process: settings that take 400 ms to read are read while " + juce::String (blocks) + " blocks go through (the slowest in "
                              + f2 (slowest) + " ms): the audio does not wait for them");
                    probe->getParameters()[1]->setValue (0.0f);
                }
                probe->getParameters()[0]->setValue (0.4f);                 // each block now takes 400 ms
                probe->setNonRealtime (true);
                fill();
                const auto r0 = juce::Time::getMillisecondCounterHiRes();
                probe->processBlock (one, midi);
                const double renderMs = juce::Time::getMillisecondCounterHiRes() - r0;
                const float rendered = one.getSample (0, 100);
                must (renderMs > 350.0 && probe->isRunning() && rendered == 0.125f,
                      "Own process: while the host renders, a block that takes 400 ms is waited for (" + juce::String (juce::roundToInt (renderMs))
                          + " ms), and the plug-in was told the host is rendering (its output " + juce::String (rendered, 3) + ")");

                probe->setNonRealtime (false);
                fill();
                const auto p0 = juce::Time::getMillisecondCounterHiRes();
                probe->processBlock (one, midi);
                const double playMs = juce::Time::getMillisecondCounterHiRes() - p0;
                must (playMs < 1000.0 && ! probe->isRunning() && one.getSample (0, 100) == 0.5f,
                      "Own process: while it plays, the same block is given up after " + juce::String (juce::roundToInt (playMs))
                          + " ms: the sound passes through untouched and the helper is ended");
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            }
        }

        // ===== the host gone without a word (a crash, a force-quit) while its helper's plug-in hangs: the helper is
        //       nobody's, and leaves by itself (it looks for its host's process; its message thread could not tell it)
        {
            const auto pidFile = dir.getChildFile ("sandbox-orphan.pid");
            pidFile.deleteFile();
            const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory);
            const auto foldersBefore = temp.findChildFiles (juce::File::findDirectories, false, "tonkori-host-*");
            auto pipes = [] { return juce::File ("/tmp").findChildFiles (juce::File::findFiles | juce::File::ignoreHiddenFiles, false, "p*_*"); };
            const auto pipesBefore = pipes();
            juce::ChildProcess standIn;
            const bool started = standIn.start (juce::StringArray { sb::helperExecutable().getFullPathName(), orphanParentFlag, pidFile.getFullPathName() }, 0);
            const bool finished = started && standIn.waitForProcessToFinish (30000);
            const int orphan = pidFile.loadFileAsString().getIntValue();
            const double left = finished && orphan > 0 ? endedWithin (orphan, 20000) : -1.0;
            must (finished && orphan > 0 && left >= 0.0,
                  "Own process: its host gone without a word while its plug-in hangs, a helper leaves by itself"
                      + (left >= 0.0 ? " (" + juce::String (left / 1000.0, 1) + " s after its host)" : juce::String (orphan > 0 ? ": it is still there after 20 s" : ": the stand-in host did not start one")));

            // What that host could not put away (the folder it shared with its helper) stays behind, as after any crash.
            // Tonkori removes such folders when it starts, once nobody has touched them for a day; a fresh one it leaves.
            juce::Array<juce::File> left1;
            for (auto& f : temp.findChildFiles (juce::File::findDirectories, false, "tonkori-host-*")) if (! foldersBefore.contains (f)) left1.add (f);
            const auto scratch = dir.getChildFile ("sandbox-leftovers");
            scratch.createDirectory();
            const auto old = scratch.getChildFile ("tonkori-host-old"), fresh = scratch.getChildFile ("tonkori-host-fresh"), other = scratch.getChildFile ("something-else");
            for (auto& f : { old, fresh, other }) { f.createDirectory(); f.getChildFile ("audio").replaceWithText ("x"); }
            old.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (2.0));
            other.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (2.0));
            const int removed = sb::clearLeftovers (scratch);
            must (left1.size() == 1 && removed == 1 && ! old.exists() && fresh.isDirectory() && other.isDirectory(),
                  "Own process: the folder a host that died left behind (" + juce::String (left1.size()) + " here) is removed at a later start once it is a day old; a fresh one, and anything else, is left");
            for (auto& f : left1) f.deleteRecursively();                   // (this test's own, put away now,
            for (auto& f : pipes())                                         //  with the two pipes JUCE made for that host)
                if (! pipesBefore.contains (f) && (f.getFileName().endsWith ("_in") || f.getFileName().endsWith ("_out"))) f.deleteFile();
        }

       #if JUCE_MAC
        macAudioUnit (rate, must);
       #endif

        // ===== Reload Window (an insert's menu) shows the window again a moment later. The session closed within that
        //       moment: the plug-in must go with it (the deferred call held the plug-in itself, so it outlived its
        //       session, as a note played in the MIDI editor held its track)
        {
            auto edit = newEdit (engine, dir, "reload-window", 1);
            te::Selectable::WeakRef ref;
            {
                auto p = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, descOf ("dyn.compressor"));
                te::getAudioTracks (*edit).getFirst()->pluginList.insertPlugin (p, 0, nullptr);
                ref = p.get();
                tonkori::ui::reloadPluginWindow (*p);
            }
            edit = nullptr;                                           // the session closes within the moment
            const bool goneAtOnce = ref.get() == nullptr;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // the deferred call comes, and finds nothing
            must (goneAtOnce, "Reload Window: the deferred call does not keep the plug-in past its session (the session closed meanwhile)");
        }

        // ===== in a session: an insert whose description is wrapped renders like the same insert in this process
        {
            auto src = dir.getChildFile ("sandbox_sine.wav");
            writeWav (src, sine (1000.0, 0.25f, rate, 2.0), rate, 32);
            auto edit = newEdit (engine, dir, "own-process", 2);
            auto tracks = te::getAudioTracks (*edit);
            for (auto* t : tracks) t->insertWaveClip ("sine", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            const auto realLim = descOf ("dyn.limiter");
            auto inside = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, realLim);
            auto outside = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, sb::wrap (realLim));
            tracks[0]->pluginList.insertPlugin (inside, 0, nullptr);
            tracks[1]->pluginList.insertPlugin (outside, 0, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            auto* extOut = dynamic_cast<te::ExternalPlugin*> (outside.get());
            auto* remote = extOut != nullptr ? dynamic_cast<sb::RemoteInstance*> (extOut->getAudioPluginInstance()) : nullptr;
            must (remote != nullptr && remote->isRunning(), "Own process: in a session, an insert with a wrapped description is hosted by a helper"
                                                                 + (extOut != nullptr && extOut->getLoadError().isNotEmpty() ? ": " + extOut->getLoadError() : juce::String()));
            if (remote != nullptr)
            {
                // both inputs to -12 dB: through the engine's parameter, as automation would
                auto probe = fx::create ("dyn.limiter");
                const float n12 = paramOf (*probe, "in") != nullptr ? paramOf (*probe, "in")->convertTo0to1 (-12.0f) : 0.5f;
                for (auto* plug : { inside.get(), outside.get() })
                    for (auto* a : plug->getAutomatableParameters())
                        if (a->paramID == "in") a->setParameter (n12, juce::sendNotificationSync);
                const auto ref = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("sandbox_in.wav"), rate, 2.0);
                const auto own = renderTracks (engine, *edit, { tracks[1] }, dir.getChildFile ("sandbox_out.wav"), rate, 2.0);
                const float diff = maxDiffOf (ref, own);
                must (diff == 0.0f && own.getNumSamples() > 0,
                       "Own process: rendered, the session's Limiter in its own process gives the same samples as the one inside (largest difference " + juce::String (diff, 9) + ")");

                // moved into its own process and back (the insert's menu): same place, same settings, same automation
                {
                    auto* inAuto = [&]() -> te::AutomatableParameter* { for (auto* a : inside->getAutomatableParameters()) if (a->paramID == "in") return a; return nullptr; }();
                    if (inAuto != nullptr)
                    {
                        inAuto->getCurve().addPoint (te::TimePosition::fromSeconds (0.0), n12, 0.0f, nullptr);
                        inAuto->getCurve().addPoint (te::TimePosition::fromSeconds (2.0), n12, 0.0f, nullptr);
                    }
                    edit->getUndoManager().beginNewTransaction ("Run in its own process");
                    auto moved = sb::setOwnProcess (*inside, true);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                    auto* extMoved = dynamic_cast<te::ExternalPlugin*> (moved.get());
                    auto* remMoved = extMoved != nullptr ? dynamic_cast<sb::RemoteInstance*> (extMoved->getAudioPluginInstance()) : nullptr;
                    int points = 0;
                    if (moved != nullptr) for (auto* a : moved->getAutomatableParameters()) if (a->paramID == "in") points = a->getCurve().getNumPoints();
                    const auto movedRender = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("sandbox_moved.wav"), rate, 2.0);
                    const float movedDiff = maxDiffOf (ref, movedRender);
                    must (remMoved != nullptr && tracks[0]->pluginList.indexOf (moved.get()) == 0 && points == 2 && movedDiff == 0.0f && sb::runsInOwnProcess (*moved),
                           "Own process: an insert moved into its own process keeps its place, its settings and its automation (" + juce::String (points)
                               + " points), and sounds the same (largest difference " + juce::String (movedDiff, 9) + ")");
                    edit->getUndoManager().beginNewTransaction ("Run inside Tonkori");
                    auto home = moved != nullptr ? sb::setOwnProcess (*moved, false) : nullptr;
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                    auto* extHome = dynamic_cast<te::ExternalPlugin*> (home.get());
                    const bool inside2 = extHome != nullptr && fx::asTonkori (extHome->getAudioPluginInstance()) != nullptr;
                    const auto homeRender = renderTracks (engine, *edit, { tracks[0] }, dir.getChildFile ("sandbox_home.wav"), rate, 2.0);
                    edit->getUndoManager().undo();
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                    bool undoneOut = false;
                    if (auto* e0 = dynamic_cast<te::ExternalPlugin*> (tracks[0]->pluginList[0])) undoneOut = dynamic_cast<sb::RemoteInstance*> (e0->getAudioPluginInstance()) != nullptr;
                    must (inside2 && maxDiffOf (ref, homeRender) == 0.0f && undoneOut,
                           "Own process: and back inside Tonkori, it sounds the same again; one Undo puts it back in its own process");
                    inside = tracks[0]->pluginList[0];
                }

                // saved and opened again: still in its own process
                te::EditFileOperations (*edit).save (true, true, false);
                const auto file = edit->editFileRetriever();
                remote = nullptr; extOut = nullptr; inside = nullptr; outside = nullptr;
                tracks.clear();
                edit = nullptr;
                auto reopened = te::loadEditFromFile (engine, file);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                sb::RemoteInstance* again = nullptr;
                if (reopened != nullptr)
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (te::getAudioTracks (*reopened)[1]->pluginList[0]))
                        again = dynamic_cast<sb::RemoteInstance*> (ext->getAudioPluginInstance());
                must (again != nullptr && again->isRunning(), "Own process: saved, and opened again, the insert is back in its own process");
            }
        }
        sb::RemoteInstance::onStopped() = {};
       #endif
    }
}
