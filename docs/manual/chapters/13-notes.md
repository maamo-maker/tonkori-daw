# Notes inside audio

Audio can be opened into what it is made of: the notes of a line, the voices of a chord, the instruments of a mix, the words of a sentence. The original always stays the source of truth, and what you have not edited plays bit for bit.

## Tonkori Notes

Tonkori Notes is the app's own pitch and timing editor, in the spirit of Melodyne. Right-click an audio clip and choose **Edit with ARA > Tonkori Notes**. Every note becomes a blob on a piano roll, with its pitch curve drawn through it.

### The tools

| Tool | What dragging does |
|---|---|
| Pitch & Time | Up or down moves a note, snapping to the scale (Option for free cents). Sideways moves it in time. An edge lengthens or shortens it |
| Drift | Keeps or straightens slow pitch drift |
| Vibrato | Deepens or removes vibrato |
| Formant | Moves the timbre without changing the pitch |
| Level | Changes a note's level |

Double-click splits a note. [[M]] merges it with the next. The arrow keys transpose, and Shift moves an octave.

- **Correct Pitch** pulls notes to the key and scale, by an amount you set, and straightens as much drift as you ask.
- **Quantise Time** pulls note starts to the grid at the session tempo.
- Right-click notes for octave moves, straighten, remove vibrato, merge, reset, or detect again.

Edits are rendered in the background, with formants preserved. Undo and Redo are in the editor's bar.

### Every voice

The mode switch at the top left offers **One voice** and **Every voice**. Every voice shows the notes of chords, a piano part or a whole mix, each editable inside the sound it sits in.

- **Find layers (stems)** first separates the clip into drums, bass, vocals and other, and shows each instrument's notes in its colour. Each layer can be shown, hidden, or muted in the clip with [[M]].
- Drag a note up or down to move it in semitones, with Option for cents. Delete mutes it. A double-click puts it back.
- Every note's harmonics are drawn above it as hairlines, as strong as they are. Select one note and its **harmonics panel** opens at the right: its level, and each of its first 24 harmonics, which you can raise or lower.
- A moved note keeps its formants and its vibrato.

Where no edited note sounds, the clip plays bit for bit. The mode and the edits are saved with the session.

### Long clips

A clip of any length can be opened: a song and a two-hour recording take about the same memory. Its audio waits in a working copy on the Mac's own disk while the clip is open in Tonkori Notes, about 1.4 GB for an hour of stereo at 48 kHz, and up to as much again for the edits. If the disk is full, the window says so.

### In other hosts

Tonkori Notes ships inside the app and installs itself as an Audio Unit and a VST3, so Logic, Cubase, Studio One, Reaper and Pyramix can use it too. Pro Tools loads only AAX, so not there. Inserted as an ordinary effect, without ARA, it is a live pitch corrector with key, scale, amount and retune speed.

## Melodyne and other ARA editors

Tonkori hosts ARA 2. Right-click an audio clip, choose **Edit with ARA**, then Melodyne, VocAlign, SpectraLayers, RX Spectral Editor or Auto-Tune. The editor opens on that clip, and its edits play back in place and are saved with the session.

> **Note** An ARA plug-in must be scanned as a VST3, which is the default. After you update one, Tonkori rechecks the VST3s of ARA vendors once so they are recognised.

## Convert audio to MIDI

Right-click an audio clip and choose **Convert to MIDI**, or use the Clip menu.

| Choice | For | It finds |
|---|---|---|
| Melody | One line: a vocal, a bass or a solo, alone or in front of a band | The line, one note at a time |
| Harmony | Chords and several voices: piano, guitar, strings, pads, a band | Every note, from its start to its end |
| Drums | A kit, alone or in a song | Kick, snare, side stick, clap, three hats, three toms, crash and ride, each as hard as it was played |

The app listens with two small networks of its own. They are part of the app: nothing is downloaded and nothing leaves your Mac.

The notes land on a new track right under the clip, at the same place on the timeline, with an instrument that plays them at once. Swap the instrument from the track's plug-ins.

{{Clip > Convert to MIDI > Mute Source When Converting to MIDI}} decides whether the audio clip is muted once its notes exist.

## Separate Stems

Right-click an audio clip or track and choose **Separate Stems...** [[Opt Shift Cmd U]]. The clip becomes its instruments, each on a new track right under it, inside a group named after the clip. The clip is muted, and one Undo brings it all back.

| Setting | Choices |
|---|---|
| Quality | **Fast:** drums, bass, vocals, other. **Best:** drums, bass, vocals, guitar, piano, other, about five times as long |
| Purity | Off, Light, Standard, Strong. It cleans out what one stem took from another, by how each instrument behaves |
| Residual | What is left over. The stems and the Residual add up to the clip exactly |
| MIDI | Also convert each stem to MIDI, on a MIDI track under its stem |

A clip of any length can be separated: a song or a two-hour film takes the same memory. Under the choices, the dialog shows what the job takes on this Mac before you start it: memory, disk space and time. See [Separate Stems](#menu-clip--separate-stems).

The models (84 MB for Fast, about 390 MB for Best) are fetched once, the first time they are needed, and each file is checked before it is kept. The separation runs on the Mac. Nothing is sent anywhere.

## Speech to text

{{Clip > Speech-to-Text}} transcribes clips on the Mac with Whisper.

- **Transcribe Selected Clips** keeps the words with the session and shows them in a transcription lane.
- **Find in Transcripts** lists where a phrase is said. A click goes there.
- **Separate Clip by Word** cuts a clip into one clip per word, each named by its word. One Undo puts it back whole.

The submenu also chooses the model and the language.

## Try it

1. Right-click a vocal clip and choose **Edit with ARA > Tonkori Notes**.
2. Drag a flat note up until it snaps. Play.
3. Switch to **Every voice** on a piano clip, select one note of a chord and lower its second harmonic.
