# Feature map: Pro Tools · Pyramix · Cubase · Live · Reaper · RipX → Tonkori

What the reference DAWs offer, and where each function stands in Tonkori.
**✓** = in Tonkori now · **◐** = partial · **M2…M6** = planned milestone · **—** = deliberately not planned.

Source: PT = Pro Tools, LG = Logic Pro, PX = Pyramix, CB = Cubase/Nuendo, LV = Ableton Live, RP = Reaper, RX = RipX; for plug-in features, iZ = iZotope's suites and AV = Altiverb.

## Recording

| Function | From | Status |
|---|---|---|
| Multitrack recording, per-track arm and input | all | ✓ |
| Input monitoring auto / on / off | PT, CB, LV | ✓ |
| 32-bit float WAV recording, rates up to 384 kHz / DXD | PX | ✓ |
| Punch in/out on a range | PT, CB, PX | ✓ (loop range, Cmd+Shift+P) |
| Edit other tracks while recording | PT, CB, LV | ✓ (tested) |
| Live recording waveform | all | ✓ |
| Loop recording → takes on take lanes | PT, CB, LV | ✓ |
| Pre-roll / post-roll, count-in | PT, CB, LV | ✓ (Settings → Editing & transport) |
| QuickPunch / on-the-fly punch | PT | ✓ |
| Retrospective record (capture what you just played) | CB, LV | ✓ (from background recording) |
| Background / continuous safety recording, mirror to a second drive | PX | ✓ (tested) |
| Multiple simultaneous multitrack recorders, each to its own drive and format | PX | ✓ (build 58: two drives, same start sample) |
| DSD record, DSD64/128/256, DSF and DSDIFF (DoP from a converter, or modulated from PCM) | PX | ✓ (build 58: DoP bit for bit) |
| Field-recorder workflow: expand a guide clip into its original channels by timecode | PT | ✓ (build 58) |
| Take logger, ratings, comments, CSV; keyboard lock while recording | PX | ✓ |
| Destructive punch | PT | — |

## Editing

| Function | From | Status |
|---|---|---|
| Smart Tool (fade corners, trim edges, select top, move bottom) | PT | ✓ |
| Tools: Range, Grab, Trim, Fade, Split on 1–6 | PT, CB | ✓ |
| Edit modes Slip / Grid / Shuffle / Spot | PT | ✓ |
| Time selection across tracks; delete/cut/copy/split/duplicate on it | PT | ✓ |
| Spot dialog (type exact start in any format) | PT | ✓ |
| Numeric clip start/end/length/offset/gain | PX, CB | ✓ (Inspector) |
| Insert silence / delete time | LV, PT | ✓ |
| Nudge by grid | PT, LV | ✓ |
| Reverse, mute, rename, colour | all | ✓ |
| Every edit applies during playback and recording | all | ✓ (tested, 11–43 ms) |
| Drag & drop from Finder at the drop point | all | ✓ |
| Clip gain line (envelope), drawn on the clip | PT, CB | ✓ (sample-accurate, tested) |
| Take lanes and swipe comping, equal-power comp crossfades | PT, CB, LV | ✓ |
| Heal separation, trim to cursor / selection | PT | ✓ |
| Source–destination 2-, 3- and 4-point editing (overwrite / insert, backtimed, fit) | PX | ✓ (sample-exact, tested) |
| A dropped clip overwrites what it lands on; Command at the drop puts it on a take lane instead; one undo step | PT, PX | ✓ (build 36, tested with the pointer) |
| Click the ruler or the empty timeline while playing: playback carries on from there | PT, LV | ✓ (build 36) |
| Track order by dragging a header or a mixer strip; both views follow; one undo step | all | ✓ (build 36) |
| MIDI editor: a note removed mid-gesture (Cmd+Z during a drag) is let go at once | — | ✓ (build 36, tested) |
| Edit groups: selecting a member selects the others; a selected or dragged clip brings the clips lined up with it | PT, CB | ✓ (build 50, tested) |
| Batch rename: find and replace, prefix, suffix, numbering; the files on disk too, inside the session folder; one undo step | PT | ✓ (build 50: 20 clips and files, saved and reopened) |
| Commit: a track rendered as it plays onto a new track under it; Mute Source optional | PT | ✓ (build 50: nulls against the live source) |
| Scrub tool, Scrub Trim, shuttle on the keypad, Back and Play | PT, PX | ✓ (build 50) |
| Track comments in the track's menu; Duplicate Tracks with options (comment, warp, ARA) | PT | ✓ (build 50) |
| Grid lines: brightness and opacity | PT, LG | ✓ (build 50) |
| Strip silence (Clip > Remove Silence) | PT, CB | ✓ (build 41) |
| Tab to Transient | PT | ✓ (build 50, on the warp markers' attack detector; ten presses, ten markers) |
| Clip groups: move, split, copy and delete as one; saved to the library and inserted in another session, relative positions kept | PT | ✓ (build 51, tested) |
| Clip List window with a filter; Replace Clip keeps position, fades and gain | PT, PX | ✓ (build 51: 200 clips filtered in 0.05 ms) |
| Offline processing with any plug-in (AudioSuite): the clip rendered through it with handles, latency compensated; the original kept; Revert to Unprocessed | PT, PX | ✓ (build 52: exact against the plug-in's gain, undo bit for bit) |
| Source-destination take layout: takes as lanes, a grouped take the source on every mic | PX | ✓ (build 52, tested) |
| Speech-to-Text on the Mac: transcription lane, search across transcripts, Separate Clip by Word | PT | ✓ (build 52: Whisper, Core ML or CPU; tested) |
| Time stretch and pitch per clip (Rubber Band R3, Signalsmith, SoundTouch, varispeed); Opt-drag an edge (TCE) | PT, CB, LV | ✓ |
| Warp markers inside a clip, from the attacks | PT, CB, LV | ✓ (build 14) |
| Quantise audio (one clip's warp markers to the grid) | PT, CB | ✓ (build 14) |
| Beat Detective across several tracks, phase kept | PT | ✓ (build 51: attacks on the grid to the sample, every pair's lag unchanged) |
| ARA 2 editors on clips (Melodyne, VocAlign, SpectraLayers, RX) | PT, LG, CB, PX | ✓ |
| Frequency-coloured waveforms (Comparisonics, WaveColor), the same colours in the Spectral Editor, spectra, meters and plug-ins, and Find Similar Sound | SQ, Samplitude | ✓ (tested) |
| Note-level editing of audio (VariAudio, RipX) | CB, RX | ✓ (Tonkori Notes; every voice of a chord or mix, build 49) |
| Consolidate clips (audio rendered as it plays, MIDI merged) | PT, LV | ✓ (build 49, tested) |

## Fades

| Function | From | Status |
|---|---|---|
| Fade handles on clips, drag live while playing | LV, PT, CB, PX | ✓ |
| Shapes: linear, equal power, S-curve, exponential, dB-linear | PT, CB, PX | ✓ |
| Numeric programming: length, shape parameter, breakpoints (time % : dB) | CB (points), PX (numeric) | ✓ |
| Spline / damped spline / linear interpolation | CB | ✓ |
| Typed spec, e.g. `points damped 25:-12 75:-1` | Tonkori | ✓ |
| Per-clip fades on/off without losing them (F) | LV | ✓ |
| Session auto-fades with length and shape (Shift+F) | CB, PX | ✓ |
| Opt-drag a fade to bend its curve | LV | ✓ |
| Crossfade from a selection across a cut (equal power) | PT | ✓ |
| Fade presets, user presets, "set as auto-fade shape" | CB, PT | ✓ |
| Apply to all selected clips (batch fades) | PT | ✓ |
| Crossfade editor with splice-point offset, pre/centre/post alignment, per-side curves | CB, PX | ✓ |
| Audition crossfade with pre/post-roll | CB | ✓ |

## Mixing and routing

| Function | From | Status |
|---|---|---|
| Channel strips: inserts, pan, fader, peak-hold meter, M/S/R | all | ✓ |
| PanNoir counterpart: Spot Aligner, delay and level from pair spacing, angle, pattern and a stage map, with Learn; Compute Mic Position from a test signal and Neumann directivity presets (PanNoir 2.0) | PX | ✓ (build 51: distances within 1 cm) |
| Master strip with inserts | all | ✓ |
| AU / VST3 hosting, built-in EQ, compressor, reverb, delay, etc. | all | ✓ |
| Mixing and mastering suite, 64-bit: Multiband Dynamics, Imager, Exciter (build 41); Transient Shaper, De-esser (build 43); Dynamic EQ (build 45); Match EQ (build 47) | iZotope Ozone / Neutron, FabFilter | ✓ (tested by measurement) |
| Algorithmic reverb (FDN, per-band decay, freeze) and zero-latency convolution reverb with your own captured spaces | PX, LG, PT (Altiverb) | ✓ (build 33: Reverb, Space, Capture a Space) |
| Sympathetic-string resonance that follows the harmony | — | ✓ (build 33: Halo, Tonkori original) |
| Sympathetic-string resonance that follows the harmony | — | ✓ (build 33: Parhelion, formerly Halo, Tonkori original) |
| One temperature, 0 K to 1,000,000 K, as an effect: freeze, ice, transparent at room temperature, heat, plasma (64-bit throughout) | — | ✓ (Triple Point of specially prepared ocean water, formerly Kelvin; Tonkori original) |
| A microphone simulator built from published data: on-axis response, polar pattern, angle and distance (proximity), tube, FET and transformer stages, self-noise, "recorded with"; 64-bit | (UA Sphere, Antelope Edge, Slate VMS, by other means) | ✓ (Lapidary, Build 65, self-test group 191; `docs/MICS.md`); Build 68: six classics from their makers' sheets, published off-axis lines, the microphones' own switches |
| Plug-in delay compensation, also when bypassed and across sends | all | ✓ (null-tested) |
| Hardware inserts: send and return on hardware channels, the round trip compensated | PT, PX, CB | ✓ (build 52: model tested; to try with an outboard unit) |
| Reference strip: a reference recording A/B with the mix at the monitor, loudness matched | PX (Neumann), CB | ✓ (build 52: B within 0.1 LU of the mix) |
| Out-of-process plug-in scan with validation (open, prepare, process), 4 in parallel | LG (auval), LV, RP | ✓ (crash and hang tested) |
| Plug-in library: AU/VST3 merged, newest version, categories, favourites, hide, recent | LG, PT, LV | ✓ |
| Plug-in search (type and Return), Plug-in Manager, scan new / rescan / retry failed | LV, LG | ✓ |
| Instrument tracks (instrument + MIDI input in one step) | all | ✓ |
| Generic editors for built-in plug-ins; missing plug-ins flagged | all | ✓ (the Tonkori tree on them: build 50) |
| Missing Plug-ins report as plain text | PT | ✓ (build 50) |
| Plug-in crash containment: a faulting plug-in is switched off, the session plays on | (Bitwig sandboxing, by other means) | ✓ (crash-tested in every hosting call, during playback) |
| Crashed-plug-in quarantine, autosave and recovery, crash reports | PT, LV | ✓ |
| Autosave in the background (no pause in playback), twenty timestamped autosaves kept, recovery offers the newest | PT | ✓ (build 36) |
| Crash reports with a readable stack from any thread, the thread's name, the build and commit, the last clicks; freeze reports; symbols published per build | — | ✓ (build 36, deliberate crashes tested) |
| Plug-in windows: the control that opens one closes it; closed editors kept alive (instant, same page on reopen); Reload editor | LG, PX | ✓ (build 36) |
| Inserts on the track header (chips, or an FX menu on short tracks); dot bypasses, name opens and closes the window | PT, LG | ✓ (build 36) |
| Sends (pre/post fader), buses, subgroups, hardware outputs | all | ✓ |
| Group tracks: a folder track that sums its tracks through its own fader; fold, nest | LV, LG | ✓ (build 49, tested) |
| Basic folders: hold, nest and fold tracks without summing; 2,000 basic and 128 routing folders | PT | ✓ (build 50, tested) |
| Mix groups: volume (relative), mute, solo, record arm; Suspend All Groups; Window > Groups | PT, CB | ✓ (build 50, tested) |
| Track Pin, hidden tracks, Track List window | PT | ✓ (build 50, tested) |
| Solo modes: latching, exclusive, momentary, AFL and PFL to a Solo Listen bus; solo, mute and record safe; RecordLock | PT, PX | ✓ (build 50, tested) |
| Automation lanes: device and parameter chooser, the A button folds and unfolds them, read / touch write | PT, PX, CB, LV | ✓ (build 13; redrawn in build 43) |
| Automation latch, write (whole pass) and trim | PT, PX | ✓ (build 50; recorded during playback from build 51, which fixed the engine's per-track mode) |
| Automation snapshots and versions; isolate (a lane no pass writes) | PT, PX | ✓ (build 51: recall identical by value) |
| Automation editing: click the line for a point, drag a segment whole, Option / Option-Command fine moves, typed values, curves, pencil in grid steps | LV, PT | ✓ (build 43, tested with the pointer) |
| Automation shapes in a selection: rise, fall, S-curve, sine, triangle, square, saw, 1 to 8 cycles or one per beat | LV | ✓ (build 43; a square on the volume plays as drawn) |
| Automation moves with its clips (moved or copied; fader and pan across tracks); envelopes drawn over the clips when the lanes are folded, worked there as in a lane | LV, PT, RP | ✓ (build 45, tested with the pointer) |
| A curve stored in the clip itself on any parameter of its track (clip envelope, apart from the track's automation); the clip gain line (build 4) is one for gain | LV | ✓ (build 47: heard, moved, split, saved; worked with the pointer) |
| Classic Console view: long strips with EQ and dynamics modules preloaded (any processor of the roster in either slot), console fader law and caps | PX, PT, CB | ✓ (build 47) |
| Plug-ins in a process of their own: a crash or a hang leaves the session playing; restart with the last settings | RP | ✓ (build 47; same samples as inside, a crash and a hang survived) |
| Mastering Assistant: a chain proposed from the measured mix for a loudness target | LG | ✓ (build 47) |
| Sidechain (key input with its own EQ) on Tonkori's dynamics processors | all | ✓ |
| VCA faders: members scaled exactly in dB, their faders unmoved; automation; delay compensation unchanged | PT, CB | ✓ (build 50, tested) |
| Every track the same object, any routing | RP | M3 (spine) |
| Tonkori Immersive scene: beds and objects with the ADM's metadata, eight speaker layouts (2.0 to 22.2 and 9.1.6), saved with the session | PX, PT, CB | ✓ (build 53) |
| Object renderer (ITU-R BS.2127's object path, within 1e-4 of EAR) and beds by its direct-speakers path, to the speaker bus and your outputs | PX, PT, CB | ✓ (build 53; bounded ADM channels from build 55) |
| Immersive monitor: the output layout edited, each speaker's trim, delay, mute and solo | PX, PT, CB | ✓ (build 53) |
| 3D panner (top, front and side views, snap to speakers, orbit and spin) and the objects' position lanes (read, touch, latch, write, trim) | PT, PX | ✓ (build 54) |
| Binaural monitor: SOFA (AES69) HRTFs, a shipped set, your own imported, latency compensated | PT, LG | ✓ (build 54) |
| Fold-down (BS.775 and documented tables), bass management, speaker solo | PX, PT, CB | ✓ (build 54) |
| ADM BW64 import and export (beds and moving objects) | PX, PT | ✓ (build 55; EAR renders Tonkori's file within −118.8 dB) |
| Loudness on any layout (BS.1770's position weights, up to 24 channels) | PX, PT | ✓ (build 55) |
| Ambisonics: ambiX and FuMa files in and out to third order, ambisonic beds decoded to any layout, the scene to B-format | PT, RP | ✓ (build 55) |
| Immersive stems, one named multichannel BWF per layout from 5.0.2 to 9.1.6 | PT, PX | ✓ (build 55) |
| Dolby Atmos (ADM in Dolby's profile, the Dolby renderer, .atmos files) | PT, PX, CB | — (Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary formats) |
| Control room / monitoring section | CB, PX | M6 |
| Presets in every Tonkori plug-in's window: named, * when changed, < and >, Find a Preset by name, category, description and technique; yours saved, renamed, deleted | PT, LG, iZ | ✓ (build 57, group 115) |
| 907 factory presets on 40 plug-ins, each described and measured against its description; no person's, brand's or platform's name | iZ | ✓ (build 57, groups 115 to 120) |
| Factory chains: 55 whole insert chains by category, added before the fader in one Undo | LG, CB | ✓ (build 57, group 119) |
| Room simulator (size, 21 finishes, covers, microphone pairs, humidity) and an 18-room library written as IR files | AV | ✓ (build 57, group 120) |

## Time, tempo, sync

| Function | From | Status |
|---|---|---|
| Bars, timecode (23.976–30 fps), min:sec, samples displays | all | ✓ |
| Type any position anywhere (counter, Inspector, Spot) | PT, PX | ✓ |
| Tempo and meter | all | ✓ (single tempo) |
| Tempo map, ramps, meter changes (the tempo / metre strip) | all | ✓ (build 14) |
| Video track: MOV, MP4, M4V, MXF, AVI, MKV, WebM; ProRes, DNxHD/HR, H.264, HEVC, MPEG-2, DV and more | PT, CB | ✓ |
| Video export: ProRes Proxy–4444, DNxHR LB–444, H.264/HEVC (VideoToolbox), stream copy | PT, CB | ✓ |
| Video sync offset, thumbnails, video window | PT | ✓ |
| MTC / LTC sync | PT, PX | ✓ chase MTC/LTC, MTC/MMC out, MMC in (build 25) |
| Ableton Link: shared tempo, beat phase, start and stop; off by default | LV, RP, CB | ✓ (build 51: within 0.1 BPM of a Link peer) |
| MIDI clock out: 24 clocks a quarter on the tempo map, Song Position, Start, Continue, Stop | all | ✓ (build 52: each clock within a sample of its time) |

## MIDI and instruments

| Function | From | Status |
|---|---|---|
| MIDI tracks | all | ✓ |
| Piano roll, drum editor, score view, instruments | all | ✓ (build 12; Live 12's editor, docked, build 49) |
| Live 12's MIDI Tools (transform and generate), chance, velocity range, release velocity | LV | ✓ (build 49, tested) |
| Step input, chord names over the notes, note colors by velocity or pitch, lane shapes, velocity frame, poly pressure per note | LG, CB | ✓ (build 49, tested) |
| Capture MIDI (what was played, recording or not; the tempo found from the playing) | LV | ✓ (build 49, tested) |
| Komplete Kontrol S88 MK3 host protocol: transport, banks, knobs, screens | LV, LG, CB | ✓ (build 49; protocol tested, to try on the keyboard) |
| A `.mid` file dropped on a track lands where it was dropped | all | ✓ (build 49, tested) |
| Convert audio to MIDI, onto a new track underneath: a line (alone, or the lead of a band), chords, a twelve-piece kit | LV | ✓ (build 49; heard by networks of its own since Build 82, tested) |
| MPE: per-note pitch bend, pressure and slide passed to plug-ins, recorded into the notes and played back; MIDI files in and out; kept through editing; drawn on the notes | LV, LG, CB | ✓ (build 52, tested; no per-note expression lanes yet) |
| MIDI learn and controller mapping: CC, 14-bit CC, NRPN, pitch bend, notes; pick-up, relative encoders, ranges | all | ✓ (build 52, tested) |
| MusicXML import and export (.musicxml, .mxl): parts, voices, ties, tuplets, percussion, repeats played out | LG, CB | ✓ (build 52: read back note for note; schema-valid) |
| Built-in instruments: plucked strings, struck and bowed bars, plates, bowls and bells, drums, a reed, a choir, a flock of tones (Tonkori Miniatures) | LV, LG | ✓ (Miniatures stage 2, groups 157 to 163, tested) |
| A built-in MIDI note generator before an instrument (Ephemeris: polyrhythms from orbits) | LV | ✓ (Miniatures stage 2, group 164, tested) |
| A melody read from a wavetable's shape: four sequencers, scales, chord following, memory keys (Nomos) | — | ✓ (group 244, tested) |
| Lines in the language of 99 musicians, composers and traditions, 43 of them measured from solos (Nomos) | — | ✓ (group 244, tested) |
| A throat singer, as an instrument and as an effect (Yenisei, Yenisei Mouth) | — | ✓ (group 245, tested) |

## Arrangement and performance

| Function | From | Status |
|---|---|---|
| Live transport (Space returns to insert marker, Shift+Space continues) | LV | ✓ |
| Floating transport window (timecode, bars\|beats or both; locate by typing) | PT, PX, CB | ✓ build 29 |
| Mixer in its own window (another screen), or docked | PT, PX, CB, LV | ✓ build 29 |
| Loop brace, follow playhead, metronome | all | ✓ |
| Clip launcher (Session view) on the same clips | LV | M3 |
| Markers / memory locations, marker list | PT, PX, CB | ✓ |

## Analysis, restoration, decomposition

| Function | From | Status |
|---|---|---|
| Stem separation | LV, RX, PT | ✓ (build 49: Separate Stems, 4 or 6 stems, on the Mac, with purity; a clip of any length, checked against the Mac's memory and disk before it starts; tested) |
| Note decomposition with transparent-until-touched render | RX + Tonkori | ✓ (build 49: Every voice; bit for bit outside edits, tested) |
| Spectral editing | CB (SpectraLayers), RX | M5 |
| Loudness metering: momentary, short-term, integrated, LRA, true peak (EBU R128 / BS.1770-4) | PT, CB, PX | ✓ (EBU 3341/3342 tested) |
| Final Check counterpart: Loudness Check with broadcast and streaming targets, PPM, VU and true peak | PX | ✓ (the live re-render for measurement: build 50, within 0.000 LU of the exported file) |
| Pro meters on every strip: VU (IEC 60268-17), PPM Type I DIN / Nordic, Type II BBC / EBU, K-20/14/12, RMS, digital and true peak; adjustable alignment level | PX, SQ, PT | ✓ (ballistics tested) |
| Meter bridge: VU needles, correlation, goniometer, 1/3-octave spectrum, max peak / true peak | PX, SQ | ✓ |

## Delivery

| Function | From | Status |
|---|---|---|
| Export WAV 32f, or 24/16-bit with TPDF dither | all | ✓ |
| Export WAV / BWF (16, 24, 32, 32f, 64f; description, originator, time reference; RF64), AIFF, CAF, FLAC, ALAC, AAC, MP3, Ogg Vorbis, Opus, to 384 kHz | all | ✓ (build 43; every format read back) |
| Export at another sample rate (44.1 to 192 kHz, 140 dB SRC) | PX, SQ | ✓ (tone error under -120 dB, no aliasing, tested) |
| Several formats and rates from one render pass, each with its metadata | PT, PX | ✓ (build 51: one render, a log, each file read back) |
| Export time selection or whole session | all | ✓ |
| Stem / multitrack / bus export | all | ✓ (stems sum to the mix, tested) |
| All stems in one multichannel file, the channel order in its BWF and iXML metadata | PT | ✓ (build 50: each pair nulls against the stem alone) |
| CD layout on the timeline: tracks, pauses (index 00), index points, ISRC, flags, UPC/EAN, CD-Text; from markers or clips | PX, SQ | ✓ (build 19) |
| Red Book check while you work | PX, SQ | ✓ |
| DDP 2.00 export with MD5 / CRC-32 and PQ sheet, read back and verified | PX, SQ | ✓ (19 reference filesets rebuilt byte for byte) |
| DDP import and verification | PX, SQ | ✓ |
| WAV + cue export of the CD image | SQ | ✓ |
| Audio CD-R burning, disc-at-once, with CD-Text, ISRC, UPC, index points | PX, SQ | ✓ (macOS DiscRecording) |
| AAF / OMF interchange | PT, PX, CB | AAF import and export: build 24; OMF import and export: build 27 (not yet tested in other applications) |
| Video export: ProRes 422 (Proxy to HQ), 4444, 4444 XQ (12-bit through Apple's encoder), DNxHR LB to 444 (MOV, MXF), H.264, HEVC 8 and 10-bit, stream copy; up to 8K | PX, PT, DaVinci | ✓ (build 43, every codec read back) |
| ADM BWF | PX, PT | ✓ (build 55: ADM BW64 import and export, Tonkori Immersive) |
| Convert to Ambisonics: mono or stereo files to ambiX or FuMa, orders 1 to 3, next to the originals or into the session as beds | — | ✓ (build 57, group 121) |
| Loudness Check presets for EBU R 128 and s1, ATSC A/85, ARIB, OP-59, AES TD1004/TD1008; Bus Strip ceilings held as true peak | PX, PT | ✓ (build 57, group 119) |

## Engine (the Pyramix profile)

| Function | From | Status |
|---|---|---|
| 32-bit float end to end, bit-exact unity path (null-tested) | PX | ✓ |
| DSD64/128/256 import as DXD | PX | ✓ (48 kHz-family DSD decodes to 384 kHz from build 58) |
| DSD export, DSD64/128/256, DSF and DSDIFF; an untouched DSD clip's bits copied | PX | ✓ (build 58: same SHA-256) |
| Real-time threads on Core Audio workgroups (MassCore counterpart) | PX | ✓ (nothing more planned; HDX-style DSP hardware is not planned) |
| 64-bit float summing on every bus and the master | PT, LG | ✓ (build 32, tested) |
| Precision policy: float buffers; 64-bit filters, feedback, oscillators, counters, convolution and sums, each choice null-tested at −140 dBFS (docs/PRECISION.md) | — | ✓ (13 Dec, self-test group 128); superseded by the 64-bit engine below |
| 64-bit audio through the whole engine: buffers between processors, faders, sends, returns, buses, the master and every Tonkori processor; 32-bit only at the device and in 32-bit files (docs/PRECISION.md) | PT (mix bus) | ✓ (Build 69, self-test group 193) |
| A loading image: a pastiche of what makes up Tonkori, the tree mark, credits and the loading steps on the azure display | — | ✓ (13 Dec, self-test group 190) |
| Sample-rate conversion on import, 140 dB SRC; best sinc for live-resampled clips | PX, SQ | ✓ (build 32, measured) |
| RME TotalMix FX: record-path check, zero-latency monitoring of armed tracks, control room, session snapshot | — | ✓ (build 32, Global OSC) |
| Bit-exact path verification through the interface (loopback), digital round trip | — | ✓ (build 32) |
| Room correction: speakers measured in the DAW, written into TotalMix FX's Room EQ (bands, delay, level match) | (Sonarworks, Dirac, by other means) | ✓ (build 33, simulated room tested) |
| Calibrated listening level (pink noise, SPL reference), recalled per session | PX, PT (Dolby) | ✓ (build 33) |
| Clock watch: the interface's real sample rate against its nominal one, lock losses, warning at record | — | ✓ (build 33) |
| Headphone mixes from the session into TotalMix submixes, live inputs at zero latency | PT (Cue), CB (Control Room) | ✓ (build 33) |
| 64-bit float through plug-ins that support double precision (32-bit ones isolated at their edges) | RP, CB | ✓ (build 33, engine patch, tested) |
| RAVENNA / AES67 via Merging VAD | PX | ✓ (as Core Audio device) |

## Workflow

| Function | From | Status |
|---|---|---|
| Shortcut sets: Ableton Live (default), Pro Tools, Logic Pro, Pyramix; every key editable | LV, PT, LG, PX | ✓ |
| Menu bar: File, Edit, Clip, Track, Plug-ins, Record, Transport, Markers, View, Window, Help; context menus on clips and tracks | all | ✓ |
| Latency report, loopback measurement, record offset | PX, RP | ✓ |
| Live locate (Home, End, Play from Session Start while playing); nudge by grid, sample, ms, frame, bar | PT, PX | ✓ (build 32) |
| One undo step per gesture | all | ✓ |
| Inspector: everything numeric and typeable | PX, CB | ✓ |
| Every knob and fader: Option-drag in steps of 0.1, Option-Command-drag in 0.01 | — | ✓ (build 43, tested) |
| Double-click a clip (or a piece of a split one): its own gain knob and warp in the Inspector | PX, LV | ✓ (build 43) |
| Color schemes switched in Settings (eight, Auto by the hour or by macOS appearance), each tested for contrast | LV, PX | ✓ (build 35) |
| Track colors of equal lightness, tested for separation (CIELAB ΔE) | — | ✓ (build 35) |
| Bundled interface and numeric type (Instrument Sans, Geist Mono, tabular figures) | — | ✓ (build 35) |
| Master level as a light along the window, with over marks at their place in the session | — | ✓ (build 35) |
| Listen Mode: screen dark but for horizon, history, playhead, timecode | — | ✓ (build 35) |
| Text size (four steps, all windows) and interface zoom | LG, PX | ✓ (build 36) |
| Surface material (Off, Subtle, Present): concrete, washi, reeded glass, lime, larch, charred wood, strata, per scheme | — | ✓ (build 36) |
| Window title: session name, Edited while unsaved; on the Mac the file's icon in the title bar | all | ✓ (build 36) |
| Rename with Opt R: the name selected, ready to type | PT, LG | ✓ (build 36) |
| Track freeze (plug-ins up to the fader; fader, pan and sends live); editing unfreezes; survives relaunch | PT, LG, CB | ✓ (build 37, null-tested) |
| Buffer modes: Tracking / Mixing, from what the device offers; Mixing while monitoring in TotalMix FX | PX (MassCore / Native), PT (Playback Engine) | ✓ (build 37) |
| CPU per plug-in (under each slot) and per track (Power window, heaviest plug-in, Freeze) | LG, CB, RP | ✓ (build 37) |
| Audio files read ahead from memory (6 to 30 s per file, by the Mac's memory) | PX | ✓ (build 37) |
| Cancel (or Esc) on every long job: renders, exports, CD/DDP, AAF/OMF, import conversion, time and pitch; nothing half-written is left | all | ✓ (build 36, the robot presses Cancel) |
| A zoom or scroll while playing pauses Follow until Play | LG, PT | ✓ (build 36) |
| Session templates: Film Scoring, Recording Session, Editing Session, Sound Design, Symphonic Orchestra Recording, Podcast / Dialogue, Mixing, Mastering, and your own | PT, CB, PX | ✓ (build 43) |
| Files dropped into a new session each get a track named for the instrument in the file name | — | ✓ (build 43, tested) |
| Track presets (chain, sends, routing, automation optional) and mixer presets; a shared library of named items | PT, CB | ✓ (build 51: a recalled track nulls against the original) |
| Action list, scripting, macros | RP, CB | M5 |
| Content browser over a global library folder: search, audition, insert where it lies; sessions refer, Save a Copy collects | LV, CB, PT | ✓ (build 52, tested) |
| Window configurations: ten stored layouts of windows, inspector and mixer, each with a command | PT, CB | ✓ (build 52, tested) |
| Cmd-D as Live: Duplicate Track with all plug-ins and automation, clips, time (clipboard untouched) | LV | ✓ (owner's fixes, 13 Dec, tested) |
| Automation on/off per track and Clear from the right-click (strip, header, lane); double-click deletes a node | LV, PT | ✓ (owner's fixes, 13 Dec, tested) |
| Save greyed when clean; Undo back to the saved point is clean; Undo/Redo named | macOS | ✓ (owner's fixes, 13 Dec, tested) |
| Track heights as Live: selected together, Option all, Collapse All | LV | ✓ (owner's fixes, 13 Dec, tested) |
| Tools on first letters (S R G T F C A); trim, fade, cut, menu edits on all selected clips | LV | ✓ (owner's fixes, 13 Dec, tested) |
| About window: the tree, TONKORI, version, credit, copyright and the trademark notice (Tonkori DAW > About Tonkori DAW); trademark owner set once; product names cleared before they enter code (docs/TRADEMARKS.md) | all | ✓ (trademarks, tested: groups 142, 143) |
| Dry/Wet on every effect, 0 to 100%: the dry signal lined up with the effect's latency, ramped, set in the effect's window and automated as a lane (Automation > Dry/Wet Lanes) or a clip envelope | LV, RP | ✓ (14 Dec, self-test group 144) |
| Record one track into another: the input menu lists the session's tracks from Pre FX, Post FX or Post Mixer (MIDI from MIDI tracks); loops greyed and refused | LV | ✓ (Build 66, owner, 15 Dec, tested: group 192) |
