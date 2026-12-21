// Included by Robot.inc in the MIDI robot's script, after Track > Tonkori Immersive: Make Object and Make Bed. Build 54,
// main line: the object's panner opened from the Track menu, a move in the Top view snapped to M+030 and undone, an
// orbit written into the lanes and undone; the window closed.
{
    namespace ie = tonkori::immersive::engine;
    auto pannerOf = [this]() -> tonkori::ui::ImmersivePanner*
    {
        auto all = allById ("immersive.panner");
        return all.isEmpty() ? nullptr : dynamic_cast<tonkori::ui::ImmersivePanner*> (all.getFirst());
    };
    auto objectOf = [this]() -> ie::ObjectPlugin*
    {
        auto* t = tracks()[imTracksBefore];
        return t != nullptr ? ie::rendererOn<ie::ObjectPlugin> (*t) : nullptr;
    };
    S ("Track > Tonkori Immersive > Panner...: the object's panner opens, its three views drawn", [this]
       {
           mc.selectionManager.selectOnly (tracks()[imTracksBefore]);
           invoke (Cmd::immPanner);
       },
       [pannerOf] { auto* p = pannerOf(); return p != nullptr && p->isShowing() ? juce::String() : juce::String ("no panner window"); }, 1500);
    S ("Panner: a move in the Top view near M+030 with Snap to Speakers lands on M+030; Undo puts the object back", [this, pannerOf, objectOf]
       {
           if (auto* p = pannerOf())
           {
               p->setSnap (true);
               p->place (0, { -0.9, 0.93, 0.0 });
               // the panner's own window, photographed (it is not part of the main window's picture)
               juce::FileOutputStream o (out.getChildFile ("immersive-panner.png"));
               if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (p->createComponentSnapshot (p->getLocalBounds()), o); }
           }
       },
       [this, pannerOf, objectOf]
       {
           auto* o = objectOf();
           if (pannerOf() == nullptr || o == nullptr) return juce::String ("no panner or object");
           juce::String why;
           if (o->xParam->getCurrentValue() != -1.0f || o->yParam->getCurrentValue() != 1.0f) why << "not on M+030 (" << o->xParam->getCurrentValue() << ", " << o->yParam->getCurrentValue() << "); ";
           invoke (Cmd::undo);
           if (o->xParam->getCurrentValue() == -1.0f) why << "Undo left the move; ";
           return why;
       }, 1500);
    S ("Panner: Orbit... writes the X, Y and Z lanes; Undo removes them; the window closes", [pannerOf]
       {
           tonkori::immersive::panner::Orbit o;
           o.radius = 0.7; o.cycles = 1.0;
           if (auto* p = pannerOf()) p->writeHelper (false, o);
       },
       [this, objectOf]
       {
           auto* o = objectOf();
           if (o == nullptr) return juce::String ("no object");
           juce::String why;
           if (! o->xParam->hasAutomationPoints() || ! o->yParam->hasAutomationPoints()) why << "no lanes written; ";
           const auto undoing = edit()->getUndoManager().getUndoDescription();       // what Undo is about to undo (Build 70: once, not the orbit)
           invoke (Cmd::undo);
           if (o->xParam->hasAutomationPoints()) why << "Undo left the orbit (it undid '" << undoing << "'); ";
           if (o->windowState != nullptr) o->windowState->closeWindowExplicitly();
           return why;
       }, 1500);
}
