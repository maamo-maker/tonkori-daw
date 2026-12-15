# What's new

This release holds builds 36 to 39. Builds 36 and 37 stopped on the build Mac at two self-test checks that pass on Linux. Build 38 fixed those, and it is the first release with all of the below.

Build 39: the Rename field (Option+R) now takes the keyboard even when macOS makes the dialog's window key a moment late. The robot checks the selection when the app runs in the background on the build machine.

Robots on the build Mac, build 38. No crash in any run:
- the File menu robot, with freed memory scribbled: 47 of 47
- the chaos robot: 2,338 random actions while playing
- the menus robot: 751 of 752. Rename's field wasn't focused there, because a robot started from a script runs the app in the background
- the plain File menu robot: 46 of 47. Its one miss was a timing check: the LTC chase locked 22.5 ms off on the build machine. The same check passed in the scribbled run.

## Build 36: stability first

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


## Build 37: power

Asked for during build 36: use the MADIface Pro for extra processing if allowed, and get the most power out of the DAW in every sense.

## The MADIface Pro

RME's TotalMix FX chart lists the MADIface Pro as "no Dynamics". Its product page names 3-band parametric EQs and reverb/echo as its processing. RME offers no way to run other code on the interface. Routing a track through its EQ and back (Loopback) is allowed, but it costs a round trip of latency to save an EQ that uses almost no CPU on the M1 Max. So it can't take plug-ins off the Mac.

What it does carry, and what Tonkori already gives it: zero-latency monitoring of armed tracks, headphone mixes, and Room EQ. Because the interface carries the monitoring, the Mac can run its largest buffer while you record. That is the MADIface's real contribution to power, and it is what the buffer modes below use.

## Built

| Item | What it does | Test |
|---|---|---|
| Freeze | Track > Freeze Selected Tracks, the track header and mixer strip menus, or the Power window. A track's plug-ins up to its fader render once to a 32-bit float file and switch off; its fader, pan and sends stay live. The header gets a frost mark and the strip a cold line. Editing a frozen track's clips unfreezes it, and the status bar says so. Cancel during the render leaves the track live. Frozen tracks stay frozen after a relaunch (their files are kept; ones unused for 60 days go) | Self-test 44: the frozen track nulls against its live render, bit for bit; robot: freeze, unfreeze on edit, Cancel |
| Buffer modes | Transport > Tracking Buffer (lowest latency) / Mixing Buffer (most plug-ins), also in the Power window. Sizes come from what the device offers (Tracking 64, Mixing up to 2048). With monitoring in TotalMix FX, Mixing is safe while recording; without it, the status bar warns about the latency | Self-test 44; robot switches both ways |
| CPU per plug-in | A line under each insert slot and chip, full width at 25 % of the audio time, amber above 10 %, red above 25 %; the figure is in its tooltip | Self-test 44; robot |
| Power window | Window > Power: buffer mode, whether monitoring is in the interface, cores and read-ahead, then every track by CPU with its heaviest plug-in and a Freeze button | Robot |
| Read-ahead | Audio files are read 15 s ahead on a 16 GB Mac and 30 s on 32 GB or more (the engine's default is 6 s), so a slow or external drive stalls nothing | Self-test 44 |

## Already in place (earlier builds)

Real-time audio threads in Core Audio's workgroup (macOS schedules them on the performance cores), every core on audio, 64-bit summing and 64-bit plug-ins where they support it, offline renders on all cores, the Mac kept awake for audio, and best sinc resampling.

