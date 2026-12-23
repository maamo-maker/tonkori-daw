# Build 64, item 64.1: Freeze never refuses because of routing

The owner, 12 December 2026: Freeze on "Bass" in a session with a headphone mix showed the engine's refusal ("plugins
before its Freeze Point are connected to other tracks ... through a Rack or aux send"). Freezing should work on any
track, whatever its sends, its routing or the order of its plug-ins.

## What changes for you

- **Fixed: Freeze works on a track in a headphone mix.** Tonkori now places the Freeze Point itself, after the last
  plug-in before the track's first send. The plug-ins before it are rendered and switched off. The sends, the fader
  and the pan stay live, so the singer hears exactly what they heard before.
- **Fixed: a rack shared with another track no longer stops a freeze.** The Freeze Point goes before that rack, and
  the rack stays live.
- **Fixed: a track whose output is a bus freezes.** It is rendered as if it played alone, then plays into the bus as
  before.
- **Fixed: Freeze and Unfreeze are each one undo step.** Before, a freeze left stray undo steps behind, and an
  Unfreeze couldn't be undone.
- **Fixed: after Unfreeze, then Freeze or Undo, the new frozen audio plays from its first moment.** Before, the file
  cache could wait up to 7 seconds before reading the new file, so playback could start silent or play the old frozen
  audio.
- **Built: what happened, in Tonkori's own words.** The status line says how many plug-ins were rendered and how many
  stay live after a send. No dialog opens, and the engine's own text never shows.
- **Built: Freeze Selected Tracks on several tracks** freezes every track it can, and says which it skipped and why
  (a bus, or a track with no clip on it).
- **Deferred: freezing a bus itself.** A bus is fed live by the tracks that send to it, so Tonkori says to freeze
  those tracks instead.
- **Deferred: moving a send in front of a frozen track's plug-ins.** The engine re-renders on its own and can still
  refuse in its own words. Unfreeze, then Freeze again, and it freezes.

## Decisions taken

- A track with clips but no plug-ins before its sends still freezes: its clips are rendered (stretching and clip gain
  included), as a track with no plug-ins always did. "Nothing to freeze" means no clip plays on the track.
- Self-test group 165, from Branch 1's range (150 to 169).
- Engine patch 0024, because 0020 to 0023 are taken (#26, #30, #54, and main's Dry/Wet). The patch makes everything the
  engine changes while freezing bypass the undo history: the Freeze Point going in or out, and the plug-ins switched
  off during the render. Tonkori records Freeze and Unfreeze as one step of its own, which needs this: while that step
  is undone or redone, a change made through the undo history would be dropped without being made. The patch also
  renders a track that outputs to another track as if it played alone.
- The null tests use the engine's filters before the Freeze Point and its EQ after it. The engine's low-pass filter
  zeroes any sample under −108 dBFS. After the Freeze Point, that would turn a −150 dBFS rounding difference into a
  −108 dBFS one.

## Tested by

- **Self-test group 165: 44 checks, written before the code.**
  - The test harness plays the session through the playback graph (the only one that plays freeze files), so a frozen
    track is heard exactly as it plays.
  - Run against Build 63's freeze code, 13 checks failed. They include the owner's refusal, word for word.
- **What group 165 covers.**
  - **Freeze with sends.** Two inserts, a pre-fader send to a headphone-mix bus at −6 dB and a post-fader send to a
    reverb bus. The main output, the headphone mix and the reverb bus each null against the unfrozen sound over 10 s,
    below −120 dBFS.
  - **The fader after freezing.** Moving it −10 dB takes the main output down 10.00 dB and leaves the headphone mix
    unchanged.
  - **A plug-in after a send** stays live, and the status line says so.
  - **A rack shared with another track** stays live.
  - **A track output to a bus** freezes and still plays into the bus.
  - **Undo and Redo.** Undo of Freeze, Redo, and Undo of Unfreeze, each with the chain and every send exactly as they
    were.
  - **Tonkori's own words.** "Nothing to freeze" and the bus message are Tonkori's, never the engine's.
  - **The owner's session.** Eight tracks, two headphone mixes (made as the TotalMix page makes them), a reverb bus fed
    post-fader, and a drum bus that two of the tracks output to. All eight freeze. The main mix and both headphone
    mixes null. A third headphone mix added later re-renders nothing.
- **The existing power checks (Build 37's freeze tests) still pass.**
- **The menus robot, 7 new steps.**
  - Freeze from the Track menu, the track header and the mixer strip on a track in a headphone mix: no dialog.
  - Undo in one step.
  - Freeze and Unfreeze 200 times, playing between each.
- **Before the push:** `scripts/check-mac-traps.sh` found nothing, and clang syntax checks of `MainComponent.cpp` and
  `EngineSelfTest.cpp` are clean.

## Try it

1. Choose Window > RME TotalMix FX. In its Headphone Mixes tab, click New Headphone Mix....
2. Select Bass, then choose Track > Freeze Selected Tracks. It freezes, and the singer still hears the bass.
3. Move Bass's fader. The singer's headphones don't change.
4. Choose Edit > Undo: Bass is unfrozen. Choose Edit > Redo: it is frozen again.
5. In the mixer, set another track's output to a bus, then freeze it. It freezes and still plays through the bus.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
