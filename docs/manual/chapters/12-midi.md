# The MIDI editor

The MIDI editor has three faces: a piano roll, a drum grid and a score.

## Open it

Double-click a MIDI clip. Or right-click it and choose **Open in Piano Roll**, **Drum Editor** or **Score**.

| Editor | Keys |
|---|---|
| Piano roll | [[Opt Cmd E]] or [[Opt Cmd 3]] |
| Drum editor | [[Opt Cmd D]] |
| Score | [[Opt Cmd S]] |

To start from nothing, right-click empty space on a track and choose **New MIDI clip here**, or press [[Shift Cmd M]].

<figure class="wide" data-shot="main-midi-docked"><figcaption>The editor docked under the arrangement.</figcaption></figure>

The editor opens **docked under the arrangement**, fitted to the clip. **Window** pops it out and **Dock** puts it back.

When its clip is deleted, the editor closes. **Edit > Undo** brings the clip back; double-click it to open it again. With several clips open, the one deleted leaves the editor and the others stay.

## The piano roll

<figure class="wide" data-shot="part-midi-roll"><figcaption>The piano roll, in a window of its own.</figcaption></figure>

Tools: Select, Draw, Erase and Split. They are on the bar at any width. **Draw is the pencil**: its button bears one, and while it is on the pointer over the notes is a pencil that draws with its tip. **Pencil** in the notes' right-click turns it on and off.

[[B]] is Draw and [[E]] is Split; press for the tool and again to go back, or hold the key and the tool lasts as long as you hold it.

The rows of the black keys are a shade darker than the rows of the white keys, in every colour scheme. The row under the pointer is lit across the editor, and its key is lit and says its name. While the session plays, each note lights as the playhead reaches it.

| To | Do this |
|---|---|
| Draw a note | Double-click, or Cmd-click |
| Draw a run of notes | With Draw, drag: a note on every grid step. It follows your pitch; with [[Opt]] it keeps to one row |
| Take a note out | With Draw, click it. Drawing over notes rubs them out |
| Move notes | Drag. Shift locks the direction. Cmd turns the grid off for that drag, or on when Snap is off |
| Leave a copy | Opt-drag, or press Opt on the way |
| Resize | Drag an edge |
| Stretch notes in time | Drag one of the two markers over the ruler. Past the other one, they play back to front. Opt-drag between them: one side longer, the other shorter |
| Split | With Split, click a note; drag inside it to move the place; draw a line across several; with [[Opt]], up and down for equal parts |
| Select | Click, Shift-click, or drag across empty space |
| Place the cursor | Click empty space, or the ruler. Play, Paste and Split begin there |
| Hear and select a row | Click its key |

A note put over another of its pitch takes the part it covers.

Notes show their velocity in colour. The key and scale shade the rows, and belong to the clip: a new clip begins with the last ones you chose. **Fold** shows only the pitches in use, and **Ghosts** shows the track's other clips. Right-click a key for **Note names**: sharps, flats, by the key, both, or MIDI numbers.

The **strip** over the ruler is the whole clip, with a window over the part in view. Drag the window to scroll, its edges to show more or less, up or down to zoom. Drag across the ruler to scroll, up or down in it to zoom. Cmd-wheel zooms, and Option-wheel changes the row height.

The keyboard at the left is drawn in depth. A played key pivots down from its back edge, further for a harder note, and springs back on release. A key held by the sustain pedal stays down. **Hear** over it turns the sound of clicked, drawn and moved notes on and off.

## The clip, from inside it

The foot of the ruler shows the clip: a flag at its start, one at its end, and a bar over the part that repeats.

| To | Do this |
|---|---|
| Make the clip longer or shorter | Drag a flag. Clicked, [[←]] and [[→]] move it by the grid |
| Make it repeat | **Repeat** in the notes panel, or right-click the ruler. It repeats for as long as the clip lies in the arrangement: drag the clip's end there for more |
| Set what repeats | Drag the bar, or one of its ends |
| With the bar clicked | [[←]] [[→]] move it by the grid, [[↑]] [[↓]] by its length. With [[Cmd]]: longer, shorter, double, half. [[Cmd D]] doubles it with its notes |
| The time you selected, again | [[Shift Cmd D]] |
| Take that time out | [[Shift Cmd Delete]] |
| Put empty time in | [[Cmd I]]: as much as is selected, else a bar at the cursor |
| Keep only that time | [[Shift Cmd J]] |
| Split the clip in the arrangement | [[Shift Cmd E]], at the ends of the time selected or at the cursor |

## Several clips at once

Select several MIDI clips and open them together. A bar for each stands over the ruler, in its colour: click one to bring its clip to the front, drag its end to change its length.

What you do to notes happens in every clip that has some selected: moving, transposing, quantising, the panel's buttons and the tools. Copied notes go into the clip they fall in, and a run you draw goes on from one clip into the next.

[[N]] is **Focus**: only the clip in front can be touched, and the others turn grey. Hold it for as long as you need it.

## Find and select

[[Cmd F]] opens a bar of filters: **Pitch**, **Velocity**, **Chance**, **Length**, **Time**, **Condition**, **Every** and **Scale**. Turn one on and set it: what fits is selected at once. Several together narrow it down, and **Not** turns one round. Time selected first becomes the **Time** filter's own. **Done** closes the bar and keeps the selection.

## Keys

| Key | Does |
|---|---|
| [[←]] [[→]] | Selected notes: by the grid. None selected: the cursor |
| [[↑]] [[↓]] | Transpose: a semitone, or a step of the scale. With Shift, an octave |
| [[Shift ←]] [[Shift →]] | Longer, shorter. None selected: select time from the cursor |
| [[Opt ↑]] [[Opt ↓]] | Select the next note, the one before. With Shift, add it |
| [[Opt ←]] [[Opt →]] | The same in the note's own row. None selected: the cursor to where a note begins or ends |
| [[Cmd ↑]] [[Cmd ↓]] | Velocity. With Shift, its range; with Opt, the chance |
| A number, then [[Return]] | That velocity |
| [[Return]] | The time selected, or the notes in it |
| [[Home]] [[End]] | The cursor to the clip's start, its end |
| [[B]] and [[E]] | Draw, Split. Held: while held |
| [[1]] to [[4]] | Select, Draw, Erase, Split, with no note selected |
| [[Cmd E]] | Chop the selected notes on the grid. Then [[Cmd ↑]] [[Cmd ↓]] for more or fewer parts. None selected: split at the cursor |
| [[0]] | Deactivate |
| [[F]] and [[G]] | Fold to the pitches in use, to the scale |
| [[K]] | Shade the scale's rows |
| [[Cmd G]] and [[Shift Cmd G]] | A probability group, and none |
| [[N]] | Focus |
| [[Z]] and [[X]] | Zoom to the selection, and back |
| [[W]] and [[H]] | The clip's length across, its notes' height |
| [[+]] and [[-]] | Zoom. With Opt, the rows' height |
| [[Page Up]] [[Page Down]] | An octave up, down. With Shift a row; with Cmd, across |
| [[Cmd J]] | Join |
| [[Opt Cmd J]] | Fit to the time selection |
| [[Cmd 1]] [[Cmd 2]] [[Cmd 3]] | Finer grid, wider grid, triplets and back |
| [[Cmd 4]] and [[Cmd 5]] | Snap; a grid that follows the zoom |
| [[Q]] or [[Cmd U]], and [[Shift Cmd U]] | Quantise to the value chosen for it, and its settings |
| [[L]] | Legato |
| [[Cmd F]] | Find and select |
| [[Cmd Return]] | Apply the open tool |

## The bar

| Control | What it does |
|---|---|
| Notes | Shows and hides the panel at the left |
| Piano Roll, Drums, Score | The three faces of the same clip |
| Select, Draw, Erase, Split | The tools. Draw is the pencil |
| Grid | From 8 bars to 1/64, with triplets and dotted values of 1/2 to 1/64; **Adaptive**, which follows the zoom; or **Free**. Drawing, moving and the drum steps use it. A bar is a bar in any metre |
| Snap | Notes land on the grid. Hold [[Cmd]] while you drag to move freely |
| Quantise, and the box beside it | The button quantises the selected notes, or all of them. The box says to what: **Grid**, the editor's own grid, or a value of its own from 1 bar to 1/64, with triplets and dotted values |
| Key and scale | Shades the rows of the scale. Snap to Scale, the chords and the score's key signature use it |
| K | Shows the scale's rows |
| Fold | Only the pitches in use. In the drum grid it says **Used** |
| Ghosts | The notes of the track's other clips, faintly |
| MIDI Tools | The [menu of tools](#midi--midi-tools) |
| The lane's menu | What the lane under the notes shows. The lane's own name, at its left, opens the same list |
| Step | [Step input](#midi--step-input) |
| Window, Dock | A window of its own, or back under the arrangement |
| » | In a narrow editor, what the bar has no room for: the least needed first. Nothing is cut off |

Each clip keeps its grid and Snap for as long as the session is open. Zoomed out, the lines of a fine grid thin out to every second or fourth, then to beats and bars; notes still land on the grid you chose.

## The notes panel

The panel at the left has three tabs.

### Notes

Numbers for the selected notes, and buttons that work on them, or on all when none is selected. Drag a number up or down, or double-click it to type.

| Part | Controls |
|---|---|
| Velocity | The velocity, how far it may differ each time, and the release. **Randomise** by a number. **Ramp** from one number to another |
| Chance | How likely the note is to play. **Randomise** lowers each by up to a number. **Group: one** makes a group of which one note plays each time, by their chances. **Group: all** makes one that plays whole or not at all |
| Pitch | **Transpose** by a number, **Fit to Scale**, **Invert**. **Add Interval** puts another note so far from each; press again for a third voice. With a scale set, all count in its steps |
| Time | **Stretch** by a number, **/2** and **x2**. **Set Length** to the grid, the time selected or a value. **Humanise** by part of a grid step. **Reverse**, **Legato** |
| Clip | **Repeat**, where what repeats begins and how long it is, **Double Loop**, **Crop** |

### Transform

Changes the notes you have: those selected, else those in the time selected, else all that are heard. With **Auto** on, a tool applies as you move its controls, and each change replaces the last. Turn Auto off and what it did is taken back; then **Apply**, or [[Cmd Return]], applies it. **Reset** gives the tool its first numbers. **Seed** is the number of a roll of the dice: another number, another result, and the same number always gives the same.

| Tool | What it does | Controls |
|---|---|---|
| Arpeggiate | Plays a chord's notes one after another | Style (18), Rate, Gate, Distance and Times (it goes on that far each time through), Seed |
| Chop | Cuts notes into parts | Parts (2 to 64), which parts sound, Emphasis of the first, First part longer, Variation, Seed |
| Connect | Fills the gaps between notes with steps of the scale | Rate, Spread, Density, Velocity, Tie, Seed |
| Ornament | Adds a flam, or grace notes from above, below or at the pitch | Kind, Notes (1 to 8), Apart, Velocity, Chance, Seed |
| Quantize | Moves notes toward the grid | Grid, Amount, Swing, Ends too |
| Recombine | Rotates, mirrors or shuffles one property and leaves the rest | What (Pitch, Length, Velocity, Position), How, Rotate by, positions from note to note or by grid steps, Seed |
| Span | Sets lengths | Mode (Legato, Tenuto, Staccato), Length, Fraction, Variation, Overlap, Seed |
| Strum | Spreads a chord, as a hand across strings | Low notes later, High notes later, Tension |
| Time Warp | Speeds up and slows down along the notes | A line to draw: above the middle is faster. Keep the length, Note ends too, Starts on the grid |
| Velocity Shaper | Velocities from a line you draw | Shape to begin with, Low, High, Cycles, Rotate, the length of each cycle |
| Glide | Bends each note to the pitch of the next | From: how far into the note it begins, Curve |
| Wave | A wave on each note's bend, slide or pressure | Which, Wave (six), Rate, Amount, About, Grows in over, Dies away over, Begins at, Seed |
| Chords | Builds a chord on each note, in the scale | Triad, Seventh, Sus4, Power, Octave |
| Humanize | Small errors, as a hand makes | Timing up to 40 ms, Velocity up to 40, Seed |

To draw a line: drag its points, double-click it to add one, double-click a point to take it out.

### Generate

Writes new notes into the time selected, else into the part of the clip that is heard, in the clip's scale. What it made is selected after, ready for the next tool.

| Tool | What it does | Controls |
|---|---|---|
| Rhythm | A pattern on one pitch | Pitch, Steps (up to 16), Pattern, Hits, Shift, the step's length, Split, Velocity, Accent, how often and from which step, Seed |
| Seed | Notes by chance | Lowest and Highest, Shortest and Longest, Softest and Loudest, Voices (how many at once), Density, Seed |
| Shape | A melody along a line you draw | Shape to begin with, Lowest, Highest, Rate, Density, Tie, Jitter, Velocity, Seed |
| Stacks | A chord progression | Progression to begin with; then each chord: its degree, inversion, beats, how late, and what it is made of. **+** and **−** add and take out chords |
| Euclidean | Hits spread as evenly as they can be, on four pitches at once | Pitch, hits and turn for each voice, Steps (2 to 32), the step's length, Velocity |

**Chance and velocity range** make a clip vary. A clip that varies plays a fresh roll each time round.

## Step input

Press **Step**. Each chord you play goes in at the step cursor, one grid step long, and the cursor moves on.

- [[→]] leaves a rest. With keys still held, it makes the notes a step longer.
- [[←]] goes back. With keys held, it takes the notes out.

## Chord names and note colours

Chord names stand over the notes: every chord the notes make, spelled in the key (B♭ in F, A♯ in E). Click a chord to select its notes. Right-click to copy the chords as text.

Right-click and choose **Note colours** for one of three: the track's colour by velocity, a velocity scale from blue to red, or a hue for each note name.

## Lanes

Under the notes: velocity, chance, release velocity, [each note's own bend, slide and pressure](#midi--each-note-s-own-bend-slide-and-pressure), poly pressure (per note, inside each note), modulation, expression, sustain, volume, pan, brightness, breath, pitch bend and channel pressure.

- Drag a stem's cap for that note, or for all that are selected. Its value stands beside the lane, and the note lights up in the rows. Shift-click a cap to select it. Double-click it to clear its range.
- Drag elsewhere to draw. Shift-drag draws a straight line, for crescendos. Option-drag erases.
- Click the lane's name to choose what it shows, or to show **a second lane** under it.
- Drag the line above the lanes for taller or shorter ones, or turn the wheel with [[Opt]] held.
- The shape button at the lane's left draws freehand, a line, a curve, or a sine, triangle, square or saw. A period lasts four grid steps, and the height of your drag is the depth.
- With notes selected, the velocity lane shows a frame whose handles scale, lift and tilt their velocities.

## Each note's own bend, slide and pressure

What an MPE controller plays into each note, drawn by hand. Choose **Note bend**, **Note slide** or **Note pressure** for a lane. The selected notes' lines can be drawn; the others stand behind them.

| To | Do this |
|---|---|
| Put a point on a line | Click the line, and drag |
| Move a point | Drag it. Shift moves it finely. [[Cmd]] puts it on the grid, and a bend on whole semitones |
| Take a point out | Click it |
| Bend the way between two points | Opt-drag the line |
| Make a whole line larger or smaller | Opt-drag a point. With several notes selected, all of theirs |
| Draw steps | With Draw, drag across: a level for each grid step |
| Type a value | Right-click a point |
| Clear them | Right-click the lane |

The bend lane shows as far as the bends go; right-click to choose 2, 7, 12, 24 or 48 semitones. A line you played in is shown as the few points it needs.

These are heard when the clip plays as MPE and the instrument can: the lane says so, and one click turns it on. Moving, copying, splitting and stretching a note takes its lines along.

Two tools draw them for you: **Glide**, from each note to the next, and **Wave**, a vibrato or a swell.

## Drums

<figure class="wide" data-shot="part-midi-drums"><figcaption>The drum grid.</figcaption></figure>

A step grid with General MIDI drum names. Click to add or remove a hit, drag a hit up or down for its velocity, drag across steps to paint.

Right-click a drum name for patterns: every beat, eighths, sixteenths, off-beats, backbeat, Euclidean rhythms, humanise, select, clear.

## Score

<figure class="wide" data-shot="part-midi-score"><figcaption>The score.</figcaption></figure>

The clip as notation, in the Bravura music font: treble, bass or grand staff, the session's metre, the key signature from the editor's key, note values, rests, dots, ties over bar lines, beams and accidentals. Click a note to select it.

{{File > Import > Import MusicXML...}} and {{File > Export > Export MusicXML...}} exchange notation with scoring programs.

### Writing in the score

With the score showing, these keys write and change notes. Each is one step of Undo, and changes the clip itself.

| Key | What it does |
|---|---|
| [[Opt Up]] / [[Opt Down]] | Moves the selected notes one step of the staff, spelled in the key |
| [[2]] to [[7]] | The value of the selected notes, and of the next one: 32nd, 16th, eighth, quarter, half, whole |
| [[.]] | A dot |
| [[A]] to [[G]] | Writes that note at the step cursor, in the octave nearest the last one. The cursor moves on |
| [[R]] | A rest: the cursor moves on |

**Step** puts the step cursor at the playhead. {{File > Export > Print Score to PDF...}} prints what you see.

## MIDI Tools

The **MIDI Tools** button, or a right-click on the notes, on the drum grid or in the score. A right-click on a note works on that note, unless it is one of several selected. Each tool works on the selected notes, or on all of them when none is selected. Every one can be undone.

| Menu | What is in it |
|---|---|
| Quantise: 1/16 | Quantises at once [[Cmd U]], to the value its name shows |
| Quantise to | The editor's grid, or 1 bar, 1/2, 1/4, 1/8, 1/16, 1/32, 1/64, their triplets and dotted values: chosen and done in one step, and kept for [[Cmd U]] and the Quantise button. Below them: starts and ends; gently, at 75, 50 or 25%; with swing, at 25, 50, 66 or 100% |
| Quantise Settings... | [[Shift Cmd U]]: the value, starts or ends or both, how far, and the swing |
| Humanise: 12 ms, velocity 12 | Humanises again by the amounts used last |
| Humanise by | Light (5 ms, velocity 6), Medium (12 ms, 12), Loose (25 ms, 20); timing only; velocity only; Humanise Settings, for amounts of your own |
| Grid | A fixed value from 8 bars to 1/64; **Triplet grid** [[Cmd 3]] and **Dotted grid**, which keep the value; **Adaptive grid**, from Widest to Narrowest [[Cmd 5]]; **Off** [[Cmd 4]]; Narrower [[Cmd 1]] and Wider [[Cmd 2]] |
| Length | Legato [[L]]; legato with a little overlap; the grid's length; fixed at 1/16, 1/8, 1/4, 1/2 or a bar; staccato, half the length |
| Pitch | Up or down a semitone or an octave; up a fifth; down a fourth; snap to the scale; invert |
| Velocity | Set to 127, 100, 80, 64 or 40; 10 more or less; compress, which halves the differences; expand; crescendo from 40 to 115; diminuendo from 115 to 40; randomise by 12 |
| Time and shape | Reverse; twice as long; twice as fast; strum down or up at 1/64; a slow strum at 1/32 |
| Chords and arpeggios | A triad, seventh, sus4, power chord or octave on each note; arpeggiate the chords at the grid |
| Split and join | Chop at the grid, for rolls; split at the playhead; glue neighbours of the same pitch; join the selected notes of a pitch [[Cmd J]]; remove doubles and overlaps; remove notes shorter than 1/64 |
| Select | All [[Cmd A]]; none; the opposite; the same pitches; the top or the bottom note of each chord; every second or third note; notes out of the scale; the loud (above 100) or the soft (below 50) |
| Copy, Paste, Duplicate, Delete | [[Cmd C]], [[Cmd V]], [[Cmd D]], [[Delete]] |
| Note colours | The track's colour by velocity; blue to red by velocity; a hue for each note name |
| Chord names over the notes | Shows and hides them |

Quantise keeps a note's length when it moves its start. Two notes of one pitch that land on the same line become one, and a note moved into the next one of its pitch ends where that one begins. All the settings of Quantise hold for every clip until you change them.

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
3. Open **Generate > Euclidean** and move its numbers while the clip plays.
