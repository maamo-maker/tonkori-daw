// Lane D, Build 52 part: the robot's MIDI learn and MIDI clock out steps (in the MIDI robot, before its last Save).
// Included inside the Robot class by Robot.inc.
//
// - Transport > MIDI Learn On / Off: the window opens learning; the robot touches track 1's fader (as a drag does)
//   and sends CC 7 into Tonkori's MIDI input (the engine's own input, through the same path a device's messages
//   take): a mapping appears in the window; with learning off, CC 7 moves the fader; the session file keeps it.
// - Transport > MIDI Clock Out...: the outputs are listed; one switched on sends clock (and off again). On a Mac,
//   a port of the robot's own (a virtual MIDI destination) receives the clock while the session plays: 24 a
//   quarter note at the session's tempo, with Song Position and Start or Continue first, and Stop at the end.

    std::shared_ptr<te::MidiInputDevice> learnDevice;
    float learnFaderBefore = 0.0f;

    struct ClockCatcher : public juce::MidiInputCallback
    {
        juce::CriticalSection lock;
        std::vector<double> clocks;
        juce::StringArray others;
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        {
            const juce::ScopedLock sl (lock);
            if (m.getRawDataSize() > 0 && m.getRawData()[0] == 0xf8) clocks.push_back (juce::Time::getMillisecondCounterHiRes());
            else if (m.isMidiStart()) others.add ("Start");
            else if (m.isMidiContinue()) others.add ("Continue");
            else if (m.isMidiStop()) others.add ("Stop");
            else if (m.isSongPositionPointer()) others.add ("SPP " + juce::String (m.getSongPositionPointerMidiBeat()));
        }
    };
    ClockCatcher clockCatcher;
    std::unique_ptr<juce::MidiInput> clockPort;
    bool clockPortUsable = false;
    double clockPlayedFrom = 0.0;

    te::AutomatableParameter* learnFader()
    {
        if (tracks().isEmpty()) return nullptr;
        auto vp = tracks()[0]->getVolumePlugin();
        return vp != nullptr ? vp->volParam.get() : nullptr;
    }

    void sendToInput (const juce::MidiMessage& m)
    {
        if (learnDevice != nullptr) learnDevice->handleIncomingMidiMessage (m, learnDevice->getMPESourceID());
    }

    tonkori::ui::MidiLearnPanel* learnPanel()
    {
        return mc.midiLearnWindow != nullptr ? dynamic_cast<tonkori::ui::MidiLearnPanel*> (mc.midiLearnWindow->getContentComponent()) : nullptr;
    }

    tonkori::ui::MidiClockPanel* clockPanel()
    {
        return mc.midiClockWindow != nullptr ? dynamic_cast<tonkori::ui::MidiClockPanel*> (mc.midiClockWindow->getContentComponent()) : nullptr;
    }

    void buildMidiControlSteps()
    {
        namespace mctl = tonkori::midictl;

        S ("Transport > MIDI Learn On / Off: the MIDI Learn window opens, learning", [this]
           {
               auto& dm = mc.engine.getDeviceManager();
               learnDevice = nullptr;
               for (int i = 0; i < dm.getNumMidiInDevices(); ++i)
                   if (auto d = dm.getMidiInDevice (i); d != nullptr && d->isEnabled() && d->getDeviceType() == te::InputDevice::virtualMidiDevice) { learnDevice = d; break; }
               invoke (Cmd::midiLearnOnOff);
           },
           [this]
           {
               if (learnDevice == nullptr) return juce::String ("no MIDI input (Tonkori's All MIDI Ins) to learn from");
               return mc.midiLearn != nullptr && mc.midiLearn->isLearning() && mc.midiLearnWindow != nullptr && mc.midiLearnWindow->isVisible()
                    ? juce::String() : juce::String ("not learning, or no window");
           }, 600);

        SP ("MIDI Learn: touch track 1's fader, move CC 7 on the MIDI input: the window lists CC 7 moving it", [this]
           {
               if (auto* p = learnFader()) p->setNormalisedParameter (0.5f, juce::sendNotification);
               sendToInput (juce::MidiMessage::controllerEvent (1, 7, 64));
               sendToInput (juce::MidiMessage::controllerEvent (1, 7, 65));
           },
           [this]
           {
               auto* p = learnFader();
               if (p == nullptr) return juce::String ("no fader");
               const auto* m = mc.midiLearn->map().findTarget (mctl::MidiLearn::targetFor (*p));
               if (m == nullptr) return juce::String ("nothing mapped to the fader (") + mc.midiLearn->getStatus() + ")";
               if (m->control.kind != mctl::Kind::cc7 || m->control.number != 7) return "mapped to " + m->control.describe();
               auto* panel = learnPanel();
               return panel != nullptr && panel->rowsShown() == 1 && panel->rowText (0).startsWith ("CC 7") ? juce::String()
                    : "the window shows " + juce::String (panel != nullptr ? panel->rowsShown() : -1) + " rows: " + (panel != nullptr ? panel->rowText (0) : juce::String());
           }, 400, 3000);

        SP ("MIDI Learn off; CC 7 swept up takes track 1's fader to the top (picked up on the way), and it isn't played to the tracks", [this]
           {
               invoke (Cmd::midiLearnOnOff);
               if (auto* p = learnFader()) learnFaderBefore = p->getCurrentNormalisedValue();
               for (int v = 50; v <= 127; v += 7) sendToInput (juce::MidiMessage::controllerEvent (1, 7, v));
               sendToInput (juce::MidiMessage::controllerEvent (1, 7, 127));
           },
           [this]
           {
               auto* p = learnFader();
               if (p == nullptr) return juce::String ("no fader");
               if (mc.midiLearn->isLearning()) return juce::String ("still learning");
               return std::abs (p->getCurrentNormalisedValue() - 1.0f) < 1.0e-5f ? juce::String()
                    : "the fader is at " + juce::String (p->getCurrentNormalisedValue(), 3) + " (from " + juce::String (learnFaderBefore, 3) + ")";
           }, 400, 3000);

        SP ("MIDI Learn: Edit > Undo puts the fader back where CC 7 found it (one step for the move)", [this]
           {
               juce::Timer::callAfterDelay (400, [this] { invoke (Cmd::undo); });      // after the move's touch has ended (250 ms)
           },
           [this]
           {
               auto* p = learnFader();
               return p != nullptr && std::abs (p->getCurrentNormalisedValue() - learnFaderBefore) < 1.0e-4f ? juce::String()
                    : "the fader is at " + juce::String (p != nullptr ? p->getCurrentNormalisedValue() : -1.0f, 3) + ", it was " + juce::String (learnFaderBefore, 3);
           }, 900, 3000);

        S ("File > Save: the session file keeps the mapping (TKMIDIMAP)", [this] { invoke (Cmd::save); },
           [this]
           {
               const auto text = current().loadFileAsString();
               return text.contains ("TKMIDIMAP") && text.contains ("MAPPING") ? juce::String() : juce::String ("the saved session has no MIDI mappings");
           }, 1200);

        S ("Window: MIDI Learn closes", [this] { invoke (Cmd::midiLearnWindow); },
           [this] { return mc.midiLearnWindow == nullptr || ! mc.midiLearnWindow->isVisible() ? juce::String() : juce::String ("still open"); }, 400);

        // MIDI clock out
        S ("Transport > MIDI Clock Out...: the window lists the MIDI outputs; one switched on sends clock, and off again", [this]
           {
              #if JUCE_MAC
               clockPort = juce::MidiInput::createNewDevice ("Tonkori Robot Clock", &clockCatcher);
               if (clockPort != nullptr)
               {
                   clockPort->start();
                   mc.engine.getDeviceManager().rescanMidiDeviceList();
               }
              #endif
               // the command shows the window, or hides it if it shows: open it only if it isn't (Build 70: an earlier
               // step's window configuration could leave it open, and the command then closed it)
               if (mc.midiClockWindow == nullptr || ! mc.midiClockWindow->isVisible()) invoke (Cmd::midiClockOut);
               else log ("  the MIDI Clock Out window was already open");
           },
           [this]
           {
               auto* panel = clockPanel();
               if (panel == nullptr || ! mc.midiClockWindow->isVisible()) return juce::String ("no MIDI Clock Out window");
               const auto names = panel->outputsShown();
               log ("    MIDI outputs: " + (names.isEmpty() ? juce::String ("none") : names.joinIntoString (", ")));
               if (names.isEmpty()) return juce::String();
               const auto name = names.contains ("Tonkori Robot Clock") ? juce::String ("Tonkori Robot Clock") : names[0];
               panel->setOutputOn (name, true);
               panel->setOffsetMs (2.0);
               bool sending = false;
               auto& dm = mc.engine.getDeviceManager();
               for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
                   if (auto* mo = dm.getMidiOutDevice (i); mo != nullptr && mo->getName() == name) sending = mo->isSendingClock();
               const auto saved = tonkori::sync::clock::Settings::load (mc.props());
               if (! sending || ! saved.outputs.contains (name) || std::abs (saved.offsetMs - 2.0) > 1e-9)
                   return "after switching " + name + " on: sending " + juce::String (sending ? "yes" : "no") + ", saved " + saved.outputs.joinIntoString (",");
               clockPortUsable = name == "Tonkori Robot Clock";
               if (! clockPortUsable)
               {
                   panel->setOutputOn (name, false);
                   panel->setOffsetMs (0.0);
               }
               return juce::String();
           }, 1500);

        SP ("MIDI clock on the robot's own port: play two seconds at 120 BPM from bar 2: Song Position 16, Continue, 24 clocks a quarter note; Stop", [this]
           {
               if (! clockPortUsable || edit() == nullptr) return;
               {
                   const juce::ScopedLock sl (clockCatcher.lock);
                   clockCatcher.clocks.clear();
                   clockCatcher.others.clear();
               }
               edit()->tempoSequence.getTempo (0)->setBpm (120.0);
               auto& tc = edit()->getTransport();
               tc.looping = false;
               tc.setPosition (edit()->tempoSequence.toTime (te::BeatPosition::fromBeats (4.0)));
               clockPlayedFrom = juce::Time::getMillisecondCounterHiRes();
               tc.play (false);
               juce::Timer::callAfterDelay (2000, [this] { if (edit() != nullptr) edit()->getTransport().stop (false, false); });
           },
           [this]
           {
               if (! clockPortUsable) { log ("    (no MIDI port of the robot's own on this machine: the clock's timing is checked by the self-test, group 103)"); return juce::String(); }
               if (juce::Time::getMillisecondCounterHiRes() - clockPlayedFrom < 2600.0) return juce::String ("waiting");
               std::vector<double> c;
               juce::StringArray o;
               {
                   const juce::ScopedLock sl (clockCatcher.lock);
                   c = clockCatcher.clocks;
                   o = clockCatcher.others;
               }
               if (c.empty())
               {
                   log ("    the transport did not run here (no audio device clocking the engine): no clock to measure");
                   return juce::String();
               }
               // the spacing: a straight line through the arrival times, and the worst distance from it
               const double n = (double) c.size();
               double sx = 0, sy = 0, sxx = 0, sxy = 0;
               for (size_t k = 0; k < c.size(); ++k) { sx += (double) k; sy += c[k]; sxx += (double) k * k; sxy += (double) k * c[k]; }
               const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx), icpt = (sy - slope * sx) / n;
               double worst = 0;
               for (size_t k = 0; k < c.size(); ++k) worst = std::max (worst, std::abs (c[k] - (icpt + slope * (double) k)));
               log ("    " + juce::String ((int) c.size()) + " clocks, " + juce::String (slope, 3) + " ms apart (20.833 expected), worst "
                    + juce::String (worst, 2) + " ms off the line; " + o.joinIntoString (", "));
               const bool order = o.size() >= 3 && o[0] == "SPP 16" && o[1] == "Continue" && o[o.size() - 1] == "Stop";
               if (! order) return "the messages around the clocks were " + o.joinIntoString (", ");
               if (std::abs (slope - 1000.0 / 48.0) > 0.25) return "clocks " + juce::String (slope, 3) + " ms apart";
               if (c.size() < 80 || c.size() > 100) return juce::String ((int) c.size()) + " clocks in two seconds (96 expected)";
               if (worst > 4.0) return "a clock " + juce::String (worst, 2) + " ms off its time";
               return juce::String();
           }, 2800, 6000);

        S ("MIDI Clock Out: switched off again; the window closes", [this]
           {
               if (auto* panel = clockPanel())
               {
                   for (auto& n : panel->outputsShown()) panel->setOutputOn (n, false);
                   panel->setOffsetMs (0.0);
               }
               if (mc.midiClockWindow != nullptr && mc.midiClockWindow->isVisible()) invoke (Cmd::midiClockOut);      // closed, not toggled
               if (clockPort != nullptr) clockPort->stop();
           },
           [this]
           {
               const auto saved = tonkori::sync::clock::Settings::load (mc.props());
               return saved.outputs.isEmpty() && (mc.midiClockWindow == nullptr || ! mc.midiClockWindow->isVisible()) ? juce::String() : juce::String ("clock still on, or the window still open");
           }, 500);
    }
