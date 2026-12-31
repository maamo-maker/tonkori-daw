# Notes inside audio

Audio can be opened into what it is made of: the notes of a line, the voices of a chord, the instruments of a mix, the words of a sentence. The original always stays the source of truth, and what you have not edited plays bit for bit.

## Notes under the arrangement

Select an audio clip and press [[Opt Cmd E]], or choose {{Clip > Notes...}}. The notes of the recording open under the arrangement, where the MIDI editor opens for a MIDI clip. Select another clip and its notes are shown. The same key closes them.

Each note is as high as it is loud, and the line in it is its pitch as it will sound. The notes lie under the bars they are sung in while **Follow** is lit. The wheel moves the picture, [[Cmd]] with it zooms.

| Tool | What dragging a note does |
|---|---|
| Pitch & Time | Up or down changes its pitch, by the scale. Sideways moves it, by the grid. An edge makes it longer or shorter. [[Cmd]] frees it from scale and grid |
| Drift | Up keeps its slow drift, down takes it out |
| Vibrato | Up deepens its vibrato, down takes it out |
| Formant | The colour of the voice, at the same pitch |
| Level | How loud it is |

- Double-click a note to split it there. [[M]] merges it with the next.
- The arrows move the chosen notes by a step of the scale, with Shift by an octave, with [[Cmd]] by a cent.
- **Correct Pitch** pulls the chosen notes to the key and scale, or all of them when none is chosen. The key begins as the one the take is in. A note that is right already is left as it was recorded.
- **Quantise** puts their starts on the grid.
- [[Delete]] puts the chosen notes back as they were recorded. A right-click has the rest.

Every edit is a step of the session's own Undo, is saved with the session, and goes with the clip when you copy it, warp it or reverse it. The recording is never changed. What you have not edited plays bit for bit. An export waits until every edit is in.

## Tonkori Notes, the plug-in

Tonkori Notes is the app's own pitch and timing editor. It shows the voices of a chord and of a mix too, and works in other hosts. Right-click an audio clip and choose **Edit with ARA > Tonkori Notes**. Every note becomes a blob on a piano roll, with its pitch curve drawn through it.

It follows one voice or one line from the lowest A of a piano to its top C, at any sample rate. A note starts on its attack. It is named by the pitch it holds, not by the scoop into it. An "s", a breath and a click are not notes. What it finds is kept on the Mac, so a recording opens at once the next time, in any session.

### The tools

| Tool | What dragging does |
|---|---|
| Pitch & Time | Up or down moves a note, snapping to the scale (Option for free cents). Sideways moves it in time. An edge lengthens or shortens it |
| Drift | Keeps or straightens slow pitch drift |
| Vibrato | Deepens or removes vibrato |
| Formant | Moves the timbre without changing the pitch |
| Level | Changes a note's level |

A note keeps its place in the line: dragged sideways, it stops at a neighbour that has not moved. Two notes that touch share their edge, so moving one makes the other longer or shorter. It sounds where it is drawn.

Double-click splits a note. [[M]] merges it with the next. What you selected stays selected. The arrow keys transpose, and Shift moves an octave.

- **Correct Pitch** pulls notes to the key and scale, by an amount you set, and straightens as much drift as you ask. A note that is right already is left exactly as it was recorded.
- **Vibrato**, taken all the way down, leaves the note still. Its slow drift is another thing, and stays unless you take it out too.
- **Quantise Time** pulls note starts to the grid at the session tempo.
- Right-click notes for octave moves, straighten, remove vibrato, merge, reset, or detect again.

Edits are rendered in the background, with formants preserved. Undo and Redo are in the editor's bar. An export waits for them: every edit is in the file, even when you export the moment a session is open.

### Every voice

The mode switch at the top left offers **One voice** and **Every voice**. Every voice shows the notes of chords, a piano part or a whole mix, each editable inside the sound it sits in.

- **Find layers (stems)** first separates the clip into drums, bass, vocals and other, and shows each instrument's notes in its colour. Each layer can be shown, hidden, or muted in the clip with [[M]].
- Drag a note up or down to move it in semitones, with Option for cents. Delete mutes it. A double-click puts it back.
- Every note's harmonics are drawn above it as hairlines, as strong as they are. Select one note and its **harmonics panel** opens at the right: its level, and each of its first 24 harmonics, which you can raise or lower.
- A moved note keeps its formants, its vibrato and its place between left and right.

Where no edited note sounds, the clip plays bit for bit. The mode and the edits are saved with the session. An edit whose note is not found again, for example on a Mac without the stem models, is kept with the session until it is. The bar says how many wait.

### Long clips

A clip of any length can be opened: a song and a two-hour recording take about the same memory. Its audio waits in a working copy on the Mac's own disk while the clip is open in Tonkori Notes, about 1.4 GB for an hour of stereo at 48 kHz, and up to as much again for the edits. If the disk is full, the window says so.

A recording may have any sample rate, and need not have the session's. If it has another, it is played from a converted copy, which takes a moment to make when the clip is first opened.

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
| Harmony | Chords and several voices: piano, guitar, strings, pads, a band | Every note, from the piano's lowest to its highest, each from its start to its end |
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
