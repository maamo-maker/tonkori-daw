// Included in Robot's class body (Build 64, item 64.1: Freeze never refuses because of routing; 64.3: a bus freezes, and
// a frozen track whose chain changed is frozen again by Tonkori).
// Run by the menus robot after the power steps. A track sits in a headphone mix (a pre-fader send to a cue bus,
// made as View > RME TotalMix FX > Headphone Mixes makes it) and sends post-fader to a reverb bus. Freeze from the
// Track menu, the track header's menu and the mixer strip's menu: it freezes every time, with no dialog and none
// of the engine's words. Then Freeze and Unfreeze 200 times, playing between each.

    te::EditItemID freeze641Track;
    te::Plugin::Ptr freeze641Insert;
    juce::StringArray freeze641Buses;
    int freeze641Toggles = 0;

    te::AudioTrack* freeze641() { return edit() ? dynamic_cast<te::AudioTrack*> (te::findTrackForID (*edit(), freeze641Track)) : nullptr; }

    te::AudioTrack* freeze642Bus()
    {
        if (freeze641Buses.isEmpty()) return nullptr;
        for (auto* t : tracks()) if (t->getName() == freeze641Buses[0]) return dynamic_cast<te::AudioTrack*> (t);    // the reverb bus
        return nullptr;
    }

    static bool freeze641EngineWords (const juce::String& s)
    {
        return s.containsIgnoreCase ("Freeze Point") || s.containsIgnoreCase ("Rack or aux send")
            || s.containsIgnoreCase ("can't be frozen because") || s.containsIgnoreCase ("outputs to another track so");
    }

    juce::String freeze641Check (bool shouldBeFrozen)
    {
        auto* t = freeze641();
        if (t == nullptr || freeze641Insert == nullptr) return "no track";
        if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return "a dialog opened";
        const auto line = mc.statusBar.lastMessage();
        if (freeze641EngineWords (line)) return "the engine's words in the status line: " + line;
        if (tonkori::power::isFrozen (*t) != shouldBeFrozen) return juce::String (shouldBeFrozen ? "not frozen" : "still frozen") + " (" + line + ")";
        if (freeze641Insert->isFrozen() != shouldBeFrozen) return "the insert is " + juce::String (shouldBeFrozen ? "still running" : "still off");
        for (auto& s : tonkori::routing::sendsOf (*t))
            if (s.plugin->isFrozen() || ! s.plugin->isEnabled()) return "a send was switched off";
        return {};
    }

    void buildFreezeRoutingSteps()
    {
        S ("Freeze 64.1: a track in a headphone mix (a pre-fader send to its cue bus) with a post-fader send to a reverb bus", [this]
           {
               collectPluginChoices();
               transaction ("freeze 64.1 track");
               auto* last = tracks().getLast();
               auto t = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);
               if (t == nullptr) return;
               t->setName ("Robot Bass");
               freeze641Track = t->itemID;
               t->insertWaveClip ("B", tone, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
               freeze641Insert = pluginChoices.empty() ? nullptr : createPlugin (pluginChoices.front());
               if (freeze641Insert != nullptr) t->pluginList.insertPlugin (freeze641Insert, 0, nullptr);
               freeze641Buses.clear();
               if (auto* rev = tonkori::routing::createBus (*edit(), "Robot Reverb"))
               {
                   freeze641Buses.add (rev->getName());
                   tonkori::routing::addSend (*t, tonkori::routing::busNumberOf (*rev), false, -12.0f);
               }
               if (mc.totalMix != nullptr)
                   if (auto* cue = mc.totalMix->createCue ("Robot Singer", 2)) freeze641Buses.add (cue->getName());
               mc.selectionManager.selectOnly (t.get());
           },
           [this]
           {
               auto* t = freeze641();
               if (t == nullptr || freeze641Insert == nullptr) return juce::String ("no track or plug-in");
               int pre = 0, post = 0;
               for (auto& s : tonkori::routing::sendsOf (*t)) (s.preFader ? pre : post)++;
               return pre >= 1 && post >= 1 ? juce::String() : "sends: " + juce::String (pre) + " pre, " + juce::String (post) + " post";
           }, 800);

        S ("Freeze 64.1: Track > Freeze Selected Tracks freezes it: no dialog, its sends live, the singer still hears it", [this]
           {
               if (auto* t = freeze641()) mc.selectionManager.selectOnly (t);
               invoke (Cmd::freezeTrack);
           },
           [this] { return freeze641Check (true); }, 2000);

        S ("Freeze 64.1: Unfreeze from the track header's menu (Freeze/Unfreeze)", [this]
           {
               if (auto* t = freeze641()) mc.selectionManager.selectOnly (t);
               if (mc.view != nullptr && mc.view->runCommand) mc.view->runCommand ("Freeze Selected Tracks");     // the header's item runs this
           },
           [this] { return freeze641Check (false); }, 2000);

        S ("Freeze 64.1: Freeze from the mixer strip's menu", [this]
           {
               if (auto* t = freeze641()) mc.selectionManager.selectOnly (t);
               if (mc.view != nullptr && mc.view->runCommand) mc.view->runCommand ("Freeze Selected Tracks");     // the strip's item runs this
           },
           [this] { return freeze641Check (true); }, 2000);

        S ("Freeze 64.1: Edit > Undo takes the Freeze back in one step", [this] { invoke (Cmd::undo); },
           [this] { return freeze641Check (false); }, 2000);

        SP ("Freeze 64.1: Freeze and Unfreeze 200 times, playing between each, headphone mixes running", [this]
            {
                freeze641Toggles = 0;
                for (int i = 0; i < 200; ++i)
                {
                    playLooping();
                    if (auto* t = freeze641()) mc.selectionManager.selectOnly (t);
                    invoke (Cmd::freezeTrack);
                    ++freeze641Toggles;
                    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) break;
                }
            },
            [this]
            {
                if (freeze641Toggles < 200) return "stopped after " + juce::String (freeze641Toggles) + " (a dialog opened)";
                return freeze641Check (false);                     // 200 toggles from unfrozen end unfrozen
            }, 4000, 120000);

        //======================================================================
        // 64.3: the reverb bus freezes with what feeds it; a feeder's fader unfreezes it; a send moved in front of a frozen
        // track's plug-in is frozen again by Tonkori, and one Undo puts it back.
        S ("Freeze 64.3: Track > Freeze Selected Tracks on the reverb bus freezes it with what feeds it: no dialog", [this]
           {
               edit()->getTransport().stop (false, false);
               if (auto* b = freeze642Bus()) mc.selectionManager.selectOnly (b);
               invoke (Cmd::freezeTrack);
           },
           [this]
           {
               auto* b = freeze642Bus();
               if (b == nullptr) return juce::String ("no reverb bus");
               if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return juce::String ("a dialog opened");
               const auto line = mc.statusBar.lastMessage();
               if (freeze641EngineWords (line)) return "the engine's words: " + line;
               if (! tonkori::power::isFrozen (*b)) return "not frozen (" + line + ")";
               return line.contains ("with what feeds it") ? juce::String() : "the status line: " + line;
           }, 2000);

        SP ("Freeze 64.3: moving Robot Bass's fader (it sends post-fader) unfreezes the bus, said in the status line", [this]
            {
                if (auto* t = freeze641()) if (auto* vp = t->getVolumePlugin()) vp->setVolumeDb (-3.0f);
            },
            [this]
            {
                auto* b = freeze642Bus();
                if (b == nullptr) return juce::String ("no reverb bus");
                const auto line = mc.statusBar.lastMessage();
                if (tonkori::power::isFrozen (*b)) return "still frozen (" + line + ")";
                return line.contains ("unfrozen") && line.contains ("Robot Bass") ? juce::String() : "the status line: " + line;
            }, 600, 4000);

        SP ("Freeze 64.3: a send moved in front of a frozen track's plug-in: frozen again by Tonkori, no dialog", [this]
            {
                auto* t = freeze641();
                if (t == nullptr || freeze641Insert == nullptr) return;
                if (auto* vp = t->getVolumePlugin()) vp->setVolumeDb (0.0f);
                mc.selectionManager.selectOnly (t);
                if (! tonkori::power::isFrozen (*t)) invoke (Cmd::freezeTrack);
                auto sends = tonkori::routing::sendsOf (*t);
                if (sends.empty()) return;
                transaction ("move a send in front of the insert");
                t->state.moveChild (t->state.indexOf (sends.front().plugin->state), t->state.indexOf (freeze641Insert->state), &edit()->getUndoManager());
            },
            [this]
            {
                auto* t = freeze641();
                if (t == nullptr || freeze641Insert == nullptr) return juce::String ("no track");
                if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return juce::String ("a dialog opened");
                const auto line = mc.statusBar.lastMessage();
                if (freeze641EngineWords (line)) return "the engine's words: " + line;
                if (! tonkori::power::isFrozen (*t)) return "not frozen (" + line + ")";
                if (freeze641Insert->isFrozen()) return juce::String ("the insert, now after a send, is still frozen");
                return line.contains ("frozen again") ? juce::String() : "the status line: " + line;
            }, 800, 6000);

        SP ("Freeze 64.3: Edit > Undo puts the send back behind the insert, frozen as before", [this] { invoke (Cmd::undo); },
            [this]
            {
                auto* t = freeze641();
                if (t == nullptr || freeze641Insert == nullptr) return juce::String ("no track");
                if (! tonkori::power::isFrozen (*t)) return juce::String ("not frozen");
                if (! freeze641Insert->isFrozen()) return juce::String ("the insert is not frozen");
                const int insertAt = t->pluginList.indexOf (freeze641Insert.get());
                for (auto& s : tonkori::routing::sendsOf (*t))
                    if (t->pluginList.indexOf (s.plugin) < insertAt) return juce::String ("a send is still in front of the insert");
                return juce::String();
            }, 800, 6000);

        S ("Freeze 64.3: the robot's track is unfrozen again", [this] { if (auto* t = freeze641()) tonkori::power::applyFreeze (*t, false); },
           [this] { auto* t = freeze641(); return t != nullptr && ! tonkori::power::isFrozen (*t) ? juce::String() : juce::String ("still frozen"); }, 600);

        S ("Freeze 64.1: the robot's track and buses go", [this]
           {
               edit()->getTransport().stop (false, false);
               transaction ("freeze 64.1 cleanup");
               if (auto* t = freeze641()) edit()->deleteTrack (t);
               for (auto& name : freeze641Buses)
                   for (auto* t : tracks()) if (t->getName() == name) { edit()->deleteTrack (t); break; }
               freeze641Insert = nullptr;
           },
           [this] { return freeze641() == nullptr ? juce::String() : juce::String ("still there"); }, 600);
    }
