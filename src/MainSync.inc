// Included at the end of MainComponent.cpp: Transport > Timecode Sync (MTC, LTC, MMC).

juce::String MainComponent::syncStatusText() const
{
    if (sync == nullptr) return {};
    const auto& s = sync->getSettings();
    juce::String text;
    if (s.chase != tonkori::sync::SyncController::Source::off)
    {
        using State = tonkori::sync::Chase::State;
        const auto st = sync->getStatus();
        const juce::String source = s.chase == tonkori::sync::SyncController::Source::mtc ? "MTC" : "LTC";
        const char* state = "";
        switch (st.state)
        {
            case State::locked:    state = "LOCKED"; break;
            case State::cueing:    state = "CHASING"; break;
            case State::freewheel: state = "FREEWHEEL"; break;
            default:               state = st.haveIncoming ? "PARKED" : "WAITING"; break;
        }
        text << "  " << source << " " << state;
        if (st.haveIncoming)
        {
            const auto& r = tonkori::tc::rate (st.incomingRate >= 0 ? st.incomingRate : tonkori::tc::r25);
            text << " " << tonkori::tc::toString (tonkori::tc::framesFromSeconds (st.incoming, r), r);
            if (st.rateMismatch) text << " (rate?)";
        }
    }
    else if (s.mtcOut.isNotEmpty()) text << "  MTC OUT";
    return text;
}

void MainComponent::showSyncSettings()
{
    if (sync == nullptr) return;
    using Source = tonkori::sync::SyncController::Source;
    auto s = sync->getSettings();
    const auto st = sync->getStatus();

    const auto inputs = juce::MidiInput::getAvailableDevices();
    juce::StringArray inNames { "None" };
    int inIdx = 0;
    for (int i = 0; i < inputs.size(); ++i)
    {
        inNames.add (inputs[i].name);
        if (inputs[i].identifier == s.midiIn) inIdx = i + 1;
    }

    juce::StringArray outNames { "None" };
    auto& dm = engine.getDeviceManager();
    for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
        if (auto* mo = dm.getMidiOutDevice (i)) outNames.addIfNotAlreadyThere (mo->getName());

    juce::StringArray ltcIns;
    if (auto* dev = dm.deviceManager.getCurrentAudioDevice())
    {
        const auto names = dev->getInputChannelNames();
        for (int i = 0; i < names.size(); ++i) ltcIns.add ("Input " + juce::String (i + 1) + (names[i].isNotEmpty() ? " (" + names[i] + ")" : juce::String()));
    }
    if (ltcIns.isEmpty()) ltcIns.add ("Input 1");

    const auto& rate = edit != nullptr ? tonkori::tc::rateOf (*edit, &props()) : tonkori::tc::rate (tonkori::tc::r25);
    const auto offsetFrames = (juce::int64) std::llround (s.offsetSeconds * rate.fps());
    juce::String status = "The session runs at " + juce::String (rate.name) + " fps from "
                        + (edit != nullptr ? tonkori::tc::format (*edit, te::TimePosition()) : juce::String ("00:00:00:00")) + ".";
    if (st.haveIncoming)
    {
        const auto& ir = tonkori::tc::rate (st.incomingRate >= 0 ? st.incomingRate : tonkori::tc::r25);
        status << "\nIncoming: " << tonkori::tc::toString (tonkori::tc::framesFromSeconds (st.incoming, ir), ir) << " at " << ir.name << " fps"
               << (st.rateMismatch ? " (not the session's rate)" : "") << (st.incomingRunning ? ", running" : ", stopped");
        if (st.state == tonkori::sync::Chase::State::locked) status << ", locked " << juce::String (st.errorMs, 1) << " ms";
        if (st.relocks > 0) status << ", " << st.relocks << " relocks";
    }

    auto* aw = new juce::AlertWindow ("Timecode Sync",
        status + "\n\nChase: the transport follows MIDI timecode or LTC from another machine (it cues ahead, locks within a few ms, "
        "relocks if it drifts, stops where the timecode stops). Send MTC and MMC to drive other machines. For LTC out, put the "
        "Generator plug-in (LTC waveform, Session timecode on) on a track routed to an output.",
        juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("chase", { "Off", "MIDI timecode (MTC)", "Linear timecode (LTC)" }, "Chase");
    aw->getComboBoxComponent ("chase")->setSelectedItemIndex ((int) s.chase, juce::dontSendNotification);
    aw->addComboBox ("midiIn", inNames, "MIDI input (MTC and MMC)");
    aw->getComboBoxComponent ("midiIn")->setSelectedItemIndex (inIdx, juce::dontSendNotification);
    aw->addComboBox ("ltcIn", ltcIns, "LTC input");
    aw->getComboBoxComponent ("ltcIn")->setSelectedItemIndex (juce::jlimit (0, ltcIns.size() - 1, s.ltcChannel), juce::dontSendNotification);
    aw->addTextEditor ("offset", (offsetFrames < 0 ? "-" : "+") + tonkori::tc::toString (std::abs (offsetFrames), rate), "Offset (added to the incoming timecode)");
    static const double relocks[] { 0.5, 1.0, 2.0, 5.0, 25.0 };
    aw->addComboBox ("relock", { "Half a frame", "1 frame", "2 frames", "5 frames", "Only on a jump (a second)" }, "Relock when it drifts more than");
    int relockIdx = 1;
    for (int i = 0; i < 5; ++i) if (std::abs (relocks[i] - s.relockFrames) < 1.0e-6) relockIdx = i;
    aw->getComboBoxComponent ("relock")->setSelectedItemIndex (relockIdx, juce::dontSendNotification);
    aw->addComboBox ("mtcOut", outNames, "Send MTC to");
    aw->getComboBoxComponent ("mtcOut")->setSelectedItemIndex (juce::jmax (0, outNames.indexOf (s.mtcOut)), juce::dontSendNotification);
    aw->addComboBox ("mmcOut", outNames, "Send MMC to");
    aw->getComboBoxComponent ("mmcOut")->setSelectedItemIndex (juce::jmax (0, outNames.indexOf (s.mmcOut)), juce::dontSendNotification);
    aw->addComboBox ("obey", { "Obey MMC from the MIDI input", "Ignore MMC" }, "MMC in");
    aw->getComboBoxComponent ("obey")->setSelectedItemIndex (s.obeyMmc ? 0 : 1, juce::dontSendNotification);
    aw->addTextEditor ("mmcId", juce::String (s.mmcDeviceId), "MMC device ID (127 = all)");
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, inputs, outNames] (int r)
    {
        if (r != 1 || sync == nullptr) return;
        auto n = sync->getSettings();
        n.chase = (Source) juce::jlimit (0, 2, aw->getComboBoxComponent ("chase")->getSelectedItemIndex());
        const int in = aw->getComboBoxComponent ("midiIn")->getSelectedItemIndex();
        n.midiIn = in > 0 && in <= inputs.size() ? inputs[in - 1].identifier : juce::String();
        n.ltcChannel = juce::jmax (0, aw->getComboBoxComponent ("ltcIn")->getSelectedItemIndex());
        static const double relocks[] { 0.5, 1.0, 2.0, 5.0, 25.0 };
        n.relockFrames = relocks[juce::jlimit (0, 4, aw->getComboBoxComponent ("relock")->getSelectedItemIndex())];
        const int mtc = aw->getComboBoxComponent ("mtcOut")->getSelectedItemIndex(), mmc = aw->getComboBoxComponent ("mmcOut")->getSelectedItemIndex();
        n.mtcOut = mtc > 0 ? outNames[mtc] : juce::String();
        n.mmcOut = mmc > 0 ? outNames[mmc] : juce::String();
        n.obeyMmc = aw->getComboBoxComponent ("obey")->getSelectedItemIndex() == 0;
        n.mmcDeviceId = juce::jlimit (0, 127, aw->getTextEditorContents ("mmcId").getIntValue());

        auto text = aw->getTextEditorContents ("offset").trim();
        const bool negative = text.startsWithChar ('-');
        text = text.trimCharactersAtStart ("+-");
        const auto& rate = edit != nullptr ? tonkori::tc::rateOf (*edit, &props()) : tonkori::tc::rate (tonkori::tc::r25);
        if (auto frames = tonkori::tc::parse (text, rate))
            n.offsetSeconds = (negative ? -1.0 : 1.0) * tonkori::tc::secondsFromFrames (*frames, rate);

        if (n.chase == Source::mtc && n.midiIn.isEmpty())
            statusBar.flashMessage ("Chase MTC: choose the MIDI input it arrives on");
        sync->setSettings (n);
        menuItemsChanged();
    }), true);
}
