// Lane D: the MIDI robot's headphones steps, after the monitor-section steps (RobotFoldown.inc) in buildMidiScript() in
// Robot.inc. The monitor section opened again; its Headphones output set to the sound card's first pair (the speaker
// bus rendered binaurally there, its latency shown); Headphones HRTF... opens the headphones' own Binaural window;
// then Off. Each photographed.
{
    namespace hp = tonkori::immersive::headphones;

    S ("Monitor section: Headphones set to the sound card's first pair (the speaker bus binaural there, its latency shown)", [this]
       {
           if (mc.immersiveMonitorWindow == nullptr || ! mc.immersiveMonitorWindow->isVisible()) invoke (Cmd::immersiveMonitorSection);
           if (mc.immersiveMonitorSection != nullptr && mc.immersiveMonitorSection->headphones != nullptr
                && mc.immersiveMonitorSection->headphones->choices().size() > 1)
               mc.immersiveMonitorSection->headphones->chooseItem (1);
       },
       [this]
       {
           screenshot ("monitor-section-headphones");
           if (mc.immersiveMonitorSection == nullptr || mc.immersiveMonitorSection->headphones == nullptr) return juce::String ("no Headphones row");
           auto* row = mc.immersiveMonitorSection->headphones.get();
           if (row->choices().size() < 2) return juce::String();          // a machine with no output pair: only Off to offer
           auto* phones = edit() != nullptr ? hp::find (*edit()) : nullptr;
           if (phones == nullptr) return juce::String ("no headphone feed on the speaker bus");
           return phones->pair() == 0 && row->infoText().contains ("128 samples") ? juce::String()
                  : "headphones on " + juce::String (phones->pair()) + "; shown \"" + row->infoText() + "\"";
       }, 1500);

    S ("Monitor section: Headphones HRTF... opens the headphones' own Tonkori Immersive Binaural window", [this]
       {
           if (mc.immersiveMonitorSection != nullptr && mc.immersiveMonitorSection->headphones != nullptr)
               mc.immersiveMonitorSection->headphones->showHrtf();
       },
       [this]
       {
           screenshot ("headphones-hrtf");
           auto* row = mc.immersiveMonitorSection != nullptr ? mc.immersiveMonitorSection->headphones.get() : nullptr;
           if (row == nullptr) return juce::String ("no Headphones row");
           if (row->choices().size() < 2) return juce::String();
           const bool shown = row->hrtfWindowShowing();
           row->closeHrtf();
           return shown ? juce::String() : juce::String ("no Binaural window");
       }, 1500);

    S ("Monitor section: Headphones Off, the window closed", [this]
       {
           if (mc.immersiveMonitorSection != nullptr && mc.immersiveMonitorSection->headphones != nullptr)
               mc.immersiveMonitorSection->headphones->chooseItem (0);
           if (mc.immersiveMonitorWindow != nullptr) mc.immersiveMonitorWindow->setVisible (false);
       },
       [this]
       {
           auto* phones = edit() != nullptr ? hp::find (*edit()) : nullptr;
           return phones == nullptr || phones->pair() < 0 ? juce::String() : juce::String ("the headphones stayed on");
       }, 800);
}
