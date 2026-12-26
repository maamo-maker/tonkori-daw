// Included by EngineSelfTest.cpp, after FreezeRoutingTests.inc (whose helpers it uses). Group 237: what 64.1 deferred.
//   - a bus freezes with what feeds it: its return and inserts are rendered with the tracks that send or play into it,
//     it then plays from its file, and the mix nulls against the live sound
//   - a track that plays into a frozen bus still sends to other buses
//   - changing anything that feeds a frozen bus unfreezes it, naming the track; automation playing, a track that
//     doesn't feed it, a pre-fader feeder's fader and saving the session leave it frozen
//   - when the plug-ins in front of a frozen track's Freeze Point change (a send moved in front of them, one added or
//     taken out),
//     Tonkori freezes it again with the Freeze Point placed anew: no refusal, the engine never re-renders on its own,
//     and the re-freeze is part of the change's undo step, so one Undo puts everything back
#include "engine/Power.h"
#include "model/Routing.h"

namespace freezebustest
{
    namespace pw = tonkori::power;
    namespace rt = tonkori::routing;
    namespace fr = freezeroutingtest;

    inline juce::String result (const pw::FreezeOutcome& o) { return o.error.isEmpty() ? juce::String() : ": " + o.error; }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        check (! (bool) engine.getPropertyStorage().getProperty (te::SettingID::autoFreeze, 1),
               "Freeze 237: the engine never freezes a track again on its own (autoFreeze off): Tonkori does, placing the Freeze Point");

        //======================================================================
        // A bus freezes with what feeds it.
        {
            auto edit = fr::newEdit (engine, dir, "freeze237-bus");
            auto* vox = fr::trackWithClip (*edit, dir, "Vox", 237);
            auto* gtr = fr::trackWithClip (*edit, dir, "Gtr", 238);
            auto* rev = rt::createBus (*edit, "Reverb");
            check (vox != nullptr && gtr != nullptr && rev != nullptr, "Freeze 237: two tracks and a reverb bus");
            if (vox == nullptr || gtr == nullptr || rev == nullptr) return;
            fr::addFilter (*vox, 0, 150.0f, true);
            fr::addFilter (*gtr, 0, 5000.0f, false);
            auto* busFilter = fr::addFilter (*rev, 1, 3000.0f, false);            // after the return, before the fader: rendered
            rt::addSend (*vox, rt::busNumberOf (*rev), false, -6.0f);
            rt::addSend (*gtr, rt::busNumberOf (*rev), false, -9.0f);
            check (busFilter != nullptr, "Freeze 237: a filter on the bus");
            if (busFilter == nullptr) return;

            const juce::Array<te::Track*> all { vox, gtr, rev }, direct { vox, gtr }, busAlone { rev };
            const auto liveAll = fr::asHeard (*edit, all, dir.getChildFile ("f237-all-live.wav"));
            const auto liveDirect = fr::asHeard (*edit, direct, dir.getChildFile ("f237-direct-live.wav"));
            const auto busPart = fr::minus (liveAll, liveDirect);
            check (fr::rmsDb (busPart) > -60.0, "Freeze 237: before freezing, the bus sounds (" + juce::String (fr::rmsDb (busPart), 1) + " dB RMS)");

            auto& um = edit->getUndoManager();
            um.beginNewTransaction();
            const auto out = pw::freezeAsStep (*rev, true);
            check (out.error.isEmpty() && pw::isFrozen (*rev) && out.bus && out.feeders == 2,
                   "Freeze 237: the bus freezes with the two tracks that feed it (" + juce::String (out.feeders) + " rendered with it)" + result (out));
            auto* ret = rt::returnOf (*rev);
            check (ret != nullptr && ret->isFrozen() && busFilter->isFrozen() && fr::indexOfFreezePoint (*rev) == 2,
                   "Freeze 237: its return and its filter are rendered; the Freeze Point comes after them (index " + juce::String (fr::indexOfFreezePoint (*rev)) + ")");
            check (rev->state[pw::freezeWithProp].toString().contains (vox->itemID.toString()) && rev->state[pw::freezeWithProp].toString().contains (gtr->itemID.toString()),
                   "Freeze 237: the bus records what it was rendered with (" + rev->state[pw::freezeWithProp].toString() + ")");
            const auto line = pw::describeFreeze (*rev, out, true);
            check (line.contains ("with what feeds it") && line.contains ("2 tracks") && ! fr::mentionsTheEngine (line),
                   "Freeze 237: the status line says so, in Tonkori's words: \"" + line + "\"");
            check (um.getUndoDescription() == "Freeze Reverb", "Freeze 237: one undo step, \"Freeze Reverb\" (got \"" + um.getUndoDescription() + "\")");

            const auto frozenAll = fr::asHeard (*edit, all, dir.getChildFile ("f237-all-frozen.wav"));
            const auto frozenBus = fr::asHeard (*edit, busAlone, dir.getChildFile ("f237-bus-frozen.wav"));
            check (fr::largestDifference (liveAll, frozenAll) < fr::nullLimit,
                   "Freeze 237: with the bus frozen, the mix nulls against the live sound (" + fr::dbfs (fr::largestDifference (liveAll, frozenAll)) + ")");
            check (fr::largestDifference (busPart, frozenBus) < fr::nullLimit,
                   "Freeze 237: the frozen bus plays from its file: alone, it is what its tracks sent it (" + fr::dbfs (fr::largestDifference (busPart, frozenBus)) + ")");

            if (um.getUndoDescription() == "Freeze Reverb")
            {
                um.undo();
                check (! pw::isFrozen (*rev) && fr::indexOfFreezePoint (*rev) < 0 && ! rev->state.hasProperty (pw::freezeWithProp) && ! ret->isFrozen() && ! busFilter->isFrozen(),
                       "Freeze 237: Edit > Undo unfreezes the bus in one step, its return and filter live, nothing left behind");
                // a freeze made outside a step (as FreezeGuard makes them) writes nothing into the undo history: anything it
                // wrote there after an Undo would clear every Redo (engine patch 0038)
                const auto v = pw::applyFreeze (*vox, true);
                pw::applyFreeze (*vox, false);
                check (v.error.isEmpty() && um.canRedo() && um.getRedoDescription() == "Freeze Reverb",
                       "Freeze 237: a freeze outside a step writes nothing into the undo history: Redo is still there (\"" + um.getRedoDescription() + "\")");
                um.redo();
                check (pw::isFrozen (*rev) && ret->isFrozen() && busFilter->isFrozen(), "Freeze 237: Edit > Redo freezes it again");
                const auto redone = fr::asHeard (*edit, all, dir.getChildFile ("f237-all-redone.wav"));
                check (fr::largestDifference (liveAll, redone) < fr::nullLimit, "Freeze 237: and it sounds as before (" + fr::dbfs (fr::largestDifference (liveAll, redone)) + ")");
            }
            pw::applyFreeze (*rev, false);
        }

        //======================================================================
        // Tracks that play into a frozen bus still send to other buses; a frozen track feeding a frozen bus too.
        {
            auto edit = fr::newEdit (engine, dir, "freeze237-drums");
            auto* kick = fr::trackWithClip (*edit, dir, "Kick", 240);
            auto* snare = fr::trackWithClip (*edit, dir, "Snare", 241);
            auto* drums = rt::createBus (*edit, "Drum Bus");
            auto* room = rt::createBus (*edit, "Room");
            check (kick != nullptr && snare != nullptr && drums != nullptr && room != nullptr, "Freeze 237: a kick, a snare, a drum bus and a room bus");
            if (kick == nullptr || snare == nullptr || drums == nullptr || room == nullptr) return;
            fr::addFilter (*kick, 0, 2500.0f, false);
            fr::addFilter (*snare, 0, 200.0f, true);
            fr::addFilter (*drums, 1, 6000.0f, false);
            fr::addEq (*room, 1, -9.0f);
            kick->getOutput().setOutputToTrack (drums);
            snare->getOutput().setOutputToTrack (drums);
            rt::addSend (*kick, rt::busNumberOf (*room), false, -12.0f);

            const juce::Array<te::Track*> all { kick, snare, drums, room }, noRoom { kick, snare, drums };
            const auto live = fr::asHeard (*edit, all, dir.getChildFile ("f237d-live.wav"));
            const auto liveNoRoom = fr::asHeard (*edit, noRoom, dir.getChildFile ("f237d-noroom-live.wav"));
            check (fr::rmsDb (fr::minus (live, liveNoRoom)) > -70.0, "Freeze 237: before freezing, the kick's send to the room sounds ("
                                                                     + juce::String (fr::rmsDb (fr::minus (live, liveNoRoom)), 1) + " dB RMS)");
            const auto out = pw::freezeAsStep (*drums, true);
            check (out.error.isEmpty() && pw::isFrozen (*drums) && out.feeders == 2,
                   "Freeze 237: the drum bus freezes with the two tracks that play into it (" + juce::String (out.feeders) + ")" + result (out));
            check (kick->getOutput().getDestinationTrack() == drums && snare->getOutput().getDestinationTrack() == drums,
                   "Freeze 237: the kick and snare still play into the drum bus (their outputs put back after the render)");
            const auto frozen = fr::asHeard (*edit, all, dir.getChildFile ("f237d-frozen.wav"));
            const auto frozenNoRoom = fr::asHeard (*edit, noRoom, dir.getChildFile ("f237d-noroom-frozen.wav"));
            check (fr::largestDifference (live, frozen) < fr::nullLimit,
                   "Freeze 237: with the drum bus frozen, the kick's send to the room still plays: the mix nulls (" + fr::dbfs (fr::largestDifference (live, frozen)) + ")");
            check (fr::largestDifference (liveNoRoom, frozenNoRoom) < fr::nullLimit,
                   "Freeze 237: and the drum bus alone with its tracks is not heard twice (" + fr::dbfs (fr::largestDifference (liveNoRoom, frozenNoRoom)) + ")");

            // a frozen track that plays into a frozen bus
            pw::applyFreeze (*drums, false);
            const auto k = pw::applyFreeze (*kick, true);
            const auto d = pw::applyFreeze (*drums, true);
            check (k.error.isEmpty() && d.error.isEmpty() && pw::isFrozen (*kick) && pw::isFrozen (*drums),
                   "Freeze 237: the kick frozen, then the drum bus it plays into" + result (k) + result (d));
            const auto both = fr::asHeard (*edit, all, dir.getChildFile ("f237d-both-frozen.wav"));
            check (fr::largestDifference (live, both) < fr::nullLimit, "Freeze 237: both frozen, the mix nulls (" + fr::dbfs (fr::largestDifference (live, both)) + ")");
            pw::applyFreeze (*drums, false);
            pw::applyFreeze (*kick, false);
        }

        //======================================================================
        // FreezeGuard: changing what feeds a frozen bus unfreezes it, naming the track; nothing else does.
        {
            auto edit = fr::newEdit (engine, dir, "freeze237-guard");
            auto* vox = fr::trackWithClip (*edit, dir, "Vox", 242);
            auto* gtr = fr::trackWithClip (*edit, dir, "Gtr", 243);
            auto* keys = fr::trackWithClip (*edit, dir, "Keys", 244);
            auto* rev = rt::createBus (*edit, "Reverb");
            check (vox != nullptr && gtr != nullptr && keys != nullptr && rev != nullptr, "Freeze 237: three tracks and a reverb bus");
            if (vox == nullptr || gtr == nullptr || keys == nullptr || rev == nullptr) return;
            fr::addFilter (*vox, 0, 150.0f, true);
            auto* gtrFilter = fr::addFilter (*gtr, 0, 5000.0f, false);
            fr::addFilter (*rev, 1, 3000.0f, false);
            rt::addSend (*vox, rt::busNumberOf (*rev), false, -6.0f);              // post-fader: Vox's fader shapes what reaches the bus
            rt::addSend (*gtr, rt::busNumberOf (*rev), true, -9.0f);               // pre-fader: Gtr's fader does not

            // automation on Vox's fader: it moves as it plays (the engine writes its value into the session), which is no edit
            auto* vp = vox->getVolumePlugin();
            check (vp != nullptr, "Freeze 237: Vox has a fader");
            if (vp == nullptr) return;
            auto& curve = vp->volParam->getCurve();
            curve.addPoint (0_tp, 0.6f, 0.0f, nullptr);
            curve.addPoint (te::TimePosition::fromSeconds (fr::seconds), 0.9f, 0.0f, nullptr);
            vp->volParam->updateStream();
            fr::pump (100);

            pw::FreezeGuard guard (*edit);
            juce::String bus, by;
            guard.onBusUnfrozen = [&] (const juce::String& b, const juce::String& f) { bus = b; by = f; };
            auto freeze = [&]
            {
                bus = {}; by = {};
                pw::applyFreeze (*rev, false);
                const auto o = pw::applyFreeze (*rev, true);
                return o.error.isEmpty() && pw::isFrozen (*rev);
            };

            check (freeze(), "Freeze 237: the bus freezes");
            for (double s : { 1.0, 3.0, 6.0, 9.0 })
            {
                vp->volParam->updateFromAutomationSources (te::TimePosition::fromSeconds (s));
                fr::pump (40);
            }
            guard.checkBuses();
            check (pw::isFrozen (*rev) && bus.isEmpty(), "Freeze 237: automation playing on a feeder's fader is no edit: the bus stays frozen"
                                                         + (bus.isEmpty() ? juce::String() : " (unfrozen, naming " + by + ")"));

            if (auto* k = keys->getVolumePlugin()) k->setVolumeDb (-4.0f);         // a track that doesn't feed it
            if (auto* g = gtr->getVolumePlugin()) g->setVolumeDb (-5.0f);          // a pre-fader feeder's fader
            te::EditFileOperations (*edit).save (true, true, false);
            fr::pump (100);
            guard.checkBuses();
            check (pw::isFrozen (*rev) && bus.isEmpty(), "Freeze 237: a track that doesn't feed it, a pre-fader feeder's fader and saving the session leave it frozen"
                                                         + (bus.isEmpty() ? juce::String() : " (unfrozen, naming " + by + ")"));

            struct Change { juce::String what, who; std::function<void()> make; };
            const std::vector<Change> changes {
                { "a feeder's send level", "Gtr", [&] { if (auto* s = rt::findSend (*gtr, rt::busNumberOf (*rev))) s->setGainDb (-3.0f); } },
                { "a feeder's clip moved", "Vox", [&] { if (auto* c = vox->getClips().getFirst()) c->setStart (te::TimePosition::fromSeconds (0.25), false, true); } },
                { "a feeder's plug-in setting", "Gtr", [&] { if (auto* f = dynamic_cast<te::LowPassPlugin*> (gtrFilter)) f->frequencyValue = 4321.0f; } },
                { "a feeder muted", "Vox", [&] { vox->setMute (true); } },
                { "a track now sending to it", "Keys", [&] { rt::addSend (*keys, rt::busNumberOf (*rev), false, -10.0f); } },
            };
            for (auto& c : changes)
            {
                check (freeze(), "Freeze 237: the bus freezes again before " + c.what);
                c.make();
                fr::pump (40);
                guard.checkBuses();
                check (! pw::isFrozen (*rev) && bus == "Reverb" && by == c.who,
                       "Freeze 237: " + c.what + " unfreezes the bus, naming " + c.who + " (frozen " + juce::String ((int) pw::isFrozen (*rev)) + ", named \"" + by + "\")");
            }
            vox->setMute (false);
            pw::applyFreeze (*rev, false);
        }

        //======================================================================
        // A bus with nothing playing into it: Tonkori's own words.
        {
            auto edit = fr::newEdit (engine, dir, "freeze237-empty-bus");
            auto* spare = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr).get();
            auto* bus = rt::createBus (*edit, "FX");
            if (spare == nullptr || bus == nullptr) { check (false, "Freeze 237: an empty track and a bus"); return; }
            rt::addSend (*spare, rt::busNumberOf (*bus), false, 0.0f);
            const auto out = pw::freezeAsStep (*bus, true);
            check (out.error.containsIgnoreCase ("nothing to freeze") && out.error.containsIgnoreCase ("nothing plays into it") && ! pw::isFrozen (*bus) && ! fr::mentionsTheEngine (out.error),
                   "Freeze 237: a bus with nothing playing into it says so: \"" + out.error + "\"");
            check (fr::indexOfFreezePoint (*bus) < 0 && ! bus->state.hasProperty (pw::freezeWithProp), "Freeze 237: and nothing is left behind");
        }

        //======================================================================
        // The plug-ins in front of a frozen track's Freeze Point change: Tonkori freezes it again, in the same undo step.
        {
            auto edit = fr::newEdit (engine, dir, "freeze237-chain");
            auto* bass = fr::trackWithClip (*edit, dir, "Bass", 245);
            auto* cue = rt::createBus (*edit, "Cue: Singer");
            auto* rev = rt::createBus (*edit, "Reverb");
            if (bass == nullptr || cue == nullptr || rev == nullptr) { check (false, "Freeze 237: a track and two buses"); return; }
            auto* hp = fr::addFilter (*bass, 0, 120.0f, true);
            auto* lp = fr::addFilter (*bass, 1, 4000.0f, false);
            auto* send = rt::addSend (*bass, rt::busNumberOf (*cue), true, -6.0f);
            if (hp == nullptr || lp == nullptr || send == nullptr) { check (false, "Freeze 237: two inserts and a pre-fader send"); return; }

            const juce::Array<te::Track*> main { bass }, withCue { bass, cue };
            const auto mainLive = fr::asHeard (*edit, main, dir.getChildFile ("f237c-main-live.wav"));

            pw::FreezeGuard guard (*edit);
            juce::String said;
            guard.onRefrozen = [&] (const juce::String& l) { said = l; };
            auto& um = edit->getUndoManager();
            um.beginNewTransaction();
            const auto first = pw::freezeAsStep (*bass, true);
            check (first.error.isEmpty() && pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 2, "Freeze 237: the bass freezes, its Freeze Point after both inserts" + result (first));
            const auto chainBefore = fr::chainOf (*bass);

            // the send moved in front of the low-pass, as one step of the undo history
            um.beginNewTransaction ("Move send");
            bass->state.moveChild (bass->state.indexOf (send->state), bass->state.indexOf (lp->state), &um);
            fr::pump (400);
            check (pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 1 && hp->isFrozen() && ! lp->isFrozen() && lp->isEnabled() && ! send->isFrozen() && send->isEnabled(),
                   "Freeze 237: a send moved in front of a frozen plug-in: frozen again, the Freeze Point before the send, the plug-in after it live (frozen "
                   + juce::String ((int) pw::isFrozen (*bass)) + ", Freeze Point at " + juce::String (fr::indexOfFreezePoint (*bass)) + ")");
            check (said.contains ("frozen again") && said.contains ("1 plug-in") && ! fr::mentionsTheEngine (said),
                   "Freeze 237: the status line says so, in Tonkori's words: \"" + said + "\"");
            check (um.getUndoDescription() == "Move send", "Freeze 237: the re-freeze is part of the move's undo step (got \"" + um.getUndoDescription() + "\")");

            const auto mainFrozen = fr::asHeard (*edit, main, dir.getChildFile ("f237c-main-frozen.wav"));
            const auto cueFrozen = fr::asHeard (*edit, withCue, dir.getChildFile ("f237c-cue-frozen.wav"));
            pw::applyFreeze (*bass, false);                                         // the new chain, live (outside the undo history)
            const auto mainNew = fr::asHeard (*edit, main, dir.getChildFile ("f237c-main-new.wav"));
            const auto cueNew = fr::asHeard (*edit, withCue, dir.getChildFile ("f237c-cue-new.wav"));
            pw::applyFreeze (*bass, true);                                          // as it was: the Freeze Point where the re-freeze put it
            check (fr::largestDifference (mainNew, mainFrozen) < fr::nullLimit && fr::largestDifference (cueNew, cueFrozen) < fr::nullLimit,
                   "Freeze 237: frozen again, the track and its headphone mix sound as the new chain does live (" + fr::dbfs (fr::largestDifference (mainNew, mainFrozen))
                   + ", " + fr::dbfs (fr::largestDifference (cueNew, cueFrozen)) + ")");

            if (um.getUndoDescription() == "Move send")
            {
                said = {};
                um.undo();
                fr::pump (400);
                check (fr::chainOf (*bass) == chainBefore && pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 2 && hp->isFrozen() && lp->isFrozen() && ! send->isFrozen(),
                       "Freeze 237: one Edit > Undo puts the send back after both inserts, frozen as before (" + fr::chainOf (*bass) + "; Freeze Point at "
                       + juce::String (fr::indexOfFreezePoint (*bass)) + ")");
                const auto mainUndone = fr::asHeard (*edit, main, dir.getChildFile ("f237c-main-undone.wav"));
                check (fr::largestDifference (mainLive, mainUndone) < fr::nullLimit, "Freeze 237: and it sounds as it did (" + fr::dbfs (fr::largestDifference (mainLive, mainUndone)) + ")");
                um.redo();
                fr::pump (400);
                check (pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 1 && hp->isFrozen() && ! lp->isFrozen(),
                       "Freeze 237: Edit > Redo moves the send again and freezes it as the move did");
                um.undo();
                fr::pump (400);
            }

            // a plug-in added in front of the Freeze Point is rendered in: frozen again, in the same step
            check (pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 2, "Freeze 237: back where it was before adding a plug-in");
            said = {};
            um.beginNewTransaction ("Insert filter");
            auto added = edit->getPluginCache().createNewPlugin (te::LowPassPlugin::xmlTypeName, {});
            if (added != nullptr) bass->pluginList.insertPlugin (added, 0, nullptr);
            fr::pump (400);
            check (added != nullptr && pw::isFrozen (*bass) && added->isFrozen() && fr::indexOfFreezePoint (*bass) == 3 && said.contains ("frozen again"),
                   "Freeze 237: a plug-in added in front of the Freeze Point is rendered in: frozen again, the Freeze Point after it (at "
                   + juce::String (fr::indexOfFreezePoint (*bass)) + "): \"" + said + "\"");
            check (um.getUndoDescription() == "Insert filter", "Freeze 237: in the same undo step (got \"" + um.getUndoDescription() + "\")");
            um.undo();
            fr::pump (400);
            check (fr::chainOf (*bass) == chainBefore && pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 2,
                   "Freeze 237: one Undo takes it away, frozen as before (" + fr::chainOf (*bass) + ")");

            // a plug-in taken out from in front of the Freeze Point (Remove plug-in on a frozen track): frozen again, one step
            said = {};
            const te::Plugin::Ptr keepHp (hp);                                      // Undo brings the same plug-in back
            um.beginNewTransaction ("Remove plugin");
            hp->deleteFromParent();
            fr::pump (400);
            check (pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 1 && lp->isFrozen() && said.contains ("frozen again"),
                   "Freeze 237: a plug-in taken out from in front of the Freeze Point: frozen again with the other one rendered (Freeze Point at "
                   + juce::String (fr::indexOfFreezePoint (*bass)) + "): \"" + said + "\"");
            check (um.getUndoDescription() == "Remove plugin", "Freeze 237: in the same undo step (got \"" + um.getUndoDescription() + "\")");
            um.undo();
            fr::pump (400);
            check (fr::chainOf (*bass) == chainBefore && pw::isFrozen (*bass) && fr::indexOfFreezePoint (*bass) == 2 && hp->isFrozen() && lp->isFrozen(),
                   "Freeze 237: one Undo brings it back, frozen as before (" + fr::chainOf (*bass) + ")");
            const auto mainBack = fr::asHeard (*edit, main, dir.getChildFile ("f237c-main-back.wav"));
            check (fr::largestDifference (mainLive, mainBack) < fr::nullLimit, "Freeze 237: and it sounds as it did (" + fr::dbfs (fr::largestDifference (mainLive, mainBack)) + ")");

            // a send added behind the Freeze Point changes nothing in front of it: nothing re-renders
            const auto file = te::TemporaryFileManager::getFreezeFileForTrack (*bass);
            const auto stamp = file.getLastModificationTime();
            juce::Thread::sleep (1100);
            said = {};
            um.beginNewTransaction ("Send to reverb");
            rt::addSend (*bass, rt::busNumberOf (*rev), false, -12.0f);
            fr::pump (400);
            check (pw::isFrozen (*bass) && said.isEmpty() && file.getLastModificationTime() == stamp,
                   "Freeze 237: a send added behind the Freeze Point re-renders nothing" + (said.isEmpty() ? juce::String() : ": \"" + said + "\""));
            pw::applyFreeze (*bass, false);
        }
    }
}
