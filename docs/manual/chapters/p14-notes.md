# Tonkori Notes

Tonkori's note editor for sound. It finds the notes in a recording and lets you move them. It comes as a plug-in of its own, AU and VST3, installed into your plug-in folders when the app starts, so it also works in other programs.

It works in three ways.

| Mode | For | How to open it |
|---|---|---|
| One voice | A singer, a bass, a flute | Right-click a clip, **Edit with ARA**, Tonkori Notes |
| Every voice | Chords, a piano, a whole mix | The same window, then **Every voice** |
| Live | Correcting while you listen | Insert it on a track, as any plug-in |

Sound you do not edit is played back exactly as it was, bit for bit.

## One voice

Every sung or played note is a shape on a piano roll. The line through it is the pitch as it was sung.

### Tools

| Tool | What it does |
|---|---|
| Pitch & Time | Drag a note up or down for its pitch. With Snap on it lands on the scale; hold [[Opt]] to move it freely. Drag it sideways for its time, or by an edge for its length. Double-click splits it |
| Drift | Drag up or down to keep or to straighten the slow movement of the pitch: the sag at the end of a long note |
| Vibrato | Drag to keep, deepen or remove the vibrato |
| Formant | Drag to move the timbre and leave the pitch: down for a larger voice, up for a smaller one. Up to 12 semitones each way |
| Level | Drag to change the level, from −36 to +12 dB |
| Split | Click a note where you want it cut |

### The bar

| Control | What it does |
|---|---|
| Key and scale | C to B, and one of fourteen scales: chromatic, major, three minors, the modes, two pentatonics, blues and whole tone |
| Snap | Notes land on the scale when you drag them |
| Correct Pitch | Moves the selected notes, or all of them, toward the scale |
| The first % beside it | How far Correct Pitch moves each note's centre. 100% is exactly on the scale; 60% keeps some of the singer |
| The second % | How much Correct Pitch straightens the drift. It opens at 50% |
| Quantise Time | Moves the notes toward the grid |
| Grid | 1/4, 1/8, 1/16 or 1/32, at the session's tempo |
| The last % | How far Quantise Time moves them |
| Undo and Redo | The editor's own |

### Right-click a note

| Command | What it does |
|---|---|
| Correct pitch to the scale | Fully, with half of the drift straightened |
| Straighten drift | |
| Remove vibrato | |
| Up an octave, Down an octave | For a note that was found in the wrong octave, or for effect |
| Merge with next note | Joins two that should be one |
| Reset edits | Back as it was sung |
| Detect notes again (discards edits) | Starts over |

### Keys

| Key | What it does |
|---|---|
| [[Up]] and [[Down]] | Move the selected notes by a semitone |
| [[Shift Up]] and [[Shift Down]] | By an octave |
| [[Cmd A]] | Select every note |
| [[M]] | Merge with the next |
| [[Delete]] | Reset the notes' edits |
| [[Cmd Z]] and [[Shift Cmd Z]] | Undo and redo |

## Every voice

Finds the notes inside a chord, a piano part or a whole mix, and gives each its share of the sound.

**How it works.** Each note expects energy at its own harmonics. Where two notes want the same frequency, they share it in proportion. What no note claims, such as a drum, a breath or noise, stays where it is. When you change one note, only its share is touched. When you move one, it is taken out and played again at the new pitch with its own timbre and vibrato.

| Control | What it does |
|---|---|
| Find layers (stems) | Separates the clip into drums, bass, vocals and the rest first, and finds the notes in each. Every layer has its level, and can be hidden |
| Harmonics | Draws each note's harmonics above it |
| Level | The selected note's level, inside the sound |
| The harmonic bars | One for each of the note's first 24 harmonics. Drag one to recolour the note |
| Reset harmonics | Every harmonic back to its own level |
| Reset all | Every note back as it was found |
| [[Delete]] | Mutes the selected notes, or brings them back |

## Live

On a track, Tonkori Notes corrects the pitch as the sound passes.

| Control | Range | Default | What it does |
|---|---|---|---|
| Key | C to B | C | |
| Scale | The fourteen scales | Major | Only notes of the scale are allowed |
| Amount | 0 to 100 | 100 | How far each note is moved |
| Retune speed (ms) | 1 to 400 ms | 40 ms | 1 to 10 is the effect everyone knows; 80 and more is hard to notice |

## How to use it

1. Comp the vocal first, and tune the comp.
2. Set the key and the scale. Set the first percentage to 70 and the second to 30, and press Correct Pitch.
3. Listen. Fix by hand only the notes that bother you.
4. Leave the ends of phrases alone. That is where the singer lives.

For notes from sound to MIDI, see [Notes from audio](#notes).
