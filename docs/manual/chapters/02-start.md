# Getting started

Tonkori DAW runs on Apple Silicon Macs with macOS 13.7.1 (Ventura) or later. It is made for a Mac Studio with an RME MADIface, and works with any Core Audio interface.

## Install

1. Open the latest release: <https://github.com/maamo-maker/tonkori-daw/releases/latest>
2. Download the **Tonkori-DAW** `.zip` and double-click it.
3. Move **Tonkori DAW** to Applications and open it.

The app is not signed with an Apple Developer ID. The first time, macOS asks. Right-click the app and choose **Open**, or go to **System Settings > Privacy & Security** and click **Open Anyway**.

On its first launch the app installs **Tonkori Notes**, its own note editor, as an Audio Unit and a VST3 in your Mac's plug-in folders, so other hosts can use it too.

## The first launch

A loading image shows while the app starts: a tonkori, a piano roll, a clip, mixer strips, a microphone, a speaker dome and the tree mark. A click skips it.

Then the app scans every Audio Unit and VST3 on the Mac. Each plug-in is opened, prepared and run for one block by a separate helper process, so a plug-in that crashes or hangs is listed as failed and cannot take the app down. Four helpers run at once. You can work while it finishes. [Plug-ins](#plugins) describes the library it builds.

## Choose your interface

Open {{Tonkori DAW > Settings...}} [[Cmd ,]]. The window has seven pages: Audio, Latency & sync, Shortcuts, Editing & transport, Appearance, MIDI and Library.

On **Audio**:

- Choose the device and its sample rate.
- Inputs open as mono channels, so a MADIface shows 64 separate inputs. You can switch them to stereo pairs.
- **Convert on import** is on by default: a file at another rate than the session's is converted once, into the session's audio folder.
- You can make every new plug-in run in a process of its own.

On **Latency & sync** you see what the driver reports and can measure the real round trip with a cable. [The interface and TotalMix FX](#rig) walks through it.

## Make a session

Choose {{File > New Session}} [[Cmd N]]. A chooser opens with a card for each starting point: an empty session, Tonkori's eight templates, and your own. Each card says what it sets up.

| Template | What it sets up |
|---|---|
| Film Scoring | Picture at 01:00:00:00 at 24 fps, stems by section into a print bus, a click, reels marked, meters on the film reference (−20 dBFS) |
| Recording Session | Twenty-four inputs on the interface's first twenty-four, grouped and coloured by family, two headphone mixes, and a reverb for the singer |
| Editing Session | Source and destination: two source tracks for the takes and two destination tracks for the master |
| Sound Design | Layers by kind (ambience, Foley, hard effects, design, whooshes, sub) into effect stems, with a space, an echo and a tape echo on returns |
| Symphonic Orchestra Recording | Decca tree, outriggers, spots by section and the hall, each on its input, into stems by pickup, meters on the classical reference (−20 dBFS) |
| Podcast / Dialogue | Host, guests and a remote voice, each on a cleaned-up console channel, music and effects beneath, the master limited for streaming (−1 dBTP) |
| Mixing | Groups by family into buses, a room, a hall and an echo on returns, and a gentle bus chain on the master |
| Mastering | The master on one track with references beside it, and passive EQ, multiband, imager and a true-peak limiter on the master |

{{File > Save as Template...}} keeps your own: tracks, routing, plug-ins, sends, tempo and metre, without the clips.

## Sessions are .tki files

A session is one `.tki` file in a folder of its own. Double-clicking it in Finder opens it in Tonkori DAW. Beside it the app keeps:

- `<Session> Audio/`, where takes and converted imports go.
- `Session File Backups/`, with the last 30 saved versions and the autosave.
- Folders for processed and warped audio, as you make them.

A session from an early build (`.tracktionedit`, or saved with no extension) opens as a `.tki` copy beside it. The original is left untouched. A file that is not a readable session is refused with a message. It is never opened as an empty session and saved over.

## Save, and go back

| To | Choose |
|---|---|
| Save | {{File > Save}} [[Cmd S]] |
| Save under a new name and continue there | {{File > Save As...}} [[Shift Cmd S]] |
| Keep a copy and stay on the original | {{File > Save a Copy...}} |
| Collect every audio file into the copy's folder, to archive or move | {{File > Save a Copy with All Audio...}} |
| Return to the last save | {{File > Revert to Saved}} |
| Return to an earlier save | {{File > Revert to Backup}}, then pick one of the last 30 |

An autosave is written every minute when something has changed. It never writes over the session itself. [When something goes wrong](#safety) describes recovery.

Open, Save As and every export dialog start in the session's own folder.

## Bring sound in

- Drag files from Finder onto the tracks. Files dropped in become tracks named for their instrument.
- Or choose {{File > Import > Import Audio / DSD...}} [[Shift Cmd O]].
- A `.mid` file lands where you drop it.

Press [[Space]] to play from the insert marker, and [[Space]] again to stop. The playhead returns to the insert marker, as in Ableton Live.

## Try it

1. {{File > New Session}}, choose **Mixing**, name it.
2. Drag three audio files onto the arrangement.
3. Press [[Space]]. Press [[Opt Cmd M]] to show the mixer.
4. Press [[Cmd S]].
