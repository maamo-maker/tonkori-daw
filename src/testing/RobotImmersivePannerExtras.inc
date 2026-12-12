// Included by Robot.inc in the MIDI robot's script, after the main line's panner steps (RobotImmersivePanner.inc).
// Tonkori Immersive, phase 4, lane C's follow-up: the panner's Z handle, an Alt-drag's size, and a polar object's
// azimuth, elevation and distance, each one Undo step.
{
    namespace ie = tonkori::immersive::engine;
    namespace im = tonkori::immersive;
    auto pannerX = [this]() -> tonkori::ui::ImmersivePanner*
    {
        auto all = allById ("immersive.panner");
        return all.isEmpty() ? nullptr : dynamic_cast<tonkori::ui::ImmersivePanner*> (all.getFirst());
    };
    auto objectX = [this]() -> ie::ObjectPlugin*
    {
        auto* t = tracks()[imTracksBefore];
        return t != nullptr ? ie::rendererOn<ie::ObjectPlugin> (*t) : nullptr;
    };
    S ("Panner: the Z handle raises the object alone; an Alt-drag sizes it; Undo takes back each", [this, pannerX, objectX]
       {
           mc.selectionManager.selectOnly (tracks()[imTracksBefore]);
           if (pannerX() == nullptr) invoke (Cmd::immPanner);
           if (auto* p = pannerX())
           {
               p->placeAlong (2, 2, 0.5);           // the Side view's Z handle
               p->sizeBy (0.3);                     // an Alt-drag
           }
       },
       [this, pannerX, objectX]
       {
           auto* o = objectX();
           if (pannerX() == nullptr || o == nullptr) return juce::String ("no panner or object");
           juce::String why;
           const float x = o->xParam->getCurrentValue(), y = o->yParam->getCurrentValue();
           if (std::abs (o->zParam->getCurrentValue() - 0.5f) > 1e-6f) why << "Z " << o->zParam->getCurrentValue() << ", not 0.5; ";
           if (std::abs (o->sizeParam->getCurrentValue() - 0.3f) > 1e-6f) why << "size " << o->sizeParam->getCurrentValue() << ", not 0.3; ";
           invoke (Cmd::undo);
           if (std::abs (o->sizeParam->getCurrentValue()) > 1e-6f) why << "Undo left the size; ";
           invoke (Cmd::undo);
           if (std::abs (o->zParam->getCurrentValue()) > 1e-6f) why << "Undo left Z; ";
           if (o->xParam->getCurrentValue() != x || o->yParam->getCurrentValue() != y) why << "the Z handle moved X or Y; ";
           return why;
       }, 1500);
    S ("Panner: a polar object shows Azimuth, Elevation and Distance; 90, 30, 0.8 typed in move it; Undo puts it back; the window closes", [this, pannerX, objectX]
       {
           if (auto* t = tracks()[imTracksBefore])
           {
               auto meta = im::scene::objectMeta (*edit(), t->itemID);       // as an ADM import keeps a polar object
               meta.position.cartesian = false;
               im::scene::setObjectMeta (*edit(), t->itemID, meta, nullptr);
           }
           if (auto* p = pannerX()) { p->refreshNow(); p->setPolarFields (90.0, 30.0, 0.8); }
       },
       [this, pannerX, objectX]
       {
           auto* o = objectX();
           auto* p = pannerX();
           if (p == nullptr || o == nullptr) return juce::String ("no panner or object");
           juce::String why;
           if (! p->polarShown()) why << "no polar fields; ";
           const float wantX = (float) (-0.8 * std::cos (juce::degreesToRadians (30.0)));
           if (std::abs (o->xParam->getCurrentValue() - wantX) > 1e-5f || std::abs (o->zParam->getCurrentValue() - 0.4f) > 1e-5f)
               why << "at " << o->xParam->getCurrentValue() << ", " << o->yParam->getCurrentValue() << ", " << o->zParam->getCurrentValue() << "; ";
           invoke (Cmd::undo);
           if (std::abs (o->zParam->getCurrentValue()) > 1e-6f) why << "Undo left the move; ";
           if (auto* t = tracks()[imTracksBefore])
           {
               auto meta = im::scene::objectMeta (*edit(), t->itemID);
               meta.position.cartesian = true;
               im::scene::setObjectMeta (*edit(), t->itemID, meta, nullptr);
           }
           if (o->windowState != nullptr) o->windowState->closeWindowExplicitly();
           return why;
       }, 1500);
}
