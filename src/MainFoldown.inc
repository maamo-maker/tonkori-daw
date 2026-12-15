// Tonkori Immersive, phase 6 (Build 54, lane B): Window > Tonkori Immersive Monitor Section (fold-down, bass management,
// speaker solo, the speaker set monitored). Included by MainComponent.cpp.

/** The speaker bus's Monitor, the bus made (with the Monitor on it) if the session has none. */
tonkori::immersive::engine::MonitorPlugin* MainComponent::immersiveMonitor (bool make)
{
    namespace ie = tonkori::immersive::engine;
    if (edit == nullptr) return nullptr;
    ie::registerTypes (engine);
    auto* bus = make ? ie::ensureSpeakerBus (*edit, &edit->getUndoManager()) : ie::speakerBus (*edit);
    return bus != nullptr ? ie::rendererOn<ie::MonitorPlugin> (*bus) : nullptr;
}

void MainComponent::showImmersiveMonitorSection()
{
    if (edit == nullptr) return;
    if (immersiveMonitorWindow == nullptr)
    {
        if (tonkori::immersive::engine::speakerBus (*edit) == nullptr) edit->getUndoManager().beginNewTransaction ("Speaker bus");
        auto* mon = immersiveMonitor (true);
        if (mon == nullptr) { statusBar.flashMessage ("No speaker bus to monitor: Track > Tonkori Immersive > Speaker Bus"); return; }
        immersiveMonitorSection = new tui::ImmersiveMonitorSection (*mon);
        immersiveMonitorWindow = std::make_unique<ToolWindow> ("Tonkori Immersive Monitor Section", immersiveMonitorSection, true, commandManager.getKeyMappings());
        immersiveMonitorWindow->setResizeLimits (520, 320, 3000, 2000);
    }
    immersiveMonitorWindow->setVisible (! immersiveMonitorWindow->isVisible());
}

void MainComponent::closeImmersiveMonitorSection()
{
    immersiveMonitorWindow = nullptr;
    immersiveMonitorSection = nullptr;
}
