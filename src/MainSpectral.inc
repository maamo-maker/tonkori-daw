// Included by MainComponent.cpp. Clip > Spectral Editor... (ui/SpectralWindow.h), and the keeper that has every clip play what its
// list of regions says (spectral/SpectralEdit.h), whichever window or Undo changed it.

#include "ui/SpectralWindow.h"

void MainComponent::spectralSessionOpened()
{
    if (edit == nullptr) return;
    spectralKeeper = std::make_unique<tonkori::spectral::Keeper> (*edit);
    spectralKeeper->onTrouble = [this] (const juce::String& t) { statusBar.flashMessage ("Spectral edit: " + t); };
}

void MainComponent::showSpectralEditor()
{
    auto audio = [this]() -> te::AudioClipBase*
    {
        for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) if (c->getClipSlot() == nullptr) return c;
        return nullptr;
    };
    const bool shown = spectralWindow != nullptr && spectralWindow->isVisible();
    if (audio() == nullptr && ! shown) { statusBar.flashMessage ("Spectral Editor: select an audio clip"); return; }
    if (hideIfShowing (spectralWindow.get())) return;
    if (spectralWindow == nullptr)
    {
        tonkori::ui::SpectralEditorPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.selectedClip = audio;
        h.keeper = [this] { return spectralKeeper.get(); };
        h.playhead = [this] { return edit != nullptr ? edit->getTransport().getPosition().inSeconds() : 0.0; };
        h.locate = [this] (double s) { locateLive (te::TimePosition::fromSeconds (juce::jmax (0.0, s))); };
        h.timeText = [this] (double s) { return view != nullptr ? view->format (te::TimePosition::fromSeconds (juce::jmax (0.0, s))) : juce::String (s, 3) + " s"; };
        spectralWindow = std::make_unique<ToolWindow> ("Spectral Editor", new tonkori::ui::SpectralEditorPanel (h), true, commandManager.getKeyMappings());
    }
    spectralWindow->setVisible (true);
    spectralWindow->toFront (true);
}
