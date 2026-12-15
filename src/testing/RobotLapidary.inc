// Included inside the screenshots robot's window shots (src/testing/Robot.inc). Build 65: Lapidary's window, on the
// Piano track, in Ink and Paper: Moonstone 30 degrees off axis at 20 cm, its portrait, pattern, response and display.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            S (juce::String ("Windows, ") + scheme + ": Lapidary, Moonstone 30 degrees off axis at 20 cm", [this, scheme]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.lapidary");
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           for (auto [id, v] : { std::pair<const char*, float> { "mic", 1.0f }, { "angle", 30.0f }, { "dist", 20.0f } })     // Moonstone
                               if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("lapidary-" + tag, w->getTopLevelComponent());
                   const bool open = w != nullptr;
                   if (spacePlugin != nullptr)
                   {
                       if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                       spacePlugin->deleteFromParent();
                   }
                   spacePlugin = nullptr;
                   return open ? juce::String() : juce::String ("no window");
               }, 1500);
        }
