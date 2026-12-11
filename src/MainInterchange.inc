// Included at the end of MainComponent.cpp: interchange (lane C). File > Import > CMX EDL, Final Cut XML and
// AES31 ADL; File > Export > the same lists, the AAF for Media Composer (OP-Atom MXF media) and the mix as MXF.

#include "exchange/TimelineSession.h"
#include "exchange/Edl.h"
#include "exchange/FcpXml.h"
#include "exchange/Adl.h"

namespace
{
    namespace itl = tonkori::exchange::tl;

    /** Channels and length (samples at `rate`) of a source, for the list's file entries. */
    std::pair<int, juce::int64> sourceInfoAt (const juce::File& f, int rate)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (f.existsAsFile() ? fm.createReaderFor (f) : nullptr);
        if (r == nullptr || r->sampleRate <= 0) return { 1, 0 };
        return { (int) r->numChannels, (juce::int64) std::llround ((double) r->lengthInSamples * rate / r->sampleRate) };
    }

    juce::String listMediaLines (const itl::Report& r)
    {
        juce::String text;
        if (! r.missing.isEmpty())
        {
            text << "\n\nNot found (" << r.missing.size() << "); those clips are placed offline and play once the file is where the clip expects it:\n";
            for (int i = 0; i < juce::jmin (8, r.missing.size()); ++i) text << "  " << r.missing[i] << "\n";
            if (r.missing.size() > 8) text << "  ...and " << (r.missing.size() - 8) << " more\n";
            text << "Tip: put the media in a folder beside the list and import it again.";
        }
        if (! r.notes.isEmpty())
        {
            text << "\n\nNotes:\n";
            for (int i = 0; i < juce::jmin (8, r.notes.size()); ++i) text << "  " << r.notes[i] << "\n";
        }
        return text;
    }
}

//==============================================================================
void MainComponent::importList (ListFormat f)
{
    const auto start = juce::File (props().getValue ("tkLastListFolder", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName()));
    const auto [title, pattern] = f == ListFormat::edl ? std::pair<juce::String, juce::String> { "Import a CMX EDL (Media Composer, Resolve, Premiere, conform tools)", "*.edl;*.txt" }
                                : f == ListFormat::adl ? std::pair<juce::String, juce::String> { "Import an AES31 ADL (Pyramix, SADiE, Nuendo, Fairlight)", "*.adl" }
                                                       : std::pair<juce::String, juce::String> { "Import Final Cut XML (FCP 7 XML from Premiere or Resolve, or FCPXML)", "*.xml;*.fcpxml" };
    chooser = makeChooser (title, start, pattern);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (! file.existsAsFile()) return;
                              props().setValue ("tkLastListFolder", file.getParentDirectory().getFullPathName());
                              importListFile (file);
                          });
}

void MainComponent::importListFile (const juce::File& file)
{
    namespace ex = tonkori::exchange;
    if (edit == nullptr) return;
    tonkori::safety::note ("Import list " + file.getFullPathName());
    const auto text = file.loadFileAsString();
    const int sr = engine.getDeviceManager().getSampleRate() > 0 ? juce::roundToInt (engine.getDeviceManager().getSampleRate()) : 48000;
    const int rateIndex = tonkori::tc::rateIndex (*edit, &props());

    itl::Timeline t;
    itl::Report parsed;
    bool ok = false, isEdl = false;
    if (ex::adl::looksLikeAdl (text)) ok = ex::adl::read (text, t, parsed);
    else if (ex::fcpxml::kindOf (text).isNotEmpty()) ok = ex::fcpxml::read (text, sr, t, parsed);
    else if (ex::edl::looksLikeEdl (text)) { isEdl = true; ok = ex::edl::read (text, sr, rateIndex, t, parsed); }
    else
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't import " + file.getFileName(),
                                                "It isn't a CMX EDL, a Final Cut XML or an AES31 ADL that Tonkori DAW can read.");
        return;
    }
    if (! ok)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't import " + file.getFileName(),
                                                "Tonkori DAW can't read it as " + parsed.format + ": " + parsed.error + ".");
        return;
    }

    // An empty session takes the list's frame rate and start timecode; a session with work in it keeps its own,
    // and the list lands where its timecode falls in the session
    bool sessionEmpty = true;
    for (auto* tr : te::getAudioTracks (*edit)) if (! tr->getClips().isEmpty()) sessionEmpty = false;
    itl::ImportOptions o;
    o.listFile = file;
    o.searchFolder = file.getParentDirectory();
    o.mediaFolder = tonkori::session::editFile (*edit).getParentDirectory().getChildFile (juce::File::createLegalFileName (file.getFileNameWithoutExtension()) + " (" + parsed.format + " media)");
    o.takeTimecode = sessionEmpty;
    o.sessionStartSeconds = tonkori::tc::startSeconds (*edit);

    auto importer = std::make_shared<itl::Importer> (t, o);
    const bool read = tonkori::runWithProgress ("Reading " + file.getFileName(), [importer] (std::function<bool (double)> progress)
    {
        return importer->prepare (progress);
    });
    if (edit == nullptr) return;
    if (! read)
    {
        if (importer->getReport().error == "cancelled" || tonkori::progressWasCancelled()) statusBar.flashMessage ("Import of " + file.getFileName() + " cancelled");
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't import " + file.getFileName(), importer->getReport().error);
        return;
    }

    edit->getUndoManager().beginNewTransaction ("Import " + parsed.format);
    auto r = importer->apply (*edit);
    r.format = parsed.format;
    for (auto& n : parsed.notes) r.note (n);
    r.crossfades = juce::jmax (r.crossfades, parsed.crossfades);
    if (view) view->changed();
    if (arrange) arrange->resized();
    menuItemsChanged();
    statusBar.flashMessage ("Imported " + file.getFileName() + ": " + r.summary());

    juce::String msg;
    msg << file.getFileName() << " (" << r.format << ").\n\n" << r.summary() << ".";
    const auto& rate = tonkori::tc::rate (t.rateIndex);
    msg << "\n\nTimecode: " << rate.name << " fps, starting at "
        << tonkori::tc::toString (tonkori::tc::framesFromSeconds ((double) t.startSamples / t.sampleRate, rate), rate)
        << (o.takeTimecode ? " (the session now uses it)." : " (placed at that timecode in this session).");
    if (isEdl) msg << "\nAn EDL names no frame rate: it was counted at the session's (" << rate.name << " fps). If it was made at another, set the session's timecode and import it again.";
    msg << listMediaLines (r);
    juce::AlertWindow::showMessageBoxAsync (r.missing.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon, r.format + " imported", msg);
}

//==============================================================================
void MainComponent::exportList (ListFormat f)
{
    if (edit == nullptr) return;
    int clips = 0;
    for (auto* tr : te::getAudioTracks (*edit))
        for (auto* c : tr->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) ++clips;
    if (clips == 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", "The session has no audio clips.");
        return;
    }

    juce::String title, about, ext;
    switch (f)
    {
        case ListFormat::edl:
            title = "Export CMX EDL"; ext = "edl";
            about = "A CMX 3600 edit decision list, for Media Composer, Resolve, Premiere, Pyramix and conform tools: a channel per track (A, A2...), "
                    "fades and crossfades as dissolves, clip gain as AUDIO LEVEL notes, the clip and file names. An EDL counts in frames: "
                    "clips off a frame boundary move to the nearest frame, and the export says which.";
            break;
        case ListFormat::xmeml:
            title = "Export Final Cut XML (FCP 7)"; ext = "xml";
            about = "FCP 7 XML, read by Premiere Pro, DaVinci Resolve, Pyramix and Final Cut Pro 7: a track per track, the clips with their files, "
                    "fades and crossfades as audio transitions, clip gain, muted clips, markers, the timecode. It counts in frames, as an EDL does.";
            break;
        case ListFormat::fcpxml:
            title = "Export FCPXML (Final Cut Pro)"; ext = "fcpxml";
            about = "FCPXML 1.10 for Final Cut Pro (and Resolve): each track a lane of clips under the timeline, exact to the sample, "
                    "with clip gain, fades, muted clips, markers and the timecode.";
            break;
        case ListFormat::adl:
            title = "Export AES31 ADL"; ext = "adl";
            about = "An AES31-3 audio decision list, for Pyramix, SADiE, Nuendo, Fairlight and broadcast systems: exact to the sample, "
                    "a list track per track channel, fades, clip gain and the clip names, with Broadcast WAV media.";
            break;
    }

    auto* aw = new juce::AlertWindow (title, about, juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("media", { "Copy the media into a folder beside it (Broadcast WAV)", "Use the session's files where they are" }, "Media");
    aw->getComboBoxComponent ("media")->setSelectedItemIndex (props().getIntValue ("tkListMediaRefer", 0) == 1 ? 1 : 0, juce::dontSendNotification);
    aw->addButton ("Choose File...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, f, title, ext] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const bool copy = aw->getComboBoxComponent ("media")->getSelectedItemIndex() == 0;
        props().setValue ("tkListMediaRefer", copy ? 0 : 1);
        auto start = juce::File (props().getValue ("tkLastListExportFolder", getSessionsFolder().getParentDirectory().getChildFile ("Exports").getFullPathName()));
        start.createDirectory();
        chooser = makeChooser (title, start.getChildFile (juce::File::createLegalFileName (exportName()) + "." + ext), "*." + ext);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, f, ext, copy] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file == juce::File() || edit == nullptr) return;
                                  if (! file.hasFileExtension (ext)) file = file.withFileExtension (ext);
                                  props().setValue ("tkLastListExportFolder", file.getParentDirectory().getFullPathName());
                                  exportListFile (file, f, copy);
                              });
    }), true);
}

void MainComponent::exportListFile (const juce::File& file, ListFormat f, bool copyMedia)
{
    namespace ex = tonkori::exchange;
    if (edit == nullptr) return;
    tonkori::safety::note ("Export list " + file.getFullPathName());
    const int sr = engine.getDeviceManager().getSampleRate() > 0 ? juce::roundToInt (engine.getDeviceManager().getSampleRate()) : 48000;

    itl::Report r;
    auto t = itl::snapshot (*edit, sr, &props(), r);
    t.title = exportName();
    if (t.tracks.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export", "The session has no audio clips.");
        return;
    }

    itl::MediaOptions mo;
    mo.mode = copyMedia ? itl::MediaOptions::Mode::copy : itl::MediaOptions::Mode::refer;
    mo.folder = file.getSiblingFile (file.getFileNameWithoutExtension() + " Media");
    mo.wavOnly = f == ListFormat::adl;                     // AES31 media is Broadcast WAV
    auto timeline = std::make_shared<itl::Timeline> (std::move (t));
    auto report = std::make_shared<itl::Report> (r);
    const bool ok = tonkori::runWithProgress ((copyMedia ? "Copying the media for " : "Preparing ") + file.getFileName(), [timeline, report, mo] (std::function<bool (double)> progress)
    {
        return itl::collectMedia (*timeline, mo, *report, progress);
    });
    if (! ok)
    {
        if (report->error == "cancelled" || tonkori::progressWasCancelled()) statusBar.flashMessage ("Export of " + file.getFileName() + " cancelled");
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't export " + file.getFileName(), report->error);
        return;
    }

    auto info = [sr] (const juce::File& src) { return sourceInfoAt (src, sr); };
    auto stamp = [sr] (const juce::File& src) { return itl::fileTimecodeSamples (src, sr); };
    juce::String text;
    switch (f)
    {
        case ListFormat::edl:    text = ex::edl::write (*timeline, { exportName(), stamp }, *report); break;
        case ListFormat::xmeml:  text = ex::fcpxml::writeXmeml (*timeline, { exportName(), info }, *report); break;
        case ListFormat::fcpxml: text = ex::fcpxml::writeFcpxml (*timeline, { exportName(), info }, *report); break;
        case ListFormat::adl:    text = ex::adl::write (*timeline, { exportName(), ProjectInfo::versionString, info, stamp }, *report); break;
    }
    if (! file.replaceWithText (text, false, false, f == ListFormat::edl || f == ListFormat::adl ? "\r\n" : "\n"))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't export " + file.getFileName(), "It couldn't be written (disk full, or no permission).");
        return;
    }

    statusBar.flashMessage ("Exported " + file.getFileName() + ": " + report->summary());
    juce::String msg;
    msg << report->summary() << ".\n";
    msg << (copyMedia ? "The media is in \"" + mo.folder.getFileName() + "\" beside it: keep the two together."
                      : juce::String ("The list names the session's own files, where they are.")) << "\n";
    const auto& rate = tonkori::tc::rate (timeline->rateIndex);
    msg << "Timecode " << rate.name << " from " << tonkori::tc::format (*edit, te::TimePosition()) << ", " << juce::String (sr / 1000.0, sr % 1000 == 0 ? 0 : 1) << " kHz.";
    if (f != ListFormat::fcpxml)
        msg << "\nNot yet tested in another application: try it with the system you're sending it to before relying on it.";
    msg << listMediaLines (*report);
    juce::AlertWindow::showMessageBoxAsync (report->notes.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                            "Exported " + file.getFileName(), msg);
}

//==============================================================================
void MainComponent::exportAafForMediaComposer()
{
    if (edit == nullptr) return;
    if (edit->getTransport().isRecording()) { statusBar.flashMessage ("Stop recording before exporting an AAF"); return; }
    int clips = 0;
    for (auto* tr : te::getAudioTracks (*edit))
        for (auto* c : tr->getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) ++clips;
    if (clips == 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export AAF for Media Composer", "The session has no audio clips.");
        return;
    }
    auto* aw = new juce::AlertWindow ("Export AAF for Media Composer",
        "An AAF as for Pro Tools and Pyramix (clips with their source offsets, fades and crossfades, clip gain and gain lines, mutes, "
        "track levels and pan, markers, the timecode), with the media as Media Composer keeps it: OP-Atom MXF, one file per channel, "
        "48 kHz (converted if the session runs at another rate), in \"Avid MediaFiles/MXF\" beside the AAF.\n\n"
        "In Media Composer: copy that Avid MediaFiles folder to the top level of a drive Media Composer uses (or export to the top of a drive), "
        "then import the AAF.", juce::MessageBoxIconType::NoIcon);
    aw->addButton ("Choose File...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        auto start = juce::File (props().getValue ("tkLastAafExportFolder", getSessionsFolder().getParentDirectory().getChildFile ("Exports").getFullPathName()));
        start.createDirectory();
        const auto name = juce::File::createLegalFileName (tonkori::session::editFile (*edit).getFileNameWithoutExtension());
        chooser = makeChooser ("Export AAF for Media Composer", start.getChildFile (name + ".aaf"), "*.aaf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (f == juce::File() || edit == nullptr) return;
                                  if (! f.hasFileExtension ("aaf")) f = f.withFileExtension ("aaf");
                                  props().setValue ("tkLastAafExportFolder", f.getParentDirectory().getFullPathName());
                                  exportAafFile (f, false, 48000, false, true);
                              });
    }), true);
}

//==============================================================================
void MainComponent::exportMixMxf()
{
    if (edit == nullptr) return;
    if (edit->getLength() <= te::TimeDuration())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export Mix as MXF", "The session is empty.");
        return;
    }
    auto* aw = new juce::AlertWindow ("Export Mix as MXF (OP-Atom)",
        "Renders the mix through the master bus and writes each channel as an OP-Atom MXF file (mono PCM, 48 kHz, as Media Composer and "
        "broadcast servers take it), with the session's start timecode. A session at another rate is converted to 48 kHz after the mix (140 dB SRC).",
        juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("bits", { "24-bit", "16-bit" }, "Word length");
    aw->getComboBoxComponent ("bits")->setSelectedItemIndex (props().getIntValue ("tkMxfBits", 24) == 16 ? 1 : 0, juce::dontSendNotification);
    aw->addComboBox ("dither", tonkori::dither::shapeNames(), "Dither");
    aw->getComboBoxComponent ("dither")->setSelectedItemIndex (props().getIntValue ("tkExportDither", 1), juce::dontSendNotification);
    aw->addButton ("Choose File...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        props().setValue ("tkMxfBits", aw->getComboBoxComponent ("bits")->getSelectedItemIndex() == 1 ? 16 : 24);
        props().setValue ("tkExportDither", aw->getComboBoxComponent ("dither")->getSelectedItemIndex());
        auto start = getSessionsFolder().getParentDirectory().getChildFile ("Exports");
        start.createDirectory();
        chooser = makeChooser ("Export mix as MXF", start.getChildFile (juce::File::createLegalFileName (exportName()) + ".mxf"), "*.mxf");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f == juce::File() || edit == nullptr) return;
                                  exportMixMxfTo (f.getParentDirectory(), f.getFileNameWithoutExtension());
                              });
    }), true);
}

void MainComponent::exportMixMxfTo (const juce::File& folder, const juce::String& name)
{
    namespace mx = tonkori::exchange::mxf;
    if (edit == nullptr) return;
    tonkori::safety::note ("Export mix as MXF " + folder.getChildFile (name).getFullPathName());
    const int bits = props().getIntValue ("tkMxfBits", 24) == 16 ? 16 : 24;
    const auto shape = (tonkori::dither::Shape) juce::jlimit (0, 5, props().getIntValue ("tkExportDither", 1));
    const double sessionRate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
    const te::TimeRange range = view && view->timeSelection.has_value() ? *view->timeSelection
                                                                        : te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
    folder.createDirectory();
    const auto temp = folder.getChildFile ("." + name + ".mix-render.wav");
    auto rendered = renderRange (range, temp, bits, te::getAllTracks (*edit), true, shape, std::abs (sessionRate - 48000.0) > 0.5 ? 48000 : 0);
    if (! rendered.existsAsFile())
    {
        statusBar.flashMessage (tonkori::progressWasCancelled() ? "Export cancelled: no file written" : "Export failed");
        return;
    }
    int channels = 1;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> rd { fm.createReaderFor (rendered) }) channels = (int) rd->numChannels;
    }
    const auto& rate = tonkori::tc::rateOf (*edit, &props());
    const auto tcText = tonkori::tc::toString (tonkori::tc::framesFromSeconds (tonkori::tc::startSeconds (*edit) + range.getStart().inSeconds(), rate), rate);
    juce::Array<juce::File> written;
    juce::Result result = juce::Result::ok();
    const bool finished = tonkori::runWithProgress ("Writing MXF...", [&] (std::function<bool (double)> progress)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto suffix = channels == 1 ? juce::String() : channels == 2 ? juce::String (ch == 0 ? " L" : " R") : " A" + juce::String (ch + 1);
            const auto out = folder.getChildFile (name + suffix + ".mxf");
            mx::Written w;
            result = mx::writeOpAtom (rendered, ch, out, name + suffix, tcText, rate.num, rate.den, bits, w,
                                      [&] (double p) { return progress ((ch + p) / channels); });
            if (result.failed()) return false;
            written.add (out);
        }
        return true;
    });
    rendered.deleteFile();
    if (! finished)
    {
        for (auto& w : written) w.deleteFile();
        if (tonkori::progressWasCancelled()) statusBar.flashMessage ("Export cancelled: no file written");
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", result.getErrorMessage());
        return;
    }
    statusBar.flashMessage ("Exported the mix as " + juce::String (written.size()) + " OP-Atom MXF file" + (written.size() == 1 ? "" : "s") + " (48 kHz, "
                            + juce::String (bits) + "-bit, from " + tcText + ")");
}
