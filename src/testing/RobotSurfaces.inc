// Build 56: the robot's control-surface steps (in the MIDI robot, after MIDI learn's). Included inside the Robot
// class by Robot.inc.
//
// On a Mac the robot makes a pair of virtual MIDI ports of its own and plays a Mackie Control on them (the
// emulator in tests/SurfaceEmulators.h): Transport > Control Surfaces... sets the surface up on those ports; the
// robot's display shows the session's track names; a fader moved on it moves track 1's volume (and Edit > Undo
// puts it back); Mute on strip 1 mutes the track and lights its LED. Elsewhere it opens and closes the window.

// (the emulator, tests/SurfaceEmulators.h, is included by MainSurfaces.inc, outside the class)

    struct SurfacePorts : public juce::MidiInputCallback
    {
        juce::CriticalSection lock;
        surfacetest::McuEmulator mcu;
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override { const juce::ScopedLock sl (lock); mcu.receive (m); }
    };
    SurfacePorts surfacePorts;
    std::unique_ptr<juce::MidiInput> surfaceDisplay;       // the robot's MCU: what Tonkori sends it
    std::unique_ptr<juce::MidiOutput> surfaceKeys;         // the robot's MCU: what it sends Tonkori
    float surfaceVolumeBefore = 0.0f;
    double surfaceAt = 0.0;                                // where the cursor was before the wheel turned
    juce::String surfaceClock;

    tonkori::ui::SurfacesPanel* surfacesPanel()
    {
        return mc.surfacesWindow != nullptr ? dynamic_cast<tonkori::ui::SurfacesPanel*> (mc.surfacesWindow->getContentComponent()) : nullptr;
    }

    void surfaceSend (const surfacetest::Messages& m)
    {
        if (surfaceKeys != nullptr) for (auto& x : m) surfaceKeys->sendMessageNow (x);
    }

    void buildSurfaceSteps()
    {
        S ("Transport > Control Surfaces...: the window opens", [this]
           {
              #if JUCE_MAC
               surfaceDisplay = juce::MidiInput::createNewDevice ("Tonkori Robot MCU", &surfacePorts);
               if (surfaceDisplay != nullptr) surfaceDisplay->start();
               surfaceKeys = juce::MidiOutput::createNewDevice ("Tonkori Robot MCU Keys");
              #endif
               invoke (Cmd::controlSurfaces);
           },
           [this] { return surfacesPanel() != nullptr && mc.surfacesWindow->isVisible() ? juce::String() : juce::String ("no window"); }, 800);

        SP ("Control Surfaces: a Mackie Control on the robot's ports, Apply: its display names the session's tracks", [this]
           {
               if (surfaceDisplay == nullptr || surfaceKeys == nullptr || surfacesPanel() == nullptr) return;
               surfacesPanel()->setAll ({ { "mcu", "Tonkori Robot MCU Keys", "Tonkori Robot MCU", true } });
               surfacesPanel()->applyNow();
           },
           [this]
           {
               if (surfaceDisplay == nullptr || surfaceKeys == nullptr) { log ("    (no virtual MIDI ports here: the surfaces are checked by the self-test, groups 104 to 106)"); return juce::String(); }
               const auto status = surfacesPanel() != nullptr ? surfacesPanel()->statusText() : juce::String();
               if (! status.contains ("in Tonkori Robot MCU Keys") || ! status.contains ("out Tonkori Robot MCU")) return "the window says: " + status;
               auto list = tonkori::groups::mixerTracks (*edit());
               if (list.isEmpty()) return juce::String ("no tracks");
               const juce::ScopedLock sl (surfacePorts.lock);
               const auto want = tonkori::surfaces::Protocol::displayable (list[0]->getName(), 6);
               return surfacePorts.mcu.nameOn (0) == want ? juce::String() : "the display's first name is '" + surfacePorts.mcu.nameOn (0) + "', not '" + want + "'";
           }, 600, 4000);

        SP ("Control Surfaces: fader 1 moved on the robot's surface (touched, to 0.5, let go) moves track 1's volume", [this]
           {
               if (surfaceKeys == nullptr || edit() == nullptr) return;
               auto list = tonkori::groups::mixerTracks (*edit());
               if (list.isEmpty()) return;
               surfaceVolumeBefore = list[0]->getVolumePlugin()->volParam->getCurrentNormalisedValue();
               surfaceSend (surfacetest::McuEmulator::touch (0, true));
               surfaceSend (surfacetest::McuEmulator::move (0, 0.3));
               surfaceSend (surfacetest::McuEmulator::move (0, 0.5));
               juce::Timer::callAfterDelay (200, [this] { surfaceSend (surfacetest::McuEmulator::touch (0, false)); });
           },
           [this]
           {
               if (surfaceKeys == nullptr) return juce::String();
               auto list = tonkori::groups::mixerTracks (*edit());
               const float v = list[0]->getVolumePlugin()->volParam->getCurrentNormalisedValue();
               return std::abs (v - 0.5f) < 1.0f / 1024.0f ? juce::String() : "track 1's volume is at " + juce::String (v, 4);
           }, 800, 4000);

        SP ("Control Surfaces: Edit > Undo puts track 1's volume back where the fader found it", [this]
           {
               if (surfaceKeys == nullptr) return;
               juce::Timer::callAfterDelay (300, [this] { invoke (Cmd::undo); });
           },
           [this]
           {
               if (surfaceKeys == nullptr) return juce::String();
               auto list = tonkori::groups::mixerTracks (*edit());
               const float v = list[0]->getVolumePlugin()->volParam->getCurrentNormalisedValue();
               return std::abs (v - surfaceVolumeBefore) < 1.0e-4f ? juce::String() : "the volume is " + juce::String (v, 4) + ", it was " + juce::String (surfaceVolumeBefore, 4);
           }, 900, 4000);

        SP ("Control Surfaces: Mute on strip 1 mutes track 1, and its LED lights on the surface", [this]
           {
               surfaceSend (surfacetest::McuEmulator::press (16, true));
               surfaceSend (surfacetest::McuEmulator::press (16, false));
           },
           [this]
           {
               if (surfaceKeys == nullptr) return juce::String();
               auto list = tonkori::groups::mixerTracks (*edit());
               const juce::ScopedLock sl (surfacePorts.lock);
               return list[0]->isMuted (false) && surfacePorts.mcu.lit (16) ? juce::String()
                    : juce::String ("muted: ") + (list[0]->isMuted (false) ? "yes" : "no") + ", LED: " + (surfacePorts.mcu.lit (16) ? "lit" : "dark");
           }, 600, 3000);

        SP ("Control Surfaces: the jog wheel, four steps on: the cursor goes, and the surface's clock with it", [this]
           {
               if (surfaceKeys == nullptr || edit() == nullptr) return;
               edit()->getTransport().setPosition (te::TimePosition::fromSeconds (2.0));
               juce::Timer::callAfterDelay (300, [this]
               {
                   surfaceAt = edit()->getTransport().getPosition().inSeconds();
                   { const juce::ScopedLock sl (surfacePorts.lock); surfaceClock = surfacePorts.mcu.clock(); }
                   for (int i = 0; i < 4; ++i) surfaceSend (surfacetest::McuEmulator::jog (1));
               });
           },
           [this]
           {
               if (surfaceKeys == nullptr) return juce::String();
               const double now = edit()->getTransport().getPosition().inSeconds();
               const juce::ScopedLock sl (surfacePorts.lock);
               const auto clock = surfacePorts.mcu.clock();
               return now > surfaceAt + 0.001 && clock != surfaceClock && clock.containsAnyOf ("0123456789") ? juce::String()
                    : "from " + juce::String (surfaceAt, 3) + " to " + juce::String (now, 3) + " s, the clock from '" + surfaceClock + "' to '" + clock + "'";
           }, 1200, 4000);

        S ("Control Surfaces: unmuted, the surface taken away (Apply with none), the window closed", [this]
           {
               auto list = tonkori::groups::mixerTracks (*edit());
               if (! list.isEmpty() && list[0]->isMuted (false)) list[0]->setMute (false);
               if (auto* p = surfacesPanel()) { p->setAll ({}); p->applyNow(); }
               invoke (Cmd::controlSurfaces);
               if (surfaceDisplay != nullptr) surfaceDisplay->stop();
           },
           [this]
           {
               return mc.surfaceManager != nullptr && mc.surfaceManager->size() == 0 && (mc.surfacesWindow == nullptr || ! mc.surfacesWindow->isVisible())
                    ? juce::String() : juce::String ("a surface is still open, or the window");
           }, 600);
    }
