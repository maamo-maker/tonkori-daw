//==============================================================================
// Recording and DSD (lane B): Record > Recorders (several multitrack recorders at once, each to a drive of
// its own), File > Export > Mix as DSD, and Clip > Field Recorder (a guide track's clips expanded to the
// original recordings' channels). Included by MainComponent.cpp.

namespace
{
    juce::String passSummary (const std::vector<tonkori::rec::Take>& takes, juce::StringArray& problems)
    {
        int files = 0;
        juce::int64 samples = 0;
        for (auto& t : takes)
        {
            files += t.files.size();
            samples = juce::jmax (samples, t.numSamples);
            if (t.problem.isNotEmpty()) problems.add (t.problem);
            if (t.overruns > 0)
                problems.add (t.recorder + " could not keep up with its drive: " + juce::String (t.overruns) + " block" + (t.overruns == 1 ? "" : "s")
                              + " of audio are missing from its files. The other recorders were not affected.");
            if (t.dopBadFrames > 0)
                problems.add (t.recorder + ": " + juce::String (t.dopBadFrames) + " frames carried no DSD (no DoP markers) and were recorded as DSD silence."
                              " Is the converter sending DSD, and the interface at the DoP rate?");
        }
        return juce::String (files) + " file" + (files == 1 ? "" : "s") + " from " + juce::String ((int) takes.size()) + " recorder" + (takes.size() == 1 ? "" : "s");
    }
}

std::vector<tonkori::rec::Spec> MainComponent::recorderSpecs()
{
    return tonkori::rec::Spec::listFromXml (props().getValue ("tkRecorders"));
}

void MainComponent::saveRecorderSpecs (const std::vector<tonkori::rec::Spec>& specs)
{
    props().setValue ("tkRecorders", tonkori::rec::Spec::listToXml (specs));
    props().saveIfNeeded();
}

void MainComponent::startRecorders (bool withRecord)
{
    if (recorderBank.isRunning()) return;                       // a pass already running (Run Now) carries on
    if (edit != nullptr && tonkori::safe::transportLocked (*edit))
    {
        // RecordLock (Build 50) means nothing is recorded: the recorders included, with Record or without it
        if (! withRecord) statusBar.flashMessage ("RecordLock is on: the recorders do not run (Record > RecordLock turns it off)");
        return;
    }
    std::vector<tonkori::rec::Spec> run;
    for (auto& s : recorderSpecs())
        if (s.on && (! withRecord || s.followsRecord)) run.push_back (s);
    if (run.empty())
    {
        if (! withRecord) statusBar.flashMessage ("No recorder is on: Record > Recorders... adds them and switches them on");
        return;
    }
    auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice();
    if (dev == nullptr) { statusBar.flashMessage ("The recorders need the audio interface (Settings > Audio)"); return; }
    const double rate = dev->getCurrentSampleRate();
    const int inputs = dev->getActiveInputChannels().countNumberOfSetBits();
    // the session's timecode where the pass starts, for each file's Broadcast WAV time reference
    const double at = edit != nullptr ? edit->getTransport().getPosition().inSeconds() : 0.0;
    const auto timeRef = (juce::int64) std::llround ((edit != nullptr ? tonkori::tc::startSeconds (*edit) + at : 0.0) * rate);
    const auto started = recorderBank.start (run, rate, inputs, edit != nullptr ? juce::File::createLegalFileName (exportName()) : juce::String(), timeRef);
    recordersFollowRecord = withRecord && started.recorders > 0;
    recorderProblemsTold.clear();
    if (started.recorders > 0) lastPassTimeline = at;
    juce::String msg;
    if (started.recorders > 0) msg << "Recorders running: " << recorderBank.runningNames().joinIntoString (", ");
    if (! started.problems.isEmpty()) msg << (msg.isEmpty() ? "" : ". ") << "Not recording: " << started.problems.joinIntoString ("; ");
    statusBar.flashMessage (msg);
    if (! started.problems.isEmpty() && ! tonkori::testing::robotActive())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recorders",
                                                started.problems.joinIntoString ("\n\n") + "\n\nRecord > Recorders... shows each recorder's settings.");
    menuItemsChanged();
}

void MainComponent::stopRecorders()
{
    recordersFollowRecord = false;
    auto pass = recorderBank.detach();                          // every recorder stops on the same sample, now
    if (pass == nullptr) return;
    statusBar.flashMessage ("Recorders stopped: finishing their files...");
    menuItemsChanged();
    // what is still in their buffers is written away from the message thread (a slow drive can take seconds)
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::Thread::launch ([pass, safe]
    {
        auto takes = tonkori::rec::Bank::finish (*pass);
        juce::MessageManager::callAsync ([safe, takes]
        {
            if (safe == nullptr) return;
            safe->lastRecorderPass = takes;
            juce::StringArray problems;
            const auto summary = passSummary (takes, problems);
            safe->statusBar.flashMessage ("Recorders stopped: " + summary + (problems.isEmpty() ? juce::String() : " (with problems: Record > Recorders...)"));
            if (! problems.isEmpty() && ! tonkori::testing::robotActive())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recorders", problems.joinIntoString ("\n\n"));
        });
    });
}

void MainComponent::pollRecorders()
{
    if (! recorderBank.isRunning()) return;
    for (auto& p : recorderBank.problems())
    {
        if (recorderProblemsTold.contains (p)) continue;
        recorderProblemsTold.add (p);
        statusBar.flashMessage (p);
        if (! tonkori::testing::robotActive())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Recorders", p);
    }
}

juce::String MainComponent::recordersStatus()
{
    if (recorderBank.isRunning())
    {
        juce::String s = "Recording: " + recorderBank.runningNames().joinIntoString (", ");
        if (auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
        {
            const auto pass = recorderBank.passSamples();
            if (pass > 0 && dev->getCurrentSampleRate() > 0) s << "  " << juce::RelativeTime ((double) pass / dev->getCurrentSampleRate()).getDescription();
        }
        if (const auto p = recorderBank.problems(); ! p.isEmpty()) s << ". " << p.joinIntoString ("; ");
        return s;
    }
    if (tonkori::rec::passesFinishing().load() > 0) return "Finishing the last pass's files...";
    if (lastRecorderPass.empty()) return "Not recording. Recorders set to go with Record start with it; Run Now starts the ones that are on.";
    juce::StringArray problems;
    return "Last pass: " + passSummary (lastRecorderPass, problems) + (problems.isEmpty() ? juce::String() : ". " + problems.joinIntoString (" "));
}

void MainComponent::showRecorders()
{
    if (hideIfShowing (recordersWindow.get())) return;
    if (recordersWindow == nullptr)
    {
        tonkori::ui::RecordersPanel::Host h;
        h.load = [this] { return recorderSpecs(); };
        h.save = [this] (const std::vector<tonkori::rec::Spec>& v) { saveRecorderSpecs (v); };
        h.isRunning = [this] { return recorderBank.isRunning(); };
        h.runNow = [this] { if (recorderBank.isRunning()) stopRecorders(); else startRecorders (false); };
        h.status = [this] { return recordersStatus(); };
        h.device = [this]
        {
            auto* dev = engine.getDeviceManager().deviceManager.getCurrentAudioDevice();
            return dev != nullptr ? std::pair<double, int> { dev->getCurrentSampleRate(), dev->getActiveInputChannels().countNumberOfSetBits() } : std::pair<double, int> { 0.0, 0 };
        };
        h.defaultFolder = [this] { return getSessionsFolder().getParentDirectory().getChildFile ("Recorders"); };
        h.revealLastPass = [this]
        {
            for (auto& t : lastRecorderPass) if (! t.files.isEmpty()) { tonkori::reveal (t.files[0]); return; }
            statusBar.flashMessage ("No pass recorded yet");
        };
        h.importLastPass = [this] { importLastRecorderPass(); };
        recordersWindow = std::make_unique<ToolWindow> ("Recorders", new tonkori::ui::RecordersPanel (std::move (h)), true, commandManager.getKeyMappings());
    }
    recordersWindow->setVisible (true);
    recordersWindow->toFront (true);
}

void MainComponent::importLastRecorderPass()
{
    if (edit == nullptr) return;
    if (lastRecorderPass.empty()) { statusBar.flashMessage ("No pass recorded yet"); return; }
    edit->getUndoManager().beginNewTransaction ("Import the recorders' last pass");
    const juce::ScopedValueSetter<bool> oneStep (importingAsOneStep, true);
    const auto at = te::TimePosition::fromSeconds (juce::jmax (0.0, lastPassTimeline));
    int placed = 0;
    for (auto& take : lastRecorderPass)
        for (auto& f : take.files)
        {
            if (! f.existsAsFile()) continue;
            auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr);
            if (t == nullptr) continue;
            // "Session Main 2026-12-10 21.15.30 In 3" -> "Main In 3"
            const auto stem = f.getFileNameWithoutExtension();
            t->setName ((take.recorder + " " + (stem.contains (" In ") ? stem.fromLastOccurrenceOf (" In ", true, false).trim() : juce::String())).trim());
            if (importFile (f, at, t.get())) ++placed;
        }
    statusBar.flashMessage ("Placed " + juce::String (placed) + " recording" + (placed == 1 ? "" : "s") + " on new tracks at " + view->format (at));
    if (view) view->changed();
}

//==============================================================================
void MainComponent::exportDsd()
{
    namespace dsd = tonkori::dsd;
    if (edit == nullptr) return;
    if (edit->getLength() <= te::TimeDuration())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export Mix as DSD", "The session is empty.");
        return;
    }
    const bool hasRange = view && view->timeSelection.has_value();
    const double sessionRate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    const bool atDxd = std::abs (sessionRate - 352800.0) < 0.5;
    auto* aw = new juce::AlertWindow ("Export Mix as DSD",
        "The mix is rendered through the master at DXD (352.8 kHz) and modulated to DSD (7th order). Wherever the mix is exactly an untouched "
        "DSD clip, that clip's own DSD is copied bit for bit, so only what was edited is modulated again"
        + juce::String (atDxd ? "." : ": this needs the session at 352.8 kHz (it is at " + juce::String (sessionRate / 1000.0, 1) + " kHz, so all of it will be modulated)."),
        juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("format", { "DSF (.dsf)", "DSDIFF (.dff)" }, "Format");
    aw->addComboBox ("rate", { "DSD64 (2.8224 MHz)", "DSD128 (5.6448 MHz)", "DSD256 (11.2896 MHz)" }, "Rate");
    aw->addComboBox ("range", hasRange ? juce::StringArray { "Time selection", "Whole session" } : juce::StringArray { "Whole session" }, "Range");
    aw->addTextEditor ("name", exportName(), "Name (in the session's folder)");
    aw->getComboBoxComponent ("format")->setSelectedItemIndex (juce::jlimit (0, 1, props().getIntValue ("tkDsdFormat", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("rate")->setSelectedItemIndex (juce::jlimit (0, 2, props().getIntValue ("tkDsdRate", 0)), juce::dontSendNotification);
    aw->addButton ("Export", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, hasRange] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const int fi = juce::jlimit (0, 1, aw->getComboBoxComponent ("format")->getSelectedItemIndex());
        const int ri = juce::jlimit (0, 2, aw->getComboBoxComponent ("rate")->getSelectedItemIndex());
        props().setValue ("tkDsdFormat", fi);
        props().setValue ("tkDsdRate", ri);
        dsd::ExportOptions o;
        o.container = fi == 1 ? dsd::Writer::Container::dff : dsd::Writer::Container::dsf;
        o.multiple = ri == 2 ? 4 : ri == 1 ? 2 : 1;
        const bool useRange = hasRange && aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 0;
        const te::TimeRange range = useRange ? *view->timeSelection : te::TimeRange (0_tp, te::TimePosition::fromSeconds (edit->getLength().inSeconds()));

        auto name = juce::File::createLegalFileName (aw->getTextEditorContents ("name").trim()).trim().substring (0, 120);
        while (name.startsWithChar ('.')) name = name.substring (1);
        if (name.isEmpty()) name = juce::File::createLegalFileName (exportName());
        const auto ext = dsd::Writer::extensionFor (o.container);
        auto folder = dialogFolder (true);                             // Build 71: the session's folder
        folder.createDirectory();
        auto f = folder.getChildFile (name + ext);
        for (int n = 2; f.exists(); ++n) f = folder.getChildFile (name + " " + juce::String (n) + ext);

        const auto temp = f.getSiblingFile (f.getFileNameWithoutExtension() + ".dxd-render.wav");
        auto rendered = renderRange (range, temp, 32, te::getAllTracks (*edit), true, tonkori::dither::Shape {}, 352800);
        if (! rendered.existsAsFile())
        {
            statusBar.flashMessage (tonkori::progressWasCancelled() ? "Export cancelled: no file written" : "Export failed: the mix could not be rendered");
            return;
        }
        const auto natives = dsd::nativeSourcesIn (*edit, range);
        dsd::ExportResult result;
        const bool finished = tonkori::runWithProgress ("Writing " + f.getFileName() + " (" + dsd::multipleName (o.multiple) + ")...", [&] (std::function<bool (double)> progress)
        {
            result = dsd::exportFromDxd (rendered, natives, f, o, progress);
            return result.ok;
        });
        rendered.deleteFile();
        if (! finished || ! result.ok)
        {
            f.deleteFile();
            if (tonkori::progressWasCancelled() || result.error == "Cancelled") statusBar.flashMessage ("Export cancelled: no file written");
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export Mix as DSD", result.error);
            return;
        }
        statusBar.flashMessage ("Exported " + f.getFileName() + ": " + result.describe());
        if (result.limitedSamples > 0 && ! tonkori::testing::robotActive())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export Mix as DSD",
                f.getFileName() + " was written, but the mix peaks above -2.5 dBFS (75 % modulation), the most a DSD modulator of this order "
                "keeps stable; those peaks were held there. SACD's own limit is about -3 dBFS (0 dB SACD is -6 dBFS here). "
                "Turn the master down a few dB and export again for a clean DSD master.");
    }), true);
}

//==============================================================================
juce::Array<te::WaveAudioClip*> MainComponent::fieldGuideClips()
{
    juce::Array<te::WaveAudioClip*> clips;
    for (auto* c : selectionManager.getItemsOfType<te::WaveAudioClip>()) clips.add (c);
    if (clips.isEmpty())
        for (auto* t : getSelectedTracks())
            if (auto* ct = dynamic_cast<te::ClipTrack*> (t))
                for (auto* c : tonkori::takes::clipsOnLane (*ct, 0))
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c)) clips.add (wc);
    std::sort (clips.begin(), clips.end(), [] (te::WaveAudioClip* a, te::WaveAudioClip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
    return clips;
}

void MainComponent::fieldExpand (tonkori::rec::field::TrackBy by)
{
    namespace fr = tonkori::rec::field;
    if (edit == nullptr) return;
    const juce::File folder (props().getValue ("tkFieldFolder"));
    if (props().getValue ("tkFieldFolder").isEmpty() || ! folder.isDirectory())
    {
        statusBar.flashMessage ("Choose the folder of the original recordings first: Clip > Field Recorder > Choose Field Recordings Folder...");
        return;
    }
    const auto guides = fieldGuideClips();
    if (guides.isEmpty()) { statusBar.flashMessage ("Select the guide track's clips (or the guide track) first"); return; }
    const auto criteria = fr::Criteria::fromBits (props().getIntValue ("tkFieldCriteria", fr::Criteria {}.toBits()));
    edit->getUndoManager().beginNewTransaction ("Expand channels to new tracks");
    fr::ExpandResult res;
    tonkori::runWithProgress ("Matching " + juce::String (guides.size()) + " clips with the recordings in " + folder.getFileName() + "...", [&] (std::function<bool (double)>)
    {
        fieldIndex.scan (folder);                        // reading the recordings' headers can take a moment on a big folder
        return true;
    });
    res = fr::expand (*edit, guides, fieldIndex, folder, criteria, by);
    statusBar.flashMessage (res.describe() + " (matched by " + criteria.describe() + ")" + (res.notes.isEmpty() ? juce::String() : ". " + res.notes.joinIntoString ("; ")));
    if (view) view->changed();
}

void MainComponent::fieldShowMatches()
{
    namespace fr = tonkori::rec::field;
    if (edit == nullptr) return;
    const auto guides = fieldGuideClips();
    if (guides.isEmpty()) { statusBar.flashMessage ("Select a clip of the guide track first"); return; }
    fr::GuideSpan g;
    if (! fr::guideSpanOf (*guides.getFirst(), g)) { statusBar.flashMessage (guides.getFirst()->getName() + ": its file carries no timecode (no bext or iXML time reference)"); return; }
    const juce::File folder (props().getValue ("tkFieldFolder"));
    const auto criteria = fr::Criteria::fromBits (props().getIntValue ("tkFieldCriteria", fr::Criteria {}.toBits()));
    const double fps = 25.0;
    auto tc = [fps] (double s)
    {
        const auto frames = (juce::int64) std::floor (s * fps + 1.0e-6);
        return juce::String::formatted ("%02d:%02d:%02d:%02d", (int) (frames / (juce::int64) (3600 * fps)) % 24, (int) (frames / (juce::int64) (60 * fps)) % 60,
                                        (int) (frames / (juce::int64) fps) % 60, (int) (frames % (juce::int64) fps));
    };
    juce::String text = guides.getFirst()->getName() + " plays " + tc (g.sourceStart) + " to " + tc (g.sourceStart + g.length) + " of its source"
                        + (g.guide.tape.isNotEmpty() ? ", tape " + g.guide.tape : juce::String()) + (g.guide.scene.isNotEmpty() ? ", scene " + g.guide.scene : juce::String())
                        + (g.guide.take.isNotEmpty() ? ", take " + g.guide.take : juce::String()) + ".\nMatched by " + criteria.describe() + ".\n\n";
    if (props().getValue ("tkFieldFolder").isEmpty() || ! folder.isDirectory()) text << "No folder of original recordings chosen yet (Clip > Field Recorder).";
    else
    {
        const auto found = fieldIndex.scan (folder).empty() ? std::vector<fr::Recording> {} : fieldIndex.find (g, criteria);
        if (found.empty()) text << "No recording in " << folder.getFullPathName() << " holds it.";
        for (auto& r : found)
            text << r.file.getFileName() << "  (" << tc (r.startSeconds()) << ", " << r.channels << " ch: " << [&r] { juce::StringArray n; for (int c = 0; c < r.channels; ++c) n.add (r.channelName (c)); return n.joinIntoString (", "); }()
                 << (r.tape.isNotEmpty() ? "; tape " + r.tape : juce::String()) << (r.scene.isNotEmpty() ? ", scene " + r.scene : juce::String())
                 << (r.take.isNotEmpty() ? ", take " + r.take : juce::String()) << ")\n";
    }
    if (tonkori::testing::robotActive()) statusBar.flashMessage (text.upToFirstOccurrenceOf ("\n", false, false));
    else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Field Recorder Matches", text);
}

void MainComponent::chooseFieldFolder()
{
    chooser = makeChooser ("Folder of the original field recordings", juce::File (props().getValue ("tkFieldFolder")));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File() || ! f.isDirectory()) return;
        props().setValue ("tkFieldFolder", f.getFullPathName());
        int withTimecode = 0;
        for (auto& r : fieldIndex.scan (f)) if (r.hasTimecode()) ++withTimecode;
        statusBar.flashMessage ("Field recordings: " + f.getFullPathName() + " (" + juce::String (withTimecode) + " recordings with timecode)");
    });
}

juce::PopupMenu MainComponent::fieldRecorderMenu()
{
    namespace fr = tonkori::rec::field;
    juce::PopupMenu m;
    for (auto id : { Cmd::fieldExpand, Cmd::fieldExpandByNumber, Cmd::fieldMatches }) m.addCommandItem (&commandManager, id);
    m.addSeparator();
    m.addCommandItem (&commandManager, Cmd::fieldFolder);
    const auto folder = props().getValue ("tkFieldFolder");
    m.addItem (folder.isEmpty() ? juce::String ("(no folder chosen)") : "Folder: " + folder, false, false, nullptr);
    m.addSeparator();
    juce::PopupMenu criteria;
    const auto bits = props().getIntValue ("tkFieldCriteria", fr::Criteria {}.toBits());
    criteria.addItem ("Timecode (always)", false, true, nullptr);
    const std::pair<const char*, int> options[] { { "Shoot Date", 1 }, { "Tape (Sound Roll)", 2 }, { "Scene", 4 }, { "Take", 8 }, { "File Name", 16 } };
    for (auto& [label, bit] : options)
        criteria.addItem (label, true, (bits & bit) != 0, [this, b = bit] { props().setValue ("tkFieldCriteria", props().getIntValue ("tkFieldCriteria", fr::Criteria {}.toBits()) ^ b); });
    m.addSubMenu ("Match Criteria", criteria);
    return m;
}
