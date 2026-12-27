# What's new in lane C: interchange

Lane C builds the interchange row of "Separate builds" in the Build 50 build prompt (`docs/prompts`), on its own branch after Build 51: CMX EDL, Final Cut XML, AES31, Open_TL, DAR and Sonic Solutions import and export, MXF audio interchange, and a session export Media Composer takes. It gets its build number when the main line merges it. The audit came first (`docs/AUDIT-LANE-INTERCHANGE.md`); every format's test was written before the format.

The build's "done when": each format round-trips a test session with clip positions within one sample at the session rate. Each one does, with 0 samples of difference (self-test group 95; the Media Composer AAF in group 96).

## Built

| Item | Status | Tested by |
|---|---|---|
| 59.1 CMX EDL | **Built**: File > Import > Import CMX EDL... and File > Export > Export CMX EDL.... A CMX 3600 list with a channel per track (A, A2, A3...; clips that overlap without a crossfade take a channel of their own), fades as dissolves from and to black, crossfades as dissolves, clip gain as Avid's AUDIO LEVEL note, and the clip and file names in the notes Avid and Resolve write. Reading takes Avid's, Resolve's and Premiere's forms too: AA/V, B, NONE with AUD 3 4, drop-frame from the FCM line; speed changes (M2) are noted, not applied. An EDL counts in frames and names no frame rate: clips off a frame boundary move to the nearest frame and the export says which and by how much; an import counts at the session's rate and says so | Self-test 95: a 25 fps session written and read back, 8 clips at 0 samples of difference (start, length, offset, fades, gain, the media's audio); off the frame grid, the 7 clips that moved are reported (by up to 49 samples); an Avid-style EDL with drop-frame, four channels, a dissolve and a fade from black read as written. Robot (filemenu): export with media, import back |
| 59.2 Final Cut XML (FCP 7 XML and FCPXML) | **Built**: File > Import > Import Final Cut XML... reads both. File > Export > Export Final Cut XML (FCP 7, Premiere, Resolve)... writes xmeml version 5: a track per track, clips with their files, fades and crossfades as audio transitions (Cross Fade 0 dB for linear, +3 dB for the rest), Audio Levels for clip gain, muted clips disabled, markers, the sequence timecode; it counts in frames, as an EDL does. File > Export > Export FCPXML (Final Cut Pro)... writes FCPXML 1.10 with rational times, so every clip keeps its exact sample: each track a lane of clips connected under a gap, the track's name in each clip's note, volume and fades, disabled clips, markers | Self-test 95: both written and read back, 8 clips at 0 samples; FCPXML off the frame grid still at 0; Premiere's centred crossfade (clips at -1), Audio Levels and a disabled clip read; Final Cut's clip wrapping its audio, connected clips under a gap, rational times, a fade and a marker read to the sample. Robot (filemenu): both exported with media and imported back |
| 59.3 AES31 ADL | **Built**: File > Import > Import AES31 ADL... and File > Export > Export AES31 ADL.... The VERSION, PROJECT, SYSTEM, SEQUENCE, TRACKLIST, SOURCE_INDEX and EVENT_LIST sections; a list track per track channel ("Vocals.L", "Vocals.R"), stereo sources by "1~2", fades (LIN, CURVE), gain, NAME remarks, Broadcast WAV media. Times are the AES31 time code form with samples, exact to the sample. Reading groups list tracks back into stereo tracks by their names | Self-test 95: written and read back at 0 samples, on and off the frame grid; an ADL in Netia's form ('.' separators, no source timestamps in the index) read, its source in counted from the file's BWF timestamp; the time code form round-trips every sample at 44.1 kHz at 24, 25 and 30 frames. Robot (filemenu): export, import back |
| 59.7 MXF audio interchange | **Built**: an MXF with sound and no picture now imports as audio (File > Import > Import Audio..., or dropped on a track): every audio track in one WAV, bit for bit, its start timecode kept as the BWF timestamp; it used to be refused as a video without a picture. File > Export > Export Mix as MXF (OP-Atom)... renders the mix and writes each channel as a 48 kHz mono OP-Atom file with the session's start timecode. AAF import now plays MXF media an AAF links to (decoded once to WAV beside the session) | Self-test 96: OP-Atom written at 24 and 16-bit and read back bit for bit (the last frame padded with silence, as FFmpeg writes OP-Atom), 48 kHz mono with 01:00:00:00 and distinct UMIDs; a 44.1 kHz source refused with no file left; a WAV isn't taken for an MXF. Robot (filemenu): the mix exported as MXF, then imported as audio |
| 59.8 Media Composer-compatible session export | **Built**: File > Export > Export AAF for Media Composer (MXF media).... The AAF export, with every media channel written as OP-Atom MXF at 48 kHz in "Avid MediaFiles/MXF/<name>" beside the AAF, and each master and source mob carrying its MXF file's own material and file package UMID, so Media Composer links the clips to the media it indexes. Copy that Avid MediaFiles folder to the top level of a drive Media Composer uses (or export to the top of a drive), then import the AAF | Self-test 96: a session off the frame grid exported; every MXF file found in the AAF through LibAAF as a source mob and its master mob by UMID; read back through the AAF importer at 0 samples for all 8 clips, each clip's audio sample for sample. Robot (filemenu): exported, the MXF media 48 kHz mono |

## Deferred

| Item | Status | Tested by |
|---|---|---|
| 59.4 Open_TL | **Deferred**: no public specification. Only the 1.0 addendum (TASCAM's MMR-8 release notes) is published now; the base OpenTL specification from TimeLine is not. To unblock: three or four small .tl projects exported from Logic Pro (File > Export > Project as OpenTL File) or Pyramix, with their audio folders; the format can be built and tested against them | None |
| 59.5 DAR | **Deferred**: Pyramix's "DAR Reel/Segment" reads DAR SoundStation's own disk structures, which have no public specification. To unblock: DAR documentation, or sample reels with the projects they make in Pyramix | None |
| 59.6 Sonic Solutions | **Deferred**: Sonic Solutions' (Sonic Studio) EDL and project formats have no public specification. To unblock: documentation, or sample EDLs with the sessions they came from | None |
| OP1a audio-only MXF export | **Deferred**: FFmpeg's MXF muxer writes audio-only MXF only as OP-Atom (its OP1a needs a picture track first), and OP-Atom is what Media Composer and the AAF use. An OP1a writer of Tonkori's own (as the AAF and OMF writers are) would be a build of its own. Reading OP1a audio works | None |

## Not yet tested in other applications

- The EDL, FCP 7 XML and ADL exports are written to the formats as the applications write them, and read back here; they have not yet been opened in Media Composer, Premiere, Resolve, Pyramix, SADiE or Nuendo. Try one from and to your other systems before relying on it (the export window says the same).
- AES31: the AES31-3 text is sold by the AES and wasn't available here. The ADL follows the published section and keyword names (from the AES31-4 draft) and ADLs written by Netia and the BBC's tools. Times are written as clock time at the nominal frame count (24, 25 or 30) plus samples, with '.' separators at 25, ':' at 30 and '|' at 24; the reader takes the frame count from SEQ_FRAME_RATE and ignores the separators. At 29.97 and 23.976, positions are exact to the sample, and another application reading them as NTSC timecode may show times a little apart.
- Media Composer: the AAF and its MXF media follow pyaaf2's mapping of MXF UMIDs to AAF mob IDs and LibAAF reads them back; it has not been opened in Media Composer itself.

## Measured

- **Round trips (group 95).** CMX EDL, FCP 7 XML, FCPXML and AES31 ADL, each on a 25 fps session from 01:00:00:00 with 8 clips on three tracks (fades, two crossfades, clip gain, a clip from a time-stamped file, overlapping clips): 0 samples of difference in start, length and offset for every clip, the media's audio the same, the timecode back.
- **Off the frame grid.** ADL and FCPXML: 0 samples. EDL and FCP 7 XML: 7 of 8 clips moved onto frames, reported, by up to 49 samples (a frame is 1,920).
- **Media Composer AAF (group 96).** 4 OP-Atom files for 8 clips (a stereo source makes two); 0 samples of difference after LibAAF reads it back.

## Licences

No new dependency. The MXF work uses the FFmpeg build already in the app (LGPL; its MXF muxer and demuxer were already enabled). No vendor licence was requested and no vendor was contacted (rule 6): CMX 3600, FCP XML, AES31 and MXF are published formats, and the UMID-to-mob-ID mapping follows pyaaf2 (MIT), which was read, not shipped. The project's licensing and its non-commercial status are unchanged.

## For the main line at merge (lane rule 3: these files are the main line's)

- `README.md` build list: add **Build 59** (Lane C), from the summary above, after Build 58.
- `docs/FEATURE-MAP.md`: the "AAF / OMF interchange" row stays; add rows marked with this build's number for CMX EDL, Final Cut XML (FCP 7 and FCPXML), AES31 ADL, MXF audio (import, OP-Atom export, MXF media through AAF) and the AAF for Media Composer; mark Open_TL, DAR, Sonic Solutions and OP1a audio-only MXF export as Deferred with the reasons above.
- `docs/RELEASE-NOTES.md`: point it at this file renamed `RELEASE-NOTES-BUILD59.md`, with the heading "What's new in build 59" (as Build 58's notes are named).
- Self-test groups 95 and 96 are this lane's (lane B uses 90 to 92); command IDs from 0x5900 (lane B uses 0x5800).

## To try on the Mac Studio

- File > Export > Export CMX EDL..., then File > Import > Import CMX EDL... into an empty session (File > New Session first): the tracks come back where they were.
- File > Export > Export FCPXML (Final Cut Pro)... and open it in Final Cut Pro; File > Export > Export Final Cut XML (FCP 7, Premiere, Resolve)... into Premiere or Resolve.
- File > Export > Export AES31 ADL... and open it in Pyramix (its Import > AES-31).
- File > Export > Export AAF for Media Composer (MXF media)... to the top of a drive, then import the AAF in Media Composer.
- Drag an audio-only MXF (from Media Composer's Avid MediaFiles, or a server) onto a track.
