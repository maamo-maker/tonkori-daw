// Included at the end of MainComponent.cpp. CD mastering and delivery: the CD / DDP window, the
// CD strip, DDP export (read back and verified), WAV + cue, DDP import and verification, CD-R.

namespace
{
    namespace cdm = tonkori::cd;
    namespace cdl = tonkori::cdlayout;

    using tonkori::runWithProgress;

    tonkori::cdburn::DiscSpec burnSpec (const cdm::Disc& d, const juce::File& image, long long offset, const juce::String& description)
    {
        tonkori::cdburn::DiscSpec s;
        s.imagePath = image.getFullPathName().toStdString();
        s.dataOffset = offset;
        s.interactive = ! tonkori::testing::robotActive();
        s.upc = d.upc.toStdString();
        s.cdText = d.hasText();
        s.description = description.toStdString();
        for (int f = 0; f < cdm::numFields; ++f) s.text[(size_t) f] = d.text[(size_t) f].toStdString();
        for (size_t i = 0; i < d.tracks.size(); ++i)
        {
            const auto& t = d.tracks[i];
            tonkori::cdburn::TrackSpec ts;
            ts.first = t.first();
            ts.start = t.start();
            ts.end = d.trackEnd (i);
            ts.indexes.assign (t.indexes.begin() + 1, t.indexes.end());
            ts.isrc = t.isrc.toStdString();
            ts.pre = t.flags.pre; ts.dcp = t.flags.dcp; ts.scms = t.flags.scms; ts.fourChannel = t.flags.fourChannel;
            for (int f = 0; f < cdm::numFields; ++f) ts.text[(size_t) f] = t.text[(size_t) f].toStdString();
            s.tracks.push_back (ts);
        }
        return s;
    }

    juce::String issueLines (const std::vector<cdm::Issue>& v, cdm::Issue::Level level, int max = 8)
    {
        juce::StringArray a;
        for (auto& i : v)
            if (i.level == level && a.size() < max)
                a.add ("- " + (i.track > 0 ? "Track " + juce::String (i.track) + ": " : juce::String()) + i.message);
        int total = 0;
        for (auto& i : v) if (i.level == level) ++total;
        if (total > max) a.add ("... and " + juce::String (total - max) + " more");
        return a.joinIntoString ("\n");
    }
}

void MainComponent::showCdStrip (bool show)
{
    if (view == nullptr) return;
    view->showCd = show;
    view->changed();
    if (arrange) arrange->resized();
    menuItemsChanged();
}

void MainComponent::showCdWindow (int track)
{
    if (edit == nullptr || view == nullptr) return;
    if (cdWindow == nullptr)
    {
        auto* content = new tonkori::ui::CdWindowContent (*edit, *view);
        content->onExportDdp = [this] { exportDdp(); };
        content->onExportWav = [this] { exportCdWav(); };
        content->onBurn = [this] { burnCd(); };
        content->onImportDdp = [this] { importDdp(); };
        content->onVerifyDdp = [this] { verifyDdp(); };
        content->onShowStrip = [this] { if (view != nullptr && ! view->showCd) showCdStrip (true); };
        cdContent = content;
        cdWindow = std::make_unique<ToolWindow> ("CD / DDP", content, true, commandManager.getKeyMappings());
        cdWindow->setResizeLimits (900, 560, 2400, 1600);
    }
    cdWindow->setVisible (true);
    cdWindow->toFront (true);
    if (cdContent != nullptr && track >= 0) cdContent->showTrack (track);
}

tonkori::dither::Shape MainComponent::cdDitherShape()
{
    if (cdContent != nullptr) return cdContent->ditherShape();
    namespace tu = tonkori::ui;
    auto root = cdl::find (*edit);
    const bool already16 = tu::CdWindowContent::masterRedithers16 (*edit) && std::abs (engine.getDeviceManager().getSampleRate() - 44100.0) <= 1.0;
    const int choice = root.isValid() && root.hasProperty ("dither") ? (int) root.getProperty ("dither") : (already16 ? 4 : 2);
    return tu::CdWindowContent::shapeFor (choice);
}

bool MainComponent::checkCdLayout (const juce::String& action, cdl::Mapped& m)
{
    if (edit == nullptr) return false;
    const auto d = cdl::read (*edit);
    if (d.tracks.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, action,
            "There are no CD tracks yet.\n\nIn the CD / DDP window, use Tracks from clips or Tracks from markers, "
            "or double-click in the CD strip under the ruler to place track 1.");
        showCdStrip (true);
        showCdWindow();
        return false;
    }
    m = cdl::map (*edit, d);
    const auto issues = cdm::validate (m.disc, d.cdText);
    if (cdm::hasErrors (issues))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, action,
            "The disc doesn't meet the Red Book yet:\n\n" + issueLines (issues, cdm::Issue::error)
            + "\n\nFix these in the CD / DDP window or the CD strip.");
        showCdWindow();
        return false;
    }
    return true;
}

bool MainComponent::renderCdImage (const cdl::Mapped& m, const juce::File& wav, tonkori::dither::Shape shape, juce::String& error)
{
    const auto floatFile = wav.getSiblingFile (wav.getFileNameWithoutExtension() + ".cd-render.wav");
    const double to = juce::jmax (m.renderStart + 0.05, m.end);
    auto rendered = renderRange ({ te::TimePosition::fromSeconds (m.renderStart), te::TimePosition::fromSeconds (to) }, floatFile, 32,
                                 te::getAllTracks (*edit), true);
    if (! rendered.existsAsFile()) { error = tonkori::progressWasCancelled() ? "Cancelled" : "The mix could not be rendered."; return false; }

    tonkori::cdimage::Spec spec;
    spec.floatRender = rendered;
    spec.leadSilence = m.leadSilence;
    spec.totalFrames = m.totalFrames();
    spec.shape = shape;
    auto& fm = engine.getAudioFileFormatManager().readFormatManager;
    juce::String err;
    const bool rate441 = std::abs (engine.getDeviceManager().getSampleRate() - 44100.0) <= 1.0;
    const bool ok = runWithProgress (rate441 ? "Making the 16-bit CD image..." : "Converting to 44.1 kHz and making the 16-bit CD image...",
                                     [&] (std::function<bool (double)> progress) { return tonkori::cdimage::build (spec, wav, fm, progress, err); });
    rendered.deleteFile();
    if (! ok) { error = err.isNotEmpty() ? err : juce::String ("Cancelled"); wav.deleteFile(); }
    return ok;
}

void MainComponent::exportDdp()
{
    cdl::Mapped m;
    if (! checkCdLayout ("Export DDP", m)) return;
    auto start = getSessionsFolder().getParentDirectory().getChildFile ("Exports");
    start.createDirectory();
    chooser = makeChooser ("Export DDP: name the folder for the fileset", start.getChildFile (exportName() + " DDP"), "");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, m] (const juce::FileChooser& fc)
    {
        auto folder = fc.getResult();
        if (folder == juce::File() || edit == nullptr) return;
        if (folder.existsAsFile())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export DDP", "A file already has that name: choose a new folder name.");
            return;
        }
        if (folder.isDirectory() && folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0)
        {
            if (! folder.getChildFile ("DDPMS").existsAsFile())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export DDP",
                    folder.getFileName() + " already holds other files. A DDP fileset needs a folder of its own: choose a new name.");
                return;
            }
            if (! juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Export DDP",
                                                      folder.getFileName() + " already holds a DDP fileset. Replace it?", "Replace", "Cancel"))
                return;
            folder.deleteRecursively();
        }

        const auto wav = folder.getSiblingFile (folder.getFileName() + " (CD image, temporary).wav");
        const bool hadFolder = folder.isDirectory();
        juce::String error;
        if (! renderCdImage (m, wav, cdDitherShape(), error))
        {
            if (cancelledSo ("DDP export")) return;
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export DDP", error);
            return;
        }

        cdm::WriteOptions o;
        o.pqSheetTitle = m.disc.text[cdm::title].isNotEmpty() ? m.disc.text[cdm::title]
                       : edit->getName().isNotEmpty() ? edit->getName() : folder.getFileName();
        cdm::WriteResult written;
        cdm::ReadResult back;
        runWithProgress ("Writing the DDP fileset and reading it back...", [&] (std::function<bool (double)> progress)
        {
            tonkori::cdimage::WavPull pull (wav);
            if (! pull.isOpen()) { written.error = "The CD image could not be read."; return false; }
            written = cdm::writeFileset (m.disc, folder, std::ref (pull), o, [&] (double p) { return progress (0.6 * p); });
            if (! written.ok()) return false;
            back = cdm::readFileset (folder, true, [&] (double p) { return progress (0.6 + 0.4 * p); });
            return back.ok();
        });
        wav.deleteFile();

        if (tonkori::progressWasCancelled() && ! (written.ok() && back.ok()))
        {
            // the unfinished fileset's files go; the folder too, if this export made it
            for (auto& f : folder.findChildFiles (juce::File::findFiles, false)) f.deleteFile();
            if (! hadFolder) folder.deleteFile();
            cancelledSo ("DDP export");
            return;
        }
        if (! written.ok())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export DDP", "The DDP fileset could not be written:\n" + written.error);
            return;
        }
        const bool same = back.ok() && back.disc == m.disc;
        juce::String text;
        text << "DDP 2.00 fileset written to\n" << folder.getFullPathName() << "\n\n" << cdm::describe (m.disc) << "\n\n";
        if (back.ok() && back.checksumsOk() && same)
            text << "Read back: the PQ code matches, and all " << (int) back.checks.size() << " files verify against their MD5 and CRC-32.\n";
        else if (! back.ok()) text << "Reading it back failed: " << back.error << "\n";
        else
        {
            if (! same) text << "Warning: the PQ code read back differs from the layout.\n";
            for (auto& c : back.checks) if (! c.ok) text << "Warning: " << c.name << " " << c.detail << "\n";
        }
        text << "The PQ sheet (PQ Sheet.html) is in the folder: open it in a browser to print or save it as PDF.";

        auto* aw = new juce::AlertWindow ("Export DDP", text, back.ok() && back.checksumsOk() && same ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon);
        aw->addButton ("Show in Finder", 1);
        aw->addButton ("Open PQ Sheet", 2);
        aw->addButton ("OK", 0, juce::KeyPress (juce::KeyPress::returnKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([folder] (int r)
        {
            if (r == 1) tonkori::reveal (folder.getChildFile ("DDPMS"));
            if (r == 2) folder.getChildFile ("PQ Sheet.html").startAsProcess();
        }), true);
        statusBar.flashMessage ("DDP exported: " + cdm::describe (m.disc));
    });
}

void MainComponent::exportCdWav()
{
    cdl::Mapped m;
    if (! checkCdLayout ("Export WAV + cue", m)) return;
    auto start = getSessionsFolder().getParentDirectory().getChildFile ("Exports");
    start.createDirectory();
    chooser = makeChooser ("Export the CD image (16-bit WAV and cue sheet)", start.getChildFile (exportName() + ".wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, m] (const juce::FileChooser& fc)
    {
        const auto wav = fc.getResult().withFileExtension ("wav");
        if (wav == juce::File() || edit == nullptr) return;
        juce::String error;
        if (! renderCdImage (m, wav, cdDitherShape(), error))
        {
            if (cancelledSo ("CD image export")) return;
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export WAV + cue", error);
            return;
        }
        const auto cue = wav.withFileExtension ("cue");
        const auto sheet = cdm::cueSheet (m.disc, wav.getFileName(), "WAVE");
        cue.replaceWithData (sheet.getData(), sheet.getSize());
        statusBar.flashMessage ("Exported " + wav.getFileName() + " and " + cue.getFileName() + ": " + cdm::describe (m.disc));
        tonkori::reveal (wav);
    });
}

void MainComponent::verifyDdp()
{
    chooser = makeChooser ("Verify a DDP fileset: choose its folder (or its DDPMS file)",
                                                   getSessionsFolder().getParentDirectory().getChildFile ("Exports"), "");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File()) return;
        cdm::ReadResult r;
        runWithProgress ("Verifying the DDP fileset...", [&] (std::function<bool (double)> progress) { r = cdm::readFileset (f, true, progress); return r.ok(); });
        if (cancelledSo ("DDP verification")) return;
        juce::String text;
        if (! r.ok()) text << "This fileset can't be used:\n" << r.error;
        else
        {
            text << r.folder.getFileName() << ": " << cdm::describe (r.disc) << "\n";
            if (r.disc.masterId.isNotEmpty()) text << "Master ID: " << r.disc.masterId << "\n";
            text << "\n";
            if (r.checks.empty()) text << "No checksum file to verify against.\n";
            for (auto& c : r.checks) text << (c.ok ? "OK    " : "FAIL  ") << c.name << "  " << c.detail << "\n";
            if (! r.warnings.empty()) text << "\n" << issueLines (r.warnings, cdm::Issue::warning, 10) << "\n";
        }
        const bool good = r.ok() && r.checksumsOk();
        juce::AlertWindow::showMessageBoxAsync (good ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                good ? "DDP verified" : "DDP check", text);
    });
}

void MainComponent::importDdp()
{
    if (edit == nullptr) return;
    chooser = makeChooser ("Import a DDP fileset: choose its folder (or its DDPMS file)",
                                                   getSessionsFolder().getParentDirectory().getChildFile ("Exports"), "");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File() || edit == nullptr) return;
        cdm::ReadResult r;
        runWithProgress ("Reading and verifying the DDP fileset...", [&] (std::function<bool (double)> progress) { r = cdm::readFileset (f, true, progress); return r.ok(); });
        if (cancelledSo ("DDP import")) return;
        if (! r.ok())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import DDP", "This fileset can't be imported:\n" + r.error);
            return;
        }
        juce::String text;
        text << cdm::describe (r.disc) << "\n";
        if (r.checks.empty()) text << "There is no checksum file to verify it against.\n";
        else if (r.checksumsOk()) text << "All " << (int) r.checks.size() << " files verify (MD5 / CRC-32).\n";
        else for (auto& c : r.checks) if (! c.ok) text << "Checksum problem: " << c.name << " " << c.detail << "\n";
        if (! r.warnings.empty()) text << "\n" << issueLines (r.warnings, cdm::Issue::warning, 6) << "\n";
        const bool replacing = ! cdl::read (*edit).tracks.empty();
        text << "\nThe audio goes on a new track at the insert marker, and the CD layout is set from the fileset's PQ code"
             << (replacing ? " (replacing the current CD tracks)." : ".");
        if (! juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Import DDP", text, "Import", "Cancel"))
            return;

        // the image as a 16-bit WAV in the session's audio folder
        const auto wav = getSessionAudioFolder().getNonexistentChildFile (r.folder.getFileName() + " (DDP)", ".wav", false);
        const auto frames = (juce::int64) r.disc.leadOut * cdm::samplesPerFrame;
        const bool copied = runWithProgress ("Importing the DDP image...", [&] (std::function<bool (double)> progress)
        {
            cdm::ImageReader in (r.image);
            juce::FileOutputStream out (wav);
            if (! in.isOpen() || ! out.openedOk()) return false;
            tonkori::cdimage::writeWavHeader (out, frames);
            std::vector<juce::int16> buf (44100 * 2);
            for (juce::int64 pos = 0; pos < frames; pos += 44100)
            {
                const int n = (int) juce::jmin ((juce::int64) 44100, frames - pos);
                if (! in.read (pos, buf.data(), n)) return false;
                for (auto& s : buf) s = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) s);
                if (! out.write (buf.data(), (size_t) n * 4)) return false;
                if (! progress ((double) (pos + n) / (double) frames)) return false;
            }
            out.flush();
            return out.getStatus().wasOk();
        });
        if (! copied)
        {
            wav.deleteFile();
            if (cancelledSo ("DDP import")) return;
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import DDP", "The image could not be copied into the session.");
            return;
        }

        edit->getUndoManager().beginNewTransaction ("Import DDP");
        const double at = view != nullptr ? view->insertMarker.inSeconds() : 0.0;
        const int n = te::getAudioTracks (*edit).size();
        edit->ensureNumberOfAudioTracks (n + 1);
        auto* track = te::getAudioTracks (*edit).getLast();
        if (track == nullptr) return;
        track->setName (r.disc.masterId.isNotEmpty() ? r.disc.masterId : r.folder.getFileName());
        const auto len = te::TimeDuration::fromSeconds ((double) frames / cdm::sampleRate);
        track->insertWaveClip (r.folder.getFileName(), wav, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at) + len }, {} }, false);

        // the layout: disc time 00:00:00 at the insert marker
        cdl::clear (*edit);
        auto root = cdl::getOrCreate (*edit);
        auto* um = &edit->getUndoManager();
        auto secs = [] (int frame) { return frame / (double) cdm::framesPerSecond; };
        if (r.disc.upc.isNotEmpty()) root.setProperty (cdl::ids::upc, r.disc.upc, um);
        if (r.disc.masterId.isNotEmpty()) root.setProperty (cdl::ids::masterId, r.disc.masterId, um);
        for (int fi = 0; fi < cdm::numFields; ++fi)
            if (r.disc.text[(size_t) fi].isNotEmpty()) root.setProperty (cdl::ids::text (fi), r.disc.text[(size_t) fi], um);
        for (size_t i = 0; i < r.disc.tracks.size(); ++i)
        {
            const auto& t = r.disc.tracks[i];
            auto st = cdl::addTrack (*edit, at + secs (t.start()), i == 0 ? juce::jmax (cdl::firstPregap, secs (t.start())) : secs (t.start() - t.first()));
            std::vector<double> idx;
            for (size_t k = 1; k < t.indexes.size(); ++k) idx.push_back (at + secs (t.indexes[k]));
            cdl::setIndexes (*edit, st, idx);
            if (t.isrc.isNotEmpty()) st.setProperty (cdl::ids::isrc, t.isrc, um);
            if (t.flags.pre) st.setProperty (cdl::ids::pre, true, um);
            if (t.flags.dcp) st.setProperty (cdl::ids::dcp, true, um);
            if (t.flags.scms) st.setProperty (cdl::ids::scms, true, um);
            if (t.flags.fourChannel) st.setProperty (cdl::ids::fourCh, true, um);
            for (int fi = 0; fi < cdm::numFields; ++fi) cdl::setText (*edit, st, fi, t.text[(size_t) fi]);
        }
        cdl::setEnd (*edit, at + secs (r.disc.leadOut));
        showCdStrip (true);
        showCdWindow();
        statusBar.flashMessage ("Imported DDP " + r.folder.getFileName() + ": " + cdm::describe (r.disc));
    });
}

void MainComponent::burnCd()
{
    if (! tonkori::cdburn::isAvailable())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Burn Audio CD", "Burning CDs works on macOS (DiscRecording).");
        return;
    }
    auto* aw = new juce::AlertWindow ("Burn Audio CD",
        "Burn a CD-R disc-at-once with the pregaps, index points, ISRC, UPC/EAN and CD-Text.\n\n"
        "Burn this session's CD layout, or a DDP fileset (checked against its checksums first)?",
        juce::MessageBoxIconType::QuestionIcon);
    aw->addButton ("This Session", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("A DDP Fileset...", 2);
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int choice)
    {
        if (choice == 0 || edit == nullptr) return;
        auto finished = [this] (juce::File temp)
        {
            return [this, temp] (bool ok, const std::string& message)
            {
                if (temp != juce::File()) temp.deleteFile();
                if (ok) statusBar.flashMessage ("CD burned");
                else if (! message.empty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Burn Audio CD", juce::String (message));
            };
        };

        if (choice == 1)
        {
            cdl::Mapped m;
            if (! checkCdLayout ("Burn Audio CD", m)) return;
            const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Tonkori CD image", ".wav", false);
            juce::String error;
            if (! renderCdImage (m, wav, cdDitherShape(), error))
            {
                if (cancelledSo ("Burn")) return;
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Burn Audio CD", error);
                return;
            }
            tonkori::cdburn::burn (burnSpec (m.disc, wav, 44, exportName() + ": " + cdm::describe (m.disc)), finished (wav));
            return;
        }

        chooser = makeChooser ("Burn a DDP fileset: choose its folder (or its DDPMS file)",
                                                       getSessionsFolder().getParentDirectory().getChildFile ("Exports"), "");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectFiles,
                              [this, finished] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            cdm::ReadResult r;
            runWithProgress ("Checking the DDP fileset...", [&] (std::function<bool (double)> progress) { r = cdm::readFileset (f, true, progress); return r.ok(); });
            if (cancelledSo ("Burn")) return;
            if (! r.ok())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Burn Audio CD", "This fileset can't be burned:\n" + r.error);
                return;
            }
            if (! r.checks.empty() && ! r.checksumsOk())
            {
                juce::String bad;
                for (auto& c : r.checks) if (! c.ok) bad << c.name << " " << c.detail << "\n";
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Burn Audio CD",
                    "The fileset doesn't match its checksums, so it isn't burned:\n" + bad);
                return;
            }
            if (cdm::hasErrors (cdm::validate (r.disc)))
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Burn Audio CD",
                    "The fileset's PQ code breaks the Red Book:\n" + issueLines (cdm::validate (r.disc), cdm::Issue::error));
                return;
            }
            tonkori::cdburn::burn (burnSpec (r.disc, r.image, 0, r.folder.getFileName() + ": " + cdm::describe (r.disc)), finished ({}));
        });
    }), true);
}
