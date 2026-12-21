// Included by EngineSelfTest.cpp: group 205 (Branch 1, found by the smoothness pass's robot). Playing a session is no
// edit: with its faders and pans automated, playing the 128-track stress session made Save available, because the
// values that follow their curves are written into the session as they play (PLUGIN.volume and PLUGIN.pan) and the
// save point counted those writes as edits. Written before the fix.

namespace playsavetest
{
    namespace sp = tonkori::savepoint;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto f = dir.getChildFile ("playsave.tracktionedit");
        f.deleteFile();
        auto edit = te::createEmptyEdit (engine, f);
        edit->ensureNumberOfAudioTracks (2);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);             // past Tracktion's own clean-after-load
        auto* vp = te::getAudioTracks (*edit)[0]->getVolumePlugin();
        auto* other = te::getAudioTracks (*edit)[1]->getVolumePlugin();
        if (vp == nullptr || other == nullptr) { check (false, "Playing is no edit: the tracks have faders"); return; }
        for (double at : { 0.0, 2.0, 4.0 })
        {
            vp->volParam->getCurve().addPoint (te::TimePosition::fromSeconds (at), te::decibelsToVolumeFaderPosition ((float) (-20.0 + 5.0 * at)), 0.0f, nullptr);
            vp->panParam->getCurve().addPoint (te::TimePosition::fromSeconds (at), (float) (at / 4.0 - 0.5), 0.0f, nullptr);
        }
        te::EditFileOperations (*edit).save (true, true, false);
        savepointtest::settle (*edit);
        sp::Watch watch (*edit);
        check (! edit->hasChangedSinceSaved(), "Playing is no edit: saved, the session is clean");

        // what the engine does while it plays: the fader and the pan follow their curves, and their values are written back
        for (double at = 0.25; at < 4.0; at += 0.25)
        {
            vp->volParam->updateFromAutomationSources (te::TimePosition::fromSeconds (at));
            vp->panParam->updateFromAutomationSources (te::TimePosition::fromSeconds (at));
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
        savepointtest::settle (*edit);
        const auto followed = vp->getVolumeDb();
        check (followed > -19.0f && ! edit->hasChangedSinceSaved(),
               "Playing is no edit: a fader and a pan following their curves (now " + juce::String (followed, 1) + " dB) leave Save greyed");

        // a tempo update tells every MIDI clip its "mute" changed, so the MIDI editor redraws (Tracktion's
        // MidiClip::pitchTempoTrackChanged), though nothing did: the robot's spy saw MIDICLIP.mute while playing
        {
            auto* t = te::getAudioTracks (*edit)[1];
            auto mc = t->insertMIDIClip ("Notes", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr);
            if (mc != nullptr) mc->getSequence().addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            savepointtest::settle (*edit);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);         // past the undo timer, which marks the insert
            te::EditFileOperations (*edit).save (true, true, false);
            savepointtest::settle (*edit);
            const bool cleanBefore = ! edit->hasChangedSinceSaved();
            sp::Watch watch2 (*edit);
            if (mc != nullptr) mc->state.sendPropertyChangeMessage (te::IDs::mute);
            savepointtest::settle (*edit);
            check (cleanBefore && mc != nullptr && ! edit->hasChangedSinceSaved(),
                   juce::String ("Playing is no edit: a MIDI clip told its mute changed when it did not (a tempo update) leaves Save greyed")
                   + (cleanBefore ? "" : " (the session was not clean before it)"));
            if (mc != nullptr)
            {
                mc->setMuted (true);
                savepointtest::settle (*edit);
                check (edit->hasChangedSinceSaved(), "Playing is no edit, but muting a MIDI clip is one");
                mc->setMuted (false);
            }
            te::EditFileOperations (*edit).save (true, true, false);
            savepointtest::settle (*edit);
        }

        // a fader with no automation, moved by hand, still is an edit
        other->setVolumeDb (-6.0f);
        savepointtest::settle (*edit);
        check (edit->hasChangedSinceSaved(), "Playing is no edit, but a fader with no automation moved by hand is one");
    }
}
