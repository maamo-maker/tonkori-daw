// The smoothness pass (Branch 1), included by MainComponent.cpp:
// - Help > New Stress Session (128 Tracks): makes the 128-track stress session (src/engine/StressSession.h) in the
//   Sessions folder, "Stress 128" (numbered if that name is taken), its audio in the folder beside it, and opens it.
// - Window > Performance: where the time goes, live (src/ui/PerformancePanel.h).
// - Help > Benchmark: one click, one paragraph (src/ui/BenchmarkPanel.h).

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

void MainComponent::openUsersManual()
{
    const auto manual = tonkori::help::manualFile();
    if (tonkori::testing::robotActive()) return;                    // no browser windows on the robot's screen
    if (manual.existsAsFile() && manual.startAsProcess())
        statusBar.flashMessage ("The User's Manual is opening in your browser");
    else
        browse (tonkori::help::manualOnline);                  // through the one gate
}

void MainComponent::openPlugInsBooklet()
{
    const auto booklet = tonkori::help::bookletFile();
    if (tonkori::testing::robotActive()) return;                    // no reader over the robot's screen
    if (booklet.existsAsFile() && booklet.startAsProcess())
        statusBar.flashMessage ("The Plug-ins Booklet is opening");
    else
        browse (tonkori::help::bookletOnline);                 // through the one gate
}

void MainComponent::showBenchmark()
{
    if (benchmarkWindow == nullptr)
    {
        tonkori::ui::BenchmarkPanel::Host host;
        host.stopOpenSession = [this] { if (edit != nullptr && edit->getTransport().isPlaying()) edit->getTransport().stop (false, false); };
        // and once more with Tonkori LLM answering beside it, when it is set up here
        host.llmThere = [this] { return getLlm()->seen().setUp; };
        host.llmStart = [this] { startLlmTalker(); };
        host.llmStop = [this] { stopLlmTalker(); };
        host.llmNow = [this] { return llmTalkerNow(); };
        benchmarkWindow = std::make_unique<ToolWindow> ("Benchmark", new tonkori::ui::BenchmarkPanel (engine, host), true, commandManager.getKeyMappings());
    }
    benchmarkWindow->setVisible (true);
    benchmarkWindow->toFront (true);
}
