// Tonkori Immersive phase 6 (Build 54, lane B): the MIDI robot's monitor-section steps, included at the end of
// buildMidiScript() in Robot.inc. A 7.1.4 speaker bus, its monitor section opened, monitored on 2.0 with bass
// management, a fold-down gain edited and undone, each photographed.
{
    namespace ie = tonkori::immersive::engine;
    namespace im = tonkori::immersive;

    S ("Tonkori Immersive: the output layout 7.1.4, then Window > Tonkori Immersive Monitor Section (the speaker bus made)", [this]
       {
           transaction ("output layout");
           im::scene::setOutputLayout (*edit(), im::preset ("7.1.4"), &edit()->getUndoManager());
           invoke (Cmd::immersiveMonitorSection);
       },
       [this]
       {
           screenshot ("monitor-section");
           auto* mon = mc.immersiveMonitor (false);
           if (mon == nullptr) return juce::String ("no Monitor on a speaker bus");
           const auto sets = mon->speakerSets().joinIntoString (" ");
           return mc.immersiveMonitorWindow != nullptr && mc.immersiveMonitorWindow->isVisible() && sets == "7.1.4 5.1 2.0" ? juce::String()
                  : "speaker sets offered: " + sets;
       }, 1500);

    S ("Monitor section: monitored on 2.0 (the 7.1.4 to 5.1 and BS.775 tables shown), bass management at 80 Hz", [this]
       {
           if (auto* mon = mc.immersiveMonitor (false)) { mon->setSpeakerSet ("2.0"); mon->setBassManagement (true, 80.0, 0.0); }
       },
       [this]
       {
           screenshot ("monitor-section-2.0");
           auto* mon = mc.immersiveMonitor (false);
           if (mon == nullptr || mc.immersiveMonitorSection == nullptr) return juce::String ("no monitor section");
           const auto shown = mc.immersiveMonitorSection->gainShown ("5.1", "2.0", "M+030", "M+000");
           return mon->describe().contains ("2.0") && shown == "0.7071" ? juce::String() : "BS.775's centre gain shown as \"" + shown + "\"; " + mon->describe();
       }, 1200);

    S ("Monitor section: a fold-down gain edited (C to L at 0.5), then Undo puts BS.775's back", [this]
       {
           auto* mon = mc.immersiveMonitor (false);
           if (mon == nullptr) return;
           transaction ("fold gain");
           mon->setTableGain ("5.1", "2.0", "M+030", "M+000", 0.5);
       },
       [this]
       {
           auto* mon = mc.immersiveMonitor (false);
           if (mon == nullptr || mc.immersiveMonitorSection == nullptr) return juce::String ("no monitor section");
           const auto edited = mc.immersiveMonitorSection->gainShown ("5.1", "2.0", "M+030", "M+000");
           edit()->getUndoManager().undo();
           const double back = mon->tables()[0].get ("M+030", "M+000");
           return edited == "0.5000" && std::abs (back - std::sqrt (0.5)) < 1e-12 ? juce::String() : "shown \"" + edited + "\", after Undo " + juce::String (back, 4);
       }, 1200);

    S ("Monitor section: back to every speaker, bass management off, the window closed", [this]
       {
           if (auto* mon = mc.immersiveMonitor (false)) { mon->setSpeakerSet ({}); mon->setBassManagement (false, 80.0, 0.0); }
           if (mc.immersiveMonitorWindow != nullptr) mc.immersiveMonitorWindow->setVisible (false);
       },
       [this]
       {
           auto* mon = mc.immersiveMonitor (false);
           return mon != nullptr && mon->speakerSet.get().isEmpty() && ! mon->bassOn.get() ? juce::String() : juce::String ("the monitor kept its fold-down");
       }, 600);
}
