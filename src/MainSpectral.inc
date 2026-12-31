// Included by MainComponent.cpp. Clip > Spectral Editor... (ui/SpectralWindow.h), and the keeper that has every clip play what its
// list of regions says (spectral/SpectralEdit.h), whichever window or Undo changed it.

#include "ui/SpectralWindow.h"

void MainComponent::spectralSessionOpened()
{
    if (edit == nullptr) return;
    spectralKeeper = std::make_unique<tonkori::spectral::Keeper> (*edit);
    spectralKeeper->onTrouble = [this] (const juce::String& t) { statusBar.flashMessage ("Spectral edit: " + t); };
}

/** From the menu: the selected clip; chosen again, the window closes. From a clip's own right-click (`clicked`): that clip, whichever
    others are selected with it, and never closed (30 Dec: open for one clip, asked for on another, it went away). */
void MainComponent::showSpectralEditor (te::AudioClipBase* clicked)
{
    auto audio = [this]() -> te::AudioClipBase*
    {
        for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) if (c->getClipSlot() == nullptr) return c;
        return nullptr;
    };
    const bool shown = spectralWindow != nullptr && spectralWindow->isVisible();
    if (clicked == nullptr && audio() == nullptr && ! shown) { statusBar.flashMessage ("Spectral Editor: select an audio clip"); return; }
    if (clicked == nullptr && hideIfShowing (spectralWindow.get())) return;
    if (spectralWindow == nullptr)
    {
        tonkori::ui::SpectralEditorPanel::Hooks h;
        h.edit = [this] { return edit.get(); };
        h.selectedClip = audio;
        h.keeper = [this] { return spectralKeeper.get(); };
        h.playhead = [this] { return edit != nullptr ? edit->getTransport().getPosition().inSeconds() : 0.0; };
        h.locate = [this] (double s) { locateLive (te::TimePosition::fromSeconds (juce::jmax (0.0, s))); };
        h.timeText = [this] (double s) { return view != nullptr ? view->format (te::TimePosition::fromSeconds (juce::jmax (0.0, s))) : juce::String (s, 3) + " s"; };
        h.inColours = [this] { return props().getBoolValue ("tkSpectralColours", true); };
        h.keepColours = [this] (bool on) { props().setValue ("tkSpectralColours", on); };
        spectralWindow = std::make_unique<ToolWindow> ("Spectral Editor", new tonkori::ui::SpectralEditorPanel (h), true, commandManager.getKeyMappings());
        // over the session, on the screen it is on
        if (auto* top = getTopLevelComponent()) spectralWindow->centreAroundComponent (top, spectralWindow->getWidth(), spectralWindow->getHeight());
    }
    if (clicked != nullptr) if (auto* p = dynamic_cast<tonkori::ui::SpectralEditorPanel*> (spectralWindow->getContentComponent())) p->showClip (*clicked);
    if (spectralWindow->isMinimised()) spectralWindow->setMinimised (false);
    spectralWindow->setVisible (true);
    spectralWindow->toFront (true);
}
