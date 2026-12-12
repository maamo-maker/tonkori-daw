// Included by MainComponent.cpp. Build 57, main line: Track > Presets > Add Factory Chain. A menu of the factory chains
// by category; the chosen one goes onto each selected audio track (or the target track) before its fader, one Undo.

void MainComponent::showFactoryChains()
{
    if (edit == nullptr) return;
    namespace ch = tonkori::chains;
    juce::Array<te::EditItemID> ids;
    for (auto* t : getSelectedTracks()) if (auto* at = dynamic_cast<te::AudioTrack*> (t)) ids.add (at->itemID);
    if (ids.isEmpty()) if (auto* t = getTargetTrack()) ids.add (t->itemID);
    if (ids.isEmpty()) { statusBar.flashMessage ("Select an audio track for the chain"); return; }

    juce::PopupMenu m;
    m.addSectionHeader ("Add a factory chain before the fader" + juce::String (ids.size() > 1 ? " of " + juce::String (ids.size()) + " tracks" : juce::String()));
    for (auto& cat : tonkori::fx::presetCategories())
    {
        juce::PopupMenu sub;
        for (auto& c : ch::factoryChains())
        {
            if (c.category != cat) continue;
            juce::StringArray parts;
            for (auto& in : c.inserts) parts.add (in.preset);
            const auto name = c.name;
            sub.addItem (c.name + "    " + parts.joinIntoString (" > "), [safe = juce::Component::SafePointer<MainComponent> (this), ids, name]
            {
                if (safe == nullptr || safe->edit == nullptr) return;
                const ch::Chain* chain = nullptr;
                for (auto& x : ch::factoryChains()) if (x.name == name) chain = &x;
                if (chain == nullptr) return;
                safe->edit->getUndoManager().beginNewTransaction ("Add chain: " + name);
                int tracks = 0, added = 0;
                for (auto& id : ids)
                    if (auto* t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*safe->edit, id)))
                    {
                        added += ch::addToTrack (*t, *chain, &safe->edit->getUndoManager());
                        ++tracks;
                    }
                safe->statusBar.flashMessage (name + ": " + juce::String (added) + " processors on " + juce::String (tracks) + (tracks == 1 ? " track" : " tracks")
                                              + ", before the fader (" + chain->description + ")");
                if (safe->view) safe->view->changed();
            });
        }
        if (sub.getNumItems() > 0) m.addSubMenu (cat, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}
