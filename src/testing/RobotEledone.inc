// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Pompilius'. Eledone's window, the
// octopus in three dimensions, on the last track: as it is in Ink; in Paper with all its arms to one side.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool aside = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Eledone, " + (aside ? "its arms to one side" : "as it is"), [this, scheme, aside]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.eledone");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           for (int k = 0; aside && k < 8; ++k)
                               if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter ("a" + juce::String (k + 1) + "pan"))) rp->setValueNotifyingHost (rp->convertTo0to1 (100.0f - 14.0f * (float) k));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("eledone-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: fifteen knobs (the four of the arm last held among them) and four menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 15 || menus < 4) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (15 and 4)";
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
