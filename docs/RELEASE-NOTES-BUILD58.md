# What's new in build 58

Build 58 is recorders and DSD, the recording-and-formats row of "Separate builds" in the Build 50 build prompt. It was built in parallel on its own branch (Lane B, pull request #3) and numbered when it merged, as the plan names it. Its audit is `docs/AUDIT-LANE-DSD.md`. The owner tried its app before the merge.

Notes for build 51 are in `docs/RELEASE-NOTES-BUILD51.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| 58.5 48 kHz-family DSD import | **Fixed**: a 3.072 MHz DSD file was accepted and decimated to 352.8 kHz by a non-integer factor (wrong audio); it now decodes to 384 kHz. | Unit check: level and timing of a 3.072 MHz DSDIFF |

## Built

| Item | Status | Tested by |
|---|---|---|
| 58.1 Multiple simultaneous multitrack recorders | **Built**: Record > Recorders... holds any number of recorders, each with its own inputs, folder (drive) and format (WAV 32-bit float, WAV 24-bit, DSD as DSF or DSDIFF), one file per input or one multichannel file. Those set "With Record" start and stop with Record, all on the same sample; Run Now runs the ones that are on without the transport. WAV files carry the session timecode (bext) and the session, recorder and input names (iXML). Each recorder has its own 8-second buffer and writing thread, so a slow or full drive stops only its own recorder, and says so. RecordLock (Build 50) keeps them all from recording. | Unit check (group 90): two recorders in one pass to two drives (a disk image attached for the second), same start sample and length, 32-bit file exact and 24-bit files to the last bit; a slow drive and a full drive with a third recorder losing nothing. Menu robot (every new command, three passes) |
| 58.2 DSD record, DSD64/128/256, DSF and DSDIFF | **Built**: from a DSD converter over DoP (the converter's own bits, untouched; the interface at 176.4, 352.8 or 705.6 kHz), or from PCM inputs modulated as they record (the interface at 44.1, 88.2, 176.4 or 352.8 kHz; channels spread over threads). Frames without DoP markers are counted, recorded as DSD silence and reported. | Unit check: DoP-packed DSD64 recorded to DSF comes back bit for bit; PCM recorded as 3-channel DSDIFF DSD128 decodes at its level (0.000 dB), on time (0.002 us), 108 dB SNR in 0-20 kHz |
| 58.3 DSD export, DSD64/128/256, DSF and DSDIFF | **Built**: File > Export > Mix as DSD... renders the mix at DXD and modulates it (7th order, peak noise gain 1.25: 107 / 108 / 111 dB in-band SNR at -6 dBFS for DSD64 / 128 / 256). Wherever the mix is exactly an untouched DSD clip, that clip's own DSD bits are copied (checked block by block against the clip's DXD), so an unedited DSD file comes back byte for byte and an edited one keeps its bits between the edits. Imported DSD clips now remember their DSD file. | Unit check: untouched DSF and DSDIFF at all three rates exported with the same SHA-256; through the engine, a DSD64 file written by the self-test's own DSF writer, imported, played at DXD (also moved to 0.25 s) and exported with the same SHA-256; an edit modulated only around itself |
| 58.4 Field-recorder workflows | **Built (definition recorded)**: defined from Avid's Pro Tools Reference Guide (docs/AUDIT-LANE-DSD.md). Clip > Field Recorder: choose the folder of original recordings; Expand Channels to New Tracks (by channel name or number) matches each guide clip by timecode and the chosen criteria (shoot date, tape, scene, take, file name) and puts every channel on a track of its own with the clip's place, fades and gain, as one undo step; Show Field Recorder Matches lists them. Also in the clip's right-click menu. | Unit check: bext and iXML read and written (also the recorders' sSCENE= description); matching; three guide clips expanded to Boom, Lav 1, Lav 2, Mix, rendering bit for bit as the original channels; Undo |

## Deferred

Nothing in this build's row.

## Defaults taken (no questions, as the lanes run)

- **DSD on a Mac comes as DoP.** Core Audio has no native DSD path, so "DSD record" from a converter means DoP 1.1. The RME MADIface itself has no DSD converter; for it, "from PCM" is the way to record DSD, and DoP was tested with synthetic DoP input, not a converter.
- **Recorders' inputs are the interface's open inputs, in order** (as Settings > Audio lists them), as the background recorder counts them.
- **The recorder list belongs to the Mac** (its drives), saved in Settings, not in the session.
- **DSD export copies original bits only when the session runs at 352.8 kHz** (DXD, as Pyramix edits DSD); at another rate the whole mix is modulated, and the export dialog says so.
- **Level:** 100 % modulation = 0 dBFS, as the importer already maps it (SACD 0 dB = -6 dBFS). The modulator holds its input at 75 % (-2.5 dBFS); the export warns when that happened.
- **DSF holds at most 6 channels** (its format); more channels need DSDIFF or a file per input.

## Tests

- New self-test groups **[90]** recorders, **[91]** DSD record and export, **[92]** field recorder (`tests/RecordingDsdTests.inc`; `TONKORI_ONLY=90,91,92` runs them alone).
- Before pushing, the JUCE-only parts ran on Linux: all pass, and the recorders also under ThreadSanitizer and AddressSanitizer (clean). The whole app and the self-test were syntax-checked against the pinned JUCE and Tracktion Engine.
- The chaos robot skips Export Mix as DSD (it writes a DSD file every time); the menu robot covers it.
- Soak test: this lane touches the audio thread only through the recorders' callback (a copy into each recorder's lock-free buffer); main's soak and robots run on this pull request.

## Licences

No new dependencies. The modulator, interpolators, DSF/DSDIFF writers, DoP, BWF/iXML reading and the field-recorder matching are Tonkori's own code; the noise transfer function was designed with Schreier's published method (Legendre-optimal zeros, poles for a given peak gain), no toolbox code included. No vendor contacted. The project's licensing and its non-commercial status are unchanged.

## To try on the Mac Studio

- Record > Recorders...: two recorders, one on each drive, both set to start With Record; record a take and look at both folders.
- File > Export > Mix as DSD... on an untouched DSD file at 352.8 kHz: it comes back byte for byte.
- Clip > Field Recorder on a production sound folder: Expand Channels to New Tracks.
