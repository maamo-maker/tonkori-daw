// Included by Robot.inc in the MIDI robot's script. Build 57, main line: the preset controls in a Tonkori plug-in's
// window. Reverb on a track with its window open; ">" loads the first factory preset and the button names it; a moved
// setting marks it modified; Find a Preset lists only what matches "hall" and choosing a row loads it; the window closes.
{
    auto reverbProc = [this]() -> tonkori::fx::Processor*
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (spacePlugin.get());
        return ext != nullptr ? dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
    };
    auto byId = [] (const juce::String& id) -> juce::Component*
    {
        auto all = allById (id);
        return all.isEmpty() ? nullptr : all.getFirst();
    };
    S ("Presets: Reverb on a track, its window open, the preset button showing", [this]
       {
           auto t = tracks();
           if (t.isEmpty() || edit() == nullptr) return;
           auto proc = tonkori::fx::create ("fx.reverb");
           juce::PluginDescription d;
           proc->fillInPluginDescription (d);
           auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
           t.getFirst()->pluginList.insertPlugin (plug, 0, nullptr);
           spacePlugin = plug;
           juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
       },
       [this, byId] { return pluginWindow() != nullptr && byId ("fx.presets") != nullptr ? juce::String() : juce::String ("no window or no preset button"); }, 1000);
    S ("Presets: > loads the first factory preset and the button names it", [byId]
       {
           if (auto* b = dynamic_cast<juce::Button*> (byId ("fx.presetNext"))) if (b->onClick) b->onClick();
       },
       [reverbProc, byId]
       {
           auto* p = reverbProc();
           auto* b = dynamic_cast<juce::Button*> (byId ("fx.presets"));
           if (p == nullptr || b == nullptr) return juce::String ("no Reverb or no button");
           const auto first = p->factoryPresets().front().name;
           if (p->currentPresetName() != first) return "loaded \"" + p->currentPresetName() + "\", not \"" + first + "\"";
           return b->getButtonText().startsWith (first) && ! b->getButtonText().endsWith ("*") ? juce::String() : "the button reads \"" + b->getButtonText() + "\"";
       }, 700);
    S ("Presets: a setting moved marks the preset modified (*)", [reverbProc]
       {
           if (auto* p = reverbProc())
               for (auto* prm : p->getParameters())
                   if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() != "bypass")
                   {
                       rp->setValueNotifyingHost (rp->getValue() > 0.5f ? rp->getValue() - 0.2f : rp->getValue() + 0.2f);
                       break;
                   }
       },
       [reverbProc, byId]
       {
           auto* p = reverbProc();
           auto* b = dynamic_cast<juce::Button*> (byId ("fx.presets"));
           if (p == nullptr || b == nullptr) return juce::String ("no Reverb or no button");
           return p->currentPresetModified() && b->getButtonText().endsWith ("*") ? juce::String() : "not marked: \"" + b->getButtonText() + "\"";
       }, 900);
    S ("Presets: Find a Preset lists only the presets matching \"hall\"; choosing one loads it", [reverbProc]
       {
           if (auto* p = reverbProc())
               if (auto* ed = dynamic_cast<tonkori::fx::ui::Editor*> (p->getActiveEditor())) ed->showPresetBrowser();
       },
       [reverbProc, byId]
       {
           auto* p = reverbProc();
           auto* browser = dynamic_cast<tonkori::fx::ui::Editor::PresetBrowser*> (byId ("fx.presetBrowser"));
           if (p == nullptr || browser == nullptr) return juce::String ("no browser");
           const int total = (int) p->allPresetEntries().size();
           browser->setQuery ("hall");
           const int shown = browser->shownCount();
           juce::String why;
           if (shown <= 0 || shown >= total) why << shown << " of " << total << " shown for \"hall\"; ";
           browser->choose (0);
           bool matches = false;
           for (auto& e : p->allPresetEntries())
               if (e.name == p->currentPresetName())
                   matches = (e.name + " " + e.category + " " + e.description + " " + e.basis).containsIgnoreCase ("hall");
           if (! matches) why << "loaded \"" << p->currentPresetName() << "\"; ";
           if (auto* box = browser->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
           return why;
       }, 1200);
    S ("Presets: the window closes and Reverb comes off the track", [this]
       {
           if (spacePlugin != nullptr)
           {
               if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
               spacePlugin->deleteFromParent();
           }
           spacePlugin = nullptr;
       },
       [this] { return pluginWindow() == nullptr ? juce::String() : juce::String ("a plug-in window is still open"); }, 700);
}
