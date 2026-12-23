# The Inspector

The strip at the right of the Edit window. It shows whatever is selected: a clip, a track, or, with nothing selected, the session. [[Opt Cmd I]] shows and hides it.

**Every number can be typed.** Click a field, type, and press [[Return]]. A field understands more than one way of writing the same thing.

| To type | Any of these work |
|---|---|
| A place in time | `5.1.000` (bars), `00:00:12:05` (timecode), `1:02.5` (minutes), `96000 smp` (samples) |
| A length | `250`, `250 ms`, `0.25 s`, `12000 smp`, or bars, beats and ticks |
| A level | `-3`, `-3 dB` |
| A pitch | `7`, `-12`, `0.25`. The decimals are cents |

When several clips are selected, a change applies to all of them.

## A track

<figure data-shot="part-inspector-track"><figcaption>The Inspector with a track selected.</figcaption></figure>

| Control | What it does |
|---|---|
| Name | The track's name. New recordings are named after it |
| Volume | The fader's level, in decibels |
| Pan | −100 is left, 0 is the centre, 100 is right |
| Output | Where the track goes: the master, a bus, or a pair of outputs of your interface |
| Inserts | The track's plug-ins, in the order the sound passes through them. Click one to open its window. `[bypassed]` marks one that is off |
| + Add insert | The same menu as **+** in the mixer |

## A clip

<figure data-shot="part-inspector-clip"><figcaption>The Inspector with a clip selected. It is longer than the window: scroll for the fades.</figcaption></figure>

### Where it is

| Control | What it does |
|---|---|
| Name | The clip's name. The file keeps its own |
| Start | Where the clip begins. Typing here is the exact form of dragging it |
| End | Moves the right edge: it trims the clip, or uncovers more of the recording |
| Length | The same, by length |
| Offset | How far into the recording the clip begins. Change it to slip the sound inside the clip while its edges stay |
| Gain | The clip's own level, before the fader and the plug-ins. Drag, [[Opt]]-drag in steps of 0.1, [[Opt Cmd]]-drag in steps of 0.01, double-click for 0 dB |
| Mute | Silences the clip |
| Reverse | Plays it backwards. The file is not changed |
| Fades on | Uses the clip's fades. Off, it plays with hard edges |

### Time and pitch

| Control | What it does |
|---|---|
| Mode | How the clip is stretched. See the table below |
| Stretch | The length, as a percentage of the original. 200 is twice as long. [[Opt]]-drag a clip's edge to do it by eye |
| Pitch | Semitones up or down, without changing the length |
| Reset time & pitch | Back to how it was recorded |

| Mode | For |
|---|---|
| Rubber Band R3 (music, voice) | The best choice for most material: voices, mixes, sustained instruments |
| Rubber Band (percussive) | Drums and other sharp attacks |
| Signalsmith Stretch | An alternative with a softer character. Try it when R3 sounds phasey |
| SoundTouch | The lightest on the computer |
| Varispeed (pitch follows) | As a tape machine: slower is lower. Nothing is processed but the speed, so it is the cleanest |

### Warp

Markers inside the clip that you can pull in time. See [Tempo and warp](#tempo).

| Control | What it does |
|---|---|
| At transients | Puts a marker at each attack |
| To the grid | Moves the markers onto the grid |
| Clear warp | Removes them. The clip plays as recorded |
| Follow session tempo | Stretches the clip as the session's tempo changes |

### The clip gain line

A line drawn on the clip itself, for riding a level inside it. It works before the plug-ins, so a compressor sees the result.

| Control | What it does |
|---|---|
| On the clip | Click the line to add a point. [[Cmd]]-drag moves the whole line. [[Opt]]-click removes a point |
| Clear line | Removes every point |
| Show lines | Shows the line on every clip |

### Fades

**Fade in** and **Fade out** each have these.

| Control | What it does |
|---|---|
| Length | The fade's length |
| Shape | Linear (equal gain), Equal power, S-curve, Exponential, dB-linear, or Points, which you draw |
| Spec | The whole curve in one line, to copy or to type: `exponential -0.5`, `sCurve 0.3`, `dBLinear -60`, `points damped 25:-12 75:-1` |
| The preset menu | Nine curves by name, from Equal power to Pyramix-style raised cosine, then **Save current as preset...** and **Set as session auto-fade shape** |

Use **Equal gain** when the two sides of a crossfade are the same sound, such as a cut inside one take. Use **Equal power** when they are different.

## The session

<figure data-shot="part-inspector-session"><figcaption>The Inspector with nothing selected. Press Escape to get here.</figcaption></figure>

| Control | What it does |
|---|---|
| Tempo | The tempo at the start. More changes are made on the tempo strip |
| Meter | The time signature at the start |
| Display | What the main counter reads: bars and beats, timecode, minutes and seconds, or samples |
| Frames | The frame rate of the timecode, from 23.976 to 120, with drop and non-drop where both exist |
| TC start | The timecode at the start of the session. Programmes for television often begin at 01:00:00:00 |
| Auto-fades on | A very short fade on every edge that has none, so no cut can click |
| Length, Shape | The auto-fade's |
| Engine | What the app is running at now: the word length of processing and recording, the device, the rate, the buffer, and the pan law |
