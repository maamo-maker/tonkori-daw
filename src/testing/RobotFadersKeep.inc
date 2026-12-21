// A fader keeps what you set: the robot's part (self-test group 166 has the engine's part). Included inside the Robot
// class by Robot.inc; the MIDI robot runs it after the Stability steps, whose helpers it uses.
//
// The owner, 14 Dec: "fader settings don't save. This is an ongoing issue." Automation writing was on in every session
// nobody had set it in, in Touch, so a fader dragged while the session played was recorded and glided back when let go,
// and the lane then set the level. Here the session plays, track 1's fader is dragged with the mouse and let go, and
// it must stay there with nothing recorded; then the session is saved and opened again, and it must be where it was.

    double fkBefore = 0.0, fkDragged = 0.0, fkAt = 0.0;
    bool fkDone = false;
    juce::File fkFile;
    juce::String fkHeldMenu;                  // the surface of a right-click menu still held as the session changed

    void buildFaderKeepsSteps()
    {
        S ("Faders keep: the mixer shown, the session playing", [this]
           {
               mixerAsItComes (true);                   // whatever an earlier robot run left (Build 70)
               playLooping();
           },
           [this]
           {
               // the session's mode is Read: nothing here chose another (run 244 ran in Touch, which the automation
               // steps above left behind when Touch was the default)
               namespace am = tonkori::automodes;
               if (edit() && (am::mode (*edit()) != am::Mode::read || edit()->getAutomationRecordManager().isWritingAutomation()))
                   return "the session is not in Read (mode " + juce::String ((int) am::mode (*edit())) + ", writing "
                        + (edit()->getAutomationRecordManager().isWritingAutomation() ? "on" : "off") + ")";
               return isPlaying() && stabilityStripSlider (false) != nullptr ? juce::String() : juce::String ("not playing, or no fader for track 1");
           }, 3000);

        S ("Faders keep: playing, track 1's fader dragged down with the mouse and let go stays there, and nothing is recorded", [this]
           {
               fkDone = false;
               auto* f = stabilityStripSlider (false);
               auto* vp = stabilityVolume();
               if (f == nullptr || vp == nullptr) return;
               fkBefore = vp->getVolumeDb();
               const juce::Point<float> thumb ((float) f->getWidth() * 0.5f, (float) f->getPositionOfValue (f->getValue()));
               stabilityDrag (*f, thumb, { 0.0f, 30.0f });
               fkDragged = vp->getVolumeDb();
               fkAt = juce::Time::getMillisecondCounterHiRes();
               fkDone = true;
           },
           [this]
           {
               if (! fkDone) return juce::String ("no fader to drag");
               if (juce::Time::getMillisecondCounterHiRes() - fkAt < 1200.0) return juce::String ("waiting 1.2 s after letting go");
               auto* vp = stabilityVolume();
               if (vp == nullptr) return juce::String ("track 1 has no volume");
               const auto now = vp->getVolumeDb();
               const int points = vp->volParam->getCurve().getNumPoints();
               const auto said = " (" + juce::String (fkBefore, 2) + " dB, dragged to " + juce::String (fkDragged, 2) + ", now "
                               + juce::String (now, 2) + ", " + juce::String (points) + " automation points)";
               if (! isPlaying()) return "the session stopped" + said;
               if (std::abs (fkDragged - fkBefore) < 1.0) return "the drag did not move the fader" + said;
               if (std::abs (now - fkDragged) > 0.05) return "the fader went back after it was let go" + said;
               if (points > 0) return "the drag was recorded as automation" + said;
               return juce::String();
           }, 3000);

        S ("Faders keep: stopped, saved and opened again, track 1's fader is where it was let go", [this]
           {
               if (edit()) edit()->getTransport().stop (false, false);
               // a right-click menu the robot still holds keeps this session's tracks (its actions hold them): they
               // would outlive the session about to close and be freed at quit (run 237: SIGSEGV under ~Robot)
               fkHeldMenu = shown.has_value() ? shown->surface : juce::String();
               invoke (Cmd::save);
               fkFile = current();
               mc.loadEdit (fkFile);
           },
           [this]
           {
               if (fkHeldMenu.isNotEmpty()) return "the robot still held the " + fkHeldMenu + " right-click menu, so its tracks outlived the session";
               if (current() != fkFile) return "opened " + current().getFileName() + ", not " + fkFile.getFileName();
               auto* vp = stabilityVolume();
               if (vp == nullptr) return juce::String ("track 1 has no volume");
               const auto now = vp->getVolumeDb();
               return std::abs (now - fkDragged) <= 0.05 && vp->volParam->getCurve().getNumPoints() == 0 ? juce::String()
                    : "it opened at " + juce::String (now, 2) + " dB, not " + juce::String (fkDragged, 2)
                      + " (" + juce::String (vp->volParam->getCurve().getNumPoints()) + " automation points)";
           }, 3500);

        S ("Faders keep: hide the mixer", [this] { if (mc.view && mc.view->showMixer) invoke (Cmd::toggleMixer); }, [] { return juce::String(); }, 400);
    }
