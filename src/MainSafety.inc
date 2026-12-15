// Included at the end of MainComponent.cpp: crash containment, autosave and recovery.

void MainComponent::onPluginCrashed (te::ExternalPlugin& p)
{
    const auto what = p.getCrashDescription();
    const auto name = p.getName();
    tonkori::safety::note ("PLUG-IN CRASHED: " + name + " " + what);
    tonkori::safety::Quarantine (props()).add (p.desc.createIdentifierString(), name, what);

    // Close its window, keeping the plug-in's own editor alive (destroying it would call the crashed code).
    if (p.windowState != nullptr)
    {
        if (auto* w = dynamic_cast<PluginWindow*> (p.windowState->pluginWindow.get()))
            if (auto* e = w->getEditor()) e->abandonAfterCrash();
        p.windowState->hideWindowForShutdown();
    }

    autosaveNow (false);         // not asking the plug-ins: one of them just crashed
    statusBar.flashMessage (name + " " + what + ": switched off, the session plays on");
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, name + " crashed",
        name + " " + what + ".\n\n"
        "It has been switched off; Tonkori DAW and your session are fine. Its track plays on without it, "
        "and its settings are kept as they were when it last saved them.\n\n"
        "Save your work, then quit and reopen Tonkori DAW before using " + name + " again.");
}

/** Autosave: the session is copied in memory here (quick), then written by a background thread,
    so a slow or sleeping drive never holds up the interface. Each autosave is kept, timestamped,
    in Session File Backups/Autosaves (the last 20), and the newest is also "<name> (autosave).tki"
    (what the recovery offer reads). While the session plays, the plug-ins aren't asked for their
    settings (that pauses each one for a moment): the copy has their settings as last saved. */
void MainComponent::autosaveNow (bool askPlugins)
{
    if (edit == nullptr) return;
    const auto file = tonkori::session::editFile (*edit);
    if (file == juce::File()) return;
    if (askPlugins)
    {
        tonkori::savepoint::Watch::Quiet quiet (saveWatch.get());  // an autosave is not an edit, and never a save
        edit->flushState();
    }
    auto copy = edit->state.createCopy();
    tonkori::session::forEachSource (copy, [this] (juce::ValueTree& v, const juce::Identifier& id)
    {
        // full paths: the autosave sits in another folder than the session
        const auto src = v.getProperty (id).toString();
        if (src.isEmpty() || juce::File::isAbsolutePath (src)) return;
        const auto f = te::SourceFileReference::findFileFromString (*edit, src);
        if (f.existsAsFile()) v.setProperty (id, f.getFullPathName(), nullptr);
    });
    auto xml = copy.createXml();
    if (xml == nullptr) return;
    const auto text = xml->toString();
    lastAutosave = juce::Time::getMillisecondCounterHiRes();
    const auto latest = tonkori::safety::autosaveFor (file);
    const auto rolling = tonkori::safety::autosavesFolder (file)
                            .getChildFile (file.getFileNameWithoutExtension() + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".tki");
    autosaveWriter.addJob ([text, latest, rolling, file]
    {
        tonkori::safety::writeAtomically (rolling, text);
        tonkori::safety::writeAtomically (latest, text);
        auto list = tonkori::safety::rollingAutosaves (file);
        for (int i = 20; i < list.size(); ++i) list[i].deleteFile();
    });
}

void MainComponent::autosaveIfDue()
{
    if (edit == nullptr) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastAutosave < autosaveIntervalMs) return;
    if (! edit->hasChangedSinceSaved()) { lastAutosave = now; return; }
    const bool playing = edit->getTransport().isPlaying() || edit->getTransport().isRecording();
    // while playing: at the usual interval, without asking the plug-ins; stopped: everything
    autosaveNow (! playing);
}

void MainComponent::offerRecoveryIfNeeded (const tonkori::safety::LastRun& last)
{
    if (! last.endedAbnormally || edit == nullptr || tonkori::testing::robotActive()) return;
    const auto session = last.session.existsAsFile() ? last.session : tonkori::session::editFile (*edit);
    const bool hasAutosave = tonkori::safety::autosaveIsNewer (session);

    juce::String text;
    text << (last.froze ? "Tonkori DAW stopped responding last time and was ended" : "Tonkori DAW didn't quit normally last time");
    if (last.report.existsAsFile())
    {
        auto lines = juce::StringArray::fromLines (last.report.loadFileAsString());
        const int at = lines.indexOf ("Last actions (oldest first):");
        for (int i = at + 1; at >= 0 && i < lines.size() && lines[i].isNotEmpty(); ++i) if (i + 1 >= lines.size() || lines[i + 1].isEmpty()) text << " (last action: " << lines[i].substring (10).trim() << ")";
    }
    text << ".\n\n";

    // It went down inside a plug-in's own code (its window, typically): set that plug-in aside.
    if (last.crashedIn.isNotEmpty())
    {
        const auto culprits = tonkori::safety::pluginsIn (engine.getPluginManager().knownPluginList, last.crashedIn);
        tonkori::safety::Quarantine q (props());
        juce::StringArray names;
        for (auto& d : culprits)
        {
            q.add (d.createIdentifierString(), d.name, "took Tonkori DAW down (" + tonkori::safety::bundleOf (last.crashedIn).getFileName() + ")");
            names.addIfNotAlreadyThere (d.name);
        }
        if (! names.isEmpty())
            text << "It crashed inside " << names.joinIntoString (", ") << ". Loading it again will ask first.\n\n";
        else
            text << "It crashed inside " << tonkori::safety::bundleOf (last.crashedIn).getFileName() << ".\n\n";
    }

    if (hasAutosave)
        text << "Your session " << session.getFileNameWithoutExtension() << " has an autosave from "
             << tonkori::safety::autosaveFor (session).getLastModificationTime().formatted ("%H:%M:%S")
             << ", newer than its last save. Recover it? (The saved version is kept in Session File Backups.)";
    else
        text << "Nothing was lost: the session was saved after its last change.";

    auto* aw = new juce::AlertWindow ("Tonkori DAW quit unexpectedly", text, juce::MessageBoxIconType::WarningIcon);
    if (hasAutosave) aw->addButton ("Recover Autosave", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton (hasAutosave ? "Keep the Saved Version" : "OK", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    if (last.report.existsAsFile()) aw->addButton (last.froze ? "Show Freeze Report" : "Show Crash Report", 2);
    if (! tonkori::safety::rollingAutosaves (session).isEmpty()) aw->addButton ("Show All Autosaves", 3);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, session, report = last.report] (int r)
    {
        if (r == 2) { tonkori::reveal (report); return; }
        if (r == 3) { tonkori::reveal (tonkori::safety::autosavesFolder (session)); return; }
        if (r != 1 || edit == nullptr) return;
        tonkori::session::backupBeforeSave (session);
        tonkori::safety::autosaveFor (session).copyFileTo (session);
        skipSaveOnLoad = true;
        loadEdit (session);
        statusBar.flashMessage ("Recovered " + session.getFileNameWithoutExtension() + " from its autosave (the previous save is in Session File Backups)");
    }), true);
}

/** Every 30 s: the session's drive. Recording, autosave and exports all write there; warn once when
    it gets low (and again after it recovered and got low again), before writes start failing. */
void MainComponent::checkDiskSpace()
{
    if (edit == nullptr) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (now - lastDiskCheck < 30000.0) return;
    lastDiskCheck = now;
    const auto folder = tonkori::session::editFile (*edit).getParentDirectory();
    const auto free = folder.getBytesFreeOnVolume();
    if (free <= 0) return;                                   // unknown
    const juce::int64 low = 3'000'000'000;
    if (free < low && ! diskWarned)
    {
        diskWarned = true;
        const auto text = "The drive holding this session has " + juce::String ((double) free / 1.0e9, 1)
                        + " GB free. Recording, autosave and exports need room: free some space soon.";
        statusBar.flashMessage (text);
        if (! tonkori::testing::robotActive())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Disk nearly full", text);
    }
    else if (free > 2 * low) diskWarned = false;
}
