# What's new in build 47

Build 46 did not reach a release: it was built on the Mac, one check of the engine self-test failed there, and the build stops at a failed check (the first item under Fixed, below). Everything made for build 46 is in this build, and plug-ins in a process of their own have been gone through again since, with the Mac in mind. So, as build 46's notes said: everything that was left on build 43's deferred list is in this build: the Classic Console with its long strips, EQ and dynamics modules and new faders; clip envelopes; plug-ins in a process of their own; Match EQ; the mastering Assistant and more tools for Claude; the Meter Bridge, the MIDI editor and the tool windows in relief; the LTC chase timing. On the way, the Assistant's work found a bug that had been there since the processors were made: an automation lane on a Tonkori processor's parameter moved the figure and not the sound. That is fixed, below. Each item says **Fixed** or **Built**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and a simulated mouse on the build Mac.

Notes for build 45 are in `docs/RELEASE-NOTES-BUILD45.md`.

## Built: the Classic Console (brief 5.1 to 5.3)

Window > Classic Console turns the mixer into long strips. The design study behind the faders is in `docs/FADER-STUDY.md`, with its sources.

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

Right-click an insert > Run in its own process (for any Audio Unit or VST3; Tonkori's own processors run inside). Settings > Audio > Start new third-party plug-ins in a process of their own does it for every plug-in you insert from then on. The plug-in is then hosted by a helper, a second copy of Tonkori with no window of its own and no Dock icon. If it crashes or hangs, only the helper goes: the session plays on, the insert lets the sound through untouched, the status line says so, and Restart (in its menu or its window) starts a new helper with what the plug-in had.

Its window is the helper's. Open it as any insert's (click its slot): Tonkori shows a small window of its own that says the plug-in runs in a helper (and offers Restart if it has stopped), and the plug-in's window comes up from the helper. The two go together: close either and both close; click the slot again and both come back. The plug-in's window floats over Tonkori while Tonkori or the plug-in's window is in front, as the windows of plug-ins inside Tonkori do. The keys the plug-in does not use go to Tonkori: Space plays and stops, Command-S saves, Command-Z undoes. Command-Q with that window in front asks Tonkori to quit, not the helper; Command-W closes the window.

What the helpers do (each start, load and stop, and what went wrong) is written to `plug-in helpers.txt` in `~/Library/Logs/Tonkori DAW`, beside the crash reports. If a plug-in does not start in its own process, that file says why.

| Item | Status | Test (self-test 59, the self-test being its own helper, unless it says robot) |
|---|---|---|
| The same sound | **Built** | A Compressor in a helper gives the same samples as one inside (difference 0); in a session, rendered, a Limiter in its own process gives the same samples as one inside |
| The cost | **Built** | A 128-sample block goes to the helper and back in 11 to 35 microseconds on the Linux test machine (the block lasts 2667); the build Mac's figure is in selftest.txt on the release |
| Parameters both ways, settings both ways | **Built** | Settings read from the helper are the plug-in's own; settings put in reach it and its parameters come back changed, as changes the engine hears; the engine's parameter ids are the ones the plug-in has inside Tonkori, so automation carries over |
| What the plug-in changes by itself (its own window, a preset it loads) | **Built** | The engine hears the parameter at once (20 to 40 ms); two seconds after the last such change the helper sends its settings unasked, so a crash later loses nothing that was set before it (measured: 2.0 s) |
| A crash | **Built** | The helper ends at once (its own handler: there is no system crash report to wait for, and no "Tonkori DAW quit unexpectedly" for a process you never started); this process plays on, the sound passes through untouched, the app is told, and the insert says what it was ("it crashed (bad memory access)"). Restart starts a new helper with the settings it last gave and the parameters set since (threshold -20 dB from its own window, ratio 8 from the host), and it compresses again |
| A hang | **Built** | A helper that stops answering is given up after 250 ms (one late block), and the next block passes through in no time. The test's helper also holds its own message thread, as a plug-in stuck in a loop would, so nothing it does by itself would end it: its process is ended and collected all the same |
| Let go in good order (the insert removed, the session closed) | **Built** | The helper leaves by itself in 61 ms; one that had not left after 3 s would be ended |
| Tonkori gone without a word (a crash, a force-quit) | **Built** | A helper looks for its host's process twice a second and leaves when it is gone, whatever its plug-in is doing: with its plug-in hung and its message thread held, 5.1 s after its host. The folder the two shared (the audio block, about 2 MB) stays behind, as nothing could put it away; Tonkori removes such folders at a later start once they are a day old |
| Rendering | **Built** | While the host renders there is no clock to keep: a block that takes 400 ms is waited for (a minute is allowed), and the plug-in is told the host is rendering, as it is inside Tonkori. Playing, the same block is given up after 250 ms |
| Settings that are slow to read | **Built** | Settings that take 400 ms to read are read while 185 blocks go through, the slowest in half a millisecond: the audio does not wait for them |
| A plug-in with many channels | **Built** | One with 98 output channels (the block shared between the two processes carries 64) is given every channel it has; its main output comes back as it made it |
| The audio thread | **Built** | Realtime where the system grants it (it says so; it did on the test machine), else the highest ordinary priority; denormals flushed as on the engine's own audio thread; no App Nap for a helper |
| Moved in and out with its settings, place and automation | **Built** | Moved into its own process: same place, same settings, its two automation points, same samples; and back: same samples; one Undo puts it back |
| Saved with the session | **Built** | Opened again, the insert is back in its own process |
| The app as its own helper (the self-test is its own; this is the app's turn) | **Built** | Robot (own process), 19 steps, all passing on the Linux test machine: a Limiter inserted in a helper that is the app started a second time; the mix exported through it is 12 LU quieter with its input 12 dB down; 283 blocks in a second and a half while playing; its editor opened from its slot, its window shows (760 x 312, floating); Space pressed in that window stops and starts Tonkori; closed from the slot, opened again, closed with its own close button (Tonkori's side closes too); a crash and a hang while playing, Tonkori playing on; Restart; Run inside Tonkori and back; saved, closed (every helper leaves), opened again in a helper; removed |
| On a Mac: an Audio Unit, as a plug-in from anyone else would be | **Built** | Self-test 59 on the build Mac hosts Apple's AULowpass in a helper: a tone passes it open, is removed with its cutoff turned down from this process, and its settings put back bring the parameter and the sound back. A build is released only if this passes. The robot (own process) on the build Mac also inserts AULowpass through the app and opens its window from its slot (two more steps there, 21 in all); that is reported in robot.txt on the release, with the last lines of `plug-in helpers.txt` |

What the tests cannot do: open a plug-in from another maker, with its own drawn window, on your Mac. Please try one of yours on the Mac Studio: right-click its insert > Run in its own process, open its window, press Space in it. If it does not start, `plug-in helpers.txt` says why; send me its last lines.

One thing to know: a plug-in's side-chain input is not fed in a process of its own. Tonkori does not route a key input to third-party plug-ins inside its own process either (only to its own processors, which stay inside), so nothing is lost by moving one out.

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
| Build 46 on the Mac: "Own process: a Compressor starts in a helper: the helper did not answer", after 20 s. In that test the helper is the test program started a second time. It connected and left at once: the call that runs its message loop returns immediately on macOS in a program that is not an application (there is no application object for it to run), and blocks on Linux, where the test had passed. The app's own helper is an application and was not affected, but that run never reached it. The test program now runs its loop in a way that works in both | **Fixed** | Self-test 59 on the build Mac (a build is released only if it passes); a check that fails there now prints what the host and its helpers wrote, line by line, so a failure on the Mac can be read from the build's log |
| A long message between Tonkori and a helper (a plug-in's settings, its list of parameters) could be broken for good by JUCE's once-a-second keep-alive message landing inside it: the pipe is written by two threads with no lock between them, and only a write of up to 512 bytes is whole on macOS. Found by reading JUCE's pipe code, not seen. A long message now goes through a file beside the shared audio block, and only its name through the pipe | **Fixed** | Self-test 59: a 96 kB message arrives whole, 55 bytes of it through the pipe (384 at most), and the file is removed |
| A helper's audio thread waited while its plug-in's settings were read or set. A plug-in with a great deal to write would have missed its block and been taken for hung | **Fixed** | Self-test 59: settings that take 400 ms to read, 185 blocks meanwhile, the slowest in 0.5 ms |
| A helper that was let go kept its realtime audio thread spinning on the closed wake-up pipe until it had quit, which took it two to three seconds on the test machine | **Fixed** | Self-test 59: a helper let go leaves in 61 ms |
| A helper whose plug-in hung was asked to leave, and could not: it stayed. Hung helpers are now ended, and every helper's end is collected | **Fixed** | Self-test 59 (the hung helper's process is gone); robot (own process) |
| A plug-in with more than 32 channels across its buses (an instrument with many outputs) would have been given fewer channels than it has | **Fixed** | Self-test 59: 98 output channels |
| After a crash, Restart brought a plug-in back with the settings of the last save, not with what had been set since | **Fixed** | Self-test 59: the settings it last gave, and the parameter set after them; robot (own process): input still 12 dB down after Restart |
| The mixer, while hidden, kept an insert that had been removed from its track: the plug-in stayed loaded (in a process of its own, its helper stayed) until the mixer was shown again | **Fixed** | Robot (own process), last step: the Limiter removed, its helper leaves with the session's next change. (Without the fix the insert was still held after 11 s.) |
| A Tonkori processor's parameter set from the engine's side (an automation lane on it, or the Assistant's set_plugin_parameter) moved the figure and not the sound, the knob or the saved settings: the processors read a copy that only followed changes announced to them, and the engine announces nothing. Each parameter now keeps its own live value, the knobs follow it, and the saved settings are taken from the parameters | **Fixed** | Self-test 56: every parameter of every processor reads what the host set; heard; saved; an automation lane on the Limiter's input plays as drawn |
| The Transient Shaper's output gain was applied twice (its own "out" had the same id as the common output) | **Fixed** | Self-test 56: +6 dB out is +6.00 dB |
| Closing a session could crash after the Assistant had changed a parameter that had automation: the undo history held the parameter past its plug-in | **Fixed** | Self-test 56, with poisoned memory |
| ProRes on a Mac without a hardware ProRes session (the build Mac): the encoder may now use Apple's software path (allow_sw) instead of failing | **Fixed** | On the build Mac's log: the ProRes line |
| LTC chase timing on the build Mac: after locking, a standing offset inside a frame (left by readings spoiled while the machine stalled) was never corrected. The chase now trims once when the error is steady and large, not when it jitters or slides | **Fixed** | Self-test 35: 25 ms off is corrected once (late error 0.4 ms); 15 ms of jitter moves nothing; a fast clock gets no fine trims. The robot's check takes the median of 19 readings |
| The installer step in the build could pass with a failed check inside it | **Fixed** | The step runs with pipefail |

## Nothing deferred

Everything on build 43's deferred list is built above. Open, as before, and not part of that list: brief 7 (performance, keeping plug-in sandboxing, which this build adds), brief 8 (the gap analysis, a ranked list for your approval), brief 9 ("Download a digital profile", for you to clarify).

Two things to try on the Mac Studio: the arrow keys in a Save dialog's name box (build 45), and one of your Audio Units or VST3s run in its own process, with its window open.
