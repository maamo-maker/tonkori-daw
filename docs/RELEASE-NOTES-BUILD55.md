# What's new in build 55

Build 55 is the last of Tonkori Immersive's three builds: phases 7 to 9 of the Tonkori Immersive build prompt, interchange through ADM, loudness on any layout, and ambisonics, plus the immersive stems. Tonkori Immersive is Tonkori's own bed and object system on open standards; it is not Dolby Atmos and does not read or write Dolby's proprietary formats. Lane C built phase 7 (ADM), lane D phase 8 (loudness) and the stems, lane B phase 9 (ambisonics); the main line rendered EAR's own ADM test file through phase 3's direct-speakers path and brought ambisonics into the session (the ambisonic bed, B-format import and export). Every item's tests were written before its code.

Notes for build 54 are in `docs/RELEASE-NOTES-BUILD54.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| An ADM DirectSpeakers channel at a position the output layout lacks, or with bounds, was left out of Tonkori's ADM render (EAR's own test file has U−030, M+045 bounded to 30°–50°, and an LFE) | **Fixed** (main line): ADM beds go through BS.2127's direct-speakers path, which now honours a channel's bounds as EAR does (the speaker inside them, the closest if several): M+045 plays on M+030, U−030 through the point-source panner, LFE1 to LFE1. Bounds are read from the file and kept with the scene | Self-test 76: EAR's test file to 7.1.4 within −108.6 dB RMS of EAR's render (it was −4.0 dB before the fix; the bound is −80). Self-test 72's 644 direct-speakers channels against EAR are unchanged |

## Built

| Item | Status | Tested by |
|---|---|---|
| Phase 7: ADM BW64 import and export (lane C) | **Built**: File > Export > Export ADM BW64... writes the scene's beds and objects as ADM (ITU-R BS.2076) in BW64 (BS.2088) at 48 kHz, 24-bit: each track's own audio as its clips place it, with position, gain, extent, divergence, zone exclusion, channel lock, screen reference and movement. File > Import > Import ADM BW64... reads BW64, RF64 or RIFF and puts each bed and object on a track of its own, in the scene, from the insertion point; one Undo removes it. Matrix, binaural and HOA items are named and left out. Tonkori's own ADM code; libadm and libbw64 are not used | Self-test 76 (17 checks): 8 bed channels and 16 moving objects round trip with positions equal at ten times (worst 1e-12, bound 1e-4); EAR's reading of Tonkori's file agrees (times exact, metadata within 1e-9); Tonkori's render against EAR's: the file Tonkori writes −118.8 dB, a file EAR wrote −115.4 dB, EAR's own test file −108.6 dB (bound −80 dB) |
| Phase 8: loudness on any layout (lane D) | **Built**: BS.1770's weights from each channel's position: 1.41 (+1.5 dB) for azimuth 60° to 120° either side below 30° elevation, 1.0 everywhere else, LFE left out. **Height channels (elevation 30° or more) weigh 1.0, 0 dB**, as the front does. The loudness core measures up to 24 channels (22.2); Loudness Check has a Layout choice (Auto, the eight presets, Unweighted) | Self-test 77 (15 checks): EBU Tech 3341 case 1 reads −23.00 LUFS on 2.0; 5.1's weights equal BS.1770's; a surround reads 1.49 dB above the front; 22.2's 24 channels are measured |
| Phase 9: ambisonics (lane B) | **Built**: ambiX encoding (ACN, SN3D) to third order; BS.2127's HOA decoder (AllRAD on EAR's 5,200-point design) for any layout from SN3D, N3D or FuMa; ambiX and FuMa .amb files read and written | Self-test 78 (8 checks): harmonics within 1e-12 of EAR's at 400 directions; 54 decoders within 1e-4 of EAR's; a third-order plane wave from each of 12 directions decoded to 7.1.4 is loudest at the nearest speaker within 20°; ambiX files of orders 1 to 3 round-trip sample for sample with ACN and SN3D |
| Ambisonics in the session (main line) | **Built**: Track > Tonkori Immersive > Make Ambisonic Bed makes a track of 4, 9 or 16 channels an ambisonic bed of order 1, 2 or 3, decoded by phase 9's decoder to the output layout on the speaker bus, and to a new layout when it changes. File > Import > Import B-format (ambiX or FuMa)... copies the file into the session's audio as ambiX and puts it on a new ambisonic bed track (one Undo). File > Export > Export B-format... writes the scene (the speaker bus rendered to 22.2 and each speaker encoded from its direction, orders 1 to 3, the monitor and LFE left out) or the selected ambisonic track's own audio, as ambiX .wav or FuMa .amb | Self-test 81 (13 checks): third-order noise through the session equals phase 9's decoder within 1e-6 on 7.1.4 and, after the layout changes, on 5.1.4; a plane wave from −100° is loudest at M−090; a FuMa .amb imports as an ambiX clip within 1e-6, one Undo removes it, a 6-channel file is refused with its reason; a track exported as ambiX is bit for bit, as FuMa within 1e-6; the scene (a bed sounding on M−090) exported to third order decodes loudest at M−090, with the output layout, the monitor and the undo history as they were. Robot: Make Ambisonic Bed on 9 channels, import a .amb, export the scene and the track, both read back |
| Immersive stems (lane D) | **Built**: File > Export > Tonkori Immersive Stems...: the speaker bus rendered to each layout you tick (5.0.2, 5.1.2, 5.0.4, 5.1.4, 7.0.2, 7.1.2, 7.0.4, 7.1.4, 9.0.4, 9.1.4, 9.0.6, 9.1.6), one multichannel Broadcast Wave per layout, 24-bit or 32-bit float, each speaker named in iXML (L, R, C, LFE, Ltf…) and its BS.2051 label in the bext description; RF64 past 4 GB. The monitor is left out | Self-test 80 (8 checks): every layout's file read back with each speaker named at its index; 7.1.4 stem bit for bit the bus; 5.1.4 stem EAR's direct-speakers mix within 1.5e-8 |

## Changed behaviour

| Item | What to know |
|---|---|
| 8-channel loudness | An 8-channel input is now weighed as 7.1 (LFE left out, the sides +1.5 dB); before, all eight counted 1.0. Inputs of 10 to 24 channels were cut to their first 8; now they are measured whole. A multichannel recording that is not a speaker layout (third-order ambisonics, a 16-track bounce) should be measured with Loudness Check's Layout set to Unweighted. Stereo and 5.1 are unchanged |

## Deferred

| Item | Status |
|---|---|
| ADM movement as automation lanes | **Deferred**: phase 4's position lanes are in Build 54; turning an imported object's ADM blocks into them (and back on export) is the next step. Until then the blocks are kept with the scene, so an imported file exports again unchanged |
| HOA and matrix items in ADM files | **Deferred**: named and left out on import |
| Scene to B-format straight from the objects' positions | **Deferred**: the export goes through 22.2's 22 speakers, which is exact for the beds' and objects' rendered directions but not a direct encoding of each object |
| Near-field compensation, maxRE weighting, mixed-order FuMa, orders above 3, RF64 for .amb files over 4 GB | **Deferred** (EAR's defaults leave NFC and maxRE off) |
| Loudness of an ambisonic signal | **Deferred**: BS.1770 has no weights for one; measure the decoded speaker feed |
| The main build prompt (a PDF) marked as covered for Builds 53 to 55 | **Done in `docs/prompts/README.md`**: the PDF itself is not edited |

## Try it

1. File > Import > Import B-format (ambiX or FuMa)..., choose a first or third-order recording: it arrives on a new track, decoded to your speakers.
2. Track > Tonkori Immersive > Tonkori Immersive Monitor, change the layout: the ambisonic bed decodes to the new one.
3. File > Export > Export B-format..., Source: The scene, Third order, ambiX: a 16-channel file for any ambisonic player.
4. Make a track an object (Track > Tonkori Immersive > Make Object), then File > Export > Export ADM BW64... and open the file in an ADM tool; File > Import > Import ADM BW64... brings an ADM file in.
5. On the speaker bus, Plug-ins > Insert Plug-in..., Loudness Check, Layout: Auto. Play: the side speakers count 1.5 dB more than the front and the heights.
6. File > Export > Tonkori Immersive Stems..., tick 5.1.4 and 7.1.4, Export....

## Licences

Build 55 adds no linked dependency. No vendor licence was requested and no vendor was contacted.

- EAR, the EBU ADM Renderer: BSD-3-Clause-Clear, at `5bb17b4`. The test oracle (its readings and renders in `tests/immersive/adm/` and `tests/immersive/hoa-*.txt`, made by `tools/ear-oracle/`); its ADM test files are copied unchanged with its licence; the HOA maths and the 5,200-point design are ported with credit in each file's header
- libear: Apache-2.0, at `2db69f8`, for ported parts
- ITU-R BS.1770, BS.2051, BS.2076, BS.2088 and BS.2094 are open recommendations; ambiX and iXML are open specifications
- Everything else as in build 54
