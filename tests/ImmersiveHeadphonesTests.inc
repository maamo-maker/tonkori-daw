// Lane D: headphones beside the speakers (Build 54's deferred row). Included by tests/EngineSelfTest.cpp; group 74.
//
// The speaker bus rendered by the Binaural processor to a device pair of its own while the speakers play:
//   - the speakers' output is unchanged, bit for bit, with the headphones on (the bus rendered both ways, and the
//     device's speaker outputs played both ways);
//   - the headphone pair equals the Binaural processor on the bus, sample for sample, at the speakers' own time plus
//     the processor's latency and nothing more;
//   - that latency (128 samples) is what the headphones report.

#include "../src/immersive/Headphones.h"

namespace headphonestest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace hp = tonkori::immersive::headphones;
    namespace bi = tonkori::immersive::binaural;
    using namespace tracktion::literals;

    inline juce::AudioBuffer<float> renderBus (te::Engine& engine, te::Edit& edit, te::Track& bus, int channels, double seconds, const juce::File& out)
    {
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &bus });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (channels);
        p.ditheringEnabled = false;
        out.deleteFile();
        double r = 0;
        return readAll (te::Renderer::renderToFile ("headphones", p), r);
    }

    /** Plays the session from the start through the engine's hosted device (four outputs: 1+2 and 3+4), as the
        sound card calls it, and returns what each output played. */
    inline juce::AudioBuffer<float> play (te::Engine& engine, te::Edit& edit, double seconds)
    {
        const int block = 512;
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        auto& transport = edit.getTransport();
        transport.ensureContextAllocated();
        transport.setPosition (0_tp);
        transport.play (false);
        const int blocks = (int) std::ceil (seconds * 48000.0 / block);
        juce::AudioBuffer<float> all (4, blocks * block), buf (4, block);
        juce::MidiBuffer midi;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            hosted.processBlock (buf, midi);
            for (int c = 0; c < 4; ++c) all.copyFrom (c, b * block, buf, c, 0, block);
            if (b % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        transport.stop (false, false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        return all;
    }

    /** Where `part` (its first `len` samples from `from`) starts in `whole`'s channel: the first exact match, or -1. */
    inline int find (const float* whole, int wholeLen, const float* part, int from, int len)
    {
        for (int s = 0; s + len <= wholeLen; ++s)
        {
            bool same = true;
            for (int i = 0; i < len && same; ++i) same = whole[s + i] == part[from + i];
            if (same) return s;
        }
        return -1;
    }

    inline bool sameBits (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples() || a.getNumSamples() == 0) return false;
        for (int c = 0; c < a.getNumChannels(); ++c)
            if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) a.getNumSamples()) != 0) return false;
        return true;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        hp::registerType (engine);
        const double rate = 48000.0;
        const auto folder = dir.getChildFile ("headphones");
        folder.deleteRecursively(); folder.createDirectory();
        bi::Library::defaultFolder() = folder.getChildFile ("HRTFs");

        // the engine's virtual sound card with two pairs: the speakers on 1+2, the headphones on 3+4
        auto& dm = engine.getDeviceManager();
        te::HostedAudioDeviceInterface::Parameters hpar;
        hpar.sampleRate = rate;
        hpar.blockSize = 512;
        hpar.inputChannels = 0;
        hpar.outputChannels = 4;
        dm.getHostedAudioDeviceInterface().initialise (hpar);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

        // a 5.1 session whose speaker bus carries a 5.1 bed of noise (a bed in the output layout plays straight through)
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Headphones.tracktionedit"));
        tonkori::EngineProfile::applyToEdit (*edit);
        im::scene::setOutputLayout (*edit, im::preset ("5.1"), nullptr);
        edit->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*edit).save (true, true, false);
        juce::AudioBuffer<float> noise (6, (int) (rate * 2.0));
        juce::Random rnd (74);
        for (int c = 0; c < 6; ++c)
            for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, (rnd.nextFloat() * 2.0f - 1.0f) * 0.2f);
        const auto bedFile = folder.getChildFile ("bed 5.1.wav");
        writeWav (bedFile, noise, rate, 32);
        auto* t = te::getAudioTracks (*edit)[0];
        t->insertWaveClip ("bed", bedFile, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
        ie::makeBed (*edit, *t, "5.1", nullptr);
        auto* bus = ie::speakerBus (*edit);
        if (bus == nullptr) { check (false, "Headphones: the session has a speaker bus"); return; }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);

        // without headphones
        const auto busOff = renderBus (engine, *edit, *bus, 6, 1.5, folder.getChildFile ("bus off.wav"));
        const auto liveOff = play (engine, *edit, 1.5);

        // the monitor section's choice: Headphones on outputs 3+4
        auto* phones = hp::setOutput (*edit, 2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        check (phones != nullptr && phones->pair() == 2 && hp::find (*edit) == phones,
               "Headphones: the monitor section's Headphones output puts the headphone feed on the speaker bus, to outputs 3+4");
        if (phones == nullptr) return;
        const auto busOn = renderBus (engine, *edit, *bus, 6, 1.5, folder.getChildFile ("bus on.wav"));
        const auto liveOn = play (engine, *edit, 1.5);

        // 1. the speakers, bit for bit
        check (sameBits (busOff, busOn), "Headphones on: the speaker bus renders bit for bit as with them off (6 channels, 1.5 s)");
        juce::AudioBuffer<float> spkOff (2, liveOff.getNumSamples()), spkOn (2, liveOn.getNumSamples());
        for (int c = 0; c < 2; ++c) { spkOff.copyFrom (c, 0, liveOff, c, 0, liveOff.getNumSamples()); spkOn.copyFrom (c, 0, liveOn, c, 0, liveOn.getNumSamples()); }
        const int len = 4096, from = 24000;                         // half a second in
        const int sOff = find (spkOff.getReadPointer (0), spkOff.getNumSamples(), busOff.getReadPointer (0), from, len);
        const int sOn = find (spkOn.getReadPointer (0), spkOn.getNumSamples(), busOn.getReadPointer (0), from, len);
        bool speakersSame = sOff >= 0 && sOn >= 0;
        for (int c = 0; c < 2 && speakersSame; ++c)
            for (int i = 0; i < 24000 && speakersSame; ++i)
            {
                const float a = spkOff.getSample (c, sOff - from + 24000 + i), b = spkOn.getSample (c, sOn - from + 24000 + i);
                speakersSame = std::memcmp (&a, &b, sizeof (float)) == 0;
            }
        check (speakersSame, "Headphones on: the speakers' outputs (1+2) play bit for bit as with them off, half a second of them (found at "
                             + juce::String (sOff) + " and " + juce::String (sOn) + ")");

        // 2. the headphone pair: the Binaural processor on the bus, at the speakers' time
        im::BinauralProcessor ref;
        ref.setAutoLayout ("5.1");
        ref.setPlayConfigDetails (6, 6, rate, 512);
        ref.prepare (rate, 512, 6);
        juce::AudioBuffer<float> refOut (2, busOn.getNumSamples());
        for (int at = 0; at < busOn.getNumSamples(); at += 512)
        {
            const int n = std::min (512, busOn.getNumSamples() - at);
            juce::AudioBuffer<float> io (6, n);
            for (int c = 0; c < 6; ++c) io.copyFrom (c, 0, busOn, c, at, n);
            ref.process (io, nullptr);
            refOut.copyFrom (0, at, io, 0, 0, n);
            refOut.copyFrom (1, at, io, 1, 0, n);
        }
        double worst = sOn >= 0 ? 0.0 : 1.0;
        double level = 0;
        if (sOn >= 0)
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 48000; ++i)
                {
                    const int k = sOn - from + 12000 + i;
                    if (k < 0 || k >= liveOn.getNumSamples()) { worst = 1.0; break; }
                    worst = std::max (worst, (double) std::abs (liveOn.getSample (2 + c, k) - refOut.getSample (c, 12000 + i)));
                    level = std::max (level, (double) std::abs (refOut.getSample (c, 12000 + i)));
                }
        check (level > 0.01 && worst < 1.0e-6,
               "Headphones: outputs 3+4 equal the Binaural processor on the bus, at the speakers' own time (a second of both ears: worst "
               + juce::String (worst, 9) + ", the ears peaking at " + juce::String (level, 3) + ")");

        // 3. the latency, reported: the processor's, and the headphones add none of their own (their pair arrives in the
        //    same callback as the speakers')
        const auto text = hp::describe (phones);
        check (phones->latencySamples() == bi::Renderer::partition && text.contains ("128 samples"),
               "Headphones: their latency is reported, " + juce::String (phones->latencySamples()) + " samples after the speakers: \"" + text + "\"");

        // 4. off again: outputs 3+4 silent, the feed left on the bus doing nothing
        hp::setOutput (*edit, -1);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        const auto liveAgain = play (engine, *edit, 1.0);
        const float spill = std::max (liveAgain.getMagnitude (2, 0, liveAgain.getNumSamples()), liveAgain.getMagnitude (3, 0, liveAgain.getNumSamples()));
        check (phones->pair() < 0 && spill == 0.0f && liveAgain.getMagnitude (0, 0, liveAgain.getNumSamples()) > 0.01f,
               "Headphones off: outputs 3+4 are silent while the speakers play");

        // the session keeps the choice and the HRTF set (the processor's own)
        hp::setOutput (*edit, 2);
        phones->processor().chooseHrtf (bi::Library::shippedName());
        te::EditFileOperations (*edit).save (true, true, false);
        edit.reset();
        auto again = te::loadEditFromFile (engine, folder.getChildFile ("Headphones.tracktionedit"));
        auto* back = again != nullptr ? hp::find (*again) : nullptr;
        check (back != nullptr && back->pair() == 2 && back->processor().hrtfName() == bi::Library::shippedName(),
               "Headphones: the session keeps the headphone output and the HRTF set chosen in the processor");
        again.reset();

        // the engine's virtual sound card as the self-test had it
        hpar.outputChannels = 2;
        dm.getHostedAudioDeviceInterface().initialise (hpar);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
}
