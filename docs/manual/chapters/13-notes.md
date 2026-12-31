# Notes inside audio

Audio can be opened into what it is made of: the notes of a line, the voices of a chord, the instruments of a mix, the words of a sentence. The original always stays the source of truth, and what you have not edited plays bit for bit.

## Notes under the arrangement

Select an audio clip and press [[Opt Cmd E]], or choose {{Clip > Notes...}}. The notes of the recording open under the arrangement, where the MIDI editor opens for a MIDI clip. Select another clip and its notes are shown. The same key closes them.

Each note is as high as it is loud, and the line in it is its pitch as it will sound. The notes lie under the bars they are sung in while **Follow** is lit. The wheel moves the picture, [[Cmd]] with it zooms.

One tool does most of it, by where you take hold of a note:

| Where | Dragged | Double-clicked |
|---|---|---|
| Its middle | Up or down: its pitch, by the scale. Sideways: its place, by the grid | To the nearest pitch of the scale |
| Its upper third | The same | Split there |
| An end | Longer or shorter. A note that touches it takes the change up | That end to the grid |
| A top corner | A fade in or out | No fade |
| The ring between two notes | How long the voice takes from one to the other | As it was sung |
| Empty space | Chooses what is in the frame | |

[[Cmd]] frees a drag from scale and grid. [[Opt]] leaves the note and drags a copy. [[Ctrl]] drags its vibrato, [[Ctrl Opt]] its drift.

**A note sounds while you drag it**, at the pitch it is at, while the session stands still. Hold it without moving and it goes on sounding: sideways then takes you through it. This is the note alone, not through the track's plug-ins. The clip plays the finished edit as soon as you let go.

The other tools do one thing each:

| Tool | Key | What it does |
|---|---|---|
| Pitch & Time | [[1]] | All of the above |
| Draw | [[3]] | Draws the pitch by hand, with Shift a straight line. A double-click: as it was sung |
| Handles | [[4]] | Moves a place inside a note while its ends stay. A handle near its beginning makes its attack quicker or slower. A double-click lets go of it |
| Level | [[5]] | How loud a note is. On its hatched part, how loud its "s" is against the tone |
| Cut | [[6]] | Cuts a note where you click |
| Hear | [[7]] | The note alone, where you press |
| Formant | [[8]] | The colour of the voice, at the same pitch |
| Vibrato, Drift | | Up deepens it, down takes it out, further down turns it over. [[V]] and [[D]] take it out and bring it back |

- [[Return]] brings the chosen notes, or all of them, to the key and scale. The key begins as the one the take is in. A note that is right already is left as it was recorded. **Correct Pitch** asks how much, and straightens the drift too.
- [[Cmd U]] puts their starts on the grid, [[Shift Cmd U]] by an amount.
- [[Up]] and [[Down]] move the chosen notes by a step of the scale, with Shift by an octave, with [[Cmd]] by a cent. [[Left]] and [[Right]] move them to the next line of the grid, with [[Cmd]] by a millisecond. With [[Opt]] they choose the note before or after.
- [[Cmd C]], [[Cmd V]] and [[Cmd D]] copy, paste at the cursor and duplicate. A copy takes the place of what is under it.
- [[Cmd E]] splits at the cursor, [[M]] joins, [[0]] mutes. [[Delete]] puts notes back as they were recorded, and takes copies away.
- A right-click has the rest: notes made free of the next one they touch, loud and quiet ones brought nearer, one kind of edit undone at a time, and **It Was Sung**, for a note that was heard an octave off or is not one.

**Stretcher** and **Voice**, at the right of the bar, choose what moves the notes of this clip to another pitch. The stretcher is the library that moved them before. **Voice** is Tonkori's own engine, 64-bit throughout, for one voice or one instrument at a time. It moves the harmonics of the voice and leaves its breath and its consonants where they are. Where it hears more than one voice, the stretcher does the work. Switch between them while you listen: it is one step of Undo.

**One Voice** and **Every Voice**, beside them, say what the notes are of. One voice is a line that is sung, or played one note at a time. Choose **Every Voice** for chords, a piano part or a whole mix: each note of a chord is then a line of its own, and every tool above works on it. Drag the third of a chord a semitone down and the chord is minor; take one note later, longer or away; draw its pitch, or leave a copy. The other notes of the chord stay as they are, also where their harmonics lie on those of the note you move. What no note takes, the hammer or the pick, stays where it was. The two find notes of their own, so an edit of the one is not there in the other: the switch is one step of Undo.

The Inspector shows the figures of the chosen notes. Type a pitch as a name, a name and cents (A3 +12) or a number.

### With the sound, a MIDI clip and the Spectral Editor

- **Sound**, at the left of the bars, or [[B]]: the sound itself lies behind the notes, each tone at its pitch, with the harmonics of the notes below among them. What was missed, or heard an octave off, is seen there.
- **To a MIDI Track**, in the right-click: the chosen notes, or all of them, as they are now, on a new track under the clip's. An instrument is on it. **The Notes** takes each to its nearest key. **With Their Bends** keeps every slide and vibrato, note by note, for instruments that take MPE. How loud each was sung is its velocity.
- **Follow a MIDI Clip**, in the right-click: the notes go to the pitches of a MIDI clip that lies over or under this one, or to its pitches and its times. A voice an octave under what is written stays in its octave. A note that has none near it stays.
- **As a Spectral Region**, in the right-click: the note becomes a region of the [Spectral Editor](#spectral), along its line and with its harmonics. It changes nothing until you move its Level, or press Heal.

Every edit is a step of the session's own Undo, is saved with the session, and goes with the clip when you copy it, warp it or reverse it. The recording is never changed. What you have not edited plays bit for bit. An export waits until every edit is in.

## Layers under a clip

Select an audio clip and press [[Opt Cmd Y]], or choose {{Clip > Layers}}. Choose Fast or Best and press **Find**. What the clip is made of is looked for in the background, with the models of {{Clip > Separate Stems...}}, and you go on working. The clip shows how far it is along its lower edge. The same key stops it.

Then each layer lies on a lane under the clip: drums, bass, vocals and other, or six of them, and **Rest**, which is what none of the others took. They always add up to the recording. Until you change one the clip plays the recording itself.

| On a lane | |
|---|---|
| **M**, **S** | Mute and solo, within the clip |
| The level | Drag up or down, with Shift finely. A double-click: 0 dB |
| The pan | Drag sideways. A double-click: the middle |
| A drag across the lane | Chooses a stretch of that layer. [[Delete]] makes it silent there. The clip gain keys make it louder and softer there |
| A double-click | Opens its [notes](#notes) under the arrangement |
| A right-click | As it was, its notes, and the commands for all of them |

The figure at the right of the clip's name is how many layers it has. It is lit when one of them is not as it was. A click on it folds the lanes away, or opens them.

Every change is a step of the session's Undo. The layers go with the clip when you copy it, stretch it or turn it round, and the Spectral Editor and the notes work on the clip as its layers leave it. What was found is kept in a **Layers** folder beside the session: another clip of the same recording has its layers at once.

Of a recording longer than ten minutes only the clip's part is taken apart, with ten seconds to both sides.

To mix the layers on strips, choose {{Clip > Layers to Tracks}}.

### The notes of one layer

Tune the voice in a finished mix. While a clip has layers, the note editor has a row of names at its top: **Whole Clip**, and each layer. Click one, or double-click its lane. What you change is changed in that layer alone, and the clip plays the mix with it. Everything else stays the recording, bit for bit.

- The notes of the other layers lie faintly behind, once they were listened to, so you see what a note is sung against.
- A name with a dot has edited notes. A faint one is muted, or another is on solo.
- The layer's level, its silent stretches, mute and solo apply to the notes as you have changed them.
- {{Clip > Layers to Tracks}} takes the notes along: the clip on the voice's track has them, still to be edited.

Edit the layers first and the whole clip last: the notes of the whole clip are listened for in the mix as its layers leave it.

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
2. Drag a flat note up until it snaps. Play. Or select the clip, press [[Opt Cmd E]] and double-click the note.
3. Switch to **Every voice** on a piano clip, select one note of a chord and lower its second harmonic.
