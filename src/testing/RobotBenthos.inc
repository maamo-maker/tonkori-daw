// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Eledone's. The window of Rumbling in the Benthos,
// the sea bed on its stand, on the last track: as it is in Ink; in Paper in the ground's own time, with everybody at home.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool aside = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Rumbling in the Benthos, " + (aside ? "everybody at home" : "as it is"), [this, scheme, aside]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.benthos");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           for (auto* id : { "b7on", "b8on", "b9on" })
                               if (aside) if (auto* q = fxp->apvts.getParameter (id)) { q->setValueNotifyingHost (1.0f); if (auto* time = fxp->apvts.getParameter ("time")) time->setValueNotifyingHost (0.0f); }
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("benthos-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: twenty-two knobs and nine voices, and two menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 31 || menus < 2) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (31 and 2)";
                   }
                   if (spacePlugin != nullptr)
                   {
                       if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                       spacePlugin->deleteFromParent();
                   }
                   spacePlugin = nullptr;
                   return fault;
               }, 6000);          // the sea bed is drawn on a thread of its own: some seconds the first time
        }
