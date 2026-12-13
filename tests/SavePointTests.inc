// Included by EngineSelfTest.cpp. Main line, the owner's ask of 13 Dec: Save greyed when there is nothing to save, and
// every menu as every Mac app has it (group 127). Written before the code.

namespace savepointtest
{
    namespace sp = tonkori::savepoint;

    inline void settle (te::Edit& e)
    {
        // the edit starts listening to its undo manager on the message loop, and hears it there
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        e.getUndoManager().dispatchPendingMessages();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // the File menu's rule
        check (! sp::fileMenu (false, true).save, "Save is greyed with nothing to save");
        check (sp::fileMenu (true, true).save, "Save is on with unsaved changes");
        check (! sp::fileMenu (false, true).revert && sp::fileMenu (true, true).revert && ! sp::fileMenu (true, false).revert,
               "Revert to Saved only with unsaved changes and a saved file");
        check (sp::fileMenu (false, true).saveAs && sp::fileMenu (false, true).saveCopy, "Save As and Save a Copy are always on");

        auto f = dir.getChildFile ("savepoint.tracktionedit");
        f.deleteFile();
        auto edit = te::createEmptyEdit (engine, f);
        edit->ensureNumberOfAudioTracks (2);
        auto& um = edit->getUndoManager();
        sp::Tracker tracker;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);       // past Tracktion's own clean-after-load

        te::EditFileOperations (*edit).save (true, true, false);
        tracker.noteSaved (*edit);
        settle (*edit);
        check (! edit->hasChangedSinceSaved(), "After Save the session is clean");

        um.beginNewTransaction ("Rename Track");
        te::getAudioTracks (*edit)[0]->setName ("Lead");
        settle (*edit);
        check (edit->hasChangedSinceSaved(), "An edit after Save marks it edited");
        check (sp::undoName (um, false) == "Undo Rename Track", "Undo is named for the action (got " + sp::undoName (um, false) + ")");
        check (sp::undoName (um, true) == "Redo", "Redo with nothing to redo is plain \"Redo\"");

        um.undo();
        check (tracker.afterUndoRedo (*edit) && ! edit->hasChangedSinceSaved(), "Undo back to the saved point: the session is clean again (as on every Mac)");
        check (sp::undoName (um, true) == "Redo Rename Track", "Redo is named for the action");
        um.redo();
        check (! tracker.afterUndoRedo (*edit) && edit->hasChangedSinceSaved(), "Redo past the saved point: edited again");

        // where the playhead sits is not an edit
        const auto saved = sp::fingerprint (*edit);
        edit->getTransport().setPosition (te::TimePosition::fromSeconds (7.0));
        check (sp::fingerprint (*edit) == saved, "Moving the playhead does not count as an edit");

        // a different edit made after undoing below the saved point: the session is edited until it matches again
        um.undo();
        tracker.afterUndoRedo (*edit);
        um.beginNewTransaction ("Rename Track");
        te::getAudioTracks (*edit)[1]->setName ("Bass");
        settle (*edit);
        check (edit->hasChangedSinceSaved() && ! tracker.afterUndoRedo (*edit), "Another edit instead: edited");
        um.undo();
        check (tracker.afterUndoRedo (*edit) && ! edit->hasChangedSinceSaved(), "Undoing that one too: the content is the saved one again, so clean");

        // an autosave copies the session; it never counts as a save
        um.beginNewTransaction ("Rename Track");
        te::getAudioTracks (*edit)[0]->setName ("Keys");
        settle (*edit);
        auto copy = edit->state.createCopy();
        juce::ignoreUnused (copy);
        check (edit->hasChangedSinceSaved(), "A copy of the session (what an autosave writes) leaves it edited");

        // Save again: a new saved point
        te::EditFileOperations (*edit).save (true, true, false);
        tracker.noteSaved (*edit);
        settle (*edit);
        check (! edit->hasChangedSinceSaved() && ! sp::fileMenu (edit->hasChangedSinceSaved(), true).save, "After a second Save, Save greys at once");
        um.undo();
        check (! tracker.afterUndoRedo (*edit) && edit->hasChangedSinceSaved(), "Undo after Save goes away from the saved point: edited");

        // changes outside the undo history count too, as long as something watches; a save's own writes do not
        {
            sp::Watch watch (*edit);
            {
                sp::Watch::Quiet quiet (&watch);
                te::EditFileOperations (*edit).save (true, true, false);
            }
            tracker.noteSaved (*edit);
            settle (*edit);
            check (! edit->hasChangedSinceSaved(), "A save's own writes (plug-in states, window places) do not mark the session edited");
            edit->getTransport().setPosition (te::TimePosition::fromSeconds (3.0));
            settle (*edit);
            check (! edit->hasChangedSinceSaved(), "The playhead moving does not mark it edited");
            te::getAudioTracks (*edit)[0]->state.setProperty ("tkMidiMapTest", 1, nullptr);
            check (edit->hasChangedSinceSaved(), "A change outside the undo history (a MIDI mapping, say) marks it edited, so Save is there for it");
            te::getAudioTracks (*edit)[0]->state.removeProperty ("tkMidiMapTest", nullptr);
            tracker.noteSaved (*edit);

            // a plug-in setting moved (as from its own window): seen by the poll
            auto eq = edit->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {});
            te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (eq, 0, nullptr);
            {
                sp::Watch::Quiet quiet (&watch);
                te::EditFileOperations (*edit).save (true, true, false);
            }
            tracker.noteSaved (*edit);
            tracker.poll (*edit);
            check (! edit->hasChangedSinceSaved(), "Nothing moved: the poll leaves it clean");
            if (auto* eqp = dynamic_cast<te::EqualiserPlugin*> (eq.get()))
            {
                sp::Watch::Quiet quiet (&watch);              // as a third-party plug-in would: no tree change, no undo
                eqp->midGain1->setParameter (4.0f, juce::dontSendNotification);
            }
            tracker.poll (*edit);
            check (edit->hasChangedSinceSaved(), "A plug-in setting moved since the save: edited");
        }
    }
}
