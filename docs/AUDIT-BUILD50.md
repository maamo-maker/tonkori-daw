# Audit for Build 50 (Step 0 of the Build 50 build prompt)

Every item of the build prompt, checked against the code after Build 49 (commit b47c259), not only against the README and the feature map. Each one was searched for under the prompt's name and under the names other DAWs and the code use (for example solo safe, solo isolate, AFL, PFL; VCA, folder, submix; latch, touch, trim). Status is **Absent**, **Partial** or **Built**. A Partial row names only what is missing, which is the scope that stays in the work list. "Engine ready" means Tracktion Engine already has the mechanism, so only Tonkori's side is missing.

| Item | Status | Evidence | What is missing (Partial) |
|---|---|---|---|
| 50.1a Duplicate Tracks with options (comments, warp settings, ARA) | Partial | `src/ui/ArrangeView.cpp:768` (Duplicate track, build 49) | The options dialog; today it copies everything, which stays the default |
| 50.1b Extract MIDI with Mute Source Track | Partial | `src/MainComponent.cpp:94` (Convert Melody, Harmony, Drums to MIDI onto a new track underneath, build 49) | The Mute Source Track option |
| 50.1c Missing Plug-ins report | Absent | No code: searched "missing", "not found", "could not be loaded" in the plug-in host and session loading | |
| 50.1d Grid-line brightness and opacity settings | Absent | No setting: the grid is drawn in the theme's fixed line colors, `src/ui/ArrangeView.cpp:3052` | |
| 50.2 Batch rename (find and replace, prefix, suffix, numbering; files on disk too) | Absent | Single renames only: `src/MainComponent.h:546` (renameSelection), `src/ui/Inspector.cpp:138` | |
| 50.3 Single-file multi-stem bounce | Absent | `src/MainComponent.cpp:5094` (Export Stems: one file per track) | |
| 50.4 Commit (render to a new track, Mute Source Track) | Partial | `src/engine/Power.h:121` (Freeze, in place); Consolidate (build 49) | Rendering to a new track at the same position, with its source muted only when asked |
| 50.5 Tab to Transient | Partial | `src/model/TempoWarp.h:382` (the attack detector behind the warp markers) | The command that moves the edit cursor to the next or previous attack |
| 50.6 Scrub, Scrub Trim, shuttle, Back and Play | Absent | No code: "scrub" appears only in the video window (`src/video/Video.cpp`) | |
| 50.7 Momentary solo, AFL and PFL, solo safe, mute safe, record safe | Absent | Plain solo only: `src/MainComponent.cpp:4514`. Engine ready for solo safe: `te::AudioTrack::setSoloIsolate` | |
| 50.8 RecordLock | Absent | No code | |
| 50.9 Retrospective MIDI recording | **Built (build 49)** | `src/midi/Capture.h`, `src/MainComponent.cpp:1596` (Capture MIDI, recording or not; robot: 12 notes played and captured) | Moved to the feature map |
| 50.10 Live re-render for loudness | Partial | `src/MainComponent.cpp:3399` (measureMix: renders to a temporary file and measures it, for the Assistant); `src/fx/FxLoudness.cpp:5` (Loudness Check) | A user command that measures during the render with no file written, checked within 0.1 LU of Loudness Check on the exported file |
| 50.11 Track comments | Absent | Comments exist per take only: `src/MainComponent.cpp:2335` (Take Log) | |
| 50.12 Track Pin, show and hide tracks | Absent | No code | |
| 50.13 Folder tracks (basic and routing) | Partial | `src/model/Groups.h:8` (Group Tracks, build 49: a routing folder that sums its members, folds and nests). Engine ready: `te::FolderTrack` | Basic folders that only group and collapse; the 2,000 basic and 128 routing folder tests |
| 50.14 Mix groups, edit groups, VCA faders | Absent | No code ("VCA" appears only in a comment, `src/ui/FaderLaw.h:9`). Engine ready: `te::FolderTrack::getVCAPlugin` | |
| 50.15 Automation latch, write and trim | Partial | `src/MainComponent.cpp:102` (Read, and Write as Touch) | Latch, Write (whole pass) and Trim |
| 51.1 Library layer | Absent | No code | |
| 51.2 Clip groups | Absent | No code (the feature map's "Clip groups: M3") | |
| 51.3 Clip List window and Replace Clip | Partial | `src/MainComponent.cpp:56` (Export Clip List as CSV) | The window with its filter; Replace Clip |
| 51.4 Track presets and mixer presets | Absent | No code (templates hold whole sessions) | |
| 51.5 Beat Detective, multitrack | Partial | `src/model/TempoWarp.h:399` (audio quantise of one clip's warp markers) | One analysis across the selected tracks, beat markers, conform with strength and swing, the tracks' phase kept |
| 51.6 Automation snapshots, versions and isolate | Absent | No code | |
| 51.7 Several formats from one render | Absent | `src/MainComponent.cpp:2027` (Export: one format a run) | |
| 51.8 Ableton Link | Absent | No code. Licence: GPLv2 or later, or Ableton's proprietary licence | |
| 51.9 PanNoir remainder | Partial | `src/fx/FxSpatial.cpp:5` (Spot Aligner: delay and level from pair spacing, angle, pattern and a stage map, with Learn) | Mic-position autodetection; Neumann directivity presets, if the Pyramix 16 manual describes them |
| 51 conditional: window configurations | Absent | No code | Pro Tools describes them; goes to Build 51 |
| 51 conditional: MIDI learn and controller mapping | Absent | No code (the S88 MK3 has its own mapping, build 49) | Goes to Build 51 |
| 51 conditional: MusicXML import and export | Absent | No code | Goes to Build 51 |
| 51 conditional: reference-track A/B | Absent | No code | Goes to Build 51 (and the reference strip default, Build 52) |
| 51 conditional: hardware inserts | Absent | No code (Tracktion's insert plug-in is not used) | Goes to Build 51 |
| 51 conditional: MIDI clock output | Absent | No code (MTC, LTC and MMC are built: `src/sync/`) | Goes to Build 51 |
| 52 default 1: offline processing with any plug-in | Partial | Time and pitch offline (README, "Time and pitch, offline"); Redither | Any hosted plug-in as an offline process |
| 52 default 2: content browser and global library | Absent | No code | |
| 52 default 3: MPE | Partial | Poly pressure per note, drawn and played (build 49, `src/midi/MidiEditorCore.h:1417`). Engine ready: note expression and `te::MidiClip::setMPEMode` | Pitch bend and slide per note, recorded and played |
| 52 default 4: speech-to-text | Absent | No code | |
| 52 default 5: stem separation | **Built (build 49)** | `src/stems/Separator.cpp`, `src/stems/SeparateStems.h` (on the Mac, nothing sent out; demucs.cpp, MIT) | Runs on the CPU with Accelerate, not Core ML; moved to the feature map |
| 52 default 6: source-destination take layout | Deferred by default | 2-, 3- and 4-point editing is built (feature map) | Waits for clip groups (51.2) |
| 52 default 7: reference strip; speaker sets | Absent | No code | Speaker sets wait for the immersive buses |
| 53 immersive buses, ADM BWF | Absent | Stereo only; BW64 is imported as audio (`src/engine/AudioCodec.h:17`) | |
| 54 Atmos and binaural | Absent | No code | |
| 55 ambisonics, MPEG-H | Absent | No code | |
| 56 control surfaces | Partial | `src/hw/KompleteKontrol.h:91` (the S88 MK3's host protocol, build 49) | HUI, then Mackie Control |
| 57 video | Partial | `src/ui/ViewState.h:80` (one video per session, drawn as a track) | Several video tracks, playlists and the rest of the row |
| 58 recorders and DSD | Partial | `src/dsd/DsdDecoder.h:20` (DSF and DSDIFF imported as DXD) | DSD record and export; several recorders at once |
| 59 interchange | Partial | `src/exchange/` (AAF import and export, OMF import) | CMX EDL, FCP XML, AES31, Open_TL, DAR, Sonic Solutions, MXF audio |
| 60 scripting and Extensions | Absent | No code (the Assistant's tools are not a script language) | |
| 61 music tools | Partial | `src/midi/Score.h:9` (score view with note selection) | Clip launcher, Sketch window, score editing and printing, MusicXML |
| 62 collaboration | Absent | No code | Design note first |

## Moved to the feature map

Built, so out of the work list: retrospective MIDI (Capture MIDI, build 49) and stem separation (Separate Stems, build 49).

Rows the README says are built and the map still read as planned, corrected in `docs/FEATURE-MAP.md`: the MIDI editor with piano roll, drums and score (build 12); automation lanes (build 13); tempo map, warp markers and audio quantise (build 14); Remove Silence (build 41); sidechain on Tonkori's own processors; PanNoir, Final Check and MassCore recorded as built counterparts, with the remaining parts named above.

## After build 50

Every Build 50 row (50.1a to 50.15) ended the build as **Built**; 50.9 was already built in build 49. Interactive tutorials, from the Pro Tools 2026.4 list, are **Deferred** as the prompt asks. The figures and tests for each row are in `docs/RELEASE-NOTES-BUILD50.md`; the feature map marks each with build 50. The rows for Builds 51 to 62 stand as audited above.

## Build 51 follow-up (written during Build 51)

- **51.9 PanNoir remainder, confirmed.** Neumann's help pages for PanNoir 2.0 (Pyramix; Merging is part of Neumann) describe both features. "Compute Mic Position" works out each spot mic's distances to the main array automatically from a test signal on the timeline, and each result can be applied or not. A "Directivity Preset" region sets the main pair's directivity to Neumann microphones' specifications. Written definitions, as built and tested: (1) from a clap made at the spot mic within the time selection, the spot's distance to each capsule of the main pair and its position, listed to apply or not; (2) a preset per Neumann model and pattern that sets the pair's pattern to the model's published polar pattern. The frequency-dependent polar curves of the data sheets are not modelled.
- **51 conditional rows.** All six are confirmed absent and described by the references. Build 51 carries its nine rows plus two fixes found while building it, so the six move to Build 52, as the prompt says to do when the build is full.
