# Build 64, item 64.3: a bus freezes, and a changed chain never brings the engine's refusal back

The owner, 26 December 2026, about 64.1's two Deferred items ("A bus can't be frozen on its own", "Adding a send in
front of an already-frozen track's plug-ins can still bring up the engine's own refusal"): "fix".

## What changes for you

- **Built: a bus freezes.** Choose Track > Freeze Selected Tracks on a bus. Everything that plays into it, by a send or
  by its output (and what plays into those), is rendered with it. The bus then plays from its file, and its own
  sends, fader and pan stay live. The status line says how many tracks it was frozen with.
- **Built: the tracks that feed a frozen bus keep their other sends.** A kick that plays into a frozen drum bus still
  sends to the room reverb. A track with no send anywhere else costs nothing while the bus is frozen.
- **Built: changing what feeds a frozen bus unfreezes it, and says which track.** That covers a clip edited or moved,
  a plug-in or one of its controls, a send's level, a fader that comes before the send, a mute, where a track plays, and
  a track added to or taken from what feeds it. Within half a second the bus plays live again, and the status line
  says, for example, "Reverb unfrozen: Vox, which plays into it, changed".
- **Fixed: a changed chain no longer brings the engine's refusal.** The engine used to unfreeze and re-render a frozen
  track on its own whenever the plug-ins in front of its Freeze Point changed, and it refused in its own words if a send
  had come in front of them. Now Tonkori freezes the track again at once, placing the Freeze Point anew: the plug-ins
  after a send stay live, and the status line says "frozen again (its chain changed)".
- **Built: one Undo takes back the change and the re-freeze together.** Take a plug-in out from in front of the Freeze
  Point, then choose Edit > Undo: the plug-in comes back and the track is frozen as it was.

Nothing from 64.1 is left Deferred.

## Decisions taken

- **What a bus is frozen with.** Every track whose sound reaches it: one that sends to its return, or whose output is
  the bus, and the same for those tracks, all the way back. Tonkori writes their IDs on the bus (`tkFreezeWith`). Engine
  patch 0036 reads that list. It renders the tracks with the bus, playing each into nothing ("(none)") unless its output
  is in the render, so only the bus is heard. The frozen bus then plays as long as the longest of them.
- **A bus's return is rendered.** The Freeze Point comes after the return and the bus's inserts, before its first send
  or its fader, as on a track.
- **A track that plays into a frozen bus** is held in the bus's file, so it isn't heard through the bus twice. Patch
  0036 still runs it into nothing for its sends to other buses and for a sidechain it feeds. A track with neither isn't
  run at all.
- **What counts as a change.** For each track feeding the bus, Tonkori keeps a fingerprint:
  - its clips, its mute and where it plays;
  - each plug-in up to its last send into the bus (or all of them, if its output is the bus);
  - each of those plug-ins' controls, as set by hand.

  FreezeGuard compares the fingerprint every 400 ms. External plug-ins' controls are read there because they never
  touch the session until it is saved.
- **What doesn't count.** These leave a bus frozen:
  - Automation and modulation as they play: the engine writes their values into the session as the play position moves.
  - A plug-in window's place.
  - An external plug-in's state written out on Save: its controls are already in the fingerprint.
  - A fader after a pre-fader send.
  - A track that doesn't feed the bus.
- **Solo doesn't unfreeze a bus.** Solo is for listening. To hear one track alone inside a frozen bus, unfreeze the bus.
- **A plug-in with an automated control.** While any control of a plug-in is automated or modulated, a change to one of
  its other settings that isn't a control (a filter's mode, say) isn't seen. That plug-in's controls still are.
- **Re-freezing belongs to Tonkori.** The engine's autoFreeze is off (`EngineProfile::applyToEngine`). With it off,
  engine patch 0037 stops the engine unfreezing and re-rendering a track whose Freeze Point moved.
- **Renders build their graph separately from playback.** The engine builds a render's graph (an export, a freeze, the
  self-test's "as heard") with its own function, which ignores where a track plays. Patch 0036 changes both. A track
  that plays into nothing runs for its sends but isn't heard. A track that plays into a frozen track still runs for its
  sends to other buses.
- **A plug-in's freeze bookkeeping is never a step of the undo history (patch 0038).** The engine recorded each plug-in's
  frozen flag there, and a new plug-in's "enabled" default too (a Freeze Point is a new plug-in). So any freeze outside
  a step left entries behind, and one left after an Undo cleared every Redo. The first Mac run found this.
- **Tonkori re-freezes only when the freeze needs it.** FreezeGuard re-freezes a track when the plug-ins in front of its
  Freeze Point aren't the ones it froze with (`tkFrozenChain`). A plug-in or send added behind the Freeze Point
  re-renders nothing.
- **The re-freeze is a step of the undo history (`RefreezeStep`).** It joins the change's own step. The engine starts a
  new step 350 ms after a change, from a timer that may already be due from earlier work. So FreezeGuard holds an
  `UndoTransactionInhibitor` from the moment the chain changes until the re-freeze is done.
  - A plug-in's place is undone by its position among the track's children. So undoing the re-freeze puts the Freeze
    Point back at exactly its old position before the change is undone.
  - Once the change is undone, FreezeGuard freezes the track again, but only if that leaves the Freeze Point where it is.
  - A chain changed by an Undo or Redo with no re-freeze in it is frozen anew outside the history.
- **Group 165's bus check changed with the behaviour.** A bus used to answer "freeze those tracks instead". Now one
  with nothing playing into it answers "nothing to freeze: nothing plays into it".
- **Self-test group 237** is the next free number after 236.
- **Engine patches 0036, 0037 and 0038** are the next free numbers. No open pull request adds an engine patch above
  0019.

## Tested by

- **Self-test group 237, written before the code.** It runs the session through the playback graph, so a frozen bus is
  heard as it plays.
  - **A bus freezes with what feeds it.** Two tracks send post-fader to a reverb bus with a filter on it. The bus
    freezes with both tracks; its return and filter are rendered, and the Freeze Point comes after them.
    - The mix nulls against the live sound over 10 s, below −120 dBFS.
    - The frozen bus played alone equals what its tracks sent it, below −120 dBFS: it plays from its file.
    - Undo and Redo each take one step.
    - A freeze made outside a step after an Undo leaves Redo there. Without patch 0038, Redo was gone.
  - **The drum bus.** A kick and a snare play into a drum bus, and the kick also sends to a room bus.
    - With the drum bus frozen, the mix nulls: the kick's send still plays.
    - Without the room, nothing is heard twice.
    - The kick frozen, then the drum bus: it still nulls.
  - **FreezeGuard leaves it frozen** for automation playing on a feeder's fader, a track that doesn't feed it, a
    pre-fader feeder's fader, and saving the session.
  - **FreezeGuard unfreezes it, naming the track,** for each of these: a send level, a clip moved, a plug-in setting, a
    mute, and a track that starts sending to it.
  - **A bus with nothing playing into it** gets Tonkori's message and keeps nothing behind.
  - **A send moved in front of a frozen plug-in.**
    - Frozen again with the Freeze Point before the send and the plug-in after it live, in Tonkori's words, in the
      move's own undo step.
    - The track and its headphone mix null against the new chain live.
    - One Undo puts the send back, frozen as before, and it nulls against the original.
    - Redo moves it again.
  - **A plug-in added in front of the Freeze Point:** rendered in, the same step; one Undo takes it away.
  - **A plug-in taken out from in front of the Freeze Point:** frozen again, the same step; one Undo brings it back,
    frozen and sounding as before.
  - **A send added behind the Freeze Point** re-renders nothing: the freeze file is untouched.
- **The menus robot, 5 new steps after 64.1's.**
  - The reverb bus is frozen from the Track menu, with no dialog.
  - Moving the feeding track's fader unfreezes it, and the status line names the track.
  - A send is moved in front of a frozen track's insert: it is frozen again, with no dialog.
  - Edit > Undo puts the send back, frozen as before.
- **The first Mac run (run 52009381977) failed 12 checks of group 237.**
  - The bus nulls parted by −5.6 dBFS: the tracks feeding the bus were heard in its frozen file.
  - The drum-bus nulls parted by −24.7 dBFS: the kick's send was lost while the drum bus was frozen.
  - The send-move undo checks were skipped, and every chain check after them failed in a cascade: a freeze outside a
    step had recorded an undo entry.

  The causes, all fixed:
  - Renders built their graph through a function patch 0036 hadn't reached.
  - The engine recorded freeze bookkeeping in the undo history (patch 0038).
  - The engine's new-step timer could already be due when a chain changed. That last one was reproduced by the Linux
    run below.
- **Groups 165 and 237 run on Linux** against the pinned engine and JUCE with every patch applied, on the self-test's own
  virtual 96 kHz output: 101 checks, all pass. Without patch 0038, 7 checks of group 237 fail, the Redo check among them.
- **Before the push.** All of these were run here:
  - `scripts/check-mac-traps.sh` found nothing.
  - Clang syntax checks against the pinned JUCE and engine, with every patch applied, came back clean for:
    - `Power.h` and `EngineProfile.h`;
    - groups 165 and 237;
    - the freeze robot steps, inside a stand-in for the robot;
    - the three engine units that hold the patched files.

## Try it

1. In the mixer, send two tracks to a reverb bus. Select the bus, then choose Track > Freeze Selected Tracks. It
   freezes, and the status line says how many tracks it was frozen with.
2. Move the fader of one of those tracks (its send is after its fader). The bus unfreezes, and the status line names
   the track.
3. Freeze a track with two plug-ins. Right-click the first plug-in and choose Remove. The track is frozen again at once
   with the other one, and the status line says so.
4. Choose Edit > Undo. The plug-in comes back, and the track is frozen as it was.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
