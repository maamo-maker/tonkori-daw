// Included by EngineSelfTest.cpp. Build 37: power.
#include "engine/Power.h"
//   - buffer modes chosen from what the device offers
//   - read-ahead sized from memory
//   - freeze: the frozen file plays what the plug-ins played (null test); its plug-ins stop;
//     editing a frozen track's clip unfreezes it; unfreeze switches them back on
//   - each plug-in's share of the audio time is measured while it plays

namespace powertest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace pw = tonkori::power;

        // buffer modes
        {
            const auto a = pw::chooseBuffers ({ 32, 64, 128, 256, 512, 1024, 2048, 4096 }, 64, 2048);
            check (a.tracking == 64 && a.mixing == 2048, "Buffers: Tracking 64, Mixing 2048 from a full list (got " + juce::String (a.tracking) + " / " + juce::String (a.mixing) + ")");
            const auto b = pw::chooseBuffers ({ 1024, 256, 512 }, 64, 2048);
            check (b.tracking == 256 && b.mixing == 1024, "Buffers: a device without small sizes gives its smallest and largest (got " + juce::String (b.tracking) + " / " + juce::String (b.mixing) + ")");
            const auto c = pw::chooseBuffers ({ 512 }, 64, 2048);
            check (c.tracking == 512 && c.mixing == 512, "Buffers: one size means one mode");
            check (std::abs (pw::latencyMs (2048, 48000.0) - 42.667) < 0.01, "Buffers: 2048 samples at 48 kHz is 42.7 ms");
            check (pw::percent (0.544411) == "54 %" && pw::percent (0.0423) == "4.2 %", "CPU figures read 54 % and 4.2 % (got " + pw::percent (0.544411) + ", " + pw::percent (0.0423) + ")");
        }

        // read-ahead
        {
            check (pw::cacheSecondsFor (8 * 1024) == 6 && pw::cacheSecondsFor (16 * 1024) == 15 && pw::cacheSecondsFor (64 * 1024) == 30,
                   "Read-ahead: 6 s per file up to 8 GB of memory, 15 s from 16 GB, 30 s from 32 GB");
            pw::applyReadAhead (engine);
            const double expect = pw::cacheSecondsFor (juce::SystemStats::getMemorySizeInMegabytes());
            check (std::abs (pw::readAheadSeconds (engine) - expect) < 0.01,
                   "Read-ahead applied for this machine (" + juce::String (juce::SystemStats::getMemorySizeInMegabytes() / 1024) + " GB): " + juce::String (pw::readAheadSeconds (engine), 0) + " s");
        }

        // freeze
        const double rate = 48000.0;
        auto tone = dir.getChildFile ("freeze-tone.wav");
        {
            juce::AudioBuffer<float> b (2, (int) (3.0 * rate));
            juce::Random rng (37);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (ch, i, 0.3f * (rng.nextFloat() * 2.0f - 1.0f));            // noise: the filter's work shows
            writeWav (tone, b, rate, 24);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("freeze.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);          // so the clip's file resolves beside it
        auto* track = te::getAudioTracks (*edit).getFirst();
        track->insertWaveClip ("noise", tone, { { 0_tp, te::TimePosition::fromSeconds (3.0) }, {} }, false);
        auto lp = edit->getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {});
        check (lp != nullptr, "Freeze: a low-pass filter on the track");
        if (lp == nullptr) return;
        track->pluginList.insertPlugin (lp, 0, nullptr);
        if (auto* f = dynamic_cast<te::LowPassPlugin*> (lp.get())) f->frequencyValue = 800.0f;

        const auto live = renderEdit (engine, *edit, dir.getChildFile ("freeze-live.wav"), rate, 3.0);
        {
            // the filter really works on the noise (else the null below proves nothing)
            double r = 0;
            const auto raw = readAll (tone, r);
            const float rawRms = raw.getNumSamples() > 0 ? raw.getRMSLevel (0, 0, raw.getNumSamples()) : 0.0f;
            const float liveRms = live.getNumSamples() > 0 ? live.getRMSLevel (0, 0, live.getNumSamples()) : 0.0f;
            check (rawRms > 0.0f && liveRms > 0.0f && liveRms < 0.5f * rawRms,
                   "Freeze: the low-pass audibly filters the noise first (RMS " + juce::String (juce::Decibels::gainToDecibels (liveRms / juce::jmax (1.0e-9f, rawRms)), 1) + " dB)");
        }
        tonkori::power::FreezeGuard guard (*edit);
        juce::String guardSaw;
        guard.onUnfrozen = [&] (const juce::String& n) { guardSaw = n; };

        const auto error = pw::setFrozen (*track, true);
        check (error.isEmpty() && pw::isFrozen (*track) && te::TemporaryFileManager::getFreezeFileForTrack (*track).existsAsFile(),
               "Freeze: the track renders to its freeze file" + (error.isEmpty() ? juce::String() : " (" + error + ")"));
        check (lp->isFrozen(), "Freeze: the filter is switched off (it no longer runs)");
        bool freezePointHidden = true;
        for (auto* p : track->pluginList) if (dynamic_cast<te::FreezePointPlugin*> (p) != nullptr && pw::isUserPlugin (p)) freezePointHidden = false;
        check (freezePointHidden, "Freeze: the engine's freeze point is not shown as an insert");

        const auto frozen = renderEdit (engine, *edit, dir.getChildFile ("freeze-frozen.wav"), rate, 3.0);
        float worst = live.getNumSamples() == frozen.getNumSamples() ? 0.0f : 1.0f;
        for (int ch = 0; ch < juce::jmin (live.getNumChannels(), frozen.getNumChannels()) && worst < 1.0f; ++ch)
            for (int i = 0; i < live.getNumSamples(); ++i)
                worst = juce::jmax (worst, std::abs (live.getSample (ch, i) - frozen.getSample (ch, i)));
        check (live.getNumSamples() > 0 && worst < 1.0e-6f, "Freeze: the frozen track plays what its plug-ins played (largest difference "
               + juce::String (juce::Decibels::gainToDecibels (worst, -200.0f), 1) + " dB)");

        // editing a frozen track's clip unfreezes it
        if (auto* clip = track->getClips().getFirst())
            clip->setStart (te::TimePosition::fromSeconds (0.5), false, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        check (! pw::isFrozen (*track) && ! lp->isFrozen() && guardSaw == track->getName(),
               "Freeze: moving a frozen track's clip unfreezes it (its frozen audio would be stale), and says so");

        // freeze again, then unfreeze by hand
        pw::setFrozen (*track, true);
        const bool wasFrozen = pw::isFrozen (*track);
        pw::setFrozen (*track, false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        check (wasFrozen && ! pw::isFrozen (*track) && ! lp->isFrozen(), "Freeze, then Unfreeze: the filter runs again");

        // each plug-in's share of the audio time, while playing
        {
            const int block = 512;
            auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
            hosted.prepareToPlay (rate, block);
            auto& transport = edit->getTransport();
            transport.ensureContextAllocated();
            transport.setPosition (0_tp);
            transport.play (false);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            float heard = 0.0f;
            double share = 0.0;
            for (int i = 0; i < 200; ++i)
            {
                buf.clear();
                hosted.processBlock (buf, midi);
                heard = juce::jmax (heard, buf.getMagnitude (0, block));
                share = juce::jmax (share, pw::cpuOf (*lp));                 // read while it plays (stopping resets it)
                if (i % 20 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
            transport.stop (false, true);
            if (heard <= 0.0f)
                std::cout << "        (this machine's test device played no audio, so nothing was measured here: the robot measures it in the app)" << std::endl;
            else
                check (share > 0.0 && share < 1.0,
                       "CPU: the filter's share of the audio time is measured while playing (" + pw::percent (share) + ", peak " + juce::String (heard, 2) + ")");
        }
    }
}
