# Tonkori DAW 0.5.0 build 36

Stability first, as the brief asks. Each item says **Fixed**, **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real mouse events, commands and dialogs on the build Mac, and the File-menu robot runs again with freed memory scribbled.

## Crashes (from the audit of build 35)

| Item | Status | Test |
|---|---|---|
| File > Close Session used freed memory (A1) | **Fixed** | File-menu robot with freed memory poisoned: 47 of 47 |
| Mac crash reports had no stack (A2) | **Fixed**: the stack is read from the signal's registers, on any thread | Self-test 42: deliberate crashes on the main thread, a worker thread, a stack overflow and an abort |
| A plug-in crashing while its window closes or while it unloads took the app down (A3) | **Fixed** (engine patch 0009): contained like any other plug-in crash | Self-test, crash guard |
| Save As reloaded every plug-in (A4) | **Fixed**: the session is written to the new place; nothing reloads | File-menu robot |
| Reports had no build number and no clicks (A5) | **Fixed**: build, commit, thread name, last clicks; macOS writes its own report as well; a dSYM file with each release | Self-test 42 |
| Insert palette, Plug-in Manager and scanner could act on a closed session or a rebuilt list (A6 to A8) | **Fixed** | Menus robot: 300-plug-in library, every insert while playing |
| Clean-quit marker removed before shutdown finished (A9) | **Fixed**: removed last | — |
| Freezes left no trace | **Built**: a watchdog writes a freeze report with the interface thread's stack after 10 s; if it recovers, the report is kept as a stall | Self-test 42 |
| Track input menu, warp jobs and "Load anyway?" held objects that could be gone (B6, B8) | **Fixed** | Menus robot |

## Section 1: bugs and stability

| Item | Status | Test |
|---|---|---|
| 1.1 Plug-in window blank on reopen | **Fixed**: closing a plug-in window now hides it and keeps its editor alive, as Logic and Pyramix do (instant reopen, same page). Right-click > Reload editor rebuilds one that draws nothing | Robot opens and closes windows from the strip and the header. Confirm with the plug-in where you saw it |
| 1.2 Drag-zoom jitter | **Fixed**: a zoom or scroll while playing pauses Follow until Play or the Follow button | Robot |
| 1.3 Clip overwrite on drag | **Built**: a dropped clip overwrites what it lands on; hold Command at the release to put it on a take lane instead; Clip > Overwrite on Drop turns it off per session; one undo step | Self-test 43 (every overlap and its undo); robot drags clips with the pointer |
| 1.4 Playback start with a loop on | **Fixed**: Play starts at the loop's start | Robot |
| 1.5 Crash recovery | **Built**: autosave is written in the background (playback no longer pauses); 20 timestamped autosaves kept; recovery offers the newest; File > Backups lists them | Robot |
| 1.6 MIDI editor audit | **Fixed**: a note removed during a drag (Cmd+Z mid-drag) is let go at once. 1,500 fuzzed edits with undo and redo while playing: no invalid note | Self-test 43 |

## Section 2: workflow

| Item | Status | Test |
|---|---|---|
| 2.1 Rename on Option+R | **Built**: the name is selected, ready to type; Enter keeps, Esc cancels | Robot |
| 2.2 Title bar | **Built**: the session's name, "Edited" while unsaved; on the Mac the file's icon in the title bar | Robot |
| 2.3 Click to locate while playing | **Built**: the ruler and empty timeline; playback carries on from there | Robot (pointer) |
| 2.4 Track reorder | **Built**: drag a track header or a mixer strip; both views follow; one undo step | Self-test 43; robot drags in both views |
| 2.5 Plug-in bypass on strip and header | **Built**: inserts on the track header (chips on tall tracks, an FX menu on short ones); the dot bypasses; the name opens and closes the window | Robot |

## Also asked for during this build

| Item | Status | Test |
|---|---|---|
| Larger text | **Built**: Window > Text Size (four sizes, all windows), Ctrl+Option+= and Ctrl+Option+−; Settings > Appearance adds interface zoom | Robot screenshots at every size |
| The control that opens a window closes it | **Built** for plug-in windows (strip, header), the Meter Bridge, Take Log, Plug-in Manager, Settings and the MIDI editor | Robot |
| Texture | **Built**: Settings > Appearance > Material (Off, Subtle, Present): concrete, washi, reeded glass, lime, larch, charred wood and strata, each scheme with its own | Robot screenshots |
| Cancel on long jobs | **Built**: renders, exports (mix, stems, clips, MIDI, video, CD image, DDP, AAF and OMF), import conversion, loudness measurement, time and pitch; Esc works too; nothing half-written is left. The room measurement, space capture and latency test use their start button as Stop | Robot presses Cancel on an export, a stems export and an import conversion |

## Deferred

| Item | Reason |
|---|---|
| 3.1 Audio formats, 3.2 Video formats | The brief puts stability first. Each format needs a round-trip test with real files. Build 37 or later |
| 4.x New 64-bit plug-ins | Each needs its own null, latency and 32/64-bit tests. After the power work (build 37) |
| 5 Mixer design | Not yet decided. The mixer has the new material, readable sizes and drag-to-reorder |
| Plug-ins in a separate process | The full answer to third-party crashes, and a large change of its own. Contained in-process for now |
| Power (MADIface, freeze, per-plug-in CPU, buffer modes) | Asked for during this build; next, as build 37 |
