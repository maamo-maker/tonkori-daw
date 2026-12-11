# What's new in build 51

Build 51 covers libraries, presets and delivery, following the Build 50 build prompt (`docs/prompts`): nine rows. The shared library layer came first, because clip groups, track and mixer presets and automation snapshots all store and recall named items from it: one store and one format. Every row's test was written before the feature it tests. The conditional rows go to Build 52, as the prompt says to do when the build is full (see Deferred).

Notes for build 50 are in `docs/RELEASE-NOTES-BUILD50.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| Touch, Latch, Write and Trim recorded nothing while the transport played. Since the engine update of November, every track's engine automation mode reads as Read unless the session sets it, and Tonkori never set it. Build 50's tests of the modes simulated the engine's writes, so they could not see it | **Fixed**: tracks record as Touch, which Tonkori's modes are built on (engine patch 0016, one line) | Self-test 68: a control touched while the transport plays and writes is recorded, and the other modes' passes work on top of it; Robot (midi): in Touch, playing, a fader held at -12 dB then -18 dB leaves both on its lane |
| The soak test crashed after 320 s once automation was recorded again. When the engine rebuilds its playback graph while playing (a clip split does it), each plug-in resets its parameters' recording flag; the engine's recorder kept its entry, the next move started a second, empty one for the same parameter, and the recorder's next write read from an empty list | **Fixed** in the engine's recorder (patch 0017): one entry per parameter, and an entry with nothing in it is skipped | Self-test 68: a plug-in re-initialised while its fader records, then moved again: no crash, and the second move is on the lane |
| The soak then crashed after 645 s: a track deleted during a Latch, Write or Trim pass. The pass let go only of the parameters still in the session, so the deleted track's fader kept a listener that no longer existed, and at the stop the recorder's last write to that lane called it. The first fix (holding the parameters) crashed the next soak after 146 s: a parameter kept alive past its plug-in reached into the freed plug-in when let go | **Fixed**: the pass listens weakly. A parameter deleted with its track leaves by itself, one still there is let go of, and none is kept alive by the pass | Self-test 68: a track deleted during a Write pass, its lane written after the pass ends (the pass's memory reused at once); a deleted track's plug-in freed while a Latch pass still runs, then the pass ends: no crash either way |
| Releases and downloads were named by the CI run number, which stopped matching the build number once pull requests used run numbers too: Build 50 was published as "v0.5.0-build59" | **Fixed**: the build number comes from the release notes the commit carries (`docs/RELEASE-NOTES.md` points to them), with the run number beside it: v0.5.0-build51-run<N>, "Tonkori DAW 0.5.0, Build 51 (run <N>)", and the app's About says the same | This pull request's own run and artifact name |
| Cancel during Separate Stems waited for each worker's current model layer: 5.5 s on main's build Mac after the Build 50 merge, against a 5 s check | **Fixed** (also on main through its own pull request, so Build 50 could publish): the workers own what they use, so a cancelled separation returns at once and each worker stops at its next layer | Self-test 66: Cancel returns in under 0.5 s (0.00 s); Robot (midi): a full separation still makes its stems |

## Built

| Item | Status | Tested by |
|---|---|---|
| 51.1 Library layer | **Built**: one store for named items, each with an id, a name, a creation date and a version, kept inside the session (`TKLIBRARY` in the `.tki`) and exported to a shared folder (Music/Tonkori DAW/Library, as `.tkitem` files with their audio beside them). There is no menu item of its own: the commands below save to it and recall from it, and their menus list the shared folder's items too | Self-test 68: save two items, reopen, recall both; an item recalled in another session loads with no missing files |
| 51.2 Clip groups and library items | **Built**: Clip > Group Clips (Ctrl Cmd G) and Ungroup Clips (Ctrl Shift Cmd G). A group moves, splits, copies and deletes as one, across tracks; its clips carry a small mark in their title. Clip > Save Clip Group to Library... and Insert from Library... put a group in another session at the insert marker, from the selected track down | Self-test 68: group three clips, move and split, positions in step (3 and 3 pieces); a group inserted in another session keeps its relative positions; Robot (midi): grouping, a mouse drag of one clip moves all three, Split splits all three |
| 51.3 Clip List and Replace Clip | **Built**: Window > Clip List... lists every clip and subclip with its track, file, start and length, filtered as you type. Clip > Replace Clip with Clip List Selection swaps the selected clips' source and keeps position, fades and gain, in one undo step | Self-test 68: 200 clips filtered to 10 in 0.05 ms; Replace keeps position, fades and gain; Undo restores the source; Robot (midi): the window's filter and Replace |
| 51.4 Track presets and mixer presets | **Built**: Track > Presets. A track preset holds the plug-in chain, sends, fader, pan and output, with the automation if you ask. A mixer preset holds every strip's fader, pan, mute, solo and sends, and the master | Self-test 68: a track preset recalled on an empty track nulls against the original (max difference 0); automation comes only when asked; a mixer preset puts all four strips back; Robot (midi): save, recall from the menu |
| 51.5 Beat Detective across tracks | **Built**: Clip > Beat Detective... on the selected tracks (a drum kit's mics, say), analysed as one group: an attack on any of them is a beat for all. Each beat is separated just before its attack and moved onto the grid (quarters to sixteenth triplets, strength, swing) by the same amount on every track, so the lag between mics is kept; nothing is stretched; one undo step | Self-test 68: a four-track loop played loose (to ±15 ms): attacks land on the grid to the sample (0.000 ms; the test allows 1 ms), and every pair's lag by cross-correlation is unchanged (24, 58, 96, 34, 72 and 38 samples, before and after); Robot (midi): two mics, the same cuts, the 1 ms lag kept, Undo restores |
| 51.6 Automation snapshots, versions and isolate | **Built**: Transport > Automation Snapshots: Take Automation Snapshot... keeps every lane as it is; Automation Versions lists them, newest first, and recalls any one (one undo step); Delete Automation Snapshot.... Right-click a lane > Isolate this lane: no pass writes it (the engine never records it, Latch, Write and Trim leave it, a recall skips it); drawing on it by hand still works; the lane's name says "(isolated)". Isolation is saved with the session | Self-test 68: snapshot, edit three lanes, recall: identical to the snapshot point for point; another version recalls exactly; one Undo takes a recall back; with the transport playing and writing, the engine records the other lane and not the isolated one; a Write pass leaves the isolated lane identical; a recall keeps it; saved and reopened. Robot (midi): a real Write pass with the isolated fader moved, and a cleared lane brought back from the versions list |
| 51.7 Simultaneous multi-format export | **Built**: File > Export > Export Mix in Several Formats... A row per file (format, resolution or bit rate, sample rate), one dither, the range. The mix is rendered once; each rate is converted once from that render and shared; 16 and 24-bit files are dithered; each file is written with its title and the session's description (the BWF chunk in a WAV, with its time reference at its own rate; a comment tag elsewhere), read back, and listed in a log beside the files | Self-test 68: WAV 24-bit 96 kHz, WAV 16-bit 44.1 kHz and MP3 320 kb/s in one run; the log shows one render pass; every file opens at its rate and word length with its title, description and (WAV) time reference, the WAVs read by JUCE, not by FFmpeg which wrote them; the 16-bit file is sample for sample what Export Mix makes on its own. Robot (filemenu): the same three from the window |
| 51.8 Ableton Link | **Built**: Transport > Ableton Link, off by default. On, the session shares tempo, beat phase and start and stop with every Link app on the network (the engine's Link binding keeps the phase; Tonkori applies tempo and start and stop, and sends its own). Joining a session that has peers takes their tempo; joining alone keeps the session's. The menu shows the number of peers | Self-test 68, against a real Link peer in the same process: with Link off, the peer changes its tempo three times and the session's never changes; on, it joins at the peer's 133 BPM and holds it (0.0001 BPM apart at worst), follows the peer to 97.5, and leads it to 140, all within 0.1 BPM; off again, the session keeps 140. Robot (midi): on, ticked, the tempo kept when alone; off |
| 51.9 PanNoir remainder | **Built** (both are documented for PanNoir 2.0 in Pyramix, in Neumann's own help pages). Track > Compute Spot Mic Positions...: record a clap at each spot mic, select it, and every Spot Aligner with the main pair on its key input gets the spot's distance to each capsule and its position, listed to apply or not. Spot Aligner > Directivity preset (Neumann): 16 entries (KM 183, KM 143, KM 184, KM 185, KM 120, KMS 105, M 150 Tube, TLM 103, U 87 Ai and TLM 170 R in each of their patterns) set the main pair's pattern to the model's published polar pattern | Self-test 68: a spot 1.8 m left, 5.2 m out, 1.5 m lower: 5.62 and 5.80 m measured against 5.616 and 5.805 m (within 1 cm), placed -1.78 m across and 5.20 m out (within 5 cm); not applied, nothing moves; a selection with no clap gives no position; each preset's level 90 degrees off axis matches its pattern. Robot (midi): the command on a clap, Apply pressed, the spot where the clap puts it |

## Deferred

| Item | Status | Tested by |
|---|---|---|
| Conditional rows: window configurations, MIDI learn and controller mapping, MusicXML import and export, reference-track A/B, hardware inserts, MIDI clock output | **Deferred to Build 52**: the audit confirmed each is described by the references and absent from Tonkori; the prompt moves them to Build 52 when Build 51 is full | None yet |
| Directivity presets by measured, frequency-dependent polar curves | **Not built**: the presets use each model's published polar pattern (first order); the data sheets' polar curves across frequency are not modelled | None |

## Measured

- **Soak test.** The chaos robot for 15 minutes on Build 50's seed: random edits, commands and windows while playing, with Build 51's commands among them. Automation was recorded during playback again, and the soak found two crashes from that (see Fixed), plus one in the first fix for the second. After the fixes, it ran 15 minutes and 12,123 actions with no failure, no stall and no crash.
- **Robots.** Every menu command (1,098 steps), the MIDI and editing robot (81), the File menu robot (48): all passed.
- **One render pass for several files.** WAV 24-bit 96 kHz, WAV 16-bit 44.1 kHz and MP3: one render of 6 s of audio in 0.61 s, two conversions (96 and 44.1 kHz), three files.
- **Beat Detective.** Seven beats found on four tracks, each on its first mic's attack to the sample, 28 pieces moved.

## Licences

Build 51 adds one dependency, Ableton Link, with the standalone Asio it uses; both are headers, pinned in `deps.lock`. No vendor licence was requested and no vendor was contacted: Link is open source under the GPL, so it needs no licence request (rule 6). The Neumann model names in Spot Aligner's directivity presets name each microphone's published polar pattern; nothing of Neumann's is included. The project's licensing and its non-commercial status are unchanged.

- Ableton Link: GPL v2 or later (new)
- Asio (standalone, used by Link): Boost Software License 1.0 (new)
- Tracktion Engine: GPLv3 or later (Tracktion also offers a commercial licence; Tonkori uses the GPL)
- JUCE: AGPLv3
- ARA SDK (Celemony): Apache 2.0
- Rubber Band: GPL v2 or later
- FFmpeg: an LGPL build; LAME (MP3): LGPL; Opus: BSD
- LibAAF: GPL v2 or later (with one fix, in `patches/libaaf`)
- demucs.cpp: MIT; the Demucs v4 models (Meta AI): MIT
- Eigen: MPL 2.0
- pyaaf2: MIT (the AAF class model is generated from it; it is not shipped)
- DDP reference filesets (ddp-reverse-eng, tests only): MIT
- Instrument Sans and Geist Mono: SIL Open Font License

## Settings without a window yet

- The shared library's folder is Music/Tonkori DAW/Library; there is no setting to move it yet.

## To try on the Mac Studio

- Automation: Transport > Automation Mode > Touch, play, and move a fader. It is written now. Then right-click its lane > Isolate this lane, switch to Write and play again: the lane stays as it is.
- Transport > Automation Snapshots > Take Automation Snapshot..., change some lanes, then Automation Versions and pick the snapshot.
- Beat Detective on a multitrack drum recording: select the kit's tracks, Clip > Beat Detective..., Eighth notes, Conform. Undo restores the take.
- File > Export > Export Mix in Several Formats...: the formats you deliver, in one go; the log lands beside them.
- Ableton Link: Transport > Ableton Link, with Live (or any Link app) open on the same network.
- Track > Compute Spot Mic Positions... at your next classical session: a clap at each spot mic, recorded with the main pair.
