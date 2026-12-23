# AAF, OMF and timecode

Sessions travel to and from picture editors and other workstations as AAF or OMF, and the transport can chase or send timecode.

## The session's timecode

Each session has a frame rate and a **start timecode**, set in the Inspector's Session panel. Every timecode display and entry uses them.

| Family | Rates |
|---|---|
| Film and HD | 23.976, 24, 25, 29.97, 29.97 drop, 30, 30 drop |
| High frame rate | 47.952, 48, 50, 59.94, 59.94 drop, 60, 60 drop |
| Very high | 100, 119.88, 119.88 drop, 120, 120 drop |

Drop-frame is counted the SMPTE way and shown with a semicolon: 01:00:00;00.

## AAF

AAF comes from Pro Tools, Media Composer, Premiere, DaVinci Resolve, Nuendo and others.

| To | Choose |
|---|---|
| Make a session from an AAF, with its frame rate and start timecode | {{File > New Session from AAF...}} |
| Add an AAF's tracks to this session, placed at their timecode | {{File > Import > Import AAF...}} |
| Write an AAF | {{File > Export > Export AAF...}} |

### What comes in

- Every audio track, with its volume, pan and mute.
- Every clip, with its position, source offset, length, clip gain and mute. Gain automation arrives as the clip gain line.
- Fades and crossfades, with their curve type. Pro Tools' rendered fades become real fades.
- The markers and the picture file.

Embedded media is extracted to WAV beside the session. Linked media is found where the AAF says, or by name beside the AAF and in its sub-folders. Clips read from separate mono files, or from one channel of a multichannel file, become one playable file.

Clips whose media is not found are still placed, offline. They play once their file is where they expect it.

### What goes out

A composition with a timecode track at the session's rate and start. Every clip carries its source offset, its fades and crossfades with their curve type, its clip gain and gain line, and its mute. Track levels, pan and mute go out, and the markers with their name, length and colour.

- Stereo and surround tracks become mono AAF tracks (.L and .R, .A1 and so on), as Pro Tools exchanges them, with the pan law in their levels.
- Clips that overlap without a crossfade go on a second track.
- The media is written as mono WAV files, in a folder beside the AAF or inside it. It is bit for bit when the source is already at the export rate.
- Missing media goes in as offline clips that point to where the file belongs.

## OMF

OMF is for systems that read OMF and not AAF. Tonkori reads and writes OMF Interchange 2.0.

| To | Choose |
|---|---|
| Make a session from an OMF | {{File > New Session from OMF...}} |
| Add an OMF to this session | {{File > Import > Import OMF...}} |
| Write an OMF | {{File > Export > Export OMF...}} |

**Import** reads every audio track and clip, fades, crossfades, clip gain and gain lines, muted clips, track gain and pan, and the timecode. Embedded media is extracted and linked media is found. `.L` and `.R` mono pairs are panned left and right. OMF 1.0 files are recognised and refused with a message.

**Export** writes what OMF can carry: clips and their source offsets, fades, crossfades as dissolves, clip gain and gain lines, the timecode track, and 24-bit WAV media, linked or embedded.

> **Caution** OMF has no track volume, pan or mute, no markers and no clip mute. Tracks arrive at unity and muted clips are left out. The export says what it dropped. OMF has not yet been tested in another application: try a file from and to your other systems before relying on it, and prefer AAF wherever the other side reads it.

## Chasing timecode

{{Transport > Timecode Sync (MTC, LTC, MMC)...}} sets up sync with another machine.

- **Chase:** the transport chases MIDI timecode or LTC. It cues a little ahead, starts as the timecode reaches it, and locks within a few milliseconds of what is heard.
- It relocates only if it drifts more than a threshold you choose, one frame by default.
- It rides through short dropouts and stops where the timecode stops.
- An offset can be added to the incoming timecode.

The status bar shows the chase state and the incoming timecode.

## Sending timecode

- **MTC out** follows the session's rate and start, placed to the sample. Rates above 30 are sent at their half (50 as 25, 59.94 as 29.97), as editing systems expect.
- **MMC** goes out as the transport plays, stops, records and locates. Incoming MMC (play, stop, record, locate) drives the transport.
- **LTC out:** insert the **Generator** processor on a track and choose LTC. Its waveform follows the session timecode, at every LTC rate, 23.976 and 30 drop included.

## MusicXML and MIDI files

| To | Choose |
|---|---|
| Bring in a MIDI file | {{File > Import > Import MIDI File...}} |
| Write a MIDI file, with the tempo map | {{File > Export > Export MIDI File...}} |
| Exchange notation | {{File > Import > Import MusicXML...}} and {{File > Export > Export MusicXML...}} |
| Bring in tracks from another session | {{File > Import > Import Tracks from Session...}} |

A MIDI file makes one instrument track per MIDI track, and brings its tempo when the session is empty. Tracks from another session come with their clips, plug-ins and automation.

## Lists

{{File > Export > Export Markers (CSV)...}} and {{File > Export > Export Clip List (CSV)...}} write the markers and the clips as tables.

## Try it

1. Choose {{File > New Session from AAF...}} and pick an AAF from a picture editor.
2. Check the frame rate and the start in the Inspector's Session panel.
3. Mix, then choose {{File > Export > Export AAF...}} to send the session back.
