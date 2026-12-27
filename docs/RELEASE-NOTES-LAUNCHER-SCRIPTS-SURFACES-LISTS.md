# What's new: the clip launcher, actions and scripts, control surfaces, lists, and stretched audio on time

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Clip launcher: a second view of the same clips | Window > Clip Launcher. A clip in a slot *is* the clip in the arrangement: edit its notes, gain, pitch or name in either place and both change, Undo included. Its place, length, loop and fades are each place's own. Split the clip and its first part keeps the slot. Right-click a slot for a copy instead, to edit it, to find it in the arrangement, or to make it a clip of its own | Self-test 110, robot `filemenu` |
| Sketch window | Window > Sketch. Ideas, audio or MIDI, kept with the session, played from the next bar, sent to the arrangement or the launcher | Self-test 111, robot `filemenu` |
| Writing in the score | In the MIDI editor's score: Opt Up and Down move notes by a staff step, 2 to 7 set values, A to G write notes. File > Export > Print Score to PDF | Self-test 112 |
| The Actions list | Window > Actions List (Ctrl Opt Cmd A). Every command, tool, macro and script in one list, each with an ID that lasts and a key if you want one | Self-tests 100 to 102, robots `midi`, `menus` |
| Macros | Actions > Record Macro. What you do becomes a list of steps, with what you typed into the dialogs | Self-test 101, robot `midi` |
| Scripts and extensions | Actions > Script Console: JavaScript that runs any action. The Extensions menu holds folders of actions, with an example inside the app | Self-tests 100 to 102, robot `midi` |
| Commands that were only on right-click menus | Mute Clips, offline Time and Pitch, the warp commands, Duplicate Tracks, Track Comment, the safes: in the Clip and Track menus now, so each can have a key and be in a macro | Robot `menus` |
| Control surfaces | Transport > Control Surfaces. HUI and Mackie Control over MIDI, with Extenders: faders with motors and touch, pan, mute, solo, ready, the transport, banks, names and meters | Self-tests 104 to 106, robot `midi` (on virtual MIDI ports) |
| CMX 3600 EDL | File > Import and File > Export. Tracks, cuts, fades, crossfades and gain | Self-test 95 |
| FCPXML and XMEML | Both read by one command, each written by its own | Self-test 95 |
| AES31 ADL | Read and written, exact to the sample | Self-test 95 |
| MXF sound | An MXF without picture comes in as audio, bit for bit. The mix, or an AAF's media, goes out as MXF | Self-test 96 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Tape speed (Varispeed) added noise | At any speed but normal, every block of audio began with the rate converter started afresh. A pure tone at 80 % speed had everything else 41 dB under it. It is 151 dB under it now | Self-test 233 |
| Signalsmith Stretch was out of time | Its delay was only right at normal speed. At half speed, audio was up to 210 ms late, and at 80 % it drifted 60 ms a minute more. It is within 6 ms now, and stays there | Self-test 233 |
| SoundTouch was early | By half of its search window, 12 ms and more | Self-test 233 |
| A change of tempo left a hole | A clip that follows the tempo fell silent for about 18 ms where the tempo changed. The two sides now run into each other | Self-test 233 |
| Clips that follow the tempo were never the file itself | At their own tempo they went through the stretcher all the same. They are now the file's own samples until the tempo changes | Self-tests 110, 233 |
| Loops that follow the tempo restarted the stretcher each time round | They come round without a seam | Self-test 233 |
| A clip reversed while the session plays could stay silent | It was silent for four to seven seconds, and now and then until something else in the session was changed. It is heard as soon as its reversed file is made | Self-test 110 |

## Deferred

| Item | Why |
| --- | --- |
| Envelopes on a clip, in the launcher | They move the plug-ins of the track the clip lies on, so they stay with the arrangement for now |
| Follow actions, recording into a slot, launching from pads | Not begun |
| EDL dialects of three older systems | Their formats have no public description. A few sample files would unblock them |
| Sends and plug-ins on a control surface's knobs, the jog wheel, the timecode display | Not begun. MIDI Learn can map spare controls |
| Shared projects, spectral editing, one uniform track type | Next |

## Not yet tried

- The lists are written to their published forms and read back here to the sample. None has been opened in another application yet.
- The surfaces were tested against emulators written from the published descriptions. No real one has been connected.

## Licences

No new dependency. Scripts run on QuickJS (MIT), which JUCE already carries. The engine's stretching is changed by patch 0040, which also changes SoundTouch (LGPL 2.1) by two lines. The MXF work uses the FFmpeg libraries already in the app (LGPL).
