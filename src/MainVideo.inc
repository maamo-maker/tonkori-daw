// Build 57: video tracks, the Video Universe, the video monitor and broadcast MXF export. Included by MainComponent.cpp.

namespace
{
    namespace vtk = tonkori::video::tracks;
}

double MainComponent::sessionFps()
{
    return edit != nullptr ? tonkori::tc::rateOf (*edit, &props()).fps() : 25.0;
}

/** Older sessions: their one picture becomes V1 the first time the video tracks are opened. */
void MainComponent::adoptVideoTracks()
{
    if (edit == nullptr || vtk::root (*edit).isValid()) return;
    const auto sv = tonkori::video::SessionVideo::get (*edit);
    double duration = 0;
    if (sv.file.existsAsFile())
    {
        juce::String err;
        if (auto vf = tonkori::video::VideoFile::open (sv.file, err)) duration = vf->getInfo().durationSec;
    }
    edit->getUndoManager().beginNewTransaction ("Video tracks");
    vtk::adoptSessionVideo (*edit, duration, &edit->getUndoManager());
}

void MainComponent::locateVideo (double seconds)
{
    if (edit == nullptr) return;
    const auto t = te::TimePosition::fromSeconds (juce::jmax (0.0, seconds));
    setInsertMarker (t);
    edit->getTransport().setPosition (t);
}

void MainComponent::closeVideoTrackWindows()
{
    videoTracksWindow = nullptr;
    videoUniverseWindow = nullptr;
    videoMonitorWindow = nullptr;
    videoTracksPanel = nullptr;
}

void MainComponent::videoTracksChanged()
{
    attachSessionVideo();          // the picture row and the video window follow V1's first clip
}

void MainComponent::showVideoTracks()
{
    if (edit == nullptr) return;
    adoptVideoTracks();
    if (videoTracksWindow == nullptr)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        tui::VideoTracksPanel::Host host;
        host.playhead = [safe] { return safe ? safe->insertMarker() : te::TimePosition(); };
        host.locate = [safe] (double t) { if (safe) safe->locateVideo (t); };
        host.fps = [safe] { return safe ? safe->sessionFps() : 25.0; };
        host.changed = [safe] { if (safe) safe->videoTracksChanged(); };
        host.addClipFromFile = [safe] (const juce::String& trackId) { if (safe) safe->addVideoClip (trackId); };
        host.openUniverse = [safe] { if (safe) safe->showVideoUniverse(); };
        host.openMonitor = [safe] { if (safe) safe->showVideoMonitor(); };
        videoTracksPanel = new tui::VideoTracksPanel (*edit, host);
        videoTracksWindow = std::make_unique<ToolWindow> ("Video Tracks", videoTracksPanel, true, commandManager.getKeyMappings());
        videoTracksWindow->setResizeLimits (480, 160, 7680, 3000);
    }
    videoTracksWindow->setVisible (true);
    videoTracksWindow->toFront (true);
}

void MainComponent::showVideoUniverse()
{
    if (edit == nullptr) return;
    adoptVideoTracks();
    if (videoUniverseWindow == nullptr)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        auto* u = new tui::VideoUniverse (*edit, [safe] { return safe ? safe->insertMarker() : te::TimePosition(); },
                                          [safe] (double t) { if (safe) safe->locateVideo (t); });
        videoUniverseWindow = std::make_unique<ToolWindow> ("Video Universe", u, true, commandManager.getKeyMappings());
        videoUniverseWindow->setResizeLimits (400, 120, 7680, 3000);
    }
    videoUniverseWindow->setVisible (! videoUniverseWindow->isVisible());
}

void MainComponent::showVideoMonitor()
{
    if (edit == nullptr) return;
    adoptVideoTracks();
    if (videoMonitorWindow == nullptr)
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        auto* m = new tui::VideoMonitor (*edit, [safe] { return safe ? safe->getVideoOffsetMs() : 0.0; },
                                         [safe] { return safe ? safe->insertMarker() : te::TimePosition(); });
        videoMonitorWindow = std::make_unique<ToolWindow> ("Video Monitor", m, true, commandManager.getKeyMappings());
        videoMonitorWindow->setResizeLimits (320, 180, 7680, 4400);
        videoMonitorWindow->setAlwaysOnTop (true);
    }
    videoMonitorWindow->setVisible (! videoMonitorWindow->isVisible());
}

void MainComponent::newVideoTrack()
{
    if (edit == nullptr) return;
    adoptVideoTracks();
    edit->getUndoManager().beginNewTransaction ("New video track");
    vtk::addTrack (*edit, {}, &edit->getUndoManager());
    showVideoTracks();
}

/** A video file onto a video track at the playhead (the track's active playlist; whatever was there is overwritten). */
void MainComponent::addVideoClip (const juce::String& trackIdIn)
{
    if (edit == nullptr) return;
    adoptVideoTracks();
    auto chooser = std::make_shared<juce::FileChooser> ("Add a video clip", juce::File(), tonkori::video::fileExtensions().joinIntoString (";"));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, chooser, trackIdIn] (const juce::FileChooser& fc)
    {
        addVideoClipFile (trackIdIn, fc.getResult());
    });
}

juce::String MainComponent::addVideoClipFile (const juce::String& trackIdIn, const juce::File& f)
{
    if (edit == nullptr || f == juce::File()) return {};
    juce::String err;
    auto vf = tonkori::video::VideoFile::open (f, err);
    if (vf == nullptr || ! vf->getInfo().hasVideo) { statusBar.flashMessage ("Not a video Tonkori reads: " + f.getFileName() + (err.isNotEmpty() ? " (" + err + ")" : juce::String())); return {}; }
    const double length = vf->getInfo().durationSec;
    auto* um = &edit->getUndoManager();
    um->beginNewTransaction ("Add video clip");
    auto trackId = trackIdIn;
    if (trackId.isEmpty() || ! vtk::findTrack (*edit, trackId).isValid())
    {
        const auto ts = vtk::read (*edit);
        trackId = ts.empty() ? vtk::addTrack (*edit, {}, um) : ts.front().id;
    }
    const auto id = vtk::addClip (*edit, trackId, f, insertMarker().inSeconds(), 0.0, length, length, um);
    vtk::mirrorToSessionVideo (*edit);
    videoTracksChanged();
    statusBar.flashMessage ("Video clip: " + vf->getInfo().describe());
    return id;
}

void MainComponent::splitVideoAtPlayhead()
{
    if (videoTracksPanel != nullptr) videoTracksPanel->splitAtPlayhead();
}

//==============================================================================
void MainComponent::exportBroadcastMxf()
{
    namespace V = tonkori::video;
    namespace B = tonkori::video::broadcast;
    if (edit == nullptr) return;
    const auto sv = V::SessionVideo::get (*edit);
    if (! sv.isValid()) { statusBar.flashMessage ("No video in this session: File > Import Video, or Video Tracks > Add Clip"); return; }

    auto* aw = new juce::AlertWindow ("Export Broadcast MXF", "The session's picture (V1) with the mix, as a broadcast MXF file.", juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("format", B::names(), "Format");
    aw->addComboBox ("standard", { "625/50 (PAL, 25 fps)", "525/59.94 (NTSC)" }, "IMX standard");
    aw->addComboBox ("range", { "The whole picture", "The time selection" }, "Range");
    aw->addTextEditor ("tc", "10:00:00:00", "Start timecode");
    aw->addButton ("Export...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, sv] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        B::Params p;
        p.format = (B::Format) juce::jmax (0, aw->getComboBoxComponent ("format")->getSelectedItemIndex());
        juce::String why;
        if (! B::isAvailable (p.format, why)) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, B::nameOf (p.format), why); return; }
        p.ntsc = aw->getComboBoxComponent ("standard")->getSelectedItemIndex() == 1;
        juce::String err;
        auto vf = V::VideoFile::open (sv.file, err);
        if (vf == nullptr) { statusBar.flashMessage ("Video unreadable: " + err); return; }
        const bool useSel = aw->getComboBoxComponent ("range")->getSelectedItemIndex() == 1 && view->timeSelection.has_value();
        p.source = sv.file;
        p.videoStart = sv.start;
        p.rangeStart = useSel ? view->timeSelection->getStart().inSeconds() : sv.start;
        p.rangeEnd = useSel ? view->timeSelection->getEnd().inSeconds() : sv.start + vf->getInfo().durationSec;
        p.timecode = aw->getTextEditorContents ("tc").trim();
        auto chooser = std::make_shared<juce::FileChooser> ("Export Broadcast MXF", sv.file.getSiblingFile (sv.file.getFileNameWithoutExtension() + "_" + B::nameOf (p.format).upToFirstOccurrenceOf (" (", false, false).replaceCharacter (' ', '_')).withFileExtension (".mxf"), "*.mxf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, chooser, p] (const juce::FileChooser& fc) mutable
        {
            if (fc.getResult() == juce::File() || edit == nullptr) return;
            p.output = fc.getResult().withFileExtension (".mxf");
            auto wav = engine.getTemporaryFileManager().getTempFile ("mxf-mix.wav");
            p.audioWav = renderRange ({ te::TimePosition::fromSeconds (p.rangeStart), te::TimePosition::fromSeconds (p.rangeEnd) }, wav, 32, te::getAllTracks (*edit), true);
            if (! p.audioWav.existsAsFile()) { statusBar.flashMessage (tonkori::progressWasCancelled() ? "MXF export cancelled" : "Mix render failed"); return; }
            struct Job : public juce::ThreadWithProgressWindow
            {
                Job (B::Params pp) : ThreadWithProgressWindow ("Exporting broadcast MXF...", true, true), params (pp) {}
                void run() override { ok = B::exportMxf (params, [this] (double x) { setProgress (x); return ! threadShouldExit(); }, error); }
                B::Params params; bool ok = false; juce::String error;
            };
            Job job (p);
            const bool finished = tonkori::runCancellable (job);
            wav.deleteFile();
            if (! finished) { p.output.deleteFile(); statusBar.flashMessage ("MXF export cancelled: the unfinished file was removed"); return; }
            if (! job.ok) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "MXF export failed", job.error); return; }
            statusBar.flashMessage ("Exported " + p.output.getFileName() + "  (" + B::nameOf (p.format) + ")");
        });
    }), true);
}

juce::PopupMenu MainComponent::videoTracksMenu()
{
    juce::PopupMenu m;
    for (auto id : { Cmd::videoTracksWindow, Cmd::videoMonitor, Cmd::videoUniverse }) m.addCommandItem (&commandManager, id);
    m.addSeparator();
    for (auto id : { Cmd::newVideoTrack, Cmd::addVideoClip, Cmd::splitVideoClip }) m.addCommandItem (&commandManager, id);
    m.addSeparator();
    m.addCommandItem (&commandManager, Cmd::exportBroadcastMxf);
    return m;
}
