# Build 81: what the thread sanitizer found in Build 80, and the manual in the app

Build 81 is Build 80 with what was merged after Build 80's notes: the fixes for the two data races of Tonkori's own
that the thread sanitizer found (pull request #98), and the user's manual in the Help menu with the 27 faults found
while making it (#83, #89, #96). The owner named it, 25 Dec: "Build 81 do it".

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

## Deferred, as before

- The manual is edition 3, written for Build 80: nothing it describes changed in Build 81.
- Pictures of the Mac's own file choosers and title bars (the manual's photographer runs on Linux).

## Sources and licences

- One engine patch added, 0034 (a tap is cleared only when no audio thread is inside it), to Tracktion Engine (GPLv3);
  JUCE as before.
- New with the manual (#83), inside the manual's file only: marked 4.3.0 (MIT, with its licence in docs/manual/vendor).
  Instrument Sans and Geist Mono (SIL Open Font License) are the faces the app already bundles.
- Nothing about the project's licence or its non-commercial status changes.
