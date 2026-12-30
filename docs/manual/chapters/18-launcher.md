# The clip launcher and the Sketch window

The arrangement is one way to look at your clips: laid out in time. The clip launcher is another: the same clips in a grid, each ready to start on the next bar. The Sketch window keeps ideas that have no place yet.

## The clip launcher

{{Window > Clip Launcher}} opens it. A column is a track. A row is a **scene**: clips that belong together, such as a verse.

| To | Do this |
|---|---|
| Put a clip in the grid | Click an empty slot to choose it, select the clip in the arrangement, then **Put Selected Clip in Slot** |
| Start a clip | Click its slot |
| Start a whole scene | Click the scene's name. Its clips start together, and a track whose slot in that scene is empty stops |
| Stop everything | **Stop All** |
| Go back to the arrangement | **Back to Arrangement**. The slots stop at once and every track plays its arrangement again |
| Add a row | **Add Scene** |
| Record into an empty slot | Arm its track. A ring appears in the slot. Click it, and click again to end |
| See the rest of a large grid | Turn the wheel, with Shift for sideways |

The menu at the top left says where a launch lands: on the next bar, to begin with. It can also be 2, 4 or 8 bars, a beat or a part of one, or at once. A slot is an outline when it is empty. It blinks while it waits for its bar, and is lit while it plays.

### One clip in two places

A clip in a slot is the clip in the arrangement. It is not a copy. Two linked dots at the end of its name say so.

| The same in both places | Each place's own |
|---|---|
| The notes, with each note's own bend, slide, pressure and chance | Where it starts and how long it is |
| Quantising, groove, key and scale | Its loop |
| The audio file, its gain, its gain line and its pitch | Its fades |
| Reversed or not, processed or not, warped or not | Muted or not |
| Its name, colour and comment | |
| Its envelopes | |

Move a note in the slot's piano roll, and it moves in the arrangement. Undo takes it back in both.

- The slot repeats what the arrangement plays of the clip. A MIDI clip brings all its notes, those outside its edges too, so either place can be made longer later.
- Audio that you process, warp, reverse or stretch in the arrangement is heard the same way in the slot.
- Split the clip in the arrangement, and its first part keeps the slot. The second part, and anything you copy or paste, is a clip of its own.
- One clip can be in several slots.
- An envelope moves a control of the track its clip is on. In a slot on another track it moves the same control there: the fader, the pan, or the same knob of the same plug-in. If that track has no such plug-in, the slot's clip goes without that envelope. When the clip stops, the control goes back to where you set it.

Right-click a slot for the rest:

| Item | What it does |
|---|---|
| Put Selected Clip Here | The selected clip is in this slot too |
| Put a Copy Here | A copy, which goes its own way |
| Launch | As a click does |
| Record Here | In an empty slot of an armed track. As a click does |
| Follow Action... | What the clip does once it has played. See below |
| Edit... | Opens a MIDI clip in the MIDI editor |
| Show in the Arrangement | Selects the clip's other place and scrolls to it |
| Make It a Clip of Its Own | From now on the slot no longer follows the arrangement |
| Clear Slot | Empties the slot. The clip in the arrangement stays |

### Recording into a slot

Arm a track, and each of its empty slots shows a ring. Click one. Recording begins on the next bar, or wherever the menu at the top left says a launch lands. Click the slot again and recording ends on a bar too. From that very moment the clip goes round, with no gap: this is how to build a loop while you play.

- **Record until stopped**, at the top, can be 1, 2, 4 or 8 bars instead. Then one click is enough.
- Click the slot before recording has begun, and it is called off.
- If the session is stopped, the click starts it.
- Audio is recorded as on any track, into the session's audio folder. If you stop the session in the middle, what there is so far is kept.
- A MIDI track records notes. If you play none, you get an empty clip of that length, to write in.
- One Undo takes the clip away. The audio file stays.

### Follow actions

A launched clip goes round until you stop it. It can also go on to something else by itself. Right-click it and choose **Follow Action...**, then say after how many times round, or how many beats, and what then: play again, stop, the next clip, the previous, the first, the last, any clip, any other clip, or back to the arrangement.

Clips that touch, with no empty slot between them, are a **group**, and most choices stay inside it. An empty slot sets one chain apart from another on the same track.

Give it a second choice under **Or**, and the slider says how often it is that one. An arrow at the end of a slot's name says it has a follow action. Hold the mouse over it to read what it is.

### Launching from pads

**Pads...** opens a small panel. Press **Learn Pads**, then three pads of your device: the one at the top left, the one to its right, and the one under the first. That is enough to know the whole grid, eight by eight or four by four. You can go on and press a button for the first scene, one for the second, and one for Stop All, or press **Done**.

- A pad does what a click on its slot does, recording included.
- The pads show the part of the grid that the window shows.
- While **Pads launch the clips** is on, the pads do only that. The device's other keys and knobs still reach your tracks.
- Pads with lights show what is stopped, waiting, playing and recording. Devices differ in their colours: choose the set that looks right, or turn the lights off.

### Tempo

A launched clip follows the session's tempo. At the tempo it was put there with, it is the file's own samples, untouched. When the tempo changes it is stretched, by the method you chose for the clip in the arrangement, or by the one that suits music best. A loop comes round without a seam at any tempo.

## The Sketch window

{{Window > Sketch}} is a pad for ideas. They are saved with the session, on a hidden track of their own.

| Button | What it does |
|---|---|
| New Idea from Selected Clip | Keeps the selected clip, audio or MIDI, as an idea |
| Add Audio Loop... | Keeps a file as an idea, rounded up to whole bars |
| Play, Stop | Starts the idea at the next bar, and stops it |
| To Arrangement | Places it at the insert marker, on the selected track or a new one, 1, 2, 4 or 8 times |
| To Launcher | Puts it in the launcher's next free slot |
| Rename, Delete | Undo brings a deleted idea back |

## Try it

1. Open the launcher and click the first slot of a track.
2. Click a clip of that track in the arrangement, then **Put Selected Clip in Slot**.
3. Click the slot. It starts on the next bar.
4. Right-click it, choose **Edit...**, and move a note. Look at the arrangement: it moved there too.
5. Arm another track, click one of its empty slots, play for two bars and click it again.
