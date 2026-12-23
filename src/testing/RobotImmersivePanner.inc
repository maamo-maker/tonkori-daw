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
    // What reached the undo history after the orbit, said only when the check fails: twice on the build Mac (Build 70;
    // PR #80's run 340) Undo found a step with no name ('') where the orbit's should be, and here no change after the
    // write is undoable. The engine starts a new, unnamed step 350 ms after any undoable change, so a change that
    // lands later than that, from anywhere, is what Undo takes: this names it.
    struct UndoWatch : juce::ValueTree::Listener
    {
        const te::Edit* edit;
        std::function<te::Edit*()> live;        // the session now: the watch touches only the one it began on
        juce::ValueTree tree;                   // held, so the listener can always be removed
        double t0 = juce::Time::getMillisecondCounterHiRes();
        int lastCount = 0; juce::String lastName;
        juce::StringArray seen;
        UndoWatch (te::Edit& e, std::function<te::Edit*()> now) : edit (&e), live (std::move (now)), tree (e.state) { note(); tree.addListener (this); }
        ~UndoWatch() override { tree.removeListener (this); }
        void note (const juce::String& what = {})
        {
            auto* e = live();
            if (e == nullptr || e != edit) return;
            auto& um = e->getUndoManager();
            const int count = um.getNumActionsInCurrentTransaction();
            const auto name = um.getUndoDescription();
            if (what.isNotEmpty() && (count != lastCount || name != lastName) && seen.size() < 12)
                seen.add ("+" + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms " + what + " -> step '" + name + "' (" + juce::String (count) + " changes)");
            lastCount = count; lastName = name;
        }
        void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id) override { note (v.getType().toString() + "." + id.toString()); }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override { note (c.getType().toString() + " added to " + p.getType().toString()); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree& c, int) override { note (c.getType().toString() + " removed from " + p.getType().toString()); }
    };
    auto orbitWatch = std::make_shared<std::unique_ptr<UndoWatch>>();
    S ("Panner: Orbit... writes the X, Y and Z lanes; Undo removes them; the window closes", [this, pannerOf, orbitWatch]
       {
           tonkori::immersive::panner::Orbit o;
           o.radius = 0.7; o.cycles = 1.0;
           if (auto* p = pannerOf()) p->writeHelper (false, o);
           if (edit() != nullptr) *orbitWatch = std::make_unique<UndoWatch> (*edit(), [this] { return edit(); });
       },
       [this, objectOf, orbitWatch]
       {
           auto* o = objectOf();
           if (o == nullptr) return juce::String ("no object");
           juce::String why;
           if (! o->xParam->hasAutomationPoints() || ! o->yParam->hasAutomationPoints()) why << "no lanes written; ";
           auto& um = edit()->getUndoManager();
           const auto undoing = um.getUndoDescription();       // what Undo is about to undo (Build 70: once, not the orbit)
           const auto history = um.getUndoDescriptions();
           const bool playing = edit()->getTransport().isPlaying(), recording = edit()->getAutomationRecordManager().isRecordingAutomation();
           const auto mode = te::getAutomationMode (*o->xParam);
           juce::StringArray after;
           if (*orbitWatch != nullptr) { after = (*orbitWatch)->seen; *orbitWatch = nullptr; }
           invoke (Cmd::undo);
           if (o->xParam->hasAutomationPoints())
           {
               why << "Undo left the orbit (it undid '" << undoing << "'); ";
               why << "the newest steps: '" << history.joinIntoString ("', '").substring (0, 300) << "' (" << history.size() << " in all); "
                   << "transport " << (playing ? "playing" : "stopped") << ", automation " << (recording ? "recording" : "not recording")
                   << ", the object's X lane in mode " << (int) mode << " (session: " << tonkori::automodes::modeName (tonkori::automodes::mode (*edit())) << "); "
                   << "undo steps after the write: " << (after.isEmpty() ? juce::String ("none seen") : after.joinIntoString ("; ")) << "; ";
           }
           if (o->windowState != nullptr) o->windowState->closeWindowExplicitly();
           return why;
       }, 1500);
}
