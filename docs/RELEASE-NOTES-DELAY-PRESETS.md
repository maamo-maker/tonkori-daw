# What's new: the delay presets

The last three plug-ins of the dynamics-and-delays preset family (docs/PRESETS.md): Delay, Echo and Flanger, each
preset measured as its description says. Branch 1, item 6. The tests were written first (group 116); measuring found
one fault in the Delay, fixed here.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| The Delay's all-pass mode coloured the sound at most times: it read between samples inside its loop, so each pass filtered the top (the All-Pass Diffuser preset, 7.3 ms at 48 kHz, was 8.3 dB off flat at 18 kHz) | **Fixed**: the all-pass reads whole samples inside its loop and is flat at every time. Its time moves in whole samples (at 48 kHz, 0.021 ms steps) | Group 116, written first: the all-pass at 1.3, 7.3 and 11.1 ms within 0.1 dB of flat from 30 Hz to 18 kHz; every all-pass preset |

## Built

| Item | Status | Tested by |
|---|---|---|
| Delay presets, 35 (6 before) | **Built**: alignment by distance (1, 3 and 10 m, the time shown in metres) and by frames at 25 fps; a 1 ms nudge (shown in samples); mono wideners at 12 and 25 ms and a 30 ms double; slaps for snare, guitar and vocal; tempo echoes from a sixteenth to a bar; unlinked stereo echoes; combs on A2, 220 Hz, 330 Hz, A4 and 1 kHz; all-pass diffusers | Group 116: the first echo on each side within 0.05 ms, a pure delay exact to the sample, repeat levels, darkening repeats, comb pitch within 1.5 %, all-passes flat |
| Echo presets, 33 (6 before) | **Built**: vocal echoes and throws, slaps, tempo echoes (dotted, triplet, sixteenth, bar), clean repeats, tape echoes, telephone and radio bands, ping-pong, drums, bass, synths, an ambient wash | Group 116: first echo time, repeat levels at 1 kHz by what each description says (one or two, a few, long), slaps 18 dB or more under, ping-pong left then right, repeats that lose top |
| Flanger presets, 24 (4 before) | **Built**: jets and sweeps, positive and negative feedback, synced cycles (bar, half, quarter), stereo and mono sweeps, triangle, through-zero (slow, fast, with feedback), a chorus-like setting, a fast warble | Group 116: a 3 kHz tone's level repeats at the sweep's period within 4 % and swings by what the description says |
| One source for the three files | **Built**: `scripts/presets/delays.py` writes the presets and `tests/presets/delay-intents.json`; the sources are in `docs/presets/RESEARCH-dynamics.md`, section 4. Presets that were already there keep their names, former names, categories and descriptions | Group 115: format and names; group 116: no near-duplicates |

## Deferred

| Item | Why |
|---|---|
| The second repeat of the one-bar echoes | It falls at 4 s, past the 3.2 s each preset is measured for; their first echo is measured |
| Repeat levels of the tape echoes | Tape's saturation acts on an impulse far harder than on music, so an impulse's repeats say little; tape presets are measured by their time (within their wow) and by their darkening repeats |

## Licences

No new dependency and no engine patch. The sources the presets are built on are named in each preset's basis and in
the research note; no text, setting or name is taken from any product. The project's licensing and non-commercial
status are unchanged.
