# What's new in build 40

Three things: the interface has relief, there are eight new processors that run in 64-bit float from input to output, and a crash at quit is fixed. Each item says **Fixed**, **Built** or **Deferred**, and how it is tested. "Self-test" is the engine test run on every build; "robot" means the app is driven with real mouse events, commands and dialogs on the build Mac.

Notes for builds 36 to 39 are in `docs/RELEASE-NOTES-BUILD39.md`.

## Fixed

| Item | Status | Test |
|---|---|---|
| Quitting could crash: the menu bar reached for the command manager after it was gone (in build 39 too) | **Fixed**: the menu bar lets go first | Quit with freed memory poisoned, three runs; robots |
| The limiters' look-ahead counted samples in a 32-bit signed number, which overflows after 12 hours at 48 kHz (93 minutes at 384 kHz); past that their gain could be wrong | **Fixed**: the counter may wrap | Self-test 45, across the wrap |

## Built: the look

Four rules, from the architects named in the brief: one light, from above (Le Corbusier); three heights only, floor, plate and control, with shadow joints between them (Zumthor); what is on gives light (Ito); nothing that doesn't carry information (Maeda).

| Item | Status | Test |
|---|---|---|
| Relief | **Built**: Settings > Appearance > Relief (Flat, Soft, Full; Full to begin with). Buttons stand, press in and light; faders ride in slots with caps you can read from the side; knobs have a body and a mark; fields and read-outs are wells | Robot screenshots in every scheme, and flat |
| Mixer | **Built**: strips are plates divided by shadow joints; a scribble strip in the track's color; a printed fader scale; lamp meters; a VU needle on the master, zeroed on the session's reference level; inserts are modules with a pilot lamp and each plug-in's CPU; a short mixer keeps its faders and folds the inserts into "n more…" | Robot screenshots, docked and full |
| Arrange | **Built**: track headers as plates, the ruler and toolbar cast a shadow onto the timeline, clips sit on it with a lit upper edge | Robot screenshots |
| Meter Bridge, MIDI editor and the other tool windows | **Deferred** to the next build: they use the new controls but have not been composed yet | — |

## Built: eight processors, 64-bit

All eight are in the Plug-ins menu under **Tonkori Built-in**. They render in 64-bit float; a 32-bit host block is widened at their edges and gives the same result to 32-bit accuracy (self-test 45, all eight). Each reports its latency, measured with an impulse (self-test 45). 49 presets.

| Processor | What it is | Test (self-test 45) |
|---|---|---|
| **Compressor** (brief 4.1) | Transparent: threshold, ratio, knee, attack, release (or automatic), RMS or peak, key input with high-pass and listen, look-ahead to 20 ms, automatic make-up, parallel mix, stereo link, a curve with the level on it | Curve and knee to 0.02 dB; release 199 ms for 200; automatic 202 ms after a peak, 937 ms after sustained level; look-ahead overshoot 0.1 dB against 12 dB without; key ducks 22.7 dB |
| **Limiter** (4.2) | True peak with look-ahead; loudness of what leaves it (integrated, short-term, momentary, range, true peak) | Ceiling -1 dBTP held on seven kinds of material that peak between samples, read at 16 points per sample: worst -1.06; its own read-out agrees; under the ceiling the signal passes untouched; -19.99 LUFS for a -20 dBFS stereo sine |
| **Echo** (4.3) | Free time or tempo (1/32 to a bar, dotted and triplet), ping-pong, low and high cut in the repeats, digital or tape (wow, flutter, saturation; the time glides as tape speed would) | 100 ms is 4,800 samples to the sample; ping-pong alternates; 120 bpm quarter is 500 ms; tape at 95 % feedback stays bounded |
| **Bridge Compressor** (4.5) | Diode-bridge compressor and limiter after late-1960s console designs: five stepped ratios, 5 ms attack, recovery of 400 ms, 800 ms, 1.5 s or automatic, a limiter after it, a tone that thickens as it works | Ratios 1.50, 2.00, 3.00, 4.00, 6.00; recoveries within 1.3 %; second harmonic 0.031 % and 0.18 % against the published 0.03 % and 0.2 % |
| **Valve Limiter** (4.5) | Variable-mu after 1950s designs: six time constants, two following the program; no ratio (the curve steepens with level); stereo, dual or mid-side | Positions 1 to 4 release in 0.30, 0.80, 2.00, 5.00 s; attacks 0.19 and 0.79 ms; position 6: 0.30 s after a peak, half the reduction still there 15.8 s after 25 s of program |
| **Opto Leveler** (4.5) | Light-cell leveling amplifier after early-1960s designs: peak reduction and gain; a release that remembers how hard it has worked | Half released in 71 ms (published: about 60); the rest in 0.5 s after a phrase, 3 s after 30 s of level (published: 0.5 to 5 s); 2.9:1 |
| **Passive EQ** (4.5) | After 1950s program equalizers: low boost and cut that overlap without cancelling, a high peak with bandwidth, a high cut; the curve drawn | Ranges 13.5, 17.5, 18.0 and 15.9 dB against the published 13.5, 17.5, 18 and 16; boost and cut together lift the bottom and dip above it; the drawn curve matches the audio to 0.01 dB |
| **Desk** (4.5) | A console channel after late-1970s desks: filters, four-band equalizer, compressor, gate or expander, in either order | Slopes 18 and 12 dB per octave; attack 27.8 ms for 20 dB (published 30), 2.8 ms fast (3); gate shuts by its range; as inserted it changes nothing |

**How the vintage set was made.** `docs/RESEARCH-VINTAGE.md` lists every source read, the figure taken from it, the figure the model measures, and the numbers that are this design's own because nothing was published. No circuit, code, panel or product name is copied; none of those names appears in the app.

**Limits worth knowing.**
- Limiter: the ceiling is kept back 0.1 dB, and the detector adds 48 samples to the look-ahead. Against a far longer estimator than any meter uses (512 samples, 32 points per sample), material with strong energy in the top 5 % of the band (clipped white noise, a tone at 0.49 of the sample rate) reads up to 0.4 dB over; no converter reconstructs that band the ideal way. Tones up to 0.46 of the sample rate, squares and full-scale alternating samples hold.
- Bridge, Valve, Opto, Desk: the originals' attack and recovery figures are used as time constants (63 % in the quoted time); the makers did not say which convention they used.
- Passive EQ and Desk: the originals' equalizer curves were not traced; the ranges are theirs, the corner placement is this design's.

## Deferred

| Item | Why | When |
|---|---|---|
| 4.4 Silence Remover | It belongs on clips, not in an insert: a command that cuts a clip at its silences, non-destructive, one undo step. Not started | Next build |
| Mixing and mastering suite with an Assistant (asked for on 9 December) | Multiband dynamics, imager, exciter, match EQ, transient shaper, de-esser, dynamic EQ, and an Assistant that measures the mix and proposes a chain. Design only so far | Next build, mastering first |
| 3.1 and 3.2 audio and video formats | Export is still WAV only; ProRes 4444 XQ and 12-bit are missing. Each format needs its encoder in the build and a round-trip test | After the suite |
| Meter Bridge, MIDI editor, tool windows in relief | See above | Next build |
| Plug-ins in a separate process | Still the largest stability item left; no change | Not scheduled |
| LTC chase timing on the build Mac | One timing check has read 22.5 ms and 37.7 ms off in two robot runs there and passes everywhere else; not understood yet | Open |
