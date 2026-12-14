// Included by Robot.inc in the file-menu robot's script. Fix list (owner, 12 December 2026).
// 1. "the scroll down and up when the cursor is hovering over the channels doesn't scroll": the wheel over a track
//    header (its volume slider included) scrolls the tracks and never moves the volume.
// 2. "when opening a project
// previous volume settings are turned all the way down when they weren't upon saving the project. Look for similar
// issues." The session gets distinct volumes, pans, a mute, a solo-safe, a send level and a changed plug-in parameter;
// it is saved and opened again; everything a mix rests on must come back as it was saved.
// 3. Run 177 (Build 63): with the Classic Console on (the menus robot leaves it on), a session reopened with an EQ
//    and a dynamics module added at the head of tracks that had none when it was saved: the console gave its modules
//    to every track the mixer showed for the first time, the tracks of a session just opened included. Opening a
//    session must not change it; the console offers its modules to tracks added while it is on, and to every track
//    when it is switched on.
{
    auto fingerprint = [this]() -> juce::StringArray
    {
        juce::StringArray out;
        auto* e = edit();
        if (e == nullptr) return out;
        auto f2 = [] (double v) { return juce::String (v, 2); };
        if (auto mv = e->getMasterVolumePlugin())
            out.add ("master: volume " + f2 (mv->getVolumeDb()) + " dB, pan " + f2 (mv->getPan()));
        int i = 0;
        for (auto* t : te::getAudioTracks (*e))
        {
            const juce::String who = "track " + juce::String (++i) + " \"" + t->getName() + "\"";
            if (auto* vp = t->getVolumePlugin())
                out.add (who + ": volume " + f2 (vp->getVolumeDb()) + " dB (fader " + f2 (te::volumeFaderPositionToDB (vp->volParam->getCurrentBaseValue()))
                         + "), pan " + f2 (vp->getPan()));
            out.add (who + ": mute " + juce::String ((int) t->isMuted (false)) + ", solo " + juce::String ((int) t->isSolo (false))
                     + ", solo-safe " + juce::String ((int) t->isSoloIsolate (false)) + ", colour " + t->getColour().toString());
            for (auto* p : t->pluginList.getPlugins())
            {
                if (dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr) continue;
                juce::String line = who + ": " + p->getName() + (p->isEnabled() ? "" : " (off)");
                if (auto* send = dynamic_cast<te::AuxSendPlugin*> (p))
                    line << " bus " << send->getBusNumber() << " at " << f2 (send->getGainDb()) << " dB";
                for (auto* ap : p->getAutomatableParameters())
                    line << " " << ap->paramID << "=" << juce::String (ap->getCurrentBaseValue(), 3)
                         << (ap->getCurve().getNumPoints() > 0 ? "~" + juce::String (ap->getCurve().getNumPoints()) : juce::String());
                out.add (line);
            }
        }
        return out;
    };

    S ("The wheel over a track header's volume scrolls the tracks and leaves the volume where it was", [this]
       {
           if (edit() == nullptr) return;
           edit()->ensureNumberOfAudioTracks (24);
           if (auto* v = mc.view.get()) { v->scrollY = 0; v->changed(); }
       },
       [this]
       {
           auto* v = mc.view.get();
           auto headers = allById ("arrange.header");
           if (v == nullptr || headers.isEmpty()) return juce::String ("no arrangement or no header");
           juce::Slider* slider = nullptr;
           for (auto* h : headers)
           {
               for (auto* k : h->getChildren())
                   if (auto* sl = dynamic_cast<juce::Slider*> (k); sl != nullptr && sl->getSliderStyle() == juce::Slider::LinearHorizontal) { slider = sl; break; }
               if (slider != nullptr) break;
           }
           if (slider == nullptr) return juce::String ("no volume slider on any header");
           auto* t = te::findTrackForID (*edit(), te::EditItemID::fromVar (slider->getParentComponent()->getProperties()["track"]));
           auto* at = dynamic_cast<te::AudioTrack*> (t);
           const float before = at != nullptr && at->getVolumePlugin() != nullptr ? at->getVolumePlugin()->getVolumeDb() : 0.0f;
           const int scrolledBefore = v->scrollY;
           auto source = juce::Desktop::getInstance().getMainMouseSource();
           const auto now = juce::Time::getCurrentTime();
           const juce::Point<float> p (slider->getWidth() * 0.5f, slider->getHeight() * 0.5f);
           const juce::MouseEvent ev (source, p, {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, slider, slider, now, p, now, 0, false);
           juce::MouseWheelDetails w { 0.0f, -0.5f, false, false, false };          // the wheel turned down, as JUCE delivers it to what is under the mouse
           for (int i = 0; i < 3; ++i) slider->mouseWheelMove (ev, w);
           const float after = at != nullptr && at->getVolumePlugin() != nullptr ? at->getVolumePlugin()->getVolumeDb() : 0.0f;
           if (std::abs (after - before) > 0.001f) return "the volume moved from " + juce::String (before, 2) + " to " + juce::String (after, 2) + " dB";
           if (v->scrollY <= scrolledBefore) return "the tracks did not scroll (" + juce::String (v->scrollY) + ")";
           return juce::String();
       }, 800);

    S ("Session state: distinct volumes, pans, a mute, a solo-safe, a send and a plug-in setting", [this]
       {
           auto* e = edit();
           if (e == nullptr) return;
           auto ts = te::getAudioTracks (*e);
           const float vols[] { -7.5f, 2.25f, -20.0f, -0.5f, -13.0f };
           const float pans[] { -0.4f, 0.3f, 0.0f, 0.75f, -1.0f };
           for (int i = 0; i < ts.size(); ++i)
               if (auto* vp = ts[i]->getVolumePlugin()) { vp->setVolumeDb (vols[i % 5]); vp->setPan (pans[i % 5]); }
           if (ts.size() > 1) ts[1]->setMute (true);
           if (! ts.isEmpty()) ts[0]->setSoloIsolate (true);
           if (auto mv = e->getMasterVolumePlugin()) mv->setVolumeDb (-1.5f);
           if (! ts.isEmpty())
           {
               // a Tonkori EQ with one band moved, and a send at -9 dB
               auto proc = tonkori::fx::create ("eq.parametric");
               juce::PluginDescription d;
               proc->fillInPluginDescription (d);
               auto plug = e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
               ts[0]->pluginList.insertPlugin (plug, 0, nullptr);
               if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get()))
                   if (auto* inst = ext->getAudioPluginInstance())
                       for (auto* prm : inst->getParameters())
                           if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && rp->getParameterID() == "b3.gain")
                               rp->setValueNotifyingHost (rp->convertTo0to1 (4.5f));
               auto send = e->getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
               ts[0]->pluginList.insertPlugin (send, -1, nullptr);
               if (auto* s = dynamic_cast<te::AuxSendPlugin*> (send.get())) s->setGainDb (-9.0f);
           }
       },
       [] { return juce::String(); }, 1500);

    S ("Save, then open the session again: every volume, pan, mute, solo-safe, send and plug-in setting comes back as saved", [this, fingerprint]
       {
           invoke (Cmd::save);
           persistBefore = fingerprint();
           persistFile = current();
           mc.loadEdit (persistFile);
       },
       [this, fingerprint]
       {
           const auto after = fingerprint();
           juce::StringArray diffs;
           for (int i = 0; i < juce::jmax (persistBefore.size(), after.size()); ++i)
               if (persistBefore[i] != after[i])
                   diffs.add ("saved \"" + persistBefore[i] + "\", opened \"" + after[i] + "\"");
           for (auto& d : diffs) log ("  " + d);
           if (current() != persistFile) return "opened " + current().getFileName() + ", not " + persistFile.getFileName();
           return diffs.isEmpty() ? juce::String() : juce::String (diffs.size()) + " differences, first: " + diffs[0];
       }, 3500);

    S ("Classic Console on, the mixer hidden: three tracks added, the session saved and opened again", [this, fingerprint]
       {
           if (edit() == nullptr || mc.view == nullptr) return;
           consoleWasOn = mc.view->consoleView;
           mixerWasShown = mc.view->showMixer;
           if (! mc.view->consoleView) invoke (Cmd::classicConsole);           // every track there now gets its modules
           if (mc.view->showMixer) invoke (Cmd::toggleMixer);                  // hidden: the tracks below are not shown yet
           edit()->ensureNumberOfAudioTracks (te::getAudioTracks (*edit()).size() + 3);
           invoke (Cmd::save);
           consoleBefore = fingerprint();
           mc.loadEdit (current());
       },
       [this] { return edit() != nullptr && ! consoleBefore.isEmpty() ? juce::String() : juce::String ("no session"); }, 3500);

    S ("Classic Console on: the mixer shown on the session just opened adds nothing to it (it opens as saved)", [this]
       {
           if (mc.view != nullptr && ! mc.view->consoleView) invoke (Cmd::classicConsole);
           if (mc.view != nullptr && ! mc.view->showMixer) invoke (Cmd::toggleMixer);
       },
       [this, fingerprint]
       {
           const auto after = fingerprint();
           juce::StringArray diffs;
           for (int i = 0; i < juce::jmax (consoleBefore.size(), after.size()); ++i)
               if (consoleBefore[i] != after[i])
                   diffs.add ("saved \"" + consoleBefore[i] + "\", now \"" + after[i] + "\"");
           for (auto& d : diffs) log ("  " + d);
           // back as the robot found it
           if (mc.view != nullptr && mc.view->consoleView != consoleWasOn) invoke (Cmd::classicConsole);
           if (mc.view != nullptr && mc.view->showMixer != mixerWasShown) invoke (Cmd::toggleMixer);
           return diffs.isEmpty() ? juce::String() : juce::String (diffs.size()) + " differences, first: " + diffs[0];
       }, 2500);
}
