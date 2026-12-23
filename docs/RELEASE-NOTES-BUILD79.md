# Build 79: fixes from testing Builds 69 and 70

Prompted as Build 71 (pull requests #76 and #79). The owner, 21 Dec: "call it build 79". The app and the release now
say Build 79 (they said Build 57 until now).

On 20 Dec the owner tested the Build 69 and 70 release and wrote 23 notes. They became three prompts; this build is
the first, the fixes. Before it, the owner asked for an audit "for professional use so it needs to be rock solid",
with the preamps and microphones revised ("some of the knobs are either not responsive or my ears are deaf"). The
audit (a Claude doc, kept with the owner) measured every Propylaea model, every Lapidary microphone and all 1,243
controls of the 57 processors. Its findings are fixed here with the prompt's twelve items.

Every fix has its regression test, written first.

| Item | Status | Proof |
| --- | --- | --- |
| 1. Propylaea: the low EQ distorts and the level spikes (worst on Rupert). Cause: Rupert's 18 dB/octave high-pass had wrong coefficients and added +50 to +66 dB, which clipped. Now third-order Butterworth: -3.01 dB at the corner, the band untouched | **Fixed** | Group 197: the corner, an octave below (-18.1 dB), the band at 50 to 300 Hz |
| 1. Every switch, step and model change jumped (steps 25 to 82 times the settled level). Each is now a transition: the new setting starts as a copy of the playing one, rings out for 20 ms, then takes over in 10 ms | **Fixed** | Group 197: every switch and step within 1 dB of the settled level |
| 1. Saul's tap ran to +53 dBFS: a re-strapped transformer kept its flux in the old units. It is rescaled now, and the solver is bracketed | **Fixed** | Group 197: every control at random for 20 s per model stays under the rails |
| 1. Saul's pad did nothing (its 20 dB was made up after it) | **Fixed** | Group 197: 20.01 dB |
| 1. 48 V only on Front Range; the equalizer's knobs dimmed while EQ in is off; Gain stops at each model's range | **Fixed** | Group 197: the 41 dimmed controls change nothing |
| 1. Lapidary: Electronics, Level at the capsule and Self-noise did nothing on passive models, and Distance nothing with an omni, yet all were lit. Now dimmed | **Fixed** | Group 198: every dimmed control changes nothing, every lit one changes the sound |
| 1. Every control of all 57 processors moved while playing: the Compressor's automatic make-up (11.9 dB over), the Valve Limiter's Input and Output (10.2 dB), the De-esser's crossover (4.6 dB) and Triple Point with auto-gain (5.4 dB) now glide | **Fixed** | Group 199: all 1,243 controls finite, none over 3 dB |
| 1. Distortion at every low-band step checked against each model's published figure; a 10-minute soak | **Deferred**: group 197 checks the response, the steps and the rails, not each step's distortion figure | |
| 2. The plug-in's bypass and the console's are one switch: a Tonkori effect's own Bypass (crossfaded) everywhere, one undo step. An effect switched out at rest (the Classic Console's modules as they go on, an effect from an older session) stays off the graph, costing nothing, and its data stays as saved (a session opens exactly as it was saved); its window shows Bypass on, and a click there brings it in | **Fixed** | Group 196: either side read from the other; undo; saved and reopened; a resting module, a swap, a switch-in from the console and from the window, each Undo; saved and opened again unchanged. Group 57: the console's swap |
| 3. Record starts at the cursor (less the pre-roll; after a count-in; Punch at its range) | **Fixed** | Group 195: the take's start to the sample in each state |
| 3. With Loop on, recording from the cursor (the engine records the loop from its start) | **Deferred** to Build 72's transport study. The status bar now says where the take starts | Group 195 |
| 4. Recording over a clip replaces it: the clip under the take leaves the main lane and is kept whole on a take lane, filed as Stop returns (a timer did it after the save) | **Fixed** | Group 206: the new take plays there; the old one is on a lane; saved and reopened; one Undo |
| 5. Deleting a take lane: deleting a take from the middle left its lane standing, empty, so the delete looked as if it had done nothing. The lanes now close up, the comp's "take N" follows. A click on a take's name selects it, so Delete removes it | **Fixed** | Group 221: middle, top and bottom; 50 deletes in mixed states all land; 50 Undos |
| 6. Trimming a clip made it flash and disappear. One cause found and fixed: a clip that plays through a proxy file the engine renders (a clip edited by a plug-in through ARA, stems separated at another speed, clips from older sessions) has a proxy named by its length and offset, so each trim step drew a new, empty waveform. The last ready waveform now stays until the new one is made | **Fixed** for those clips | Group 222 |
| 6. The same on plain clips (Tonkori's own stretch, pitch and warp play in real time, with no proxy) | **Not reproduced here**. The File menu robot on the build Mac now trims a clip at two zooms and photographs every step | The robots' report: the clip's area drawn at each step |
| 7. Consolidate over a time selection took only the clips under the cursor, deleted them whole and left the others under the new clip. It now takes every clip under the range on every track it covers, cuts at the edges and keeps the parts outside | **Fixed** | Group 220: nulled below -140 dBFS outside the printed fades; one Undo |
| 8. One Tonkori in the Dock: the plug-in scan and a plug-in in its own process are background processes from launch (they hid their icon after it was shown) | **Fixed**, checked on the build Mac | The robots' "own process" run: one Tonkori in the Dock while the helper shows the plug-in's window |
| 9. A click when switching tools | **Deferred**: not reproduced. Changing tool only changes what the mouse does and redraws; nothing in it reaches the audio. Needed: which tool, by key or toolbar, and what was playing | |
| 10. Save As, Open, New and every export dialog start in the session's folder | **Fixed** | Group 200 |
| 11. An export takes the session's name as it is now, and the title written into the file is the name typed | **Fixed** | Group 200 |
| 12. Exports getting worse the longer a session is open | **Deferred**: it needs the app open for an hour with exports compared bit for bit, on the Mac (a robot) | |
| Audit: the robots' steps as a required check | **Deferred**: required checks are set in the repository's settings, which only the owner can change | |
| Audit: the build number shown in the app | **Fixed**: Build 79, the owner's word ("call it build 79") | The app's About window and the release's name |
| Audit: sanitizer runs before a release | **Deferred** | |

## Robots on the build Mac (PR run 323)

- One Tonkori in the Dock while a helper hosts a plug-in and shows its window: 1.
- A clip trimmed with the Trim tool, both edges at two zooms: its area stayed 100% drawn at every step.
- Found and fixed after that run: opening a session set every resting console module's own Bypass, so it no longer
  opened as saved (the File menu robot: 48 differences). Opening now changes nothing.
- Found and fixed after main's run 332 (the menus robot, which ran to its end for the first time): the Assistant's
  export, with no dialog, had moved to the session's folder with the export dialogs; it writes only into the Exports
  folder again. The track header chip's bypass step read the engine's flag; it reads the one bypass now.
- Not this build's at the time: Cmd-J's render came out silent once more (main's run 50150119847 shows the same;
  Linux renders it right), and the Separate Stems steps that use that clip; the menus robot's watchdog (exit 137)
  and the four speech-to-text steps, as on main. The silent render and the speech steps are fixed below.

## Found and fixed after main's Build 79 run (50830536237)

Main's first Build 79 run had no Mac for its first try. Its second failed one engine self-test check (group 79),
so the robots and the release didn't run. Its third (the owner: "re run it") passed and released Build 79, with
the robot failures below still in its report. Each fix below has its test, written first.

| | |
| --- | --- |
| **Not fixed yet**: group 79, "copy against interpolation" (failed main's run 50830536237 once; the re-run passed and released Build 79) | On the build Mac, a read from the file cache sometimes misses its 3 ms limit mid-playback. From three blocks after such a miss to the end, through later loop wraps, the capture that missed differs from the other (main's run: the interpolated one, 21,312 samples; PR #80's run 339: the copy, 86,912). A miss alone can't do that, since the block after a miss reads the file afresh. Playing the capture at real speed didn't help (two misses in run 339), so that change is undone. Here no miss happens mid-playback, even forced, and a 5 ms stall changes nothing. The check is unchanged. It now reports, when samples differ, where the copy's samples are found in the other capture: a shift means playback moved in time after the miss (an engine bug to fix), "nowhere" means it played something else. |
| **Fixed**: group 79, "the lane's last value" (#79's run 50805489360) | The last value arrives with the interface's next tick (30 a second). A loaded build Mac ran 16 ticks in that second, and a fixed 150 ms wait looked too early. The test now gives it up to 2 s, looks every 10 ms and prints the wait; a value that never arrives still fails. |
| **Fixed**: Cmd-J's render silent on the build Mac (main's runs 307, 310 and 332; it passed in others) | Not the render. The robots share one settings file. The menus robot runs every command three times, so it left Mute Source When Converting to MIDI on, and the chaos robot turned it off again or not, at random. The MIDI robot's Convert Melody to MIDI then muted its phrase, and every render of the muted pieces was silent (a new clip of the same file rendered right). The menus and chaos robots now put the app's saved settings back as they found them, and report what they put back. The Convert step fails if it muted the phrase, and the render probe shows a muted clip. |
| **Fixed**: the four speech-to-text robot steps ("no transcript yet", since main's run 310) | Since run 310 the robots run in a job of their own, which has no `libs/`. whisper.cpp's JFK sample wasn't there: the clip was still made, and Transcribe skipped its missing file. `scripts/fetch-fixtures.sh` now fetches the files the robots read from the source tree (that sample, and LibAAF's test AAFs), shallow and sparse, at deps.lock's commits. The speech step fails if the sample is missing. |
| **Fixed**: the File menu robot's AAF imports passed without importing anything (since run 310) | Same cause: LibAAF's test AAFs weren't there, and the steps let a missing folder pass. They are fetched now, and a missing folder fails. |

Checked here (Linux):
- Group 79 passes in full. The last value arrived 10.6 ms after the lane stopped; on the build Mac it took 77 ms
  (PR #80's run 339, where that check passed).
- The new report, given a copy shifted 10 samples on purpose (here only, then removed), names the 10-sample shift.
- Groups 196, 57 and 127 pass (60 checks).
- The MIDI robot, on one settings file as on the Mac. On defaults, Convert passes and Cmd-J renders at -8.9 dBFS.
  With Mute Source on, Convert fails naming it, and Cmd-J renders -200.0 dBFS, the Mac's failure exactly. After
  the menus robot (1,463 of 1,463 steps, 84 changed settings put back, Mute Source among them), Convert and Cmd-J
  pass. Separate Stems fails here only for want of the stem models, which the build Mac has.
- `scripts/fetch-fixtures.sh` fetched both trees in 3 s, byte-identical to the full fetch.

**Built** on GitHub's macOS 26 machines (Apple silicon), not macOS 15: on 22 Dec, main's run 341 (PR #80 merged)
found no macOS 15 Mac in five tries ("not acquired by Runner", a capacity shortage). The app is still built for
macOS 13.0 and later, as before.

| | |
| --- | --- |
| **Fixed**: the speed check (group 202) compared macOS 26's figures with macOS 15's | Its platform was named `macos-arm64` alone. On macOS 26's build Macs the same code opened the stress session 24 % slower than macOS 15's baseline (PR #81's run 342: 16.481 against 13.258; run 340 on macOS 15: 12.852), and rendered within 2 %. The platform now names the system's major version (`macos15-arm64`, `macos26-arm64`); macOS 15's baseline is kept as it was, under its new name. A check fails if the name on macOS has no version. |
| **Deferred**: a macOS 26 speed baseline | There is none yet, so on macOS 26 the speed figures are measured and printed, not compared, which is what the check does on a platform without one. A baseline from one run would fail the next ordinary one (build Macs vary by about a fifth between runs), so it will come from several green macOS 26 runs, each figure the slowest (`scripts/speed-baseline.py`). |

Sources and licences: no new dependency. The fixtures come from whisper.cpp (MIT; `samples/jfk.wav` is public
domain) and LibAAF (GPLv2 or later; its test AAFs come with it), both already in deps.lock, fetched for the robots only. Nothing
goes into the app.

## Sources and licences

- No new dependency. No engine patch added; Tracktion Engine (GPLv3) and JUCE as before.
- macOS: the helpers' activation policy (NSApplication, Apple's AppKit).

## Checked here (Linux, before the Mac run)

- The new groups: 195, 196, 197, 198, 199, 200, 206, 220, 221 and 222, all pass.
- Groups that touch the same code, all pass: 62 (Consolidate), 116, 122, 140, 141, 144, 165, 191, 194, 201 to 205.
- The app compiles (Main.cpp, ArrangeView.cpp, Mixer.cpp, Inspector.cpp); `scripts/check-mac-traps.sh` finds none.

## Try it on the Mac Studio

1. Propylaea on a voice, Rupert, EQ in, low band at its lowest step and full boost: no distortion beyond the unit's own.
   Flip the high-pass, the pad and the model while it plays: no click, no jump.
2. Bypass an effect in its window: the console's slot shows it, in both console views. Undo puts it back.
3. Stopped, click in the ruler at bar 9 and press Record: the take starts at bar 9 (with Loop on it still starts at the
   loop's start; the status bar says so).
4. Record over the middle of a clip: the new take plays there; open the take lanes: the old clip is there whole.
5. Show take lanes and delete a middle take (right-click its name, or click its name and press Delete): the lanes
   close up.
6. Drag a range across clips on two tracks, press Cmd-J: one clip per track over the range; what was outside stays.
7. Save As and any export: the dialog opens in the session's folder. Rename the session, export: the new name.
8. Insert a plug-in in a process of its own and open its window: one Tonkori in the Dock.
9. Trim a few clips: if one still flashes, say which kind of clip (recorded, imported, stretched, edited in a plug-in).
