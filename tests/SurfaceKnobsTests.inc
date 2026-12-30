// Included by EngineSelfTest.cpp, after SurfacesTests.inc (its rig and its emulators). Group 260: a control surface's knobs on the
// sends and on a plug-in's parameters, its jog wheel and its clock, on an emulated Mackie Control (with an Extender) and an
// emulated HUI.

namespace surfaceknobs
{
    namespace sf = tonkori::surfaces;
    namespace rt = tonkori::routing;
    using namespace surfacetest;

    struct Wheel { std::vector<std::pair<int, bool>> steps; std::vector<double> speeds; };

    struct KnobRig : public Rig
    {
        te::Track* chosen = nullptr;
        sf::Time clock;
        int switched = 0;
        Wheel wheel;
        te::AudioTrack *plate = nullptr, *echo = nullptr;
        te::Plugin::Ptr eq, comp;

        KnobRig (te::Engine& engine, const juce::File& dir, const juce::String& name) : Rig (engine, dir, name)
        {
            // Kick sends to two buses, Snare to one; Kick has two plug-ins
            plate = rt::createBus (*edit, "Plate");
            echo = rt::createBus (*edit, "Echo");
            rt::addSend (*track (0), rt::busNumberOf (*echo), false, -20.0f);       // (a new send goes above the ones there are)
            rt::addSend (*track (0), rt::busNumberOf (*plate), false, -12.0f);
            rt::addSend (*track (1), rt::busNumberOf (*plate), false, -6.0f);
            eq = edit->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {});
            comp = edit->getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {});
            track (0)->pluginList.insertPlugin (eq, 0, nullptr);
            track (0)->pluginList.insertPlugin (comp, 1, nullptr);
            chosen = track (0);
        }

        sf::Surface::Host knobHost (std::function<void (const juce::MidiMessage&)> toSurface)
        {
            auto h = host (std::move (toSurface));
            h.selectedTrack = [this] { return chosen; };
            h.select = [this] (te::AudioTrack& t) { chosen = &t; };
            h.time = [this] { return clock; };
            h.switchTime = [this] { ++switched; };
            h.jog = [this] (int n, bool scrub) { wheel.steps.push_back ({ n, scrub }); };
            h.shuttle = [this] (double s) { wheel.speeds.push_back (s); };
            return h;
        }

        te::AuxSendPlugin* send (int t, int i) { return rt::sendsOf (*track (t))[(size_t) i].plugin; }
        double db (int t, int i) { return send (t, i)->getGainDb(); }
    };

    //==============================================================================
    inline void mackie (te::Engine& engine, const juce::File& dir)
    {
        KnobRig rig (engine, dir, "knobs-mcu");
        McuEmulator mcu, xt (0x15);
        sf::Surface s (sf::makeProtocol ("mcu"), rig.knobHost ([&mcu] (const juce::MidiMessage& m) { mcu.receive (m); }));
        sf::Surface x (sf::makeProtocol ("mcu-xt"), rig.knobHost ([&xt] (const juce::MidiMessage& m) { xt.receive (m); }));
        x.setStripBase (8);
        for (auto* u : { &s, &x }) u->setUnits (2);
        s.onKnobsChanged = [&x] (const sf::Knobs& k) { x.followKnobs (k); };
        x.onKnobsChanged = [&s] (const sf::Knobs& k) { s.followKnobs (k); };
        const auto send = [&s] (const Messages& m) { play<McuEmulator> (s, m); };
        const auto press = [&send] (int note) { send (McuEmulator::press (note, true)); send (McuEmulator::press (note, false)); };
        auto& um = rig.edit->getUndoManager();
        s.setEdit (rig.edit.get());
        x.setEdit (rig.edit.get());
        s.refresh (true); x.refresh (true);

        // pan: as before, and now with its value, a touch and an undo step
        check (mcu.says() == "PN" && mcu.lit (42) && ! mcu.lit (41) && mcu.valueOn (0) == "C" && mcu.ring[0] == 6 && mcu.ringMode[0] == 0, "Knobs: pan to begin with: PN on the two digits, C under each name");
        const int before = um.getUndoDescriptions().size();
        send (McuEmulator::turn (0, 10)); send (McuEmulator::turn (0, 10));
        const bool one = s.getKnobSet().turnsBegun() == 1 && s.getKnobSet().turnsEnded() == 0;
        s.getKnobSet().endAll();
        s.refresh();
        const bool panned = std::abs (rig.pan (0).getCurrentValue() - 0.4f) < 1.0e-4f && mcu.valueOn (0) == "R40";
        um.undo();
        check (one && panned && s.getKnobSet().turnsEnded() == 1 && um.getUndoDescriptions().size() == before && std::abs (rig.pan (0).getCurrentValue()) < 1.0e-6f,
               "Knobs: a turn is one touch and one undo step, however many steps of the knob it took");

        // sends
        press (41);
        s.refresh();
        check (mcu.says() == "S1" && mcu.lit (41) && ! mcu.lit (42) && mcu.valueOn (0) == "-12.0" && mcu.valueOn (1) == "-6.0" && mcu.valueOn (2).isEmpty() && mcu.ring[2] == 0 && mcu.ringMode[0] == 2
                   && mcu.nameOn (0) == "Kick  ",
               "Knobs: Send puts them on each strip's first send: Kick -12.0, Snare -6.0, the others dark (" + mcu.valueOn (0) + ", " + mcu.valueOn (1) + ")");
        send (McuEmulator::turn (0, 6)); send (McuEmulator::turn (2, 6));
        s.getKnobSet().endAll();
        s.refresh();
        const double up = rig.db (0, 0);
        const auto shown = mcu.valueOn (0);
        um.undo();
        check (std::abs (up + 9.0) < 0.02 && shown == "-9.0" && std::abs (rig.db (0, 0) + 12.0) < 0.02 && std::abs (rig.db (0, 1) + 20.0) < 0.02, "Knobs: half a decibel a step: six steps take Kick's first send to -9 dB, and one Undo back");
        press (32);                                                        // pressed: off, and on again
        s.refresh();
        const bool off = rig.send (0, 0)->isMute() && mcu.valueOn (0) == "Off";
        press (32);
        s.refresh();
        check (off && std::abs (rig.db (0, 0) + 12.0) < 0.1, "Knobs: pressed, the send is off; pressed again it is where it was (" + mcu.valueOn (0) + ")");
        send (McuEmulator::turn (1, -40)); send (McuEmulator::turn (1, -40)); send (McuEmulator::turn (1, -40));
        const double silent = rig.db (1, 0);
        send (McuEmulator::turn (1, 1));
        check (silent < -90.0 && std::abs (rig.db (1, 0) + 60.0) < 0.1, "Knobs: turned all the way down a send is silent, and one step up it comes in at -60 dB");
        press (41);
        s.refresh();
        const bool second = mcu.says() == "S2" && mcu.valueOn (0) == "-20.0" && mcu.valueOn (1).isEmpty();
        press (41);
        s.refresh();
        check (second && mcu.says() == "S1", "Knobs: Send again: the second sends (Kick's Echo), then round to the first");

        // a plug-in's parameters
        press (43);
        s.refresh(); x.refresh();
        check (mcu.says() == "PL" && mcu.lit (43) && mcu.nameOn (0).trim() == sf::Protocol::displayable (rig.eq->getName(), 6).trim() && mcu.nameOn (1).trim() == sf::Protocol::displayable (rig.comp->getName(), 6).trim() && mcu.valueOn (0) == "On"
                   && mcu.nameOn (2).trim().isEmpty() && xt.nameOn (0).trim().isEmpty(),
               "Knobs: Plug-in lists the selected track's plug-ins (" + mcu.nameOn (0) + ", " + mcu.nameOn (1) + ")");
        press (32);
        s.refresh(); x.refresh();
        const auto params = sf::KnobSet::paramsOf (*rig.eq);
        const auto nameOf = [&params] (int i) { return sf::Protocol::displayable (params[(size_t) i]->getParameterShortName (9), 6); };
        bool named = (int) params.size() > 9;
        for (int i = 0; named && i < 8; ++i) named = mcu.nameOn (i) == nameOf (i);
        check (named && xt.nameOn (0) == nameOf (8) && xt.nameOn (1) == nameOf (9), "Knobs: a press opens the plug-in: its parameters on the unit's eight knobs, and on its Extender's (" + juce::String ((int) params.size()) + ")");
        const float was = params[1]->getCurrentNormalisedValue();
        send (McuEmulator::turn (1, was > 0.5f ? -20 : 20));
        play<McuEmulator> (x, McuEmulator::turn (0, 5));
        s.getKnobSet().endAll(); x.getKnobSet().endAll();
        const float now = params[1]->getCurrentNormalisedValue();
        press (33);                                                        // back to its default
        check (std::abs (std::abs (now - was) - 0.2f) < 1.0e-4f && std::abs (params[1]->getCurrentValue() - params[1]->getDefaultValue().value_or (-99.0f)) < 1.0e-4f, "Knobs: a parameter goes by a hundredth of its way a step, and pressed goes back to its default");
        press (97);                                                        // down: the next plug-in
        s.refresh();
        const auto cp = sf::KnobSet::paramsOf (*rig.comp);
        const bool next = mcu.nameOn (0) == sf::Protocol::displayable (cp[0]->getParameterShortName (9), 6);
        press (43);
        s.refresh();
        check (next && mcu.nameOn (1).trim() == sf::Protocol::displayable (rig.comp->getName(), 6).trim(), "Knobs: Down goes to the next plug-in; Plug-in again goes back to the list");
        press (32 + 1);
        rig.comp->deleteFromParent();
        s.refresh();
        const bool list = mcu.nameOn (0).trim() == sf::Protocol::displayable (rig.eq->getName(), 6).trim();
        press (24 + 1);                                                    // Select on Snare: its plug-ins (none)
        s.refresh();
        check (list && mcu.nameOn (0).trim().isEmpty() && s.getKnobs().track == rig.track (1)->itemID, "Knobs: a plug-in taken away leaves the list; Select on another track shows that track's");
        press (42);
        s.refresh();
        check (mcu.says() == "PN" && mcu.nameOn (0) == "Kick  " && mcu.valueOn (0) == "C", "Knobs: Pan: the names and the pans are back");

        // a parameter's page
        rig.chosen = rig.track (0);
        press (43); press (32);
        s.setUnits (1);
        press (99);
        s.refresh();
        const bool page = mcu.nameOn (0) == nameOf (8);
        press (98);
        s.refresh();
        check (page && mcu.nameOn (0) == nameOf (0), "Knobs: Right shows the next eight parameters, Left the ones before");

        // the wheel
        send (McuEmulator::jog (1)); send (McuEmulator::jog (-3));
        press (101);
        s.refresh();
        const bool lit = mcu.lit (101);
        send (McuEmulator::jog (2));
        press (101);
        s.refresh();
        check (rig.wheel.steps == std::vector<std::pair<int, bool>> { { 1, false }, { -3, false }, { 2, true } } && lit && ! mcu.lit (101), "Jog wheel: steps either way reach the cursor; with Scrub lit they are heard");

        // the clock
        rig.clock = { sf::Time::Kind::timecode, { 1, 2, 3, 4 }, false };
        s.refresh();
        const auto tc = mcu.clock();
        const bool tcLit = mcu.lit (113) && ! mcu.lit (114);
        rig.clock = { sf::Time::Kind::beats, { 12, 3, 45, 0 }, false };
        s.refresh();
        check (tc == " 01.02.03. 04" && tcLit && mcu.clock() == " 12.03.  045" && mcu.lit (114) && ! mcu.lit (113), "Clock: 01:02:03:04 is '" + tc + "', bar 12, beat 3, tick 45 is '" + mcu.clock() + "', each with its light");
        press (53);
        check (rig.switched == 1, "Clock: SMPTE/Beats changes the counter");
        rig.track (3)->setSolo (true);
        s.refresh();
        const bool rude = mcu.lit (115);
        rig.track (3)->setSolo (false);
        s.refresh();
        check (rude && ! mcu.lit (115), "Rude Solo is lit while any track is soloed");
        s.setEdit (nullptr); x.setEdit (nullptr);
    }

    //==============================================================================
    inline void hui (te::Engine& engine, const juce::File& dir)
    {
        KnobRig rig (engine, dir, "knobs-hui");
        HuiEmulator hui;
        sf::Surface s (sf::makeProtocol ("hui"), rig.knobHost ([&hui] (const juce::MidiMessage& m) { hui.receive (m); }));
        const auto send = [&s] (const Messages& m) { play<HuiEmulator> (s, m); };
        const auto press = [&send] (int zone, int port) { send (HuiEmulator::press (zone, port, true)); send (HuiEmulator::press (zone, port, false)); };
        s.setEdit (rig.edit.get());
        s.refresh (true);

        check (hui.lit (0x0b, 2) && hui.plugName (0) == rig.eq->getName().substring (0, 9).trim() && hui.plugName (1) == rig.comp->getName().substring (0, 9).trim() && hui.plugValue (0) == "On" && hui.plugName (2).isEmpty(),
               "HUI: Pan lit; its own display lists the selected track's plug-ins (" + hui.plugName (0) + ", " + hui.plugName (1) + ")");
        press (0x0b, 7);                                                   // Send A
        send (HuiEmulator::turn (0, 4));
        s.refresh();
        const bool a = std::abs (rig.db (0, 0) + 10.0) < 0.02 && hui.lit (0x0b, 7) && ! hui.lit (0x0b, 2) && (hui.ring[0] & 0x30) == 0x20 && hui.ring[2] == 0;
        press (0x0b, 6);                                                   // Send B
        send (HuiEmulator::turn (0, -4));
        s.refresh();
        check (a && std::abs (rig.db (0, 1) + 22.0) < 0.02 && hui.lit (0x0b, 6) && ! hui.lit (0x0b, 7), "HUI: Send A and Send B put the knobs on the first and the second sends");
        press (0x0b, 2);
        send (HuiEmulator::turn (1, 5));
        s.refresh();
        check (std::abs (rig.pan (1).getCurrentValue() - 0.1f) < 1.0e-4f && hui.lit (0x0b, 2), "HUI: Pan puts them back on the pans");

        press (0x1c, 2);                                                   // its first button: open the plug-in
        s.refresh();
        const auto params = sf::KnobSet::paramsOf (*rig.eq);
        const auto nm = [&params] (int i) { return params[(size_t) i]->getParameterShortName (9).substring (0, 9).trim(); };
        bool named = params.size() > 7;
        for (int i = 0; named && i < 4; ++i) named = hui.plugName (i) == nm (i);
        const float was = params[2]->getCurrentNormalisedValue();
        send (HuiEmulator::turnPlug (2, was > 0.5f ? -10 : 10));
        const float now = params[2]->getCurrentNormalisedValue();
        send (HuiEmulator::scroll (1));
        s.refresh();
        const bool scrolled = hui.plugName (0) == nm (4) && hui.plugName (3) == nm (7);
        check (named && std::abs (std::abs (now - was) - 0.1f) < 1.0e-4f && scrolled && hui.lit (0x1c, 0), "HUI: the plug-in's parameters on its four knobs, four more with the scroll knob, while the strips keep their pans");
        press (0x1c, 6);
        s.refresh();
        const bool by = tonkori::bypass::isBypassed (*rig.eq) && hui.lit (0x1c, 6);
        press (0x1c, 6);
        press (0x1c, 0);
        s.refresh();
        check (by && ! tonkori::bypass::isBypassed (*rig.eq) && hui.plugName (0) == rig.eq->getName().substring (0, 9).trim(), "HUI: Bypass, and Insert/Param back to the list");

        send (HuiEmulator::jog (3)); send (HuiEmulator::jog (-1));
        press (0x0d, 5);
        send (HuiEmulator::jog (1));
        press (0x0d, 6);                                                   // Shuttle: the wheel sets a speed
        send (HuiEmulator::jog (4)); send (HuiEmulator::jog (-12));
        s.refresh();
        const bool shuttling = hui.lit (0x0d, 6) && ! hui.lit (0x0d, 5);
        press (0x0d, 6);
        check (rig.wheel.steps == std::vector<std::pair<int, bool>> { { 3, false }, { -1, false }, { 1, true } } && shuttling && rig.wheel.speeds == std::vector<double> { 1.0, -2.0, 0.0 },
               "HUI: the jog wheel, its Scrub, and its Shuttle: a quarter of the speed a step, either way, until it is pressed again");

        rig.clock = { sf::Time::Kind::timecode, { 10, 59, 58, 23 }, false };
        s.refresh();
        const auto tc = hui.clock();
        const bool tcLit = hui.lit (0x16, 0) && ! hui.lit (0x16, 2);
        rig.clock = { sf::Time::Kind::beats, { 7, 2, 960 - 1, 0 }, false };
        s.refresh();
        check (tc == "10.59.58.23" && tcLit && hui.clock() == "007.02.959" && hui.lit (0x16, 2), "HUI: its clock reads " + tc + ", then bar, beat and tick " + hui.clock());

        // a plug-in's track deleted while a knob is on it
        press (0x1c, 2);
        send (HuiEmulator::turnPlug (0, 3));
        rig.chosen = nullptr;
        rig.edit->deleteTrack (rig.track (0));
        send (HuiEmulator::turnPlug (0, 3));
        s.getKnobSet().endAll();
        s.refresh();
        check (hui.plugName (0).isEmpty() && hui.plugValue (0).isEmpty() && hui.plugRing[0] == 0, "HUI: a track deleted with a knob on its plug-in: the knobs go dark, and turn nothing");
        s.setEdit (nullptr);
    }

    /** The wheel's own scrub: heard while it goes, and let go of. */
    inline void scrubbing (te::Engine& engine, const juce::File& dir)
    {
        Rig rig (engine, dir, "wheel");
        auto& tc = rig.edit->getTransport();
        tc.setPosition (te::TimePosition::fromSeconds (2.0));
        tonkori::scrub::Wheel w (tc);
        const auto a = w.by (5), b = w.by (-10);
        const bool held = tc.isUserDragging() && w.isActive();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        const bool let = ! tc.isUserDragging() && ! w.isActive();
        tc.setPosition (te::TimePosition::fromSeconds (0.05));
        const auto start = w.by (-20);
        w.stop();
        check (std::abs (a.inSeconds() - 2.2) < 1.0e-9 && std::abs (b.inSeconds() - 1.8) < 1.0e-9 && held && let && start == te::TimePosition(), "Jog wheel: scrubbing goes 1/25 s a step, stops at the beginning, and lets go a quarter of a second after the last step");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        mackie (engine, dir);
        hui (engine, dir);
        scrubbing (engine, dir);
    }
}
