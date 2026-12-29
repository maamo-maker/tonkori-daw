// Included by MainComponent.cpp. Tonkori Immersive, phase 7 (Build 55, lane C): File > Import > Import ADM BW64...
// and File > Export > Export ADM BW64.... The format is immersive/Adm.h; the scene glue is immersive/AdmSession.h.

#include "immersive/AdmSession.h"

void MainComponent::importAdm()
{
    if (edit == nullptr) return;
    chooser = makeChooser ("Import an ADM BW64 file (Tonkori Immersive)", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.bw64");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult().existsAsFile()) safe->importAdmFile (fc.getResult());
                          });
}

void MainComponent::importAdmFile (const juce::File& f)
{
    namespace adm = tonkori::immersive::adm;
    if (edit == nullptr) return;
    adm::Document d;
    adm::Report r;
    tonkori::AudioPull audio;                       // read and written a stretch at a time: a film's is 100 GB and more
    if (! adm::openFile (f, d, &audio, r)) { statusBar.flashMessage ("Could not import " + f.getFileName() + ": " + r.error); return; }
    adm::SceneFiles files;
    const auto folder = tonkori::consolidate::audioFolder (*edit);
    runLong ("Importing " + f.getFileName(), audio.seconds(), [&] (const std::function<bool (double)>& progress) { files = adm::writeSceneFiles (d, audio, folder, f.getFileNameWithoutExtension(), progress); });
    if (edit == nullptr) return;
    if (files.cancelled) { statusBar.flashMessage ("Import cancelled: nothing was added to the session"); return; }
    edit->getUndoManager().beginNewTransaction ("Import ADM BW64");
    adm::Report placed;
    const int n = adm::toScene (*edit, d, files, insertMarker(), placed);
    for (auto& x : placed.remarks) r.remarks.add (x);
    statusBar.flashMessage ("Imported " + juce::String (n) + (n == 1 ? " track" : " tracks") + " from " + f.getFileName() + " (" + r.summary() + ")");
}

void MainComponent::exportAdm()
{
    if (edit == nullptr) return;
    const auto current = tonkori::session::editFile (*edit);
    chooser = makeChooser ("Export ADM BW64 (Tonkori Immersive)", current.getSiblingFile (current.getFileNameWithoutExtension() + " ADM.wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<MainComponent> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File()) safe->exportAdmTo (fc.getResult());
                          });
}

void MainComponent::exportAdmTo (juce::File f)
{
    namespace adm = tonkori::immersive::adm;
    if (edit == nullptr) return;
    if (! f.hasFileExtension ("wav;bw64")) f = f.withFileExtension ("wav");
    adm::Document d;
    adm::Report r, w;
    tonkori::AudioPull audio;
    if (! adm::fromScene (*edit, 48000.0, d, audio, r)) { statusBar.flashMessage ("Nothing to export as ADM: " + r.error); return; }
    bool ok = false;
    runLong ("Export ADM: writing " + f.getFileName(), audio.seconds(), [&] (const std::function<bool (double)>& progress) { ok = adm::writeFile (d, audio, 24, f, w, progress); });
    if (! ok && w.error == "cancelled") { statusBar.flashMessage ("ADM export cancelled: the unfinished file was removed"); return; }
    if (! ok) { statusBar.flashMessage ("Could not write " + f.getFileName() + ": " + w.error); return; }
    for (auto& x : r.remarks) w.remarks.add (x);
    statusBar.flashMessage ("ADM BW64 written: " + f.getFileName() + ", 48 kHz 24-bit (" + w.summary() + ")");
}
