// Included by Robot.inc in the MIDI robot's script, after RobotMiniatures.inc. Nomos and Yenisei in the app, by their windows:
// Nomos before Yenisei on a track, played by the transport; a step clicked, a memory key kept and brought back, a tongue
// found by its musician's name, Dice and a padlock, Write to Track and its Undo; both windows photographed in two schemes.
{
    auto nomos = [this]() -> tonkori::fx::Nomos*
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (spacePlugin.get());
        return ext != nullptr ? dynamic_cast<tonkori::fx::Nomos*> (ext->getAudioPluginInstance()) : nullptr;
    };
    auto first = [] (const juce::String& id) -> juce::Component* { auto all = allById (id); return all.isEmpty() ? nullptr : all.getFirst(); };
    auto valueOf = [nomos] (const char* id) { auto* n = nomos(); auto* p = n != nullptr ? dynamic_cast<juce::RangedAudioParameter*> (n->apvts.getParameter (id)) : nullptr; return p != nullptr ? p->convertFrom0to1 (p->getValue()) : -1.0f; };
    auto clickOn = [] (juce::Component* c, juce::Point<float> at)
    {
        if (c == nullptr) return;
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, at, now, 1, false);
        c->mouseDown (e); c->mouseUp (e);
    };
    auto themeWas = std::make_shared<juce::String>();
    auto kept = std::make_shared<std::array<float, 3>>();
    auto tracksWere = std::make_shared<int> (0);
    auto yenisei = std::make_shared<te::Plugin::Ptr>(), writer = std::make_shared<te::Plugin::Ptr>();

    S ("Nomos: before Yenisei on a track, its window open", [this, themeWas, yenisei]
       {
           auto t = tracks();
           if (t.isEmpty() || edit() == nullptr) return;
           *themeWas = mc.getTheme();
           auto put = [&] (const char* id, const char* preset, int at) -> te::Plugin::Ptr
           {
               auto proc = tonkori::fx::create (id); juce::PluginDescription d; proc->fillInPluginDescription (d);
               auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
               t.getFirst()->pluginList.insertPlugin (plug, at, nullptr);
               if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get())) if (auto* p = dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance())) for (auto& pr : p->factoryPresets()) if (pr.name == preset) p->applyFactoryPreset (pr);
               return plug;
           };
           spacePlugin = put ("note.nomos", "Overtone Song", 0);
           if (auto* ext = dynamic_cast<te::ExternalPlugin*> (spacePlugin.get())) if (auto* p = dynamic_cast<tonkori::fx::Nomos*> (ext->getAudioPluginInstance())) if (auto* in = p->apvts.getParameter ("input")) in->setValueNotifyingHost (in->convertTo0to1 (3.0f));      // (keys of the track's own clips stay out of it)
           *yenisei = put ("inst.yenisei", "Sung from the Keys", 1);
           juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
       },
       [this, nomos, first]
       {
           if (nomos() == nullptr || pluginWindow() == nullptr) return juce::String ("no window");
           for (auto* id : { "nomos.wave", "nomos.tongue", "nomos.lane.Gate", "nomos.lane.Mod", "nomos.keys", "nomos.write", "nomos.dice", "nomos.speak", "nomos.input" }) if (first (id) == nullptr) return "no " + juce::String (id);
           return juce::String();
       }, 1400);
    S ("Nomos: the transport played for three seconds: it runs on the session's time, and Yenisei sings", [this] { auto& tr = edit()->getTransport(); tr.setPosition (te::TimePosition()); tr.play (false); },
       [this, nomos, yenisei]
       {
           auto* n = nomos(); auto* ext = dynamic_cast<te::ExternalPlugin*> (yenisei->get()); auto* y = ext != nullptr ? dynamic_cast<tonkori::fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
           const bool runs = n != nullptr && n->shown().running; const double at = n != nullptr ? n->shown().ppq : 0.0, drone = y != nullptr ? tonkori::fx::yeniseiSings (*y).first : 0.0;
           edit()->getTransport().stop (false, false);
           if (! runs || at < 1.0) return "it is not running (" + juce::String (at, 2) + " quarters in)";
           return std::abs (drone - 130.81) < 1.0 ? juce::String() : "the drone is at " + juce::String (drone, 1) + " Hz, not C3";
       }, 3000);
    S ("Nomos: a step of the Gate clicked: it changes; Dice with the Gate locked: the wave moves and the Gate does not", [nomos, valueOf, first, clickOn, kept]
       {
           auto* lane = first ("nomos.lane.Gate"); if (lane == nullptr || nomos() == nullptr) return;
           (*kept)[0] = valueOf ("gate");
           for (auto* c : lane->getChildren()) if (c->getHeight() > 60) clickOn (c, { (float) c->getWidth() * 1.5f / 16.0f, 10.0f });
           (*kept)[1] = valueOf ("gate"); (*kept)[2] = valueOf ("take");
           nomos()->setLocked (tonkori::fx::nomos::sGate, true);
           if (auto* b = dynamic_cast<juce::Button*> (first ("nomos.dice"))) b->triggerClick();
       },
       [nomos, valueOf, kept]
       {
           const auto before = (unsigned) juce::roundToInt ((*kept)[0]), after = (unsigned) juce::roundToInt ((*kept)[1]);
           if (nomos() != nullptr) nomos()->setLocked (tonkori::fx::nomos::sGate, false);
           if ((before ^ after) != 2u) return "the click changed " + juce::String::toHexString ((int) (before ^ after)) + ", not the second step";
           if (std::abs (valueOf ("gate") - (*kept)[1]) > 0.5f) return juce::String ("Dice changed the locked Gate");
           return std::abs (valueOf ("take") - (*kept)[2]) > 0.5f ? juce::String() : juce::String ("Dice changed nothing");
       }, 700);
    S ("Nomos: a memory key clicked keeps it; the tongue changed; the key clicked again brings it back", [nomos, valueOf, first, clickOn, kept]
       {
           auto* keys = first ("nomos.keys"); if (keys == nullptr || nomos() == nullptr) return;
           (*kept)[0] = valueOf ("tongue"); clickOn (keys, { (float) keys->getWidth() * 3.5f / 16.0f, 10.0f });
           if (auto* p = nomos()->apvts.getParameter ("tongue")) p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.1f : 0.9f);
           (*kept)[1] = valueOf ("tongue"); clickOn (keys, { (float) keys->getWidth() * 3.5f / 16.0f, 10.0f });
       },
       [nomos, valueOf, kept]
       {
           if (nomos() == nullptr || ! nomos()->memoryUsed (3)) return juce::String ("the fourth key is empty");
           return (*kept)[1] != (*kept)[0] && valueOf ("tongue") == (*kept)[0] ? juce::String() : juce::String ("the tongue did not come back");
       }, 600);
    S ("Nomos: the search knows whose language each tongue is", [] {},
       [nomos] { return nomos() != nullptr && tonkori::fx::nomosSearchForTest (*nomos(), "coltrane").size() == 1 ? juce::String() : juce::String ("coltrane finds nothing, or more than one"); }, 200);
    S ("Nomos: Write to Track: a new track with the chapter on it, muted", [this, first, tracksWere] { *tracksWere = tracks().size(); if (auto* b = dynamic_cast<juce::Button*> (first ("nomos.write"))) b->triggerClick(); },
       [this, tracksWere]
       {
           const auto all = tracks(); if (all.size() != *tracksWere + 1) return "there are " + juce::String (all.size()) + " tracks, for " + juce::String (*tracksWere + 1);
           int notes = 0; bool muted = false; for (auto* t : all) for (auto* c : t->getClips()) if (auto* m = dynamic_cast<te::MidiClip*> (c)) if (t->getName().startsWith ("Nomos")) { notes += m->getSequence().getNumNotes(); muted = t->isMuted (false); }
           return notes > 0 && muted ? juce::String() : juce::String (notes) + " notes, " + (muted ? "muted" : "not muted");
       }, 900);
    // (an autosave comes in between, as one does every minute: now and then it came at just that moment, and its bringing a routed
    // track's number up to date was what Undo took back. Engine patch 0049)
    S ("Nomos: Edit > Undo takes the new track away", [this] { mc.autosaveNow (true); invoke (Cmd::undo); },
       [this, tracksWere] { return tracks().size() == *tracksWere ? juce::String() : juce::String (tracks().size()) + " tracks, for " + juce::String (*tracksWere) + "; still to undo: " + edit()->getUndoManager().getUndoDescriptions().joinIntoString (", ").substring (0, 200) + "; undone: " + edit()->getUndoManager().getRedoDescriptions().joinIntoString (", ").substring (0, 100); }, 900);
    for (auto* scheme : { "Ink", "Paper" })
        for (int which = 0; which < 2; ++which)
        {
            const juce::String sch (scheme), name (which == 0 ? "nomos" : "yenisei");
            S ((which == 0 ? "Nomos" : "Yenisei") + juce::String (" photographed in ") + sch, [this, sch, which, yenisei, writer]
               {
                   mc.setTheme (sch);
                   if (*writer == nullptr) *writer = spacePlugin;
                   auto show = which == 0 ? *writer : *yenisei, hide = which == 0 ? *yenisei : *writer;
                   spacePlugin = show;                          // (pluginWindow() is its window)
                   if (hide != nullptr && hide->windowState != nullptr) hide->windowState->closeWindowExplicitly();
                   if (show != nullptr) show->showWindowExplicitly();
               },
               [this, sch, name]
               {
                   auto* w = pluginWindow(); if (w == nullptr) return juce::String ("no window");
                   juce::FileOutputStream o (opt.dir.getChildFile (name + "-" + sch.toLowerCase() + ".png")); if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o); }
                   return juce::String();
               }, 1000);
        }
    S ("Nomos and Yenisei: windows closed, off the track, the scheme as it was", [this, themeWas, yenisei, writer]
       {
           mc.setTheme (*themeWas);
           for (auto p : { *writer, *yenisei }) if (p != nullptr) { if (p->windowState != nullptr) p->windowState->closeWindowExplicitly(); p->deleteFromParent(); }
           spacePlugin = nullptr; *yenisei = nullptr; *writer = nullptr;
       },
       [this] { return pluginWindow() == nullptr ? juce::String() : juce::String ("a plug-in window is still open"); }, 700);
}
