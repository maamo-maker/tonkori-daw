# What's new in build 52

Build 52 covers the seven defaults of the Build 50 build prompt and the conditional rows Build 51 deferred. Four chats built it: the main line, lane B (Speech-to-Text), lane C (MusicXML) and lane D (MIDI learn and MIDI clock out), as `docs/SPRINT-TO-62.md` sets out. Every item's tests were written before its code.

Notes for build 51 are in `docs/RELEASE-NOTES-BUILD51.md`, and for build 58 (recorders and DSD) in `docs/RELEASE-NOTES-BUILD58.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| MPE clips lost the notes on channels 15 and 16 when playback started inside them. The engine took the MPE note channels as 2 to 14 where it restores sounding notes at a start or a jump (the lower zone's note channels are 2 to 16) | **Fixed** (engine patch 0019) | Self-test 69: a chord of 15 notes uses all 15 channels; played from 1.5 s inside it, all 15 sound again (13 before the fix) |
| MIDI clock out: the engine's own clock generator gave every clock in a block the block's start time, so each clock left up to a block late (10.7 ms at 512 samples) | **Fixed** by lane D's clock source (engine patch 0018) | Self-test 103: 192 clocks in 4 s at 120 BPM, each within a sample of its time |
| Process with Plug-in rendered a plug-in from outside (an Audio Unit, a VST3) before it had opened, so the clip came back unprocessed. It opens on the message thread, in its own process once its helper has loaded it | **Fixed**: the render waits for the plug-in to open (up to a minute) and says so if it does not | Self-test 69 (Mac): Apple's AULowpass, its cutoff at its lowest, in the out-of-process host, takes the tone down by more than 20 dB |
| Track colours were hard to see: a 4 to 5 pixel band at the header's left edge, and thin, half-transparent bands for the groups a track sits in | **Fixed**: a 10-pixel band, the whole header lightly washed in the track's colour (a group's more strongly), and each enclosing group's band solid and 4 pixels wide | Robot: the group screenshot (`group.png`) checked by eye |
| The Settings window's tab names ran into each other, and squeezed further as the window narrowed: each tab was sized for a smaller font than it is drawn in | **Fixed**: each tab is as wide as its name in its own font plus room either side; tabs never shrink (a window too narrow for all of them lists the rest under the bar's extras button), and the window keeps at least 780 pixels, where all seven fit | Robot: the Settings window pictured at full width and at its smallest (`appearance-tab.png`, `settings-narrowest.png`) |
| Library items copied their audio into each session that used them | **Fixed**: a library item's clips play the library's audio where it lies; File > Save a Copy with All Audio collects it | Self-test 69: the clip's file is inside the library folder; the copy holds it |

## Built

| Item | Status | Tested by |
|---|---|---|
| 52.1 Offline processing with any plug-in | **Built**: Clip > Process with Plug-in... opens the plug-in's own window with a Process panel beside it; Process renders the clip (with a second of handle each side) through it into a new file, its latency compensated, and the clip plays that. The clip keeps the plug-in and its settings; the original stays in the Clip List. Clip > Revert to Unprocessed puts it back. A plug-in that runs in its own process is rendered there | Self-test 69: a clip through the Limiter at +6 dB is exactly the gain times what it played, in time (240 samples of latency compensated); Undo and Revert restore it bit for bit. Robot: process, undo, cancel |
| 52.2 Content browser and global library | **Built**: Window > Content Browser shows the library folder (Settings > Library; Music/Tonkori DAW/Library unless you choose another): folders, audio, MIDI and library items, searched by name beneath it. Insert (or a double-click) puts a file at the insert marker on the selected track, where it lies; a library item as its kind says (a clip group, a track preset, a mixer preset). Audition plays a file on its own. Sessions hold references, not copies | Self-test 69: the folder chosen in Settings is the library; a search finds a file two folders down; an inserted item plays the library's audio. Robot: search, insert, audition, an item inserted and undone |
| 52.3 MPE | **Built**: Settings > MIDI sets each input to Auto (Seaboard, LUMI, LinnStrument, Osmose, Continuum and similar are MPE by name), MPE or Not MPE. An MPE input keeps each note's channel to the track's plug-ins, and records each note's pitch bend, pressure and slide into the note. MPE clips play each note on its own channel (2 to 16), after the MPE Configuration Message (15 note channels, 48 semitones), sent again when the transport starts. A MIDI file's MPE track imports as one MPE clip, and File > Export MIDI File writes the configuration. Copy, paste, duplicate, split and consolidate keep each note's expression; the piano roll draws each note's bend. Clip > Play as MPE switches a clip. No per-note expression lanes yet, as the default says | Self-test 69: 3 recorded notes carry their own bend and pressure; the plug-in hears them on 3 channels with the configuration first; file import and export; a split note's halves keep their bends. Robot: the MIDI page, Play as MPE, a split |
| 52.4 Speech-to-Text (lane B) | **Built**: Clip > Speech-to-Text > Transcribe Selected Clips. Whisper runs on the Mac: its encoder on Core ML when the Core ML model is beside the weights, otherwise on the CPU. A transcription lane along each clip, Find in Transcripts (case, accents and punctuation do not count), and Separate Clip by Word (each cut moved to the quietest 10 ms near the word's edge). Models: Tiny (English), Base, Small, Large v3 Turbo (default), fetched once and checked against the published SHA-1; the Core ML encoders against their SHA-256. Cancel is heard within 50 ms. No audio leaves the Mac. Speaker labels and sentence splitting come later, as the default says | Self-test 93: JFK's "ask not" recognised with at most one word wrong on the CPU and on Core ML; searches with accents and Cyrillic; every separated word whole, the pieces bit for bit as the clip. Robot: searched and separated |
| 52.5 Stem separation | **Built in build 49**: on-device, Demucs v4 through demucs.cpp (both MIT), up to six stems as new tracks. It runs on the CPU, not on the Core ML runtime the default names: the model's Core ML conversion is not part of demucs.cpp | Self-tests 66 and earlier |
| 52.6 Take layout | **Built**: Edit > Source-Destination > Take Layout shows the takes of the selected tracks as lanes. A source point set with a take selected takes its source from that take's lane, and from the same take on every track of its clip group (every mic of the take); the destination is the main lanes. The edit is the 2 to 4 point edit already built, so its crossfades and fit-to-fill apply | Self-test 69: take 2, grouped across two mics, goes to 5 s on both main lanes by a 3-point edit, the takes untouched, one Undo. Robot: marked and performed with the keys' commands |
| 52.7 Reference strip | **Built**: Window > Reference Strip loads a reference recording (resampled once to the device rate, measured to ITU-R BS.1770). Window > Reference A/B switches the monitor between the mix (A) and the reference (B), crossfaded over 10 ms; the reference plays in step with the session from the start time you give, and with Match loudness it is turned up or down to the mix's integrated loudness. The meters keep reading the mix. This is the interpretation of Neumann's reference strip, as the default says | Self-test 69: a -23 LUFS reference beside a -12.7 LUFS mix reads -12.72 on B; A passes bit for bit; the switch steps no more than the signals do. Robot: loaded, B and A |
| Window configurations | **Built**: Window > Window Configurations: Store 1 to 10 keeps which tool windows are open and where, the main window's place, and whether the inspector and the mixer show; Recall 1 to 10 puts them back (each has a command, so each can have a key in Settings > Shortcuts). Rename and Clear. Kept with the app's settings | Self-test 69: stored by slot, through the saved form, replaced, removed, and brought back inside a smaller screen. Robot: the Clip List and the mixer stored, closed and recalled in place |
| MusicXML import and export (lane C) | **Built**: File > Export > Export MusicXML... writes the MIDI tracks as a MusicXML 4.0 score (`.musicxml`, or compressed `.mxl`): measures from the session's metres, tempos, the key, chords, voices, ties, tuplets, accidentals, a grand staff for a wide part, drums as percussion, velocities as dynamics. File > Import > Import MusicXML... reads `.musicxml`, `.xml` and `.mxl` from MuseScore, Finale, Sibelius and Dorico: a MIDI track with an instrument per part, repeats and endings played out, transposing instruments at sounding pitch; an empty session takes the score's tempos and metres. Grace notes and D.C./D.S. jumps are counted, not followed. Build 61's score tools reuse it | Self-test 97: 37 notes in 3 parts read back note for note through both file kinds; files in the styles of MuseScore 4, Finale and Dorico; a session out and back at the same beats. The files validate against the W3C MusicXML schema. Robot: export both kinds, import |
| MIDI learn and controller mapping (lane D) | **Built**: Transport > MIDI Learn...: touch a fader, pan, send, plug-in knob, mute or solo, then move a control (or the other way round). 7 and 14-bit CC, NRPN, pitch bend and notes; absolute with pick-up, three relative encoder forms, toggle and momentary; a range per mapping. A move is one undo step and records automation as a drag does. Saved with the session | Self-test 103 (57 checks). Robot: CC 7 learned to a fader, swept, undone |
| MIDI clock out (lane D) | **Built**: Transport > MIDI Clock Out...: 24 clocks a quarter note on the tempo map, Song Position with Start or Continue, Stop, and Stop / Song Position / Continue at a loop or a locate; an offset from 200 ms early to 50 ms late | Self-test 103. Robot (Mac): a virtual port receives clock for two seconds from bar 2 |
| Hardware inserts | **Built**: Insert > Tonkori Built-in > Hardware Insert puts an outboard unit in a track's chain: a send to a pair of outputs, a return from a pair of inputs, and the round trip (the driver's latency plus the extra delay you set, the difference Settings > Latency & sync measures) reported to delay compensation | Self-test 69: the compensated delay for a given latency and extra delay; with no send or return the track renders bit for bit; routing and delay come back with the session |
| Tonkori Immersive, Step 0 | **Built**: `docs/DESIGN-IMMERSIVE.md` (sources, the audit, six design answers and the tests for nine phases), the eight speaker layouts and the scene model. Nothing of it shows in the app yet; a session with an immersive scene says what this build cannot play | Self-test 70 |

## Deferred

| Item | Status |
|---|---|
| Speaker sets | **Deferred** to the immersive builds (53 to 55), as the default says: a speaker set depends on bus formats |
| Per-note expression lanes in the MIDI editor | **Deferred**, as the MPE default says |
| Generic MIDI feedback to a controller, studio-wide mappings, MIDI clock in | **Deferred** (lane D): Build 56 sends feedback for HUI and Mackie Control |
| Stem separation on Core ML | **Deferred**: it runs on the CPU (see 52.5) |
| A measuring ping inside the Hardware Insert panel | **Deferred**: the extra delay is typed in from Settings > Latency & sync's measurement |

## Defaults that turned out different in use

- **52.5** names the Core ML runtime for stem separation. Build 49's separation runs Demucs on the CPU, because demucs.cpp has no Core ML path; a six-stem separation of a 4-minute song takes minutes, not seconds.
- **52.2** says sessions hold references. They do; a library folder on a drive that is not connected leaves those clips offline until it is, and File > Save a Copy with All Audio is the way to take a session away.

## Found, not changed here

- The 15-minute chaos soak crashed once, at 290 s, during Beat Detective's Conform while the session played (seed 52). It did not recur: not under the debugger with the same seed, not in a second full 15-minute soak with the same seed (22 Conforms), and not in 300 random clip layouts (overlapping, grouped, looped, stretched, on take lanes) conformed and undone under the debugger. Left open, with its log, until it can be reproduced.

- The mixer's fader drag is not undoable (found by lane D): the engine writes the value outside the undo history. MIDI learn's moves are undoable through an undo action of their own.
- MTC quarter frames leave at the start of their block, not at their own time (found by lane D).

## Measured

- **Self-tests.** Groups 69 (Build 52), 70 (Tonkori Immersive's scene), 93 (Speech-to-Text), 97 (MusicXML) and 103 (MIDI learn and clock): 141 checks, all passing.
- **Robots.** Every menu command (1,224 steps), the MIDI and editing robot (109), the File menu robot (51): all passed.
- **Soak test.** The chaos robot for 15 minutes on seed 52: one run crashed at 290 s (see below); the next full run passed, 8,000-odd actions with 22 Beat Detective Conforms among them.
- **Offline processing.** A clip through the Limiter: 240 samples of latency compensated, the result within -135 dB of exact.

## Try it

1. **Content browser:** Window > Content Browser. Type in the search box, select a file, press Audition, then Insert.
2. **Reference:** Window > Reference Strip > Load Reference..., play the session, then Window > Reference A/B.
3. **Speech:** select a spoken clip, Clip > Speech-to-Text > Transcribe Selected Clips, then Separate Clip by Word.
4. **MPE:** Settings > MIDI, set your controller to MPE, arm an instrument track and record.
5. **Process:** select a clip, Clip > Process with Plug-in..., choose a plug-in, set it, press Process.
6. **Window configurations:** open the windows you want, Window > Window Configurations > Store 1; later, Recall 1.
7. **MIDI learn:** Transport > MIDI Learn On / Off, click a fader, move a knob.
8. **Hardware insert:** on a track's insert slot, Tonkori Built-in > Hardware Insert, choose the send and the return.

## Licences

Build 52 adds whisper.cpp and Whisper's weights. No vendor licence was requested and no vendor was contacted.

- whisper.cpp v1.9.6 and its ggml: MIT (new)
- Whisper's weights (OpenAI), the whisper.cpp project's ggml copies: MIT (new; fetched on first use, not shipped)
- `samples/jfk.wav` (tests only): a US government work in the public domain (new)
- EBU ADM Renderer (EAR): BSD-3-Clause-Clear (a test oracle for the immersive builds; not shipped, not installed)
- Tracktion Engine: GPLv3 or later; JUCE: AGPLv3; ARA SDK: Apache 2.0; Rubber Band: GPL v2 or later
- FFmpeg: an LGPL build; LAME: LGPL; Opus: BSD; LibAAF: GPL v2 or later
- Ableton Link: GPL v2 or later; Asio: Boost Software License 1.0
- demucs.cpp and the Demucs v4 models: MIT; Eigen: MPL 2.0
