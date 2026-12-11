// Included by MainComponent.cpp. Tonkori Immersive, phase 4 (lane C): Track > Tonkori Immersive > Panner..., opened
// from an object track (or a track to make one). The model is immersive/Panner.h, the window ui/ImmersivePanner.h.
// The panel asks for the session and the selected track each time, so it follows the selection and a new session.

#include "ui/ImmersivePanner.h"

te::AudioTrack* MainComponent::selectedTrackForPanner()
{
    for (auto* t : selectionManager.getSelectedObjects().getItemsOfType<te::AudioTrack>()) return t;
    for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::Clip>())
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack())) return t;
    return nullptr;
}

void MainComponent::showImmersivePanner()
{
    if (immersivePannerWindow == nullptr)
    {
        tonkori::ui::ImmersivePannerPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.selectedTrack = [this] { return selectedTrackForPanner(); };
        immersivePannerWindow = std::make_unique<ToolWindow> ("Tonkori Immersive Panner", new tonkori::ui::ImmersivePannerPanel (h), true,
                                                              commandManager.getKeyMappings());
    }
    if (immersivePannerWindow->isVisible() && selectedTrackForPanner() == nullptr) { immersivePannerWindow->setVisible (false); return; }
    immersivePannerWindow->setVisible (true);
    immersivePannerWindow->toFront (true);
}
