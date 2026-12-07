// Included at the end of MainComponent.cpp: AAF exchange (File > Import > AAF, File > New Session from AAF).

void MainComponent::importAaf (bool asNewSession)
{
    const auto start = juce::File (props().getValue ("tkLastAafFolder", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName()));
    chooser = makeChooser (asNewSession ? "New session from an AAF (Pro Tools, Media Composer, Premiere, Resolve...)"
                                        : "Import an AAF into this session", start, "*.aaf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, asNewSession] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (! f.existsAsFile()) return;
                              props().setValue ("tkLastAafFolder", f.getParentDirectory().getFullPathName());
                              importAafFile (f, asNewSession);
                          });
}

void MainComponent::importAafFile (const juce::File& aaf, bool asNewSession)
{
    if (edit == nullptr) return;
    tonkori::safety::note ("Import AAF " + aaf.getFullPathName());

    const auto look = tonkori::exchange::inspectAaf (aaf);
    if (! look.ok)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't import " + aaf.getFileName(),
                                                "Tonkori DAW can't read it: " + look.error + ".");
        return;
    }

    if (asNewSession)
    {
        const auto name = juce::File::createLegalFileName (look.composition.isNotEmpty() ? look.composition : aaf.getFileNameWithoutExtension());
        const auto f = getSessionsFolder().getNonexistentChildFile (name, tonkori::session::extension, false);
        loadEdit (f);
        if (edit == nullptr || tonkori::session::editFile (*edit) != f) return;
        for (auto* t : te::getAudioTracks (*edit))
            if (t->getClips().isEmpty()) edit->deleteTrack (t);
    }

    // An empty session takes the AAF's frame rate and start timecode; a session with work in it keeps
    // its own, and the AAF lands where its timecode falls in the session.
    bool sessionEmpty = true;
    for (auto* t : te::getAudioTracks (*edit)) if (! t->getClips().isEmpty()) sessionEmpty = false;

    tonkori::exchange::AafOptions o;
    const auto sessionFile = tonkori::session::editFile (*edit);
    o.mediaFolder = sessionFile.getParentDirectory().getChildFile (juce::File::createLegalFileName (aaf.getFileNameWithoutExtension()) + " (AAF media)");
    o.searchFolder = aaf.getParentDirectory();
    o.takeTimecode = sessionEmpty;
    if (! sessionEmpty && look.rateIndex >= 0)
        o.at = te::TimePosition::fromSeconds (juce::jmax (0.0, look.startSeconds - tonkori::tc::startSeconds (*edit)));

    auto importer = std::make_shared<tonkori::exchange::AafImporter> (aaf, o);
    const bool read = tonkori::runWithProgress ("Reading " + aaf.getFileName(), [importer] (std::function<bool (double)> progress)
    {
        return importer->prepare (progress);
    });
    if (edit == nullptr) return;
    if (! read)
    {
        const auto why = importer->getReport().error;
        if (why != "cancelled")
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't import " + aaf.getFileName(),
                                                    "Tonkori DAW couldn't read it: " + (why.isNotEmpty() ? why : juce::String ("unknown error")) + ".");
        return;
    }

    edit->getUndoManager().beginNewTransaction ("Import AAF");
    const auto r = importer->apply (*edit);
    if (asNewSession) saveCurrentEdit();
    if (r.video.existsAsFile()) attachSessionVideo();
    if (view) view->changed();
    if (arrange) arrange->resized();
    menuItemsChanged();
    statusBar.flashMessage ("Imported " + aaf.getFileName() + ": " + r.summary());

    juce::String text;
    text << (r.composition.isNotEmpty() ? "\"" + r.composition + "\"" : aaf.getFileName());
    if (r.producer.isNotEmpty()) text << " from " << r.producer;
    text << ".\n\n" << r.summary() << ".";
    if (r.rateIndex >= 0)
    {
        const auto& rate = tonkori::tc::rate (r.rateIndex);
        text << "\n\nTimecode: " << rate.name << " fps, starting at "
             << tonkori::tc::toString (tonkori::tc::framesFromSeconds (r.startSeconds, rate), rate)
             << (o.takeTimecode ? " (the session now uses it)." : " (placed at that timecode in this session).");
    }
    if (r.video.existsAsFile()) text << "\n\nPicture: " << r.video.getFileName();
    if (r.extracted + r.combined > 0)
        text << "\n\nMedia written to " << o.mediaFolder.getFileName() << " beside the session ("
             << r.extracted << " extracted, " << r.combined << " combined from separate channel files).";
    if (! r.missing.isEmpty())
    {
        text << "\n\nNot found (" << r.missing.size() << "); those clips are placed offline and play once the file is where the clip expects it:\n";
        for (int i = 0; i < juce::jmin (8, r.missing.size()); ++i) text << "  " << r.missing[i] << "\n";
        if (r.missing.size() > 8) text << "  ...and " << (r.missing.size() - 8) << " more\n";
        text << "Tip: put the media in a folder beside the AAF and import it again.";
    }
    if (! r.notes.isEmpty())
    {
        text << "\n\nNotes:\n";
        for (int i = 0; i < juce::jmin (6, r.notes.size()); ++i) text << "  " << r.notes[i] << "\n";
    }
    juce::AlertWindow::showMessageBoxAsync (r.missing.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                            "AAF imported", text);
}

//==============================================================================
// File > Export > AAF: the session for Pro Tools, Media Composer, Pyramix, Nuendo, Resolve.

void MainComponent::exportAaf()
{
    if (edit == nullptr) return;
    if (edit->getTransport().isRecording()) { statusBar.flashMessage ("Stop recording before exporting an AAF"); return; }
    int clips = 0;
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) ++clips;
    if (clips == 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export AAF", "The session has no audio clips.");
        return;
    }

    static const int rates[] { 44100, 48000, 88200, 96000, 176400, 192000 };
    const double deviceRate = edit->engine.getDeviceManager().getSampleRate();
    int rateIdx = 1;
    for (int i = 0; i < 6; ++i) if (std::abs (rates[i] - deviceRate) < std::abs (rates[rateIdx] - deviceRate)) rateIdx = i;

    auto* aw = new juce::AlertWindow ("Export AAF",
                                      "For Pro Tools, Media Composer, Pyramix, Nuendo and Resolve: clips with their source offsets, fades and crossfades, "
                                      "clip gain and gain lines, mutes, track levels and pan, markers and the session timecode.\n"
                                      "Stereo and surround tracks become mono AAF tracks (.L/.R), as Pro Tools exchanges them.",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("media", { "Linked: WAV files in a folder beside the AAF", "Embedded: everything inside the AAF file" }, "Media");
    aw->getComboBoxComponent ("media")->setSelectedItemIndex (props().getIntValue ("tkAafEmbed", 0), juce::dontSendNotification);
    aw->addComboBox ("rate", { "44.1 kHz", "48 kHz", "88.2 kHz", "96 kHz", "176.4 kHz", "192 kHz" }, "Sample rate");
    aw->getComboBoxComponent ("rate")->setSelectedItemIndex (rateIdx, juce::dontSendNotification);
    aw->addButton ("Choose File...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const bool embed = aw->getComboBoxComponent ("media")->getSelectedItemIndex() == 1;
        const int rate = rates[juce::jlimit (0, 5, aw->getComboBoxComponent ("rate")->getSelectedItemIndex())];
        props().setValue ("tkAafEmbed", embed ? 1 : 0);

        auto start = juce::File (props().getValue ("tkLastAafExportFolder", getSessionsFolder().getParentDirectory().getChildFile ("Exports").getFullPathName()));
        start.createDirectory();
        const auto name = juce::File::createLegalFileName (tonkori::session::editFile (*edit).getFileNameWithoutExtension());
        chooser = makeChooser ("Export AAF", start.getChildFile (name + ".aaf"), "*.aaf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, embed, rate] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == juce::File() || edit == nullptr) return;
                                  if (! f.hasFileExtension ("aaf")) f = f.withFileExtension ("aaf");
                                  props().setValue ("tkLastAafExportFolder", f.getParentDirectory().getFullPathName());
                                  exportAafFile (f, embed, rate);
                              });
    }), true);
}

void MainComponent::exportAafFile (const juce::File& aaf, bool embed, int sampleRate)
{
    if (edit == nullptr) return;
    tonkori::safety::note ("Export AAF " + aaf.getFullPathName());

    tonkori::exchange::AafExportOptions o;
    o.destination = aaf;
    o.embedMedia = embed;
    o.sampleRate = sampleRate;
    o.rateIndex = tonkori::tc::rateIndex (*edit, &props());
    o.timecodeStartSeconds = tonkori::tc::startSeconds (*edit);
    o.productVersion = ProjectInfo::versionString;

    // the session is copied here, on the message thread; the media and the file are written in the background
    auto exporter = std::make_shared<tonkori::exchange::AafExporter> (*edit, o);
    const bool ok = tonkori::runWithProgress ("Exporting " + aaf.getFileName(), [exporter] (std::function<bool (double)> progress)
    {
        return exporter->run (progress);
    });
    const auto& r = exporter->getReport();
    if (! ok)
    {
        if (r.error != "cancelled")
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't export " + aaf.getFileName(),
                                                    "Tonkori DAW couldn't write it: " + (r.error.isNotEmpty() ? r.error : juce::String ("unknown error")) + ".");
        return;
    }

    statusBar.flashMessage ("Exported " + aaf.getFileName() + ": " + r.summary());
    juce::String text;
    text << r.summary() << ".\n";
    text << (embed ? juce::String ("The media is inside the AAF.")
                   : "The media is in \"" + r.mediaFolder.getFileName() + "\" beside it: keep the two together.") << "\n";
    text << "Timecode " << tonkori::tc::rate (o.rateIndex).name << " from " << tonkori::tc::format (*edit, te::TimePosition()) << ", "
         << juce::String (sampleRate / 1000.0, sampleRate % 1000 == 0 ? 0 : 1) << " kHz.";
    if (! r.notes.isEmpty()) text << "\n\n" << r.notes.joinIntoString ("\n");
    juce::AlertWindow::showMessageBoxAsync (r.notes.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                            "Exported " + aaf.getFileName(), text);
}
