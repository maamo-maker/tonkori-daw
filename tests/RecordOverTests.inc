// Included by EngineSelfTest.cpp. Recording over a clip replaces it (group 206): the owner, 20 Dec, "Recording over a
// clip doesn't erase the clip. It's still there. Fix this!" Written before the fix.
//
//   Dest holds a clip (Old, 0 to 4 s). Dest records another track from 1 s for 1 s. As the stop returns, before the
//   session is saved: the main lane plays the new take from 1 to 2 s and Old either side of it, never both at once; Old
//   is kept whole on a take lane; the session saved then reopened is the same; Undo takes the recording back.

namespace recordovertest
{
    static constexpr double rate = 48000.0;

    inline juce::AudioBuffer<float> noise (int seed, double seconds, float level)
    {
        juce::Random g (seed);
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, (g.nextFloat() * 2.0f - 1.0f) * level);
        return b;
    }

    /** The largest difference between a region of two buffers, dB against full scale. */
    inline double diffDb (const juce::AudioBuffer<float>& a, int aFrom, const juce::AudioBuffer<float>& b, int bFrom, int n)
    {
        double w = 0.0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                if (aFrom + i < a.getNumSamples() && bFrom + i < b.getNumSamples())
                    w = std::max (w, (double) std::abs (a.getSample (c, aFrom + i) - b.getSample (c, bFrom + i)));
        return juce::Decibels::gainToDecibels (w, -300.0);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("record-over");
        folder.deleteRecursively();
        folder.createDirectory();
        auto edit = newEdit (engine, folder, "record-over", 2);
        auto tracks = te::getAudioTracks (*edit);
        auto* source = tracks[0]; source->setName ("Source");
        auto* dest = tracks[1];   dest->setName ("Dest");

        const auto srcAudio = noise (206, 4.0, 0.25f), oldAudio = noise (2060, 4.0, 0.25f);
        const auto srcFile = folder.getChildFile ("source.wav"), oldFile = folder.getChildFile ("old.wav");
        writeWav (srcFile, srcAudio, rate, 32);
        writeWav (oldFile, oldAudio, rate, 32);
        source->insertWaveClip ("Source", srcFile, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false);
        tonkori::recordfrom::setSource (*dest, *source, tonkori::recordfrom::Tap::preFx, false, nullptr);

        tonkori::takes::Absorber absorber (*edit);
        recordfromtest::prepareDevice (engine, *edit);

        auto pass = [&] (double from, double seconds)
        {
            auto& hosted = engine.getDeviceManager().getHostedAudioDeviceInterface();
            auto& transport = edit->getTransport();
            transport.ensureContextAllocated();
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) in->setRecordingEnabled (dest->itemID, true);
            recordfromtest::settle (*edit);
            transport.setPosition (te::TimePosition::fromSeconds (from));
            transport.record (false);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            for (int b = 0; b < (int) std::ceil ((seconds + 0.1) * rate / 512); ++b)
            {
                buf.clear();
                hosted.processBlock (buf, midi);
                if (b % 16 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            }
            transport.stop (false, true);
            const int filed = absorber.flush();                   // as the app does when the stop returns
            for (auto* in : edit->getEditInputDevices().getDevicesForTargetTrack (*dest)) in->setRecordingEnabled (dest->itemID, false);
            return filed;
        };

        // the first recording of a session sets up its files and threads: one pass on the empty track, then cleared
        (void) pass (3.0, 0.5);
        const int warmClips = dest->getClips().size();
        for (auto* c : dest->getClips()) c->removeFromParent();
        dest->insertWaveClip ("Old", oldFile, { { 0_tp, te::TimePosition::fromSeconds (4.0) }, {} }, false);
        recordfromtest::settle (*edit);

        edit->getUndoManager().beginNewTransaction ("Record");
        const int filed = pass (1.0, 1.0);
        check (filed >= 1, "Record over a clip: the new take is filed as the stop returns (" + juce::String (filed) + " filed, " + juce::String (dest->getClips().size())
                           + " clips on Dest; the warm-up pass made " + juce::String (warmClips) + "), before anything is saved");

        // the main lane: the take from 1 to 2 s, Old either side, nothing on top of anything
        juce::Array<te::Clip*> main;
        for (auto* c : dest->getClips()) if (tonkori::takes::laneOf (*c) == 0) main.add (c);
        bool overlapping = false;
        for (int i = 0; i < main.size(); ++i)
            for (int j = i + 1; j < main.size(); ++j)
                if (main[i]->getPosition().time.getIntersectionWith (main[j]->getPosition().time).getLength() > te::TimeDuration::fromSeconds (0.01)) overlapping = true;
        check (! overlapping && main.size() >= 2, "Record over a clip: on the main lane nothing lies on top of anything (" + juce::String (main.size()) + " clips)");
        bool oldKept = false;
        for (auto* c : dest->getClips())
            if (tonkori::takes::laneOf (*c) > 0 && c->getName().contains ("Old") && c->getPosition().getLength().inSeconds() > 3.99) oldKept = true;
        check (oldKept, "Record over a clip: Old is kept whole on a take lane");

        // what Dest plays: the take where it was recorded, Old elsewhere
        const auto out = renderTracks (engine, *edit, { dest }, folder.getChildFile ("dest.wav"), rate, 4.0, false);
        const double inTake = diffDb (out, (int) (1.1 * rate), srcAudio, (int) (1.1 * rate), (int) (0.8 * rate));
        const double before = diffDb (out, (int) (0.2 * rate), oldAudio, (int) (0.2 * rate), (int) (0.6 * rate));
        const double after = diffDb (out, (int) (2.2 * rate), oldAudio, (int) (2.2 * rate), (int) (1.6 * rate));
        check (inTake < -100.0, "Record over a clip: from 1 to 2 s Dest plays the new take alone (" + juce::String (inTake, 1) + " dB from it; Old under it would show)");
        check (before < -100.0 && after < -100.0, "Record over a clip: before 1 s and after 2 s Dest plays Old (" + juce::String (before, 1) + " and " + juce::String (after, 1) + " dB)");

        // kept with the session
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto again = te::loadEditFromFile (engine, edit->editFileRetriever());
            again->dispatchPendingUpdatesSynchronously();
            int mainClips = 0, laneClips = 0;
            for (auto* t : te::getAudioTracks (*again))
                if (t->getName() == "Dest")
                    for (auto* c : t->getClips()) (tonkori::takes::laneOf (*c) == 0 ? mainClips : laneClips)++;
            check (mainClips == main.size() && laneClips >= 2, "Record over a clip: saved and opened again, the same lanes (" + juce::String (mainClips) + " on the main lane, "
                                                               + juce::String (laneClips) + " on take lanes)");
        }

        // Undo takes the recording back: Old alone again
        edit->getUndoManager().beginNewTransaction();
        edit->getUndoManager().undo();
        edit->dispatchPendingUpdatesSynchronously();
        int left = 0; bool onlyOld = true;
        for (auto* c : dest->getClips()) { ++left; if (! c->getName().contains ("Old")) onlyOld = false; }
        check (left == 1 && onlyOld, "Record over a clip: Undo takes the recording back (" + juce::String (left) + " clip left)");
    }
}
