// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Squilla's. Milnesium's window, the
// tardigrade in three dimensions, on the last track: full of water in Ink; in Paper with its water out. (Nothing plays
// here, so in Paper it is heavy-eyed and waits for a sound to hold.)
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool asleep = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Milnesium, " + (asleep ? "with its water out" : "full of water"), [this, scheme, asleep]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.milnesium");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter ("water"))) rp->setValueNotifyingHost (rp->convertTo0to1 (asleep ? 5.0f : 100.0f));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("milnesium-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: eleven knobs and three menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 11 || menus < 3) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (11 and 3)";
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
