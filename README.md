<img src="resources/icon.png" width="96" alt="Tonkori DAW icon">

# Tonkori DAW

A personal DAW for the Tonkori studio rig. It is not a commercial product.

**Get the app:** open the [latest release](../../releases/latest) and download the **Tonkori-DAW `.zip`**. Double-click it, move **Tonkori DAW** to Applications, and open it once: it installs Tonkori Notes (Audio Unit and VST3) into the Mac's plug-in folders itself, and the shortcut booklet is in **Help → Shortcut Booklet**. It is not signed with an Apple Developer ID, so the first time macOS asks: right-click it and choose **Open**, or go to **System Settings → Privacy & Security** and click **Open Anyway**.

Target: Mac Studio (Apple M1 Max), macOS 13.7.1 (Ventura) and later, Apple Silicon only.

## Thesis

One object model, several views. Every capability comes from a mechanism borrowed from one of five DAWs:

| From | Mechanism | Layer |
|---|---|---|
| Reaper | One uniform track type; any routing; every action scriptable | Spine |
| Pyramix | High-rate engine (to DXD), source–destination editing, immersive buses | Engine |
| Pro Tools | Edit grammar: Shuffle/Slip/Spot/Grid, playlists and comping | Editing |
| Ableton Live | Clip launcher as a second view of the same clips; warp | View |
| RipX | Audio decomposed into editable note objects | Data |

The new idea is **transparent-until-touched decomposition**. The original PCM is always the source of truth. Note objects are a derived layer. The render rule is:

    output = original − (original versions of edited notes) + (resynthesized edited notes)

Untouched audio stays bit-identical, so null tests pass. Artifacts can only appear where something was actually edited.

## Engine: the Pyramix profile

Pyramix processes in 32-bit floating point. MassCore is Merging's Windows real-time scheduler, not a different "sound". On macOS, Tonkori matches the engine's behaviour and goes past it where the arithmetic allows:

- **32-bit float** processing end to end, the same format as Pyramix.
- **64-bit float summing** on every bus and the master (Pro Tools' mix bus has been 64-bit float since HDX; Pyramix sums in 32-bit). Tested: 0.5 + 0.00000001 − 0.5 on three tracks comes out exactly 0.00000001; summed in 32-bit it comes out 0.
- **Sample-rate conversion on import:** a file at another rate than the session's is converted once, with the 140 dB SRC, into the session's audio folder (32-bit float), so playback never resamples (Settings → Audio, on by default). The engine would otherwise resample plain clips live with 4-point Lagrange interpolation. Measured with a 15 kHz tone from 44.1 to 96 kHz, everything but the tone: −6 dB played live, −149 dB converted. Tempo-synced, warped and pitched clips, which must resample live, use the best sinc filter (−142 dB).
- **Recording** as 32-bit float WAV at the device rate, up to 384 kHz / DXD. Takes go in `<Session> Audio/`.
- **Real-time threads joined to Core Audio's audio workgroup** (macOS's mechanism for scheduling helper threads against the device deadline on performance cores), using a spin-based real-time thread pool. This is the counterpart of MassCore's dedicated cores.
- **Unity path:** master at 0 dB (Tracktion defaults to −3 dB), linear pan law (0 dB at centre), no automatic clip fades. An untouched clip renders **bit-identical**.
- **DSD:** DSF and DSDIFF (DSD64/128/256) import as DXD (352.8 kHz float), the way Pyramix edits DSD, and are exported again to DSF or DSDIFF (build 58): the mix is modulated at DXD with a 7th-order modulator, and an untouched DSD clip's own bits are copied. The decoder uses a 48·D-tap Kaiser FIR (≈120 dB stop band, −6 dB at 148 kHz). Group delay is compensated so the decoded audio lines up with the DSD sample-accurately. 100% modulation maps to ±1.0, so SACD 0 dB sits at −6 dBFS.
- **RAVENNA / AES67:** on a Mac this goes through Merging's Virtual Audio Device. Tonkori sees it as a Core Audio device, up to DXD and DSD256 rates.
- **Export:** WAV 32-bit float, or 24/16-bit with TPDF dither.

Two small engine patches live in `patches/`. The first lets each clip supply its own fade length and curve table to the engine's fade node. The second applies the clip gain line in the same node and switches Rubber Band time stretching to its R3 (finer) engine.

`tests/EngineSelfTest.cpp` proves these claims on every build. Its results ship with each release as `selftest.txt`.

## Shortcuts

Four sets: Ableton Live (the default), Pro Tools, Logic Pro and Pyramix. Switch in **Help → Shortcut Set** or **Tonkori DAW → Settings → Shortcuts**, where every key can also be changed. See [docs/SHORTCUTS.md](docs/SHORTCUTS.md).

## Plug-ins

On first launch Tonkori scans every AU and VST3 on the Mac. Each plug-in is opened, prepared and run for one block by a separate helper process, the way Logic validates Audio Units, so a plug-in that crashes or hangs is listed as failed instead of taking Tonkori (or a session) down. Four helpers run at once.

- **One entry per plug-in.** AU and VST3 copies are merged (VST3 is used by default, because Melodyne's ARA mode needs it; switch per plug-in or globally). When several versions are installed, as with Waves shells, only the newest is shown, and Waves Mono/Stereo pairs become one entry.
- **Clear categories:** EQ, Dynamics, Reverb, Delay & Echo, Modulation, Saturation & Colour, Filter, Pitch & Tuning, Stereo & Space, Channel Strip & Console, Amp & Pedal, Restoration, Mastering, Metering & Analysis, Creative & Multi-FX, Utility; instruments as Synth, Sampler, Drums & Beats, Piano & Keys, Guitar & Strings. Right-click any plug-in to change its category, mark it a favourite or hide it.
- **Inserting:** the + slot in the mixer opens Search, Recently used, Favourites, each category, By Vendor and Tonkori's built-ins. **Plug-ins → Insert Plug-in (Cmd Opt B)** opens a search box: type a few letters, press Return.
- **Plug-ins → Plug-in Manager** lists everything with vendor, category, formats, use count and status, and holds Scan for New, Rescan All and Retry Failed. New installs are noticed at launch.
- **Track → New Instrument Track** picks an instrument the same way and routes your MIDI inputs to it.

## Tonkori processors (the Pyramix native set)

Tonkori's own mixing, mastering and metering processors, rebuilt from the Pyramix set. They load like any plug-in (Plug-ins menu, the + slot, **Tonkori Built-in**, and in the categories), are automated, saved in the session, delay-compensated, and can take a key (sidechain) input from another track: the bar at the bottom of their window picks the track.

Every processor has the same top strip: **Bypass** (stays in circuit, so its delay is kept), **In / Out** gain with on/off, **Channels** (switch channels off; they pass through time-aligned), five **quick presets** (click to recall, Cmd-click to store), **Presets** (factory and your own, saved in Application Support/Tonkori DAW/Presets), **Reset**, and window **scale** (100-200 %).

| Tonkori | Pyramix | What it is |
|---|---|---|
| Parametric EQ | Parametric EQ | 4 bands; band 1 can be a low shelf or high-pass, band 4 a high shelf or low-pass, bands 2-3 a bell or notch |
| Graphic EQ | 10 band EQ | 10 octave bands, 31.5 Hz to 16 kHz, +/-24 dB |
| Precision EQ | EqX | 5 bands, each bell, shelf, high/low-pass (6-48 dB/oct), notch or band-pass; Q 0.1-100 |
| Dynamics | Dynamics | gate, expander, two compressors and limiter on one curve, de-esser, peak/RMS, link, look-ahead, key EQ with listen, auto gain |
| Channel Strip | StripTools | 5-band EQ before or after the dynamics; compressor or upward "de-compressor"; expander or upward expander; key from the track or a key input, loudest / mono / one channel, before or after the EQ |
| Bus Strip | BusTools | the same EQ and a look-ahead brick-wall limiter with true-peak detection and program-dependent release (velocity, offset, curve, anticipation); its delay is reported to the session |
| Master Shaper | AnguDion II | last stage of a master: program-dependent compression that keeps the attacks (punch), lifts low-level detail (body), three release behaviours set by Velocity (Smooth, Lively, Manual), M/S width, linked input/output trims, Sub for 5.1 |
| MS Encoder | MS Encoder | L/R to M/S with polarity, level and pan per input, or M/S back to L/R with width; listen to Mid or Side |
| Spot Aligner | PanNoir | places a spot microphone in the main pair's picture: each capsule gets the delay and level it would have heard the source with (pair spacing, angle, pattern; spot position on a stage map; mono or stereo spots; temperature). **Learn**: put the main pair on the key input, play 6 seconds, and the delays are measured from the recording (to a fraction of a sample) and the spot placed |
| Delay | Delay | delay, echo, comb filter or all-pass; time in ms, metres or samples, or a note value at the session tempo; feedback with damping; sample-exact for alignment |
| Flanger | Flanger | sine or triangle sweep, feedback of either polarity, stereo phase, tempo sync, through-zero |
| Loudness Check | Final Check | EBU R128, R128 S1, ATSC A/85, ARIB, OP-59, Netflix, Apple, Spotify / YouTube, Amazon or custom: integrated, short-term, momentary, range, true peak with PASS / HIGH / LOW / OVER; PPM (DIN, Nordic, BBC, EBU), VU, true-peak bars, goniometer, loudness history up to 2 hours, measures only while playing (optional), saves a report |
| Level Meter | VU/Peak meter | peak + VU + their difference (dynamics), or any PPM, K-System, RMS or true-peak scale; 0 VU reference, return speed, peak hold, ranges |
| Phase Scope | Phase Oscilloscope | goniometer (dots or lines) or stereo meter, correlation, any two channels |
| Surround Meter | Surround Meter | bars and a 360-degree level picture by speaker layer (ear, top, bottom), LFE separately, phase of any pair |
| Modulometer | Modulometer | quasi-peak meter with a mechanical needle: return speed, acceleration, 0 dB reference, integration time, refresh rate |
| DC Meter | DC meter | DC offset per channel (1 s, 10 s or since reset) in %, dBFS or 16/24-bit steps; optional 2 Hz DC filter |
| Wordlength Meter | Wordlength meter | the bits actually in use, bit by bit, per channel: 16, 24 or 32-bit float |
| Tone | Tone | alignment sine (1 kHz at -18 or -20 dBFS...), EBU stereo ident, left / right only, opposite polarity |
| Generator | Generator | sine, pulse (band-limited, any width), triangle, sawtooth, DC, white and pink noise (level is RMS), log sweep, and LTC timecode locked to the timeline (24, 25, 29.97 drop / non-drop, 30 fps, start hour) |
| Redither | POW-r redithering | word-length reduction to 24, 20, 18, 16, 14, 12 or 8 bits with TPDF dither and noise shaping (gentle, moderate, strong), auto-black; shows the noise curve. The same redither makes File > Export's 24 and 16-bit files (choose the dither in the export window), so the export is bit-identical to what the Redither plays |
| Reverb | (new) | algorithmic reverb: a 16-line feedback delay network whose decay is set per band (Decay with Low and High decay multipliers and their crossovers), so a hall's lows ring longer and its highs die sooner as in a real room. It cannot run away: each band's loop gain is held below 1. Also Size, Pre-delay, Diffusion, Modulation (slowly moving reads keep long tails from ringing metallic), Early reflections and Late reverb levels, Width, Low and High cut, and Freeze (holds the tail indefinitely). Presets: Concert Hall, Large Hall, Chamber, Studio Room, Plate, Vocal Plate, Drum Room, Cathedral, Ambience, Infinite |
| Space | (new) | convolution reverb with no latency: the first 128 samples of the impulse response are applied directly, the rest by partitioned FFT in growing blocks. Built-in spaces (Concert Hall, Chamber, Studio Room, Plate, Cathedral), any IR file (mono, stereo or true-stereo 4-channel, at any rate), or one you capture yourself (below). Pre-delay, Length, Damping, Early and Late levels, Low and High cut, Width, Reverse |
| Halo | (new) | sympathetic strings: up to 24 tuned strings resonate with whatever passes through, as a piano's open strings do with the pedal down, or a sitar's taraf. Tuning: a key and scale, chosen notes, or **Listen**, which follows the music's harmony and retunes the strings as it changes. Each string is a physical model tuned to within 0.05 cents: Sustain, Brightness, Stiffness (piano-like inharmonicity), Detune (chorus between the courses of a string), Excite tilt, Spread, Duck (the strings get out of the way while the source plays), Tone, Mix. Presets: Piano Pedal, Sitar Halo, Vocal Shimmer, Tuned Drums, Gamelan, Harmonic Drone |

**Build 40: eight more, all 64-bit.** Compressor (key input, look-ahead, automatic make-up, parallel mix), Limiter (true peak, look-ahead, loudness of its output), Echo (tempo or free, ping-pong, filtered repeats, digital or tape), Bridge Compressor (diode bridge), Valve Limiter (variable-mu, six time constants, mid-side), Opto Leveler (light cell), Passive EQ, and Desk (a console channel: filters, four-band EQ, compressor, gate or expander). The last five are Tonkori's own models of published behavior; sources and own decisions are in `docs/RESEARCH-VINTAGE.md`.

**Build 41: the suite begins.** Multiband Dynamics, Imager and Exciter, 64-bit, on one four-band split that sums back flat.

**Build 43: automation you can shape, every format, two more for the suite.** Automation lanes redrawn; drag a segment whole, fine moves with Option, typed values, shapes and grid steps drawn into a selection. Every audio format for export; ProRes 4444 XQ, 12-bit ProRes 4444 from Apple's encoder on the Mac, 8K video. Eight session templates; files dropped in become named tracks. A Transient Shaper and a De-esser, 64-bit, that read the music rather than its level.

**Builds 44 and 45: the tree on every plug-in, and a Dynamic EQ.** All 38 Tonkori processors and Tonkori Notes carry the Tonkori tree. The Dynamic EQ's four bands each have a fixed gain and a part that moves only while the band is loud. (Build 44 was not released; its work is in build 45.)

**Builds 46 and 47: nothing deferred.** (Build 46 was not released: one self-test check failed on the build Mac; its work is in build 47, with plug-ins in their own process gone through again.) View > Classic Console: long strips, each with an EQ and a dynamics module preloaded and switched out (any processor of the roster in either slot), a long fader with a console law (0 dB at three quarters of the travel), caps whose colour says what they control, and the Tonkori badge by the master; the study behind the faders is in `docs/FADER-STUDY.md`. Clip envelopes: right-click a clip > Clip envelope, any parameter of its track, drawn and worked on the clip, going where the clip goes. Plug-ins in a process of their own: right-click an insert > Run in its own process, and a crash or a hang leaves the session playing; the plug-in's window is its helper's, floats over Tonkori and passes on the keys it does not use (Space plays). Match EQ; the mastering Assistant (Assistant > Master…) and fourteen more tools for Claude (a master proposal, clips, sends, tracks and buses, the loop and transport, MIDI notes, export); the Meter Bridge, the MIDI editor and the tool windows in relief. Fixed: an automation lane on a Tonkori processor's parameter now moves the sound, not only the figure.

**Build 48: build 47's crash fixed.** The mastering Assistant's Apply could crash the app a few seconds later: a call made after a delay was made twice when its work opened a progress window that outlasted the delay (fixed in JUCE, `patches/juce`). The app now also runs on a Mac under memory and thread checkers (`.github/workflows/checks-macos.yml`); what they found is fixed: a note played in the MIDI editor kept its track past its session, a few windows kept a plug-in, clip or bus alive, LibAAF read past a value in nearly every AAF, MTC out could repeat or miss its full frames once outputs had been rebuilt often enough, and the meters and scopes read the audio thread's samples without atomics. The LTC chase trims a standing offset by its median against its scatter.

**Build 49: the MIDI editor, stems and every voice.** Group Tracks (Cmd G) and Consolidate (Cmd J). Right-click menus on every surface: clips, track headers, the mixer, and every part of the MIDI editor. A `.mid` file lands where it is dropped; Convert to MIDI finds the notes of a sung or played line and puts them on a new track underneath. The MIDI editor follows Live 12's, docked under the arrangement, with Live's MIDI Tools, chance and velocity range. From Logic, Cubase and Studio One it adds step input, chord names, note colors, lane shapes and a velocity frame. It also has poly pressure per note, Capture MIDI, and the Komplete Kontrol S88 MK3 on Native Instruments' host protocol. Separate Stems (Fast or Best) runs a trained model on the Mac, cleans each stem by what its instrument is, and puts the stems under the track in a group; nothing leaves the Mac. Tonkori Notes > Every voice edits the notes of chords and mixes inside the sound: pitch, level, mute, harmonics. New Session opens a chooser with a card per template.

**Build 50: session, editing and mixing.** Folder tracks: basic folders that hold, nest and fold tracks without summing them, beside build 49's routing folders. Mix groups link volume (relative), mute, solo and record arm; edit groups link selection and edits. VCA faders move their tracks without moving their faders, with automation of their own. Track Pin, hidden tracks and a Track List window. Automation Latch, Write and Trim. Solo modes (Momentary, Exclusive, AFL and PFL to a Solo Listen bus), solo, mute and record safes, RecordLock. A Scrub tool, Scrub Trim, shuttle on the keypad and Back and Play. Commit to a new track; Tab to Transient; Batch Rename with the files on disk; all stems in one multichannel file; loudness measured during a live re-render with no file written; track comments; Duplicate Tracks options; a Missing Plug-ins report; grid-line brightness and opacity. The engine classics' windows carry the Tonkori tree like every other Tonkori plug-in.

**Build 51: libraries, presets and delivery.** One library for named items, inside the session and in a shared folder. Clip groups that move, split, copy and delete as one, saved to the library and inserted in another session. A Clip List window with Replace Clip. Track and mixer presets. Beat Detective across a kit's tracks: every mic cut at the same beats and moved alike, so their phase is kept. Automation snapshots and versions, and isolated lanes that no pass writes. Several export formats and rates from one render pass, each with its metadata. Ableton Link, off by default. PanNoir's Compute Mic Position from a clap, and Neumann directivity presets in Spot Aligner. Automation is recorded while playing again: since November's engine update, every pass had recorded nothing.

**Build 58: recorders and DSD** (built in parallel as Lane B). Record > Recorders runs several multitrack recorders at once, each to its own drive and format, starting with Record on the same sample. DSD is recorded from a converter (DoP) or modulated from PCM, and File > Export > Mix as DSD writes DSD64/128/256 as DSF and DSDIFF, an untouched DSD file coming back byte for byte. Clip > Field Recorder expands a guide clip into its original channels by timecode. 48 kHz-family DSD now imports at 384 kHz.

**64-bit through plug-ins.** Reverb, Space, Halo and the other Tonkori processors that support it run in double precision (64-bit float) end to end. So does any AU or VST3 plug-in that supports double precision. A plug-in that supports only 32-bit gets 32-bit at its own input and output, so nothing else in the chain loses precision.

**Capture a Space** (View menu, or from Space's IR menu) records your own impulse responses: put a loudspeaker where the source would be and one or two microphones where the listener would be. It plays a sine sweep (5, 10 or 20 s, from 15 Hz) and records the room's decay (2 to 12 s). It then deconvolves the recording into an impulse response, saved as a 32-bit float WAV in Music/Tonkori/Impulse Responses, where Space finds it. True stereo measures each of two speakers in turn into both microphones (4 channels).

**Time and pitch, offline** (right-click an audio clip > Time & pitch; Pyramix ZTX Pro): a new length as a percentage, a length in seconds or a tempo change, pitch in semitones and cents, keep formants, quality Good / Better / Best and localisation from 1 (attacks stay sharp) to 5 (sustained tones stay smooth). The whole source is processed once in the background (Rubber Band, offline with a study pass) into the session's "Processed Audio" folder and the clip plays it; **Restore the original audio** undoes it.

**Meter Bridge** (Window menu, Cmd Opt J) shows the master's VU needles, bars, goniometer and spectrum, and now a meter for every track and bus with its peak (click to reset).

The EQ curves are designed "analog-matched": instead of the usual bilinear design, which squeezes everything near the top of the band (a 16 kHz bell at 44.1 kHz comes out 6 dB wrong), each band follows the analog curve to 20 kHz at any sample rate (0.4 dB in that worst case). Bands glide when moved and fade when switched, so nothing clicks. Drag a band's dot on the curve (frequency and gain; right-drag or the wheel for Q, double-click to switch it off); the spectrum is drawn behind.

## CD mastering and delivery (DDP, CD-R)

Lay the CD out on the timeline and deliver it as a DDP fileset for the pressing plant, as one WAV with a cue sheet, or as a CD-R (Pyramix CD-R Support and DDP export).

- **CD strip** (View > Show CD Strip), under the ruler. Double-click to place a track; drag its flag (the start, INDEX 01), the small triangle where its pause begins (INDEX 00), index ticks and END (the end of the disc). Opt-click removes. Right-click: add a track or an index here, the pause before a track (none to 4 s), end the disc here or with the session, tracks from markers or clips, the CD / DDP window. Positions snap to the grid when it's on (hold Shift for CD frames only) and always to CD frames (1/75 s).
- **CD / DDP window** (Window > CD / DDP, Shift Opt Cmd D): UPC/EAN, master ID, the disc's CD-Text (title, performer, songwriter, composer, arranger, message), and a row per track with its start, pause, length, index points, ISRC, PRE / DCP / SCMS flags and CD-Text, all editable (double-click a cell; double-click the number to go there). **Tracks from clips** makes one track per song (clips under 0.5 s apart are one song), starting 0.2 s before the audio, with the silence before it as its pause; **Tracks from markers** uses your markers and their names. The **Red Book check** under the table lists every problem as you work: track 1's 2-second pregap, the 4-second minimum, 99 tracks and indexes, ISRC and UPC format and check digit, the master ID, CD-Text characters and size, the 99:59:74 limit, CD-R capacity.
- **Export DDP**: renders the master, converts it to 44.1 kHz when the session runs at another rate (140 dB conversion), redithers to 16 bits (choose the dither at the bottom of the window; "None" when the master already ends in a 16-bit Redither at 44.1 kHz), and writes a DDP 2.00 fileset: DDPID, DDPMS, the PQ descriptor, CD-Text, IMAGE.DAT, CHECKSUM.MD5 and CHECKSUM.TXT (CRC-32), and a printable **PQ Sheet**. Then it reads the fileset back and checks every checksum and the PQ code.
- **Export WAV + cue**: the same 16-bit image as one WAV with its cue sheet, for other burning software.
- **Burn CD-R** (macOS): disc-at-once with the pauses, index points, ISRC, UPC/EAN and CD-Text, from the session or from a DDP fileset (checked against its checksums first). The Mac's own burn window picks the drive and speed and offers a test burn.
- **Import DDP / Verify DDP**: open a fileset from any mastering tool and check its MD5 / CRC-32 and PQ code. Import puts its audio on a new track at the insert marker and loads its tracks, indexes, ISRC, flags and CD-Text into the CD strip.

The DDP writer is checked against reference filesets made by ddptools' cue2ddp: 19 of them, including CD-Text, 99 tracks and 99 indexes, are rebuilt byte for byte by the self-test.

**Export Mix** can now also convert the sample rate (44.1 to 192 kHz) after the mix, with the same 140 dB converter.

## Video

**File → Import Video** takes MOV, MP4, M4V, MXF, AVI, MKV and WebM (ProRes, DNxHD/HR, H.264, HEVC, MPEG-2, DV, Motion JPEG and others). The video gets its own track with thumbnails above the audio tracks and a separate video window. Its audio can come in as a clip. The picture is shown at the playhead minus the output latency and minus a sync offset you set in **Settings → Latency & sync**.

**File → Export Video** writes ProRes (Proxy, LT, 422, HQ, 4444) or DNxHR (LB, SQ, HQ, HQX, 444) in MOV or MXF with 24- or 32-bit PCM. It can also write H.264 or HEVC through the Mac's hardware encoder, or copy the original picture untouched and replace only the sound. Timecode is written into the file. Decoding and encoding use a static LGPL build of FFmpeg pinned in `deps.lock`.

## Source-destination editing (Pyramix)

Mark **Source In / Out** on the takes (Ctrl 1 / Ctrl 2) and **Destination In / Out** on the master tracks (Ctrl 3 / Ctrl 4), with the tracks selected. While playing, the points land where you are listening. **Ctrl Return** performs the edit with 10 ms crossfades at both splices; **Ctrl Shift Return** inserts instead of overwriting. Any two to four points work: 2-point (source to the end of its material), 3-point (the fourth follows; Source In/Out + Destination Out is backtimed) and 4-point (the source is stretched to fill). After each edit Destination In moves to its end, so a master is assembled take after take. Green S and red D flags on the ruler and zones on the tracks show the points.

## Recording extras (Pyramix)

- **Background recording** (Record menu): every input is written to disk all the time, transport running or not, in one-minute segments, keeping the last 30 minutes (adjustable), optionally mirrored to a second drive. **Capture** turns the last 10 s, 30 s, 1 min or 5 min into clips on the armed tracks, placed where it was played if the transport was running.
- **Punch in/out on the fly (Opt F9)** while playing; playback continues after punch-out.
- **Copy every new take to a second folder** (Background Recording Settings), checked by size.
- **Take notes (Cmd Opt N)** become markers; the **Take Log** lists takes and notes with 1-5 star ratings and comments, and exports CSV.
- **Lock keyboard while recording**: during a take keys do nothing, so a long concert take can't be stopped by a stray key.

## Melodyne and other ARA editors

Tonkori hosts ARA 2 (Celemony's Audio Random Access, through the open ARA SDK pinned in `deps.lock`), as Pro Tools, Logic and Pyramix do. Right-click an audio clip → **Edit with ARA** → Melodyne (or VocAlign, SpectraLayers, RX Spectral Editor, Auto-Tune): the editor opens on that clip and its edits play back in place and are saved with the session. The plug-in must be scanned as VST3 (the default); after updating, Tonkori rechecks the VST3s of ARA vendors once so they are recognised.

## Tonkori Notes (pitch and timing editor, ARA 2)

Tonkori's own note editor, in the spirit of Melodyne, as an ARA 2 plug-in (AU and VST3). It ships inside the app and installs itself into `~/Library/Audio/Plug-Ins` on launch, so Logic, Cubase, Studio One, Reaper, Pyramix and other AU or VST3 hosts can use it too (Pro Tools only loads AAX, so not there). The release also has it as a separate zip.

In Tonkori DAW: right-click an audio clip → **Edit with ARA → Tonkori Notes**. Every note becomes a blob on a piano roll, with its pitch curve drawn through it.

- **Pitch & Time** tool: drag a note up or down (snaps to the scale; hold Option for free cents), sideways to move it in time, or by its edge to lengthen or shorten it. Double-click splits; **M** merges with the next note; arrow keys transpose (Shift = octave).
- **Drift**, **Vibrato**, **Formant**, **Level** tools: drag up or down on notes to keep or straighten slow pitch drift, deepen or remove vibrato, move the formants (timbre) without changing pitch, or change the level.
- **Correct Pitch** pulls notes to the key and scale (with how far and how much drift to straighten); **Quantise Time** pulls note starts to the grid at the session tempo.
- Right-click notes for octave moves, straighten, remove vibrato, merge, reset, or detect again. Undo / Redo in the bar.
- Audio you have not touched plays back bit for bit (checked in every build's self-test); edits render in the background with Rubber Band R3, formant-preserved.
- Hosts can read the notes as ARA content (audio-to-MIDI in hosts that support it).
- Inserted as a normal effect (no ARA) it is a live pitch corrector: key, scale, amount and retune speed.
- **Every voice** (the second mode at the top left; **One voice** is the mode above): the notes of chords, a piano part or a whole mix, each editable inside the sound it sits in. **Find layers (stems)** separates the clip into drums, bass, vocals and other first (when the stem models are on the Mac) and shows each instrument's notes in its colour; each layer can be shown or hidden, and muted in the clip (**M**). Drag a note up or down to move it (semitones; Option for cents); Delete mutes it; double-click puts it back. Every note's harmonics are drawn above it as hairlines, as strong as they are; select one note and its **harmonics panel** opens on the right: its level, and each of its first 24 harmonics, which you can raise or lower (its colour). A moved note keeps its formants and its vibrato. Where no edited note sounds, the clip plays bit for bit. Undo / Redo in the bar; the mode and the edits are saved with the session.

## MIDI editor: piano roll, drums, score

Double-click a MIDI clip (or right-click it → Open in Piano Roll / Drum Editor / Score; Clip → MIDI Editor, Cmd Opt E / D / S). To start from nothing, right-click empty space on a track → **New MIDI clip here**, or **Insert MIDI Clip** (Shift Cmd M).

The editor opens **docked under the arrangement**, as Live's clip view does, fitted to the clip (**Window** pops it out, **Dock** puts it back; Cmd Opt E makes it fill most of the window). Several MIDI clips selected and opened together are edited together (Live's multi-clip editing; N focuses on the one in front).

- **Live 12's keys**: B (draw), E (split), 0 (deactivate), F (fit), K (scale rows), G and Cmd G (probability groups), N (focus), Z and X (fold), +/- (zoom), Page Up/Down, arrows (in-scale transpose with the scale on), Cmd J (join), Cmd Opt J (fit to the time selection), Cmd 1-4 (grid), Cmd U and Cmd Shift U (quantise, quantise settings), Cmd F (Find and Select Notes).
- **The notes panel** on the left: velocity, velocity range and chance of the selection; x2, /2, reverse, invert, legato, group. **Transform** and **Generate** hold Live 12's MIDI Tools: Arpeggiate, Connect, Ornament, Quantize, Recombine, Span, Strum, Time Warp, Velocity Shaper, Chords, Humanize; Rhythm, Seed, Shape, Stacks, Euclidean, each previewed live.
- **Chance and velocity range** (Live 11's probability and deviation): a clip that varies plays a fresh roll each time round.
- **Step input** (Logic, Cubase, Live): press **Step**; each chord you play goes in at the step cursor, a grid step long, and the cursor moves on. Right arrow leaves a rest, or with keys still held makes the notes a step longer; Left goes back, or with keys held takes the notes out.
- **Chord names** over the notes (Cubase, Studio One): every chord the notes make, spelled in the key (Bb in F, A# in E). Click a chord to select its notes; right-click to copy the chords as text.
- **Note colours** (right-click > Note colours): the track's colour by velocity (Live), a velocity scale from blue to red (Cubase, Logic), or a hue for each note name (Cubase).
- **Lanes**: velocity, chance, release velocity, poly pressure (per note, inside each note), modulation, expression, sustain, volume, pan, brightness, breath, pitch bend, channel pressure. The shape button at the lane's left draws freehand, a line, a curve, or a sine, triangle, square or saw (a period every four grid steps; the drag's height is the depth). With notes selected, the velocity lane shows a frame whose handles scale, lift and tilt their velocities (Studio One).
- **Capture MIDI** (Shift Cmd C): what you just played, recording or not, becomes a clip. Into an empty session the tempo comes from your playing and the phrase starts at bar 1; anything played before a pause stays before the clip's start.
- **Komplete Kontrol S88 MK3** (and the other S-series keyboards): its DAW port is found by itself. Play, stop, record, loop, metronome, count-in, quantise, undo and redo; track select, mute, solo and arm, and banks of eight; volume and pan on the knobs; track names, colours, levels and the tempo on the keyboard's screens.

- **Piano roll**: Select, Draw, Erase and Split tools (keys 1-4, B toggles Draw). Double-click or Cmd-click to draw, drag to move (Shift locks direction, Cmd ignores the grid), drag an edge to resize, Opt-drag to duplicate, drag across empty space to select. Arrow keys transpose (Shift = octave) and nudge (Opt = length). Cmd C / X / V / D, Delete, Q quantise, L legato, G glue, Space plays. Click the keyboard to hear a pitch. Notes show their velocity in colour; the key and scale shade the rows; Fold shows only the pitches in use; Ghosts shows the track's other clips. Drag down in the ruler to zoom in, up to zoom out; Cmd-wheel zooms, Opt-wheel changes the row height.
- **Velocity and controller lane** under the notes: velocity, modulation, expression, sustain, volume, pan, brightness, breath, pitch bend, channel pressure. Drag to draw, Shift-drag for a straight line (crescendos, fades), Opt-drag to erase.
- **Drums**: a step grid with General MIDI drum names. Click to add or remove a hit, drag a hit up or down for velocity, drag across steps to paint. Right-click a drum name for patterns: every beat / 1/8 / 1/16, off-beats, backbeat, Euclidean rhythms, humanise, select, clear.
- **Score**: the clip as notation (Bravura music font): treble, bass or grand staff, the session's metre, the key signature from the editor's key, note values, rests, dots, ties over bar lines, beams, accidentals. Click a note to select it.
- **MIDI Tools** (button or right-click): quantise (strength, swing), humanise, legato, fixed lengths, staccato, transpose, snap to scale, invert, velocity (set, offset, compress, expand, crescendo, diminuendo, randomise), reverse, stretch, strum, chords on each note, arpeggiate, chop into rolls, split, glue, clean up, and selection helpers (same pitch, top or bottom voice, every second note, out of scale, loud, soft). Everything is undoable.

## File menu

New Session (a card for each starting point: empty, Tonkori's templates, yours, each saying what it sets up), **New from Template** (Tonkori's and yours), Open Session, Open Recent, **Close Session**; **Save** (Cmd S), **Save As** (Shift Cmd S), **Save a Copy** (keeps you on the original), **Save a Copy with All Audio** (collects every audio file into the copy's folder, for archiving or moving to another Mac), **Save as Template** (tracks, routing, plug-ins, sends, tempo and metre, no clips); **Revert to Saved**, and **Revert to Backup**: every Save keeps the previous version in the session's "Session File Backups" folder (the last 30). **Import**: audio / DSD, MIDI files (one instrument track per MIDI track, with its tempo when the session is empty), video, and tracks from another session (with their clips, plug-ins and automation). **Export**: mix, stems, selected clips as files (each clip as it plays, gain and fades, without track processing), MIDI file (with the tempo map), video, markers as CSV, the clip list as CSV. **Session Info** (length, tempo, metre, tracks, clips, files and their size, backups) and **Reveal Session in Finder**.

**AAF** (from Pro Tools, Media Composer, Premiere, DaVinci Resolve, Nuendo and others): **File → New Session from AAF** makes a session from it, with the AAF's frame rate and start timecode; **File → Import → AAF** adds its tracks to the current session, placed at their timecode (an empty session takes the AAF's timecode instead). Imported: every audio track (volume, pan, mute), clip (position, source offset, length, clip gain, gain automation as the clip gain line, mute), fade and crossfade with its curve type, the markers and the picture file. Embedded media are extracted to WAV beside the session; linked media are found where the AAF says, or by name beside the AAF and in its sub-folders. Clips read from separate mono files (a 5.1 clip from six files) or from one channel of a multichannel file become one playable file. Clips whose media isn't found are still placed, offline, and play once their file is where they expect it. Pro Tools' rendered fades become real fades. Tested against LibAAF's 65 reference files from all four editors: every clip in the session, positions, lengths, offsets and fade lengths to the sample, and all 17 timecode formats from 23.976 to 120 fps, drop-frame and non-drop.

**AAF export** (**File → Export → AAF...**), for Pro Tools, Media Composer, Pyramix, Nuendo and Resolve, written as those applications write it: a composition with a timecode track at the session's rate and start; every clip with its source offset, its fades and crossfades (with their curve type), its clip gain and gain line, and its mute; track levels, pan and mute; and the markers (name, length, colour). Stereo and surround tracks become mono AAF tracks (.L/.R, .A1...), as Pro Tools exchanges them, with the pan law in their levels; clips that overlap without a crossfade go on a second track. The media is written as mono WAV files, bit for bit when the source is already at the export rate, either in a folder beside the AAF or inside it. Media that is missing goes in as offline clips that point to where the file belongs. Tested by reading the AAF back with LibAAF: every clip, fade, gain, mute, marker and the timecode match, and the mix rendered from it nulls against the session's (below -100 dBFS), with linked and with embedded media.

**Session timecode**: each session has its frame rate (23.976, 24, 25, 29.97, 29.97 drop, 30, 30 drop, 47.952, 48, 50, 59.94, 59.94 drop, 60, 60 drop, 100, 119.88, 119.88 drop, 120, 120 drop) and its **start timecode** (01:00:00:00 for picture), in the Inspector's Session panel. Every timecode display and entry uses them; drop-frame is counted the SMPTE way and shown with a semicolon (01:00:00;00).

**OMF** (**File → Import → OMF...**, **File → New Session from OMF...**, **File → Export → OMF...**), for exchange with systems that read OMF and not AAF. OMF Interchange 2.0, built from the published specification and written as Avid's OMF Toolkit 2.1 writes it (its Bento container with 1 KB table-of-contents blocks and reference lists, so readers built on the Toolkit, on REAPER's and Ardour's loader, and on LibreOffice's Bento reader all take it). **Import** reads every audio track and clip (position, source offset, length), fades (OMF's own clip fades and the composition's default fade), crossfades and fades written as dissolves, clip gain and gain lines (gain effects, including Media Composer's nested form), Media Composer's muted clips, track gain and pan effects and the timecode; embedded WAVE and AIFC media is extracted, linked media is found through its locators or by name, and `.L`/`.R` mono pairs are panned left and right. OMF 1.0 files are recognised and refused with a message. **Export** writes the same composition as AAF export does, with what OMF can carry: clips and their source offsets, fades (linear, equal-power and dB-linear map exactly; S-curves go as equal-power), crossfades as dissolves (linear), clip gain and gain lines, the timecode track, and 24-bit WAV media linked or embedded. OMF has no track volume, pan or mute, no markers and no clip mute: tracks come in at unity, muted clips are left out, and the export says what it dropped. Tested: the reader against the OMF Toolkit's own sample file; export read back to the sample (every clip, fade, gain and the 29.97 drop-frame timecode), a null test of the mix rendered from the OMF (−129 dBFS, the float source's rounding to 24-bit), the structure REAPER's and Ardour's loader expects, and 450 damaged files read or refused without a crash. **Not yet tested in another application**: try an OMF from and to Pro Tools or your other systems before relying on it, and prefer AAF wherever the other side reads it.

**Timecode sync** (**Transport → Timecode Sync (MTC, LTC, MMC)...**): the transport **chases** MIDI timecode or LTC from another machine. It cues a little ahead, starts as the timecode reaches it and locks within a few milliseconds of what is heard. It relocates only if it drifts more than a threshold you choose (a frame by default), rides through short dropouts and stops where the timecode stops. An offset can be added to the incoming timecode. **MTC out** follows the session's rate and start, placed to the sample in the engine's MIDI output: 23.976 and 29.97 at their own speed, drop-frame labels, and rates above 30 at their half (50 as 25, 59.94 as 29.97), as editing systems expect. **MMC** goes out as the transport plays, stops, records and locates, and incoming MMC (play, stop, record, locate) drives the transport. **LTC out**: the Generator plug-in's LTC waveform follows the session timecode, at every LTC rate including 23.976 and 30 drop. The status bar shows the chase state and the incoming timecode. Tested: MTC and MMC at all 19 session rates across minute, hour and midnight rollovers, LTC timing within 0.2 ms at every rate, and chasing (with block-quantised starts, clock drift, jitter, dropouts, jumps and stops) holding within 1–3 ms.

Sessions are **.tki** files (Finder shows the extension; double-clicking one opens it in Tonkori DAW). A session from an earlier build (`.tracktionedit`, or saved without an extension) opens as a **.tki** copy beside it; the original is left untouched. A file that isn't a readable session is refused with a message, never opened as an empty session and saved over.

## Stability: what happens when something crashes

- **A plug-in can run in a process of its own** (right-click its insert > Run in its own process; or for every new one, Settings > Audio). If it crashes or hangs, only its helper goes: the session plays on, the insert lets the sound through, and Restart brings it back with its last settings.
- **A plug-in that crashes is switched off, and the session plays on.** Every call into a third-party plug-in (processing audio, loading, saving or restoring its state, preparing, opening its window) runs under a guard. A bad memory access, an abort, a trap or an exception inside the plug-in stops that plug-in only: its track carries on without it (the audio passes through unprocessed), its window closes, its slot reads "(crashed)", and a message says what happened. Its last saved settings stay in the session. The dead plug-in is never called again nor destroyed (it may hold locks); quit and reopen before using it again.
- **Crashed plug-ins are remembered.** Loading one again asks first, and says when and how it crashed.
- **Autosave every minute** (when something changed) to the session's "Session File Backups" folder as "*name* (autosave).tki", never over the session itself. If Tonkori DAW didn't quit normally, the next launch says so, names the last action, offers the autosave when it is newer than the last save (the saved version is kept as a backup), and shows the crash report.
- **Crash reports** go to `~/Library/Logs/Tonkori DAW` (Finder: Go → Go to Folder…): the version, the last 40 actions and the stack. When the crash happened inside a plug-in's own code that the host can't guard (its window drawing, for example), the report names the plug-in, and the next launch sets that plug-in aside.
- **Tested by a robot.** A test mode drives the real app on a virtual audio device: every File menu function in turn (41 checks), and random editing while playing (moving and splitting clips across tracks, inserting, bypassing and removing plug-ins and opening their windows, automation, undo and redo, saving, reopening sessions, exports, DDP). Every build runs both on the build Mac before it is published; the report is attached to the release as robot.txt.

## Tempo map and warp

The **tempo / metre strip** under the ruler (View → Show Tempo Track) shows the tempo as it plays. Click to add a tempo change on the nearest beat, drag a point up or down for the tempo (Shift: hundredths) or sideways to move it, double-click a point to delete it, double-click empty space to type a tempo. Right-click: tempo change here, **time signature change here** (3/4, 6/8, 7/8 ...), ramp to the next change, tempo from the time selection (it is N bars), **tap tempo**.

Audio clips, right-click → **Tempo and warp**:
- **Detect tempo**: finds the clip's tempo and first beat; then set the session to it, set it and line the clip's first beat up with a bar, or make the clip follow the session.
- **Follow the session tempo**: the clip stretches with the session's tempo and its changes (Rubber Band, in real time).
- **Warp markers**: double-click at the bottom of a clip to add one; drag its handle (bottom of the clip) to move that moment in time and the audio between markers stretches; Opt-click a handle to remove it. **Warp markers on the attacks** places one on every hit; **Quantise the warp markers to the grid** (or half way) is audio quantise. The warped audio is rendered with Rubber Band R3 into the session's "Warped Audio" folder; **Clear warp** returns to the original.

## Automation

Right-click a track header → **Automation** → Show volume automation, or pick any parameter: volume, pan, sends and every plug-in parameter (Track → Show Volume Automation, Cmd Opt A, toggles volume on the selected tracks). Each lane sits under its track with its own header: click the name to switch parameter, **+** adds another lane, **x** hides it (the automation keeps playing). The header shows the value at the playhead; an amber dot means the lane has points.

In a lane: click to add a point (on the grid), drag a point to move it (Shift locks direction, Cmd ignores the grid), double-click a point to delete it, Cmd-drag to draw freehand, Opt-drag a segment to curve it. Right-click for fade in / fade out / hold across the time selection, delete points in the selection, thin out points, clear the lane, hide it.

**Transport → Automation Read** turns playback of automation on or off; **Automation Write (Touch)** records whatever you move (faders, pan, plug-in controls) while playing, and lets go when you release.

**Transport → Automation Mode** (build 50): **Read**, **Touch**, **Latch** (from the first touch, the last value is held until Stop), **Write** (the whole pass is written: the lanes you show keep their starting value, the controls you touch their moves) and **Trim** (a move becomes an offset over the lane's own shape, in dB on volume). A pass is one undo step.

## Separate Stems

Right-click an audio clip or track → **Separate Stems...** (also in the Clip and Track menus; Shift Opt Cmd U). The clip becomes its instruments, each on a new track right under it, inside a group named after the clip; the clip is muted, and one Undo brings it all back.

- **Fast**: drums, bass, vocals, other (Demucs v4, Meta AI's model). **Best**: drums, bass, vocals, guitar, piano, other, about five times as long (the four fine-tuned models and the six-source one).
- **Purity** (Off, Light, Standard, Strong): what one stem took from another, cleaned out by how each instrument behaves (drums are hits and noise, bass and voice one pitch at a time). The stems are measured in the stem benchmark; the gain is modest and is reported per stem in the release notes.
- **Residual**: what is left over. The stems and the Residual add up to the clip exactly.
- **Also convert each stem to MIDI**: drums as drums, bass and voice as a melody, guitar, piano and the rest as harmony, each on a MIDI track under its stem.
- The models (84 MB for Fast, about 390 MB for Best) are fetched once, the first time they are needed, and each file is checked against its SHA-256 before it is kept. Nothing is sent anywhere.

## Group tracks and Consolidate

- **Group Tracks** (Cmd G with tracks selected): a group track above them, summing them through its own fader and plug-ins; fold it to see one row with a summary of its tracks' clips. Groups nest; drag tracks in and out. **Ungroup** (Shift Cmd G).
- **Consolidate** (Cmd J): audio clips become one, rendered as they play (gain, fades, before the track's plug-ins and fader), into the session's Audio Files; MIDI clips merge into one. **Heal Separation** is Shift Cmd J.
- **Folder Tracks (Basic)** (Track menu, Ctrl Opt Cmd G; build 50): a basic folder holds, nests and folds tracks without summing them. Each track keeps its own output, the folder carries no audio and has no mixer strip, and its mute and solo act on the tracks inside. A group track is a routing folder. **New Basic Folder** and **New Routing Folder** make empty ones. Sessions hold up to 4,096 tracks (2,000 basic and 128 routing folders are tested).

## Mix groups, edit groups and VCA faders

- **Track → New Mix/Edit Group from Selected Tracks...** (Shift Opt Cmd G). A mix group links the tracks' volume (a fader moved by 3 dB moves the others by 3 dB), mute, solo and record arm, at every button, key and surface; mute safe and record safe still hold. An edit group links selection: selecting a member selects the others, and selecting a clip selects the clips lined up with it, so Delete, Cut, nudges, fades and drags act on all of them.
- **Window → Groups**: each group with its links (on, volume, mute, solo, arm, edit) to switch; right-click a group to select its tracks, add the selected tracks or delete it. **Track → Suspend All Groups** lets each track move on its own until it is off again. Right-click a track → **Leave group**.
- **Track → New VCA from Selected Tracks**: a VCA track whose fader raises or lowers its tracks without moving their own faders, exactly in dB, in playback and in every render. Its automation lane plays through its tracks. Pre-fader sends are untouched; post-fader sends follow. Right-click the VCA → **Add the selected tracks to this VCA**; right-click a track → **Leave** the VCA. Deleting a VCA returns its tracks to their own level.

## Session, editing and mixing (build 50)

- **Pin and hide** (Track → Pin and Hide; right-click a track): pinned tracks stay at the top of the Edit window while the rest scrolls; hidden tracks leave the Edit and Mixer windows and still play and record. **Window → Track List...** (Ctrl Opt Cmd T) shows every track with Show and Pin.
- **Solo modes** (Track → Solo Mode): Latching, Exclusive, Momentary (soloed while held), AFL and PFL (the main mix is left alone; the Solo Listen bus hears the track after or before its fader; **Solo Listen Output...** chooses where it plays). Right-click a track → **Safe and lock**: solo safe, mute safe, record safe, and a lock on its record arm. **Record → RecordLock**: nothing is recorded until it is off.
- **Scrub and shuttle**: the Scrub tool (7) plays the audio under the mouse as you drag, forwards or back; Ctrl while trimming scrubs the edge. **Transport → Shuttle**: Ctrl and the keypad (1, 4, 7 back at 4x, 1x, 1/4x; 3, 6, 9 forward; 5 or Space stops). **Back and Play** (Ctrl keypad 0) backs 2 s and plays.
- **Track → Commit Selected Tracks...**: each track rendered as it plays (clips, plug-ins, automation, fader, pan) onto a new track under it; the source is muted only when you tick Mute Source.
- **Transport → Go To → Tab to Next / Previous Transient** (Ctrl Tab, Ctrl Opt Tab): the edit cursor steps through the selected audio clip's attacks.
- **Clip → Batch Rename...** (Ctrl Shift R): find and replace, prefix, suffix, numbering; optionally the audio files too, inside the session's folder, with every clip following. One Undo puts back names and files.
- **File → Export Stems... → Files: One multichannel file**: the stems side by side in track order, the order written in the file's BWF and iXML metadata.
- **View → Measure Loudness (Live Re-render)...** (Ctrl Opt Cmd U): the loop or the session rendered through the master as an export would be, measured as it comes out (BS.1770), with no file written.
- **Track comments**: right-click a track → **Comment...**. **Duplicate track...** asks whether to copy the comment, the warp settings and the ARA editors. **File → Missing Plug-ins Report...** lists the plug-ins this Mac could not find. **View → Grid Lines**: Dim, Standard or Bright, 25 to 100 %.

## Convert audio to MIDI

Right-click an audio clip → **Convert to MIDI** (also in the Clip menu):

- **Melody**: one voice (vocal, bass, lead line), with the Tonkori Notes pitch tracker.
- **Harmony**: chords and several voices (piano, guitar, pads), by harmonic-sum pitch estimation with note starts placed on the attacks.
- **Drums**: kick (C1), snare (D1) and closed hi-hat (F#1), including hits that sound together.

The notes land on a new track right under the clip, at the same place on the timeline, with an instrument that plays them at once (Tonkori's synth for melody and harmony, a small drum kit for drums). Swap the instrument from the track's plug-ins. Accuracy is measured in every build's self-test.

## Appearance: eight schemes, one measure

**Settings → Appearance** (or **View → Interface Colors**) chooses the scheme. Every row is drawn in its own colors, with its ten track colors and its measured text contrast, so you choose by looking. The change is immediate and remembered.

| Scheme | For | Track colors |
|---|---|---|
| Paper | day | Terre (earth pigments) |
| Concrete | picture work (exact neutral greys, no color cast near video) | Sable (two lightness steps) |
| Glass | day, cool | Ciel |
| Dusk | evening | Terre |
| Larch | evening, warm | Terre |
| Ink | night | Terre |
| Slate | dark by day | Ciel |
| Signal | high contrast | Vif |

**Auto** choices: *by the hour* (Paper from 07:00, Dusk from 17:00, Ink from 21:30, checked every minute), *Paper / Ink* and *Glass / Slate*, which follow macOS light and dark mode. If you had chosen one of the old schemes, Tonkori opens in the nearest new one.

Every scheme is tested in every build: text reaches 7:1 contrast (WCAG AAA), quiet text at least 4.6:1; within a set of track colors all ten have the same lightness (so no track shouts), each is clearly distinct from the others (CIELAB ΔE ≥ 10) and from the record color (ΔE ≥ 25). Vermilion means recording, the top 3 dB of a meter and overs, nothing else.

**Type:** Instrument Sans for the interface, Geist Mono with tabular figures for timecode and numbers, both bundled (SIL Open Font License), so the app looks the same on every Mac.

**Measure:** sizes come from Le Corbusier's Modulor ladders (red 4 6 10 16 27 43 70 113 183 296, blue 8 13 20 33 53 86 140 226 366): track heights 33 / 53 / 86 / 140, track header 226, mixer strip 86, Inspector 296, ruler 53, status bar 27.

**Light, not boxes:** the time selection is a band of light with a lit edge; meters are perforated, the dots lighting in the meter's zones (below −18, to −3, above −3 dBFS) with an exact peak-hold line.

**Skin light:** the 3-pixel line along the top of the window is the master level as light, a 3-second average: ink when quiet, ochre above −18 dBFS. Where the master goes over (above −0.3 dBFS) a vermilion mark stays at that place in the session. Click the line to clear the marks.

**Listen Mode (View → Listen Mode, Ctrl Opt L):** the screen goes dark except for a horizon line, the shape of what has played, the playhead and the timecode, so you listen instead of watching. Transport keys still work. Esc or a click returns.

## Right-click and zoom

Everything answers a right-click: clips (edit, trim, fades, gain, takes, ARA, convert to MIDI, find similar, source-destination), empty space (insert marker, play from here, paste, time-selection edits, new tracks, import, tools, modes, grid, zoom), the ruler (loop, punch, markers, zoom, time format), markers, track headers, take lanes, the video track, mixer strips, plug-in slots, sends, the toolbar and the Inspector. Menu items show their shortcuts.

**Zoom like Ableton:** press in the ruler and drag down to zoom in, up to zoom out; the moment you pressed stays under the mouse, so drag sideways at the same time to steer. A sideways drag on its own still selects time. The mouse wheel or a trackpad pinch over the ruler also zooms.

## Colour waveforms

**View → Waveform Colours**: *Frequency colours* draws the waveform in the colour of what is sounding, as Samplitude's Comparisonics display does (blue sub-bass, magenta bass, red lows, orange low mids, then yellow, green, cyan, white for air); *Pitch colours* follows Sequoia's WaveColor (red low, green mid, blue high, grey for noise). Each file is analysed once in the background. **Clip → Find Similar Sound (Cmd Opt Shift F)** marks every place in the session that sounds like the time selection (or the 300 ms after the insert marker), with a similarity score; **Cmd Opt .** and **Cmd Opt ,** step through them.

## Metering

**Floating mixer and transport.** **View → Show/Hide Mixer (Cmd Opt M)** opens the mixer in its own window: put it on another screen, size it as you like; it reopens where you left it. **View → Dock Mixer in the Main Window** puts it back under the tracks. **View → Floating Transport (Cmd Opt 1, or Cmd and keypad 1)** opens a transport whose counter reads timecode, bars|beats, both at once, or min:sec (click it for the next, right-click to choose, double-click to type a position to go to), with go to start, previous and next bar, stop, play, record, loop and click, the tempo, meter and timecode chase state. Its text grows with the window, to read from across the room. While Tonkori is the active application, these windows, plug-in editors and the other tool windows stay above the main window; when you switch to another application they let it cover them. The keyboard shortcuts work from every window.

Every mixer strip can show any of the professional scales (View → Meter Scale): digital peak, true peak, VU to IEC 60268-17 (300 ms to 99 %, 1.25 % overshoot), PPM Type I (DIN, Nordic) and Type II (BBC, EBU) with their tone-burst and return ballistics, K-20 / K-14 / K-12 and AES17 RMS. The alignment level (0 VU) is −18 dBFS (EBU R68) by default, or −20 (SMPTE), −14, −12, −9. **Window → Meter Bridge (Cmd Opt J)** shows the master on two VU needles, the bar meter in the chosen scale, correlation, a goniometer, a 1/3-octave spectrum and the session's max peak and true peak. The ballistics are checked against the standards' figures in every build's self-test.

## Audio interfaces (RME MADI and others)

Inputs open as mono channels, so a MADIface shows 64 separate inputs (switchable to stereo pairs in **Settings → Audio**). **Settings → Latency & sync** shows what the driver reports (device, safety offset, buffer), the plug-in delay, and a loopback measurement: patch an output to an input with a cable (or TotalMix loopback) and click Measure. Recordings are shifted automatically by the reported latency plus any extra offset found there.

### RME TotalMix FX (View → RME TotalMix FX)

Tonkori talks to TotalMix FX 2.1 or later over its **Global OSC** interface, which addresses every channel directly.

**Setting up TotalMix FX (once):**

1. In TotalMix FX choose **Options → Settings → OSC** and pick a Remote Controller slot. Set it up as follows:
   - **In Use** ticked.
   - **Port incoming** 7004, **Port outgoing** 9004.
   - **Remote Controller Address** 127.0.0.1.
   - **Compatibility (Mode):** Global OSC.
   - Under **Details**, tick **Send changes** and **Send status**.
2. Tick **Options → Enable OSC Control**.
3. In Tonkori, open **View → RME TotalMix FX** and tick **Connect to TotalMix FX**. The window names the interface and its serial number when it answers.

**What the window does:**

- **Record path:** shows what TotalMix does to the channels you record. It flags an output with Loopback on, which records that output's mix instead of the input, together with the output's EQ and dynamics, which are then recorded too. It also flags EQ, Dynamics or Low Cut on an input, which are recorded only if TotalMix's "EQ+D for Record" option is on. "Clean" means the DAW gets the converters' signal untouched.
- **Zero-latency monitoring:** armed tracks are heard through TotalMix's hardware mixer instead of through the DAW. Their inputs are raised in the submix of Main Out (and any Phones you tick). This happens when stopped or recording (Auto Input), or whenever armed. Meanwhile the DAW's own monitoring of those inputs is off, so nothing is heard twice. On disarm, every send goes back to exactly what it was. If TotalMix stops answering, nothing is changed until it answers again.
- **Control room:** Dim, Mono, Speaker B, Talkback, and the Main Out level.
- **This session:** names a TotalMix snapshot that loads when the session opens.
- **Verify Bit-Exact Path:** sends a 24-bit pseudo-random signal out of the DAW on an output you choose (an unused one is picked for you). It goes through TotalMix with Loopback on, at unity with that output's processing off, and back into the DAW, where every sample is compared. The result is either bit-exact, a level difference in dB, or the number of samples that changed (processing, dither or a sample-rate mismatch). It also gives the digital round trip in samples next to what the driver reports. Every TotalMix setting the test touches is put back afterwards.

**Room tab: room correction in TotalMix FX's Room EQ.** The correction runs in the interface's DSP: it costs no CPU, affects only what you hear on Main Out, and is never recorded or exported. Plug a measurement microphone into an input, then choose it as **Microphone** and your monitors as **Speakers (DAW out)**. Put the microphone at your listening position, ear height, pointing at the ceiling. Click **Measure Speakers**: each speaker plays a sine sweep from 10 Hz in turn (Room EQ switched off while measuring, so the bare room is measured). The graph shows each speaker's response; below it are the arrival time and level of each. **Write to Room EQ** sets up to six bell bands per side in TotalMix FX (bands 2 to 7) to cut the room's resonances below **Correct up to** (500 Hz by default). Dips get at most **Max boost**: a dip is usually a cancellation, and boosting it only wastes headroom. The arrivals and levels are matched too: Room EQ's delay holds back the nearer speaker, and its volume calibration lowers the louder one. **House curve** aims for +2 dB at 20 Hz easing to flat at 150 Hz, which most people prefer to a flat line. **Measure Again** measures with the correction on and draws the result over the original. **Room EQ On** switches it on or off for comparison. **Put Back Previous** restores what TotalMix had before the first correction written from Tonkori.

**Room tab: listening level.** Calibrate Main Out once with an SPL meter at the listening position (C-weighted, slow). Click **Pink Noise Left**: band-limited pink noise (500 Hz to 2 kHz, -20 dBFS RMS, as SMPTE RP 200 uses) plays from the left speaker. Type what the meter reads, choose the **Reference** (79, 82, 83 or 85 dB SPL per speaker) and click **Calibrate**. Tonkori then knows which Main Out setting gives the reference. **This session listens at** stores a level with the session (the reference, or so many dB from it), and TotalMix's Main Out goes there whenever the session opens.

**Headphone Mixes tab.** **New Headphone Mix...** asks for the musician's name and their TotalMix output (Phones, or any output pair). It makes a bus called Cue: name with a pre-fader send from every track, starting at each track's fader level. Balance it in the mixer like any send. The bus plays on the DAW output of the same number, so the playback reaches the headphones through TotalMix. When a track is armed, its live input is mixed straight into that output's TotalMix submix at the track's send level plus the bus fader: the musician hears themselves with no latency, and the DAW's own monitoring of that input stays off. Disarming puts the TotalMix submix back exactly as it was. The mixes are part of the session.

**Clock tab: clock watch.** While the audio device runs, Tonkori times the interface's sample clock against the Mac's clock from the time stamps Core Audio puts on every buffer. It says one of four things. The clock is steady (two free-running crystals differ by tens of ppm, so up to 200 ppm is normal). It is off speed (it follows an external clock at the wrong speed: pull-up/down, varispeed, a drifting master). It is at the wrong rate (the MADI or word clock master runs at another sample rate). Or it lost lock (interruptions in the last minute). Starting a recording while it isn't steady shows a warning in the transport. TotalMix FX doesn't report the clock source over OSC, so check its Settings when this warns.

## Milestones

- **M0, walking skeleton** (build 1): arrangement, transport, recording, audio import, AU/VST3 hosting, device settings, session save/load.
- **M0.2** (build 2): Ableton Live 12 key map and menu bar, Pyramix-profile engine, DSD→DXD import, audio export, engine self-test.
- **M1, Edit window** (build 3): new interface (transport/tool bars, ruler, track headers, waveform canvas, Inspector, Mixer); Smart Tool, tools and edit modes; time selections; numeric, programmable fades with live on/off and session auto-fades; crossfades from a selection; Spot; Finder drag-and-drop. All of it works while playing or recording. See [docs/FEATURE-MAP.md](docs/FEATURE-MAP.md).
- **M2, recording and comping** (build 4): take lanes and comping, pre/post-roll, count-in, crossfade editor with splice offset, clip gain line, time stretch and pitch, sends and buses, markers, stem export, LUFS and true-peak metering, video import and export, four shortcut sets, settings window with latency measurement, out-of-process plug-in scanning.
- **M3, build 5:** plug-in section (validated out-of-process scanning, library with categories, favourites, search, manager), instrument tracks, reorganised menus (File, Edit, Clip, Track, Plug-ins, Record, Transport, Markers, View, Window, Help) and context menus.
- **Build 6:** pro metering (VU, PPM, K-System, RMS, true peak, correlation, goniometer, spectrum, meter bridge).
- **Build 7:** Comparisonics / WaveColor waveforms with Find Similar Sound, ARA 2 hosting (Melodyne and others).
- **Build 8:** source-destination editing, background recording with capture and mirror, punch on the fly, take notes and log, keyboard lock, printable shortcut booklet.
- **Build 9:** Tonkori Notes (ARA 2 note editor, AU + VST3, bundled and self-installing; validated with auval and pluginval); convert melody / harmony / drums to MIDI; right-click menus everywhere; Ableton-style ruler zoom; interface colour themes.
- **Build 12:** MIDI editor (piano roll, drum step grid, score), velocity and controller lanes, MIDI tools.
- **Build 13:** automation lanes (volume, pan, sends, plug-in parameters), drawing tools, read and touch write.
- **Build 14:** tempo / metre strip, tempo detection, follow session tempo, warp markers and audio quantise; the full File menu.
- **Build 15:** Tonkori processors, part 1: Parametric, Graphic and Precision EQ, Dynamics, Channel Strip, Bus Strip.
- **Build 16:** part 2: Master Shaper, MS Encoder, Spot Aligner (with Learn), Delay, Flanger.
- **Build 17:** part 3: Loudness Check, Level Meter, Phase Scope, Surround Meter, Modulometer, DC Meter, Wordlength Meter, Tone, Generator (with LTC); every track on the Meter Bridge.
- **Build 18:** Redither (and noise-shaped exports), offline time and pitch.
- **Build 19:** CD mastering: CD strip and CD / DDP window, Red Book check, DDP export (verified) and import, WAV + cue, CD-R burning; sample-rate conversion on export.
- **Build 23:** stability: plug-in crash containment, autosave and recovery, crash reports, plug-in quarantine, .tki sessions, the test robot and the fixes it found (the mixer reading a deleted track, background recording corrupting memory when the audio device restarted, two overlapping new takes, meters reading freed memory, the Take Log outliving its session, Quit during an export freezing the app). AAF import and per-session timecode (all rates to 120 fps, drop-frame, start timecode).
- **Build 24:** AAF export (linked or embedded media). Fixes: a mono clip played 6 dB too loud on both sides when a stereo clip was on the same track (engine); Pro Tools' hard-panned stereo pairs imported 6 dB hot; a muted clip in a Media Composer or Resolve AAF muted every clip after it on its track (LibAAF); 32-bit float media embedded in an AAF imported as noise.
- **Build 25:** timecode sync: chase MTC or LTC, MTC out at every session rate (the engine's generator replaced: it assembled wrong times at minute and hour rollovers and had no 29.97 or drop-frame), MMC out and in, LTC at 23.976 and 30 drop, the Generator's LTC following the session timecode.
- **Build 27:** OMF import and export (OMF 2.0, from the specification; not yet tested in other applications). Builds 24 to 26 produced no release (GitHub had no Mac to build on, and a build-script fix), so build 27 is the first with AAF export and timecode sync too.
- **Build 28:** the OMF reader made safe against damaged files (found by fuzzing it under AddressSanitizer).
- **Build 29:** floating mixer and transport. Fixes: adding an insert from a mixer strip crashed on a Mac with a large plug-in library (a vendor with more than 28 plug-ins made the insert menu split itself forever); the master took only 4 plug-ins and a track 16 (counting its fader, meter and sends), past which inserting silently did nothing (now 24 and 48, and a full chain says so); the engine's Impulse Response never inserted; menu actions held raw pointers to mixer strips, tracks and sessions that could be gone when chosen. Every command in every menu is now run three times while playing (with a clip selected, a time range, nothing), with the mixer strips' inserts on the master and a track, in every build on the build Mac.
- **Build 32:** live transport and nudge (Home, End and Play from Session Start jump while playing; nudge by grid, 1 sample, 1/10/100 ms, 1 frame or 1 bar, on clips, the time selection, or the playhead while playing). RME TotalMix FX over Global OSC: record-path check, zero-latency monitoring of armed tracks, control room, session snapshot, bit-exact loopback test. 64-bit float summing; sample-rate conversion on import (140 dB SRC); best sinc for clips the engine resamples live. Fix: the latency test played and recorded the wrong channels when some of the interface's channels were off.
- **Build 33:** room correction measured in the DAW and written into TotalMix FX's Room EQ (bands, delay, level); calibrated listening level, recalled per session; clock watch; headphone mixes driving TotalMix submixes from the session, with zero-latency live inputs; 64-bit plug-in processing for any plug-in that supports it (engine patch). New processors: Reverb (16-line FDN), Space (zero-latency convolution), Halo (sympathetic strings that follow the harmony), and Capture a Space for your own impulse responses. Fixes: the built-in plug-in menu hid any processor whose category wasn't in the standard list.
- **Build 35:** the design language in code. Eight color schemes and four track-color sets, Auto by the hour or by macOS appearance, a Settings → Appearance page; bundled Instrument Sans and Geist Mono; Modulor measurements; perforated meters; the selection as light; the skin light with over marks; Listen Mode. Each scheme's contrast and each track-color set's lightness and separation are tested in every build.
- **Build 36:** stability first. Fixes: File > Close Session used freed memory (found by running the robots with freed memory poisoned); a plug-in that crashed while its window closed or while it was unloaded took the app down (now contained, engine patch); Save As reloaded every plug-in; the Insert palette, Plug-in Manager and scanner could act on a closed session or a rebuilt list; the track input menu, warp and "Load anyway?" callbacks held objects that could be gone; the MIDI editor kept notes removed mid-drag; autosave paused playback and wrote on the interface's thread; zooming while playing jumped back to the playhead; Play ignored the loop. Built: crash reports with a stack from any thread (Mac and Linux), thread name, build and commit, last clicks; freeze reports; a dSYM with each release; background rolling autosaves; overwrite on drop (Command layers); click to locate while playing; track order by drag; inserts on track headers; one control opens and closes each window; Rename on Opt R; the window title; text size, interface zoom and surface material; Cancel (and Esc) on every render, export, conversion and measurement, leaving no half-written file. Every item has a test: self-test groups 42 and 43, and robot steps driven by real mouse events.
- **Build 37:** power. Freeze (Track menu, track header, mixer strip, Power window): a track's plug-ins up to its fader render once to a 32-bit float file and switch off, its fader, pan and sends stay live; editing its clips unfreezes it; Cancel during the render leaves it live; frozen tracks stay frozen across launches. Buffer modes (Transport menu, Power window): Tracking (lowest latency) and Mixing (the most time per block for plug-ins), chosen from what the device offers; with monitoring in TotalMix FX the Mixing buffer is safe while recording. Each plug-in's share of the audio time, as a line under its slot and in the Power window, which lists every track by CPU with its heaviest plug-in. Audio files read ahead 15 to 30 s from memory on a 16 to 32 GB Mac (the engine's 6 s before), so a slow or external drive stalls nothing. The MADIface Pro's own processing (3-band EQ and reverb/echo in TotalMix FX, no dynamics, no way to run other code) can't take plug-ins off the Mac; it already carries the monitoring, the headphone mixes and the Room EQ.
- **Build 40:** relief (Settings > Appearance > Relief): one light from above, three heights, shadow joints, lit apertures; the mixer as plates with a scribble strip, printed fader scale, lamp meters and a VU needle on the master. Eight processors that render in 64-bit float: Compressor, Limiter (true peak, look-ahead, loudness read-out), Echo, Bridge Compressor, Valve Limiter, Opto Leveler, Passive EQ and Desk; the vintage set's sources and own decisions are in docs/RESEARCH-VINTAGE.md. Fixes: a crash at quit; the limiters' sample counter no longer overflows after 12 hours.
- **Build 41:** Clip > Remove Silence (cuts clips at their silences without touching the files; presets; one undo step). The suite's first three processors, 64-bit, on one flat-summing band split: Multiband Dynamics, Imager, Exciter. AI in the DAW (Window > Assistant): four modes, Off, Local, Advise and Act; Claude through your own Anthropic API key (kept in the keychain); text and numbers only, never audio; changes as a plan to approve, each one undo step; Measure the mix runs on the Mac alone.
- **Build 43:** Automation editing (segments moved whole, fine moves, typed values, shapes and grid steps in a selection, the A button), lanes redrawn in relief. Export to WAV/BWF, AIFF, CAF, FLAC, ALAC, AAC, MP3, Ogg Vorbis and Opus up to 384 kHz. Session templates (eight). Dropped files become tracks named for their instrument. A split clip's own gain and warp in the Inspector, gain as a knob. Option and Option-Command fine steps on every knob. Engine patches 0011 and 0012 (more stray undo steps after a save); a file that reappears at its path is read again on import. Video formats (brief 3.2): ProRes 4444 XQ; ProRes 4444 and 4444 XQ at 12 bits through Apple's encoder where the Mac offers it (10 through FFmpeg's elsewhere); 8K (7680 wide); DNxHR 444 and HEVC 10-bit tested; profiles named in a video's description. The suite: Transient Shaper and De-esser, each with a three-second trace of the gain it applies.
- **Build 44:** The Tonkori tree on every Tonkori plug-in (the 38 processors' headers and Tonkori Notes). Dynamic EQ: four bands (bell or shelf), each a fixed gain and a moving part over a threshold; bells move as true bells, shelves as real shelves; no ripple on bass.
- **Build 45:** One installer (`.pkg`) for the app, Tonkori Notes, the booklet and the build's reports, run and checked on the build machine. Automation moves with its clips (Transport > Automation Moves with Clips) and shows on them when the lanes are folded (Transport > Envelopes on Clips), worked there as in a lane. The arrows, Home, End, Return and Esc are no longer the macOS menu bar's own keys, so they work in a Save dialog's name box and in a plug-in's text field. With the loop on, Play starts at a click inside the loop.
- **Build 47** (build 46 was not released: one self-test check failed on the build Mac, where the self-test, as its own plug-in helper, left as soon as it had connected): Everything left from build 43's list: the Classic Console (long strips, preloaded EQ and dynamics modules, the Tonkori fader and its law), clip envelopes on any parameter, plug-ins in a process of their own, Match EQ, the mastering Assistant and more tools for Claude, the Meter Bridge, MIDI editor and tool windows in relief, the LTC chase fine trim. Fixed: Tonkori processors now follow parameters set from the engine's side (automation, the Assistant). Plug-ins in their own process, gone through again for the Mac: a helper's window goes with the insert's editor, floats over Tonkori and passes on its unused keys; a crash ends the helper at once and Restart brings back what was set since the last save; a hung helper is ended; a helper leaves when Tonkori is gone; long messages go through files; a block may take its time while the host renders; an Apple Audio Unit is hosted in a helper on the build Mac, by the self-test and through the app.
- **Build 48:** build 47's crash after the Assistant's Apply fixed (in JUCE: a delayed call is no longer made twice when its work runs a progress window); memory and thread checks on a Mac, and what they found fixed (the MIDI editor's audition kept its track, windows kept plug-ins and clips alive, LibAAF read past a value, MTC out's state per output, display rings shared without atomics); the LTC chase's fine trim by median and scatter; a helper that dies at once is reported at once.
- **Build 49:** Group Tracks and Consolidate; right-click menus everywhere; `.mid` drops and Convert to MIDI fixed; the MIDI editor on Live 12's, with step input, chord names, note colors, lane shapes, the velocity frame, poly pressure, Capture MIDI and the Komplete Kontrol S88 MK3; Separate Stems with purity; Tonkori Notes > Every voice; the New Session chooser.
- **Build 50:** basic folder tracks; mix groups, edit groups and VCA faders; Track Pin, hidden tracks and the Track List; automation Latch, Write and Trim; solo modes, safes and RecordLock; Scrub, Scrub Trim, shuttle and Back and Play; Commit; Tab to Transient; Batch Rename; one multichannel stem file; loudness by live re-render; track comments; Duplicate Tracks options; Missing Plug-ins report; grid lines; the Tonkori tree on the engine classics' windows; a check that no key does two things.
- **Build 51:** the library layer; clip groups; the Clip List and Replace Clip; track and mixer presets; Beat Detective across tracks; automation snapshots, versions and isolate; several formats from one render; Ableton Link; Compute Spot Mic Positions and Neumann directivity presets; automation recorded during playback again; Cancel during Separate Stems at once.
- **Build 58** (Lane B): Record > Recorders (several multitrack recorders at once, each to its own drive and format, starting with Record on the same sample); DSD record (DoP or modulated from PCM) and File > Export > Mix as DSD at DSD64/128/256 as DSF and DSDIFF, an untouched DSD file coming back byte for byte; the field-recorder workflow (Clip > Field Recorder); 48 kHz-family DSD import fixed.
- **Next:** the seven defaults and Build 51's conditional rows (52), Tonkori Immersive, Tonkori's own bed and object system on open standards (ITU-R BS.2051, BS.2076, BS.2088 and BS.2127, AES69 SOFA, ambiX; 53 to 55), control surfaces (56), video (57), interchange (59), scripting (60), music tools (61) and collaboration (62). Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary formats.
- **M3, launcher:** clip-grid view on the same clips.
- **M4, decomposition:** stem separation, note objects, the transparent render rule (built in build 49).
- **M5, scripting:** action list and a script console.
- **M6, delivery:** ADM/immersive buses, stem delivery, AAF.

## Build

Fully automated on GitHub's Apple Silicon machines (`.github/workflows/build-macos.yml`). Changes reach `main` only through pull requests. Each pull request is built and tested by the **self-tests** check (the app, the engine self-test and the robots), and that check must pass before it can be merged. The app is attached to the run: open the pull request, click **Checks**, then the run, and download **Tonkori-DAW-app** under Artifacts. Each merge into `main` builds again and publishes a release. Builds are numbered by the release notes they carry (`docs/RELEASE-NOTES.md` points to the current build's), with the CI run number beside it: Tonkori-DAW-app-build51-run62, Tonkori DAW 0.5.0, Build 51 (run 62).

The app icon and toolbar mark are the Tree Mountain Studios tree.

Built on [Tracktion Engine](https://github.com/Tracktion/tracktion_engine) (GPLv3) and [JUCE](https://juce.com) (AGPLv3), pinned in `deps.lock`, with [Rubber Band](https://breakfastquay.com/rubberband/) (GPL) for time stretching, [FFmpeg](https://ffmpeg.org) (LGPL build) for video, [LibAAF](https://github.com/agfline/LibAAF) (GPL-2.0-or-later) for reading AAF files (with one fix, in `patches/libaaf`) and [Ableton Link](https://github.com/Ableton/link) (GPL-2.0-or-later, with standalone Asio under the Boost Software License) for Transport > Ableton Link; LibAAF's reference AAFs test the import, and it reads back every AAF Tonkori writes in the tests. The AAF class model Tonkori writes is generated from [pyaaf2](https://github.com/markreidvfx/pyaaf2) (MIT) by `tools/aaf_model_gen.py`. OMF is written from Avid's OMF Interchange Specification 2.1, with the Bento container layout taken from the OMF Toolkit's own output (a sample file from the AAF SDK's OMF converter tests, used in local testing and not included) and checked against the readers in Ardour's `tools/omf` (REAPER-derived) and LibreOffice's Bento code (consulted, not included). `tests/fixtures/ddp` holds reference DDP filesets from the ddp-reverse-eng project (MIT, licence included). `src/vendor/tracktion_examples` holds Tracktion's example UI code (GPLv3). It serves as the M0 arrangement view and will be replaced.
