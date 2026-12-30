# The File menu

The File menu makes, opens, saves, imports, exports and delivers sessions. This chapter describes every command in it, in the order of the menu, with every field of every dialog.

<figure class="wide" data-shot="win-menu-file"><figcaption>The File menu, as the app draws it.</figcaption></figure>

<div data-ref="keyset"></div>

## What is true of all of them

- **A session is one file and its folder.** The session file ends in `.tki`. Beside it the app keeps an audio folder for recordings and converted files, and "Session File Backups".
- **Dialogs open where the work is.** A save or export dialog starts in the session's own folder. With no session file yet, it starts in the last folder you used, then in Music's Sessions or Exports folder.
- **Exports are named after the session file.** The title written inside the file is the name you type in the dialog.
- **Everything long can be cancelled.** Each render, conversion, export and measurement has its own progress window with **Cancel**, and [[Esc]] does the same. A cancelled job deletes its unfinished file.
- **Exports go through the master.** The mix is rendered in 32-bit float through the master bus at the session's rate. A shorter word length is made last, by the same redither as the Redither processor.
- **AFL and PFL are never in a file.** The Solo Listen bus is left out of every export.
- **The result is said in the status bar.** What was written, how many files, and for a mix its loudness.

## Starting and opening

### {{File > New Session}}

<figure data-shot="ask-new-session"><figcaption>New Session: start empty, from a template, or from one of yours.</figcaption></figure>

Opens the **New Session** chooser: a card for each thing you can start from. Each card says what it sets up, so you choose by looking.

| Group | Cards |
|---|---|
| Start | **Empty session**: nothing set up, 120 bpm, 4/4 |
| Tonkori's templates | The eight below. Each card shows its number of tracks and buses, its tempo, its timecode rate and its meter reference |
| Your templates | The templates you saved with Save as Template, with the date of each |

Click a card, or move with the arrow keys. Double-click it, press Return, or click **Choose File...** to go on. Then name the session and choose its folder. The chooser remembers the card you used last.

| Template | Timecode | Meters at | What it sets up |
|---|---|---|---|
| Film Scoring | 24, from 01:00:00:00 | −20 dBFS | Stems by section (strings, brass, woodwinds, percussion, keys and harp, synths, choir), each instrument sent to a Space reverb between −12 and −18 dB; click, production audio and temp score tracks; reels marked 1M1, 1M2, 1M3 and 2M1; a limiter at −2 dBTP on the master |
| Recording Session | 30 | −18 dBFS | Twenty-four tracks on the interface's first 24 inputs, named and coloured by family (drums 1 to 12, bass 13 and 14, guitars 15 to 17, keys 18 and 19, vocals 20 to 22, talkback 23, spare 24); two headphone mixes, Cue 1 and Cue 2, on outputs 2 and 3; a reverb for the singer |
| Editing Session | 25 | −18 dBFS | Destination L and R and Source L and R, in that order, for source-destination editing |
| Sound Design | 24, from 01:00:00:00 | −20 dBFS | Ambience, Foley, effects and design stems; a Space, an Echo and a tape Echo on returns; tracks for feet, props, hard effects, whooshes and sub |
| Symphonic Orchestra Recording | 25 | −20 dBFS | Decca tree on inputs 1 to 3, outriggers 4 and 5, spots by section 6 to 21, soloist 22, hall 23 and 24, into six stems by pickup |
| Podcast / Dialogue | 30 | −18 dBFS | Host, two guests and a remote guest, each through the Desk with "Desk Dialogue Clean-Up"; a voices bus with glue compression; music and effects; the master limited at −1 dBTP |
| Mixing | 30 | −18 dBFS | Drums, bass, guitars, keys and vocals into buses with Desk presets on the channels; Room, Hall and Echo returns; a Valve Limiter and a Limiter on the master |
| Mastering | 30 | −14 dBFS | The master on one track; two reference tracks routed past the chain; Passive EQ, Multiband, Imager and a −1 dBTP Limiter on the master |

> **Note** The session you leave is saved first. The new one is saved as soon as it is made.

### {{File > New from Template}}

<figure data-shot="win-menu-file--new-from-template"><figcaption>File › New from Template.</figcaption></figure>

The same templates as a submenu, for going straight to one. Tonkori's eight come first, then **Yours**. You name the new session in the next dialog.

**Show Templates Folder**, at the bottom, opens the folder your templates are kept in. To delete or rename a template, delete or rename its file there.

### {{File > Open Session...}}

Opens a session file. The session you are in is saved first.

If a session cannot be read, the app says why: it does not exist, it is empty, it is damaged, or it is not a session file. You stay in the session you were in.

If a progress window is up, the session opens when that job has finished.

You can also double-click a `.tki` in the Finder.

### {{File > New Session from AAF...}}

Makes a new session from an AAF: a mix session from picture editorial, or a session from another workstation. The session takes its name from the AAF's composition, its frame rate and its start timecode.

1. Choose the AAF. The dialog remembers the last folder.
2. The file is read and its media extracted, with Cancel.
3. A report opens. It says who made the AAF, what came in, the timecode, the picture file if there is one, where the media was written, which files were not found, and notes on anything that could not be carried over.

Extracted media goes into "*name* (AAF media)" beside the session. Linked media is looked for where the AAF says, then by name beside the AAF and in its sub-folders. A clip whose file is missing is placed offline.

What comes in, clip by clip, is in [AAF, OMF and timecode](#interchange--what-comes-in).

### {{File > New Session from OMF...}}

The same, from an OMF 2.0 file. OMF carries no track levels, pan, mutes or markers, so tracks arrive at unity. An OMF 1.0 file is refused with a message.

### {{File > Open Recent}}

<figure data-shot="win-menu-file--open-recent"><figcaption>File › Open Recent.</figcaption></figure>

The last 12 sessions you opened or saved, newest first, each with its folder's name. A session whose file is gone is not listed. **Clear List** empties the list and touches no session.

### {{File > Close Session}}

Saves the session, then opens a new, empty one named "Untitled" in the Sessions folder. The status bar says which session was closed.

## Saving

### {{File > Save}}

Writes the session to its own file. The version that was there is first copied into "Session File Backups" with the date and time in its name. The last 30 are kept.

Save is dimmed when nothing has changed since the last save, and the word "Edited" in the window's title goes. Undoing back to the saved state makes the session clean again.

### {{File > Save As...}}

Writes the session under another name or in another folder, and goes on working in that one. The first file stays as it was.

The audio is not copied. If you save into another folder, the new session points to the audio where it is. To take the audio along, use Save a Copy with All Audio.

If the file cannot be written, a message says so and you are still working on the original.

### {{File > Save a Copy...}}

Writes a copy and leaves you in the original. The dialog offers "*name* copy". The copy points to the same audio files. Use it to put a version aside before a risky change.

### {{File > Save a Copy with All Audio...}}

Collects the session: makes a folder with the name you type, puts a copy of the session in it, and copies every audio file the session uses into "Audio Files" beside it. The copy points to those files, so the folder can go to another disk or another studio.

- A file used by several clips is copied once.
- Two different files with the same name are both kept: the second gets a number.
- When it is done, the folder opens in the Finder, and the status bar says how many files were copied.

You go on working in the original.

### {{File > Save as Template...}}

<figure data-shot="ask-save-as-template"><figcaption>Save as Template.</figcaption></figure>

Keeps the session as a template: tracks, routing, plug-ins, sends, tempo and metre. Clips are left out.

| Field | What it is |
|---|---|
| Name | The template's name in the New Session chooser and in New from Template |

### {{File > Revert to Saved}}

Goes back to the last saved version, after a question. Changes since then are lost, and Undo cannot bring them back.

### {{File > Revert to Backup}}

<figure data-shot="win-menu-file--revert-to-backup"><figcaption>File › Revert to Backup.</figcaption></figure>

Goes back to an earlier version. The submenu lists:

- up to 20 saved versions, by date and time;
- **Autosaves**: up to 12 of the autosaves made each minute while you work.

Choose one and confirm. The session as it is now is saved and kept as a backup first, so you can come back to it. **Show Backups Folder** opens the folder.

## Import

<figure data-shot="win-menu-file--import"><figcaption>File › Import.</figcaption></figure>

### {{File > Import > Import Audio / DSD...}}

Places an audio file on the selected track at the insert marker. With no track selected, a new track is made. Dropping files from the Finder does the same, at the place you drop them.

**What it reads:** WAV, Broadcast WAV, RF64 and BW64, W64, AIFF, CAF, FLAC, ALAC, AAC and other M4A files, MP3, Ogg Vorbis, Opus, and DSD (DSF and DSDIFF).

**What happens to the file:**

| The file is | What the app does |
|---|---|
| At the session's rate | Plays it as it is, bit for bit. Nothing is copied |
| At another rate | Converts it once with the 140 dB sample-rate converter to a 32-bit float WAV in the session's audio folder, with the new rate in its name |
| A format the engine does not open itself (Opus, BW64, 64-bit float WAV and others) | Converts it once to a 32-bit float WAV at its own rate |
| DSD | Converts it to DXD (352.8 kHz, 32-bit float). The clip remembers its DSD file, so Export Mix as DSD can copy the untouched bits |

Cancelling a conversion cancels the import: nothing is placed.

**Loops.** A file whose name gives its tempo with the letters "bpm" ("Drums_96_BPM.wav", "bpm 100 shaker.wav", "120bpm bass.wav"), or that carries its own loop data, comes in following the session's tempo, stretched to fit. A number alone ("Take 96.wav") means nothing: the file plays as it was recorded. To change it, see [Tempo and warp](#tempo).

> **Note** To place files at their own rate and hear them resampled live, turn off "Convert files at another sample rate on import" in {{Settings > Audio}}. Plain clips sound better converted.

### {{File > Import > Import MIDI File...}}

Reads a Standard MIDI File (`.mid`, `.midi`, `.smf`). Each track of the file becomes a track of the session, with the file's track name and Tonkori's synth to play it. The notes start at the insert marker.

If the session has no clips yet, the file's tempo map comes too. If it has, the session's tempo stays.

### {{File > Import > Import MusicXML...}}

Reads a score from a notation program: `.musicxml`, `.mxl` (compressed) or `.xml`. Each part becomes a MIDI track with Tonkori's synth, at the insert marker. An empty session also takes the score's tempo and metres. The status bar sums up what came in, and what the score held that has no place here.

### {{File > Import > Import Video...}}

Puts a picture on the video track. The dialog shows the file's size, rate and codec.

| Field | Choices |
|---|---|
| Where | At session start (0), or at the insert marker |
| Sound | Picture only; one track for each stream; left and right in stereo with the other channels in mono; or a mono track for each channel |

Each stream becomes one WAV at the session's rate, with every channel as it is in the movie. The tracks play their channels of that file. A movie with more than two channels, 5.1 for example, is set to left and right in stereo and the others in mono: "L R", "C", "LFE", "Ls", "Rs". Each is panned to its own side at the level it has in the movie. C and LFE play from both sides, 3 dB lower in each.

A 5.1 stream on one track keeps its six channels, but a stereo output plays only the first two. To hear them all, split the clip with {{Clip > Split Channels}}, or make the track a bed.

Channels the movie does not name go by number. The picture and its tracks are one undo step. Cancelling the audio extraction keeps the picture. The session has one main picture: importing another replaces it. For more, see {{Window > Video Tracks}} and [Video](#video).

### {{File > Import > Import Tracks from Session...}}

Brings every track of another Tonkori session into this one, after the last track, with clips, plug-ins, sends and automation. The clips point to the other session's audio files where they are. The other session is not changed.

### {{File > Import > Import AAF...}}

Adds an AAF to the session you are in.

- In an empty session, the session takes the AAF's frame rate and start timecode.
- In a session with clips, the session keeps its own, and the AAF lands where its timecode falls. A reel that starts at 01:00:00:00 in a session that starts at 01:00:00:00 lands at zero.

The import is one undo step. The report is the same as for New Session from AAF.

### {{File > Import > Import OMF...}}

The same, for an OMF 2.0 file.

### {{File > Import > Import CMX EDL...}}

Reads the sound of an edit decision list in the CMX 3600 form, `.edl`. Each channel of the list becomes a track, with its cuts, its fades and its crossfades. A list does not say its frame rate, so it is read at the session's.

The media is looked for beside the list and in the folders under it. A clip whose file is not found is placed all the same, offline.

### {{File > Import > Import XML Timeline (FCPXML, XMEML)...}}

Reads a timeline that a picture editor wrote as XML, in either of its two forms. Tracks, clips, fades, crossfades, levels and markers come in.

### {{File > Import > Import AES31 ADL...}}

Reads an audio decision list, `.adl`, to the sample.

### {{File > Import > Import ADM BW64...}}

Reads an ADM Broadcast Wave file (`.wav` or `.bw64`) into [Tonkori Immersive](#immersive): its beds and objects become tracks with their positions and movement, at the insert marker. The status bar says how many tracks came in, and lists anything the file holds that is not carried over.

### {{File > Import > Import B-format (ambiX or FuMa)...}}

Reads an ambisonic recording of order 1 to 3, as ambiX (`.wav`) or FuMa (`.amb`), and makes it an ambisonic bed, decoded to the session's speaker layout. A recording of more than a minute and a half is read behind a progress window, with **Cancel**.

### {{File > Import > Import DDP Image...}}

Reads a DDP fileset back into the session. Choose its folder, or its DDPMS file.

1. The fileset is read and its checksums are verified.
2. A window shows the disc: its tracks and length, whether every file verifies, and any warnings.
3. **Import** puts the audio on a new track at the insert marker, and sets the CD layout from the fileset's PQ code: track starts, pauses, index points, ISRC, flags, UPC and CD-Text. An existing CD layout is replaced.

## Export

<figure data-shot="win-menu-file--export"><figcaption>File › Export.</figcaption></figure>

### {{File > Export > Export Mix...}}

Renders the mix to one file.

<figure class="wide" data-shot="ask-export-mix"><figcaption>Export Mix.</figcaption></figure>

| Field | Choices | What it does |
|---|---|---|
| Format | WAV (BWF), AIFF, CAF, FLAC, Apple Lossless (ALAC), AAC, MP3, Ogg Vorbis, Opus | The file's format. Only formats this build can write are listed |
| Resolution | WAV, AIFF and CAF: 24-bit, 16-bit, 32-bit, 32-bit float, 64-bit float. FLAC and ALAC: 24-bit, 16-bit. AAC, MP3 and Vorbis: 128, 192, 256 or 320 kb/s. Opus: 96, 128, 192 or 256 kb/s | Word length for lossless formats, bit rate for the others |
| Dither (16 and 24-bit) | None (truncate), TPDF flat, Noise-shaped: gentle, moderate or strong, Rectangular (RPDF) | Used only when the file is 16 or 24-bit. TPDF flat is the default |
| Range | Time selection, Whole session | Time selection is offered when there is one |
| Sample rate | Session rate, 44.1, 48, 88.2, 96, 176.4, 192, 352.8 (DXD), 384 kHz | Converted after the mix by the 140 dB converter. AAC, MP3 and Vorbis are written at 44.1 or 48 kHz, Opus at 48 |

**Choose File...** goes on to the name and folder. The dialog remembers your format, resolution, dither and rate.

What is written with the audio: the title (the name you type), the session as the description, and in a WAV the Broadcast Wave time reference, counted from the session's start timecode. A file spotted by its time stamp in another workstation lands where it played here.

When the file is written it is measured, and the status bar shows its loudness, range and true peak. Cancelling the measurement keeps the file.

> **Caution** Choose 24-bit with TPDF for a mix that will be mastered, or 32-bit float to pass it on untouched. Use 16-bit with noise shaping only for a file nobody will process again.

### {{File > Export > Export Mix in Several Formats...}}

<figure data-shot="ask-export-mix-in-several-formats"><figcaption>Export Mix in Several Formats, with two formats in the list.</figcaption></figure>

One render, several files. Each row is a file: its format, its resolution or bit rate, and its sample rate.

| Control | What it does |
|---|---|
| A row | Format, resolution, sample rate. The button at its end removes it |
| + Add a format | Adds a row: WAV, 24-bit, session rate |
| Dither (16 and 24-bit) | The dither for every 16 and 24-bit file |
| Range | Time selection, or whole session |

It opens with three rows: WAV 24-bit 96 kHz, WAV 16-bit 44.1 kHz, and MP3 320 kb/s 44.1 kHz. After that it remembers yours.

You choose one name and folder; each file adds what it is to that name. The mix is rendered once in 32-bit float. Files at the same rate share one conversion. Each file is opened again after it is written, and a log beside them lists what was done.

### {{File > Export > Export Mix as DSD...}}

<figure data-shot="ask-export-mix-as-dsd"><figcaption>Export Mix as DSD.</figcaption></figure>

| Field | Choices |
|---|---|
| Format | DSF (`.dsf`), DSDIFF (`.dff`) |
| Rate | DSD64 (2.8224 MHz), DSD128 (5.6448 MHz), DSD256 (11.2896 MHz) |
| Range | Time selection, Whole session |
| Name | The file's name, in the session's folder. A name that exists gets a number |

The mix is rendered at DXD (352.8 kHz) and modulated by a 7th-order modulator. Wherever the mix is exactly an untouched DSD clip, that clip's own bits are copied. This needs the session at 352.8 kHz; at another rate everything is modulated, and the dialog says so.

> **Caution** A DSD modulator of this order is stable up to −2.5 dBFS. Peaks above that are held there, and a message tells you. SACD's 0 dB is −6 dBFS here. Turn the master down and export again for a clean DSD master.

### {{File > Export > Export Stems...}}

<figure data-shot="ask-export-stems"><figcaption>Export Stems.</figcaption></figure>

One file per track, after inserts and faders, all starting at the same place. A stem is what comes out of its track: its own clips, and whatever plays or sends into it.

| Field | Choices | What it does |
|---|---|---|
| Tracks | All audio tracks; All tracks and buses; Selected tracks; What plays to the master | What becomes a stem. The first leaves out buses and groups. The last takes only what plays straight to the master, each with everything that goes into it |
| Format | WAV 32-bit float, 24-bit, 16-bit | |
| Dither (24 / 16-bit) | As for Export Mix | |
| Master | Without master bus processing; Through master bus processing | Without it, the stems of **What plays to the master** add up exactly to the mix before the master chain. This is checked by a null test in every build |
| Files | One file per track; One multichannel file | One multichannel file holds every stem side by side in track order, and names the order in its metadata |
| Range | Time selection; Whole session | |

**Choose Folder...** picks where. A folder "*session* stems" is made there, with files named "*session* - 01 *track*.wav" and so on. If you cancel, the stems already finished are kept, and an empty folder is removed.

> **Caution** If the master bus has a limiter or a compressor, stems through the master do not add up to the mix, because each stem drives the chain alone. For a deliverable that must sum, choose Without master bus processing.

### {{File > Export > Tonkori Immersive Stems...}}

<figure data-shot="ask-tonkori-immersive-stems"><figcaption>Tonkori Immersive Stems: tick a layout for each file you want.</figcaption></figure>

The speaker bus, rendered to each layout you tick.

| Field | Choices |
|---|---|
| Layouts | A tick each, from 5.0.2 to 9.1.6. The session's own layout is ticked the first time |
| Word length | 24-bit, 32-bit float |
| Range | Time selection, Whole session |

Each layout is one multichannel Broadcast Wave file, its channels in the order of ITU-R BS.2051 and named in the file's metadata. The monitor's trims, delays and solos are left out. The session needs an immersive object or bed first. See [Tonkori Immersive](#immersive).

### {{File > Export > Export Selected Clips as Files...}}

Writes each selected audio clip as its own 24-bit WAV at the session's rate, named after the clip. You choose the folder. Clip gain, the gain line, fades, stretch and pitch are in the file. The track's plug-ins, fader and pan are not.

### {{File > Export > Export MIDI File...}}

Writes the tracks of the selected MIDI clips, or every track with MIDI if none is selected, to one `.mid` with the tempo map. Clips that play as MPE put the MPE configuration message first, so another program reads each note's bend, pressure and slide.

### {{File > Export > Export MusicXML...}}

Writes the same tracks as a score for a notation program, as `.musicxml` or compressed `.mxl`. The status bar says what was written and what could not be.

### {{File > Export > Print Score to PDF...}}

Writes the score of the selected MIDI clip as pages of US Letter. A long score breaks between systems, never through a staff. The status bar says how many pages there are.

### {{File > Export > Export Video...}}

Writes the picture with the mix.

| Field | Choices |
|---|---|
| Codec | Same as source (the picture is copied, only the sound is new); ProRes 422 Proxy, LT, 422, 422 HQ, 4444, 4444 XQ; DNxHR LB, SQ, HQ, HQX (10-bit), 444 (10-bit); H.264, HEVC, HEVC 10-bit through the Mac's encoder |
| Resolution | Source, 8K 7680 wide, UHD 3840, HD 1920, 1280, Half size. The shape is kept |
| Audio | PCM 24-bit, PCM 32-bit float, AAC 320 kb/s (MP4 only) |
| DNxHR container | QuickTime `.mov`, or MXF OP1a |
| Range | Length of the video, or the time selection. Same as source always writes the whole video |
| Start timecode | The timecode written in the file. It starts with the source's own |

The mix is rendered for exactly the range of the picture, then written with it. ProRes 4444 uses Apple's 12-bit encoder when the Mac has it; the status bar says which encoder was used.

### {{File > Export > Export Broadcast MXF (IMX, DNxHD 440)...}}

The picture and the mix as an MXF for broadcasters.

| Field | Choices |
|---|---|
| Format | IMX 50, 40 or 30 (D-10, MPEG-2 4:2:2 intra); DNxHD 440x (1080p59.94, 10-bit); DNxHD 440 (1080p59.94, 8-bit); AVC-Intra 100 |
| IMX standard | 625/50 (PAL, 25 fps), 525/59.94 (NTSC) |
| Range | The whole picture, the time selection |
| Start timecode | 10:00:00:00 unless you change it |

> **Note** AVC-Intra 100 is listed but not written. The app explains why when you choose it: the encoder it needs is under a licence Tonkori does not ship. Tonkori reads AVC-Intra files.

### {{File > Export > Export AAF...}}

<figure data-shot="ask-export-aaf"><figcaption>Export AAF.</figcaption></figure>

For Pro Tools, Media Composer, Pyramix, Nuendo and Resolve.

| Field | Choices |
|---|---|
| Media | **Linked**: WAV files in a folder beside the AAF. Keep the two together. **Embedded**: everything inside the one file |
| Sample rate | 44.1, 48, 88.2, 96, 176.4 or 192 kHz. It opens at the one nearest the device's |

What goes out: every clip with its source offset, fades and crossfades with their curve type, clip gain and gain line, mute; track levels, pan and mute; markers; the session timecode. Stereo and surround tracks become mono AAF tracks (.L, .R). Clips that overlap without a crossfade go on a second track. Media already at the chosen rate is written bit for bit.

The report at the end counts what was written and lists any note. Recording must be stopped first.

### {{File > Export > Export OMF...}}

<figure data-shot="ask-export-omf"><figcaption>Export OMF.</figcaption></figure>

For older systems that read OMF and not AAF. The fields are the same, and Embedded is the default. The media is 24-bit WAV. Track levels, pan, mutes and markers cannot be written, and muted clips are left out: the report says what was dropped.

### {{File > Export > Export AAF with MXF Media (OP-Atom)...}}

An AAF whose media is written as MXF at 48 kHz, one file for each channel, in the folder that systems with managed media look in. Save it at the top of a drive.

### {{File > Export > Export CMX EDL...}}

Writes the session as a CMX 3600 list: a channel for each track, fades as dissolves from and to black, crossfades as dissolves between two clips, and each clip's name, file and gain in its notes. A list counts in frames. What does not fall on a frame moves to the nearest, and the report says how many did and by how much.

### {{File > Export > Export XMEML...}}

Writes the older of the two XML forms, which most picture editors read. It counts in frames too.

### {{File > Export > Export FCPXML...}}

Writes the newer form. It is exact to the sample.

### {{File > Export > Export AES31 ADL...}}

Writes an audio decision list, exact to the sample, for other workstations.

### {{File > Export > Export Mix as MXF (OP-Atom)...}}

The mix, as sound in an MXF file.

### {{File > Export > Export ADM BW64...}}

Writes the immersive scene, beds and objects with their positions and movement, as an ADM Broadcast Wave file at 48 kHz and 24 bits.

### {{File > Export > Export B-format...}}

<figure data-shot="ask-export-b-format"><figcaption>Export B-format.</figcaption></figure>

| Field | Choices | What it does |
|---|---|---|
| Source | The scene (the speaker bus); The selected ambisonic track | The scene is rendered to 22.2 and each speaker is encoded from its direction, without the LFE. A track is written with its own audio as it is |
| Order (the scene) | Third (16 channels), Second (9), First (4) | |
| Format | ambiX (`.wav`: ACN, SN3D), FuMa (`.amb`) | |

The scene is written over the time selection when there is one. A long one is written behind a progress window. After a **Cancel**, nothing of the unfinished file stays.

### {{File > Export > Export Markers (CSV)...}}

A table of the markers that opens in any spreadsheet: number, name, bar and beat, timecode, seconds, and length. The timecode is the session's own, at its frame rate and from its start, as the counter shows it.

### {{File > Export > Export Clip List (CSV)...}}

A table of every clip: track, clip, source file, start, end, source offset and gain. Useful for a cue sheet or a conform check.

### {{File > Export > Missing Plug-ins Report...}}

<figure data-shot="ask-missing-plug-ins-report"><figcaption>The report for a session with nothing missing.</figcaption></figure>

Lists the plug-ins this Mac could not find: track, insert, name, maker and format. **Copy the report** puts it on the clipboard, to send to whoever made the session. The settings of a missing plug-in are kept: install it and open the session again.

### {{File > Export > Export DDP Image...}}

<figure data-shot="ask-export-ddp-done"><figcaption>What it says when the fileset is written and read back.</figcaption></figure>

Asks where to put the fileset. The disc is what you laid out in the CD / DDP window. See [CD Mastering](#menu-file--cd-mastering), below. It is in both submenus.

### {{File > Export > Export CD Image (WAV + Cue)...}}

See [CD Mastering](#menu-file--cd-mastering), below.

## Convert to Ambisonics

### {{File > Convert to Ambisonics...}}

Turns mono and stereo files into ambisonic files. It works on files, so it does not need a session. Choose one or more files; the dialog counts the mono and the stereo ones.

| Field | Choices | What it does |
|---|---|---|
| Order | Third (16 channels), Second (9), First (4) | Higher orders place a sound more sharply |
| Format | ambiX, FuMa | |
| Mono: azimuth | −180 to 180 degrees, positive to the left | Where each mono file is placed |
| Mono: elevation | −90 to 90 degrees, positive up | |
| Stereo: width | 30 degrees each side, 45, 90 (hard left and right), Custom | Where the left and right of each stereo file are placed |
| Stereo: custom width | 0 to 180 degrees | Used when the width is Custom |
| Stereo: height | −90 to 90 degrees | |
| Put them | Next to the originals; Into this session, as ambisonic beds (ambiX) | |

## CD Mastering

The whole path, from songs on the timeline to a fileset for the plant, is in [Export, CD and DDP](#export--a-cd-on-the-timeline). These are its commands.

<figure data-shot="win-menu-file--cd-mastering"><figcaption>File › CD Mastering.</figcaption></figure>

### {{File > CD Mastering > CD / DDP}}

Opens or closes the CD / DDP window: the disc's details, one row per track, and the Red Book check.

<figure class="wide" data-shot="win-cd"><figcaption>The CD / DDP window.</figcaption></figure>

### {{File > CD Mastering > Show CD Strip}}

Shows the CD strip under the ruler, where track starts, pauses and index points are placed and dragged.

### {{File > CD Mastering > Export DDP Image...}}

Writes a DDP 2.00 fileset for the pressing plant.

1. The layout is checked against the Red Book. An error stops the export and is explained.
2. Choose a new folder name for the fileset. A folder that holds other files is refused. One that holds a DDP is replaced only after a question.
3. The mix is rendered through the master, converted to 44.1 kHz if the session runs at another rate, and made 16-bit with the dither chosen in the CD / DDP window.
4. The fileset is written, then read back. Every file is checked against its MD5 and CRC-32, and the PQ code is compared with your layout.

The last window offers **Show in Finder** and **Open PQ Sheet**. The PQ sheet is a page in the folder that you can print or save as PDF.

### {{File > CD Mastering > Export CD Image (WAV + Cue)...}}

The same 16-bit, 44.1 kHz image as one WAV, with a cue sheet beside it that names every track, pause and index. Use it with other burning software.

### {{File > CD Mastering > Burn Audio CD...}}

Burns a CD-R, disc-at-once, with the pauses, index points, ISRC, UPC/EAN and CD-Text.

| Choice | What it burns |
|---|---|
| This Session | The session's CD layout, checked and rendered first |
| A DDP Fileset... | A fileset you choose, checked against its checksums first |

The Mac's own burn window then picks the drive and the speed, and offers a test burn.

### {{File > CD Mastering > Import DDP Image...}}

Described under [Import](#menu-file--import), above.

### {{File > CD Mastering > Verify DDP Image...}}

Checks a fileset from any tool without importing it: the disc's summary, its master ID, each file against its checksum (OK or FAIL), and warnings from the PQ code. Run it on what you are about to upload, and on what you downloaded back.

## About the session

### {{File > Session Info...}}

<figure data-shot="ask-session-info"><figcaption>Session Info.</figcaption></figure>

The session at a glance: its file and when it was saved; its length, tempo and metre, and whether they change; its timecode rate and the device's sample rate; the number of tracks, plug-ins, audio and MIDI clips and markers; how many audio files it uses and their size; and how many backups are kept. The plug-ins it counts are the ones you put there, not each track's own fader and meter. **Reveal in Finder** shows the session file.

### {{File > Reveal Session in Finder}}

Shows the session file in its folder.
