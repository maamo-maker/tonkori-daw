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
