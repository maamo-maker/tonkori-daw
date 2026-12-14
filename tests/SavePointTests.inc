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

        // ===== the owner, 14 Dec: Save still came back by itself after saving. Many plug-ins tell the host something
        // changed when nothing did (as their window opens, a general refresh, a knob touched and let go where it was);
        // the engine counted each one as an edit half a second later. A report counts only if the plug-in's settings
        // now differ from those saved.
        {
            sp::Watch watch (*edit);
            auto proc = tonkori::fx::create ("eq.parametric");
            juce::PluginDescription d;
            if (proc != nullptr) proc->fillInPluginDescription (d);
            auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            te::getAudioTracks (*edit)[1]->pluginList.insertPlugin (plug, 0, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
            auto* inst = ext != nullptr ? ext->getAudioPluginInstance() : nullptr;
            auto* prm = inst != nullptr ? inst->getParameters()[1] : nullptr;
            auto* builtIn = dynamic_cast<tonkori::fx::Processor*> (inst);
            auto saveNow = [&]
            {
                {
                    sp::Watch::Quiet quiet (&watch);
                    te::EditFileOperations (*edit).save (true, true, false);
                }
                tracker.noteSaved (*edit);
                settle (*edit);
            };
            auto reportNothing = [&]
            {
                inst->updateHostDisplay();                                     // every flag set: what a bare refresh sends
                prm->sendValueChangedMessageToListeners (prm->getValue());     // the value it already had
                prm->beginChangeGesture();
                prm->endChangeGesture();
            };
            auto afterEngine = [&]
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (900);   // past the engine's half-second wait
                tracker.poll (*edit);
            };
            if (inst == nullptr || prm == nullptr || builtIn == nullptr)
                check (false, "Plug-in reports: the plug-in did not load");
            else
            {
                // how it was: with nothing deciding, the engine counts the reports as an edit
                saveNow();
                tracker.detach (*edit);
                reportNothing();
                afterEngine();
                check (edit->hasChangedSinceSaved(), "Plug-in reports, the cause: without the check, a plug-in's report that changed nothing marks the session edited");

                tracker.attach (*edit);
                saveNow();
                reportNothing();
                afterEngine();
                check (! edit->hasChangedSinceSaved() && ! sp::fileMenu (edit->hasChangedSinceSaved(), true).save,
                       "A plug-in's reports that changed nothing (a refresh, its value sent again, a knob touched and let go): still clean, Save greyed");

                prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.2f : 0.8f);
                afterEngine();
                check (edit->hasChangedSinceSaved(), "A setting moved in the plug-in's window: edited, Save available");

                saveNow();
                check (! edit->hasChangedSinceSaved(), "Saved again: clean");
                builtIn->apvts.state.setProperty ("channelMask", (juce::int64) 1, nullptr);   // a setting with no knob
                inst->updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
                afterEngine();
                check (edit->hasChangedSinceSaved(), "A setting without a knob changed and reported: edited, Save available");
            }
            tracker.detach (*edit);
        }
    }
}
