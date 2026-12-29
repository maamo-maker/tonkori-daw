// Lane D in the real app (the midi robot runs these last): the Actions list, a macro recorded through the real
// dialogs, Tonkori's scripting made again from its folders as at launch, a script that runs the macro (a track added,
// renamed, the mix bounced and null-tested), a key given in the Actions list and pressed, the Script Console, the
// Extensions menu and its example, and the edit functions that were only in right-click menus.
// Included inside the Robot class.

    juce::String scriptMacroUid;
    juce::CommandID scriptMacroNumber = 0;
    int scriptTracksBefore = 0;
    std::optional<juce::Result> scriptResult;
    juce::String scriptHeldMenu;              // the surface of a right-click menu still held when the session changed
    juce::KeyPress scriptKey { '9', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier | juce::ModifierKeys::ctrlModifier, 0 };

    juce::File scriptExports() { return sessions().getParentDirectory().getChildFile ("Exports"); }

    te::AudioClipBase* longClicks()
    {
        for (auto* t : tracks()) for (auto* c : t->getClips()) if (c->getName() == "Long clicks") return dynamic_cast<te::AudioClipBase*> (c);
        return nullptr;
    }
    te::AudioClipBase* warpClip()
    {
        for (auto* c : clips()) if (c->getName() == "Warp drums") return dynamic_cast<te::AudioClipBase*> (c);
        return nullptr;
    }

    /** The modal AlertWindow up now, if any. */
    static juce::AlertWindow* topAlert()
    {
        auto* mcm = juce::ModalComponentManager::getInstance();
        return mcm->getNumModalComponents() > 0 ? dynamic_cast<juce::AlertWindow*> (mcm->getModalComponent (0)) : nullptr;
    }

    /** Types into the dialog that is about to open, before the robot answers it (it waits 200 ms). */
    void typeIntoNextDialog (const juce::String& field, const juce::String& text)
    {
        juce::Timer::callAfterDelay (60, [field, text]
        {
            if (auto* aw = topAlert())
                if (auto* e = aw->getTextEditor (field)) e->setText (text, false);
        });
    }

    double nullAgainstMix (const juce::File& bounce)
    {
        if (edit() == nullptr || ! bounce.existsAsFile()) return 0.0;
        const auto temp = opt.dir.getChildFile ("script-reference.wav");
        const auto ref = mc.renderRange ({ te::TimePosition(), te::TimePosition() + edit()->getLength() }, temp, 32, te::getAllTracks (*edit()), true);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto readAll = [&fm] (const juce::File& f)
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            juce::AudioBuffer<float> b;
            if (r == nullptr) return b;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return b;
        };
        const auto a = readAll (ref), b = readAll (bounce);
        if (a.getNumSamples() == 0 || a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels()) return 0.0;
        double err = 0, sig = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i)
            {
                const double d = (double) b.getSample (c, i) - a.getSample (c, i);
                err += d * d;
                sig += (double) a.getSample (c, i) * a.getSample (c, i);
            }
        return sig > 0 ? 10.0 * std::log10 ((err + 1e-30) / sig) : 0.0;
    }

    void buildScriptingSteps()
    {
        namespace sc = tonkori::script;
        S ("Scripting: a new session with the stereo tone", [this]
           {
               // A right-click menu the robot still holds keeps the last session's tracks (its actions hold them):
               // they would outlive the session about to close and be freed at quit (run 216 crashed so, exit 139)
               scriptHeldMenu = shown.has_value() ? shown->surface : juce::String();
               mc.props().setValue ("tkNewSessionFrom", "Empty session");
               answer (sessions().getChildFile ("Robot Scripting"));
               invoke (Cmd::newSet);
           },
           [this]
           {
               if (scriptHeldMenu.isNotEmpty()) return "the robot still held the " + scriptHeldMenu + " right-click menu, so its tracks outlived the session";
               return current().getFileName().startsWith ("Robot Scripting") ? juce::String() : juce::String ("no session");
           }, 2000);
        S ("Scripting: the tone on track 1", [this]
           {
               transaction ("scripting tone");
               edit()->ensureNumberOfAudioTracks (1);
               tracks()[0]->setName ("Tone");
               tracks()[0]->insertWaveClip ("Tone", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
           },
           [this] { return ! tracks().isEmpty() && tracks()[0]->getClips().size() == 1 ? juce::String() : juce::String ("no clip"); }, 600);

        S ("Actions list: every menu command has an action ID, no two the same; lane D's IDs all still name their commands", [] {},
           [this]
           {
               juce::StringArray problems;
               std::map<juce::String, juce::String> seen;
               for (auto& a : mc.menuActions())
               {
                   if (a.id.isEmpty() || ! a.id.containsChar ('.')) problems.add (a.name + " has no ID");
                   if (auto it = seen.find (a.id); it != seen.end()) problems.add (a.id + " is both " + it->second + " and " + a.name);
                   seen[a.id] = a.name;
               }
               for (auto& [cmd, id] : frozenActionIds())
                   if (findCommand (cmd) != nullptr && mc.actionIdFor (cmd) != id) problems.add (id + " moved");
               if (mc.actionIdFor (Cmd::exportAudio) != "file.exportMix" || mc.actionIdFor (Cmd::insertAudioTrack) != "track.insertAudioTrack") problems.add ("the IDs of Export Mix or Insert Audio Track changed");
               log ("    " + juce::String ((int) seen.size()) + " menu commands, each with an action ID");
               return problems.joinIntoString ("; ");
           }, 100);

        // a macro recorded through the real dialogs
        S ("Actions > Record Macro: the recorder is on", [this] { invoke (Cmd::recordMacro); },
           [this] { return mc.scripting != nullptr && mc.scripting->recorder.isRecording() && mc.scripting->recorder.size() == 0 ? juce::String() : juce::String ("not recording"); }, 300);
        S ("Recording: Insert Audio Track (a step)", [this] { scriptTracksBefore = tracks().size(); invoke (Cmd::insertAudioTrack); },
           [this]
           {
               const auto& r = mc.scripting->recorder.recorded();
               return tracks().size() == scriptTracksBefore + 1 && r.size() == 1 && r[0].action == "track.insertAudioTrack" ? juce::String()
                    : "tracks " + juce::String (tracks().size()) + ", steps " + juce::String ((int) r.size());
           }, 400);
        S ("Recording: Rename, its dialog answered Robot Lead (a step with that name)", [this]
           {
               typeIntoNextDialog ("name", "Robot Lead");
               invoke (Cmd::rename);
           },
           [this]
           {
               const auto& r = mc.scripting->recorder.recorded();
               return tracks().getLast()->getName() == "Robot Lead" && r.size() == 2 && r[1].action == "edit.rename" && r[1].values["name"].toString() == "Robot Lead"
                    ? juce::String() : "the track is " + tracks().getLast()->getName() + ", " + juce::String ((int) r.size()) + " steps";
           }, 900);
        SP ("Recording: Export Mix, its dialogs answered (WAV 24-bit, robot bounce in Exports): a step with those values", [this]
           {
               namespace cd = tonkori::codec;
               if (mc.view != nullptr) mc.view->timeSelection.reset();
               scriptExports().getChildFile ("robot bounce.wav").deleteFile();
               scriptExports().getChildFile ("robot bounce 2.wav").deleteFile();
               scriptExports().getChildFile ("robot bounce 3.wav").deleteFile();
               answer (scriptExports().getChildFile ("robot bounce.wav"));
               const auto wav = cd::formatFor (cd::Kind::wav).name;
               juce::Timer::callAfterDelay (60, [wav]
               {
                   if (auto* aw = topAlert())
                   {
                       if (auto* f = aw->getComboBoxComponent ("format")) f->setText (wav, juce::sendNotificationSync);
                       if (auto* q = aw->getComboBoxComponent ("quality"))
                           for (int i = 0; i < q->getNumItems(); ++i) if (q->getItemText (i).contains ("24")) { q->setSelectedItemIndex (i, juce::sendNotificationSync); break; }
                       if (auto* rate = aw->getComboBoxComponent ("rate")) rate->setSelectedItemIndex (0, juce::sendNotificationSync);
                   }
               });
               invoke (Cmd::exportAudio);
           },
           [this]
           {
               const auto& r = mc.scripting->recorder.recorded();
               if (! scriptExports().getChildFile ("robot bounce.wav").existsAsFile()) return juce::String ("no bounce yet");
               return r.size() == 3 && r[2].action == "file.exportMix" && r[2].values["name"].toString() == "robot bounce" && r[2].values["format"].toString() == "wav"
                      && (int) r[2].values["bits"] == 24 && r[2].values["range"].toString() == "session"
                    ? juce::String() : juce::String ((int) r.size()) + " steps; the last: " + (r.empty() ? juce::String() : r.back().action + " " + juce::JSON::toString (r.back().values, true));
           }, 2000, 20000);
        SP ("Actions > Stop Recording Macro, named Robot Bounce Macro in its dialog: a macro of three steps, kept as a file", [this]
           {
               typeIntoNextDialog ("name", "Robot Bounce Macro");
               invoke (Cmd::recordMacro);
           },
           [this]
           {
               auto* m = mc.scripting->macros.findByName ("Robot Bounce Macro");
               if (m == nullptr) return juce::String ("no macro called Robot Bounce Macro");
               scriptMacroUid = m->uid;
               scriptMacroNumber = mc.actionNumbers->numberFor (m->actionId());
               return m->steps.size() == 3 && m->file.existsAsFile() && ! mc.scripting->recorder.isRecording() && sc::CommandNumbers::isDynamic (scriptMacroNumber)
                    ? juce::String() : juce::String ((int) m->steps.size()) + " steps";
           }, 900, 3000);

        // as at launch: the stores read again from their folders, the commands registered again
        S ("Tonkori's scripting made again from its folders (as at a launch): the macro is there, with the same command number", [this]
           {
               mc.actionsWindow = nullptr;
               mc.scriptConsoleWindow = nullptr;
               mc.scripting = nullptr;
               mc.actionNumbers = nullptr;
               mc.setUpScripting();
               mc.scriptingActionsChanged();
           },
           [this]
           {
               auto* m = mc.scripting->macros.findByUid (scriptMacroUid);
               const auto again = m != nullptr ? mc.actionNumbers->numberFor (m->actionId()) : 0;
               return m != nullptr && m->name == "Robot Bounce Macro" && m->steps.size() == 3 && again == scriptMacroNumber
                      && mc.commandManager.getCommandForID (scriptMacroNumber) != nullptr
                    ? juce::String() : "number " + juce::String ((int) again) + " (was " + juce::String ((int) scriptMacroNumber) + ")";
           }, 1500);

        // a script runs the macro
        SP ("A script runs the macro: a track added at the end and named Robot Lead, and the mix bounced (robot bounce 2.wav), which nulls against the mix rendered on its own",
           [this]
           {
               scriptTracksBefore = tracks().size();
               scriptResult.reset();
               mc.scripting->runCode ("tonkori.runMacro (\"Robot Bounce Macro\");\ntonkori.log (\"robot: tracks now \" + tonkori.session ().tracks.length);", "Robot script",
                                      [this] (const juce::Result& r) { scriptResult = r; });
           },
           [this]
           {
               if (! scriptResult) return juce::String ("the script has not finished");
               if (scriptResult->failed()) return "the script failed: " + scriptResult->getErrorMessage();
               const auto bounce = scriptExports().getChildFile ("robot bounce 2.wav");
               if (tracks().size() != scriptTracksBefore + 1 || tracks().getLast()->getName() != "Robot Lead") return "tracks " + juce::String (tracks().size()) + ", last " + tracks().getLast()->getName();
               if (! bounce.existsAsFile()) return juce::String ("no robot bounce 2.wav");
               const double db = nullAgainstMix (bounce);
               log ("    the bounce against the mix: " + juce::String (db, 1) + " dB");
               return db < -100.0 ? juce::String() : "the bounce does not null against the mix (" + juce::String (db, 1) + " dB)";
           }, 2000, 30000);

        // a key for the macro, in the Actions list
        S ("Window > Actions List: filtered to Robot Bounce, the macro is listed; Key... gives it Ctrl-Opt-Cmd-9", [this]
           {
               invoke (Cmd::actionsList);
               auto* p = mc.actionsWindow != nullptr ? dynamic_cast<tonkori::ui::actionsui::Panel*> (mc.actionsWindow->getContentComponent()) : nullptr;
               if (p == nullptr) return;
               p->setFilter ("Robot Bounce");
               if (p->choose (sc::macroActionId (scriptMacroUid))) p->assignKeyForTest (scriptKey);
           },
           [this]
           {
               auto* p = mc.actionsWindow != nullptr ? dynamic_cast<tonkori::ui::actionsui::Panel*> (mc.actionsWindow->getContentComponent()) : nullptr;
               if (p == nullptr) return juce::String ("no Actions window");
               const auto keys = mc.commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (scriptMacroNumber);
               return p->rowsShown() >= 1 && keys.contains (scriptKey) && p->keysShownFor (sc::macroActionId (scriptMacroUid)).isNotEmpty()
                    ? juce::String() : "rows " + juce::String (p->rowsShown()) + ", keys " + juce::String (keys.size());
           }, 800);
        S ("Settings > Shortcuts lists the macro under Actions, the menu it is in (its key can be changed there too)", [] {},
           [this] { return mc.commandManager.getCommandsInCategory ("Actions").contains (scriptMacroNumber) ? juce::String() : juce::String ("not in the Actions category"); }, 100);
        SP ("The key pressed runs the macro: another track named Robot Lead, and robot bounce 3.wav", [this]
           {
               if (mc.actionsWindow != nullptr) mc.actionsWindow->setVisible (false);
               scriptTracksBefore = tracks().size();
               mc.commandManager.getKeyMappings()->keyPressed (scriptKey, &mc);
           },
           [this]
           {
               if (mc.scripting->isBusy()) return juce::String ("still running");
               return tracks().size() == scriptTracksBefore + 1 && tracks().getLast()->getName() == "Robot Lead" && scriptExports().getChildFile ("robot bounce 3.wav").existsAsFile()
                    ? juce::String() : "tracks " + juce::String (tracks().size() - scriptTracksBefore) + " more";
           }, 1500, 30000);

        // the console
        SP ("Actions > Script Console: a script typed in and run writes to the console", [this]
           {
               invoke (Cmd::scriptConsole);
               if (auto* c = mc.scriptConsoleWindow != nullptr ? dynamic_cast<tonkori::ui::ScriptConsole*> (mc.scriptConsoleWindow->getContentComponent()) : nullptr)
               {
                   c->setText ("tonkori.log (\"robot console: \" + tonkori.session ().tracks.length + \" tracks\");");
                   c->run();
               }
           },
           [this]
           {
               auto* c = mc.scriptConsoleWindow != nullptr ? dynamic_cast<tonkori::ui::ScriptConsole*> (mc.scriptConsoleWindow->getContentComponent()) : nullptr;
               if (c == nullptr) return juce::String ("no console");
               const bool ok = c->outputText().contains ("robot console: " + juce::String (tracks().size()) + " tracks");
               if (ok) mc.scriptConsoleWindow->setVisible (false);
               return ok ? juce::String() : juce::String ("the console does not show the line");
           }, 800, 10000);

        // the Extensions menu and its example
        SP ("Extensions menu: Session Tools (inside the app) with its four actions, loaded", [] {},
           [this]
           {
               const auto names = mc.getMenuBarNames();
               const int at = names.indexOf ("Extensions");
               if (at < 0) return juce::String ("no Extensions menu");
               auto menu = mc.getMenuForIndex (at, "Extensions");
               int actions = 0;
               bool found = false, loaded = false;
               for (juce::PopupMenu::MenuItemIterator it (menu, false); it.next();)
                   if (it.getItem().subMenu != nullptr && it.getItem().text.startsWith ("Session Tools"))
                   {
                       found = true;
                       loaded = ! it.getItem().text.contains ("not loaded");
                       for (juce::PopupMenu::MenuItemIterator sub (*it.getItem().subMenu, false); sub.next();)
                           if (sc::CommandNumbers::isDynamic (sub.getItem().itemID)) ++actions;
                   }
               return found && loaded && actions == 4 ? juce::String() : "found " + juce::String ((int) found) + ", loaded " + juce::String ((int) loaded) + ", " + juce::String (actions) + " actions";
           }, 300, 15000);
        SP ("Extensions > Session Tools > Number the Selected Tracks: the first two tracks become 01 Tone and 02 Robot Lead", [this]
           {
               mc.selectionManager.selectOnly (tracks()[0]);
               mc.selectionManager.addToSelection (tracks()[1]);
               for (auto& a : mc.scripting->dynamicActions())
                   if (a.id == "ext.studio.tonkori.session-tools.numberTracks") invoke (a.command);
           },
           [this]
           {
               if (mc.scripting->isBusy()) return juce::String ("still running");
               return tracks()[0]->getName() == "01 Tone" && tracks()[1]->getName() == "02 Robot Lead" ? juce::String()
                    : tracks()[0]->getName() + ", " + tracks()[1]->getName();
           }, 800, 10000);

        // the edit functions that were only in right-click menus
        S ("Clip > Mute / Unmute Clips: the selected clip is muted, then unmuted", [this]
           {
               if (auto* c = tracks()[0]->getClips().getFirst()) mc.selectionManager.selectOnly (c);
               invoke (Cmd::clipMuteToggle);
           },
           [this]
           {
               auto* c = tracks()[0]->getClips().getFirst();
               if (c == nullptr || ! c->isMuted()) return juce::String ("not muted");
               invoke (Cmd::clipMuteToggle);
               return c->isMuted() ? juce::String ("not unmuted") : juce::String();
           }, 400);
        S ("Track > Safe > Solo Safe: the selected track becomes solo safe, then not", [this]
           {
               mc.selectionManager.selectOnly (tracks()[1]);
               invoke (Cmd::soloSafeToggle);
           },
           [this]
           {
               if (! tonkori::safe::soloSafe (*tracks()[1])) return juce::String ("not solo safe");
               invoke (Cmd::soloSafeToggle);
               return tonkori::safe::soloSafe (*tracks()[1]) ? juce::String ("still solo safe") : juce::String();
           }, 400);
        SP ("Clip > Tempo and Warp > Warp Markers on the Attacks: markers on a drum loop's hits (the warp rendered)", [this]
           {
               transaction ("drums for warp");
               if (tracks().size() < 3) edit()->ensureNumberOfAudioTracks (3);
               auto clip = tracks()[2]->insertWaveClip ("Warp drums", drums, { { te::TimePosition::fromSeconds (5.0), te::TimePosition::fromSeconds (9.0) }, {} }, false);
               if (clip != nullptr) mc.selectionManager.selectOnly (clip.get());
               invoke (Cmd::warpOnAttacks);
           },
           [this]
           {
               auto* a = warpClip();
               if (a == nullptr) return juce::String ("no clip");
               if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return juce::String ("the warp is still rendering");
               const auto n = (int) tonkori::tempo::markers (*a).size();
               return n >= 4 ? juce::String() : "markers " + juce::String (n);
           }, 1500, 20000);
        S ("Clip > Tempo and Warp > Clear Warp: its markers go", [this]
           {
               if (auto* a = warpClip()) mc.selectionManager.selectOnly (a);
               invoke (Cmd::clearWarp);
           },
           [this]
           {
               auto* a = warpClip();
               return a != nullptr && tonkori::tempo::markers (*a).empty() ? juce::String() : juce::String ("the markers are still there");
           }, 800);

        // the same on ten minutes: behind a progress window, whose Cancel leaves the clip as it was
        SP ("Clip > Tempo and Warp > Warp Markers on the Attacks on ten minutes: a progress window, and Cancel leaves no marker", [this]
           {
               transaction ("a long clip for warp");
               const auto wav = out.getChildFile ("Long clicks.wav");
               {
                   tonkori::FloatWav w (wav, 48000.0, 1);
                   juce::AudioBuffer<float> b (1, 48000);
                   b.clear();
                   for (int i = 0; i < 900; ++i) b.setSample (0, 1500 + i, 0.7f * (float) std::sin (i * 0.25) * std::exp (-i / 150.0f));
                   for (int k = 0; k < 600; ++k) w.write (b.getArrayOfReadPointers(), 48000);
                   w.close();
               }
               auto clip = tracks()[2]->insertWaveClip ("Long clicks", wav, { { te::TimePosition::fromSeconds (2000.0), te::TimePosition::fromSeconds (2600.0) }, {} }, false);
               if (clip != nullptr) mc.selectionManager.selectOnly (clip.get());
               progressCancels = 0;
               cancelProgress = true;
               invoke (Cmd::warpOnAttacks);
               cancelProgress = false;
           },
           [this]
           {
               auto* a = longClicks();
               if (a == nullptr) return juce::String ("no clip");
               if (progressCancels == 0) return juce::String ("no progress window was cancelled");
               const auto n = (int) tonkori::tempo::markers (*a).size();
               return n == 0 ? juce::String() : "markers " + juce::String (n);
           }, 1000, 20000);
        SP ("Clip > Tempo and Warp > Quantise to the Grid on ten minutes, cancelled: the markers go back, the clip plays its file, and no file is left", [this]
           {
               auto* a = longClicks();
               if (a == nullptr) return;
               for (const double t : { 1.03, 2.03, 60.03, 599.0 }) tonkori::tempo::addMarker (*a, t, &a->edit.getUndoManager());
               mc.selectionManager.selectOnly (a);
               progressCancels = 0;
               cancelProgress = true;
               invoke (Cmd::quantiseWarpGrid);
           },
           [this]
           {
               auto* a = longClicks();
               if (a == nullptr) return juce::String ("no clip");
               if (progressCancels == 0 || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return juce::String ("no progress window was cancelled");
               cancelProgress = false;
               const auto m = tonkori::tempo::markers (*a);
               for (auto& x : m) if (std::abs (x.source - x.target) > 1.0e-6) return "a marker stayed moved, at " + juce::String (x.source, 2) + " s";
               if (m.size() != 4) return "markers " + juce::String ((int) m.size());
               if (a->getOriginalFile().getFileName() != "Long clicks.wav") return "the clip plays " + a->getOriginalFile().getFileName();
               const auto left = tonkori::tempo::planWarp (*a).dest.getParentDirectory().findChildFiles (juce::File::findFiles, false, "Long clicks*");
               return left.isEmpty() ? juce::String() : "left behind: " + left.getFirst().getFileName();
           }, 1500, 20000);
        SP ("Tab to Transient on ten minutes: the attacks are found behind a progress window, and the cursor goes to the next one", [this]
           {
               auto* a = longClicks();
               if (a == nullptr) return;
               mc.selectionManager.selectOnly (a);
               mc.setInsertMarker (te::TimePosition::fromSeconds (2010.5));
               invoke (Cmd::nextTransient);
           },
           [this]
           {
               const double at = mc.insertMarker().inSeconds();
               if (std::abs (at - 2011.03) > 0.03) return "the cursor is at " + juce::String (at, 3) + ", the next attack at 2011.03";
               if (auto* a = longClicks()) a->removeFromParent();
               return juce::String();
           }, 1000, 30000);
    }
