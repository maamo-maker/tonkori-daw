// Tonkori Immersive, the soak (Build 53, lane B): the MIDI robot's load-test steps, included in buildMidiScript() in
// Robot.inc. Help > Tonkori Immersive Load Test opens; a short run of 16 objects plays through the build Mac's sound
// card (when it has one) and writes its paragraph; the window closes.
{
    S ("Help > Tonkori Immersive Load Test: the window opens with 128 moving objects to 7.1.4 and the sound card named", [this] { mc.showImmersiveLoadTest(); },
       [this]
       {
           auto* t = mc.immersiveLoadTest;
           if (t == nullptr || mc.immersiveLoadTestWindow == nullptr || ! mc.immersiveLoadTestWindow->isVisible()) return juce::String ("the window is not open");
           report.add ("        " + t->deviceText());
           if (t->describeChoice() != "128 moving objects (32 with a size) to 7.1.4") return "it offers " + t->describeChoice();
           return t->deviceText().startsWith ("Sound card: ") ? juce::String() : "no sound card line: " + t->deviceText();
       }, 800);

    SP ("Tonkori Immersive Load Test: 16 objects, every fourth with a size, for 4 seconds: a paragraph of results (or, with no sound card, why not)",
        [this] { if (auto* t = mc.immersiveLoadTest) t->startWith (16, 2, 4.0); },
        [this]
        {
            auto* t = mc.immersiveLoadTest;
            if (t == nullptr) return juce::String ("the window closed");
            if (t->running()) return juce::String ("still running");
            const auto text = t->resultsText();
            if (text.contains ("Not run: no sound card")) { report.add ("        (no sound card on this Mac: the run says so)"); return juce::String(); }
            if (! text.contains ("CPU per block: mean")) return "no measurement: " + text.getLastCharacters (200);
            if (! text.contains ("In real time: yes") && ! text.contains ("In real time: no")) return "no real-time verdict: " + text.getLastCharacters (200);
            report.add ("        " + text.fromLastOccurrenceOf ("Tonkori Immersive load test", true, false).replace ("\n", "\n        "));
            return juce::String();
        }, 9000, 30000);

    S ("Tonkori Immersive Load Test: closed, its session gone", [this] { mc.closeImmersiveLoadTest(); },
       [this]
       {
           const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonkori Immersive Load Test");
           return mc.immersiveLoadTestWindow == nullptr && ! folder.exists() ? juce::String() : juce::String ("the window or its temporary session is still there");
       }, 500);
}
