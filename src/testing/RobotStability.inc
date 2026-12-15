// Lane D, stability: the robot's part. Included inside the Robot class by Robot.inc.
//
// - The MIDI robot (buildStabilitySteps): track 1's fader in the mixer dragged with the mouse, then Edit > Undo and
//   Edit > Redo: the fader goes back where it was and comes back (it used to stay where the drag left it). The pan
//   knob, the same.
// - --robot conform (buildStabilityActions): the chaos robot, with Beat Detective's Conform while the session plays
//   as its most frequent action, to look again for the soak's crash (Build 52's notes: Conform while playing, seed
//   52, at 290 s). Every other chaos action still runs. In any other mode nothing is added.

    double stabilityBefore = 0.0, stabilityAfter = 0.0, stabilityUndone = 0.0, stabilityRedone = 0.0;
    bool stabilityDragged = false;

    juce::MouseEvent stabilityEvent (juce::Component& c, juce::Point<float> at, juce::Point<float> down, bool dragged)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        return juce::MouseEvent (source, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure,
                                 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), down, juce::Time::getCurrentTime(), 1, dragged);
    }

    /** Presses a slider at a point, drags it by some pixels in eight moves and lets go, as a hand does. */
    void stabilityDrag (juce::Slider& s, juce::Point<float> from, juce::Point<float> by)
    {
        s.mouseDown (stabilityEvent (s, from, from, false));
        for (int k = 1; k <= 8; ++k) s.mouseDrag (stabilityEvent (s, from + by * ((float) k / 8.0f), from, true));
        s.mouseUp (stabilityEvent (s, from + by, from, true));
    }

    /** Track 1's strip in the mixer, and its fader or its pan knob. */
    juce::Slider* stabilityStripSlider (bool panKnob)
    {
        if (tracks().isEmpty()) return nullptr;
        const auto id = tracks()[0]->itemID.toString();
        for (auto* strip : allById ("mixer.strip"))
            if (strip->getProperties()["track"].toString() == id)
                for (auto* c : strip->getChildren())
                    if (auto* f = dynamic_cast<juce::Slider*> (c); f != nullptr && f->isShowing())
                    {
                        const bool isFader = f->getProperties()["tkFader"].toString() == "channel";
                        if (isFader != panKnob && (isFader || f->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag)) return f;
                    }
        return nullptr;
    }

    /** What the mixer holds for track 1, for a failure to say. */
    juce::String stabilityWhyNoFader()
    {
        if (tracks().isEmpty()) return "no tracks";
        const auto id = tracks()[0]->itemID.toString();
        int strips = 0, mine = 0, sliders = 0, showing = 0;
        juce::StringArray kinds;
        for (auto* strip : allById ("mixer.strip"))
        {
            ++strips;
            if (strip->getProperties()["track"].toString() != id) continue;
            ++mine;
            for (auto* c : strip->getChildren())
                if (auto* f = dynamic_cast<juce::Slider*> (c))
                {
                    ++sliders;
                    if (f->isShowing()) ++showing;
                    kinds.add (f->getProperties()["tkFader"].toString().isEmpty() ? juce::String ("-") : f->getProperties()["tkFader"].toString());
                }
        }
        return "track 1 is " + tracks()[0]->getName() + " of " + juce::String (tracks().size()) + "; the mixer " + (mc.view && mc.view->showMixer ? "shown" : "hidden")
             + "; " + juce::String (strips) + " strips, " + juce::String (mine) + " for track 1, with " + juce::String (sliders) + " sliders ("
             + juce::String (showing) + " showing; " + kinds.joinIntoString (" ") + ")";
    }

    te::VolumeAndPanPlugin* stabilityVolume() { return tracks().isEmpty() ? nullptr : tracks()[0]->getVolumePlugin(); }

    void buildStabilitySteps()
    {
        // Patience 3 s: in the MIDI robot these steps follow the scripting steps' new session, whose mixer is made the
        // first time it shows (run 223 failed at 800 ms). The step judges that the fader is there, not how fast.
        S ("Stability: show the mixer", [this] { if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); },
           [this] { return stabilityStripSlider (false) != nullptr ? juce::String() : "no fader for track 1 showing in the mixer (" + stabilityWhyNoFader() + ")"; }, 3000);

        S ("Stability: track 1's fader dragged down with the mouse, then Edit > Undo: the fader is back; Edit > Redo: down again", [this]
           {
               stabilityDragged = false;
               auto* f = stabilityStripSlider (false);
               auto* vp = stabilityVolume();
               if (f == nullptr || vp == nullptr) return;
               stabilityBefore = vp->getVolumeDb();
               const juce::Point<float> thumb ((float) f->getWidth() * 0.5f, (float) f->getPositionOfValue (f->getValue()));
               stabilityDrag (*f, thumb, { 0.0f, 40.0f });
               stabilityAfter = vp->getVolumeDb();
               invoke (Cmd::undo);
               stabilityUndone = vp->getVolumeDb();
               invoke (Cmd::redo);
               stabilityRedone = vp->getVolumeDb();
               stabilityDragged = true;
           },
           [this]
           {
               if (! stabilityDragged) return juce::String ("no fader to drag");
               const auto said = " (" + juce::String (stabilityBefore, 2) + " dB, dragged to " + juce::String (stabilityAfter, 2) + ", undone to "
                               + juce::String (stabilityUndone, 2) + ", redone to " + juce::String (stabilityRedone, 2) + ")";
               if (std::abs (stabilityAfter - stabilityBefore) < 1.0) return "the drag did not move the fader" + said;
               if (std::abs (stabilityUndone - stabilityBefore) > 0.05) return "Undo left the fader where the drag put it" + said;
               if (std::abs (stabilityRedone - stabilityAfter) > 0.05) return "Redo did not move it again" + said;
               return juce::String();
           }, 600);

        S ("Stability: track 1's pan knob dragged with the mouse, then Edit > Undo: the pan is back; Edit > Redo: moved again", [this]
           {
               stabilityDragged = false;
               auto* k = stabilityStripSlider (true);
               auto* vp = stabilityVolume();
               if (k == nullptr || vp == nullptr) return;
               stabilityBefore = vp->getPan();
               const juce::Point<float> centre ((float) k->getWidth() * 0.5f, (float) k->getHeight() * 0.5f);
               stabilityDrag (*k, centre, { 0.0f, -60.0f });          // up turns it to the right
               stabilityAfter = vp->getPan();
               invoke (Cmd::undo);
               stabilityUndone = vp->getPan();
               invoke (Cmd::redo);
               stabilityRedone = vp->getPan();
               stabilityDragged = true;
           },
           [this]
           {
               if (! stabilityDragged) return juce::String ("no pan knob to drag");
               const auto said = " (" + juce::String (stabilityBefore, 2) + ", dragged to " + juce::String (stabilityAfter, 2) + ", undone to "
                               + juce::String (stabilityUndone, 2) + ", redone to " + juce::String (stabilityRedone, 2) + ")";
               if (std::abs (stabilityAfter - stabilityBefore) < 0.05) return "the drag did not turn the knob" + said;
               if (std::abs (stabilityUndone - stabilityBefore) > 0.005) return "Undo left the pan where the drag put it" + said;
               if (std::abs (stabilityRedone - stabilityAfter) > 0.005) return "Redo did not turn it again" + said;
               return juce::String();
           }, 600);

        S ("Stability: hide the mixer", [this] { if (mc.view && mc.view->showMixer) invoke (Cmd::toggleMixer); }, [] { return juce::String(); }, 400);
    }

    void buildStabilityActions()
    {
        if (opt.mode != "conform") return;

        // the session playing (a loop somewhere), some of the tracks chosen, sometimes a time selection; then
        // Clip > Beat Detective..., whose window the robot answers with Conform
        add ("Beat Detective: conform while playing", 40, [this]
        {
            if (! edit() || tracks().isEmpty()) return;
            auto& tr = edit()->getTransport();
            if (! tr.isPlaying())
            {
                const auto a = randomTime();
                tr.setLoopRange ({ a, a + te::TimeDuration::fromSeconds (2.0 + rng.nextDouble() * 6.0) });
                tr.looping = true;
                tr.play (false);
            }
            auto& sm = mc.selectionManager;
            sm.deselectAll();
            for (auto* t : tracks()) if (rng.nextInt (3) != 0) sm.addToSelection (t);
            if (sm.getNumObjectsSelected() == 0) sm.selectOnly (tracks()[rng.nextInt (tracks().size())]);
            if (mc.view != nullptr)
            {
                if (rng.nextBool())
                {
                    const auto a = randomTime();
                    mc.view->timeSelection = te::TimeRange (a, a + te::TimeDuration::fromSeconds (0.5 + rng.nextDouble() * 6.0));
                }
                else mc.view->timeSelection.reset();
                mc.view->changed();
            }
            invoke (Cmd::beatDetective);
        });

        // more drums to conform: the drum loop on up to three tracks at once, a little apart, as a kit's mics are
        add ("drums on several tracks", 6, [this]
        {
            if (! edit() || tracks().isEmpty()) return;
            const auto at = randomTime();
            for (int i = 0; i < std::min (3, tracks().size()); ++i)
                mc.importFile (drums, at + te::TimeDuration::fromSeconds (0.0007 * i), tracks()[i]);
        });
    }
