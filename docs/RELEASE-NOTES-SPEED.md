# What's new: the smoothness pass

Branch 1, item 8. The audit came first (`docs/AUDIT-SPEED.md`, no code). The work follows its order: the 128-track
stress session, the check that fails a slower release, the performance display, then the one-click benchmark.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| Playing a session with automated faders or pans made Save available, though nothing was edited: as the values follow their curves the engine writes them into the session, and the save point counted those writes (found by the speed robot on the stress session; its spy named PLUGIN.volume and PLUGIN.pan) | **Fixed**: a value written while its parameter follows its automation is not an edit; the curve is what is saved, and a change to it still counts | Group 205, written first: automated fader and pan followed through 4 s, Save stays greyed; a fader with no automation moved by hand still makes Save available |
| Playing a session with MIDI clips made Save available too: after each tempo update the engine tells every MIDI clip its mute changed (so a MIDI editor redraws), though it did not (the speed robot's spy named MIDICLIP.mute; its stack led to the engine's tempo update) | **Fixed**: the save point keeps each MIDI clip's mute, and each track's height (the engine repeats it after a freeze), and counts only a real change | Group 205, written first: a MIDI clip told its mute changed, with nothing changed, leaves Save greyed; muting it makes Save available |
| Help > Benchmark used all the memory and the app was killed (the speed robot, after about 30 s): the render's progress window lets the message loop run, and the benchmark window's timer started the whole run again inside itself, each time making another 128-track session | **Fixed**: the run is marked as rendering before it starts, and its Stop button waits until the render is done. The speed robot's peak is now about 440 MB | Group 204, written first: with the message loop running during the render, the offline part runs once (it ran 3 times, each inside the last). Speed robot: all 8 steps pass |

## Built

| Item | Status | Tested by |
|---|---|---|
| The 128-track stress session | **Built**: Help > New Stress Session (128 Tracks) makes it in your Sessions folder and opens it. 96 audio tracks in 8 groups play 8 generated materials (drums, bass, pad, hats, lead, voice, room, plucks), staggered so no two play the same sample together. Each audio track has an EQ, a compressor and a send to a bus; 16 have an Echo; 32 have their fader and pan automated. 24 MIDI tracks play the engine's synthesizer. 8 buses carry Reverbs and Echoes, and a Limiter sits on the master. A marker every 30 s; 10 minutes long | Group 201, written first: its shape, that it plays (finite, heard, under 0 dBFS), that it saves and opens again the same. Speed robot: made from the Help menu, played 10 s, saved |
| Window > Performance | **Built**: where the time goes, live. The last 10 s of audio blocks against their deadline (each column's mean and worst, the deadline drawn across), with the mean, the worst and the late blocks since play started. The last 600 refreshes of the display as they arrived, with the share on time and the worst stall (a refresh more than half a frame late means the drawing was held up). The five tracks whose plug-ins take most of the deadline, and the memory since measuring started. Hairlines on the display's own pixels; it measures only while open and draws itself at 30 a second; Reset starts again | Group 203, written first: the load per window, the 10 s kept, a stall found and measured, half a frame late still on time. Speed robot: opened while the stress session plays, both charts filled, photographed |
| The speed robot | **Built**: `--robot speed`, a step of its own in the Mac run: the stress session made from the Help menu, played 10 s, measured in Window > Performance (photographed), stopped (playing must leave Save greyed, and the file must hold every track), then a short benchmark from a new empty session. Kept apart from the menus robot, which here ran out of memory after 1,400 steps with a 128-track session on top | The robot itself; its report is printed in the run's log |
| Help > Benchmark | **Built**: one click. The stress session is made in a folder of its own, opened again, 30 s rendered, then played for 20 s through the sound card with its master at -100 dB (silent), measured as Window > Performance does. The open session is stopped first and never touched. One paragraph to paste: the build, the Mac, the card, how long it took to make, open and render (and how many times real time), the audio load, late blocks and the drawing. Each run is kept with this Mac's earlier ones (the last 20) | Group 204, written first: the paragraph names every figure (or says it was not played), runs are kept newest first, the offline part makes, opens and renders, each timed. Speed robot: a short run (one minute, 3 s rendered, 5 s played), its paragraph and its picture |
| A release that got slower fails | **Built**: group 202 renders 3 s of the stress session and opens it, each the quickest of seven rounds, as a ratio to a fixed reference timed in the same rounds (so the machine's own speed divides out). It compares them with the baseline kept in `perf/baseline-<platform>.json`. Work more than 15 % slower fails; quicker work is reported. `scripts/speed-baseline.py` writes a baseline from a run's log | Group 202, written first: 20 % slower fails, 5 % passes, 20 % quicker is reported, new and missing work is named, a pause in one round does not decide, the baseline file round-trips |

## Deferred

| Item | Why |
|---|---|
| The stress session's 10 s of play stalled once in four local runs of the speed robot (the playhead at 0.1 s after 30 s), on a machine with no sound card | Not seen again in three runs; watched on the Mac runs before anything is changed |
| Which track was late in the worst block, and late reads from disk | The engine times the whole callback, not each track's part of it, and reports no late reads; both need engine patches, kept for a later pass |
| The fixes the audit points to (repaint only what moved; one poll for all the track headers) | After Build 63 lands, measured before and after with these tools |
| The drawing figures (painting the arrangement and the mixer at 128 tracks) in group 202 | Build 63 changes how the arrangement draws while playing. They are measured after it lands, so the baseline isn't taken twice |
| The baseline for macOS | It comes from this pull request's Mac run: its log's SPEED line, written with `scripts/speed-baseline.py`. Until it is in the repository, group 202 measures and prints, and fails nothing |

## Licences

No new dependency and no engine patch. The stress session's audio is generated by the code; nothing is sampled. The
synthesizer is the engine's own (Tracktion Engine, already in the build).
