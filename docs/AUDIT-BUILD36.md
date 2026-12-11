# Tonkori DAW: crash audit and Build 36 structure

Audit date: 8 December 2026. Code audited: build 35 (commit `b6df7d0`). **No code was changed.** This file is not committed.

Inputs: two crash reports from 7 December, `running.txt`, and the Build 36 brief.

---

## 1. Bottom line

1. **One crash defect is proven by a run: File > Close Session uses freed memory** (finding A1). It is in build 35 today. The bad read happens on every Close Session. It usually goes unnoticed, because the new session's view tends to land in the same memory; when something else lands there, the result is a crash or a damaged object.
2. **The two crash reports cannot prove their cause.** Both are a bad memory access (signal 11). Both have an empty stack. That emptiness is a defect in the Mac crash reporter, and the next crash will have the same gap (A2).
3. **Both reports are the + menu crash, fixed in build 29.** They are from 14:25 and 14:45 on 7 December, on build 27 or 28. You confirmed on 8 December that both happened as you clicked **+** on a mixer strip. Before build 29 that click overflowed the stack on a Mac with a large plug-in library (B1). The reports still carry no stack; the confirmation is your account of the click plus the known defect at that click.
4. **Moving clips during playback: no crash defect found.** The drag code commits at mouse-up by clip ID and checks for clips deleted mid-drag. 1,482 clip moves during random playback, with freed memory poisoned, produced no fault. The gap: no automated test drags with the mouse.
5. **Plug-in loading: the load itself is guarded; what surrounds it is not.** A plug-in's window, its destruction, and Save As (which reloads every plug-in) run third-party code with no protection (A3, A4). Three smaller defects sit in the plug-in palette, list and scanner (A6 to A8).
6. **No field crash is open against build 35.** The owner reports build 35 as solid, and `running.txt` was copied while Tonkori was open, so it is not a sign of a bad exit. The one live crash defect is A1, found by a run.
7. **Build 36 should start with the crash reporter.** Until a Mac report carries a stack and a build number, every later crash is a guess.

---

## 2. What the three files show

### 2.1 The two crash reports

| | Report 1 | Report 2 |
|---|---|---|
| App launched | 14:13:44 | 14:44:44 |
| Crash | 14:25:10 | 14:45:53 |
| Signal | 11 (bad memory access) | 11 |
| Last logged action | 14:25:05 Open session `sfbvzfbzdsfb.tki` (the reload that follows Save As at 14:24:57) | 14:45:49 Show/Hide Mixer |
| Gap to crash | 5 s | 4 s |
| Session | Ozone 10 (VST3) loaded at 14:14:14 | the same session, reopened at launch |
| Stack | empty | empty |

The file name carries the launch time, not the crash time (`src/safety/Safety.h:156`). The crash time is the `Time:` line.

**Proven by the reports:**
- The fault was not inside a guarded plug-in call (load, state, prepare, process, open editor). Those are caught and logged as `PLUG-IN CRASHED`; neither report has that line.
- The faulting thread was the main thread or an audio thread. An empty stack on the Mac means the handler ran on the plug-in guard's alternate stack, and only threads that have run plug-in code have one (see A2).
- The build is unknown from the report: it says only `0.5.0`. Release times put build 27 (12:07 EST) or 28 (14:14 EST) on the Mac.

**Not shown by the reports:**
- Which function crashed, or whether plug-in code was running.
- What the mouse did in the last 4 to 5 seconds. Only menu commands, session opens and plug-in inserts are logged.

**Cause (confirmed by the owner on 8 December):**
1. **+ on a mixer strip.** Before build 29 the insert menu recursed without end when one vendor had more than 28 plug-ins, and overflowed the stack. A stack overflow on the main thread gives exactly this report: signal 11, empty stack. Both crashes happened at that click. Fixed in build 29 (commit `337d0cb`).
2. Ruled out for these two reports: Ozone's window or teardown (A3, A4). Those remain real exposures; they are no longer tied to a crash you have seen.
3. Ruled out for these two reports: an unknown fault on the main or audio thread.

### 2.2 running.txt

- Tonkori writes it when a session opens (`src/MainComponent.cpp:528`) and deletes it on a clean quit (`:381`). It holds the session path.
- It proves one thing: Tonkori had `Wasted Days.tki` open and had not quit cleanly when the file was copied.
- The owner confirmed on 8 December that Tonkori was open with Wasted Days at that moment. The marker is normal.
- So there is no evidence of a freeze or an unreported crash. B2 and B4 rest on the source alone.

---

## 3. Findings

**Proven** means shown by a crash report, by a run, or by source that can only behave one way.
**Suspected** means plausible from reading; it needs a reproduction on the Mac or under a sanitizer.

### 3.1 Ranked summary

| ID | Finding | Status | Likelihood | Severity |
|---|---|---|---|---|
| A1 | File > Close Session uses freed memory | Proven (run, with stack) | Fault on every use; visible crash occasional | High |
| A2 | Mac crash reports have no stack | Proven (both reports) | Certain | High |
| A3 | Plug-in window and plug-in destruction run unguarded | Proven (source) | Medium to high | High |
| A4 | Save As reloads the whole session and every plug-in | Proven (source) | Every Save As | High when it fails |
| A5 | Reports lack build number and mouse actions; macOS's own report is suppressed | Proven (reports, source) | Certain | Medium |
| A6 | Insert Plug-in palette used after the session changed writes into the closed session | Proven (source), not reproduced | Low | High |
| A7 | Plug-in scan: four threads change one list with no lock | Proven (source), not reproduced | Low | High |
| A8 | Palette and Plug-in Manager keep pointers into a list that gets rebuilt | Proven (source), not reproduced | Low | High |
| A9 | Clean-quit marker is removed before shutdown finishes | Proven (source) | Medium | Low |
| B1 | The two 7 December crashes are the + menu crash fixed in build 29 | Confirmed by the owner (no stack) | Was certain at that click | Fixed in build 29 |
| B2 | A survived plug-in crash can turn into a freeze later | Suspected | Low to medium | High |
| B3 | MIDI editor keeps note pointers across undo and during drags | Suspected | Medium for MIDI work | High |
| B4 | A stalled session drive freezes the main thread | Suspected | Medium on external drives | Medium |
| B5 | 64-bit plug-in path never run with third-party plug-ins | Suspected | Unknown | Medium |
| B6 | Track input menu keeps device pointers while open | Suspected | Low | High |
| B7 | Window-level timer touches every plug-in window 5 times a second | Suspected | Unknown | Low to medium |
| B8 | Blocking "Load anyway?" dialog and warp callback hold live references | Suspected | Low | High |

### 3.2 Proven

**A1. File > Close Session uses freed memory.**
- Where: `src/MainComponent.cpp:3817` takes a reference to the session's view. Close Session (`:3846-3849`, then `:974-981`) replaces the session at once, which destroys that view (`loadEdit`, `:474`). The command dispatcher then calls `changed()` on the destroyed view at `:4085`.
- Effect: a read of freed memory on every Close Session. By then a whole new session has been built. If the new view took the same memory, nothing shows. If another object took it, Tonkori can write into that object and post a message from it: a crash at that moment, or seconds later in an unrelated place.
- Proof: the File-menu robot on the unchanged build 35 binary, with freed memory overwritten, crashes at step 40 of 47, "Close Session". The menus robot crashes the same way at its last step, also Close Session. Stack: `MainComponent::perform` calling `juce::ChangeBroadcaster::sendChangeMessage`. Without the overwrite the same run passes 47 of 47, which is why CI never saw it.
- Reproduction: run either robot with freed memory overwritten; or File > Close Session repeatedly on the Mac.
- Close Session is the only command that swaps the session inside the dispatcher. New, Open, Revert, Save As and Recent do it later, from a dialog or a deferred call.
- Direction: look the view up again after the command, or defer the swap.

**A2. Mac crash reports have no stack.**
- Where: `src/safety/Safety.h:116-138` (the reporter calls `backtrace`). `patches/0005-tonkori-plugin-crash-guard.patch`, in `tracktion_PluginCrashGuard.h:112` (handlers installed to run on an alternate stack) and `:148` (that stack is created on a thread's first plug-in call).
- Mechanism: once a thread has made one guarded plug-in call, every later fault on it is handled on the alternate stack. Apple's `backtrace` only walks the thread's own stack and returns nothing from an alternate one.
- Consequence: no function names. The "Crashed in: <plug-in>" line (`Safety.h:122-135`) is never written, so a plug-in that takes the app down is never set aside at the next launch (`src/MainSafety.inc:64-78`).
- Reproduction: load any plug-in, then crash on the main thread. Both reports are instances.
- Direction: walk the stack from the signal's saved registers; test with a deliberate crash in CI.

**A3. Plug-in window and plug-in destruction run unguarded.**
- Guarded today: load, state save and load, prepare, process, reset, program change, creating the editor.
- Not guarded:
  - Showing the editor. The plug-in attaches its view when the window becomes visible, after the guarded call has returned: `src/vendor/tracktion_examples/PluginWindow.h:134-139, 191`.
  - Closing the editor: `PluginWindow.h:127-132` and `:141-159`.
  - Destroying the plug-in: `tracktion_ExternalPlugin.cpp:2060-2070`, then the timed deleter at `:219-241`.
  - The plug-in's own drawing, timers and threads.
- A fault in any of these ends Tonkori. It cannot be reproduced on Linux: CI has no third-party plug-in.
- Direction: guard the three calls Tonkori itself makes (show, close, destroy). Drawing and timers can only be contained by hosting plug-ins in a separate process.

**A4. Save As reloads the whole session.**
- Where: `src/MainComponent.cpp:866-878` saves, then calls `loadEdit`.
- `loadEdit` builds the new session, with a second copy of every plug-in, before it releases the old one: `:516` runs before `:566` and `:572`. The first copies are then destroyed one per 100 ms, unguarded (A3).
- Report 1 followed this sequence, but that crash is now attributed to the + click (B1). No crash has been tied to Save As.
- The same order applies to Open and New: both sessions' plug-ins are in memory at once.
- Direction: Save As should point the open session at the new file with no reload.

**A5. Reports are missing three things.**
- Build number: the app only knows `0.5.0` (`CMakeLists.txt:6`, `MainComponent.cpp:250`, `Safety.h:154`). The build number exists only in the zip name.
- Mouse actions: breadcrumbs come from menu commands (`MainComponent.cpp:3803`), session opens (`:527`) and plug-in inserts (`src/plugins/PluginService.h:134`). Opening a plug-in window, clicking +, or dragging a clip leaves no line.
- macOS's own report: JUCE ends the process with a kill signal after Tonkori's report is written (`juce_SystemStats.cpp:256-260`), so macOS writes no crash report with full thread stacks.
- No debug symbols are kept with a release, so addresses in a future stack could not be turned into line numbers.

**A6. Insert Plug-in palette used after the session changed.**
- Where: `src/MainComponent.cpp:1964-1970`. The palette's callback keeps the chosen track alive and then inserts into it. The palette is not closed when a session closes (only at quit, `:401`).
- After a session change the kept track belongs to a destroyed session. The insert's first statement reads that destroyed session (`tracktion_PluginList.cpp:224`).
- Reproduction: select a track, press Cmd+Opt+B, leave the palette open, open another session, then choose a plug-in. Expected: crash or memory corruption.
- Direction: hold the track weakly and close the palette with the session.

**A7. Plug-in scan: one list, four threads, no lock.**
- Where: `src/plugins/PluginService.h:288-306` runs four scan jobs. JUCE adds a failed plug-in to its failed list outside its own lock (`juce_KnownPluginList.cpp:191-196, 267-274`). Tonkori's jobs also read that list (`PluginService.h:302`), and so do the windows (`src/plugins/PluginUI.h:135, 274, 294`).
- Each plug-in is opened in a helper process, which protects against a plug-in crashing. It does not protect against this.
- Reproduction: scan a large library in which several plug-ins fail. A crash needs two failures at nearly the same moment, so it is rare per scan.
- Direction: one lock around every access to the failed list, or collect failures per job and add them on the main thread.

**A8. Palette and Manager keep pointers into a rebuilt list.**
- Where: the list is rebuilt on the next request after any change (`PluginService.h:41-49`, set stale at `:81-87` and `:250-254`).
- The palette's results are never refreshed (`PluginUI.h:433-443`) and are used when drawing and choosing (`:445-448`, `:473-484`).
- The Manager refreshes one message later (`PluginUI.h:255-298`, drawn at `:334-366`).
- Reproduction: open the palette, then change the library some other way (a scan finishing, a favourite toggled in the Manager, the + menu opened on a strip), then press an arrow key or Return in the palette.
- Direction: keep keys, not pointers, or hold the list by shared ownership.

**A9. Clean-quit marker removed too early.**
- Where: `src/MainComponent.cpp:381` deletes the marker; windows, mixer, plug-ins and the session are torn down after it (`:386-424`).
- A crash while quitting therefore looks like a clean quit: no recovery prompt at the next launch.
- Direction: delete the marker as the last step.

### 3.3 Suspected (B1 has since been confirmed)

**B1. The 7 December crashes are the + menu crash. Confirmed.**
- Confirmed by the owner on 8 December: both crashes happened as + was clicked on a mixer strip.
- Supporting evidence: both reports are within 5 s of the mixer being usable; a main-thread stack overflow produces signal 11 with an empty stack; the fix (commit `337d0cb`) shipped two hours later, and the menus robot has since run that menu against a 300-plug-in library.
- Still missing: a stack. That is A2, and it stays first in Build 36.

**B2. A survived plug-in crash can become a freeze.**
- Where: the guard leaves the plug-in from inside the signal handler (`tracktion_PluginCrashGuard.h:193-198`).
- If the plug-in was inside the memory allocator or the system's library loader, their locks stay held. The next call that needs them waits forever. The result is a frozen app, a Force Quit, and `running.txt` with no report.
- The reporter has the same exposure: it uses calls that take the loader's lock (`Safety.h:125, 138`).
- There is no freeze detector, so a freeze leaves no record of what the main thread was doing.
- Reproduction: needs a test plug-in that faults on demand inside an allocation.

**B3. MIDI editor note pointers.**
- Where: selection is a set of raw note pointers (`src/midi/MidiEditorCore.h:37`), cleaned up one message late (`:129-139`). Drags keep raw pointers with no check (`:598-606`, used at `:456-538`; `src/midi/MidiEditorViews.h:168-192`).
- The Arrange view has this check (`src/ui/ArrangeView.cpp:1899-1903`); the MIDI editor does not.
- Reproduction: drag a note and press Cmd+Z during the drag; or undo a note's creation and act on the selection at once.
- This belongs with brief item 1.6.

**B4. A stalled session drive freezes the main thread.**
- Where: autosave writes on the main thread every minute (`src/MainSafety.inc:27-45`, `src/model/SessionFiles.h:64-91`); the disk check runs every 30 s (`MainSafety.inc:105-112`); every Save too.
- `Wasted Days.tki` is on an external volume. A sleeping or slow drive blocks the interface for as long as the write waits.
- Autosave also calls into every plug-in for its state, with its audio paused for that moment (`SessionFiles.h:66`). During playback this is a dropout risk once a minute.
- This is a freeze risk, not a crash. It belongs with brief item 1.5.

**B5. 64-bit plug-in path.**
- Where: `patches/0008-tonkori-plugins-64-bit.patch`, in `tracktion_ExternalPlugin.cpp:1522-1568`. On since build 33.
- It has only run with Tonkori's own processors. A third-party VST3 that claims 64-bit support and mishandles it would be switched off by the guard, not crash the app.
- One bug by reading: when a block is split, the same MIDI is sent with each piece (`:1549-1566`), so an instrument would get doubled notes.

**B6. Track input menu.**
- Where: `src/ui/ArrangeView.cpp:414-438`. The menu keeps pointers to the input devices while it is open.
- If the device list is rebuilt meanwhile (a sample-rate or clock change on the MADIface), choosing an item uses freed objects.

**B7. Window-level timer.**
- Where: `src/ui/FloatingWindow.h:72-81`. Every 200 ms it sets "always on top" on every window but the main one, plug-in windows included.
- Not a crash by itself. It is the first suspect for brief item 1.1 (blank plug-in window on reopen) and for plug-in pop-ups appearing behind their own window.

**B8. Two smaller holds.**
- `src/plugins/PluginService.h:121-131`: a blocking "Load anyway?" dialog for a plug-in that crashed before, shown while references to the session, the chain and the list entry are live.
- `src/ui/ArrangeView.cpp:1735, 2056`: the warp job's completion callback captures the canvas directly.

### 3.4 Moving clips during playback

- **No crash defect found.**
- The drag is a preview until mouse-up; the move is applied by clip ID (`src/ui/ArrangeView.cpp:2368-2425`). Clips deleted mid-drag are detected (`:1899-1903`, `:2049-2051`).
- The audio thread receives fades and clip gain as fixed snapshots (patches 0001, 0002), so editing them while playing cannot corrupt what is being read.
- **Coverage gap:** the robot moves clips through the engine (`src/testing/Robot.inc:592-605`), not with the mouse. Shuffle mode (`ArrangeView.cpp:2378-2398`), copy-drag and lane changes have no automated test during playback.
- **One wrong-result bug, not a crash:** the row a clip started on is stored at mouse-down (`:1876-1877`) and used at mouse-up (`:2414-2421`). If rows change in between (a recording stops and adds a take lane), the clip lands on the wrong track.

---

## 4. What I ran

All on the unchanged build 35 Linux binary, with freed memory overwritten so that any use of it faults at once.

| Run | Result |
|---|---|
| Chaos robot, 3 seeds, 200 s each | 10,766 actions, no fault |
| of which, during random play and stop | 1,482 clip moves, 356 splits, 738 plug-in inserts, 348 editor opens, 352 removes, 210 plug-in moves, 423 undos, 40 session reloads while playing, 46 recordings |
| File-menu robot (47 steps) | Steps 1 to 39 pass. Step 40, Close Session, crashes: finding A1. Steps 41 to 47 did not run |
| Menus robot (673 steps: every menu command, three selection states, while playing) | Steps 1 to 672 pass. Step 673, Close Session, crashes with the same stack: A1 again |

**Not covered by any of this:**
- Third-party plug-ins and their windows (none on Linux or on the CI Mac).
- Mac-only code: the crash reporter, Core Audio, the Mac plug-in windows.
- Mouse drags, the MIDI editor, the plug-in palette across a session change, concurrent scan failures.
- Steps 41 to 47 of the File-menu robot, which sit behind the Close Session crash.
- A full sanitizer build of build 35. It needs about two hours on this machine; I started it and stopped it.

---

## 5. Build 36 structure

Each phase can ship as its own build. Every item carries a regression test. Order follows the brief: stability first.

### Phase 0. Make crashes readable (new; do first)

| Item | Work | Test |
|---|---|---|
| 0.1 | Stack in Mac reports from any thread (A2) | CI: deliberate crash after a plug-in call; report must hold frames |
| 0.2 | Build number and commit in the app, the report and About (A5) | Self-test reads the version text |
| 0.3 | Breadcrumbs for mouse actions: plug-in window open and close, + menu, clip drag start and drop, session plug-in list (A5) | Robot checks the lines appear |
| 0.4 | Let macOS write its own report as well; keep debug symbols with each release (A5) | CI: a system report exists after the deliberate crash |
| 0.5 | Marker removed last (A9); freeze detector that records what the main thread is doing (B2, B4) | Robot: stall the main thread, expect a freeze report |
| 0.6 | Sanitizer chaos run on the build Mac for every release | Part of the gate |
| 0.7 | A small test plug-in (VST3 and AU) built in CI, with a "fault on demand" switch | Used by phase 1 |
| 0.8 | Run the three robots with freed memory overwritten, on Linux and on the build Mac. This is what found A1; it costs no build time | Part of the gate |

### Phase 1. Bugs and stability (brief section 1, plus audit findings)

| Item | State in build 35 | Work | Test |
|---|---|---|---|
| 1.1 Plug-in window blank on reopen | Not reproducible without a third-party plug-in. Path: `Mixer.cpp:537`, `PluginWindow.h:161-194`, editor at `tracktion_ExternalPlugin.cpp:2234-2251` | Diagnose on the test plug-in: B7 first; then editor opened before the plug-in is prepared (`PluginService.h:149-151`). Guard show, close and destroy (A3) | Robot: insert during playback, open, close, reopen 20 times; window must not be blank. Reopen after session reload |
| 1.2 Drag-zoom jitter | Follow snaps the view back whenever the playhead leaves it (`ArrangeView.cpp:3462-3475`) | Manual zoom or scroll pauses follow until the toggle or Play | Robot: zoom while playing; view start must not change |
| 1.3 Clip overwrite on drag | Drop has no overlap handling (`ArrangeView.cpp:2368-2425`) | Drop clears the range underneath in the same undo step; modifier sends it to a take lane | Self-test for every overlap case and its undo; first mouse-drag robot test |
| 1.4 Playback start point | Starts at the time selection, else the insert marker (`MainComponent.cpp:2049-2078`); a clip click moves the marker (`ArrangeView.cpp:2103`) | Loop start wins while a loop is active | Self-test of the start rule |
| 1.5 Crash recovery | Exists: autosave each minute to one file, recovery prompt at launch, 30 timestamped backups on Save. Missing: rolling autosaves, background write, no audio pause (B4) | Timestamped autosave set; write off the main thread; ask plug-ins for state only when changed | Robot: kill the app mid-edit, relaunch, recover; no dropout while autosaving during playback |
| 1.6 MIDI editor audit | B3 open | Deletion checks during drags; selection cleaned at once; fuzz edits and undo | Sanitizer fuzz of every edit and undo/redo, also while playing and recording |
| Audit | A1, A4, A6, A7, A8, B6, B8 | As in section 3. A1 first | One test each; A1 is covered by 0.8 |

### Phase 2. Workflow (brief section 2)

| Item | State in build 35 | Test |
|---|---|---|
| 2.1 Rename | Cmd+R opens a dialog (`MainComponent.cpp:126, 2481-2492`); track names edit in place (`ArrangeView.cpp:201`, `Mixer.cpp:167`). The brief asks for Option+R | Robot: field has focus and the name is selected; Enter and Esc |
| 2.2 Title bar | Fixed text (`src/Main.cpp:106`) | Robot reads the title before and after a change and a save |
| 2.3 Click to locate | A click moves the playhead only when stopped (`ArrangeView.cpp:1743, 2077, 2090, 2104`) | Robot: click while playing; position jumps and playback continues |
| 2.4 Track reordering | Not present | Self-test: reorder and undo; both views match |
| 2.5 Plug-in bypass | Only in the slot's right-click menu (`PluginMenu.h:316, 327`) | Robot: button on strip and header; state matches the plug-in |

### Phase 3. Import and export (brief section 3)

| Item | State in build 35 | Gap |
|---|---|---|
| 3.1 Audio import | WAV, AIFF, FLAC, Ogg; on the Mac also MP3, AAC, ALAC, CAF through Core Audio; DSD | Opus; verify RF64/BW64 over 4 GB, 384 kHz, BWF time stamps kept |
| 3.1 Audio export | WAV only (`MainComponent.cpp:1319`) | Every other format. MP3 and Opus need new encoder libraries |
| 3.2 Video | Import list in `scripts/build-ffmpeg.sh:25-30`. Export: ProRes Proxy to 4444, DNxHR LB to 444, H.264, HEVC, HEVC 10-bit, picture copy (`src/video/Video.cpp:353-390`) | ProRes 4444 XQ, 12-bit, 8K check |

Test: a round-trip file per format in the self-test (write, read back, compare length, rate, depth, metadata).

### Phase 4. New 64-bit plug-ins (brief section 4)

- Present: Dynamics, Channel Strip, Bus Strip, Master Shaper, Delay.
- New: Compressor (4.1), true-peak Limiter (4.2), Echo (4.3, extends Delay), Silence Remover (4.4), vintage dynamics and console strip (4.5, research first).
- Test per processor, as for the existing ones: silence in gives silence out, reported latency matches measured latency, 32-bit and 64-bit agree, presets load.

### Phase 5. Mixer design (brief section 5)

The brief ends at the heading, and the owner has not decided its content. Deferred until it is defined. Starting point when it is: contact sheet 02 (Mix and Tubes) from the design language set.

### Release gate for every build

1. All self-tests pass.
2. File-menu, menus and chaos robots pass on the build Mac.
3. New: the same three robots with freed memory overwritten.
4. New: deliberate-crash check (report has a stack and a build number).
5. New: sanitizer chaos run.
6. New: test plug-in open, close, reopen and fault-on-demand checks.
7. Release notes list each item as Fixed, Built or Deferred, with a reason.

### Deferral candidates

| Item | Reason |
|---|---|
| Hosting third-party plug-ins in a separate process | The only full answer to A3 and B2; a large change of its own |
| MP3 and Opus export | New libraries to add and license-check |
| 8K and 12-bit video | Needs test media of that size |
| 4.5 vintage models | Research-led; no fixed size yet |
| 5 Mixer design | Not yet defined by the owner |

---

## 6. Three questions (all answered on 8 December)

1. Both 7 December crashes happened at the + click. Build 35 is solid: no crash reported on it.
2. Tonkori was open with Wasted Days when `running.txt` was copied.
3. Mixer design: undecided. Deferred.

---

## Notes for the rebuild session

- To rerun the freed-memory check: start the robots with `MALLOC_PERTURB_=165` on Linux, or `MallocScribble=1` on the Mac. The Linux crash report then carries the stack.
- On ARM, use `std::min` and `std::max` for `size_t`, never `juce::jmin` or `juce::jmax` (one such call exists at `src/ui/PluginMenu.h`, in `addEntries`; it compiles today because `juce_dsp` is not visible there).
- GitHub: REST through `gh api` only. Artifact zip downloads are blocked; do not work around it.
- Do not install `pyaaf2` or build Ardour's OMF loader.
- Instructions to the owner are GUI-only.
- Sources for A2: Apple's `thread_stack_pcs.c` (opensource.apple.com, Libc); a patch describing the same limit at gist.github.com/nurse/4712877.
