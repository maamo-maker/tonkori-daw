# What's new in build 49

Everything in the Build 49 brief: Group Tracks, Consolidate, right-click menus everywhere, MIDI files that drop where they land, Convert to MIDI that works and puts its notes under the track, and a MIDI editor built on Live 12's, with the best of Logic, Cubase and Studio One added and the Komplete Kontrol S88 MK3 wired in. Stem separation with a trained model, cleaned by what each instrument is. Tonkori Notes grows into every voice of a mix, RipX's idea in Tonkori's own design. New Session gets a chooser with a card for each template.

Notes for build 48 are in `docs/RELEASE-NOTES-BUILD48.md`.

## Fixed

| Item | Status | Test |
|---|---|---|
| A `.mid` file dropped on a MIDI track's timeline was read as audio and refused | **Fixed**: on a MIDI track it lands on that track where it was dropped; on an audio track, on a new MIDI track right under it; below the tracks, on a new track at the end | Robot (midi): the three drops, notes counted and placed |
| Convert to MIDI made no notes on a sung or played line | **Fixed**: notes are split where the pitch settles on a new value (a median over one vibrato cycle), so vibrato, scoops and drift stay in one note; a note sung again is found by its short dip in level; a one-frame voiced run no longer crashes it | Self-test 23: harder melodies (wide vibrato, scoops, repeated notes); robot (midi): the phrase converts to its 8 notes, within 30 ms of where they were sung |
| The converted notes should go on a new track underneath | **Fixed**: a clip, or a whole track (several clips), makes one MIDI track right under it, with an instrument; a message when nothing is found | Robot (midi): Right-click > Convert to MIDI; the track under the phrase holds its notes |
| MIDI notes in clips were hard to see | **Fixed**: notes are drawn in ink at 6:1 contrast against the clip in every color scheme; soft notes are lighter, never faint | Self-test 41: the softest note's contrast in all eight schemes (at least 3.6:1) |
| Three robot checks failed now and then on the build Mac (Stopped again: the input heard again; Unfreeze from the Power window; Freeze: Cancel during its render) | **Fixed**: each waits on something that arrives on its own time (a 100 ms timer that holds while TotalMix answers late; a render). Those checks now try again for up to 4 to 8 seconds before they fail. A slow Mac is not a wrong result, and a real failure still fails | Robot (menus) here: 900 of 900 |

## Built

| Item | Status | Test |
|---|---|---|
| **Group Tracks** (Cmd G) and **Ungroup** (Shift Cmd G): a group track above the selected tracks, summing them through its own fader and plug-ins; fold it to one row that shows a summary of its tracks' clips; nesting; drag tracks in and out; the mixer follows | **Built** | Self-test 61 (19 checks, including the group's sum nulling against the tracks' and its fader at -6.00 dB); robot (midi): group, fold, unfold, ungroup |
| **Consolidate** (Cmd J; Heal Separation moves to Shift Cmd J): audio rendered as it plays (gain and fades, before the track's plug-ins and fader) into the session's Audio Files; touching pieces healed; MIDI clips merged. Pro Tools key set: Opt Shift 3. Logic key set: Cmd J | **Built** | Self-test 62: exact outside fades, within 3e-5 inside them; robot (midi): split, turn down, Cmd J |
| **Right-click menus everywhere.** Clips: Consolidate, Separate Stems, Export Selected Clips, Remove Silence; Quantise MIDI and Export MIDI File on MIDI clips. Track headers: Duplicate track; Capture MIDI and Insert MIDI Clip on MIDI tracks. The mixer's fader and pan open the channel's menu (they no longer jump to the click). In the MIDI editor: a note (selected first), the ruler (loop this bar, the clip, the selection), the keys (select every C4, or every C), the lane (what it shows, what a drag draws, velocity tools, clear a controller), the chord names | **Built** | Robot (midi): each surface right-clicked as a person does, its menu checked and an item chosen (Open in Piano Roll, Select every, Loop the clip, Show in the lane, Hide chord names, Duplicate track with Undo, the fader left where it was) |
| **MIDI editor on Live 12's**: docked under the arrangement (Window / Dock; Cmd Opt E larger), fitted to the clip; Live 12's keys; zoom by dragging the keys and the ruler; stretch markers; deactivated notes (0); chance, velocity range and release lanes (a clip that varies plays a fresh roll each pass: engine patch 0013); the notes panel; Live 12's MIDI Tools with live preview (Arpeggiate, Connect, Ornament, Quantize, Recombine, Span, Strum, Time Warp, Velocity Shaper, Chords, Humanize; Rhythm, Seed, Shape, Stacks, Euclidean); multi-clip editing with Focus | **Built** | Self-tests 63 and 64 (the tools, chance rolled per pass); robot (midi): docked fit, keys, groups, larger dock, pop-out and back |
| **From other editors**: step input (Logic, Cubase; Live's held-key Right and Left); chord names over the notes, spelled in the key (Cubase, Studio One); note colors by velocity or by note name (Cubase, Logic); drawing shapes for lanes: line, curve, sine, triangle, square, saw (Cubase); a velocity frame to scale, lift and tilt (Studio One); a poly pressure lane, per note | **Built** | Self-test 64 (30 chord shapes, spelling by key, the shapes' values); robot (midi): a chord, a rest, a held note made longer and one taken back, then a note from the MIDI input; poly pressure drawn in a note and played as such; chords named and selected; colors; a sine in CC1 checked at four points; the frame's scale, lift and tilt to the velocity |
| **Capture MIDI** (Shift Cmd C) and **Insert MIDI Clip** (Shift Cmd M). The tempo comes from your playing into an empty session; the phrase is what follows the last pause (2.5 s, or six of your usual gaps); anything before it is kept before the clip's start | **Built** | Self-test 64 (tempo at 82, 96 and 128 bpm; the phrase after a pause; earlier notes kept and revealed by dragging the start back); robot (midi): 12 notes played, captured |
| **Komplete Kontrol S88 MK3**: Native Instruments' host protocol on the keyboard's DAW port (found by itself): transport, loop, metronome, count-in, quantise, undo; tracks in banks of eight with mute, solo and arm; volume and pan on the knobs (0.5, 1 or 3 dB a step); the screens show names, colors, levels and tempo | **Built** | Self-test 65 (the protocol byte for byte, the handshake, every button, knob steps, the screen sent once and not again). On your keyboard: see "To try on the Mac Studio" |
| **Separate Stems** (Clip and Track menus, right-click; Shift Opt Cmd U): Fast (drums, bass, vocals, other) or Best (with guitar and piano); purity; a Residual; each stem also to MIDI if asked; stems under the track in a group, the clip muted, one Undo. Models fetched once on request, each file checked against its SHA-256; a second source is this project's `models-v1` release, made by a new workflow from Meta's checkpoints without PyTorch. Cancel stops it within moments, at the model's next layer: found while testing this build, the first version heard Cancel only between chunks, and a chunk can run for minutes, so the window's thread was ended by force and the app with it. Closing a Tonkori Notes clip while it finds its layers stops them the same way | **Built** | Robot (midi, also on the build Mac): Fast with MIDI on the phrase; 5 stem tracks; the stems and the Residual equal the clip (within -90 dB); the near-empty Drums stem makes no MIDI; Undo; then Cancel 1.5 s into a second run: it stops within 10 s (5 s measured here on two cores) and nothing changes. Self-test 66: a Cancel while the model runs stops it in under 5 s on two cores (3.4 s measured here). The other robots cancel any separation a menu starts. The converter reproduces the published hashes |
| **Stem purity** (your request): each stem is cleaned by what its instrument is (drums are hits and noise; bass and voice one pitch at a time, on the harmonics of the pitch Tonkori Notes follows; every instrument in its range), only where there is evidence the energy belongs to another stem; the gates' leftovers go to the Residual, so nothing is lost | **Built** | Purity benchmark (below): measured gains are modest. Strings have no model of their own and are left in Other |
| **Tonkori Notes, every voice** (RipX's idea, Tonkori's design): the notes of chords, a piano or a mix, optionally in stem layers; each note moved (semitones or cents), muted, turned up or down, recolored harmonic by harmonic, inside the sound; harmonics drawn above every note; a harmonics panel per note; layers shown, hidden or muted; saved with the session. A moved note keeps its formants and vibrato; unedited audio plays bit for bit | **Built** | Self-test 66: C E G found within 5 cents; E muted (-53.8 dB, C and G unchanged); E moved to F (within 0.4 dB of E's level); G -6.0 dB; C's 2nd harmonic -11.9 dB; bit for bit elsewhere; the plug-in through ARA in the engine plays the chord without E |
| **New Session** chooser (your Build 48 note): a card for each starting point (empty, Tonkori's templates, yours), each saying what it sets up (tracks, buses, tempo, timecode, meters); File > New from Template lists Tonkori's templates and yours | **Built** | Robot (templates): every template made from the chooser, 8 of 8 |

## Measured: stem separation and purity

Separation of 12 seconds of a known multitrack (drums, bass, a sung line, a strummed guitar, a piano and pads; Linux, 2 cores). The Mac Studio uses Accelerate and up to 8 cores; the build Mac's time is in this build's robot.txt. Quality is SDR in dB, higher is better:

| Stem | Fast | Best |
|---|---|---|
| Drums | 11.6 | 11.8 |
| Bass | 14.2 | 14.7 |
| Vocals | 12.2 | 13.1 |
| Guitar | in Other | 0.0 (the stem stays empty: see below) |
| Piano | in Other | 1.0 |
| Other | 8.7 (with the guitar and piano in it) | 0.3 |
| Time | 184 s (15 x real time) | 697 s (58 x real time) |

The test guitar is synthetic: plucked strings (Karplus-Strong) strummed G, C, D and E minor through a body resonance. Best's 6-stem model does not hear it as a guitar. Its Guitar stem comes out at -54.6 dBFS against the guitar's -24.0 dBFS, and the guitar lands in Piano and Other, so on this material Best's guitar, piano and other split is no use, while Fast's single Other scores 8.7 dB. This measures how the model treats this synthetic guitar, not a recorded one: try Best on a mix with real guitar and piano on the Mac Studio.

Purity on the Fast stems, at the app's settings (each stem cleaned from its own estimate, the gate on), 0 against 50 % (SDR / SIR, dB): Drums 11.3 / 23.8 becomes 11.3 / 24.1; Bass 14.1 / 30.0 becomes 13.9 / 31.3; Vocals 11.9 / 23.2 becomes 12.2 / 24.1; Other 8.1 / 21.2 becomes 7.7 / 21.8. Bleed from the other stems drops by 0.3 to 1.3 dB on every stem, and overall quality moves by -0.4 to +0.3 dB: a real but small cleaning. The separator's model decides most of the quality; purity removes only bleed it can prove, and sends the rest to the Residual rather than guess.

## Not in this build

| Item | Status | Why |
|---|---|---|
| MPE note expression (a pitch bend and slide per note, as Live 11 and later edit it) | **Not built** | Poly pressure per note is in. Your Build 50 build prompt plans MPE for Build 52 (pitch bend, pressure and slide per note, recorded and played through the engine's MPE mode), so it waits for that build |
| Moving notes in time in Every voice (RipX does) | **Not built** | Pitch, level, mute and harmonics are in; moving a note in time inside a mix needs its share time-stretched and the gap it leaves filled |
| A strings stem | **Not built** | No public model separates strings; they stay in Other (or Guitar and Piano in Best) |

## To try on the Mac Studio

- The S88 MK3: its screen should show Tonkori's tracks within two seconds of launch; Play, Rec, Loop, the knobs and track buttons.
- Separate Stems on a real mix (Fast first; the first time it fetches 84 MB), then Best on a mix with real guitar and piano.
- Tonkori Notes > Every voice on a piano or guitar clip; Find layers on a mix.
- From build 48, still open: the arrow keys in a Save dialog's name box; an AU or VST3 plug-in set to Run in its own process, with its window open; LTC chase from a real LTC source.
