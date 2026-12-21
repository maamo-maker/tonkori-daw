// Included by Robot.inc in the MIDI robot's script, after RobotPresets.inc. Build 64 (lane D): the Tonkori Miniatures
// in the app, stage 1's six effects and stage 2's six instruments and note tool. Each one on a track with its window open: the face (four controls, the plate, the stage) photographed in
// a dark and a light scheme for the owner; a hand held and let go; the lid opened, Recast clicked, Edit > Undo bringing
// the serial back; the window closed and the plug-in off the track.
{
    auto mini = [this]() -> tonkori::fx::Miniature*
    {
        auto* ext = dynamic_cast<te::ExternalPlugin*> (spacePlugin.get());
        return ext != nullptr ? dynamic_cast<tonkori::fx::Miniature*> (ext->getAudioPluginInstance()) : nullptr;
    };
    auto firstById = [] (const juce::String& id) -> juce::Component*
    {
        auto all = allById (id);
        return all.isEmpty() ? nullptr : all.getFirst();
    };
    auto serialBefore = std::make_shared<std::uint64_t> (0);
    auto themeWas = std::make_shared<juce::String>();

    for (auto* id : { "fx.earthshine", "fx.permeance", "fx.springtide", "fx.escapement", "fx.noctiluca", "fx.palimpsest",
                      // stage 2: the instruments and the note tool
                      "inst.quintile", "inst.nodaline", "inst.drumlin", "inst.levanter", "inst.cantoria", "inst.volery", "note.ephemeris" })
    {
        const juce::String pid (id), shot = pid.fromFirstOccurrenceOf (".", false, false);
        S ("Miniatures: " + pid + " on a track, its window open, the face showing", [this, pid, themeWas]
           {
               auto t = tracks();
               if (t.isEmpty() || edit() == nullptr) return;
               *themeWas = mc.getTheme();
               auto proc = tonkori::fx::create (pid);
               juce::PluginDescription d;
               proc->fillInPluginDescription (d);
               auto plug = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
               t.getFirst()->pluginList.insertPlugin (plug, 0, nullptr);
               spacePlugin = plug;
               juce::Timer::callAfterDelay (300, [this] { if (spacePlugin != nullptr) spacePlugin->showWindowExplicitly(); });
           },
           [this, mini, firstById]
           {
               auto* m = mini();
               if (m == nullptr || pluginWindow() == nullptr) return juce::String ("no window");
               int knobs = 0;
               for (auto& fid : m->faceIds()) if (firstById ("mini.face." + fid) != nullptr) ++knobs;
               if (knobs != 4) return "the face shows " + juce::String (knobs) + " of its four controls";
               return firstById ("mini.plate") != nullptr && firstById ("mini.stage") != nullptr ? juce::String() : juce::String ("no plate or no stage");
           }, 1200);
        for (auto* scheme : { "Ink", "Paper" })
        {
            const juce::String sch (scheme);
            S ("Miniatures: " + pid + " photographed in " + sch, [this, sch] { mc.setTheme (sch); },
               [this, shot, sch]
               {
                   auto* w = pluginWindow();
                   if (w == nullptr) return juce::String ("no window");
                   juce::FileOutputStream o (opt.dir.getChildFile ("miniature-" + shot + "-" + sch.toLowerCase() + ".png"));
                   if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds()), o); }
                   return juce::String();
               }, 900);
        }
        S ("Miniatures: " + pid + "'s first hand held: it acts; let go: it rests", [mini]
           {
               if (auto* m = mini()) m->hold (m->hands().front().id, true);
           },
           [mini]
           {
               auto* m = mini();
               if (m == nullptr) return juce::String ("gone");
               const auto h = m->hands().front();
               const bool held = m->held (h.id);
               m->hold (h.id, false);
               return held && ! m->held (h.id) ? juce::String() : "the hand " + h.name + (held ? " did not let go" : " was not held");
           }, 600);
        S ("Miniatures: " + pid + "'s lid opened, Recast clicked: a new serial", [mini, firstById, serialBefore]
           {
               auto* m = mini();
               if (m == nullptr) return;
               *serialBefore = m->serial();
               if (auto* lid = dynamic_cast<juce::Button*> (firstById ("mini.lid"))) lid->triggerClick();
               juce::Timer::callAfterDelay (150, [firstById] { if (auto* b = dynamic_cast<juce::Button*> (firstById ("mini.recast"))) b->triggerClick(); });
           },
           [mini, serialBefore]
           {
               auto* m = mini();
               return m != nullptr && m->serial() != *serialBefore ? juce::String() : juce::String ("the serial did not change");
           }, 900);
        S ("Miniatures: " + pid + ": Edit > Undo brings the serial back", [this] { invoke (Cmd::undo); },
           [mini, serialBefore]
           {
               auto* m = mini();
               return m != nullptr && m->serial() == *serialBefore ? juce::String() : juce::String ("the serial is not the one before Recast");
           }, 700);
        S ("Miniatures: " + pid + "'s window closed, off the track, the scheme as it was", [this, themeWas]
           {
               mc.setTheme (*themeWas);
               if (spacePlugin != nullptr)
               {
                   if (spacePlugin->windowState != nullptr) spacePlugin->windowState->closeWindowExplicitly();
                   spacePlugin->deleteFromParent();
               }
               spacePlugin = nullptr;
           },
           [this] { return pluginWindow() == nullptr ? juce::String() : juce::String ("a plug-in window is still open"); }, 700);
    }
}
