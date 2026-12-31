/*  Group 283: a take is whole however busy the Mac was while it was made.

    The engine leaves whole blocks out while its smoothed load is over 98 %, and takes no input in them: a take made
    then is short, and what follows the moment is early. Tonkori lifts that limit (EngineProfile, since 27 Dec), and group
    236 hears that nothing is silenced. This records a sound card's input through an engine set up as the app's, with the
    audio thread held up again and again, and looks for every sample that came in. */
namespace recordunderload
{
    static constexpr double rate = 48000.0;
    static constexpr int block = 256;

    struct Take { int samples = 0, breaks = 0, missing = 0, held = 0; juce::String problem; };

    /** Records `seconds` of noise from the card's input, the thread held up for `ms` once every `every` blocks. */
    static Take record (te::Engine& engine, const juce::File& dir, const juce::String& name, double seconds, int ms, int every)
    {
        Take t;
        auto edit = newEdit (engine, dir, name, 1);
        auto* track = te::getAudioTracks (*edit).getFirst();
        auto& transport = edit->getTransport();
        transport.ensureContextAllocated();
        te::InputDeviceInstance* input = nullptr;
        for (auto* in : edit->getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice) { input = in; break; }
        if (input == nullptr) { t.problem = "the card has no input"; return t; }
        input->getInputDevice().setMonitorMode (te::InputDevice::MonitorMode::off);
        (void) input->setTarget (track->itemID, false, nullptr, 0);
        input->setRecordingEnabled (track->itemID, true);
        recordfromtest::settle (*edit);

        editingclicktest::Busy busy;
        auto& adm = engine.getDeviceManager().deviceManager;
        adm.addAudioCallback (&busy);
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        juce::Random rnd (283);
        std::vector<float> fed;
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        transport.setPosition (0_tp);
        transport.record (false);
        const int blocks = (int) (seconds * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                const float v = rnd.nextFloat() - 0.5f;
                fed.push_back (v);
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            if (ms > 0 && b > 40 && b % every == 0) { busy.once = ms; ++t.held; }
            hosted.processBlock (buf, midi);
            if (b % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        transport.stop (false, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        adm.removeAudioCallback (&busy);

        auto* clip = dynamic_cast<te::WaveAudioClip*> (track->getClips().getLast());
        if (clip == nullptr) { t.problem = "nothing was recorded"; return t; }
        double r = 0;
        const auto audio = readAll (clip->getSourceFileReference().getFile(), r);
        t.samples = audio.getNumSamples();
        if (t.samples < rate) { t.problem = "the take is only " + juce::String (t.samples) + " samples"; return t; }
        // where the take's first samples are in what was fed, then on from there: at a sample that is not the next one, where it goes on
        const float* x = audio.getReadPointer (0);
        auto same = [&] (int i, size_t at) { for (int k = 0; k < 8; ++k) if (i + k < t.samples && (at + (size_t) k >= fed.size() || std::abs (x[i + k] - fed[at + (size_t) k]) > 1.0e-4f)) return false; return true; };
        size_t at = 0;
        while (at < fed.size() && ! same (0, at)) ++at;
        if (at == fed.size()) { t.problem = "the take is not what came in"; return t; }
        for (int i = 0; i < t.samples; ++i, ++at)
        {
            if (at < fed.size() && std::abs (x[i] - fed[at]) <= 1.0e-4f) continue;
            const size_t was = at;
            while (at < fed.size() && ! same (i, at)) ++at;
            ++t.breaks;
            if (at == fed.size()) { t.problem = "the take is not what came in, from sample " + juce::String (i); return t; }
            t.missing += (int) (at - was);
        }
        return t;
    }

    static void tests (const juce::File& dir)
    {
        // an engine of its own, with a card that has an input (the self-test's has none), set up as the app's
        te::Engine engine { "TonkoriSelfTestRecording", std::make_unique<HeadlessUI>(), std::make_unique<tonkori::EngineBehaviour>() };
        tonkori::EngineProfile::applyToEngine (engine);
        te::HostedAudioDeviceInterface::Parameters hp;
        hp.sampleRate = rate; hp.blockSize = block; hp.inputChannels = 2; hp.outputChannels = 2;
        engine.getDeviceManager().getHostedAudioDeviceInterface().initialise (hp);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);

        auto say = [] (const Take& t) { return t.problem.isNotEmpty() ? t.problem : juce::String (t.samples) + " samples, " + juce::String (t.breaks) + " gaps, " + juce::String (t.missing) + " samples missing"; };
        const auto quiet = record (engine, dir, "take-quiet", 3.0, 0, 1);
        check (quiet.problem.isEmpty() && quiet.breaks == 0, "Record from the card's input: every sample that came in is in the take (" + say (quiet) + ")");

        const auto busy = record (engine, dir, "take-busy", 6.0, 40, 50);
        engine.getDeviceManager().setCpuLimitBeforeMuting (0.98);
        const auto engines = record (engine, dir, "take-engines-way", 6.0, 40, 50);                     // the engine's own way, for comparison
        engine.getDeviceManager().setCpuLimitBeforeMuting (tonkori::EngineProfile::neverSilenced);
        check (busy.problem.isEmpty() && busy.breaks == 0 && busy.held > 10,
               "  and with the audio thread held up for 40 ms, " + juce::String (busy.held) + " times in six seconds (" + say (busy) + "; the engine's own way: " + say (engines) + ")");
    }
}
