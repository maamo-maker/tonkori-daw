//==============================================================================
// Lane D, Build 52 part: MIDI learn and MIDI clock out. Transport > MIDI Learn... (the mappings of the session,
// learnt by touching a control in Tonkori and moving one on a MIDI device), Transport > MIDI Learn On / Off, and
// Transport > MIDI Clock Out... (the outputs sending beat clock, and its offset). Included by MainComponent.cpp.

void MainComponent::setUpMidiControl()
{
    midiLearn = std::make_unique<tonkori::midictl::MidiLearn>();
    midiLearn->runCommand = [this] (const juce::String& c)
    {
        if (c == "transport.playStop")      { commandManager.invokeDirectly (Cmd::playStop, true); return true; }
        if (c == "transport.record")        { commandManager.invokeDirectly (Cmd::record, true); return true; }
        if (c == "transport.returnToStart") { if (edit != nullptr) edit->getTransport().setPosition (te::TimePosition()); return true; }
        if (c == "transport.loop")          { if (edit != nullptr) edit->getTransport().looping = ! edit->getTransport().looping.get(); return true; }
        return false;
    };
    midiLearn->onChange = [this] { commandManager.commandStatusChanged(); };
    tonkori::sync::clock::Settings::load (props()).apply (engine);
}

void MainComponent::midiControlSessionClosing()
{
    if (midiLearn != nullptr) { midiLearn->setLearning (false); midiLearn->setEdit (nullptr); }
    midiLearnWindow = nullptr;                    // it lists the old session's mappings
}

void MainComponent::midiControlSessionOpened()
{
    if (midiLearn != nullptr) midiLearn->setEdit (edit.get());
}

namespace
{
    /** Map To...'s menu: each track's volume, pan, mute and solo, the master's volume and pan, the transport. */
    std::vector<tonkori::ui::MidiLearnPanel::TargetChoice> midiLearnTargetsFor (te::Edit* edit)
{
    namespace mc = tonkori::midictl;
    std::vector<tonkori::ui::MidiLearnPanel::TargetChoice> out;
    if (edit == nullptr) return out;
    for (auto* t : te::getAudioTracks (*edit))
    {
        auto label = t->getName().replaceCharacter ('/', '-');
        if (auto vp = t->getVolumePlugin())
        {
            out.push_back ({ label + "/Volume", mc::MidiLearn::targetFor (*vp->volParam) });
            out.push_back ({ label + "/Pan", mc::MidiLearn::targetFor (*vp->panParam) });
        }
        out.push_back ({ label + "/Mute", { mc::Target::Type::mute, t->itemID.toString(), {}, {}, {}, t->getName() + ": Mute" } });
        out.push_back ({ label + "/Solo", { mc::Target::Type::solo, t->itemID.toString(), {}, {}, {}, t->getName() + ": Solo" } });
    }
    if (auto mv = edit->getMasterVolumePlugin())
    {
        out.push_back ({ "Master/Volume", mc::MidiLearn::targetFor (*mv->volParam) });
        out.push_back ({ "Master/Pan", mc::MidiLearn::targetFor (*mv->panParam) });
    }
    for (auto& c : mc::MidiLearn::commands())
        out.push_back ({ "Transport/" + mc::MidiLearn::commandName (c), { mc::Target::Type::command, {}, {}, {}, c, "Transport: " + mc::MidiLearn::commandName (c) } });
    return out;
}
}

void MainComponent::showMidiLearn (bool startLearning)
{
    if (midiLearn == nullptr) return;
    if (! startLearning && hideIfShowing (midiLearnWindow.get())) return;
    if (midiLearnWindow == nullptr)
    {
        tonkori::ui::MidiLearnPanel::Host h;
        h.learn = midiLearn.get();
        h.targets = [this] { return midiLearnTargetsFor (edit.get()); };
        midiLearnWindow = std::make_unique<ToolWindow> ("MIDI Learn", new tonkori::ui::MidiLearnPanel (std::move (h)), true, commandManager.getKeyMappings());
    }
    if (startLearning) midiLearn->setLearning (true);
    if (auto* p = dynamic_cast<tonkori::ui::MidiLearnPanel*> (midiLearnWindow->getContentComponent())) p->refresh();
    midiLearnWindow->setVisible (true);
    midiLearnWindow->toFront (true);
}

void MainComponent::showMidiClockOut()
{
    if (hideIfShowing (midiClockWindow.get())) return;
    if (midiClockWindow == nullptr)
    {
        tonkori::ui::MidiClockPanel::Host h;
        h.outputs = [this]
        {
            juce::StringArray names;
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
                if (auto* mo = dm.getMidiOutDevice (i)) names.add (mo->getName());
            return names;
        };
        h.load = [this] { return tonkori::sync::clock::Settings::load (props()); };
        h.save = [this] (const tonkori::sync::clock::Settings& s)
        {
            s.save (props());
            s.apply (engine);
            if (edit != nullptr) edit->getTransport().ensureContextAllocated (true);   // the outputs sending clock join the playback graph
        };
        midiClockWindow = std::make_unique<ToolWindow> ("MIDI Clock Out", new tonkori::ui::MidiClockPanel (std::move (h)), true, commandManager.getKeyMappings());
    }
    midiClockWindow->setVisible (true);
    midiClockWindow->toFront (true);
}
