// Included by MainComponent.cpp. Window > Session Notes: the pad for lyrics and directions, kept in the session (editing feel, 8).

void MainComponent::showSessionNotes (bool takeKeyboard)
{
    if (edit == nullptr) return;
    if (notesWindow == nullptr)
    {
        notesWindow = std::make_unique<tonkori::ui::FloatingWindow> ("Session Notes", "tkNotesWindow", props(), commandManager.getKeyMappings(), [this]
        {
            keepSessionNotes();
            if (notesWindow != nullptr) notesWindow->setVisible (false);
            keepSessionNotes();                                        // (closed: it stays closed when the session opens again)
            commandManager.commandStatusChanged();
        });
        notesPad = new tonkori::ui::SessionNotesPad (edit->state);
        notesWindow->setContentOwned (notesPad, true);
        notesWindow->setResizeLimits (260, 200, 2400, 2400);
        // where this session had it, else where it was last
        if (const auto n = tonkori::sessionnotes::find (edit->state); n.hasProperty (tonkori::sessionnotes::placeId))
            props().setValue ("tkNotesWindow", n[tonkori::sessionnotes::placeId].toString());
    }
    const auto* top = getTopLevelComponent();
    if (props().getValue ("tkNotesWindow").isEmpty() && top != nullptr)
    {
        // the first time: over the right side of the arrangement
        const auto b = top->getBounds();
        notesWindow->setBounds (juce::Rectangle<int> (420, 560).withRightX (b.getRight() - 40).withY (b.getY() + 120));
        notesWindow->setVisible (true);
        notesWindow->toFront (false);
    }
    else notesWindow->open (420, 560);
    if (takeKeyboard) { notesWindow->toFront (true); notesPad->getPage().grabKeyboardFocus(); }
    keepSessionNotes();
    commandManager.commandStatusChanged();
}

void MainComponent::keepSessionNotes()
{
    if (edit == nullptr || notesWindow == nullptr || notesPad == nullptr) return;
    notesPad->flush();                                                 // (words are a change of the session; where the window is, is not)
    const tonkori::savepoint::Watch::Quiet quiet (saveWatch.get());
    tonkori::sessionnotes::writeWindow (edit->state, notesWindow->isOnDesktop() ? notesWindow->getWindowStateAsString() : juce::String(),
                                        notesWindow->isVisible(), notesPad->getPage().typeSize());
}
