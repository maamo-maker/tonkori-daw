// Included by Robot.inc among the right-click steps, while the MIDI editor is open (before "Close the MIDI editor").
// Its last step leaves the editor closed (its clip deleted, then brought back): the step after it closes it in any case.
// The owner, 30 Dec 2026: quantise and grid choices as in the editor he works in every day, and Quantise and Humanise
// on the right-click. In the app, as a hand does it: a right-click on a note, an item chosen, the toolbar read.
{
    auto gridSaid = std::make_shared<juce::StringArray>();
    auto noteWas = std::make_shared<double> (0.0);
    auto noteState = std::make_shared<juce::ValueTree>();           // the note the step works on (a move can change its place in the list)
    auto firstNote = [this]() -> te::MidiNote*
    {
        auto* e = mc.currentMidiEditor();
        return e != nullptr ? e->getState().seq().getNotes().getFirst() : nullptr;
    };
    auto theNote = [this, noteState]() -> te::MidiNote*
    {
        if (auto* e = mc.currentMidiEditor())
            for (auto* n : e->getState().seq().getNotes()) if (n->state == *noteState) return n;
        return nullptr;
    };
    auto boxText = [] (const char* id) -> juce::String
    {
        auto boxes = allById (id);
        auto* box = boxes.isEmpty() ? nullptr : dynamic_cast<juce::ComboBox*> (boxes.getFirst());
        return box != nullptr ? box->getText() : juce::String ("(no box)");
    };

    S ("Right-click a note: Quantise to > 1/8 puts it on the eighths, and the toolbar's Quantise box says 1/8", [this, gridSaid, noteWas, noteState, firstNote]
       {
           gridSaid->clear();
           shown.reset();
           auto* e = mc.currentMidiEditor();
           auto* n = firstNote();
           if (e == nullptr || n == nullptr) { gridSaid->add ("no editor, or no note in it"); return; }
           auto& st = e->getState();
           *noteState = n->state;
           *noteWas = n->getStartBeat().inBeats();
           // a little off the eighths: three hundredths of a beat
           const double eighth = std::round (st.editBeatOf (*noteWas) * 2.0) / 2.0;
           n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, st.contentBeatOf (eighth)) + 0.03), n->getLengthBeats(), nullptr);
           st.selectOnly (n);
           shown = rightClick (e->getGrid(), e->getGrid().noteRect (n).getCentre());
           const auto lacks = menuLacks (shown, "midi.notes", { "Quantise:", "Quantise to > 1/4", "Quantise to > 1/8", "Quantise to > 1/16", "Quantise to > 1/32", "Quantise to > 1/64",
                                                                "Quantise to > 1/8 triplet", "Quantise Settings", "Humanise:", "Humanise by > Light", "Humanise by > Loose",
                                                                "Grid > 8 bars", "Grid > 1/4", "Grid > 1/64", "Grid > Triplet grid", "Grid > Adaptive grid > Medium", "Grid > Off" });
           if (lacks.isNotEmpty()) gridSaid->add (lacks);
           if (! chooseIn (shown, "Quantise to > 1/8")) gridSaid->add ("Quantise to > 1/8 could not be chosen");
       },
       [this, gridSaid, noteWas, theNote, boxText]
       {
           auto* e = mc.currentMidiEditor();
           auto* n = theNote();
           if (e == nullptr || n == nullptr) return juce::String ("no editor, or the note is gone");
           auto& st = e->getState();
           const double halves = st.editBeatOf (n->getStartBeat().inBeats()) * 2.0;
           if (std::abs (halves - std::round (halves)) > 1.0e-6) gridSaid->add ("the note is at beat " + juce::String (halves / 2.0, 4) + ", not on an eighth");
           if (boxText ("midi.quantiseTo") != "1/8") gridSaid->add ("the toolbar's Quantise box says " + boxText ("midi.quantiseTo"));
           // as it was found: the note where it lay, Quantise to the editor's grid
           n->setStartAndLength (te::BeatPosition::fromBeats (*noteWas), n->getLengthBeats(), nullptr);
           st.quantise = {};
           st.changed();
           return gridSaid->joinIntoString ("; ");
       }, 500);

    S ("Right-click the notes: Grid > 1/4, then Triplet grid; the toolbar's grid box says 1/4 triplet; Off turns Snap off", [this, gridSaid]
       {
           gridSaid->clear();
           auto* e = mc.currentMidiEditor();
           if (e == nullptr) { gridSaid->add ("no editor"); return; }
           auto& st = e->getState();
           const juce::Point<float> corner ((float) e->getGrid().getWidth() - 24.0f, 5.0f);
           auto menu = rightClick (e->getGrid(), corner);
           if (! chooseIn (menu, "Grid > 1/4") || st.gridName() != "1/4" || ! st.snap) gridSaid->add ("after Grid > 1/4 the grid is " + st.gridName());
           menu = rightClick (e->getGrid(), corner);
           if (! chooseIn (menu, "Grid > Triplet grid") || st.gridName() != "1/4 triplet") gridSaid->add ("after Triplet grid it is " + st.gridName());
       },
       [this, gridSaid, boxText]
       {
           auto* e = mc.currentMidiEditor();
           if (e == nullptr) return juce::String ("no editor");
           auto& st = e->getState();
           if (boxText ("midi.grid") != "1/4 triplet") gridSaid->add ("the toolbar's grid box says " + boxText ("midi.grid"));
           const juce::Point<float> corner ((float) e->getGrid().getWidth() - 24.0f, 5.0f);
           auto menu = rightClick (e->getGrid(), corner);
           if (! chooseIn (menu, "Grid > Off") || st.snap) gridSaid->add ("Grid > Off left Snap on");
           st.chooseGrid (4);                                      // as it was found: 1/16, Snap on
           return gridSaid->joinIntoString ("; ");
       }, 400);

    S ("Right-click a note: Humanise by > Light moves it by no more than 5 ms, and Edit > Undo takes it back", [this, gridSaid, noteWas, noteState, firstNote]
       {
           gridSaid->clear();
           shown.reset();
           auto* e = mc.currentMidiEditor();
           auto* n = firstNote();
           if (e == nullptr || n == nullptr) { gridSaid->add ("no editor, or no note in it"); return; }
           auto& st = e->getState();
           *noteState = n->state;
           *noteWas = n->getStartBeat().inBeats();
           st.selectOnly (n);
           shown = rightClick (e->getGrid(), e->getGrid().noteRect (n).getCentre());
           if (! chooseIn (shown, "Humanise by > Light")) gridSaid->add ("Humanise by > Light could not be chosen");
       },
       [this, gridSaid, noteWas, theNote]
       {
           auto* e = mc.currentMidiEditor();
           auto* n = theNote();
           if (e == nullptr || n == nullptr) return juce::String ("no editor, or the note is gone");
           auto& st = e->getState();
           const double bpm = edit()->tempoSequence.getBpmAt (st.clip->getPosition().getStart());
           const double moved = std::abs (n->getStartBeat().inBeats() - *noteWas), most = 0.005 * bpm / 60.0;
           if (moved > most + 1.0e-9) gridSaid->add ("the note moved " + juce::String (moved / bpm * 60000.0, 2) + " ms");
           edit()->getUndoManager().undo();
           if (auto* back = theNote(); back == nullptr || std::abs (back->getStartBeat().inBeats() - *noteWas) > 1.0e-9) gridSaid->add ("Undo did not take it back");
           st.humanise = {};
           return gridSaid->joinIntoString ("; ");
       }, 500);

    // The owner, 30 Dec 2026: "make sure the pencil / draw function is present in the midi editor interface".
    S ("The pencil: the toolbar's Draw button turns Draw on; the notes' right-click has Pencil, which turns it off", [this, gridSaid]
       {
           gridSaid->clear();
           auto buttons = allById ("midi.tool.draw");
           auto* draw = buttons.isEmpty() ? nullptr : dynamic_cast<juce::Button*> (buttons.getFirst());
           if (mc.currentMidiEditor() == nullptr || draw == nullptr || ! draw->isShowing()) { gridSaid->add ("no Draw button showing on the editor's toolbar"); return; }
           draw->triggerClick();
       },
       [this, gridSaid]
       {
           auto* e = mc.currentMidiEditor();
           if (e == nullptr) return juce::String ("no editor");
           if (! gridSaid->isEmpty()) return gridSaid->joinIntoString ("; ");
           auto& st = e->getState();
           if (st.tool != tonkori::midiedit::Tool::draw) gridSaid->add ("the Draw button did not turn Draw on");
           const juce::Point<float> corner ((float) e->getGrid().getWidth() - 24.0f, 5.0f);
           auto menu = rightClick (e->getGrid(), corner);
           const auto lacks = menuLacks (menu, "midi.notes", { "Pencil" });
           if (lacks.isNotEmpty()) gridSaid->add (lacks);
           if (! chooseIn (menu, "Pencil") || st.tool != tonkori::midiedit::Tool::select) gridSaid->add ("Pencil in the right-click did not turn Draw off");
           e->chooseTool (tonkori::midiedit::Tool::select);                 // as it was found
           return gridSaid->joinIntoString ("; ");
       }, 400);

    // A clip deleted while its editor is open: the editor stayed open on it, and a click there ended what Redo could bring back.
    auto goneClip = std::make_shared<te::MidiClip::Ptr>();
    S ("The clip of the open MIDI editor is deleted: the editor closes; Edit > Undo brings the clip back", [this, gridSaid, goneClip]
       {
           gridSaid->clear();
           auto* e = mc.currentMidiEditor();
           if (e == nullptr || e->getClip() == nullptr) { gridSaid->add ("no editor"); return; }
           *goneClip = e->getClip();
           edit()->getUndoManager().beginNewTransaction ("Delete clip");
           (*goneClip)->removeFromParent();
       },
       [this, gridSaid, goneClip]
       {
           if (*goneClip == nullptr) return gridSaid->joinIntoString ("; ");
           if (mc.midiEditorShowing()) gridSaid->add ("the editor is still open on the deleted clip");
           edit()->getUndoManager().undo();
           if ((*goneClip)->state.getRoot() != edit()->state) gridSaid->add ("Edit > Undo did not bring the clip back");
           goneClip->reset();
           return gridSaid->joinIntoString ("; ");
       }, 600);
}
