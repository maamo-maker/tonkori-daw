// Included by Robot.inc inside the File menu script, after the MusicXML steps (the session holds MIDI clips by then).
// Build 61, music tools (lane C): print a score to PDF, the clip launcher's window and a scene launched, the Sketch window
// with an idea made and sent.
{
    auto midiClip = [this]() -> te::MidiClip*
    {
        for (auto* t : tracks())
            if (auto* at = dynamic_cast<te::AudioTrack*> (t); at != nullptr && ! tonkori::launcher::isSketchTrack (*at))
                for (auto* c : at->getClips()) if (auto* m = dynamic_cast<te::MidiClip*> (c)) return m;
        return nullptr;
    };
    auto picture = [this] (juce::Component& c, const juce::String& name)
    {
        juce::FileOutputStream o (out.getChildFile (name));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), o); }
    };
    S ("File > Export > Print Score to PDF...: the selected MIDI clip's score as a PDF", [this, midiClip]
       {
           if (auto* m = midiClip()) mc.selectionManager.selectOnly (m);
           answer (out.getChildFile ("FM score"));
           invoke (Cmd::printScorePdf);
       },
       [this]
       {
           const auto f = out.getChildFile ("FM score.pdf");
           return f.existsAsFile() && f.loadFileAsString().startsWith ("%PDF-1.4") && f.getSize() > 2000 ? juce::String() : juce::String ("FM score.pdf missing or not a PDF");
       }, 3000);
    S ("Window > Clip Launcher: the selected clip in a slot, its scene launched, queued for the next bar", [this, midiClip]
       {
           invoke (Cmd::launcherWindow);
           if (auto* m = midiClip())
           {
               mc.selectionManager.selectOnly (m);
               if (auto* p = dynamic_cast<tonkori::ui::ClipLauncherPanel*> (mc.clipLauncherWindow != nullptr ? mc.clipLauncherWindow->getContentComponent() : nullptr))
                   p->putSelectedClipInChosenSlot();
               tonkori::launcher::launchScene (*edit(), 0);
           }
       },
       [this]
       {
           if (mc.clipLauncherWindow == nullptr || ! mc.clipLauncherWindow->isVisible()) return juce::String ("the Clip Launcher window is not open");
           int state = 0;
           for (auto* t : tonkori::launcher::gridTracks (*edit())) state = std::max (state, tonkori::launcher::slotState (*t, 0));
           // Back to Arrangement: the slots stop and the tracks play their arrangement again
           if (auto* p = dynamic_cast<tonkori::ui::ClipLauncherPanel*> (mc.clipLauncherWindow->getContentComponent()))
               p->pressBackToArrangement();
           bool back = true;
           for (auto* t : tonkori::launcher::gridTracks (*edit())) back = back && ! tonkori::launcher::playingSlots (*t);
           edit()->getTransport().stop (false, false);
           invoke (Cmd::launcherWindow);
           if (state < 2) return "no slot queued or playing (state " + juce::String (state) + ")";
           return back ? juce::String() : juce::String ("Back to Arrangement left a track playing its slots");
       }, 1500);
    S ("Clip Launcher: a follow action chosen in its panel is the clip's; Undo takes it off", [this, midiClip, picture]
       {
           auto* m = midiClip();
           if (m == nullptr || tonkori::same::others (*m).empty()) return;
           tonkori::ui::FollowActionPanel panel (*tonkori::same::others (*m).front());
           panel.choose (te::FollowAction::currentGroupRoundRobin, 2.0);
           picture (panel, "launcher follow action.png");
           if (mc.clipLauncherWindow != nullptr) picture (*mc.clipLauncherWindow->getContentComponent(), "launcher.png");
       },
       [this, midiClip]
       {
           auto* m = midiClip();
           if (m == nullptr || tonkori::same::others (*m).empty()) return juce::String ("the clip is in no slot");
           auto& c = *tonkori::same::others (*m).front();
           const auto f = tonkori::launcher::follow::get (c);
           const auto steps = edit()->getUndoManager().getUndoDescriptions();
           invoke (Cmd::undo);
           const bool off = ! tonkori::launcher::follow::get (c).isOn();
           return f.isOn() && f.after == 2.0 && off ? juce::String() : "the follow action was: " + tonkori::launcher::follow::describe (f)
                                                                       + (off ? "" : ", and Undo left it (the steps back were: " + steps.joinIntoString (", ", 0, 4) + ")");
       });
    S ("Clip Launcher: an empty slot of a track that isn't armed says so and records nothing; the pads' panel opens", [this, picture]
       {
           invoke (Cmd::launcherWindow);
           auto* p = dynamic_cast<tonkori::ui::ClipLauncherPanel*> (mc.clipLauncherWindow != nullptr ? mc.clipLauncherWindow->getContentComponent() : nullptr);
           const auto all = tonkori::launcher::gridTracks (*edit());
           if (p == nullptr || all.isEmpty()) return;
           tonkori::launcher::ensureGrid (*edit(), 3);
           launcherRefused = ! p->recordInto (all.getFirst()->itemID, 2) && mc.slotRecorder != nullptr && ! mc.slotRecorder->isBusy();
           tonkori::ui::PadsPanel pads (*mc.padLauncher);
           picture (pads, "launcher pads.png");
           launcherRefused = launcherRefused && pads.getWidth() > 100;
       },
       [this]
       {
           invoke (Cmd::launcherWindow);
           return launcherRefused ? juce::String() : juce::String ("it recorded, or the window's panels were not made");
       });
    S ("Clip Launcher: a note written in the slot's clip is in the arrangement's clip too, and Edit > Undo takes it out of both", [this, midiClip]
       {
           auto* m = dynamic_cast<te::MidiClip*> (midiClip());
           if (m == nullptr) return;
           const auto places = tonkori::same::others (*m);
           if (places.empty()) return;
           if (auto* inSlot = dynamic_cast<te::MidiClip*> (places.front()))
           {
               edit()->getUndoManager().beginNewTransaction ("Add a note");
               tracksBefore = m->getSequence().getNumNotes();
               inSlot->getSequence().addNote (61, te::BeatPosition::fromBeats (0.75), te::BeatDuration::fromBeats (0.25), 99, 0, &edit()->getUndoManager());
           }
       },
       [this, midiClip]
       {
           auto* m = dynamic_cast<te::MidiClip*> (midiClip());
           if (m == nullptr) return juce::String ("no MIDI clip");
           if (tonkori::same::others (*m).empty()) return juce::String ("the clip is in no slot");
           const int after = m->getSequence().getNumNotes();
           invoke (Cmd::undo);
           const int undone = m->getSequence().getNumNotes(), there = dynamic_cast<te::MidiClip*> (tonkori::same::others (*m).front())->getSequence().getNumNotes();
           return after == tracksBefore + 1 && undone == tracksBefore && there == undone ? juce::String()
                  : "notes in the arrangement: " + juce::String (tracksBefore) + ", then " + juce::String (after) + ", after Undo " + juce::String (undone) + " (in the slot " + juce::String (there) + ")";
       });
    S ("Window > Sketch: the selected MIDI clip becomes an idea and goes to the arrangement on a new track", [this, midiClip]
       {
           invoke (Cmd::sketchPad);
           if (auto* m = midiClip()) mc.selectionManager.selectOnly (m);
           tracksBefore = tracks().size();
           if (auto* p = dynamic_cast<tonkori::ui::SketchPanel*> (mc.sketchWindow != nullptr ? mc.sketchWindow->getContentComponent() : nullptr))
           {
               const int i = p->newIdeaFromSelectedClip();
               p->selectIdea (i);
               mc.selectionManager.deselectAll();
               p->sendSelectedToArrangement();
           }
       },
       [this]
       {
           const auto ideas = tonkori::sketch::ideas (*edit());
           const bool sent = tracks().size() >= tracksBefore + 1;          // the Sketch track, when new, and the idea's own track
           invoke (Cmd::sketchPad);
           return ! ideas.empty() && ideas.back().midi && sent ? juce::String() : juce::String ("no idea made or sent");
       }, 1500);
}
