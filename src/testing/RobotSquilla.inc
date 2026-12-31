// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Lapidary's. Squilla's window, the
// animal in three dimensions, on the last track, in Ink and Paper, set as its preset Threat Display (every part on).
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            S (juce::String ("Windows, ") + scheme + ": Squilla, every part on", [this, scheme]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.squilla");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           for (auto [id, v] : { std::pair<const char*, float> { "strike", 85.0f }, { "load", 80.0f }, { "blowMs", 12.0f }, { "bubble", 3.0f }, { "depth", 10.0f },
                                                 { "rumble", 50.0f }, { "group", 4.0f }, { "fluoresce", 60.0f }, { "layers", 8.0f } })
                               if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("squilla-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: twelve knobs and three menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 12 || menus < 3) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (12 and 3)";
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
