// Included by EngineSelfTest.cpp. Build 46: plug-ins in a process of their own.
//   The helper is this test program itself (as the app is its own helper). A Tonkori processor hosted in the
//   helper must sound as it does in this process, to the sample; its parameters must go both ways; its settings
//   must come back; in a session it must render like any insert; and a crash or a hang in the helper must leave
//   this process playing, the sound passing through, and Restart must bring the plug-in back with its settings.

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

        // ===== the description wraps the real one, and comes back
        const auto real = descOf ("dyn.compressor");
        const auto wrapped = sb::wrap (real);
        const auto back = sb::unwrap (wrapped.fileOrIdentifier);
        check (sb::isWrapped (wrapped) && back.has_value() && back->fileOrIdentifier == real.fileOrIdentifier && back->name == real.name
                   && wrapped.uniqueId != real.uniqueId && wrapped.deprecatedUid == 0 && sb::findWrapped (wrapped.fileOrIdentifier) != nullptr
                   && sb::findWrapped (wrapped.fileOrIdentifier)->fileOrIdentifier == wrapped.fileOrIdentifier,
               "Own process: a wrapped description carries the real one and is found again from its identifier alone");

        // ===== the same sound, to the sample
        {
            juce::String error;
            const auto started = juce::Time::getMillisecondCounterHiRes();
            auto remote = sb::RemoteInstance::create (real, rate, 256, error);
            const double startMs = juce::Time::getMillisecondCounterHiRes() - started;
            check (remote != nullptr && remote->isRunning() && remote->getParameters().size() > 4 && remote->helperPid() > 0,
                   "Own process: a Compressor starts in a helper (" + f1 (startMs) + " ms) and lists its " + juce::String (remote != nullptr ? remote->getParameters().size() : 0)
                       + " parameters" + (error.isNotEmpty() ? ": " + error : juce::String()));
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
            check (diff == 0.0f && rmsDb (b, 0, 4800, 24000) < rmsDb (in, 0, 4800, 24000) - 3.0,
                   "Own process: the helper's Compressor gives the same samples as one in this process (largest difference " + juce::String (diff, 9) + ")");

            // the cost of the trip: blocks of 128 samples
            juce::AudioBuffer<float> small (2, 128);
            juce::MidiBuffer midi;
            remote->prepareToPlay (rate, 128);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 2000; ++i) { small.clear(); remote->processBlock (small, midi); }
            const double perBlockUs = (juce::Time::getMillisecondCounterHiRes() - t0) * 1000.0 / 2000.0;
            std::cout << "        a block's trip to the helper and back: " << juce::String (perBlockUs, 1) << " us (a 128-sample block lasts 2667 us)" << std::endl;
            check (perBlockUs < 1500.0, "Own process: a 128-sample block goes to the helper and back in " + f1 (perBlockUs) + " microseconds");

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
            check (state.getSize() > 0 && std::abs (thrLocal + 30.0f) < 0.05f,
                   "Own process: the settings the helper gives are the plug-in's own (its threshold reads " + f1 (thrLocal) + " dB in this process)");

            // new settings in: the helper takes them, and says what its parameters now are
            if (auto* lt = paramOf (*local2, "thr")) lt->setValueNotifyingHost (lt->convertTo0to1 (-12.0f));
            juce::MemoryBlock state2;
            local2->getStateInformation (state2);
            remote->setStateInformation (state2.getData(), (int) state2.getSize());
            const float thrNow = thr != nullptr && paramOf (*local2, "thr") != nullptr ? paramOf (*local2, "thr")->convertFrom0to1 (thr->getValue()) : 0.0f;
            check (std::abs (thrNow + 12.0f) < 0.05f && heard.n.load() > 0,
                   "Own process: settings put in reach the helper, and its parameters come back changed (threshold " + f1 (thrNow) + " dB), as changes the engine hears");
            if (thr != nullptr) thr->removeListener (&heard);

            // a crash: this process plays on, the sound passes through, Restart brings it back with its settings
            remote->prepareToPlay (rate, 256);
            remote->crashForTest();
            for (int i = 0; i < 50 && remote->isRunning(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            auto through = sine (440.0, 0.3f, rate, 0.1);
            const auto copy = through;
            remote->processBlock (through, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            check (! remote->isRunning() && maxDiffOf (through, copy) == 0.0f && stoppedCalls >= 1,
                   "Own process: the helper crashes; this process plays on, the insert passes its sound through untouched, and the app is told");
            const bool restarted = remote->restart();
            const float thrAfter = thr != nullptr && paramOf (*local2, "thr") != nullptr ? paramOf (*local2, "thr")->convertFrom0to1 (thr->getValue()) : 0.0f;
            const auto again = runAny (*remote, in, rate, 256);
            check (restarted && remote->isRunning() && std::abs (thrAfter + 12.0f) < 0.05f && maxDiffOf (again, in) > 0.01f,
                   "Own process: Restart starts a new helper with the settings it had (threshold " + f1 (thrAfter) + " dB), and it compresses again");

            // a hang: the block that does not come back costs a quarter of a second, once; then the sound passes through
            remote->prepareToPlay (rate, 256);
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
            check (! remote->isRunning() && firstMs < 400.0 && secondMs < 5.0 && remote->howItStopped().contains ("hung"),
                   "Own process: a helper that hangs is let go after " + juce::String (juce::roundToInt (firstMs)) + " ms, and the next block passes through in "
                       + f2 (secondMs) + " ms");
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
            check (remote != nullptr && remote->isRunning(), "Own process: in a session, an insert with a wrapped description is hosted by a helper"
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
                check (diff == 0.0f && own.getNumSamples() > 0,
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
                    check (remMoved != nullptr && tracks[0]->pluginList.indexOf (moved.get()) == 0 && points == 2 && movedDiff == 0.0f && sb::runsInOwnProcess (*moved),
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
                    check (inside2 && maxDiffOf (ref, homeRender) == 0.0f && undoneOut,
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
                check (again != nullptr && again->isRunning(), "Own process: saved, and opened again, the insert is back in its own process");
            }
        }
        sb::RemoteInstance::onStopped() = {};
       #endif
    }
}
