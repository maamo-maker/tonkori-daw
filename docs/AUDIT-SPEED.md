# The smoothness pass: audit (Branch 1, item 8)

Written before any code. What Tonkori already measures about its own speed, where its time goes when a big session
plays, and the plan for the four things the pass builds: a performance display, a one-click benchmark, the 128-track
stress session, and a self-test that fails a release that got slower. Read against main at 677ec26 (14 Dec); Build 63
("Feel"), which moves the playhead and the meters onto the display's refresh, is approved and about to land, so each
finding says what Build 63 changes.

## 1. What is measured today

| Where | What it shows | Limits |
|---|---|---|
| Status bar (`src/StatusBar.h`, 30 Hz) | The device's CPU load (JUCE's average over callbacks), xruns since the device opened, the engine profile | One number, an average: a session that drops one block in a thousand reads 40 %. Xruns count since the device opened, not since play |
| Window > Power (`src/ui/PowerPanel.h`, `src/engine/Power.h`, 4 Hz) | Buffer mode (Tracking 128, Mixing 1024), monitoring in the interface, cores, 64-bit mixing, read-ahead; every track by CPU with its heaviest plug-in, and Freeze | Per plug-in CPU is the engine's own estimate; nothing about the drawing side, disk or memory |
| Help > Tonkori Immersive Load Test (`src/ui/ImmersiveLoadTest.h`, `src/immersive/LoadTest.h`) | A scene of n moving objects played silently through the Mac's sound card: CPU per block (mean, 99th and 99.9th percentile, peak) against the block's time, late blocks, cores busy, memory | Immersive objects only, not a whole session; a window of its own, not a live display |
| Self-test group 79 and its workflow (`.github/workflows/immersive-soak-macos.yml`) | 64 objects at 64 samples in real time for 1 to 30 minutes: dropouts (strict on the soak workflow), memory, allocations on the audio thread; the CPU of 128 objects | Pass or fail on dropouts and memory; the CPU figures are printed, never compared with an earlier build |
| Group 128 and others | Precision, latency, correctness | No timing of the drawing side anywhere |

So: the audio side is measured well for the immersive renderer and only as an average for everything else; the
drawing side (the message thread) is not measured at all; no figure is kept from one build to the next.

## 2. Where the time goes in a big session (read from the code)

Audio thread (the engine's graph):

- Tracks render in parallel on every core (`getNumberOfCPUsToUseForAudio` = all cores, joined to Core Audio's
  workgroup). Plug-ins, the summing (64-bit since the precision pass), meters per track and sends.
- What is not visible: which node was late. The engine has per-plug-in CPU, but no per-block record of the graph's
  critical path, so a late block cannot be traced to a track.

Message thread (the drawing):

- **The arrangement repaints whole while playing.** `ArrangeView::timerCallback` calls `canvas->repaint()` and
  `ruler->repaint()` on every tick while the transport runs: every visible clip, waveform and automation curve is
  redrawn 30 times a second, though only the playhead moved. With 128 tracks visible this is the largest drawing cost.
  Build 63 redraws only the strips the playhead crosses; the audit's measurement (section 4) should confirm it.
- **One timer per track header.** Each `TrackHeader` polls at 8 Hz and each `AutomationHeader` at 10 Hz, the latter
  repainting itself every tick (`refresh(); repaint();`). At 128 tracks with two lanes each that is about 3,600
  timer callbacks and 2,500 repaints a second, mostly of things that did not change.
- **About 70 timers in all** (27 at 30 Hz, 4 at 60 Hz), each its own callback on the message thread. The mixer's
  desk meters already use the display's refresh (`VBlankAttachment`, Build 67); Build 63 brings the playhead and the
  other meters onto it.
- **The main component's 30 Hz timer** does autosave checks, disk space, the reference follower, the window title
  every half second and the automation passes: cheap, but on every tick.

Disk and memory: read-ahead is a setting in Window > Power; nothing reports a read that arrived late. Memory is
measured only by group 79.

## 3. What a slower build looks like, and why it is hard to catch

- GitHub's macOS runners are virtual machines: group 79 has seen the audio thread woken 3.66 ms late, and a timing
  decided by one pause (run 179). Wall-clock time is not a measure there.
- What holds up: **CPU time spent on a fixed piece of work, the quickest of several rounds**, interleaved with a
  reference workload timed in the same run (a pause adds time, never removes it; the reference cancels the machine's
  own speed). Group 79's renderer check now works this way (Branch 1, item 5).

## 4. The plan

Each item has its tests first. New self-test groups from 150 to 169 and 200 to 219, new commands from 0x6000 to 0x60FF.

### 4.1 The performance display: Window > Performance

A live view of where the time goes, for the owner and for the robots.

- **Audio**: the load of each block against its deadline as a strip chart (the last 10 s, one column per block
  group), with the mean, the 99th percentile and the worst; late blocks since play started (not since the device
  opened), and the track whose graph node was slowest in the worst block.
- **Drawing**: the message thread's frames: how long each took, the 99th percentile and the worst, and stalls over
  50 ms with what was running (a timer, a repaint of a named component, a menu).
- **Disk and memory**: late reads from disk (read-ahead misses), memory now and its growth since play started.
- Graphics: super fine detail and legibility first (hairline charts on the display's own pixels, figures in the
  monospace face, every number labelled with its unit), then beauty. It draws on the display's refresh and costs
  nothing when closed.
- Tests: the collectors in a self-test group (a fake clock: a late block, a stall, a slow node, each found and named);
  the menus robot opens it while the stress session plays and photographs it.

### 4.2 The one-click benchmark: Help > Benchmark

- One click makes the stress session in a temporary folder, plays it twice (offline render, then real time through
  the sound card, silently, as the Immersive Load Test does), and writes a paragraph the owner can paste: the build,
  the Mac, the buffer, audio load (mean, 99th, worst), late blocks, drawing frames (mean, 99th, worst), the time to
  open and to render.
- Results are kept (Application Support), so the window shows this Mac's earlier runs beside the new one.
- Tests: a self-test runs it offline on a small session; the robots run it once and check the paragraph's lines.

### 4.3 The 128-track stress session

- Made by code, so it is the same everywhere: 128 tracks (96 audio with generated material, 24 MIDI on the built-in
  instruments, 8 buses and a master), each audio track with an EQ, a compressor and a send; 16 with a delay or a
  reverb; automation on a third of the faders and pans; 8 groups; 2 hours long, with markers.
- Help > New Stress Session (128 Tracks) makes it (and Help > Benchmark makes its own); it opens like any session.
- Tests: its shape (counts, routing, automation, plug-ins) checked in a self-test; it opens, plays 10 s and saves in
  the robots.

### 4.4 The self-test that fails a slower release

- A group times fixed work: rendering 30 s of the stress session offline, opening it, and painting the arrangement
  and the mixer at 128 tracks into an image (the drawing cost without a display). Each is the quickest of nine rounds,
  as a ratio to a reference workload timed in the same rounds.
- The ratios are compared with a baseline kept in the repository (`perf/baseline-macos.json`). A ratio more than 15 %
  over its baseline fails the group; one more than 15 % under it says so (a new baseline is a decision, written by a
  script and named in the release notes).
- On a pull request the Mac run checks it; the build's figures go into the release notes, so the history is visible.
- Tests first: the comparison itself (a fake set of timings that got slower fails, one within the noise passes, a
  pause in one round does not decide).

### 4.5 Fixes the audit already points to (each test first)

- Repaint only what moved while playing (after Build 63, measure first: if the arrangement still repaints whole
  anywhere, the drawing benchmark shows it).
- One poll for all the track headers instead of one timer each, and a header repaints only when what it shows has
  changed.
- The automation headers repaint only on change.

## 5. Order

Build 63 lands first (it changes the drawing side). Then: the stress session (4.3), the measurement (4.4 and the
collectors behind 4.1), the display (4.1), the benchmark (4.2), then the fixes (4.5), each measured before and
after with the new group.
