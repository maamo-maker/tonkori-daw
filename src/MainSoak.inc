// Tonkori Immersive, the soak (Build 53, lane B): Help > Tonkori Immersive Load Test. Included by MainComponent.cpp.

void MainComponent::showImmersiveLoadTest()
{
    if (immersiveLoadTestWindow == nullptr)
    {
        immersiveLoadTest = new tonkori::ui::ImmersiveLoadTest (engine,
            [this] { if (edit != nullptr && edit->getTransport().isPlaying()) edit->getTransport().stop (false, false); },
            "Tonkori DAW " + tonkori::build::describe (ProjectInfo::versionString));
        immersiveLoadTestWindow = std::make_unique<ToolWindow> ("Tonkori Immersive Load Test", immersiveLoadTest, true, commandManager.getKeyMappings());
        immersiveLoadTestWindow->setResizeLimits (560, 320, 3000, 2000);
    }
    immersiveLoadTestWindow->setVisible (true);
    immersiveLoadTestWindow->toFront (true);
}

void MainComponent::closeImmersiveLoadTest()
{
    immersiveLoadTestWindow = nullptr;          // a run in progress stops with it
    immersiveLoadTest = nullptr;
}
