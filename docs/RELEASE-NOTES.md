# What's new in build 46

Everything that was left on build 43's deferred list is in this build: the Classic Console with its long strips, EQ and dynamics modules and new faders; clip envelopes; plug-ins in a process of their own; Match EQ; the mastering Assistant and more tools for Claude; the Meter Bridge, the MIDI editor and the tool windows in relief; the LTC chase timing. On the way, the Assistant's work found a bug that had been there since the processors were made: an automation lane on a Tonkori processor's parameter moved the figure and not the sound. That is fixed, below. Each item says **Fixed** or **Built**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and a simulated mouse on the build Mac.

Notes for build 45 are in `docs/RELEASE-NOTES-BUILD45.md`.

## Built: the Classic Console (brief 5.1 to 5.3)

View > Classic Console turns the mixer into long strips. The design study behind the faders is in `docs/FADER-STUDY.md`, with its sources.

| Item | Status | Test |
|---|---|---|
| Long strips, 104 px wide: the track's colour on top, an EQ module and a dynamics module, inserts, sends and output, pan, then a long fader with its meter the full length beside it, the level, the name on a scribble strip at the fader, and M, S, R. The fader keeps its length first; the modules show their knobs when there is room and their headers when there is not (a docked mixer) | **Built** | Robot (shots): the console turned on, photographed in Ink and Paper, docked and floating, and off again |
| Every channel comes with its EQ and dynamics preloaded: the Desk EQ and the Desk Dynamics (the Desk's own two halves, now processors of their own in the EQ and Dynamics lists), at the head of the chain, switched out as a desk's are until you press IN, so nothing sounds different and nothing runs. One undo step; a module you remove (or take away with Undo) is not put back | **Built** | Self-test 57: placed, switched out, offered once, and the channel renders bit for bit as before |
| Each slot takes any processor of the roster from its name's menu: the slot's own kind first (all the EQs, or all the dynamics), then every other processor by category. Swapped in the same place and switched as before; one undo step | **Built** | Self-test 57 (Opto Leveler into the dynamics slot, Undo puts the Desk Dynamics back); robot (shots) does it through the module |
| The module's knobs on the strip, in pairs: for the Desk EQ each band's gain on the left and its frequency on the right, high at the top, then the filters; for the Desk Dynamics threshold and ratio, release, and the gate's threshold, range and release; for any other processor its first eight continuous parameters. Each band wears a muted pigment after Le Corbusier's Polychromie (vermilion, ultramarine, English green, ochre, umber, grey): faint in the knob's ring, full where it is turned | **Built** | Self-test 57: every knob is one of its processor's parameters; robot: IN pressed and the HF knob turned to +6 dB reach the plug-in |
| Switched in and turned, a module is heard | **Built** | Self-test 57: the HF shelf at +6 dB from 2 kHz raises the noise by 5.63 dB |
| The Desk EQ and Desk Dynamics sound exactly as the Desk does | **Built** | Self-test 57: the same samples as the Desk with the same settings (difference 0) |
| The Tonkori tree and its name on a badge by the master, where a desk carries its maker's | **Built** | Robot (shots) photographs |
| The modules come back with the session, switches and all | **Built** | Self-test 57 saves and opens it again |

## Built: the Tonkori fader, on every strip

| Item | Status | Test |
|---|---|---|
| A console law: 0 dB at three quarters of the travel, +6 dB at the top, -10 at 55 %, -20 at 40 %, -30 at 29 %, -40 at 20 %, -60 at 9 %, -inf at the bottom; finest around unity (0.37 dB per 1 % of travel) and coarse down low (1.82 dB per 1 % at -50 dB). The track headers' volume uses the same law | **Built** | Self-test 57: the points are exact, the law converts both ways and only rises; steps of 0.1 dB, 1 dB below -60, -inf at the bottom |
| A cap a little taller than wide with a dished top and one index line, which carries out of the cap to the scale as a hairline (brighter while held); unity lit across the slot; the scale in the law's own figures with the infinity sign at the bottom | **Built** | Robot (shots) photographs both views |
| What a fader controls is told by its cap: a channel's plain, a bus's ochre, the master's vermilion | **Built** | As above |

## Built: clip envelopes (Live's)

A curve that belongs to a clip and moves any parameter of its track while the clip plays: volume, pan, or any parameter of any insert. Right-click a clip > Clip envelope, then the parameter; the line is drawn on the clip and worked there (click the line for a point, drag it, Option-click to take it away, Shift to move only up and down). It moves, trims, splits and is copied with the clip, because it is the clip's (the engine's clip-owned curves). The clip gain line from build 4 stays what it was: gain in dB inside the clip, before any plug-in.

| Item | Status | Test |
|---|---|---|
| A step on a clip's volume plays as drawn | **Built** | Self-test 58: 0.00 dB before it, -12.00 dB after it |
| Moved with its clip, it plays later with the clip | **Built** | Self-test 58: the step comes 2 s later when the clip does |
| On an insert's parameter (the Limiter's input) it is heard too | **Built** | Self-test 58: 0.00 dB, then -12.00 dB |
| Split in two, each half keeps its part | **Built** | Self-test 58 |
| A point moved, and one Undo puts it back; saved with the session and back when it opens | **Built** | Self-test 58 |
| Drawn on the clip and worked with the pointer | **Built** | Robot (menus): a pan envelope shown on a clip, a press on its line makes a point there and a drag takes it to 75 %; Undo takes it away |

Correction: build 45's notes said "a curve of the clip's own is not built". The clip gain line (build 4) was already one, for gain; what was missing was a curve on any other parameter, which is this.

## Built: plug-ins in a process of their own

Right-click an insert > Run in its own process (for any Audio Unit or VST3; Tonkori's own processors run inside). Settings > Audio > Start new third-party plug-ins in a process of their own does it for every plug-in you insert from then on. The plug-in is then hosted by a helper, a second copy of Tonkori with no window of its own and no Dock icon; its own window is the helper's. If it crashes or hangs, only the helper goes: the session plays on, the insert lets the sound through untouched, the status line says so, and Restart (in its menu or its window) starts a new helper with its last settings.

| Item | Status | Test (self-test 59, the self-test being its own helper) |
|---|---|---|
| The same sound | **Built** | A Compressor in a helper gives the same samples as one inside (difference 0); in a session, rendered, a Limiter in its own process gives the same samples as one inside |
| The cost | **Built** | A 128-sample block goes to the helper and back in 11 to 35 microseconds on the Linux test machine (the block lasts 2667) |
| Parameters both ways, settings both ways | **Built** | Settings read from the helper are the plug-in's own; settings put in reach it and its parameters come back changed, as changes the engine hears; the engine's parameter ids are the ones the plug-in has inside Tonkori, so automation carries over |
| A crash | **Built** | The helper crashes: this process plays on, the sound passes through untouched, the app is told; Restart brings it back with its settings and it compresses again |
| A hang | **Built** | A helper that stops answering is let go after 250 ms (one late block), and the next block passes through in no time |
| Moved in and out with its settings, place and automation | **Built** | Moved into its own process: same place, same settings, its two automation points, same samples; and back: same samples; one Undo puts it back |
| Saved with the session | **Built** | Opened again, the insert is back in its own process |

What the test machine cannot do: open an Audio Unit or VST3 (it has none) and show a plug-in's own window from the helper. Please try one of yours on the Mac Studio: right-click its insert > Run in its own process, and open its window.

## Built: Match EQ

Plug-ins > Tonkori Built-in > EQ > Match EQ. Hear the source, hear the reference (the key input) or load a reference from a file; it fits a long minimum-phase filter (64-bit) to the difference, with amount, smoothing, range and limits.

| Item | Status | Test (self-test 54) |
|---|---|---|
| A known difference (a shelf and a dip) is found | **Built** | Within 0.08 dB |
| At rest it is the input; no latency (minimum phase); amount, range, limits, smoothing as asked; a reference from a file, at 44.1, 96 and 192 kHz; the state; no click when the curve changes; silence not counted | **Built** | 19 checks |

## Built: the mastering Assistant, and more tools for Claude

| Item | Status | Test |
|---|---|---|
| Assistant > Master… (Local mode, no network): measures the mix and proposes a chain for a target (Streaming -14 LUFS, Loud -9, Broadcast EBU R 128 -23, or Tone and peaks only): a Graphic EQ when the tone is far from the average of number-one records (Pestana and others, AES 2013), a Compressor when the peaks need more than a limiter should do, a Limiter with its gain and ceiling. Nothing changes until Apply; then it is measured again and the Limiter trimmed. One Undo takes the whole chain away | **Built** | Self-test 55; robot (assistant): applied, the mix measures -14.0 LUFS, and one Undo takes the chain off |
| Claude's propose_master: the same proposal, for Claude to read and carry out | **Built** | Self-test 47; robot (assistant) |
| New tools: track_clips, midi_notes (read); set_clip (move, length, name, gain, fades, mute), split_clip, add_track (or a bus), set_send, set_loop, transport, add_midi_note, transpose_midi_clip, export_mix (to the Exports folder, never over a file that is there); remove_clip and remove_midi_notes (always asked). Each change is one undo step; in Act each waits for Apply | **Built** | Self-test 47: every tool, its plan's words, its undo and its refusals in words; robot (assistant): a clip cut through Claude and joined by Undo, the mix exported as 24-bit WAV and again as "Robot Mix 2", a name that tried to leave the Exports folder kept in it |
| Pitches are named as the MIDI editor names them (60 is C4) | **Built** | Self-test 47 |

## Built: the Meter Bridge, the MIDI editor and the tool windows in relief

| Item | Status | Test |
|---|---|---|
| Meter Bridge: the instruments are windows let into one plate, dark behind their glass in every scheme, and what they show is drawn in light: the VU cards as the mixer's (needles behind glass), the goniometer's trace, the spectrum's columns of lamps with their peaks held, the bars' scale printed on the plate in the chosen scale's figures, the correlation as one lamp in a slot (vermilion only below -0.1); the tracks stand below it as plates on the floor, each with its colour, its meter and its peak in a window | **Built** | Robot (shots): photographed in Ink and Paper |
| MIDI editor: the toolbar and ruler are bands of the plate; the keys are a keyboard seen from above (the white keys meet at joints, the black keys stand on them and cast a short shadow; folded rows are each a key); the rows are the floor, shaded by the keys and the ruler; notes and drum hits are small flat plates with a lit top edge, the selection their lit edge; the playhead gives light; velocities are small caps on their stems | **Built** | Robot (shots): photographed in Ink and Paper |
| Loudness window: the figures read through windows in the plate. Tables (Markers, Take Log and the rest): a header that is a band of the plate, its columns parted by engraved joints | **Built** | Robot (shots) photographs Loudness, Markers, Power, Assistant and Take Log in both schemes |

## Fixed

| Item | Status | Test |
|---|---|---|
| A Tonkori processor's parameter set from the engine's side (an automation lane on it, or the Assistant's set_plugin_parameter) moved the figure and not the sound, the knob or the saved settings: the processors read a copy that only followed changes announced to them, and the engine announces nothing. Each parameter now keeps its own live value, the knobs follow it, and the saved settings are taken from the parameters | **Fixed** | Self-test 56: every parameter of every processor reads what the host set; heard; saved; an automation lane on the Limiter's input plays as drawn |
| The Transient Shaper's output gain was applied twice (its own "out" had the same id as the common output) | **Fixed** | Self-test 56: +6 dB out is +6.00 dB |
| Closing a session could crash after the Assistant had changed a parameter that had automation: the undo history held the parameter past its plug-in | **Fixed** | Self-test 56, with poisoned memory |
| ProRes on a Mac without a hardware ProRes session (the build Mac): the encoder may now use Apple's software path (allow_sw) instead of failing | **Fixed** | On the build Mac's log: the ProRes line |
| LTC chase timing on the build Mac: after locking, a standing offset inside a frame (left by readings spoiled while the machine stalled) was never corrected. The chase now trims once when the error is steady and large, not when it jitters or slides | **Fixed** | Self-test 35: 25 ms off is corrected once (late error 0.4 ms); 15 ms of jitter moves nothing; a fast clock gets no fine trims. The robot's check takes the median of 19 readings |
| The installer step in the build could pass with a failed check inside it | **Fixed** | The step runs with pipefail |

## Nothing deferred

Everything on build 43's deferred list is built above. Open, as before, and not part of that list: brief 7 (performance, keeping plug-in sandboxing, which this build adds), brief 8 (the gap analysis, a ranked list for your approval), brief 9 ("Download a digital profile", for you to clarify).

Two things to try on the Mac Studio: the arrow keys in a Save dialog's name box (build 45), and one of your Audio Units or VST3s run in its own process.
