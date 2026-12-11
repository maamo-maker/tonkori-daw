# Audit: lane C, interchange

The interchange row of "Separate builds" in the Build 50 build prompt (`docs/prompts`), checked against main at 94bd868 (Build 51 merged) before any code was written. Searched for each item under other names too (`edl`, `cmx`, `xmeml`, `fcpxml`, `final cut`, `aes31`, `adl`, `open_tl`, `opentl`, `tascam`, `dar`, `sadie`, `sonic`, `mxf`, `op-atom`, `media composer`, `avid`).

| Item | Status | Evidence | What is missing |
|---|---|---|---|
| CMX EDL import and export | Absent | No match in `src/` for `edl`, `cmx` or an EDL reader; the File menu's Import and Export lists (`src/MainComponent.cpp:7373-7375`) have none | All of it |
| FCP XML import and export (FCP 7 XML and FCPXML) | Absent | No match for `xmeml`, `fcpxml` or `final cut` outside AAF/OMF comments | All of it |
| AES31 (ADL) import and export | Absent | No match for `aes31`, `adl` or `EVENT_LIST` | All of it |
| Open_TL import and export | Absent | No match for `opentl`, `open_tl`, `tascam` | All of it. Only the 1.0 addendum of the OpenTL specification is public now (TASCAM MMR-8 release notes); the base specification is not available to build from |
| DAR import and export | Absent | No match for `dar`, `soundstation` | All of it. Pyramix lists it as "DAR Reel/Segment": DAR SoundStation's own disk structures, with no public specification |
| Sonic Solutions import and export | Absent | No match for `sonic` | All of it. Sonic Solutions' (Sonic Studio) EDL and project formats have no public specification |
| MXF audio interchange | Partial | MXF is a video container only: `*.mxf` is in the video list (`src/video/Video.cpp:33`), so File > Import and dropped files route it to video import (`src/MainComponent.cpp:1571`, `:2057`), which refuses a file without a picture ("No picture stream", `:5865`). Video export writes MXF with DNxHR and PCM audio (`src/video/Video.cpp:443-547`). AAF import reads linked media with JUCE's readers (`src/exchange/AafImport.cpp:121-136`), which can't read MXF | Audio-only MXF import (Media Composer's OP-Atom media, OP1a from servers and recorders); MXF audio export; MXF media linked from an AAF |
| Media Composer-compatible session export | Partial | AAF export is written as Media Composer writes it (`src/exchange/AafExport.h:7-30`), with WAV media, linked or embedded | The media as Media Composer keeps it (OP-Atom MXF, 48 kHz, in Avid MediaFiles/MXF) with the AAF's master and source mobs carrying the MXF files' own UMIDs, so Media Composer links the clips to the media it indexes |

Build 50's audit (`docs/AUDIT-BUILD50.md:53`) listed the row as Partial on the strength of AAF and OMF; the items themselves are as above.

## Scope taken for this lane

- Built: CMX EDL, FCP 7 XML and FCPXML, AES31 ADL (each import and export), MXF audio (audio-only MXF import, OP-Atom export of the mix, MXF media read through AAF import), and the AAF for Media Composer with OP-Atom MXF media.
- Deferred: Open_TL, DAR and Sonic Solutions (no public specification; see the release notes for what would unblock each), and OP1a audio-only MXF export (FFmpeg's MXF muxer writes audio-only MXF only as OP-Atom).
