# Research: mastering, delivery, meters, generators (Build 57, main line)

Sources for the main line's factory presets: Master Shaper, Multiband Dynamics, Exciter, Bus Strip, Redither,
Loudness Check and the other meters, Tone and Generator. Every number a preset carries as a target comes from one of
the documents below; everything else is Tonkori's own and says so in its `basis`.

## How the commercial "engineer" presets work, and why Tonkori's do not copy them

Commercial suites ship presets made with named mastering and mixing engineers. These are licensed partnerships: the
engineer's name is part of the product. Their naming is goal-led ("clarity", "quick limiting", "smooth bass", "upper
harmonics"), organised as whole-chain presets plus per-module presets, factory and your own, stored as files.

Tonkori takes the structure, not the names: goal-led names, chains and modules, factory and yours, with the
technique and its source in `basis`. No person, brand, platform or model number appears in a name (group 115 refuses
the ones it knows).

## Delivery targets

| Target | Integrated | True peak | Source |
|---|---|---|---|
| European broadcast | -23 LUFS (within 0.5 LU; 1 LU live) | -1 dBTP | EBU R 128 (2023, v5) |
| Short-form content (adverts, promos) | -23 LUFS, short-term max -18 LUFS | -1 dBTP | EBU R 128 s1 (2020, v3) |
| US broadcast | -24 LKFS (within 2 dB) | -2 dBTP | ATSC A/85 (revised July 2026) |
| International programme exchange | -24 LKFS | - | ITU-R BS.1864 |
| Japan broadcast | -24 LKFS | -1 dBTP | ARIB TR-B32 |
| Australia broadcast | -24 LKFS | -2 dBTP | OP-59 |
| Streaming and network playback | -16 to -20 LUFS | -1 dBTP | AES TD1004 (2015) |
| Streaming speech | -18 LUFS | -1 dBTP | AES TD1008 |
| Data-reduced delivery | as above, ceiling lower for low bit rates | -2 to -3 dBTP | EBU R 128 (note on Tech 3344) |

Measurement is ITU-R BS.1770 (revision 5, 2023) throughout; LUFS and LKFS are the same unit. The momentary (400 ms)
and short-term (3 s) windows and the LU display are EBU Tech 3341. The streaming services' own normalisation targets
(-14 and -16 LUFS for music, -27 LKFS dialogue-gated for drama) are in the Loudness Check's list by their figures; the
preset names give the figure, never the service.

## Alignment

- 0 VU at -18 dBFS: EBU R 68. 0 VU at -20 dBFS: SMPTE RP155.
- 997 Hz test tone: AES17, chosen so the tone does not share a period with common sample rates.
- EBU stereo ident (left channel interrupted): EBU Tech 3304.
- Pink noise for room and speaker level: SMPTE RP200 and ISO 2969 practice.
- Linear timecode: SMPTE ST 12-1.

## Techniques the mastering presets rest on

- Mid-side mastering: side gain down to centre and solidify, up to widen; always checked in mono.
- Mono low end for vinyl cutting and club systems.
- Parallel compression: a heavily compressed copy blended under the dry signal.
- Psychoacoustic bass: harmonics of a low fundamental let small speakers imply the note (missing fundamental).
- Noise-shaped dither when reducing word length, flat TPDF where the noise must stay white; never truncation for a
  final master.

## What group 119 measures

- Bus Strip: every preset driven 12 dB over stays under its ceiling, as true peak where the preset says true peak
  (within 0.1 dB), and a ceiling in the name is the one set.
- Loudness Check: the figures in a delivery preset's name are those of the standard it selects, or its custom target.
- Tone and Generator: a named level and frequency are the ones set, and a sine plays them (within 0.2 dB and 1 %); an
  LTC preset runs at the frame rate and start hour it names.
- Redither: the output sits on the grid of the word length named.
- Master Shaper: "Mono Check" leaves no sides.
- The family's floors (docs/PRESETS.md) are met.
