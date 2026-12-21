// Included by Robot.inc inside the File menu script, after the ADM steps (the session holds tracks and clips by then).
// The owner's fixes of 13 Dec, through the keys and commands as he uses them: Cmd-D on a track, a clip and a time
// selection; Save greyed once saved; Collapse All and back; the tools on their first letters.
{
    auto pressKey = [this] (juce::KeyPress k)
    {
        if (auto* top = mc.getTopLevelComponent())
            if (auto* peer = top->getPeer()) { mc.grabKeyboardFocus(); peer->handleKeyPress (k); }
    };
    auto cmdD = [pressKey] { pressKey (juce::KeyPress ('d', juce::ModifierKeys::commandModifier, 'd')); };
    auto before = std::make_shared<int> (0);
    auto clipboardBefore = std::make_shared<const void*> (nullptr);
    auto firstName = std::make_shared<juce::String>();

    auto userPluginCount = [] (te::AudioTrack& t)
    {
        int n = 0;
        for (auto* p : t.pluginList) if (! isInternal (p)) ++n;
        return n;
    };

    auto namesWere = std::make_shared<juce::String>();
    auto trackNames = [this]
    {
        juce::StringArray r;
        for (auto* t : tracks()) r.add (t->getName() + (tonkori::groups::isGroup (*t) ? " [group]" : "") + (tonkori::groups::groupOf (*t) != nullptr ? " [in " + tonkori::groups::groupOf (*t)->getName() + "]" : ""));
        return r.joinIntoString (", ");
    };
    S ("Cmd-D after a click on a track header: the track is duplicated right under it, with its clips and plug-ins (as in Live)",
       [this, cmdD, before, firstName, namesWere, trackNames]
       {
           *before = tracks().size();
           *namesWere = trackNames();
           // a name of its own (a default "Track N" is numbered by place, so a copy of one reads "Track 2", as in Live)
           if (auto* t = tracks().getFirst()) { transaction ("Rename"); t->setName ("Lead Vox"); *firstName = t->getName(); mc.selectionManager.selectOnly (t); }
           mc.view->trackFocus = true;
           cmdD();
       },
       [this, before, firstName, userPluginCount, namesWere, trackNames]
       {
           auto ts = tracks();
           if (ts.size() != *before + 1) return "tracks " + juce::String (ts.size()) + " (was " + juce::String (*before) + ")";
           if (ts[1]->getName() != *firstName) return "the copy under it is " + ts[1]->getName() + "; before: " + *namesWere + "; after: " + trackNames();
           if (ts[1]->getClips().size() != ts[0]->getClips().size()) return juce::String ("the copy's clips differ");
           if (userPluginCount (*ts[1]) != userPluginCount (*ts[0])) return juce::String ("the copy's plug-ins differ");
           return juce::String();
       }, 1500);
    S ("Undo takes the duplicated track back", [this] { invoke (Cmd::undo); },
       [this, before] { return tracks().size() == *before ? juce::String() : "tracks " + juce::String (tracks().size()); }, 1000);

    struct Original { te::EditItemID track; double end = 0; juce::String name; };
    auto orig = std::make_shared<Original>();
    S ("Cmd-D on a clip: a copy right after it, selected, the clipboard untouched", [this, cmdD, before, clipboardBefore, orig]
       {
           *clipboardBefore = te::Clipboard::getInstance()->getContent();
           *before = clips().size();
           for (auto* c : clips())
               if (! tonkori::takes::isTake (*c))
               {
                   *orig = { c->getTrack()->itemID, c->getPosition().getEnd().inSeconds(), c->getName() };
                   mc.selectionManager.selectOnly (c);
                   break;
               }
           mc.view->trackFocus = false;
           mc.view->timeSelection.reset();
           cmdD();
       },
       [this, clipboardBefore, orig]
       {
           if (te::Clipboard::getInstance()->getContent() != *clipboardBefore) return juce::String ("the clipboard changed");
           auto sel = mc.selectionManager.getItemsOfType<te::Clip>();
           if (sel.size() != 1) return "the copy is not the selection (" + juce::String (sel.size()) + " selected)";
           auto* c = sel.getFirst();
           return c->getTrack()->itemID == orig->track && std::abs (c->getPosition().getStart().inSeconds() - orig->end) < 1e-6 && c->getName() == orig->name
                    ? juce::String() : juce::String ("the copy is not right after the clip on its track");
       }, 1200);
    S ("Undo takes the clip copy back", [this] { invoke (Cmd::undo); },
       [this, before] { return clips().size() == *before ? juce::String() : "clips " + juce::String (clips().size()); }, 1000);

    S ("Cmd-D on a time selection: the selection moves on to the copy, the clipboard untouched", [this, cmdD, clipboardBefore]
       {
           *clipboardBefore = te::Clipboard::getInstance()->getContent();
           mc.selectionManager.deselectAll();
           mc.view->trackFocus = false;
           mc.view->timeSelection = te::TimeRange (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (3.0));
           mc.view->rangeTracks.clear();
           if (auto* t = tracks().getFirst()) mc.view->rangeTracks.add (t->itemID);
           cmdD();
       },
       [this, clipboardBefore]
       {
           if (te::Clipboard::getInstance()->getContent() != *clipboardBefore) return juce::String ("the clipboard changed");
           auto ts = mc.view->timeSelection;
           return ts && std::abs (ts->getStart().inSeconds() - 3.0) < 1e-6 && std::abs (ts->getEnd().inSeconds() - 5.0) < 1e-6
                    ? juce::String() : juce::String ("the time selection did not move on to the copy");
       }, 1200);
    S ("Undo the time duplicate", [this] { invoke (Cmd::undo); mc.view->timeSelection.reset(); mc.view->rangeTracks.clear(); },
       [] { return juce::String(); }, 600);

    auto saveActive = [this]
    {
        juce::ApplicationCommandInfo info (Cmd::save);
        mc.getCommandInfo (Cmd::save, info);
        return (info.flags & juce::ApplicationCommandInfo::isDisabled) == 0;
    };
    S ("File > Save greys once saved, and comes back with an edit", [this]
       {
           invoke (Cmd::save);
       },
       [this, saveActive]
       {
           if (edit()->hasChangedSinceSaved()) return juce::String ("still edited after Save");
           if (saveActive()) return juce::String ("Save is still enabled with nothing to save");
           return juce::String();
       }, 1500);
    S ("Two seconds later, with nothing done, Save is still greyed (nothing writes to the session while idle)", [] {},
       [this, saveActive] { return saveActive() || edit()->hasChangedSinceSaved() ? juce::String ("the idle session became edited") : juce::String(); }, 2000);
    S ("An edit makes Save available again; Undo back to the saved point greys it again", [this]
       {
           transaction ("Rename");
           if (auto* t = tracks().getFirst()) t->setName (t->getName() + " x");
       },
       [this, saveActive] { return saveActive() ? juce::String() : juce::String ("Save is greyed after an edit"); }, 800);
    S ("Undo back to the saved point: clean, Save greyed", [this] { invoke (Cmd::undo); },
       [this, saveActive] { return ! edit()->hasChangedSinceSaved() && ! saveActive() ? juce::String() : juce::String ("still edited after undoing back to the saved point"); }, 800);

    // The owner, 14 Dec: "the save function still doesn't seem to get greyed out when the save has been done". With
    // plug-ins on the tracks it came back by itself: many plug-ins tell the host something changed when nothing did
    // (as their window opens, a general refresh, a knob touched and let go where it was), and the engine counted each
    // as an edit half a second later. Now a report counts only if the plug-in's settings differ from those saved.
    auto robotPlugin = std::make_shared<te::Plugin::Ptr>();
    auto robotInstance = [robotPlugin]() -> juce::AudioPluginInstance*
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (robotPlugin->get())) return ext->getAudioPluginInstance();
        return nullptr;
    };
    S ("A plug-in on a track, its window open, then File > Save: Save greys and stays greyed", [this, robotPlugin]
       {
           auto proc = tonkori::fx::create ("eq.parametric");
           juce::PluginDescription d;
           if (proc != nullptr) proc->fillInPluginDescription (d);
           if (auto* t = tracks().getFirst())
               if (auto pl = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
               {
                   t->pluginList.insertPlugin (pl, 0, nullptr);
                   *robotPlugin = pl;
                   pl->showWindowExplicitly();
               }
           juce::Timer::callAfterDelay (500, [this] { invoke (Cmd::save); });
       },
       [this, saveActive, robotPlugin]
       {
           if (*robotPlugin == nullptr) return juce::String ("no plug-in");
           return edit()->hasChangedSinceSaved() || saveActive() ? juce::String ("edited again after Save, with a plug-in window open") : juce::String();
       }, 2600);
    S ("The plug-in reports changes it did not make (a refresh, a value sent again, a knob touched and let go): Save stays greyed",
       [robotInstance]
       {
           if (auto* inst = robotInstance())
           {
               inst->updateHostDisplay();                                           // every flag set: what a bare refresh sends
               if (auto* prm = inst->getParameters()[1])
               {
                   prm->sendValueChangedMessageToListeners (prm->getValue());       // the value it already had
                   prm->beginChangeGesture();
                   prm->endChangeGesture();
               }
           }
       },
       [this, saveActive, robotInstance]
       {
           if (robotInstance() == nullptr) return juce::String ("no plug-in");
           return edit()->hasChangedSinceSaved() || saveActive() ? juce::String ("a report that changed nothing marked the session edited") : juce::String();
       }, 2000);
    S ("A setting moved in the plug-in's window: Save is available", [robotInstance]
       {
           if (auto* inst = robotInstance())
               if (auto* prm = inst->getParameters()[1]) prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.2f : 0.8f);
       },
       [saveActive] { return saveActive() ? juce::String() : juce::String ("Save is greyed after a plug-in setting moved"); }, 2000);
    auto beforeSaveAs = std::make_shared<juce::File>();
    S ("File > Save As: the copy is now the session, and Save greys and stays greyed", [this, beforeSaveAs]
       {
           *beforeSaveAs = tonkori::session::editFile (*edit());
           mc.saveSessionAsFile (tonkori::session::editFile (*edit()).getSiblingFile ("Robot Save As" + tonkori::session::extension));
       },
       [this, saveActive]
       {
           if (tonkori::session::editFile (*edit()).getFileNameWithoutExtension() != "Robot Save As") return juce::String ("still on the old file");
           return edit()->hasChangedSinceSaved() || saveActive() ? juce::String ("edited after Save As") : juce::String();
       }, 2500);
    S ("The plug-in taken off and the session saved back where it was", [this, robotPlugin, original = beforeSaveAs]
       {
           if (*robotPlugin != nullptr) { (*robotPlugin)->hideWindowForShutdown(); (*robotPlugin)->deleteFromParent(); robotPlugin->reset(); }
           const auto copy = tonkori::session::editFile (*edit());
           if (*original != juce::File()) mc.saveSessionAsFile (*original);
           if (copy != *original) copy.deleteFile();
       },
       [this, saveActive]
       {
           return edit()->hasChangedSinceSaved() || saveActive() ? juce::String ("edited after saving back") : juce::String();
       }, 2000);

    // Dry/Wet on every effect (the owner, 14 Dec: "control the mix intensity of the effect in the timeline ... automate
    // it"): a knob in the effect's window header, its percentage on the insert slot, a lane from the right-click menu
    auto dwPlugin = std::make_shared<te::Plugin::Ptr>();
    auto dwParam = [dwPlugin]() -> te::AutomatableParameter*
    {
        return *dwPlugin != nullptr ? tonkori::automation::dryWetOf (**dwPlugin) : nullptr;
    };
    S ("An effect's window: Dry/Wet in its header, at 100%", [this, dwPlugin]
       {
           auto proc = tonkori::fx::create ("eq.parametric");
           juce::PluginDescription d;
           if (proc != nullptr) proc->fillInPluginDescription (d);
           if (auto* t = tracks().getFirst())
               if (auto pl = edit()->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
               {
                   t->pluginList.insertPlugin (pl, 0, nullptr);
                   *dwPlugin = pl;
                   pl->showWindowExplicitly();
               }
       },
       [dwParam]
       {
           auto knobs = allById ("plugin.drywet");
           if (dwParam() == nullptr) return juce::String ("the effect has no Dry/Wet");
           if (knobs.isEmpty() || ! knobs.getFirst()->isShowing()) return juce::String ("no Dry/Wet knob in the window's header");
           auto* s = dynamic_cast<juce::Slider*> (knobs.getFirst());
           return s != nullptr && std::abs (s->getValue() - 1.0) < 1.0e-6 && dwParam()->getCurrentValueAsString() == "100%"
                      ? juce::String() : juce::String ("not at 100%");
       }, 1500);
    S ("The Dry/Wet knob turned to 40%: the insert slot reads 40%", [this, dwParam]
       {
           // the mixer as it comes, whatever an earlier robot run left (on the build Mac the robots share one set of
           // settings, and the chaos run's random commands can dock it): floating, the desk, nothing folded. Docked, the
           // desk is too short for its strips and folds each strip's inserts to one line of names, with no slot to read
           mc.props().setValue ("tkMixerDocked", false);
           for (auto* key : { "tkDeskFoldTracks", "tkDeskFoldBuses", "tkDeskFoldOutputs", "tkDeskWide", "tkDeskFoldInserts", "tkDeskFoldSends" })
               mc.props().setValue (key, false);
           if (mc.view->consoleView) invoke (Cmd::classicConsole);
           mc.view->showMixer = true;                     // the mixer open, so its insert slots are there to read
           mc.placeMixer();
           if (mc.mixer != nullptr) for (int o = 0; o <= 5; ++o) mc.mixer->setDeskOption (o, false);
           // and room for the desk's strips whole: on the build Mac's short screen the desk would fold each strip's
           // inserts to one line where its window stops (Build 70)
           if (mc.mixer != nullptr) { mc.mixer->deskBandsAsTheyCome(); mc.mixer->setDeskRoomForRobot (1040); }
           mc.view->changed();
           auto knobs = allById ("plugin.drywet");
           if (auto* s = knobs.isEmpty() ? nullptr : dynamic_cast<juce::Slider*> (knobs.getFirst()))
           {
               s->onDragStart();
               s->setValue (0.4, juce::sendNotificationSync);
               s->onDragEnd();
           }
       },
       [this, dwParam, dwPlugin]
       {
           if (dwParam() == nullptr || std::abs (dwParam()->getCurrentValue() - 0.4f) > 1.0e-4f) return juce::String ("Dry/Wet did not move to 40%");
           juce::Array<tonkori::ui::InsertSlot*> slots;
           auto& desktop = juce::Desktop::getInstance();
           for (int i = 0; i < desktop.getNumComponents(); ++i) collectSlots (desktop.getComponent (i), slots);
           for (auto* sl : slots)
               if (sl->getPlugin() == dwPlugin->get() && std::abs (sl->shownDryWet() - 0.4f) < 1.0e-3f) return juce::String();
           return "no insert slot shows 40% (" + juce::String (slots.size()) + " slots; " + mixerWhere() + ")";
       }, 2000);
    S ("Edit > Undo: Dry/Wet back to 100%", [this] { invoke (Cmd::undo); },
       [dwParam] { return dwParam() != nullptr && std::abs (dwParam()->getCurrentValue() - 1.0f) < 1.0e-4f ? juce::String() : juce::String ("still not 100%"); }, 800);
    auto dwMenuSeen = std::make_shared<juce::StringArray>();
    S ("Right-click the track > Automation > Dry/Wet Lanes > the effect: its Dry/Wet lane shows", [this, dwPlugin, dwMenuSeen]
       {
           auto* t = tracks().getFirst();
           dwMenuSeen->clear();
           if (t == nullptr || *dwPlugin == nullptr) { dwMenuSeen->add ("no track or effect"); return; }
           juce::PopupMenu m;
           tonkori::ui::addAutomationMenu (m, *mc.view, *t);
           std::function<bool (const juce::PopupMenu&, bool)> pick = [&] (const juce::PopupMenu& menu, bool inside)
           {
               for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
               {
                   auto& item = it.getItem();
                   if (inside) dwMenuSeen->add (item.text);
                   if (item.subMenu != nullptr && pick (*item.subMenu, inside || item.text == "Dry/Wet Lanes")) return true;
                   if (inside && item.text == (*dwPlugin)->getName() && item.action) { item.action(); return true; }
               }
               return false;
           };
           pick (m, false);
       },
       [this, dwParam, dwMenuSeen]
       {
           auto* t = tracks().getFirst();
           return t != nullptr && dwParam() != nullptr && tonkori::automation::lanes (*t).contains (dwParam()) ? juce::String()
                      : "no Dry/Wet lane (menu items: " + dwMenuSeen->joinIntoString (", ") + (dwParam() == nullptr ? "; the effect has no Dry/Wet" : "") + ")";
       }, 800);
    S ("The effect taken off, its lane with it, and the session saved", [this, dwPlugin]
       {
           if (auto* t = tracks().getFirst())
               if (auto* p = tonkori::automation::dryWetOf (**dwPlugin)) tonkori::automation::show (*t, *p, false);
           if (*dwPlugin != nullptr) { (*dwPlugin)->hideWindowForShutdown(); (*dwPlugin)->deleteFromParent(); dwPlugin->reset(); }
           invoke (Cmd::save);
       },
       [this] { return edit()->hasChangedSinceSaved() ? juce::String ("edited after the save") : juce::String(); }, 1500);

    // Record one track into another (the owner, 15 Dec, "like in Ableton"): a new track's input menu lists the first
    // track from Pre FX, Post FX and Post Mixer; Post FX chosen, the input button says so; Undo takes it back
    auto rfMenu = std::make_shared<std::optional<tonkori::ui::ShownMenu>>();
    auto rfCount = std::make_shared<int> (0);
    auto rfHeaderInput = [this] (te::AudioTrack& t) -> juce::Button*
    {
        auto& desktop = juce::Desktop::getInstance();
        std::function<juce::Component* (juce::Component*)> header = [&] (juce::Component* c) -> juce::Component*
        {
            if (c == nullptr) return nullptr;
            if (c->getComponentID() == "arrange.header" && c->getProperties()["track"].toString() == t.itemID.toString()) return c;
            for (auto* k : c->getChildren()) if (auto* f = header (k)) return f;
            return nullptr;
        };
        for (int i = 0; i < desktop.getNumComponents(); ++i)
            if (auto* h = header (desktop.getComponent (i)))
                return dynamic_cast<juce::Button*> (findChildById (h, "header.input"));
        return nullptr;
    };
    S ("Track > Insert Audio Track: a track to record another into", [this, rfCount] { *rfCount = tracks().size(); invoke (Cmd::insertAudioTrack); },
       [this, rfCount] { return tracks().size() == *rfCount + 1 ? juce::String() : juce::String ("no new track"); }, 1500);
    S ("Its input menu lists the session's tracks: the first one from Pre FX, Post FX and Post Mixer", [this, rfMenu, rfHeaderInput]
       {
           rfMenu->reset();
           auto* t = tracks().getLast();
           auto* b = t != nullptr ? rfHeaderInput (*t) : nullptr;
           if (b == nullptr || ! b->onClick) return;
           tonkori::ui::contextMenuHook() = [rfMenu] (tonkori::ui::ShownMenu& m) { *rfMenu = m; };
           b->onClick();
           tonkori::ui::contextMenuHook() = nullptr;
       },
       [this, rfMenu]
       {
           if (! rfMenu->has_value()) return juce::String ("no input menu opened (no input button found on the new track's header)");
           auto* first = tracks().getFirst();
           if (first == nullptr) return juce::String ("no first track");
           juce::StringArray lacks;
           for (auto* place : { "Pre FX", "Post FX", "Post Mixer" })
               if (tonkori::ui::findItem ((*rfMenu)->menu, { first->getName(), place }) == nullptr) lacks.add (first->getName() + " > " + place);
           return lacks.isEmpty() ? juce::String() : "the menu lacks " + lacks.joinIntoString (", ");
       }, 1500);
    S ("Post FX chosen: the input button reads the first track's name and Post FX", [this, rfMenu]
       {
           if (rfMenu->has_value())
               if (auto* first = tracks().getFirst()) tonkori::ui::choose (**rfMenu, { first->getName(), "Post FX" });
       },
       [this, rfHeaderInput]
       {
           auto* t = tracks().getLast();
           auto* first = tracks().getFirst();
           auto* b = t != nullptr ? rfHeaderInput (*t) : nullptr;
           if (b == nullptr || first == nullptr) return juce::String ("no input button");
           const auto want = first->getName() + juce::String::fromUTF8 (" \xc2\xb7 ") + "Post FX";
           const auto cur = tonkori::recordfrom::currentFor (*t);
           return b->getButtonText() == want && cur.source == first && cur.tap == tonkori::recordfrom::Tap::postFx ? juce::String()
                      : "the button reads '" + b->getButtonText() + "', not '" + want + "'";
       }, 1500);
    S ("Edit > Undo twice: the input, then the new track, gone again", [this] { invoke (Cmd::undo); invoke (Cmd::undo); },
       [this, rfCount] { return tracks().size() == *rfCount ? juce::String() : "still " + juce::String (tracks().size()) + " tracks"; }, 1500);

    S ("View > Collapse All Tracks: every track one thin row", [this] { invoke (Cmd::collapseAllTracks); },
       [this] { return tonkori::heights::allCollapsed (*edit()) ? juce::String() : juce::String ("not every track is collapsed"); }, 800);
    S ("Collapse All Tracks again: each back to its own height", [this] { invoke (Cmd::collapseAllTracks); },
       [this] { for (auto* t : tracks()) if (tonkori::heights::isCollapsed (*t)) return "still collapsed: " + t->getName(); return juce::String(); }, 800);

    S ("The tools on their first letters: R, C, A, then S", [this, pressKey]
       {
           mc.selectionManager.deselectAll();
           pressKey (juce::KeyPress ('r', 0, 'r'));
       },
       [this] { return mc.view->tool == tonkori::ui::Tool::range ? juce::String() : juce::String ("R did not choose the Range tool"); }, 500);
    S ("C chooses the Cut tool", [pressKey] { pressKey (juce::KeyPress ('c', 0, 'c')); },
       [this] { return mc.view->tool == tonkori::ui::Tool::split ? juce::String() : juce::String ("C did not choose the Cut tool"); }, 500);
    S ("A chooses the Audition tool", [pressKey] { pressKey (juce::KeyPress ('a', 0, 'a')); },
       [this] { return mc.view->tool == tonkori::ui::Tool::scrub ? juce::String() : juce::String ("A did not choose the Audition tool"); }, 500);
    S ("S chooses the Smart tool", [pressKey] { pressKey (juce::KeyPress ('s', 0, 's')); },
       [this] { return mc.view->tool == tonkori::ui::Tool::smart ? juce::String() : juce::String ("S did not choose the Smart tool"); }, 500);
}
