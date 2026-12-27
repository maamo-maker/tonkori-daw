// Lane D: the Actions list, macros, scripts and extensions, on MainComponent's side (script/Scripting.h has the rest).
// Included at the end of MainComponent.cpp.

namespace
{
    /** The values a menu command takes in a macro or a script instead of its dialog. */
    juce::StringArray valuesTakenBy (juce::CommandID c)
    {
        switch (c)
        {
            case Cmd::rename:            return { "name" };
            case Cmd::exportAudio:       return { "name", "format", "bits", "range" };
            case Cmd::insertAudioTrack:
            case Cmd::insertMidiTrack:   return { "name" };
            case Cmd::trackComment:      return { "comment" };
            default:                     return {};
        }
    }

    /** The extensions inside the app: the example, Session Tools (resources/extensions). */
    std::vector<tonkori::script::Bundle> builtInExtensions()
    {
        return { tonkori::script::bundleFromText (juce::String::fromUTF8 (TonkoriExtensions::extension_json, TonkoriExtensions::extension_jsonSize),
                                                  juce::String::fromUTF8 (TonkoriExtensions::main_js, TonkoriExtensions::main_jsSize)) };
    }
}

void MainComponent::setUpScripting()
{
    namespace sc = tonkori::script;
    actionNumbers = std::make_unique<sc::CommandNumbers> (&props());
    sc::Host h;
    h.commands = [this] { return menuActions(); };
    h.runCommand = [this] (const sc::ActionInfo& a, const juce::var& values, juce::String& error) { return runCommandForScript (a, values, error); };
    h.tools = [this] { return assistantTools(); };
    h.selection = [this] { return scriptSelection(); };
    h.select = [this] (const juce::var& what, juce::String& error) { return scriptSelect (what, error); };
    h.message = [this] (const juce::String& m) { statusBar.flashMessage (m); };
    h.ask = [this] (const juce::String& title, const juce::var& fields) { return askForValues (title, fields); };
    h.dialogOpen = [] { return juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0; };
    h.numberFor = [this] (const juce::String& id) { return actionNumbers != nullptr ? actionNumbers->numberFor (id) : 0; };
    h.actionsChanged = [this] { scriptingActionsChanged(); };
    scripting = std::make_unique<sc::Scripting> (std::move (h), sc::dataFolder(), builtInExtensions());
    // the recorder's own command and its windows are never steps
    scripting->recorder.ignored = { "actions.recordMacro", "actions.actionsList", "actions.scriptConsole" };
}

std::vector<tonkori::script::ActionInfo> MainComponent::menuActions()
{
    std::vector<tonkori::script::ActionInfo> out;
    const auto& frozen = frozenActionIds();
    for (auto& d : commandTable())
    {
        tonkori::script::ActionInfo a;
        const auto it = frozen.find (d.id);
        a.id = it != frozen.end() ? it->second : tonkori::script::makeId (d.category, d.name);
        a.name = d.name;
        a.category = d.category;
        a.kind = tonkori::script::Kind::command;
        a.command = d.id;
        a.values = valuesTakenBy (d.id);
        out.push_back (a);
    }
    return out;
}

juce::String MainComponent::actionIdFor (juce::CommandID id)
{
    if (tonkori::script::CommandNumbers::isDynamic (id)) return scripting != nullptr ? scripting->actionForNumber (id) : juce::String();
    const auto& frozen = frozenActionIds();
    if (const auto it = frozen.find (id); it != frozen.end()) return it->second;
    if (auto* d = findCommand (id)) return tonkori::script::makeId (d->category, d->name);
    return {};
}

bool MainComponent::fillDynamicCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    if (scripting == nullptr) return false;
    for (auto& a : scripting->dynamicActions())
        if (a.command == id)
        {
            // (filed under the menu it is in, as every command is: the Keys window and the Shortcut Booklet go by it)
            info.setInfo (a.name, a.description.isNotEmpty() ? a.description : a.name, a.kind == tonkori::script::Kind::macro || a.kind == tonkori::script::Kind::script ? "Actions" : "Extensions", 0);
            info.setActive (a.available);
            return true;
        }
    return false;
}

bool MainComponent::performDynamic (juce::CommandID id)
{
    if (scripting == nullptr) return false;
    const auto action = scripting->actionForNumber (id);
    if (action.isEmpty()) return false;
    scripting->noteRunByHand (action);          // a macro run from its menu or its key is one step of the macro being recorded
    scripting->run (action);
    return true;
}

void MainComponent::scriptingActionsChanged()
{
    if (scripting == nullptr) return;
    // the dynamic commands as they are now: new ones registered (no key yet), changed ones updated, gone ones removed
    std::set<juce::CommandID> live;
    for (auto& a : scripting->dynamicActions())
    {
        if (a.command == 0) continue;
        juce::ApplicationCommandInfo info (a.command);
        fillDynamicCommandInfo (a.command, info);
        if (auto* old = commandManager.getCommandForID (a.command); old != nullptr && (old->shortName != info.shortName || old->categoryName != info.categoryName))
        {
            // renamed: its key is kept across the re-registration
            const auto keys = commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (a.command);
            commandManager.removeCommand (a.command);
            commandManager.registerCommand (info);
            for (auto& k : keys) commandManager.getKeyMappings()->addKeyPress (a.command, k);
        }
        else commandManager.registerCommand (info);
        live.insert (a.command);
    }
    juce::Array<juce::CommandID> gone;
    for (int i = 0; i < commandManager.getNumCommands(); ++i)
        if (auto* c = commandManager.getCommandForIndex (i); c != nullptr && tonkori::script::CommandNumbers::isDynamic (c->commandID) && live.count (c->commandID) == 0)
            gone.add (c->commandID);
    for (auto id : gone) commandManager.removeCommand (id);
    saveKeyMappings();
    commandManager.commandStatusChanged();
    menuItemsChanged();
}

bool MainComponent::runCommandForScript (const tonkori::script::ActionInfo& a, const juce::var& values, juce::String& error)
{
    if (edit == nullptr || view == nullptr) { error = "No session is open."; return false; }
    const auto cmd = a.command;
    const bool given = values.isObject() && values.getDynamicObject() != nullptr && values.getDynamicObject()->getProperties().size() > 0;
    if (given)
    {
        // the values its dialog would ask for: the command runs without the dialog, in one undo step
        switch (cmd)
        {
            case Cmd::rename:
            {
                const auto name = values["name"].toString().trim();
                if (name.isEmpty()) { error = "Rename needs a name"; return false; }
                if (getSelectedClips().isEmpty() && getSelectedTracks().isEmpty()) { error = "nothing is selected to rename"; return false; }
                edit->getUndoManager().beginNewTransaction ("Rename");
                renameSelectionTo (name);
                return true;
            }
            case Cmd::exportAudio:
                exportMixForScript (values, error);
                return error.isEmpty();
            case Cmd::insertAudioTrack: case Cmd::insertMidiTrack:
            {
                edit->getUndoManager().beginNewTransaction (cmd == Cmd::insertMidiTrack ? "Insert MIDI Track" : "Insert Audio Track");
                insertTrack (cmd == Cmd::insertMidiTrack);
                if (const auto name = values["name"].toString().trim(); name.isNotEmpty())
                    if (auto* t = te::getAudioTracks (*edit).getLast()) t->setName (name);
                if (view != nullptr) view->changed();
                return true;
            }
            case Cmd::trackComment:
            {
                auto tracks = getSelectedTracks();
                if (tracks.isEmpty()) { error = "no track is selected"; return false; }
                edit->getUndoManager().beginNewTransaction ("Track comment");
                for (auto* t : tracks) tonkori::trackops::setComment (*t, values["comment"].toString(), &edit->getUndoManager());
                if (view != nullptr) view->changed();
                return true;
            }
            default: break;          // a command that takes no values runs as it is
        }
    }
    juce::ApplicationCommandInfo info (cmd);
    if (commandManager.getTargetForCommand (cmd, info) == nullptr) { error = "it is not a command here"; return false; }
    if ((info.flags & juce::ApplicationCommandInfo::isDisabled) != 0) { error = "it cannot run now (it is greyed out in its menu)"; return false; }
    juce::ApplicationCommandTarget::InvocationInfo inv (cmd);
    inv.invocationMethod = juce::ApplicationCommandTarget::InvocationInfo::direct;
    if (! commandManager.invoke (inv, false)) { error = "it did not run"; return false; }
    return true;
}

void MainComponent::renameSelectionTo (const juce::String& name)
{
    if (auto clips = getSelectedClips(); ! clips.isEmpty()) { clips.getFirst()->setName (name); return; }
    if (auto tracks = getSelectedTracks(); ! tracks.isEmpty()) tracks.getFirst()->setName (name);
    if (view != nullptr) view->changed();
}

void MainComponent::exportMixForScript (const juce::var& v, juce::String& error)
{
    namespace cd = tonkori::codec;
    const auto wanted = v.getProperty ("format", "wav").toString().trim().toLowerCase();
    std::optional<cd::Kind> kind;
    for (auto& f : cd::formats())
        if (cd::available (f.kind) && exportFormatKey (f.kind) == wanted) { kind = f.kind; break; }
    for (auto& f : cd::formats())                      // or as its extension or its name says (aif, "WAV (BWF)"...)
        if (! kind && cd::available (f.kind) && (f.extension.equalsIgnoreCase (wanted) || f.name.equalsIgnoreCase (wanted))) kind = f.kind;
    if (! kind) { error = "Export Mix cannot write the format " + wanted; return; }
    const int bits = (int) v.getProperty ("bits", 24);
    const auto rangeName = v.getProperty ("range", "session").toString().trim().toLowerCase();
    te::TimeRange range (te::TimePosition(), te::TimePosition() + edit->getLength());
    if (rangeName == "loop") range = edit->getTransport().getLoopRange();
    else if (rangeName == "selection" && view != nullptr && view->timeSelection) range = *view->timeSelection;
    exportMixNow (range, v["name"].toString(), *kind, bits > 0 ? bits : 24, error);
}

juce::var MainComponent::scriptSelection()
{
    juce::Array<juce::var> tracks, clips;
    if (edit != nullptr)
    {
        const auto audio = te::getAudioTracks (*edit);
        for (auto* t : getSelectedTracks())
            if (auto* at = dynamic_cast<te::AudioTrack*> (t))
                if (const int n = audio.indexOf (at); n >= 0) tracks.add (n + 1);
        for (auto* c : getSelectedClips())
            if (auto* at = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                if (const int n = audio.indexOf (at); n >= 0)
                    clips.add (tonkori::ai::object ({ { "track", n + 1 }, { "clip", tonkori::ai::daw::clipsInOrder (*at).indexOf (c) + 1 } }));
    }
    return tonkori::ai::object ({ { "tracks", juce::var (tracks) }, { "clips", juce::var (clips) } });
}

bool MainComponent::scriptSelect (const juce::var& what, juce::String& error)
{
    if (edit == nullptr) { error = "No session is open."; return false; }
    te::SelectableList l;
    const auto audio = te::getAudioTracks (*edit);
    if (auto* a = what["tracks"].getArray())
        for (auto& n : *a)
        {
            auto* t = audio[(int) n - 1];
            if (t == nullptr) { error = "There is no track " + n.toString(); return false; }
            l.add (t);
        }
    if (auto* a = what["clips"].getArray())
        for (auto& c : *a)
        {
            juce::String e;
            auto* clip = tonkori::ai::daw::clipAt (*edit, (int) c["track"], (int) c["clip"], e);
            if (clip == nullptr) { error = e; return false; }
            l.add (clip);
        }
    if (l.isEmpty()) selectionManager.deselectAll();
    else selectionManager.select (l);
    if (view != nullptr) view->changed();
    return true;
}

juce::var MainComponent::askForValues (const juce::String& title, const juce::var& fields)
{
    juce::AlertWindow aw (title, {}, juce::MessageBoxIconType::NoIcon, this);
    juce::StringArray names;
    if (auto* a = fields.getArray())
        for (auto& f : *a)
        {
            const auto n = f["name"].toString().trim();
            if (n.isEmpty() || names.contains (n)) continue;
            names.add (n);
            const auto label = f.getProperty ("label", n).toString();
            if (auto* choices = f["choices"].getArray())
            {
                juce::StringArray items;
                for (auto& c : *choices) items.add (c.toString());
                aw.addComboBox (n, items, label);
                aw.getComboBoxComponent (n)->setText (f.getProperty ("value", items[0]).toString(), juce::dontSendNotification);
            }
            else aw.addTextEditor (n, f.getProperty ("value", juce::String()).toString(), label);
        }
    aw.addButton ("OK", 1, KP (KP::returnKey));
    aw.addButton ("Cancel", 0, KP (KP::escapeKey));
    if (! names.isEmpty()) tonkori::ui::focusField (aw, names[0]);
    if (aw.runModalLoop() == 0) return {};                       // Cancel: the script gets null
    auto* o = new juce::DynamicObject();
    for (auto& n : names) o->setProperty (n, aw.getComboBoxComponent (n) != nullptr ? aw.getComboBoxComponent (n)->getText() : aw.getTextEditorContents (n));
    return juce::var (o);
}

void MainComponent::toggleMacroRecording()
{
    if (scripting == nullptr) return;
    auto& rec = scripting->recorder;
    if (! rec.isRecording())
    {
        rec.start();
        statusBar.flashMessage ("Recording a macro: every action you run is a step, with what you type into its dialog. Actions > Stop Recording Macro keeps it.");
        commandManager.commandStatusChanged();
        menuItemsChanged();
        return;
    }
    auto steps = rec.stop();
    commandManager.commandStatusChanged();
    menuItemsChanged();
    if (steps.empty()) { statusBar.flashMessage ("Macro recording stopped: nothing was recorded"); return; }
    const int count = (int) steps.size();
    auto* aw = new juce::AlertWindow ("Keep the macro", juce::String (count) + (count == 1 ? " step was recorded." : " steps were recorded.")
                                      + " It will be in Actions > Macros and Window > Actions List, where it can have a key and be edited.",
                                      juce::MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", scripting->macros.uniqueName ("Macro"), "Name");
    aw->addButton ("Keep", 1, KP (KP::returnKey));
    aw->addButton ("Discard", 0, KP (KP::escapeKey));
    tonkori::ui::focusField (*aw, "name");
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, steps] (int r)
    {
        if (r == 0 || scripting == nullptr) { statusBar.flashMessage ("The recorded macro was discarded"); return; }
        tonkori::script::Macro m;
        m.name = scripting->macros.uniqueName (aw->getTextEditorContents ("name").trim());
        m.steps = steps;
        juce::String error;
        if (! scripting->saveMacro (m, error)) { statusBar.flashMessage (error); return; }
        statusBar.flashMessage ("Kept the macro " + m.name + " (" + juce::String ((int) m.steps.size()) + " steps): Actions > Macros runs it; Window > Actions List gives it a key");
    }), true);
}

void MainComponent::showActionsWindow()
{
    if (scripting == nullptr) return;
    if (hideIfShowing (actionsWindow.get())) return;
    if (actionsWindow == nullptr)
    {
        tonkori::ui::actionsui::Panel::Host h;
        h.keysText = [this] (juce::CommandID id)
        {
            juce::StringArray k;
            for (auto& kp : commandManager.getKeyMappings()->getKeyPressesAssignedToCommand (id)) k.add (kp.getTextDescriptionWithIcons());
            return k.joinIntoString (", ");
        };
        h.ownerOf = [this] (const juce::KeyPress& k)
        {
            const auto id = commandManager.getKeyMappings()->findCommandForKeyPress (k);
            return id != 0 ? commandManager.getNameOfCommand (id) : juce::String();
        };
        h.assignKey = [this] (juce::CommandID id, const juce::KeyPress& k)
        {
            auto* km = commandManager.getKeyMappings();
            km->removeKeyPress (k);               // one key, one action
            km->addKeyPress (id, k);
            saveKeyMappings();
            statusBar.flashMessage (k.getTextDescriptionWithIcons() + " is now " + commandManager.getNameOfCommand (id));
        };
        h.clearKeys = [this] (juce::CommandID id) { commandManager.getKeyMappings()->clearAllKeyPresses (id); saveKeyMappings(); };
        h.run = [this] (const tonkori::script::ActionInfo& a, const juce::var& values)
        {
            if (a.kind == tonkori::script::Kind::command)
            {
                juce::ApplicationCommandTarget::InvocationInfo inv (a.command);
                inv.invocationMethod = juce::ApplicationCommandTarget::InvocationInfo::fromMenu;
                commandManager.invoke (inv, true);
                return;
            }
            scripting->noteRunByHand (a.id);
            if (values.isObject()) scripting->noteValues (a.id, values);
            scripting->run (a.id, values);
        };
        h.toggleRecording = [this] { toggleMacroRecording(); };
        h.openScript = [this] (const juce::String& n) { showScriptConsole (n.isEmpty() ? juce::String ("\n") : n); };
        h.message = [this] (const juce::String& m) { statusBar.flashMessage (m); };
        actionsWindow = std::make_unique<ToolWindow> ("Actions", new tonkori::ui::actionsui::Panel (*scripting, h), true, commandManager.getKeyMappings());
    }
    scripting->reloadFromDisk();               // a macro or script put in its folder by hand is there now
    actionsWindow->setVisible (true);
    actionsWindow->toFront (true);
}

void MainComponent::showScriptConsole (const juce::String& scriptName)
{
    if (scripting == nullptr) return;
    // no shortcut keys in this window: what is typed into the script stays in the script
    if (scriptConsoleWindow == nullptr)
        scriptConsoleWindow = std::make_unique<ToolWindow> ("Script Console", new tonkori::ui::ScriptConsole (*scripting, [this] (const juce::String& m) { statusBar.flashMessage (m); }), true);
    else if (scriptName.isEmpty() && hideIfShowing (scriptConsoleWindow.get())) return;
    if (auto* c = dynamic_cast<tonkori::ui::ScriptConsole*> (scriptConsoleWindow->getContentComponent()); c != nullptr && scriptName.isNotEmpty())
        c->open (scriptName.trim());           // "\n" (New Script): a new one
    scriptConsoleWindow->setVisible (true);
    scriptConsoleWindow->toFront (true);
}

juce::PopupMenu MainComponent::actionsMenu()
{
    juce::PopupMenu m;
    addMenuCommand (m, Cmd::actionsList);
    addMenuCommand (m, Cmd::recordMacro);
    m.addSeparator();
    juce::PopupMenu macros, scripts;
    if (scripting != nullptr)
        for (auto& a : scripting->dynamicActions())
        {
            if (a.kind == tonkori::script::Kind::macro && a.command != 0) addMenuCommand (macros, a.command);
            if (a.kind == tonkori::script::Kind::script && a.command != 0) addMenuCommand (scripts, a.command);
        }
    if (macros.getNumItems() == 0) macros.addItem ("None yet: Record Macro makes one", false, false, nullptr);
    if (scripts.getNumItems() == 0) scripts.addItem ("None yet: the Script Console saves them", false, false, nullptr);
    m.addSubMenu ("Macros", macros);
    m.addSubMenu ("Scripts", scripts);
    m.addSeparator();
    addMenuCommand (m, Cmd::scriptConsole);
    addMenuCommand (m, Cmd::scriptsFolder);
    return m;
}

juce::PopupMenu MainComponent::extensionsMenu()
{
    juce::PopupMenu m;
    if (scripting != nullptr)
    {
        const auto actions = scripting->dynamicActions();
        for (auto& e : scripting->extensions())
        {
            juce::PopupMenu sub;
            for (auto& act : e.manifest.actions)
                for (auto& a : actions)
                    if (a.id == tonkori::script::extensionActionId (e.manifest.id, act.id) && a.command != 0) addMenuCommand (sub, a.command);
            if (! e.ok) sub.addItem (e.status, false, false, nullptr);
            sub.addSeparator();
            sub.addItem (e.manifest.name + " " + e.manifest.version + (e.manifest.author.isNotEmpty() ? ", by " + e.manifest.author : juce::String())
                         + (e.builtIn ? " (comes with Tonkori)" : juce::String()), false, false, nullptr);
            m.addSubMenu (e.manifest.name + (e.ok ? juce::String() : "  (not loaded)"), sub);
        }
        if (scripting->extensions().empty()) m.addItem ("No extensions", false, false, nullptr);
    }
    m.addSeparator();
    addMenuCommand (m, Cmd::reloadExtensions);
    addMenuCommand (m, Cmd::extensionsFolder);
    addMenuCommand (m, Cmd::copyExampleExtension);
    return m;
}

void MainComponent::copyExampleExtension()
{
    if (scripting == nullptr) return;
    const auto folder = scripting->extensionsFolder().getChildFile ("Session Tools.tkext");
    if (folder.isDirectory())
    {
        statusBar.flashMessage ("Session Tools is already in the Extensions folder; Tonkori uses that copy");
        tonkori::reveal (folder);
        return;
    }
    const bool ok = folder.createDirectory()
                    && folder.getChildFile ("extension.json").replaceWithData (TonkoriExtensions::extension_json, (size_t) TonkoriExtensions::extension_jsonSize)
                    && folder.getChildFile ("main.js").replaceWithData (TonkoriExtensions::main_js, (size_t) TonkoriExtensions::main_jsSize);
    if (! ok) { statusBar.flashMessage ("The example could not be copied to " + folder.getFullPathName()); return; }
    scripting->reloadExtensions();
    statusBar.flashMessage ("Session Tools is in the Extensions folder now: change its main.js there, then Extensions > Reload Extensions");
    tonkori::reveal (folder);
}

void MainComponent::runEditFunction (juce::CommandID id)
{
    if (edit == nullptr || view == nullptr) return;
    auto audioClips = getSelectedAudioClips();
    auto needClips = [this, &audioClips]
    {
        if (audioClips.isEmpty()) statusBar.flashMessage ("Select an audio clip first");
        return ! audioClips.isEmpty();
    };
    auto tracks = selectedOrClipTracks();
    auto needTracks = [this, &tracks]
    {
        if (tracks.isEmpty()) statusBar.flashMessage ("Select a track first");
        return ! tracks.isEmpty();
    };

    switch (id)
    {
        case Cmd::clipMuteToggle:
        {
            auto clips = getSelectedClips();
            if (clips.isEmpty()) { statusBar.flashMessage ("Select a clip first"); break; }
            const bool mute = ! clips.getFirst()->isMuted();
            for (auto* c : clips) c->setMuted (mute);
            statusBar.flashMessage (juce::String (clips.size()) + (clips.size() == 1 ? " clip " : " clips ") + (mute ? "muted" : "unmuted"));
            break;
        }
        case Cmd::timePitchOffline:
            if (needClips()) tonkori::ui::showTimePitchDialog (*audioClips.getFirst(), [this] { if (view != nullptr) view->changed(); });
            break;
        case Cmd::restoreOriginalAudio:
            if (needClips())
                for (auto* c : audioClips)
                    if (c->state.hasProperty (tonkori::timepitch::sourceProp)) tonkori::timepitch::restore (*c);
            break;
        case Cmd::followSessionTempo: case Cmd::warpOnAttacks: case Cmd::quantiseWarpGrid: case Cmd::quantiseWarpHalf: case Cmd::clearWarp:
        {
            // the clip menu's own warp actions (ui/ArrangeView.cpp): 61 follow, 62 markers on the attacks, 63 to the grid, 66 half way, 65 clear
            const int action = id == Cmd::followSessionTempo ? 61 : id == Cmd::warpOnAttacks ? 62 : id == Cmd::quantiseWarpGrid ? 63 : id == Cmd::quantiseWarpHalf ? 66 : 65;
            if (needClips() && view->warpAction)
                for (auto* c : audioClips) view->warpAction (*c, action);
            break;
        }
        case Cmd::muteSelectedTracks:
            if (needTracks())
            {
                const bool mute = ! tracks.getFirst()->isMuted (false);
                for (auto* t : tracks)
                    if (t->isMuted (false) != mute) tonkori::links::toggleMute (*t);      // its mix group follows, mute safes hold
            }
            break;
        case Cmd::selectTrackClips:
            if (needTracks())
            {
                te::SelectableList l;
                for (auto* t : tracks) for (auto* c : t->getClips()) l.add (c);
                selectionManager.select (l);
            }
            break;
        case Cmd::soloSafeToggle: case Cmd::muteSafeToggle: case Cmd::recordSafeToggle:
            if (needTracks())
            {
                auto* um = &edit->getUndoManager();
                auto* first = tracks.getFirst();
                if (id == Cmd::soloSafeToggle) { const bool on = ! tonkori::safe::soloSafe (*first); for (auto* t : tracks) tonkori::safe::setSoloSafe (*t, on); }
                if (id == Cmd::muteSafeToggle) { const bool on = ! tonkori::safe::muteSafe (*first); for (auto* t : tracks) tonkori::safe::setMuteSafe (*t, on, um); }
                if (id == Cmd::recordSafeToggle)
                {
                    const bool on = ! tonkori::safe::recordSafe (*first);
                    for (auto* t : tracks)
                        if (! tonkori::groups::isGroup (*t) && ! tonkori::routing::isBus (*t)) tonkori::safe::setRecordSafe (*t, on, um);
                }
            }
            break;
        case Cmd::trackComment:
        {
            if (! needTracks()) break;
            auto* t = tracks.getFirst();
            const auto trackID = t->itemID;
            auto* aw = new juce::AlertWindow ("Comment for " + t->getName(), "Saved with the session; shown in the track's right-click menu.", juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("comment", tonkori::trackops::comment (*t));
            aw->addButton ("OK", 1, KP (KP::returnKey));
            aw->addButton ("Cancel", 0, KP (KP::escapeKey));
            tonkori::ui::focusField (*aw, "comment");
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, trackID] (int r)
            {
                if (r == 0 || edit == nullptr) { if (scripting != nullptr) scripting->noteCancelled ("track.trackComment"); return; }
                const auto text = aw->getTextEditorContents ("comment");
                if (scripting != nullptr) scripting->noteValues ("track.trackComment", tonkori::ai::object ({ { "comment", text } }));
                if (auto* track = te::findTrackForID (*edit, trackID))
                {
                    edit->getUndoManager().beginNewTransaction ("Track comment");
                    tonkori::trackops::setComment (*track, text, &edit->getUndoManager());
                }
                if (view != nullptr) view->changed();
            }), true);
            break;
        }
        case Cmd::duplicateTracks:
        {
            if (! needTracks()) break;
            te::SelectableList copies;
            for (auto* t : tracks)
                if (! tonkori::groups::isGroup (*t))
                    if (auto copy = tonkori::trackops::duplicate (*t, {})) copies.add (copy.get());     // everything comes along, as the dialog's defaults
            if (! copies.isEmpty()) selectionManager.select (copies);
            statusBar.flashMessage (juce::String (copies.size()) + (copies.size() == 1 ? " track duplicated" : " tracks duplicated") + ", each right under its original");
            break;
        }
        default: break;
    }
    view->changed();
}
