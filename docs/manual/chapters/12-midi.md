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

The editor opens **docked under the arrangement**, fitted to the clip, as Live's clip view does. **Window** pops it out and **Dock** puts it back. Several MIDI clips selected and opened together are edited together, and [[N]] focuses on the one in front.

## The piano roll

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

## The notes panel

The panel at the left holds the selection's velocity, velocity range and chance, and x2, /2, reverse, invert, legato and group.

**Transform** and **Generate** hold Live 12's MIDI Tools, each previewed live.

- **Transform:** Arpeggiate, Connect, Ornament, Quantize, Recombine, Span, Strum, Time Warp, Velocity Shaper, Chords, Humanize.
- **Generate:** Rhythm, Seed, Shape, Stacks, Euclidean.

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

A step grid with General MIDI drum names. Click to add or remove a hit, drag a hit up or down for its velocity, drag across steps to paint.

Right-click a drum name for patterns: every beat, eighths, sixteenths, off-beats, backbeat, Euclidean rhythms, humanise, select, clear.

## Score

The clip as notation, in the Bravura music font: treble, bass or grand staff, the session's metre, the key signature from the editor's key, note values, rests, dots, ties over bar lines, beams and accidentals. Click a note to select it.

{{File > Import > Import MusicXML...}} and {{File > Export > Export MusicXML...}} exchange notation with scoring programs.

## MIDI Tools

The **MIDI Tools** button, or a right-click, offers: quantise with strength and swing, humanise, legato, fixed lengths, staccato, transpose, snap to scale, invert, velocity (set, offset, compress, expand, crescendo, diminuendo, randomise), reverse, stretch, strum, chords on each note, arpeggiate, chop into rolls, split, glue and clean up.

Selection helpers pick notes of the same pitch, the top or bottom voice, every second note, notes out of scale, loud ones, soft ones. Everything is undoable.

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
