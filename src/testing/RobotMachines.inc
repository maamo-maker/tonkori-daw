// Included inside the screenshots robot's window shots (src/testing/Robot.inc), after Eledone's. The machine above the controls of a
// plug-in's window, in the app itself: the Compressor's in Ink, the Parametric EQ's in Paper, on the last track. It is there, and drawn.
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String tag = juce::String (scheme).toLowerCase();
            const bool ink = juce::String (scheme) == "Ink";
            S (juce::String ("Windows, ") + scheme + ": the machine of the " + (ink ? "Compressor" : "Parametric EQ"), [this, scheme, ink]
               {
                   mc.setTheme (scheme);
                   auto t = tracks();
                   if (t.isEmpty() || edit() == nullptr) return;
                   auto proc = tonkori::fx::create (ink ? "dyn.compressor" : "eq.parametric");
                   if (proc == nullptr) return;
                   juce::PluginDescription d;
                   proc->fillInPluginDescription (d);
                   auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                   t.getLast()->pluginList.insertPlugin (plug, 0, nullptr);
                   spacePlugin = plug;
                   juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
               },
               [this, tag, ink]
               {
                   auto* w = pluginWindow();
                   if (w != nullptr) windowShot (juce::String (ink ? "machine-compressor-" : "machine-equalizer-") + tag, w->getTopLevelComponent());
                   juce::String fault;
                   if (w == nullptr) fault = "no window";
                   else
                   {
                       juce::Component* machine = nullptr;
                       std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { if (c.getComponentID() == "fx.figure") machine = &c; for (auto* k : c.getChildren()) walk (*k); };
                       walk (*w->getTopLevelComponent());
                       // (on a screen too low for both, the machine is left out on purpose: then there is nothing to look at here)
                       if (machine == nullptr) fault = "its window has no machine";
                       else if (machine->isShowing())
                       {
                           // drawn: a picture with lights and darks in it, and not the empty ground
                           auto shot = machine->createComponentSnapshot (machine->getLocalBounds());
                           float least = 1.0f, most = 0.0f;
                           for (int y = 0; y < shot.getHeight() - 30; y += 3) for (int x = 0; x < shot.getWidth(); x += 3) { const float v = shot.getPixelAt (x, y).getPerceivedBrightness(); least = juce::jmin (least, v); most = juce::jmax (most, v); }
                           if (most - least < 0.35f) fault = "the machine is not drawn (from " + juce::String (least, 2) + " to " + juce::String (most, 2) + ")";
                       }
                   }
                   if (spacePlugin != nullptr)
                   {
                       if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                       spacePlugin->deleteFromParent();
                   }
                   spacePlugin = nullptr;
                   return fault;
               }, 3500);          // it is drawn on a thread of its own: a second or so the first time
        }
