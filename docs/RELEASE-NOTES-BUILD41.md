# What's new in build 41

Three of build 40's deferred items: Remove Silence, the first part of the mixing and mastering suite, and AI in the DAW. Each item says **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real commands and dialogs on the build Mac.

Notes for build 40 are in `docs/RELEASE-NOTES-BUILD40.md`.

## Fixed

| Item | Status | Test |
|---|---|---|
| After an autosave (or a save), Undo seemed to do nothing: a save asks every plug-in for its settings, and the engine wrote that snapshot as the newest undo step, so Undo undid the snapshot instead of your last edit | **Fixed** (engine patch 0010): snapshots are written outside the undo history | Self-test 47 fails without the patch and passes with it; found by the menus robot, where the Assistant's fader change didn't undo once in two runs |

## Built: Remove Silence (brief 4.4)

**Clip > Remove Silence…** cuts the selected audio clips at their silences and keeps the sound. The audio files are not changed: a clip becomes several clips on the same file, each with a short fade at its cut edges, and one Undo brings it back.

| Item | Status | Test |
|---|---|---|
| Threshold, minimum silence, padding kept before and after each sound, fade at each cut | **Built** | Self-test 48: on a file with sound at known times, the pieces land within 7 ms of where they should, with their file offsets and 8 ms fades; a 200 ms gap stays or goes with the minimum |
| Presets: Vocals, Dialogue, Podcast, Instruments, Sound effects; "As last time" | **Built** | Self-test 48 |
| Close the gaps (slides the kept pieces together from the clip's start; clips after it on the track do not move) | **Built** | Self-test 48 |
| One undo step for any number of clips; Cancel while it searches changes nothing | **Built** | Self-test 48; robot: a clip of sixteen drum hits becomes sixteen clips, one Undo restores it |
| Stretched, looped and reversed clips | Left alone, and the status line says so | Self-test 48 |

## Built: the suite, first part (64-bit float throughout)

Under Plug-ins > Tonkori Built-in > Mastering. The three stand on one band split: four bands, Linkwitz-Riley at 24 dB per octave, arranged so the bands sum back flat (measured: within 0.0007 dB).

| Processor | What it is | Test (self-test 46) |
|---|---|---|
| **Multiband Dynamics** | Threshold, ratio and gain per band; attack and release scaled to what each band carries; each detector holds a peak for half a cycle of its band's lowest note; parallel mix that stays in phase | A 50 Hz tone 20 dB over the low band's threshold at 4:1 comes down 14.9 dB while a 5 kHz tone beside it moves 0.00 dB |
| **Imager** | Width per band, 0 to 200 %. The middle (left plus right) is never touched, so the mono sum cannot change. Each band shows its correlation | Width 0 gives identical left and right; the middle is the same at 0 and at 200 %; 200 % doubles the sides (6.01 dB) |
| **Exciter** | Harmonics per band: Warm (even only), Tape (odd only) or Tube (both). Made at four times the sample rate | Harmonic levels by character; a hard-driven 9 kHz tone leaves 21 kHz at -71 dB and 3 kHz at -76 dB, where folded harmonics would land |

## Built: AI in the DAW

**Window > Assistant.** It starts Off and stays Off until you choose otherwise.

| Mode | What it means |
|---|---|
| **Off** | No AI code runs and nothing touches the network or the keychain. The DAW as it is without it |
| **Local** | Only what runs on this Mac. Today that is **Measure the mix**: loudness, true and sample peak, crest, left-right correlation and ten octaves of the loop or the whole session. Claude is never contacted |
| **Advise** | Claude reads the session and answers or proposes. It is handed only the tools that read, and a change is refused even if it asks for one |
| **Act** | Claude can also change the session through the tools below. Each change shows as a plan and waits for Apply (a checkbox waives that for ordinary changes); a removal always asks; every change is one undo step |

The mode is read before every request and before every tool runs: turning it down in the middle of an exchange stops it there (self-test 47).

**What Claude can do in this build.** Read: the session overview (tracks, faders, pans, mutes, inserts, markers, loop, tempo), an insert's parameters, the mix's measurements. Change: a track's name, fader, pan, mute and solo; insert one of Tonkori's processors; set an insert's parameter; bypass an insert; add a marker. Remove: an insert.

**What leaves the Mac in Advise and Act:** your words and the tools' results (names, settings, numbers). Audio never does. **What was sent** in the Assistant window shows every request and answer word for word.

**The key.** Set key… takes an Anthropic API key and keeps it in the macOS keychain. It is sent only as the request's Authorization header and is in no file, log or request body (self-test 47). API use is billed by Anthropic to that key, separately from a Claude subscription.

| Item | Status | Test |
|---|---|---|
| The four modes; nothing sent in Off or Local | **Built** | Self-test 47: zero requests; robot |
| The exchange with Claude (Anthropic's Messages API as documented on 9 December 2026) | **Built** | Self-test 47 against a scripted Claude: request, tool exchange, errors, step limit |
| Plan, Apply, Don't; removals always ask | **Built** | Self-test 47; robot: a proposed fader move waits, Apply moves it, one Undo puts it back, Don't leaves it |
| The session's tools, each undoable (fader, pan, mute, parameter and bypass go through the undo history, which the mixer's own controls do not) | **Built** | Self-test 47 on a session |
| Measure the mix | **Built** | Self-test 47: a file of known tones reads -23.0 and -29.1 dBFS in its octaves, correlation 0.60 |
| A live exchange with Claude | **Not tested**: the build machine has no key and no route to Anthropic. The first real request will be yours; if the service answers with an error the window shows it in words, and What was sent holds the request | — |
| The keychain | **Not tested** on the build machine (it would have to touch a keychain there). Because each build is signed ad hoc, macOS may ask once per new build whether Tonkori DAW may read the key | — |

## Deferred

| Item | Why | When |
|---|---|---|
| The suite's other processors: match EQ, transient shaper, de-esser, dynamic EQ | Not started | Next builds |
| A mastering Assistant that proposes a whole chain from the measurements (in Local mode, without Claude) | The measurements are in; the rules are not | Next builds |
| More tools for Claude: clips and edits, sends and routing, MIDI, exports | The first nine are the ones that are safe to hand over first | Next builds |
| On-device models (stem separation, speech to text, noise removal) | Each needs an open model as an optional download | After the suite |
| 3.1 and 3.2 audio and video formats | Export is still WAV only; ProRes 4444 XQ and 12-bit are missing | Next |
| Meter Bridge, MIDI editor and tool windows in relief | Not started | After formats |
| Plug-ins in a separate process | The largest stability item left; needs scoping first | Not scheduled |
| LTC chase timing on the build Mac | Passed in both robot runs on build 40; still not understood, so still open | Open |
