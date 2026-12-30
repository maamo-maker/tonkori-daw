// Included by MainComponent.cpp. Window > Shared Project: the stems of a song that several people make, each in its maker's
// name, in a private GitHub repository (shared/SharedProject.h; the window: ui/SharedProjectWindow.h). What this file does is the
// session's side: which repository the session belongs to, rendering stems to deliver, and bringing one in.

#include "ui/SharedProjectWindow.h"
#include "engine/Audition.h"
#include "../tests/SharedHub.h"             // the robot's own GitHub (src/testing/RobotShared.inc)

namespace
{
    // on the session, its tracks and its clips
    const juce::Identifier sharedRepo ("tkSharedProject"), sharedPart ("tkSharedPart"), sharedStem ("tkSharedStem"), sharedBy ("tkSharedBy");
}

void MainComponent::showSharedProject()
{
    if (hideIfShowing (sharedProjectWindow.get())) return;
    if (sharedProjectWindow == nullptr)
    {
        tonkori::ui::SharedProjectPanel::Hooks h;
        h.repository = [this] { return edit != nullptr ? edit->state.getProperty (sharedRepo).toString() : juce::String(); };
        h.setRepository = [this] (const juce::String& r)
        {
            if (edit == nullptr) return;
            if (r.isEmpty()) edit->state.removeProperty (sharedRepo, nullptr); else edit->state.setProperty (sharedRepo, r, nullptr);
            edit->markAsChanged();
        };
        h.sessionName = [this] { return edit != nullptr ? tonkori::session::editFile (*edit).getFileNameWithoutExtension() : juce::String(); };
        h.tempoMark = [this] { return edit != nullptr ? tonkori::shared::tempoMark (*edit) : juce::String(); };
        h.inSession = [this] (const juce::String& id)
        {
            if (edit != nullptr)
                for (auto* t : te::getAudioTracks (*edit)) for (auto* c : t->getClips()) if (c->state.getProperty (sharedStem).toString() == id) return true;
            return false;
        };
        h.chooseStems = [this] (std::function<void (std::vector<tonkori::shared::Outgoing>, juce::String)> then) { chooseSharedStems (std::move (then)); };
        h.bringIn = [this] (const tonkori::shared::Stem& s, int version, const juce::File& f) { bringInSharedStem (s, version, f); };
        h.listen = [this] (const juce::File& f)
        {
            if (sharedAudition == nullptr) sharedAudition = std::make_unique<tonkori::Audition> (engine.getDeviceManager().deviceManager, engine.getAudioFileFormatManager().readFormatManager);
            return sharedAudition->play (f);
        };
        h.stopListening = [this] { if (sharedAudition != nullptr) sharedAudition->stop(); };
        h.audioFolder = [this]
        {
            const auto file = edit != nullptr ? tonkori::session::editFile (*edit) : juce::File();
            return (file != juce::File() ? file.getParentDirectory() : juce::File::getSpecialLocation (juce::File::tempDirectory)).getChildFile ("Shared Stems");
        };
        h.cacheFolder = [this] { return props().getFile().getParentDirectory().getChildFile ("Shared Projects"); };
        h.playhead = [this] { return edit == nullptr ? 0.0 : (edit->getTransport().isPlaying() ? edit->getTransport().getPosition() : insertMarker()).inSeconds(); };
        h.goTo = [this] (double s) { locateLive (te::TimePosition::fromSeconds (s)); if (arrange) arrange->showTime (insertMarker()); };
        h.openPage = [this] (const juce::String& a) { juce::String no; if (! tonkori::net::browse (a, no) && no.isNotEmpty()) statusBar.flashMessage (no); };
        sharedProjectWindow = std::make_unique<ToolWindow> ("Shared Project", new tonkori::ui::SharedProjectPanel (h), true, commandManager.getKeyMappings());
    }
    sharedProjectWindow->setVisible (true);
    sharedProjectWindow->toFront (true);
}

/** Asks which tracks and what was done, renders them from the session's start, and hands them over. */
void MainComponent::chooseSharedStems (std::function<void (std::vector<tonkori::shared::Outgoing>, juce::String)> then)
{
    if (edit == nullptr) return;
    if (edit->getLength() <= te::TimeDuration()) { statusBar.flashMessage ("The session is empty: there is nothing to deliver"); return; }
    const int selected = getSelectedTracks().size();
    auto* aw = new juce::AlertWindow ("Deliver Stems", "A file for each track, with its inserts and its fader, from the start of the session to its end. "
                                      "Everyone in the project can then hear them. The session itself is not sent.", juce::MessageBoxIconType::NoIcon);
    aw->addComboBox ("which", { "The selected tracks" + juce::String (selected > 0 ? " (" + juce::String (selected) + ")" : juce::String()), "Every audio and MIDI track" }, "Tracks");
    aw->getComboBoxComponent ("which")->setSelectedItemIndex (selected > 0 ? 0 : 1, juce::dontSendNotification);
    aw->addTextEditor ("role", props().getValue ("tkSharedRole"), "What you did (played it, mixed it...)");
    aw->addTextEditor ("note", {}, "A note for the others");
    aw->addButton ("Deliver", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    tonkori::ui::roomForButtons (*aw);
    aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, then] (int r)
    {
        if (r == 0 || edit == nullptr) return;
        const bool all = aw->getComboBoxComponent ("which")->getSelectedItemIndex() == 1;
        const auto role = aw->getTextEditorContents ("role").trim(), note = aw->getTextEditorContents ("note").trim();
        props().setValue ("tkSharedRole", role);
        juce::Array<te::Selectable::WeakRef> tracks;
        for (auto* t : te::getAudioTracks (*edit))
            if (t != tonkori::solo::listenBus (*edit) && ! tonkori::launcher::isSketchTrack (*t) && (all ? ! tonkori::routing::isBus (*t) && t->getClips().size() > 0 : getSelectedTracks().contains (t))) tracks.add (t);
        if (tracks.isEmpty()) { statusBar.flashMessage (all ? "No track has anything on it" : "Select the tracks to deliver"); return; }
        const te::TimeRange range (te::TimePosition(), te::TimePosition::fromSeconds (edit->getLength().inSeconds()));
        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonkori stems " + juce::Uuid().toString().substring (0, 8));
        folder.createDirectory();
        std::vector<tonkori::shared::Outgoing> out;
        const auto mark = tonkori::shared::tempoMark (*edit);
        for (auto& ref : tracks)
        {
            auto* t = dynamic_cast<te::AudioTrack*> (ref.get());
            if (t == nullptr || &t->edit != edit.get()) continue;
            tonkori::shared::Outgoing o;
            // (a track that came from the project is that part still, whatever it was named here)
            const auto part = t->state.getProperty (sharedPart).toString();
            o.about.part = part.isNotEmpty() ? part : t->getName().trim();
            o.about.role = role;
            o.about.tempo = mark;
            o.audio = renderRange (range, folder.getChildFile (juce::String ((int) out.size() + 1).paddedLeft ('0', 2) + ".wav"), 24, { t }, false, tonkori::dither::Shape::flat);
            if (tonkori::progressWasCancelled()) { folder.deleteRecursively(); statusBar.flashMessage ("Stopped: nothing was delivered"); return; }
            if (o.audio.existsAsFile()) out.push_back (o);
        }
        if (out.empty()) { folder.deleteRecursively(); statusBar.flashMessage ("The stems could not be rendered"); return; }
        then (std::move (out), note);
    }), true);
}

/** A stem on the track of its part: the track it came to before, whose clip it takes the place of, or a new one with its maker's
    name on it. One step of Undo. */
void MainComponent::bringInSharedStem (const tonkori::shared::Stem& s, int version, const juce::File& f)
{
    if (edit == nullptr) return;
    edit->getUndoManager().beginNewTransaction ("Bring In Stem");
    auto& um = edit->getUndoManager();
    te::AudioTrack* track = nullptr;
    for (auto* t : te::getAudioTracks (*edit)) if (t->state.getProperty (sharedPart).toString() == s.part) { track = t; break; }
    const auto who = s.byName.isNotEmpty() ? s.byName : s.by;
    if (track == nullptr)
    {
        auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (*edit).getLast()), nullptr);
        if (t == nullptr) return;
        track = t.get();
        track->setName (s.part);
        track->state.setProperty (sharedPart, s.part, &um);
    }
    for (int i = track->getClips().size(); --i >= 0;)
        if (auto* c = track->getClips()[i]; c->state.hasProperty (sharedStem)) c->removeFromParent();
    const auto start = te::TimePosition::fromSeconds ((double) s.start / juce::jmax (1.0, s.rate));
    const auto length = te::TimeDuration::fromSeconds ((double) s.length / juce::jmax (1.0, s.rate));
    if (auto c = track->insertWaveClip (s.part + " v" + juce::String (version) + ", " + who, f, { { start, start + length }, {} }, false))
    {
        c->state.setProperty (sharedStem, s.id, &um);
        c->state.setProperty (sharedBy, who + (s.role.isNotEmpty() ? ": " + s.role : juce::String()), &um);
        c->state.setProperty ("tkComment", "By " + who + (s.role.isNotEmpty() ? ": " + s.role : juce::String()), &um);
        selectionManager.selectOnly (c.get());
    }
    statusBar.flashMessage (s.part + ", version " + juce::String (version) + " by " + who + ", is in the session");
}
