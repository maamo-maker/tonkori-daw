// Included by MainComponent.cpp. Clip > Layers: what a clip is made of, under it in the arrangement (ui/LayerLanes.h). They are looked for in the
// background (stems/LayerJob.h), with the models of Separate Stems, and kept beside the session.

#include "stems/LayerTracks.h"

void MainComponent::layersSessionOpened()
{
    if (edit == nullptr) return;
    layerFinder = std::make_unique<tonkori::layers::Finder> (*edit);
    layerFinder->onTrouble = [this] (const juce::String& s) { statusBar.flashMessage (s); };
    layerFinder->onFound = [this] (te::AudioClipBase& c, const tonkori::layers::Outcome& o)
    {
        if (o.modelAudio >= 30.0) props().setValue (o.layers.mark.contains (" best ") ? "tkStemsPaceBest2" : "tkStemsPaceFast2", tonkori::stems::Pace::measuredPace (o.modelSeconds, o.modelAudio, o.workers));
        statusBar.flashMessage (c.getName() + ": " + juce::String ((int) o.layers.all.size()) + " layers" + (o.wasKept ? ", as they were found before" : ""));
        if (view != nullptr) view->changed();
    };
    if (arrange != nullptr)
        arrange->layerLanes().openNotes = [safe = juce::Component::SafePointer<MainComponent> (this)] (te::AudioClipBase& c, int layer)
        {
            if (safe == nullptr) return;
            safe->selectionManager.selectOnly (&c);
            if (! safe->notesShowing() || safe->notesDock->editor.clip() != &c) { if (safe->notesShowing()) safe->closeNotes(); safe->showNotes(); }
            if (safe->notesDock != nullptr) safe->notesDock->editor.showLayer (layer);
        };
    if (view != nullptr) view->layersLooking = [safe = juce::Component::SafePointer<MainComponent> (this)] (te::EditItemID id) { return safe != nullptr && safe->layerFinder != nullptr && safe->layerFinder->isLooking (id) ? safe->layerFinder->progress (id) : -1.0; };
}

/** The clip a layers command is about: the audio clip that is chosen. */
te::AudioClipBase* MainComponent::clipForLayers() const
{
    for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::AudioClipBase>()) if (c->getClipSlot() == nullptr) return c;
    return nullptr;
}

/** Shows or hides a clip's layers; looks for them when it has none; stops looking when it is at it. */
void MainComponent::showLayers()
{
    namespace ly = tonkori::layers;
    auto* c = clipForLayers();
    if (c == nullptr || edit == nullptr || layerFinder == nullptr) { statusBar.flashMessage ("Layers: select an audio clip"); return; }
    if (layerFinder->isLooking (c->itemID)) { layerFinder->cancel (c->itemID); statusBar.flashMessage ("Layers: no longer looking for them. The clip is as it was"); return; }
    if (auto l = ly::listOf (*c); l.isValid() && tonkori::spectral::isCurrent (*c))
    {
        l.setProperty (ly::shownProp, ! (bool) l.getProperty (ly::shownProp, true), nullptr);        // (a way of looking, not an edit)
        if (view != nullptr) view->changed();
        return;
    }
    askForLayers();
}

void MainComponent::askForLayers()
{
    namespace st = tonkori::stems;
    auto* c = clipForLayers();
    if (c == nullptr) return;
    auto& p = props();
    tonkori::layers::Ask ask;
    if (! tonkori::layers::askFor (*c, {}, ask)) { statusBar.flashMessage ("Layers: could not read the clip's audio"); return; }
    std::unique_ptr<juce::AudioFormatReader> r (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (ask.recording));
    const double rate = r != nullptr ? r->sampleRate : 48000.0;
    const std::vector<st::ClipLength> lengths { { (juce::int64) (ask.length * rate), rate } };
    auto state = [] (st::Quality k) { const auto n = st::bytesToFetch (k); return n == 0 ? juce::String ("ready") : "needs " + tonkori::numbers::whole ((double) n / 1.0e6) + " MB, fetched once and checked"; };
    const auto intro = "What " + c->getName() + " is made of, each on a lane under it, with its own level. You can go on working while they are looked for. The clip sounds as it does until you change one.\n\n"
        "Fast: drums, bass, vocals, other (" + state (st::Quality::fast) + ").\nBest: drums, bass, vocals, guitar, piano, other, about five times as long (" + state (st::Quality::best) + ").\n\n";
    const auto on = st::machine() (tonkori::consolidate::audioFolder (*edit));
    auto* aw = new juce::AlertWindow ("Find Layers", intro, juce::MessageBoxIconType::NoIcon, this);
    aw->addComboBox ("quality", { "Fast", "Best" }, "Quality");
    aw->getComboBoxComponent ("quality")->setSelectedItemIndex (p.getIntValue ("tkStemsQuality", 0), juce::dontSendNotification);
    aw->addComboBox ("purity", { "Off (the separator's stems)", "Light (30 %)", "Standard (60 %)", "Strong (90 %)" }, "Purity: bleed and noise cleaned out");
    const double pur = p.getDoubleValue ("tkStemsPurity", 0.6);
    aw->getComboBoxComponent ("purity")->setSelectedItemIndex (pur <= 0.0 ? 0 : pur < 0.45 ? 1 : pur < 0.75 ? 2 : 3, juce::dontSendNotification);
    aw->addButton ("Find", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    const auto chosen = [aw]
    {
        st::SeparateOptions o;
        o.quality = aw->getComboBoxComponent ("quality")->getSelectedItemIndex() == 1 ? st::Quality::best : st::Quality::fast;
        o.purity = std::array<double, 4> { 0.0, 0.3, 0.6, 0.9 }[(size_t) juce::jlimit (0, 3, aw->getComboBoxComponent ("purity")->getSelectedItemIndex())];
        return o;
    };
    auto* go = dynamic_cast<juce::TextButton*> (aw->getButton (0));
    const auto look = [aw, go, intro, lengths, on, chosen, &p]
    {
        const auto o = chosen();
        const auto pace = stemPace (p, o.quality);
        const auto plan = st::planFor (lengths, o, on, pace);
        if (go != nullptr) go->setEnabled (plan.canRun());
        aw->setMessage (intro + st::wordsFor (plan, pace));
        tonkori::ui::roomForButtons (*aw);
    };
    for (auto* name : { "quality", "purity" }) aw->getComboBoxComponent (name)->onChange = look;
    look();
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, chosen] (int x)
    {
        if (x == 0 || edit == nullptr) return;
        const auto o = chosen();
        const int quality = o.quality == st::Quality::best ? 1 : 0;
        const double purity = o.purity;
        props().setValue ("tkStemsQuality", quality); props().setValue ("tkStemsPurity", purity);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (this), quality, purity] { if (safe != nullptr) safe->findLayers (quality, purity); });
    }), true);
}

bool MainComponent::findLayers (int qualityIndex, double purity)
{
    namespace st = tonkori::stems;
    auto* c = clipForLayers();
    if (c == nullptr || layerFinder == nullptr) return false;
    st::SeparateOptions o;
    o.quality = qualityIndex == 1 ? st::Quality::best : st::Quality::fast;
    o.purity = purity;
    if (! layerFinder->model && ! fetchStemModels (o.quality, "Find Layers")) return false;
    tonkori::layers::Ask ask;
    if (! tonkori::layers::askFor (*c, o, ask)) { statusBar.flashMessage ("Find Layers: could not read the clip's audio"); return false; }
    const auto pace = stemPace (props(), o.quality);
    const auto plan = st::planFor ({ { (juce::int64) (ask.length * 48000.0), 48000.0 } }, o, st::machine() (tonkori::consolidate::audioFolder (*edit)), pace);
    if (! plan.canRun()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Find Layers", st::wordsFor (plan, pace)); return false; }
    // it runs beside the work: one worker fewer than Separate Stems would take, so that the session plays on
    o.threads = juce::jmax (1, plan.threads - 1);
    o.section = plan.way().section;
    layerFinder->look (*c, o);
    statusBar.flashMessage ("Looking for the layers of " + c->getName() + ". Clip > Layers again stops it");
    return true;
}

void MainComponent::layersToTracks()
{
    auto* c = clipForLayers();
    if (c == nullptr || ! tonkori::layers::listOf (*c).isValid()) { statusBar.flashMessage ("Layers to Tracks: select a clip that has layers (Clip > Layers finds them)"); return; }
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Layers to Tracks");
    const bool more = tonkori::spectral::hasLists (*c) && (c->state.getChildWithName (tonkori::spectral::treeType).getNumChildren() > 0 || c->state.getChildWithName (tonkori::spectral::notesType).getNumChildren() > 0);
    const auto r = tonkori::layers::toTracks (*c, &um);
    um.beginNewTransaction();
    if (r.error.isNotEmpty()) { statusBar.flashMessage ("Layers to Tracks: " + r.error); return; }
    if (r.group != nullptr) selectionManager.selectOnly (r.group);
    if (view != nullptr) view->changed();
    statusBar.flashMessage (juce::String (r.all.size()) + " layers on tracks of their own. The clip is muted; one Undo brings it back" + (more ? ". Its spectral regions and its notes stay with it" : ""));
}

void MainComponent::removeLayers()
{
    auto* c = clipForLayers();
    auto l = c != nullptr ? tonkori::layers::listOf (*c) : juce::ValueTree();
    if (! l.isValid()) { statusBar.flashMessage ("Remove Layers: the clip has none"); return; }
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Remove Layers");
    c->state.removeChild (l, &um);
    um.beginNewTransaction();
    if (view != nullptr) view->changed();
}
