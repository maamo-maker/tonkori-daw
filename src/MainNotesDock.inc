// Included by MainComponent.cpp. Clip > Notes...: the notes of a recording under the arrangement (ui/NotesDock.h). The spectral keeper
// (MainSpectral.inc) makes what the clip plays.

#include "ui/NotesDock.h"

bool MainComponent::notesShowing() { return notesDock != nullptr && notesDock->isVisible(); }

void MainComponent::closeNotes()
{
    notesDock = nullptr;
    notePreview = nullptr;
    resized();
}

void MainComponent::showNotes()
{
    auto audio = [this]() -> te::AudioClipBase*
    {
        for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) if (c->getClipSlot() == nullptr) return c;
        return nullptr;
    };
    if (notesShowing() && (audio() == nullptr || notesDock->editor.clip() == audio())) { closeNotes(); return; }    // the same clip again: closes it, as it opened it
    if (audio() == nullptr) { statusBar.flashMessage ("Notes: select an audio clip"); return; }
    if (notesShowing()) return;                                      // (it follows what is selected)
    closeMidiEditor();                                               // they lie in the same place
    tonkori::ui::NotesEditor::Hooks h;
    h.edit = [this] { return edit.get(); };
    h.selectedClip = audio;
    h.keeper = [this] { return spectralKeeper.get(); };
    h.playhead = [this]
    {
        if (edit == nullptr) return 0.0;
        auto& t = edit->getTransport();
        return (view == nullptr ? t.getPosition() : t.isPlaying() ? view->playheadForDrawing() : view->insertMarker).inSeconds();         // stopped: where it will play from
    };
    h.locate = [this] (double s) { locateLive (te::TimePosition::fromSeconds (juce::jmax (0.0, s))); };
    h.timeText = [this] (double s) { return view != nullptr ? view->format (te::TimePosition::fromSeconds (juce::jmax (0.0, s))) : juce::String (s, 3) + " s"; };
    h.snap = [this] (double s, bool force) { return view != nullptr ? view->snap (te::TimePosition::fromSeconds (juce::jmax (0.0, s)), force).inSeconds() : s; };
    h.under = [this] (int from, int to) -> std::pair<double, double>
    {
        if (view == nullptr || arrange == nullptr) return { 0.0, 0.0 };
        const int left = arrange->getScreenX() + tonkori::ui::ArrangeView::headerWidth;
        const auto at = [&] (int x) { return view->viewStart + (x - left) / juce::jmax (1.0e-9, view->pixelsPerSecond); };
        return { at (from), at (to) };
    };
    h.hue = [this] (te::Clip& c)
    {
        auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack());
        const auto all = te::getAudioTracks (*edit);                                                 // (by its place among them, as the arrangement does)
        return t != nullptr ? tui::colours::trackColourFor (t->getColour(), (int) t->state.getProperty ("tkColourSlot", -1), juce::jmax (0, all.indexOf (t))) : tui::colours::trackColour (0);
    };
    h.say = [this] (const juce::String& s) { statusBar.flashMessage (s); };
    h.voice = [this] () -> tonkori::notes::HeldNote*
    {
        if (notePreview == nullptr) notePreview = std::make_unique<tonkori::notes::NotePreview> (engine.getDeviceManager().deviceManager);
        return &notePreview->note;
    };
    h.playing = [this] { return edit != nullptr && edit->getTransport().isPlaying(); };
    h.openSpectral = [this] (te::AudioClipBase& c)
    {
        showSpectralEditor (&c);
        if (auto* p = spectralWindow != nullptr ? dynamic_cast<tonkori::ui::SpectralEditorPanel*> (spectralWindow->getContentComponent()) : nullptr) p->chooseLast();
    };
    h.close = [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->closeNotes(); }); };
    h.maximise = [this] { clipDockLarge = ! clipDockLarge; resized(); };
    notesDock = std::make_unique<tonkori::ui::NotesDock> (std::move (h));
    notesDock->onHeightChange = [this] (int height) { clipDockHeight = juce::jlimit (160, juce::jmax (200, getHeight() - 200), height); clipDockLarge = false; resized(); };
    addAndMakeVisible (*notesDock);
    if (view != nullptr) view->noteFigures = [safe = juce::Component::SafePointer<MainComponent> (this)] () -> tonkori::ui::NoteFigures* { return safe != nullptr && safe->notesDock != nullptr ? &safe->notesDock->editor : nullptr; };
    resized();
    notesDock->editor.grab();
}
