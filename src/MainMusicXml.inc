// Included by MainComponent.cpp. Build 52, MusicXML (lane C): File > Import > Import MusicXML... and
// File > Export > Export MusicXML.... The format and the session glue are in midi/MusicXml.h and
// midi/MusicXmlSession.h; this is only the menu side.

#include "midi/MusicXmlSession.h"

void MainComponent::importMusicXml()
{
    if (edit == nullptr) return;
    chooser = makeChooser ("Import a MusicXML score", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.musicxml;*.mxl;*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult().existsAsFile()) safe->importMusicXmlFile (fc.getResult());
                          });
}

void MainComponent::importMusicXmlFile (const juce::File& f)
{
    namespace mx = tonkori::musicxml;
    if (edit == nullptr) return;
    mx::Score score;
    mx::Report read;
    if (! mx::readFile (f, score, read)) { statusBar.flashMessage ("Could not import " + f.getFileName() + ": " + read.error); return; }
    if (score.numNotes() == 0) { statusBar.flashMessage ("No notes found in " + f.getFileName()); return; }
    bool empty = true;
    for (auto* t : te::getAudioTracks (*edit)) empty = empty && t->getClips().isEmpty();
    edit->getUndoManager().beginNewTransaction ("Import MusicXML");
    mx::Report placed;
    const int n = mx::place (*edit, score, insertMarker(), empty, [this] (te::AudioTrack& t)
    {
        if (auto p = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) t.pluginList.insertPlugin (p, 0, nullptr);
    }, placed);
    for (auto& r : placed.remarks) read.remarks.add (r);
    statusBar.flashMessage ("Imported " + juce::String (n) + (n == 1 ? " track" : " tracks") + " from " + f.getFileName()
                            + (empty ? ", with its tempo and metres" : "") + " (" + read.summary() + ")");
}

void MainComponent::exportMusicXml()
{
    if (edit == nullptr) return;
    const auto current = tonkori::session::editFile (*edit);
    chooser = makeChooser ("Export MusicXML (.musicxml, or .mxl compressed)", current.getSiblingFile (current.getFileNameWithoutExtension() + ".musicxml"), "*.musicxml;*.mxl");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File()) safe->exportMusicXmlTo (fc.getResult());
                          });
}

void MainComponent::exportMusicXmlTo (juce::File f)
{
    namespace mx = tonkori::musicxml;
    if (edit == nullptr) return;
    if (! f.hasFileExtension ("musicxml;mxl")) f = f.withFileExtension ("musicxml");
    // the tracks of the selected MIDI clips, else every track with a MIDI clip (as Export MIDI File)
    juce::Array<te::AudioTrack*> tracks;
    for (auto* c : selectionManager.getSelectedObjects().getItemsOfType<te::MidiClip>())
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack())) tracks.addIfNotAlreadyThere (t);
    if (tracks.isEmpty())
        for (auto* t : te::getAudioTracks (*edit))
            for (auto* c : t->getClips()) if (dynamic_cast<te::MidiClip*> (c) != nullptr) { tracks.addIfNotAlreadyThere (t); break; }
    if (tracks.isEmpty()) { statusBar.flashMessage ("There is no MIDI to export"); return; }
    mx::Report snap, wrote;
    const auto score = mx::snapshot (*edit, tracks, snap);
    if (score.numNotes() == 0) { statusBar.flashMessage ("The MIDI clips hold no notes to export"); return; }
    if (! mx::writeFile (score, f, wrote)) { statusBar.flashMessage ("Could not write " + f.getFileName() + ": " + wrote.error); return; }
    for (auto& r : snap.remarks) wrote.remarks.add (r);
    statusBar.flashMessage ("MusicXML written: " + f.getFileName() + " (" + wrote.summary() + ")");
}
