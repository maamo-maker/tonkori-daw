// Included by Robot.inc, among the File menu robot's steps. Tonkori Immersive, phase 4 (lane C): the panner window.
{
    auto pannerTracksBefore = std::make_shared<int> (0);
    auto pannerUndone = std::make_shared<bool> (false);
    auto pannerPanel = [this]() -> tonkori::ui::ImmersivePannerPanel*
    {
        return mc.immersivePannerWindow != nullptr ? dynamic_cast<tonkori::ui::ImmersivePannerPanel*> (mc.immersivePannerWindow->getContentComponent()) : nullptr;
    };
    S ("Track > Tonkori Immersive > Panner...: Make Object, a move (Undo puts it back), Write Orbit and Write Spin on its lanes", [this, pannerTracksBefore, pannerPanel, pannerUndone]
       {
           *pannerTracksBefore = tracks().size();
           edit()->ensureNumberOfAudioTracks (*pannerTracksBefore + 1);
           auto* t = tracks()[*pannerTracksBefore];
           t->insertWaveClip ("Object", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false);
           mc.selectionManager.selectOnly (t);
           invoke (Cmd::immPanner);
           if (auto* p = pannerPanel())
           {
               p->makeObjectNow();                                      // the window's Make Object
               tonkori::immersive::Position at;
               at.x = -0.5; at.y = 0.5; at.z = 0.25;
               p->moveTo (at);
               edit()->getUndoManager().undo();                         // Edit > Undo: straight ahead again
               const auto back = tonkori::panner::position (*t);
               *pannerUndone = back.cartesian && back.x == 0.0 && back.y == 1.0 && back.z == 0.0;
               p->writeOrbitNow();
               p->writeSpinNow();
           }
       },
       [this, pannerTracksBefore, pannerPanel, pannerUndone]
       {
           juce::String why;
           if (! *pannerUndone) why << "Undo didn't put the object back straight ahead; ";
           if (mc.immersivePannerWindow == nullptr || ! mc.immersivePannerWindow->isVisible() || pannerPanel() == nullptr) why << "the panner window is not open; ";
           auto* t = tracks().size() > *pannerTracksBefore ? tracks()[*pannerTracksBefore] : nullptr;
           auto* o = t != nullptr ? tonkori::panner::objectOf (*t) : nullptr;
           if (o == nullptr) why << "the track is not an object; ";
           else
           {
               if (o->xParam->getCurve().getNumPoints() < 100) why << "the orbit wrote " << o->xParam->getCurve().getNumPoints() << " points on X; ";
               if (o->zParam->getCurve().getNumPoints() < 100) why << "the spin wrote " << o->zParam->getCurve().getNumPoints() << " points on Z; ";
           }
           if (mc.immersivePannerWindow != nullptr) mc.immersivePannerWindow->setVisible (false);
           // the step's track and the speaker bus Make Object added
           while (tracks().size() > *pannerTracksBefore) edit()->deleteTrack (tracks().getLast());
           return why;
       }, 1500);
}
