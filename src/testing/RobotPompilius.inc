// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Sepia's. Pompilius' window, the
// nautilus in three dimensions, on the last track: as it is in Ink; in Paper far down, its hood drawn over it.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool deep = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Pompilius, " + (deep ? "far down, its hood drawn" : "as it is"), [this, scheme, deep]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.pompilius");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           for (auto [id, v] : { std::pair<const char*, float> { "depth", deep ? 560.0f : 100.0f }, { "hood", deep ? 100.0f : 0.0f }, { "liquid", deep ? 40.0f : 0.0f } })
                               if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("pompilius-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: sixteen knobs and a menu
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 16 || menus < 1) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (16 and 1)";
                   }
                   if (spacePlugin != nullptr)
                   {
                       if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                       spacePlugin->deleteFromParent();
                   }
                   spacePlugin = nullptr;
                   return fault;
               }, 3500);          // the animal is drawn on a thread of its own: a second or so the first time
        }
