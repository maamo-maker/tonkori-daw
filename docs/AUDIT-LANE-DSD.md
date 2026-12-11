# Audit: lane B, recording and formats (build 58 in the Build 50 prompt)

Audited at commit `0321546` (main after the main line's setup), before any code was changed. Each item of the
"recording and formats" row was searched for under its own name and under the names it could have in the code
(recorder, mirror, take copy, DoP, DSF, DSDIFF, iXML, field recorder, guide track).

| Item | Status | Evidence | What is missing |
|---|---|---|---|
| Multiple simultaneous multitrack recorders | Partial | `src/engine/BackgroundRecorder.h:11` (one background recorder of every input, with a mirror folder); `src/MainComponent.cpp:2495` `mirrorNewTakes` (copies each take to a second folder after Stop, `tkTakeMirror`) | Several recorders at once, each with its own inputs, folder (drive) and format, started and stopped together on one sample, a slow or full drive stopping only its own recorder |
| DSD record (DSD64/128/256, DSF and DSDIFF) | Absent | No DSD writer in `src/`; no DoP anywhere (`git grep -i dop` finds nothing); inputs are recorded as PCM WAV only | Recording DSD from a DSD converter (DoP over Core Audio) and from PCM inputs (modulated as it records), to DSF or DSDIFF |
| DSD export (DSD64/128/256, DSF and DSDIFF) | Absent | `src/engine/AudioCodec.h:23` export formats: wav, aiff, caf, flac, alac, aac, mp3, vorbis, opus | A DSD writer, a PCM-to-DSD modulator, and an export that keeps an untouched DSD clip's own bits (round trip with the same hash) |
| DSD import (DSF and DSDIFF to DXD) | Built (README, Engine) | `src/dsd/DsdDecoder.cpp` `convertToDxd`, used at `src/MainComponent.cpp:1811` | Nothing to build. One bug found: 48 kHz-family DSD (3.072 MHz) is accepted (`DsdDecoder.cpp:51`) but decimated to 352.8 kHz by a non-integer factor (`DsdDecoder.cpp:391`), which gives wrong audio. Fixed in this lane (reproduced by a test) |
| Field-recorder workflows | Absent | No iXML or field-recorder code in `src/` (JUCE's own iXML support covers only ASWG fields); AAF and OMF import exist (`src/exchange/AafImport.cpp`), which bring in the guide track | The whole workflow, once defined (below) |

## "Field-recorder workflows", defined

The build prompt asks for a definition from Avid's documentation before building. Avid's Pro Tools Reference
Guide has a chapter on it (Field Recorder Workflows: the Field Recorder guide track, Matching Criteria Options,
Expanding Alternate Channels to New Playlists or Tracks), and Avid's partner write-up of the Pro Tools Ultimate
workflow describes the steps: location sound is recorded as multichannel Broadcast WAV files with timecode and
metadata; the picture editor cuts with a guide mix and sends an AAF or OMF; in the DAW the guide track's clips are
matched against the original recordings by their source timecode and the chosen metadata, and the original
channels are expanded onto new tracks with the editor's cuts, fades and gains.

Tonkori's version, as built:

1. **Metadata.** Reads a WAV, RF64 or BW64 file's `bext` (time reference, shoot date, and the recorders'
   `sSCENE=`, `sTAKE=`, `sTAPE=`, `sTRKn=` description lines) and `iXML` (project, scene, take, tape, circled,
   timestamp, track list with channel names).
2. **Match criteria.** Timecode always (the recording must cover the guide clip's whole source span); then any
   of shoot date, tape (sound roll), scene, take and file name (Clip > Field Recorder > Match Criteria). A field
   the guide does not carry is not held against a recording.
3. **Expand Channels to New Tracks**, by channel name or by channel number: each selected guide clip's best
   match is expanded to one track per channel, below the guide track, sharing tracks across the clips expanded
   together; each new clip has the guide clip's position, length, fades and fade shapes, gain and mute, and plays
   its channel from the same moment of the take. One undo step.
4. **Show Field Recorder Matches** lists, for a guide clip, its source timecode and the recordings that match.

## Out of scope here, as the build prompt says

- SACD authoring and Disc Builder (Not planned).
- DST-compressed DSDIFF (the importer refuses it, as before; writing it would need DST, not built).
