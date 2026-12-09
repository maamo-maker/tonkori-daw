# What's new in build 42

Automation you can shape, every audio format for export, session templates, and files that become named tracks when you drop them in. Each item says **Fixed**, **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and a simulated mouse on the build Mac.

Notes for build 41 are in `docs/RELEASE-NOTES-BUILD41.md`.

## Fixed

| Item | Status | Test |
|---|---|---|
| Undo after a save could still undo a step you never took: a save writes each plug-in's bus layout, and the engine recorded that as an undo step (build 41's patch 0010 covered the plug-in's settings, not its layout) | **Fixed** (engine patch 0011): the layout is written outside the undo history | Self-test 47 fails without the patch and passes with it; this was the cause of the two Assistant undo failures in build 41's menus robot |
| The same with the built-in synth (the one a dropped MIDI file's track gets) and the AirWindows processors: a save wrote their state as an undo step named "Save", so Undo after a save left your last edit in place | **Fixed** (engine patch 0012) | Self-test 47 fails without the patch and passes with it; robot: files dropped in, saved, then one Undo takes them all away |
| A file that was missing when a session last pointed at it (an old session reopened, a drive not yet mounted) was reported "unreadable" when imported after it came back to the same place | **Fixed**: importing looks at the file again first | Self-test 51; robot: the engine looks at the paths while nothing is there, then the files are put there and dropped in |

## Built: automation editing

The lanes under a track are redrawn in relief: a recessed floor with its figures (0, -6, -12, -24 on a fader; quarters on anything else), the line in the track's own color, and each point a small lamp. The header shows the device above the parameter (MIXER / Volume, ECHO / Mix), one click to choose another, the value now in a small window, and a lamp while the lane holds automation.

| Item | Status | Test |
|---|---|---|
| **A** button on each track: folds the lanes away and back, keeping which ones they were; with none chosen, opens a lane for each automated parameter (the volume if nothing is automated) | **Built** | Self-test 51; robot: the lanes fold and come back, the same two |
| Click the line: a point on it, at the value the line had there | **Built** | Robot: the point lands on the line, the value unchanged |
| Drag the line: the segment moves up or down whole, both ends in step, never in time; it stops at the top or bottom with its slope kept | **Built** | Self-test 51; robot: a segment taken in the middle moves down whole, one Undo puts it back |
| Hold a point: its value and time beside it | **Built** | Robot photograph |
| Option-drag a point: a tenth of the speed, 0.1 dB steps on a fader; Option-Command: a hundredth, 0.01 dB (the same rule as every knob) | **Built** | Robot: each moves the point a tenth (a hundredth) as far, and lands on a 0.1 (0.01) dB step |
| Right-click a point: type its value as the lane shows it ("-6.5", "40 %", "2.5k"), or delete it | **Built** | Self-test 51: -6, -6.5 dB, +3 and 0.0 dB land within 0.01 dB; an effect's mix takes 40 % |
| Command-drag draws freehand; with Grid on, it draws in steps, one flat value per grid cell, and cells a quick stroke skips take the value before them | **Built** | Self-test 51; robot: three steps of a sixteenth, each flat, the skipped cell carried |
| Right-click a selection > Shape across the selection: Rise, Fall, S-curve, Sine, Triangle, Square, Saw; the cyclic ones in 1, 2, 4 or 8 cycles or one per beat. The curve outside the selection is kept, and a shape drawn again in the same place replaces the last one | **Built** | Self-test 51: tops, bottoms and edges of each shape where they should be; no stray points after drawing twice; one Undo takes a shape away |
| What is drawn is what plays | **Built** | Self-test 51: a square drawn on the volume renders at -6.0 dBFS on and -150 dB off |

## Built: audio formats (brief 3.1)

| Item | Status | Test |
|---|---|---|
| File > Export: WAV and BWF (16, 24, 32-bit, 32 and 64-bit float; description, originator and time reference from the session's timecode; RF64 past 4 GB), AIFF, CAF, FLAC, ALAC, AAC, MP3, Ogg Vorbis, Opus, at rates up to 384 kHz | **Built** | Self-test 49: every format written and read back; lossless ones exactly, lossy ones in time to the sample; a BWF's time reference reads back as written; DXD (352.8 kHz) and 384 kHz exactly |
| Import of what the engine can't open itself (Opus, 64-bit float, BW64 and others) by conversion, and gapless MP3 and M4A | **Built** | Self-test 49 |
| The encoders: FFmpeg built with LAME (LGPL) and Opus (BSD) from pinned sources; AAC uses Apple's encoder | **Built** | The build Mac rebuilds FFmpeg once for this build |

## Built: session templates (brief 6)

File > New Session offers an empty session, these eight, and any you save yourself: **Film Scoring, Recording Session** (MADI inputs mapped), **Editing Session** (source and destination), **Sound Design, Symphonic Orchestra Recording** (Decca tree, outriggers, spots, ambience, stem buses), **Podcast / Dialogue, Mixing, Mastering**. Each sets tracks, buses, returns and sends, processors with presets, inputs, markers, colors, tempo, timecode and the meters' reference level.

| Item | Status | Test |
|---|---|---|
| The eight templates | **Built** | Robot: each one opens and saves with its tracks, buses, processors, markers and meter reference, and leaves nothing in the undo history |

## Built: smaller things you asked for

| Item | Status | Test |
|---|---|---|
| Files dropped into a new session (or below the tracks, or onto a new session's empty track) each get a track named for the instrument in the file's name (KICK_IN_take03 is Kick In, gtr2_amp is Guitar 2 Amp), colored by family; MIDI files make MIDI tracks; names it can't read are asked for in one dialog | **Built** | Self-test 50: 31 file names, and seven that must not be read as instruments; robot: a drop into a new session and its undo |
| Double-click a clip, or a piece of a split one: the Inspector opens on its own gain and warp | **Built** | Robot: split, double-click, the knob turns that piece only, one Undo |
| Clip gain as a knob beside its figure | **Built** | Robot |
| Option-drag on every knob and fader moves in steps of 0.1; Option-Command-drag in 0.01 | **Built** | Self-test 50 |

## Deferred

| Item | Why | When |
|---|---|---|
| Envelopes drawn over the clips themselves (Live's other view), and clip envelopes that move with a clip | The lanes came first | Next builds |
| When you name an output, the arrow keys don't move in the name box | You asked for this last | Last, as you asked |
| With playback stopped, a click in the timeline doesn't set where Play starts | You asked for this last | Last, as you asked |
| The suite's other processors: match EQ, transient shaper, de-esser, dynamic EQ | Not started | Next builds |
| A mastering Assistant that proposes a chain from the measurements (Local mode) | Not started | Next builds |
| More tools for Claude: clips and edits, sends and routing, MIDI, exports | Not started | Next builds |
| Video formats (brief 3.2): ProRes 4444 XQ, DNxHR 444, HEVC 10-bit, 12-bit, 8K, stream copy | Audio first | Next |
| Meter Bridge, MIDI editor and tool windows in relief; the Classic Console view (brief 5.1 to 5.3) | Not started | After video formats |
| Plug-ins in a separate process | The largest stability item left; needs scoping first | Not scheduled |
| LTC chase timing on the build Mac | Still not understood, so still open | Open |
