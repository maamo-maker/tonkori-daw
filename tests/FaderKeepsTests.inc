// Self-test group 166: a fader keeps what you set (the owner, 14 Dec: "fader settings don't save. This is an ongoing
// issue. Please fix this first.").
//
// The cause: automation writing was on in every session nobody had set it in. The engine's default is on, and Tonkori's
// session mode defaulted to Touch. So a fader moved while the session played was recorded as Touch automation, and when
// it was let go it glided back to where it was. After one such pass, the track's volume lane, not its fader, set the
// level at every playback and every reopening.
//
// Now a session plays its automation back and writes none (Read) until Automation Write or a mode is chosen, and a
// session saved by an earlier build opens in Read unless its mode was chosen there. A chosen mode is kept.
//
// The checks open sessions as the app does (MainComponent::loadEdit: the engine loads the file, then
// tonkori::automodes::settleOnOpen), and move faders as the mixer does (a gesture around setVolumeDb).

namespace faderkeepstest
{
    namespace am = tonkori::automodes;

    inline void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    inline std::unique_ptr<te::Edit> openAsTheApp (te::Engine& engine, const juce::File& f)
    {
        auto edit = f.existsAsFile() ? te::loadEditFromFile (engine, f) : te::createEmptyEdit (engine, f);
        if (edit == nullptr) return {};
        tonkori::EngineProfile::applyToEdit (*edit);
        am::settleOnOpen (*edit);
        te::EditFileOperations (*edit).save (true, true, false);      // the app saves a session as it opens it
        return edit;
    }

    /** A session as an earlier build wrote it: no mode chosen, so the engine's default (writing on) was in force. */
    inline juce::File earlierSession (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        auto f = dir.getChildFile (name + ".tracktionedit");
        f.deleteFile();
        auto edit = te::createEmptyEdit (engine, f);
        tonkori::EngineProfile::applyToEdit (*edit);
        edit->ensureNumberOfAudioTracks (2);
        te::EditFileOperations (*edit).save (true, true, false);
        return f;
    }

    inline bool playFor (te::Edit& edit)
    {
        auto& tcp = edit.getTransport();
        tcp.ensureContextAllocated();
        tcp.setPosition (te::TimePosition());
        tcp.play (false);
        const auto started = juce::Time::getMillisecondCounter();
        while (! tcp.isPlaying() && juce::Time::getMillisecondCounter() - started < 2000) pump (10);
        return tcp.getCurrentPlaybackContext() != nullptr && tcp.getCurrentPlaybackContext()->isPlaying();
    }

    inline void stop (te::Edit& edit)
    {
        edit.getTransport().stop (false, true);
        edit.getAutomationRecordManager().punchOut (false);
        pump (50);
    }

    /** The mixer's fader drag: a gesture, the level set, the gesture ended. Returns whether the engine recorded it. */
    inline bool dragFader (te::Edit& edit, te::AudioTrack& t, float db)
    {
        auto* vp = t.getVolumePlugin();
        if (vp == nullptr) return false;
        vp->volParam->parameterChangeGestureBegin();
        const bool recording = edit.getAutomationRecordManager().isParameterRecording (vp->volParam.get());
        vp->setVolumeDb (db);
        pump (30);
        vp->volParam->parameterChangeGestureEnd();
        pump (30);
        return recording;
    }

    inline bool near (float a, float b) { return std::abs (a - b) < 0.01f; }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // 1. a new session plays automation back and writes none
        {
            auto f = dir.getChildFile ("faders166-new.tracktionedit");
            f.deleteFile();
            auto edit = openAsTheApp (engine, f);
            check (edit != nullptr && am::mode (*edit) == am::Mode::read && ! edit->getAutomationRecordManager().isWritingAutomation()
                   && edit->getAutomationRecordManager().isReadingAutomation(),
                   "A new session: automation Read (it plays back, nothing is written until Automation Write or a mode is chosen)");
        }

        // 2. a session saved by an earlier build, no mode chosen: Read when opened
        {
            auto f = earlierSession (engine, dir, "faders166-earlier");
            auto edit = openAsTheApp (engine, f);
            check (edit != nullptr && am::mode (*edit) == am::Mode::read && ! edit->getAutomationRecordManager().isWritingAutomation(),
                   "A session saved before this build, no mode chosen: it opens in Read, not writing");
        }

        // 3. a session whose mode was chosen keeps it (Touch here, written as Automation Write and the Mode menu write it)
        {
            auto f = earlierSession (engine, dir, "faders166-chosen");
            {
                auto edit = te::loadEditFromFile (engine, f);
                am::setMode (*edit, am::Mode::touch);
                te::EditFileOperations (*edit).save (true, true, false);
            }
            auto edit = openAsTheApp (engine, f);
            check (edit != nullptr && am::mode (*edit) == am::Mode::touch && edit->getAutomationRecordManager().isWritingAutomation(),
                   "A session whose mode was chosen (Touch) keeps it when opened");
        }

        // 4. playing, a fader moved and let go: not recorded; it stays where it was put; saved and opened again, the same
        {
            auto f = earlierSession (engine, dir, "faders166-play");
            float before = 0.0f, during = 0.0f, after = 0.0f, reopened = 0.0f;
            int points = -1, pointsReopened = -1;
            bool playing = false, recorded = true;
            {
                auto edit = openAsTheApp (engine, f);
                auto* t = te::getAudioTracks (*edit)[0];
                auto* vp = t->getVolumePlugin();
                before = vp->getVolumeDb();
                playing = playFor (*edit);
                recorded = dragFader (*edit, *t, -14.0f);
                during = vp->getVolumeDb();
                pump (200);
                stop (*edit);
                after = vp->getVolumeDb();
                points = vp->volParam->getCurve().getNumPoints();
                te::EditFileOperations (*edit).save (true, true, false);
            }
            {
                auto edit = openAsTheApp (engine, f);
                auto* vp = te::getAudioTracks (*edit)[0]->getVolumePlugin();
                reopened = vp->getVolumeDb();
                pointsReopened = vp->volParam->getCurve().getNumPoints();
            }
            check (playing && ! recorded,
                   "Playing in a session nobody set a mode in: a fader drag is not recorded as automation (it was, as Touch)"
                   + juce::String (playing ? "" : " [the transport did not play]"));
            check (near (during, -14.0f) && near (after, -14.0f) && points == 0,
                   "Let go, and the session stopped: the fader stays at -14 dB (was " + juce::String (before, 2) + "), with no automation point ("
                   + juce::String (after, 2) + " dB, " + juce::String (points) + " points)");
            check (near (reopened, -14.0f) && pointsReopened == 0,
                   "Saved and opened again: the fader is at -14 dB (" + juce::String (reopened, 2) + " dB, " + juce::String (pointsReopened) + " points)");
        }

        // 5. Automation Write chosen: a fader moved while playing is recorded, as before
        {
            auto f = earlierSession (engine, dir, "faders166-write");
            auto edit = openAsTheApp (engine, f);
            am::setMode (*edit, am::Mode::touch);
            auto* t = te::getAudioTracks (*edit)[0];
            const bool playing = playFor (*edit);
            const bool recorded = dragFader (*edit, *t, -20.0f);
            stop (*edit);
            am::setMode (*edit, am::Mode::read);
            check (playing && recorded, "Automation Write chosen (Touch): a fader moved while playing is recorded, as before");
        }

        // 6. a fader whose lane holds points: the mixer says so when it is moved with the session stopped
        {
            auto f = earlierSession (engine, dir, "faders166-lane");
            auto edit = openAsTheApp (engine, f);
            auto* t = te::getAudioTracks (*edit)[0];
            t->setName ("Bass");
            auto* vp = t->getVolumePlugin();
            const auto none = am::followsLane (*t, *vp->volParam);
            auto& c = vp->volParam->getCurve();
            c.addPoint (te::TimePosition::fromSeconds (0.0), te::decibelsToVolumeFaderPosition (-6.0f), 0.0f, nullptr);
            c.addPoint (te::TimePosition::fromSeconds (4.0), te::decibelsToVolumeFaderPosition (-12.0f), 0.0f, nullptr);
            const auto two = am::followsLane (*t, *vp->volParam);
            check (none.isEmpty() && two.contains ("Bass") && two.contains ("Clear This Track's Automation"),
                   "A fader that follows a lane of 2 points: moving it stopped says so and how to keep a fixed level (\"" + two + "\")");
        }
    }
}
