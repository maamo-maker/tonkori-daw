# The MIDI editor

The MIDI editor follows Ableton Live 12's, with additions from Logic, Cubase and Studio One. It has three faces: a piano roll, a drum grid and a score.

## Open it

Double-click a MIDI clip. Or right-click it and choose **Open in Piano Roll**, **Drum Editor** or **Score**.

| Editor | Keys |
|---|---|
| Piano roll | [[Opt Cmd E]] |
| Drum editor | [[Opt Cmd D]] |
| Score | [[Opt Cmd S]] |

To start from nothing, right-click empty space on a track and choose **New MIDI clip here**, or press [[Shift Cmd M]].

<figure class="wide" data-shot="main-midi-docked"><figcaption>The editor docked under the arrangement.</figcaption></figure>

The editor opens **docked under the arrangement**, fitted to the clip, as Live's clip view does. **Window** pops it out and **Dock** puts it back. Several MIDI clips selected and opened together are edited together, and [[N]] focuses on the one in front.

## The piano roll

<figure class="wide" data-shot="part-midi-roll"><figcaption>The piano roll, in a window of its own.</figcaption></figure>

Tools: Select, Draw, Erase and Split, on keys [[1]] to [[4]]. [[B]] toggles Draw.

| To | Do this |
|---|---|
| Draw a note | Double-click, or Cmd-click |
| Move notes | Drag. Shift locks the direction, Cmd ignores the grid |
| Resize | Drag an edge |
| Duplicate | Option-drag |
| Select | Drag across empty space |
| Transpose | Arrow keys. Shift moves an octave |
| Nudge, or change length | Arrow keys, with Option for length |
| Hear a pitch | Click the keyboard |

Notes show their velocity in colour. The key and scale shade the rows. **Fold** shows only the pitches in use, and **Ghosts** shows the track's other clips.

Drag down in the editor's ruler to zoom in and up to zoom out. Cmd-wheel zooms, and Option-wheel changes the row height.

The keyboard at the left is drawn in depth. A played key pivots down from its back edge, further for a harder note, and springs back on release. A key held by the sustain pedal stays down.

## Live 12's keys

| Key | Does |
|---|---|
| [[B]] | Draw |
| [[E]] | Split |
| [[0]] | Deactivate |
| [[F]] | Fit |
| [[K]] | Scale rows |
| [[G]] and [[Cmd G]] | Probability groups |
| [[N]] | Focus |
| [[Z]] and [[X]] | Fold |
| [[+]] and [[-]] | Zoom |
| [[Cmd J]] | Join |
| [[Opt Cmd J]] | Fit to the time selection |
| [[Cmd 1]] to [[Cmd 4]] | Grid |
| [[Cmd U]] and [[Shift Cmd U]] | Quantise, and its settings |
| [[Cmd F]] | Find and Select Notes |

With the scale on, the arrows transpose within the scale.

## The bar

| Control | What it does |
|---|---|
| Notes | Shows and hides the panel at the left |
| Piano Roll, Drums, Score | The three faces of the same clip |
| Select, Draw, Erase, Split | The tools. Keys [[1]] to [[4]] |
| Grid | From 1 bar to 1/64, with triplets and dotted values, or **Free**. Drawing, moving, quantising and the drum steps use it |
| Snap | Notes land on the grid. Hold [[Cmd]] while you drag to move freely |
| Key and scale | Shades the rows of the scale. Snap to Scale, the chords and the score's key signature use it |
| K | Shows the scale's rows |
| Fold | Only the pitches in use. In the drum grid it says **Used** |
| Ghosts | The notes of the track's other clips, faintly |
| MIDI Tools | The [menu of tools](#midi--midi-tools) |
| The lane's menu | What the lane under the notes shows |
| Step | [Step input](#midi--step-input) |
| Window, Dock | A window of its own, or back under the arrangement |

## The notes panel

The panel at the left has three tabs.

### Notes

| Control | What it does |
|---|---|
| Velocity | Of the selected notes. With none selected, of all |
| Velocity range (deviation) | Each time the note plays, its velocity is a little different, within this range |
| Chance | How likely the note is to play at all |
| Release velocity | How fast the key is let go. Some instruments use it |
| x2, /2 | Twice as long, twice as fast |
| Reverse | Back to front |
| Invert | Mirrors the pitches: what went up goes down |
| Legato | Each note lasts until the next |
| Group, Ungroup | A probability group: of these notes, one plays each time, by their chances |

### Transform

Changes the notes you have. Choose a tool and set it, then press **Apply**. With **Auto** on, it applies as you move the controls, and each change replaces the last. **Seed** is the number of a roll of the dice: another number, another result, and the same number always gives the same.

| Tool | What it does | Controls |
|---|---|---|
| Arpeggiate | Plays a chord's notes one after another | Pattern (Up, Down, Up and down, Random), Rate, Seed |
| Connect | Fills the gaps between notes with steps of the scale | Rate, Density, Velocity, Tie, Seed |
| Ornament | Adds a flam, or grace notes from above or below | Kind, Notes (1 to 4), Offset, Velocity |
| Quantize | Moves notes toward the grid | Grid, Amount, Swing, Ends too |
| Recombine | Rotates, mirrors or shuffles one property and leaves the rest: the same rhythm with the pitches moved round, for instance | What (Pitch, Length, Velocity), How, Rotate by, Seed |
| Span | Sets lengths | Mode (Legato, Tenuto, Staccato), Length, Fraction, Variation, Overlap, Seed |
| Strum | Spreads a chord, as a hand across strings | Direction, Step |
| Time Warp | Speeds up or slows down across the selection | Amount: + is faster, − is slower |
| Velocity Shaper | Draws a shape through the velocities | Shape (Ramp up, Ramp down, Arch, Dip, Sine, Saw, Square), Low, High, Cycles |
| Chords | Builds a chord on each note, in the scale | Triad, Seventh, Sus4, Power, Octave |
| Humanize | Small errors, as a hand makes | Timing up to 40 ms, Velocity up to 40, Seed |

### Generate

Writes new notes, in the time selection or the whole clip, in the editor's scale.

| Tool | What it does | Controls |
|---|---|---|
| Rhythm | A pattern on one pitch | Pitch, Rate, Density, Accent, Soft, Seed |
| Seed | A handful of notes by chance | Notes (1 to 64), Lowest and Highest, Shortest and Longest, Softest and Loudest, Seed |
| Shape | A melody along a curve | Shape, Lowest, Highest, Rate, Cycles, Velocity |
| Stacks | A chord progression | Progression (six, such as I vi IV V and ii V I), Chord length, Sevenths, Centre, Velocity |
| Euclidean | Hits spread as evenly as they can be over a number of steps, on three pitches at once | Pitch and Hits for each, Steps (2 to 32), Rotate, Rate |

**Chance and velocity range** make a clip vary. A clip that varies plays a fresh roll each time round.

## Step input

Press **Step**. Each chord you play goes in at the step cursor, one grid step long, and the cursor moves on.

- [[→]] leaves a rest. With keys still held, it makes the notes a step longer.
- [[←]] goes back. With keys held, it takes the notes out.

## Chord names and note colours

Chord names stand over the notes: every chord the notes make, spelled in the key (B♭ in F, A♯ in E). Click a chord to select its notes. Right-click to copy the chords as text.

Right-click and choose **Note colours** for one of three: the track's colour by velocity, a velocity scale from blue to red, or a hue for each note name.

## Lanes

Under the notes: velocity, chance, release velocity, poly pressure (per note, inside each note), modulation, expression, sustain, volume, pan, brightness, breath, pitch bend and channel pressure.

- Drag to draw. Shift-drag draws a straight line, for crescendos. Option-drag erases.
- The shape button at the lane's left draws freehand, a line, a curve, or a sine, triangle, square or saw. A period lasts four grid steps, and the height of your drag is the depth.
- With notes selected, the velocity lane shows a frame whose handles scale, lift and tilt their velocities.

## Drums

<figure class="wide" data-shot="part-midi-drums"><figcaption>The drum grid.</figcaption></figure>

A step grid with General MIDI drum names. Click to add or remove a hit, drag a hit up or down for its velocity, drag across steps to paint.

Right-click a drum name for patterns: every beat, eighths, sixteenths, off-beats, backbeat, Euclidean rhythms, humanise, select, clear.

## Score

<figure class="wide" data-shot="part-midi-score"><figcaption>The score.</figcaption></figure>

The clip as notation, in the Bravura music font: treble, bass or grand staff, the session's metre, the key signature from the editor's key, note values, rests, dots, ties over bar lines, beams and accidentals. Click a note to select it.

{{File > Import > Import MusicXML...}} and {{File > Export > Export MusicXML...}} exchange notation with scoring programs.

## MIDI Tools

The **MIDI Tools** button, or a right-click on the notes. Each tool works on the selected notes, or on all of them when none is selected. Every one can be undone.

| Menu | What is in it |
|---|---|
| Quantise | Starts [[Q]]; starts and ends; gently, at 75, 50 or 25%; swing on the grid, at 25, 50, 66 or 100% |
| Humanise | Light (5 ms, velocity 6), Medium (12 ms, 12), Loose (25 ms, 20) |
| Length | Legato [[L]]; legato with a little overlap; the grid's length; fixed at 1/16, 1/8, 1/4, 1/2 or a bar; staccato, half the length |
| Pitch | Up or down a semitone or an octave; up a fifth; down a fourth; snap to the scale; invert |
| Velocity | Set to 127, 100, 80, 64 or 40; 10 more or less; compress, which halves the differences; expand; crescendo from 40 to 115; diminuendo from 115 to 40; randomise by 12 |
| Time and shape | Reverse; twice as long; twice as fast; strum down or up at 1/64; a slow strum at 1/32 |
| Chords and arpeggios | A triad, seventh, sus4, power chord or octave on each note; arpeggiate the chords at the grid |
| Split and join | Chop at the grid, for rolls; split at the playhead; glue neighbours of the same pitch [[G]]; remove doubles and overlaps; remove notes shorter than 1/64 |
| Select | All [[Cmd A]]; none; the opposite; the same pitches; the top or the bottom note of each chord; every second or third note; notes out of the scale; the loud (above 100) or the soft (below 50) |
| Copy, Paste, Duplicate, Delete | [[Cmd C]], [[Cmd V]], [[Cmd D]], [[Delete]] |
| Note colours | The track's colour by velocity; blue to red by velocity; a hue for each note name |
| Chord names over the notes | Shows and hides them |

Right-click **a lane** for its own tools: choose what it shows and what a drag draws; compress, expand or humanise the velocities, or set all to 100; put every chance back to 100%; and clear a controller in the time selection or in the whole clip.

## Capture MIDI

[[Shift Cmd C]] turns what you just played into a clip, whether you were recording or not. In an empty session the tempo comes from your playing and the phrase starts at bar 1. Anything played before a pause stays before the clip's start.

## Controllers

- **MPE** controllers record each note's bend, pressure and slide into the note. {{Clip > Play as MPE}} plays them back.
- **MIDI learn:** {{Transport > MIDI Learn On / Off}} [[Ctrl Opt Cmd L]] opens the MIDI Learn window, learning. Touch a fader, a pan, a send, a plug-in knob, a mute or a solo, then move the control on your hardware, or the other way round. **Map To...** picks a target from a list, the transport included. Mappings belong to the session. An absolute control picks up its value before it takes hold, so nothing jumps.
- **Komplete Kontrol S-series** keyboards are found by themselves on their DAW port. Play, stop, record, loop, metronome, count-in, quantise, undo and redo work from the keyboard, with track select, mute, solo and arm in banks of eight, volume and pan on the knobs, and track names, colours, levels and the tempo on its screens.

MIDI devices are chosen in {{Settings > MIDI}}.

## Try it

1. Press [[Shift Cmd T]] for a MIDI track, then [[Shift Cmd M]] for a clip. Double-click it.
2. Press [[B]] and draw four notes. Select them and press [[Cmd U]].
3. Open **Generate > Euclidean** and listen to the preview.
