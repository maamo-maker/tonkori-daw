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
    edit->getUndoManager().beginNewTransaction ("Import B-format");
    const auto r = bf::importFile (*edit, f, insertMarker(), tonkori::consolidate::audioFolder (*edit), &edit->getUndoManager());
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
        error = bf::exportScene (*edit, f, order, format, range, rate);
    }
    else
    {
        te::AudioTrack* track = nullptr;
        for (auto* t : getSelectedTracks())
            if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ie::rendererOn<ie::AmbisonicBedPlugin> (*at) != nullptr) { track = at; break; }
        error = track != nullptr ? bf::exportTrack (*edit, *track, f, format) : juce::String ("Select the ambisonic track to export.");
    }
    if (error.isNotEmpty()) { statusBar.flashMessage ("Export B-format: " + error); return; }
    bf::File back;
    juce::String readError;
    const bool read = bf::read (f, back, readError);
    statusBar.flashMessage ("B-format written: " + f.getFileName() + (read ? ", " + back.source + " order " + juce::String (back.order) + ", "
                                                                                 + juce::String (back.audio.getNumChannels()) + " channels" : juce::String()));
}
