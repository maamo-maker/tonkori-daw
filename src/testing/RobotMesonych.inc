// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Pallium's. Mesonych's window, the
// colossal squid in three dimensions, on the last track: at rest in Ink; in Paper with its lights up.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool up = juce::String (scheme) == "Paper";
            S (juce::String ("Windows, ") + scheme + ": Mesonych, " + (up ? "with its lights up" : "at rest"), [this, scheme, up]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create ("inst.mesonych");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                       if (auto* fxp = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()))
                           if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (fxp->apvts.getParameter ("resonance"))) rp->setValueNotifyingHost (rp->convertTo0to1 (up ? 85.0f : 25.0f));
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot ("mesonych-" + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       // every control is there to be turned: nineteen knobs and four menus
                       int knobs = 0, menus = 0;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                       {
                           if (dynamic_cast<juce::Slider*> (&c) != nullptr && c.isShowing()) ++knobs;
                           if (dynamic_cast<juce::ComboBox*> (&c) != nullptr && c.isShowing()) ++menus;
                           for (auto* k : c.getChildren()) walk (*k);
                       };
                       walk (*w->getTopLevelComponent());
                       if (knobs < 19 || menus < 4) fault = "its window shows " + juce::String (knobs) + " knobs and " + juce::String (menus) + " menus (19 and 4)";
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
