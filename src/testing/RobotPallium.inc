// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Milnesium's. Pallium's window, the
// vampire squid in three dimensions, on the last track: its web hanging in Ink; in Paper with its cloak up over it.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool up = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Pallium, " + (up ? "with its cloak up" : "with its cloak down"), [this, scheme, up]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("fx.pallium");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter ("turn"))) rp->setValueNotifyingHost (rp->convertTo0to1 (up ? 100.0f : 0.0f));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("pallium-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: nine knobs and three menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 9 || menus < 3) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (9 and 3)";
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
