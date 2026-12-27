# Export, CD and DDP

Everything that leaves the session leaves through the File menu. Every render, export, conversion and measurement can be cancelled, with **Cancel** or [[Esc]], and a cancelled one leaves no half-written file.

## Export the mix

{{File > Export > Export Mix...}} [[Shift Cmd R]] renders the loop, or the session, through the master.

| Setting | Choices |
|---|---|
| Format | WAV or Broadcast WAV, AIFF, CAF, FLAC, ALAC, AAC, MP3, Ogg Vorbis, Opus |
| Word length | 32-bit float, or 24 or 16 bits with dither |
| Dither | TPDF, with noise shaping if you want it. The same redither as the Redither processor |
| Sample rate | The session's, or converted after the mix (44.1 to 192 kHz) by the 140 dB converter. Files up to 384 kHz |

An export takes the session's name as it is now. The title written into the file is the name you type.

{{File > Export > Export Mix in Several Formats...}} writes several formats and rates from one render pass, each with its metadata.

## Stems and clips

| To | Choose |
|---|---|
| Export stems | {{File > Export > Export Stems...}} [[Opt Cmd R]] |
| Put all the stems in one multichannel file | In that window, **Files: One multichannel file** |
| Export the selected clips as files | {{File > Export > Export Selected Clips as Files...}} |

A stem is what comes out of its track, with whatever plays or sends into it. A kick that plays into a drum bus is therefore in its own stem and in the bus's. For stems that must add up to the mix, choose **Tracks: What plays to the master**: each bus, group or track that reaches the master directly, and nothing twice.

In one multichannel file, the stems sit side by side in track order, and the order is written into the file's metadata. Selected clips are exported as they play, with gain and fades, without the track's processing.

## DSD

{{File > Export > Export Mix as DSD...}} writes DSD64, DSD128 or DSD256, as DSF and DSDIFF. The mix is modulated at DXD with a 7th-order modulator. An untouched DSD clip's own bits are copied, so an unedited DSD file comes back byte for byte.

Full modulation maps to full scale, so SACD's 0 dB sits at −6 dBFS.

## A CD on the timeline

Lay the CD out on the timeline and deliver it three ways: as a DDP fileset for the pressing plant, as one WAV with a cue sheet, or as a CD-R.

### The CD strip

<figure class="wide" data-shot="main-cd-strip"><figcaption>The CD strip, above the tracks.</figcaption></figure>

{{View > Show CD Strip}} opens a strip under the ruler.

| To | Do this |
|---|---|
| Place a track | Double-click |
| Move a track's start (INDEX 01) | Drag its flag |
| Move where its pause begins (INDEX 00) | Drag the small triangle |
| Move index points and the end of the disc | Drag the index ticks and END |
| Remove something | Option-click it |

Right-click the strip to add a track or an index here, set the pause before a track (none to 4 seconds), end the disc here or with the session, or make tracks from markers or clips.

Positions snap to the grid when it is on, and always to CD frames, 1/75 of a second. Hold Shift for CD frames only.

### The CD / DDP window

<figure class="wide" data-shot="win-cd"><figcaption>The CD / DDP window.</figcaption></figure>

{{File > CD Mastering > CD / DDP}} [[Opt Shift Cmd D]] holds the disc's details.

- UPC/EAN, the master ID, and the disc's CD-Text: title, performer, songwriter, composer, arranger, message.
- A row per track: start, pause, length, index points, ISRC, the PRE, DCP and SCMS flags, and CD-Text. Double-click a cell to edit it. Double-click the number to go there.
- **Tracks from clips** makes one track per song. Clips under half a second apart are one song. A track starts 0.2 seconds before the audio, with the silence before it as its pause.
- **Tracks from markers** uses your markers and their names.

The **Red Book check** under the table lists every problem as you work: track 1's 2-second pregap, the 4-second minimum, 99 tracks and indexes, ISRC and UPC format and check digit, the master ID, CD-Text characters and size, the 99:59:74 limit, and CD-R capacity.

### Deliver

| To | Choose | What it does |
|---|---|---|
| Write a DDP | {{File > CD Mastering > Export DDP Image...}} | Renders the master, converts to 44.1 kHz if the session runs at another rate, redithers to 16 bits, and writes a DDP 2.00 fileset with a printable PQ Sheet. Then it reads the fileset back and checks every checksum and the PQ code |
| Write a WAV and a cue sheet | {{File > CD Mastering > Export CD Image (WAV + Cue)...}} | The same 16-bit image as one WAV with its cue sheet, for other burning software |
| Burn a CD-R | {{File > CD Mastering > Burn Audio CD...}} | Disc-at-once, with the pauses, index points, ISRC, UPC/EAN and CD-Text, from the session or from a DDP fileset. The Mac's own burn window picks the drive and speed and offers a test burn |
| Check a DDP from any tool | {{File > CD Mastering > Verify DDP Image...}} | Checks its MD5, CRC-32 and PQ code |
| Open a DDP | {{File > CD Mastering > Import DDP Image...}} | Puts its audio on a new track at the insert marker and loads its tracks, indexes, ISRC, flags and CD-Text into the CD strip |

Choose the dither at the bottom of the CD / DDP window. Choose **None** when the master already ends in a 16-bit Redither at 44.1 kHz.

## Loudness before you deliver

Measure the master without writing a file: {{Window > Measure Loudness (Live Re-render)...}} [[Ctrl Opt Cmd U]]. Or leave **Loudness Check** on the master with your target. See [Metering and loudness](#metering).

## Session info

{{File > Session Info...}} [[Opt Shift Cmd I]] shows the session's length, tempo, metre, tracks, clips, files and their size, and its backups. {{File > Reveal Session in Finder}} opens its folder.

## Try it

1. Put three songs on one track and open the CD strip.
2. Open the CD / DDP window and click **Tracks from clips**.
3. Read the Red Book check. Fix what it lists.
4. Choose **Export DDP Image...** and print the PQ Sheet.
