# Build 66: Record one track into another

The owner asked for this on 15 Dec: "in the input drop down on the channel can we have, like in Ableton, the
possibility of having access to the session tracks in case I want to record one track into another track."

The app still names itself "Build 57" (the owner, 14 Dec: keep it going as is).

| Item | Status | Proof |
| --- | --- | --- |
| A track's input menu (the input button in its header) lists the session's other tracks under **Session tracks** | **Built** | Self-test group 192; File menu robot |
| Each from Ableton's three places: **Pre FX** (as it plays, before its plug-ins), **Post FX** (after its plug-ins, before its fader and any VCA gain stage), **Post Mixer** (after its fader, pan and mute) | **Built**: each recorded sample for sample (largest difference −138 dB or lower, the recording file's own rounding) and in time, with a plug-in on the source that delays its sound by 1,000 samples | Group 192 |
| Mute and solo act in the mixer, as in Ableton: a muted source still gives Pre FX and Post FX its sound, Post Mixer records silence, and the muted source still plays nothing to the speakers | **Built** | Group 192 |
| Buses and groups are sources. An instrument track is offered from Post FX and Post Mixer (before its plug-ins there is no sound yet). VCAs and basic folders pass no sound and are not listed | **Built** | Group 192 |
| A MIDI track's input menu lists the other MIDI tracks' MIDI | **Built** | Group 192 |
| The input button reads the source and its place ("Bass · Post FX", "Keys (MIDI)") | **Built** | Group 192; File menu robot |
| No loops: a track whose sound already reaches this one (its output, a send, a key input, another recording) is greyed with the reason and refused. A send, an output or a key input that would close a loop through a recording is refused too | **Built** | Group 192 |
| One undo step; kept with the session | **Built** | Group 192 |
| Recording from a frozen track | **Not tested**: a frozen track plays its frozen audio, and which places still carry it is not checked yet | |
| A different place per destination when two tracks record the same source | **Deferred**: the engine gives each track one recording input, so the place belongs to the source, and the menu shows where it is. Two places at once would need two more inputs per track in the engine | |
| Resampling (recording the main mix, Ableton's "Resampling") | **Deferred**: not asked for; it needs its own input on the master | |

## How it works

The engine already records one track through another track's own input device, from the end of the source's chain.
Patch `patches/0027-tonkori-record-a-track-from-pre-fx-post-fx-or-post-mixer.patch` moves the point the device takes
its sound from, by the source track's `tkRecordTap` property:

- **Pre FX:** before the plug-ins.
- **Post FX:** just before the first fader.
- **Post Mixer:** the end, as before.

While another track records the source from Pre FX or Post FX, a muted source keeps playing up to that point, and
only its own output is silenced. The rest is in `src/model/RecordFrom.h`. The loop check (`routing::feeds`) follows
outputs, sends, routing folders, key inputs and recordings, and it now also guards sends, outputs and key inputs.

Three places took a track's input to be interface channels: Capture (background recording), and the TotalMix bridge's
two uses. They now skip a track's input.

## Linux results, 15 Dec

- **The full self-test:** 2,121 checks passed and 1 failed. The failure is the known Linux-only MXF IMX 50 check: this
  Linux build's FFmpeg has no MPEG-2 encoder, and the check passes on the Mac.
- **Group 192:** 21 of 21. Written before the code: before the engine patch, Pre FX and Post FX recorded the wrong
  place and failed, and a muted source gave Pre FX silence.
- **Robots:**
  - File menu: 87 of 87, with four new steps through the real input menu.
  - Menus: 1,431 of 1,431, with the check that the README and these notes name each item's menu.

## Sources and licences

No new dependency. The engine patch is Tonkori's own, under the engine's licence (GPL v3) as the other patches.

## Try it on the Mac Studio

1. Put a clip on a track, say a bass line, and a plug-in on it.
2. Add a track: **Track > Insert Audio Track**.
3. Click the new track's input button in its header (it reads "No input"). Under **Session tracks**, point to the bass
   track and choose **Post FX**. The button reads "Bass · Post FX".
4. Arm the new track and record. It records the bass after its plug-in, before its fader: move the bass fader and
   the recording doesn't change.
5. Try **Pre FX** (the clip as it plays) and **Post Mixer** (after the fader and pan). Mute the bass: Pre FX and Post FX
   still record it, Post Mixer records silence.
6. Make the bass track's output the new track's bus, or record the new track into the bass track: the menu greys the
   choice that would make a loop and says why.
