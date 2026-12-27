// Included by MainComponent.cpp. Window configurations (Build 52): model in model/WindowConfigs.h.
// Window > Window Configurations: Store 1 to 10 keeps which tool windows are open and where, the main window's place,
// and whether the inspector and the mixer show; Recall 1 to 10 puts them back. Kept with the app's settings.

namespace
{
    // the tool windows a configuration covers: their titles, and the command that opens each
    struct ConfigWindow { const char* title; juce::CommandID open; };
    const std::vector<ConfigWindow>& configWindows()
    {
        static const std::vector<ConfigWindow> w {
            { "Clip List", Cmd::clipListWindow }, { "Track List", Cmd::trackList }, { "Groups", Cmd::groupsWindow },
            { "Content Browser", Cmd::contentBrowser }, { "Reference Strip", Cmd::referenceStrip }, { "Loudness", Cmd::loudnessWindow },
            { "Meter Bridge", Cmd::meterBridge }, { "Markers", Cmd::markerList }, { "Take Log", Cmd::takeLog }, { "Session Notes", Cmd::sessionNotes }, { "Recorders", Cmd::showRecorders },
            { "Transcript", Cmd::transcriptWindow }, { "MIDI Learn", Cmd::midiLearnWindow }, { "MIDI Clock Out", Cmd::midiClockOut },
            { "CD / DDP", Cmd::cdWindow }, { "Power", Cmd::powerWindow }, { "Assistant", Cmd::assistantWindow },
        };
        return w;
    }

    juce::TopLevelWindow* windowTitled (const juce::String& title)
    {
        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i))
                if (w->getName() == title) return w;
        return nullptr;
    }
}

tonkori::windowconfigs::List MainComponent::windowConfigs()
{
    return tonkori::windowconfigs::List::fromXmlString (props().getValue ("tkWindowConfigs"));
}

tonkori::windowconfigs::Config MainComponent::currentWindowConfig (int slot, const juce::String& name)
{
    tonkori::windowconfigs::Config c;
    c.slot = slot; c.name = name;
    c.inspector = view != nullptr && view->showInspector;
    c.mixer = view != nullptr && view->showMixer;
    if (auto* top = getTopLevelComponent()) c.mainBounds = top->getBounds();
    for (auto& cw : configWindows())
        if (auto* w = windowTitled (cw.title); w != nullptr && w->isVisible())
            c.windows.push_back ({ cw.title, w->getBounds() });
    return c;
}

void MainComponent::storeWindowConfig (int slot)
{
    auto list = windowConfigs();
    const auto* old = list.find (slot);
    auto c = currentWindowConfig (slot, old != nullptr ? old->name : juce::String());
    if (! list.store (c)) return;
    props().setValue ("tkWindowConfigs", list.toXmlString());
    statusBar.flashMessage ("Window configuration " + juce::String (slot) + " stored: " + juce::String ((int) c.windows.size()) + " window(s), inspector "
                            + (c.inspector ? "shown" : "hidden") + ", mixer " + (c.mixer ? "shown" : "hidden"));
    menuItemsChanged();
}

void MainComponent::recallWindowConfig (int slot)
{
    if (view == nullptr) return;
    const auto list = windowConfigs();
    const auto* c = list.find (slot);
    if (c == nullptr) { statusBar.flashMessage ("Window configuration " + juce::String (slot) + " is empty: Window > Window Configurations > Store"); return; }
    auto display = [] (juce::Rectangle<int> r)
    {
        if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (r)) return d->userArea;
        return r;
    };
    if (view->showInspector != c->inspector) { view->showInspector = c->inspector; resized(); }
    if (view->showMixer != c->mixer) { view->showMixer = c->mixer; placeMixer(); }
    if (auto* top = getTopLevelComponent(); top != nullptr && ! c->mainBounds.isEmpty())
        if (auto* peer = top->getPeer(); peer == nullptr || ! peer->isFullScreen())
            top->setBounds (tonkori::windowconfigs::onScreen (c->mainBounds, display (c->mainBounds)));
    for (auto& cw : configWindows())
    {
        auto* w = windowTitled (cw.title);
        const bool shown = w != nullptr && w->isVisible();
        if (! c->has (cw.title))
        {
            if (shown) w->setVisible (false);
            continue;
        }
        if (! shown) commandManager.invokeDirectly (cw.open, false);
        w = windowTitled (cw.title);
        if (w == nullptr) continue;
        if (! w->isVisible()) w->setVisible (true);
        for (auto& ws : c->windows)
            if (ws.name == cw.title) w->setBounds (tonkori::windowconfigs::onScreen (ws.bounds, display (ws.bounds)));
    }
    view->changed();
    statusBar.flashMessage ("Window configuration " + juce::String (slot) + ": " + c->name);
}

void MainComponent::addWindowConfigMenu (juce::PopupMenu& m)
{
    const auto list = windowConfigs();
    juce::PopupMenu sub;
    for (int i = 1; i <= tonkori::windowconfigs::slots; ++i)
    {
        const auto* c = list.find (i);
        sub.addCommandItem (&commandManager, Cmd::windowConfigRecall1 + (i - 1), "Recall " + juce::String (i) + (c != nullptr ? ": " + c->name : juce::String (" (empty)")));
    }
    sub.addSeparator();
    for (int i = 1; i <= tonkori::windowconfigs::slots; ++i)
        sub.addCommandItem (&commandManager, Cmd::windowConfigStore1 + (i - 1), "Store " + juce::String (i));
    sub.addSeparator();
    juce::PopupMenu names, clear;
    for (auto& c : list.configs)
    {
        const int slot = c.slot;
        names.addItem (juce::String (slot) + ": " + c.name, [this, slot]
        {
            auto* aw = new juce::AlertWindow ("Window configuration " + juce::String (slot), "Its name", juce::MessageBoxIconType::NoIcon, this);
            auto list2 = windowConfigs();
            aw->addTextEditor ("name", list2.find (slot) != nullptr ? list2.find (slot)->name : juce::String());
            aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, slot, aw] (int r)
            {
                if (r != 1) return;
                auto l = windowConfigs();
                if (auto* c2 = l.find (slot)) { auto copy = *c2; copy.name = aw->getTextEditorContents ("name"); l.store (copy); props().setValue ("tkWindowConfigs", l.toXmlString()); menuItemsChanged(); }
            }), true);
        });
        clear.addItem (juce::String (slot) + ": " + c.name, [this, slot]
        {
            auto l = windowConfigs();
            if (l.remove (slot)) { props().setValue ("tkWindowConfigs", l.toXmlString()); menuItemsChanged(); statusBar.flashMessage ("Window configuration " + juce::String (slot) + " cleared"); }
        });
    }
    sub.addSubMenu ("Rename", names, ! list.configs.empty());
    sub.addSubMenu ("Clear", clear, ! list.configs.empty());
    m.addSubMenu ("Window Configurations", sub);
}
