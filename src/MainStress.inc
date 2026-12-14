// The smoothness pass (Branch 1), included by MainComponent.cpp:
// - Help > New Stress Session (128 Tracks): makes the 128-track stress session (src/engine/StressSession.h) in the
//   Sessions folder, "Stress 128" (numbered if that name is taken), its audio in the folder beside it, and opens it.
// - Window > Performance: where the time goes, live (src/ui/PerformancePanel.h).

#include "engine/StressSession.h"

void MainComponent::newStressSession()
{
    const auto file = getSessionsFolder().getNonexistentChildFile ("Stress 128", tonkori::session::extension, false);
    const auto audio = file.getParentDirectory().getChildFile (file.getFileNameWithoutExtension() + " Audio");
    statusBar.flashMessage ("Making the 128-track stress session...");
    {
        auto made = te::createEmptyEdit (engine, file);
        tonkori::EngineProfile::applyToEdit (*made);
        const auto m = tonkori::stress::build (*made, audio);
        if (m.channels() == 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "New Stress Session",
                                                    "The stress session couldn't be made: its audio files couldn't be written in " + audio.getFullPathName() + ".");
            return;
        }
        te::EditFileOperations (*made).writeToFile (file, false);
    }
    loadEdit (file);
}

void MainComponent::showPerformanceWindow()
{
    if (hideIfShowing (performanceWindow.get())) return;
    if (performanceWindow == nullptr)
    {
        tonkori::ui::PerformancePanel::Host host;
        host.edit = [this] { return edit.get(); };
        performanceWindow = std::make_unique<ToolWindow> ("Performance", new tonkori::ui::PerformancePanel (engine, host), true, commandManager.getKeyMappings());
    }
    performanceWindow->setVisible (true);
    performanceWindow->toFront (true);
}
