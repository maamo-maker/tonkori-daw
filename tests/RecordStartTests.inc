// Included by EngineSelfTest.cpp. Where Record starts (group 195): the owner, 18 Dec, "in the DAW I can't place the
// cursor in the timeline to record without it restarting from the beginning". Written before the fix.
//
//   Stopped, with the cursor put on the timeline, Record records from the cursor: the take begins there (a track
//   recorded into another, as Build 66 does it; what the take holds, sample for sample, is group 192's). Pre-roll starts
//   it the pre-roll's length earlier; a count-in plays before it and records nothing. Punch starts at its range, and
//   Loop at the loop's start, by their own rules (model/RecordStart.h); the app follows the same plan.

namespace recordstarttest
{
    namespace rf = tonkori::recordfrom;
    namespace rs = tonkori::recordstart;

    static constexpr double rate = 48000.0, timeline = 4.0, clipStart = 0.5, clipEnd = 2.5;

    /** One take on `dest`, started as the app starts one: the transport put where `from` says, then Record, for
        `length` seconds through the engine's device. The take laid out on the timeline from 0 s (silence elsewhere);
        `startedAt` is where the engine put the take's clip, or -1 when nothing was recorded. */
    static juce::AudioBuffer<float> take (te::Engine& engine, te::Edit& edit, te::AudioTrack& dest, te::TimePosition from, double length,
                                          double& startedAt)
    {
        auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
        const int block = 512;
        auto& transport = edit.getTransport();
        transport.ensureContextAllocated();
        for (auto* c : dest.getClips()) c->removeFromParent();
        for (auto* in : edit.getEditInputDevices().getDevicesForTargetTrack (dest)) in->setRecordingEnabled (dest.itemID, true);
        recordfromtest::settle (edit);
        transport.setPosition (from);
        transport.record (false);

        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        const int blocks = (int) std::ceil ((length + 0.1) * rate / block);
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            hosted.processBlock (buf, midi);
            if (b % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        }
        transport.stop (false, true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        for (auto* in : edit.getEditInputDevices().getDevicesForTargetTrack (dest)) in->setRecordingEnabled (dest.itemID, false);

        juce::AudioBuffer<float> out (2, (int) (rate * timeline));
        out.clear();
        startedAt = -1.0;
        auto* clip = dynamic_cast<te::WaveAudioClip*> (dest.getClips().getLast());
        if (clip == nullptr) return out;
        double r = 0;
        const auto audio = readAll (clip->getSourceFileReference().getFile(), r);
        const auto pos = clip->getPosition();
        startedAt = pos.getStart().inSeconds();
        const auto start = (int) std::llround (pos.getStart().inSeconds() * rate);
        const auto end = (int) std::llround (pos.getEnd().inSeconds() * rate);
        const auto offset = (int) std::llround (pos.getOffset().inSeconds() * rate);
        for (int c = 0; c < 2 && audio.getNumChannels() > 0; ++c)
            for (int i = juce::jmax (0, start); i < juce::jmin (end, out.getNumSamples()); ++i)
                if (const int s = i - start + offset; s >= 0 && s < audio.getNumSamples())
                    out.setSample (c, i, audio.getSample (juce::jmin (c, audio.getNumChannels() - 1), s));
        return out;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = newEdit (engine, dir, "recordstart", 2);
        auto tracks = te::getAudioTracks (*edit);
        auto* source = tracks[0];   source->setName ("Source");
        auto* dest = tracks[1];     dest->setName ("Dest");

        juce::Random rng (195);
        juce::AudioBuffer<float> noise (2, (int) ((clipEnd - clipStart) * rate));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.5f);
        const auto noiseFile = dir.getChildFile ("recordstart-noise.wav");
        writeWav (noiseFile, noise, rate, 32);
        source->insertWaveClip ("noise", noiseFile, { { te::TimePosition::fromSeconds (clipStart), te::TimePosition::fromSeconds (clipEnd) }, {} }, false);
        rf::setSource (*dest, *source, rf::Tap::preFx, false, nullptr);

        recordfromtest::prepareDevice (engine, *edit);
        auto& transport = edit->getTransport();
        const auto secs = [] (double s) { return te::TimePosition::fromSeconds (s); };

        // a pass not checked: the first recording of a session sets up its files and threads
        { double at = 0; (void) take (engine, *edit, *dest, 0_tp, 0.5, at); }

        const double cursor = 1.2, length = 1.0;
        auto measure = [&] (const rs::Options& o, double rollSeconds, const juce::String& what, double want)
        {
            const auto p = rs::plan (transport.getLoopRange(), secs (cursor), o);
            double at = 0;
            (void) take (engine, *edit, *dest, p.from, rollSeconds + length, at);
            check (std::abs (at - want) < 0.002 && std::abs (p.takeBegins.inSeconds() - want) < 1.0e-9,
                   "Record from the cursor, " + what + ": the take begins at " + juce::String (at, 4) + " s (" + juce::String (want, 4) + ")");
        };

        // stopped, the cursor at 1.2 s: the take begins there
        measure ({}, 0.0, "the cursor at 1.2 s", cursor);

        // pre-roll 0.5 s: the transport and the take begin that much earlier
        { rs::Options o; o.preRollOn = true; o.preRollSeconds = 0.5; measure (o, 0.5, "with a pre-roll of 0.5 s", cursor - 0.5); }

        // a one-bar count-in plays first and records nothing: the take still begins at the cursor
        {
            edit->setCountInMode (te::Edit::CountIn::oneBar);
            recordfromtest::settle (*edit);
            const double bar = edit->tempoSequence.getTimeSigAt (0_tp).numerator * 60.0 / edit->tempoSequence.getTempoAt (0_tp).getBpm();
            measure ({}, bar + 0.5, "after a one-bar count-in", cursor);
            edit->setCountInMode (te::Edit::CountIn::none);
            recordfromtest::settle (*edit);
        }

        // the plan alone: where each case starts
        {
            const te::TimeRange range { secs (4.0), secs (8.0) };
            auto from = [&] (double c, bool loop, bool punch, bool pre) { rs::Options o; o.loop = loop; o.punch = punch; o.preRollOn = pre; o.preRollSeconds = 1.5; return rs::plan (range, secs (c), o).from.inSeconds(); };
            auto begins = [&] (double c, bool loop, bool punch, bool pre) { rs::Options o; o.loop = loop; o.punch = punch; o.preRollOn = pre; o.preRollSeconds = 1.5; return rs::plan (range, secs (c), o).takeBegins.inSeconds(); };
            bool ok = true;
            for (bool loop : { false, true })
                for (double c : { 1.0, 5.0, 10.0 })
                    ok = ok && from (c, loop, false, false) == c && begins (c, loop, false, false) == c && from (c, loop, false, true) == juce::jmax (0.0, c - 1.5);
            check (ok, "Where Play and Record start: at the cursor, before, inside or after the loop, with Loop on or off; a pre-roll earlier with that on");
            check (from (1.0, false, true, true) == 1.0 && from (5.0, false, true, false) == 4.0 && from (5.0, false, true, true) == 2.5 && from (10.0, true, true, false) == 4.0
                     && begins (1.0, true, true, false) == 4.0,
                   "Where Record starts with Punch on: at the cursor when that is before the range, else at the range less the pre-roll; the take is the range");
            rs::Options loop; loop.loop = true;
            check (rs::plan ({ secs (4.0), secs (5.0) }, secs (4.2), loop).loopTooShort && ! rs::plan ({ secs (4.0), secs (5.0) }, secs (6.0), loop).loopTooShort,
                   "A loop under two seconds: the plan says a take cannot go round it (and is not asked when the take begins after it)");
        }

        // Punch on, 2 to 3 s: the take begins at the punch range's start
        {
            transport.setLoopRange ({ secs (2.0), secs (3.0) });
            edit->recordingPunchInOut = true;
            recordfromtest::settle (*edit);
            rs::Options o; o.punch = true;
            measure (o, 2.0, "with Punch on from 2 s", 2.0);
            edit->recordingPunchInOut = false;
            recordfromtest::settle (*edit);
        }

        // Loop on, 0 to 3 s: the take begins at the cursor there too (group 228 has the passes that follow it)
        {
            transport.setLoopRange ({ secs (0.0), secs (3.0) });
            transport.looping = true;
            recordfromtest::settle (*edit);
            rs::Options o; o.loop = true;
            measure (o, 0.5, "with Loop on (0 to 3 s)", cursor);
            transport.looping = false;
            recordfromtest::settle (*edit);
        }
    }
}
