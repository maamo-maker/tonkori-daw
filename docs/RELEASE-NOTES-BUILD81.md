# Build 81: Tonkori LLM, Claude in the Assistant, the manual in the app, and what the thread sanitizer found

Build 81 is Build 80 with what was merged after Build 80's notes: the fixes for the two data races of Tonkori's own
that the thread sanitizer found (pull request #98), and the user's manual in the Help menu with the 27 faults found
while making it (#83, #89, #96). The owner named it, 25 Dec: "Build 81 do it". The same day he
merged Claude in the Assistant (phases 1 to 4), Tonkori LLM (stages 1 to 4) with its plan, the delay presets and the
robots' fixes for main (#58, #60, #71, #84, #97).

Build 80's sanitizer run (checks-macos, run 8) let the thread sanitizer finish on macOS 15 at its fifth try: 77
reports, 12 distinct data races. Two are Tonkori's and are fixed here. The rest are scalar reads inside Tracktion
Engine and JUCE, deferred below. The menus robot's "exit 134" in that run is the sanitizer's own exit after it
reported races, following a clean quit, not a crash.

## Branch tap-handover-waits: a meter is never freed while the audio thread is inside it

| Item | Status | Proof |
| --- | --- | --- |
| Closing the mixer (or the pro meters) freed each strip's meter while the audio thread could still be inside it, reading levels from the fader's tap: a use-after-free. The meters cleared their taps and then slept 30 ms or 50 ms, hoping the audio thread had left. | Fixed | Engine patch 0034: a tap is handed to the audio thread through a slot that counts who is inside it; clearing a tap waits until no audio thread is. It covers level meters and the faders' before and after taps. The sleeps are gone. Group 226 holds the audio thread inside a tap and clears it: on Build 80's engine clearing returned while it was still inside ("it would be freed under it"); now it waits. |
| Progress windows (export, freeze, render, conversions, stem separation, video, time and pitch) took their progress from the job's own thread, writing a value the window's bar reads on the message thread: 56 of the 77 reports. | Fixed | Every job now derives from one progress window whose progress goes through an atomic and reaches the window on the message thread. Group 227: a worker reports 101 values; the window receives them only on the message thread (none from the worker), ending at 1.00. The pre-push check refuses a job built on JUCE's window directly. |

## Deferred

The other nine distinct reports come down to six places inside Tracktion Engine or JUCE that read or write a single number: the fader's smoothing target, the loop range
read by a plug-in's play head, a plug-in's sample rate during its first preparation, the metronome switch, Ableton
Link's speed figures, and a JUCE message helper while the app quits. Each is a whole value written in one go; none
can free or corrupt anything. They stay on the list for the next engine update.

## Branch immersive-cost-interleaved: the Immersive cost check measures the code, not the machine

| Item | Status | Proof |
| --- | --- | --- |
| The check that an object with a size costs at most 16 point objects timed the point, the polar and the Cartesian object one after the other, so a pause in one object's turn counted against it alone: Build 81's first run measured polar 18.4 where the same code measured 14.3 the run before | Fixed | The three now take turns over nine rounds, each judged by its quickest. On the Linux check machine: 13.9 idle, 12.8 with a core kept busy. The code itself is unchanged |

## Pull requests #83, #89, #96: the manual in the app, and what its pictures found

Each is described in full, with its proof, in docs/RELEASE-NOTES-MANUAL.md (#83, #89) and docs/RELEASE-NOTES-MANUAL-3.md
(#96).

| Item | Status | Proof |
| --- | --- | --- |
| Help > User's Manual: the whole manual inside the app, opened in your browser with no connection: 55 chapters, every menu command, all 58 plug-ins with their 758 controls and 1,119 presets, 313 pictures of the app in Paper and in Ink | Built | Group 208; `check_manual.py`: 0 faults; the packed file opened in Chrome with the network off |
| 25 faults the manual's pictures showed in Build 79's windows, dialogs and exports: Export Markers' timecode, Session Info's frame rate and plug-in count, markers in the Clip List, "32-bit" labels on a 64-bit engine, numbers that ran on, Chorus and Phaser with no controls, tooltips missing outside the main window, buttons drawn over fields | Fixed | Group 207, each test written first |
| Window > Power: a click on Freeze or Unfreeze could be lost while the window re-sorted its tracks | Fixed | Group 209, failing first; found by the menus robot |
| Springtide: the longest spring's length and time were cut at the tank's end | Fixed | Group 207 |

## Pull requests #71 and #97: Claude in the Assistant, and Tonkori LLM

#71 brought #63, #69 and #70 with it, and #97 brought #91, #92 and #93. In runs of Build 81 made before #97 was merged,
Settings has no AI tab. Each part is described in full, with what is deferred, in its own notes, named here.

| Item | Status | Proof |
| --- | --- | --- |
| Tonkori LLM answers in the Assistant's Local, on your Mac, about the session and any subject. Its models are downloaded in Settings > AI > Models, to the folder you choose (docs/RELEASE-NOTES-TONKORI-LLM.md) | Built | Groups 214 and 215; the engine's own run on macOS 15 and 26 |
| Unplugged: one switch, and nothing in Tonkori leaves the Mac (docs/RELEASE-NOTES-UNPLUGGED.md) | Built | Group 216; a test that reads the source for connections opened anywhere else |
| The library: twelve shelves, your own books, the makers' manuals and a notebook, looked in before it answers, with the pages named under the answer; Window > Tonkori LLM (docs/RELEASE-NOTES-LIBRARY.md) | Built | Group 219 |
| It changes the session, always with a plan first and one Undo; an exam for your own Mac; a newer model tried beside the old one (docs/RELEASE-NOTES-TONKORI-LLM-ACTS.md) | Built | Groups 217 and 218. What each model can be trusted with is said by the exam on your Mac, not yet sat |
| Claude in the Assistant: more tools, answers as they are written, a daily cap, conversations kept with the session, and Talk (docs/RELEASE-NOTES-CLAUDE-REACH.md, -FOLLOW, -WHERE, -VOICE) | Built | Groups 210 to 213 |

## Pull requests #58, #60, #84, merged 25 Dec

Each is described in full, with its proof, deferrals and licences, in its own notes.

| Item | Status | Notes |
| --- | --- | --- |
| Delay presets: Delay 35, Echo 33, Flanger 24, each measured as its description says; the Delay's all-pass mode no longer dulls the top (8.3 dB off flat at 18 kHz before) | Built, Fixed | docs/RELEASE-NOTES-DELAY-PRESETS.md (group 116) |
| The robots on main: group 79's memory check and the chaos robot no longer fail or hide results by chance on the build Mac | Fixed | docs/RELEASE-NOTES-ROBOTS.md |
| The Tonkori LLM's map and build prompt | Built (a plan, no code) | docs/PLAN-TONKORI-LLM.md |

## Pull requests #101 and #36, merged after 25 Dec

In runs of Build 81 made before 26 Dec, neither is there. Each is described in full in its own notes.

| Item | Status | Notes |
| --- | --- | --- |
| No click while you edit (#101): the clip you are hearing no longer drops out when it is cut, trimmed or faded; a click on a clip with a new tool no longer moves the playhead; jumps and Stop fade over 2 ms; a stray click no longer ends a recording. Engine patch 0035 (Tracktion Engine, GPLv3) | Fixed | docs/RELEASE-NOTES-EDITING-CLICKS.md |
| The immersive panner (#36): Undo of a move made from a controller puts the sound back too; a handle for each axis, Alt-drag for size, polar fields | Fixed, Built | docs/RELEASE-NOTES-PANNER-EXTRAS.md |

## Pull request #102, merged 27 Dec

In runs of Build 81 made before 27 Dec, it isn't there. It is described in full in its own notes.

| Item | Status | Notes |
| --- | --- | --- |
| Freeze, what 64.1 deferred (#102): a bus freezes with what feeds it, and changing a track that feeds it unfreezes it, naming the track; a frozen track whose plug-ins changed is frozen again by Tonkori, never refused by the engine, and one Undo takes both back; a freeze never clears Redo. Engine patches 0036, 0037 and 0038 (Tracktion Engine, GPLv3) | Built, Fixed | docs/RELEASE-NOTES-64.3-FREEZE.md |

## Deferred, as before

- The manual is edition 3, written for Build 80: nothing it describes changed in Build 81, and #97
  brought its own sections and menu entries.
- Pictures of the Mac's own file choosers and title bars (the manual's photographer runs on Linux).
- Each of #58, #60, #71, #84 and #97 lists its own deferrals in its notes (for example: Chase LTC failing some runs;
  Claude's answers read aloud).

## Sources and licences

- One engine patch added, 0034 (a tap is cleared only when no audio thread is inside it), to Tracktion Engine (GPLv3);
  JUCE as before.
- New with the manual (#83), inside the manual's file only: marked 4.3.0 (MIT, with its licence in docs/manual/vendor).
  Instrument Sans and Geist Mono (SIL Open Font License) are the faces the app already bundles.
- Talk uses Whisper (MIT) through whisper.cpp (MIT), already in the app for Speech-to-Text. #58, #60, #71 and #84
  add no dependency and no engine patch.
- New with Tonkori LLM (#97), in two helper programs of their own: llama.cpp b13642 (MIT); libzim 9.9.1
  (GPL-2.0-or-later), Xapian 1.4.33 (GPL-2.0-or-later), ICU 78.3 (Unicode-3.0), Zstandard 1.5.7 (BSD-3-Clause) and
  liblzma 5.8.4 (0BSD). The models and the library are not in the app: you download them, each named with its licence
  under Help > Licences.
- Nothing about the project's licence or its non-commercial status changes.
