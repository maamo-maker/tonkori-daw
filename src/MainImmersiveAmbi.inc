// Included by MainComponent.cpp. Tonkori Immersive, phase 9 in the session (Build 55, main line):
// Track > Tonkori Immersive > Make Ambisonic Bed, File > Import > Import B-format (ambiX or FuMa)... and
// File > Export > Export B-format.... The engine side is src/immersive/AmbisonicBed.h and BFormatSession.h.

#include "immersive/BFormatSession.h"

namespace
{
    /** The channel count of a track's audio: its first audio clip's file. */
    int trackChannels (te::AudioTrack& t)
    {
        for (auto* c : t.getClips())
            if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                if (auto info = w->getAudioFile().getInfo(); info.numChannels > 0) return info.numChannels;
        return 0;
    }

    /** A long step of B-format or ADM work: behind a progress window with Cancel from a minute and a half of audio on. */
    void runLong (const juce::String& title, double seconds, const std::function<void (const std::function<bool (double)>&)>& work)
    {
        tonkori::runListening (title, seconds, [&work] (std::function<bool (double)> progress) { work (progress); return true; });
    }

    double secondsOf (const juce::File& f)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        return r != nullptr && r->sampleRate > 0 ? (double) r->lengthInSamples / r->sampleRate : 0.0;
    }
}

void MainComponent::makeImmersiveAmbisonicBed()
{
    if (edit == nullptr) return;
    auto& um = edit->getUndoManager();
    um.beginNewTransaction ("Make Ambisonic Bed");
    int n = 0;
    juce::String refused;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ! (bool) at->state.getProperty (ie::busProp, false))
        {
            juce::String err;
            const int channels = trackChannels (*at);
            if (const int o = tonkori::immersive::ambi::orderForChannels (channels); o < 1 || o > tonkori::immersive::ambi::maxOrder)
            {
                refused = "\"" + at->getName() + "\": an ambisonic bed needs 4, 9 or 16 channels (ambiX of order 1, 2 or 3); its audio has " + juce::String (channels) + ".";
                continue;
            }
            if (auto* old = ie::rendererOn<ie::ObjectPlugin> (*at)) { old->deleteFromParent(); tonkori::immersive::scene::remove (*edit, at->itemID, &um); }
            if (auto* old = ie::rendererOn<ie::BedPlugin> (*at))    { old->deleteFromParent(); tonkori::immersive::scene::remove (*edit, at->itemID, &um); }
            if (ie::makeAmbisonicBed (*edit, *at, channels, &um, err) != nullptr) ++n;
            else refused = err;
        }
    if (n == 0) { statusBar.flashMessage (refused.isNotEmpty() ? refused : juce::String ("Select a track of ambiX (4, 9 or 16 channels) to make an ambisonic bed")); return; }
    edit->restartPlayback();
    statusBar.flashMessage (juce::String (n) + (n == 1 ? " ambisonic bed" : " ambisonic beds") + ", decoded to " + tonkori::immersive::scene::outputLayout (*edit).name
                            + " on the speaker bus" + (refused.isNotEmpty() ? ". " + refused : juce::String()));
    if (view) view->changed();
}

void MainComponent::importBFormat()
{
    if (edit == nullptr) return;
    chooser = makeChooser ("Import a B-format file (ambiX .wav or FuMa .amb, order 1 to 3)", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.amb");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult().existsAsFile()) safe->importBFormatFile (fc.getResult());
                          });
}

void MainComponent::importBFormatFile (const juce::File& f)
{
    namespace bf = tonkori::immersive::bformat;
    if (edit == nullptr) return;
    bf::Reader in;
    juce::String unread;
    const double seconds = bf::open (f, in, unread) ? in.audio.seconds() : 0.0;
    in = {};
    bf::Copied copied;
    const auto folder = tonkori::consolidate::audioFolder (*edit);
    runLong ("Importing " + f.getFileName(), seconds, [&] (const std::function<bool (double)>& progress) { copied = bf::copyIn (f, folder, progress); });
    if (edit == nullptr) return;
    if (copied.error == "cancelled") { statusBar.flashMessage ("Import cancelled: nothing was added to the session"); return; }
    edit->getUndoManager().beginNewTransaction ("Import B-format");
    const auto r = bf::place (*edit, copied, f.getFileNameWithoutExtension(), insertMarker(), &edit->getUndoManager());
    if (r.track == nullptr) { statusBar.flashMessage ("Could not import " + r.error); return; }
    edit->restartPlayback();
    if (auto* bed = ie::rendererOn<ie::AmbisonicBedPlugin> (*r.track))
        statusBar.flashMessage ("Imported " + f.getFileName() + " as an ambisonic bed of order " + juce::String (bed->order.get()) + ", decoded to "
                                + tonkori::immersive::scene::outputLayout (*edit).name + " on the speaker bus");
    if (view) view->changed();
}

void MainComponent::exportBFormat()
{
    if (edit == nullptr) return;
    te::AudioTrack* selectedAmbi = nullptr;
    for (auto* t : getSelectedTracks())
        if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ie::rendererOn<ie::AmbisonicBedPlugin> (*at) != nullptr) { selectedAmbi = at; break; }

    const bool hasRange = view && view->timeSelection.has_value();
    auto* aw = new juce::AlertWindow ("Export B-format",
                                      "The scene: the speaker bus rendered to 22.2 and each speaker encoded from its direction (the monitor and LFE left out), "
                                      + juce::String (hasRange ? "over the time selection." : "over the whole session.")
                                      + "\nAn ambisonic track: its own audio as it is, from the session's start.", juce::MessageBoxIconType::NoIcon);
    juce::StringArray sources { "The scene (the speaker bus)" };
    if (selectedAmbi != nullptr) sources.add ("The selected ambisonic track (" + selectedAmbi->getName() + ")");
    aw->addComboBox ("source", sources, "Source");
    aw->addComboBox ("order", { "Third order (16 channels)", "Second order (9 channels)", "First order (4 channels)" }, "Order (the scene)");
    aw->addComboBox ("format", { "ambiX (.wav: ACN, SN3D)", "FuMa (.amb)" }, "Format");
    aw->getComboBoxComponent ("format")->setSelectedItemIndex (juce::jlimit (0, 1, props().getIntValue ("tkBFormatFormat", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("source")->onChange = [aw] { aw->getComboBoxComponent ("order")->setEnabled (aw->getComboBoxComponent ("source")->getSelectedItemIndex() == 0); };
    aw->addButton ("Choose File...", 1, KP (KP::returnKey));
    aw->addButton ("Cancel", 0, KP (KP::escapeKey));

    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const bool scene = aw->getComboBoxComponent ("source")->getSelectedItemIndex() == 0;
        const int order = 3 - juce::jlimit (0, 2, aw->getComboBoxComponent ("order")->getSelectedItemIndex());
        const bool fuma = aw->getComboBoxComponent ("format")->getSelectedItemIndex() == 1;
        props().setValue ("tkBFormatFormat", fuma ? 1 : 0);
        const auto current = tonkori::session::editFile (*edit);
        chooser = makeChooser ("Export B-format", current.getSiblingFile (current.getFileNameWithoutExtension() + (fuma ? " B-format.amb" : " ambiX.wav")), fuma ? "*.amb" : "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe = juce::Component::SafePointer<MainComponent> (this), scene, order, fuma] (const juce::FileChooser& fc)
                              {
                                  if (safe != nullptr && fc.getResult() != juce::File()) safe->exportBFormatTo (fc.getResult(), scene, order, fuma);
                              });
    }), true);
}

void MainComponent::exportBFormatTo (juce::File f, bool scene, int order, bool fuma)
{
    namespace bf = tonkori::immersive::bformat;
    if (edit == nullptr) return;
    f = f.withFileExtension (fuma ? "amb" : "wav");
    const auto format = fuma ? bf::Format::fuma : bf::Format::ambiX;
    juce::String error;
    if (scene)
    {
        const te::TimeRange range = view && view->timeSelection ? *view->timeSelection
                                                                : te::TimeRange (te::TimePosition(), te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
        const double rate = engine.getDeviceManager().getSampleRate() > 0 ? engine.getDeviceManager().getSampleRate() : 48000.0;
        error = bf::exportScene (*edit, f, order, format, range, rate, runLong);
    }
    else
    {
        te::AudioTrack* track = nullptr;
        for (auto* t : getSelectedTracks())
            if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ie::rendererOn<ie::AmbisonicBedPlugin> (*at) != nullptr) { track = at; break; }
        error = track != nullptr ? bf::exportTrack (*edit, *track, f, format, runLong) : juce::String ("Select the ambisonic track to export.");
    }
    if (error == "cancelled") { statusBar.flashMessage ("Export B-format cancelled: the unfinished file was removed"); return; }
    if (error.isNotEmpty()) { statusBar.flashMessage ("Export B-format: " + error); return; }
    bf::Reader back;
    juce::String readError;
    const bool read = bf::open (f, back, readError);
    statusBar.flashMessage ("B-format written: " + f.getFileName() + (read ? ", " + back.source + " order " + juce::String (back.order) + ", "
                                                                                 + juce::String (back.audio.channels) + " channels" : juce::String()));
}

//==============================================================================
// File > Convert to Ambisonics (Build 57, main line): mono or stereo files become ambiX or FuMa of order 1 to 3, next to
// the originals or into the session as ambisonic beds. The work is tonkori::immersive::convert (AmbiConvert.h).
void MainComponent::convertToAmbisonics()
{
    chooser = makeChooser ("Convert to Ambisonics: choose mono or stereo files", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                           "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.caf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              juce::Array<juce::File> files;
                              for (auto& f : fc.getResults()) if (f.existsAsFile()) files.add (f);
                              if (safe != nullptr && ! files.isEmpty()) safe->convertToAmbisonicsFiles (files);
                          });
}

void MainComponent::convertToAmbisonicsFiles (juce::Array<juce::File> files)
{
    namespace ic = tonkori::immersive::convert;
    int mono = 0, stereo = 0;
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (auto& f : files)
            if (std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f)); r != nullptr)
            {
                if (r->numChannels == 1) ++mono;
                else if (r->numChannels == 2) ++stereo;
            }
    }
    auto* aw = new juce::AlertWindow ("Convert to Ambisonics",
                                      juce::String (files.size()) + (files.size() == 1 ? " file" : " files") + " (" + juce::String (mono) + " mono, " + juce::String (stereo)
                                          + " stereo). Azimuth is in degrees, positive to the left; elevation positive up.\n"
                                          "A mono file becomes one source at its direction; a stereo file, left and right at the width chosen.",
                                      juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("order", { "Third order (16 channels)", "Second order (9 channels)", "First order (4 channels)" }, "Order");
    aw->addComboBox ("format", { "ambiX (.wav: ACN, SN3D)", "FuMa (.amb)" }, "Format");
    aw->addTextEditor ("az", props().getValue ("tkConvAz", "0"), "Mono: azimuth");
    aw->addTextEditor ("el", props().getValue ("tkConvEl", "0"), "Mono: elevation");
    aw->addComboBox ("width", { "Stereo pair: 30 degrees each side", "45 degrees each side", "Hard left and right: 90 degrees", "Custom width (below)" }, "Stereo: width");
    aw->addTextEditor ("custom", props().getValue ("tkConvWidth", "60"), "Stereo: custom width");
    aw->addTextEditor ("height", props().getValue ("tkConvHeight", "0"), "Stereo: height");
    juce::StringArray dest { "Next to the originals" };
    if (edit != nullptr) dest.add ("Into this session, as ambisonic beds (ambiX)");
    aw->addComboBox ("dest", dest, "Put them");
    aw->getComboBoxComponent ("order")->setSelectedItemIndex (juce::jlimit (0, 2, props().getIntValue ("tkConvOrder", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("format")->setSelectedItemIndex (juce::jlimit (0, 1, props().getIntValue ("tkBFormatFormat", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("width")->setSelectedItemIndex (juce::jlimit (0, 3, props().getIntValue ("tkConvWidthChoice", 0)), juce::dontSendNotification);
    aw->getComboBoxComponent ("dest")->setSelectedItemIndex (juce::jlimit (0, dest.size() - 1, props().getIntValue ("tkConvDest", 0)), juce::dontSendNotification);
    auto formatFollows = [aw]
    {
        const bool session = aw->getComboBoxComponent ("dest")->getSelectedItemIndex() == 1;
        aw->getComboBoxComponent ("format")->setEnabled (! session);
    };
    aw->getComboBoxComponent ("dest")->onChange = formatFollows;
    formatFollows();
    aw->addButton ("Convert", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, files] (int r)
    {
        if (r == 0) return;
        ic::Options o;
        const int orderChoice = aw->getComboBoxComponent ("order")->getSelectedItemIndex();
        o.order = 3 - juce::jlimit (0, 2, orderChoice);
        const bool fuma = aw->getComboBoxComponent ("format")->getSelectedItemIndex() == 1;
        o.format = fuma ? tonkori::immersive::bformat::Format::fuma : tonkori::immersive::bformat::Format::ambiX;
        auto num = [aw] (const char* id, double lo, double hi) { return juce::jlimit (lo, hi, aw->getTextEditorContents (id).retainCharacters ("-0123456789.").getDoubleValue()); };
        o.azimuth = num ("az", -180.0, 180.0);
        o.elevation = num ("el", -90.0, 90.0);
        const int widthChoice = aw->getComboBoxComponent ("width")->getSelectedItemIndex();
        const double widths[] { 30.0, 45.0, 90.0 };
        o.spread = widthChoice >= 0 && widthChoice < 3 ? widths[widthChoice] : num ("custom", 0.0, 180.0);
        o.height = num ("height", -90.0, 90.0);
        const bool intoSession = aw->getComboBoxComponent ("dest")->getSelectedItemIndex() == 1 && edit != nullptr;

        props().setValue ("tkConvOrder", orderChoice);
        props().setValue ("tkBFormatFormat", fuma ? 1 : 0);
        props().setValue ("tkConvAz", juce::String (o.azimuth));
        props().setValue ("tkConvEl", juce::String (o.elevation));
        props().setValue ("tkConvWidthChoice", widthChoice);
        props().setValue ("tkConvWidth", aw->getTextEditorContents ("custom"));
        props().setValue ("tkConvHeight", juce::String (o.height));
        props().setValue ("tkConvDest", intoSession ? 1 : 0);

        // the files first, all behind one window when they are long; then the tracks, in one step of Undo
        juce::StringArray refused;
        int done = 0;
        bool stopped = false;
        double seconds = 0;
        for (auto& f : files) seconds += secondsOf (f);
        if (intoSession) o.format = tonkori::immersive::bformat::Format::ambiX;
        const auto beside = intoSession ? tonkori::consolidate::audioFolder (*edit) : juce::File();
        std::vector<ic::Result> made;
        runLong ("Converting to ambisonics", seconds, [&] (const std::function<bool (double)>& progress)
        {
            for (int i = 0; i < files.size() && ! stopped; ++i)
            {
                made.push_back (ic::convertFile (files[i], intoSession ? beside : files[i].getParentDirectory(), o,
                                                 progress ? [&progress, i, n = files.size()] (double p) { return progress ((i + p) / n); } : std::function<bool (double)>()));
                stopped = made.back().error == "cancelled";
            }
        });
        if (stopped) made.pop_back();
        if (intoSession && edit != nullptr)
        {
            edit->getUndoManager().beginNewTransaction ("Convert to Ambisonics");
            for (size_t i = 0; i < made.size(); ++i)
            {
                const auto res = ic::placeInSession (*edit, made[i], files[(int) i], insertMarker(), &edit->getUndoManager());
                if (res.track == nullptr) refused.add (res.error); else ++done;
            }
            edit->restartPlayback();
            if (view) view->changed();
        }
        else
            for (auto& res : made) if (res.error.isNotEmpty()) refused.add (res.error); else ++done;
        const juce::String orders[] { "", "first-order", "second-order", "third-order" };
        juce::String msg = "Converted " + juce::String (done) + (done == 1 ? " file" : " files") + " to " + orders[o.order] + " "
                           + (intoSession ? juce::String ("ambiX, as ambisonic beds in the session") : (fuma ? juce::String ("FuMa") : juce::String ("ambiX")) + " next to the originals");
        if (stopped) msg << ". Cancelled: the rest was left";
        if (! refused.isEmpty()) msg << ". Not converted: " << refused.joinIntoString ("; ");
        statusBar.flashMessage (msg);
    }), true);
}
