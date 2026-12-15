// Included by EngineSelfTest.cpp. Main line, the owner's asks of 13 Dec, written before the code:
//  - group 126: a track's automation on and off from the right-click menus; Clear in one undo step;
//  - group 129: track heights as in Ableton Live: the selected tracks size together, Option sizes every track,
//    Collapse All and back, heights saved with the session.

namespace trackautotest
{
    namespace ta = tonkori::trackauto;
    namespace th = tonkori::heights;

    inline te::TimePosition at (double s) { return te::TimePosition::fromSeconds (s); }

    inline void automation (te::Engine& engine, const juce::File& dir)
    {
        auto f = dir.getChildFile ("trackauto.tracktionedit");
        f.deleteFile();
        auto edit = te::createEmptyEdit (engine, f);
        edit->ensureNumberOfAudioTracks (2);
        auto* t = te::getAudioTracks (*edit)[0];
        auto* vp = t->getVolumePlugin();
        check (vp != nullptr, "A track has its fader");
        if (vp == nullptr) return;
        auto& vol = *vp->volParam;
        auto& um = edit->getUndoManager();

        check (ta::isOn (*t) && ! ta::hasAutomation (*t), "A new track: automation on, none drawn");
        vol.getCurve().addPoint (at (0.0), 0.2f, 0.0f, nullptr);
        vol.getCurve().addPoint (at (10.0), 0.2f, 0.0f, nullptr);
        vol.setParameter (0.7f, juce::sendNotificationSync);         // the fader's own (manual) position
        vol.updateToFollowCurve (at (5.0));
        check (std::abs (vol.getCurrentValue() - 0.2f) < 1e-4f, "Automation on: the fader follows its curve");

        ta::setOn (*t, false);
        vol.updateToFollowCurve (at (5.0));
        check (! ta::isOn (*t) && std::abs (vol.getCurrentValue() - 0.7f) < 1e-4f, "Automation off: the fader holds its manual position (got " + juce::String (vol.getCurrentValue(), 3) + ")");
        check (vol.getCurve().getNumPoints() == 2, "Automation off: the curve is kept, untouched");
        check (te::getAudioTracks (*edit)[1]->state.getProperty (ta::offProp).isVoid(), "Off is this track's alone");

        ta::setOn (*t, true);
        vol.updateToFollowCurve (at (5.0));
        check (ta::isOn (*t) && std::abs (vol.getCurrentValue() - 0.2f) < 1e-4f, "Automation on again: it follows the curve again");

        // saved with the session
        ta::setOn (*t, false);
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto loaded = te::loadEditFromFile (engine, f);
            auto* lt = loaded != nullptr ? te::getAudioTracks (*loaded)[0] : nullptr;
            check (lt != nullptr && ! ta::isOn (*lt) && lt->getVolumePlugin() != nullptr && lt->getVolumePlugin()->volParam->getCurve().bypass.get(),
                   "A track's automation off is saved with the session");
        }
        ta::setOn (*t, true);

        um.beginNewTransaction ("Clear Automation");
        check (ta::clear (*t, &um) == 1 && ! ta::hasAutomation (*t), "Clear removes the track's automation");
        um.undo();
        check (vol.getCurve().getNumPoints() == 2, "One Undo brings it back");

        // a double-click on a node deletes that node and leaves the others (what the arrangement does, at the curve)
        vol.getCurve().addPoint (at (5.0), 0.9f, 0.0f, nullptr);
        um.beginNewTransaction ("Delete automation point");
        vol.getCurve().removePoint (1, &um);
        check (vol.getCurve().getNumPoints() == 2 && std::abs (vol.getCurve().getPointTime (1).inSeconds() - 10.0) < 1e-6, "Deleting a node leaves the others where they were");
        um.undo();
        check (vol.getCurve().getNumPoints() == 3, "One Undo brings the node back");
    }

    inline void heights (te::Engine& engine, const juce::File& dir)
    {
        auto f = dir.getChildFile ("heights.tracktionedit");
        f.deleteFile();
        auto edit = te::createEmptyEdit (engine, f);
        edit->ensureNumberOfAudioTracks (4);
        auto tr = te::getAudioTracks (*edit);
        th::set (*tr[0], 120); th::set (*tr[1], 60); th::set (*tr[2], 200);

        check (th::resizeTargets (*tr[0], {}, false).size() == 1, "Dragging one track's edge sizes that track");
        check (th::resizeTargets (*tr[0], { tr[0], tr[2] }, false).size() == 2, "Dragging the edge of one of two selected tracks sizes both");
        check (th::resizeTargets (*tr[1], { tr[0], tr[2] }, false).size() == 1, "Dragging the edge of a track outside the selection sizes it alone");
        check (th::resizeTargets (*tr[1], {}, true).size() == 4, "Option-dragging an edge sizes every track");

        th::setAll ({ tr[0], tr[2] }, 150);
        check (th::get (*tr[0]) == 150 && th::get (*tr[2]) == 150 && th::get (*tr[1]) == 60, "The selected tracks take the same height; the others keep theirs");
        th::setAll ({ tr[0] }, 5);
        check (th::get (*tr[0]) == th::collapsed, "No track goes below the collapsed height");

        th::set (*tr[0], 150);
        edit->getUndoManager().beginNewTransaction ("before");
        const int undoBefore = edit->getUndoManager().getUndoDescriptions().size() + edit->getUndoManager().getNumActionsInCurrentTransaction();
        const bool collapsedNow = th::toggleAll (*edit);
        bool all = collapsedNow;
        for (auto* t : tr) all = all && th::get (*t) == th::collapsed;
        check (all && th::allCollapsed (*edit), "Collapse All: every track down to one thin row");
        check (edit->getUndoManager().getUndoDescriptions().size() + edit->getUndoManager().getNumActionsInCurrentTransaction() == undoBefore, "Heights are a view: no undo step");

        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto loaded = te::loadEditFromFile (engine, f);
            bool saved = loaded != nullptr;
            if (loaded != nullptr) for (auto* t : te::getAudioTracks (*loaded)) saved = saved && th::get (*t) == th::collapsed;
            check (saved, "Collapsed heights are saved with the session");
        }

        th::toggleAll (*edit);
        check (th::get (*tr[0]) == 150 && th::get (*tr[1]) == 60 && th::get (*tr[2]) == 150 && th::get (*tr[3]) == th::standard,
               "Pressed again: each track back to its own height (150, 60, 150, " + juce::String (th::standard) + ")");

        th::toggleOne (*tr[1], false);
        check (th::isCollapsed (*tr[1]) && ! th::isCollapsed (*tr[0]), "One track's collapse arrow collapses that track alone");
        th::toggleOne (*tr[0], true);
        all = true;
        for (auto* t : tr) all = all && th::isCollapsed (*t);
        check (all, "Option-click on a track's collapse arrow collapses every track, as in Live");
        th::toggleOne (*tr[0], true);
        check (th::get (*tr[0]) == 150 && th::get (*tr[1]) == 60, "Option-click again expands every track, each to its own height");
    }
}
