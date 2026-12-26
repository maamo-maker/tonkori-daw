# After the sprint: Builds 63 to 65

This file continues `docs/SPRINT-TO-62.md`. Every rule there still applies here: tests come first, the pull request
description is the release notes (each item marked **Fixed**, **Built** or **Deferred**), no vendor licences, and the
owner's instructions use menus and buttons only.

## The queue

| Build | Scope | Owner | State |
|---|---|---|---|
| 63 | Feel: `docs/prompts/BUILD63-FEEL.md` | main line | under way on `build-63-feel` |
| 64 | Fixes the owner raised while using Builds 57 to 63, worked top to bottom from the list below | main line, or the first lane to finish its own list | queued |
| 65 | Open: the owner adds to it | | |

Add new items to the end of Build 64's list, in the format of 64.1.

Item 64.2 is a build item, not a fix. Lane D builds it beside the fixes, in its own pull requests.

## Build 64 items

### 64.1 Freeze never refuses because of routing

**Raised by the owner on 12 December 2026.** He chose Freeze on a track called "Bass" in a session that has a
headphone mix. Tonkori showed the engine's own refusal:

> "Bass" can't be frozen because plugins before its Freeze Point are connected to other tracks ("Cue: Singer")
> through a Rack or aux send, and freezing would break that connection.

His request: freezing should work on any track, whatever its sends, its routing or the order of its plug-ins. Where a
plug-in sits in the chain should never be something he has to deal with.

**Why it happens.**

- `MainComponent.cpp:469` sets the engine's default freeze point to `FreezePointPlugin::preFader`, so the engine puts
  the Freeze Point just before the track's first `VolumeAndPan`.
- `routing::addSend` puts pre-fader sends directly before that same `VolumeAndPan` (`src/model/Routing.h`, `faderIndex`).
  So every pre-fader send ends up in front of the Freeze Point.
- Every headphone mix adds a pre-fader send to every track (`TotalMixBridge::createCue`). With one headphone mix in a
  session, no track can be frozen.
- When freezing starts, `AudioTrack::setFrozen` calls `getTracksFedByFreezablePlugins`
  (`tracktion_AudioTrack.cpp`, pinned engine). If any enabled aux send or Rack in front of the Freeze Point feeds
  another track, it refuses. Muting the send does not help, because the check skips only disabled plug-ins.
- Two more routing refusals belong to the same item:
  - A Rack in front of the Freeze Point that feeds another track gets the same refusal.
  - A track whose output goes to a bus is refused outright ("outputs to another track so can't be frozen itself").
    The mixer's output menu offers buses (`routing` sets them with `setOutputToTrack`), so any track sent to a drum or
    vocal bus can't be frozen today.

**What to build.**

1. **Tonkori places the Freeze Point, not the engine's default.**
   - Before calling `setFrozen`, put the Freeze Point directly after the last insert that comes before the track's
     first send, or its first Rack that feeds another track (`AudioTrack::insertFreezePointAfterPlugin`).
   - The inserts are rendered and switched off, as they are now.
   - Everything after the Freeze Point stays live: pre-fader sends, the VCA gain stage, the fader, pan and post-fader
     sends.
   - A pre-fader send then hears the frozen audio. That is the same signal it heard before (after the inserts, before
     the fader), so headphone mixes sound exactly the same.
2. **A plug-in after a send stays live.**
   - If a plug-in sits after a send (wherever the chain allows that), it is not frozen.
   - The status line says how many plug-ins stayed live and why, in Tonkori's own words.
   - A track with no insert before its sends gets Tonkori's own short message saying there is nothing to freeze. The
     engine's text is never shown.
3. **A track whose output is a bus freezes.**
   - The track's own chain is rendered as if the track played alone. The frozen audio then plays into the same bus.
   - Two ways to do it; the audit picks one and says why:
     - an engine patch, using the next free number (0020 and 0021 are taken by pull requests #26 and #30);
     - Tonkori's own render (the way Commit renders a track), written to the engine's freeze file.
4. **Unfreezing puts everything back.** The Freeze Point goes away, as it does now. Sends stay where they were and at
   the same levels. Freeze and Unfreeze are each one Undo step.
5. **No re-render behind his back.**
   - While a track is frozen, the engine unfreezes and re-renders it whenever its Freeze Point moves to a new index
     (`FreezePointPlugin::updateTrackFreezeStatus`).
   - A send or headphone mix added to a frozen track must therefore go after the Freeze Point, so the Freeze Point
     doesn't move and nothing re-renders.
6. **TotalMix stays as it was.** Freezing or unfreezing a track while headphone mixes run leaves every TotalMix
   submix unchanged, including the live inputs of armed tracks.

**Tests (written first).** Use group 123, or the next free group when the work starts; check the open pull requests
first.

- **Freeze with sends.**
  - Set up a track with two inserts (deterministic Tonkori processors, so the renders can null), a pre-fader send to a headphone-mix bus at −6 dB and a post-fader send to a
    reverb bus. Freeze it.
  - Both inserts are off and both sends are live.
  - Over 10 s, the headphone bus, the reverb bus and the main output each null against the unfrozen render below
    −120 dBFS.
- **The fader after freezing.** Move the frozen track's fader −10 dB. The headphone bus is unchanged (the send is still
  pre-fader) and the main output drops by 10 dB.
- **A headphone mix on frozen tracks.**
  - With a track already frozen, use New Headphone Mix.... The send is added and live, the track stays frozen, and
    nothing re-renders.
  - Then Unfreeze and Freeze again. It freezes, with no refusal.
- **A track sent to a bus.** It freezes, and the bus's output nulls against the unfrozen render.
- **Unfreezing.** The chain's order and every send level are exactly as before. One Undo restores the frozen state.
- **Nothing to freeze.** A track with only sends gets Tonkori's message and no engine text.
- **Robots.** Freeze from the Track menu, the track header and the mixer strip on a track in a headphone mix: no
  dialog. Chaos: Freeze and Unfreeze 200 times during playback while headphone mixes are running.

**Done when.**

- The session: eight tracks, two headphone mixes, a reverb bus fed post-fader, and a drum bus that two of the tracks
  output to.
- Track > Freeze Selected Tracks on all eight tracks freezes every one of them.
- With all eight frozen, each headphone mix and the main mix null against the unfrozen render below −120 dBFS.

**For the owner to try.**

1. Window > RME TotalMix FX > Headphone Mixes > New Headphone Mix....
2. Select Bass, then Track > Freeze Selected Tracks. It freezes, and the singer still hears the bass.
3. Move Bass's fader: the singer's headphones don't change.

### 64.2 Tonkori Miniatures: a set of one-idea plug-ins, 64-bit, each one of a kind (lane D)

**Raised by the owner on 13 December 2026.** "research all of teenage engineering devices and lets create a set of
plugins inspired by their designs visually and sonically. schedule this with the next build iteration." Then: "64 bit
and make the plugins unique. One of a kind. like Teenage Engineering".

**Where it stands.**

- The research is done: `docs/RESEARCH-MINIATURES.md` (the whole range, what makes it one of a kind, sources).
- The build prompt is written: `docs/prompts/BUILD64-MINIATURES.md`.
- No code yet. Tonkori has no instrument of its own, no tape machine, no spring, no held performance effects and no
  way to get back what was played and not recorded.

**What to build.** Thirteen plug-ins, each one piece of the physical world you can play, as Kelvin is. Original
looks, names and sounds: none is a likeness of a device of theirs.

1. **Stage 1, six effects.** Earthshine, Permeance, Springtide, Escapement, Noctiluca, Palimpsest.
2. **Stage 2, Tonkori's first instruments.** The instrument path, then Quintile, Nodaline, Drumlin, Levanter, Cantoria,
   Volery, and the note tool Ephemeris.
3. **The family's rules.** Four controls on the face. A picture drawn from what the sound is doing. 64-bit from the
   first sample to the last. A serial per instance that sets its small tolerances, saved with the session, so no two
   are alike unless you ask. At least one control you hold. Presets as data.

**Tests (written first).** Groups 150 to 164, or the next free block when the work starts. Group 150 holds every
Miniature to the family's rules. Each Miniature's own group measures what its description states. The prompt has the
table.

**Done when.**

- A session with one of every Miniature plays for ten minutes with no drop-out on the Mac Studio.
- Saved, closed and reopened, it renders the same file, sample for sample.
- Every figure in every description and preset is one a test measured.

**Delivery.** Stage 1 is aimed at Build 64. Stage 2 is aimed at Build 64 too; whatever is not green when Build 64 is
cut rides in Build 65.

**For the owner to try.** Plug-ins > Tonkori Built-in > Miniatures > Earthshine: turn Distance from 1 m to the Moon.
The prompt lists the rest.

### 64.3 What 64.1 deferred: a bus freezes, and a changed chain never brings the engine's refusal back

**Raised by the owner on 26 December 2026**, about 64.1's two Deferred items: "fix". Both are built in this item.

1. **A bus freezes with what feeds it.** Every track whose sound reaches the bus, by a send or by its output (and so on
   back), is rendered with it: its sends reach the bus's return, and none of them is heard on its own in the render
   (engine patch 0036). The bus then plays from its file. A track that plays into a frozen bus still sends to other
   buses (patch 0036 runs it into nothing, and only if it sends somewhere). Changing anything that feeds a frozen bus
   unfreezes it, and the status line names the track: a clip, a plug-in or its controls, a send, a fader that comes
   before the send, a mute, where a track plays, a track added to or taken from what feeds it. Automation playing, a
   plug-in window moved, a track that doesn't feed it and saving the session leave it frozen.
2. **A changed chain is frozen again by Tonkori.** When the plug-ins in front of a frozen track's Freeze Point change
   (a send moved in front of them, one added, taken out or moved), Tonkori freezes it again with the Freeze Point placed
   anew. The engine no longer re-renders on its own (patch 0037, with autoFreeze off), so its refusal can't come back.
   Freeze bookkeeping never enters the undo history (patch 0038), so a re-freeze after an Undo keeps every Redo.
   The re-freeze joins the change's undo step: one Undo takes both back, and puts every plug-in back where it was.

**Tests (written first).** Group 237. Robot: five steps after 64.1's.

**For the owner to try.**

1. In the mixer, send two tracks to a reverb bus. Select the bus, then Track > Freeze Selected Tracks. It freezes, and
   the status line says how many tracks it was frozen with.
2. Move the fader of a track that sends to it after its fader: the bus unfreezes, and the status line names the track.
3. Freeze a track with two plug-ins. Right-click the first one and choose Remove: the track is frozen again at once
   with the other one, and the status line says so. Edit > Undo: the plug-in comes back, frozen as before. (The mixer
   has no way to move a send in front of a plug-in; a chain or a script can, and the self-test does it.)
