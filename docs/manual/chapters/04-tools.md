# Tools and edit modes

The tools decide what the mouse does. The edit modes decide what happens to the clips around an edit. Both come from Pro Tools' grammar, on keys that sit beside Ableton Live's.

## The seven tools

Each tool is on a number and on the first letter of its name.

| Tool | Keys | What it does |
|---|---|---|
| Smart | [[1]] or [[S]] | Changes with where the mouse is on a clip. The everyday tool |
| Range | [[2]] or [[R]] | Selects time |
| Grab | [[3]] or [[G]] | Moves clips. Option copies |
| Trim | [[4]] or [[T]] | Trims clip edges |
| Fade | [[5]] or [[F]] | Draws fades |
| Cut | [[6]] or [[C]] | Splits clips where you click |
| Audition | [[7]] or [[A]] | Plays the audio under the mouse as you drag, forwards or back |

They are also under {{Edit > Tool}} and on the toolbar.

## The Smart Tool

With the Smart Tool, one clip offers every common edit, by where you take hold of it.

<figure data-fig="fig/smart-tool.svg"><figcaption>The Smart Tool's places on a clip.</figcaption></figure>

- **The top corners** drag the fades. Option-drag bends the curve. A double-click on a fade opens the fade editor.
- **The edges** trim. Option-drag an edge to time-stretch the clip.
- **The upper half** selects time.
- **The lower half** moves the clip. Option copies it.

## Several clips at once

Select clips with Cmd-click or Shift-click, or by dragging across tracks. Then, as in Live:

- Dragging one selected clip's edge trims all of them by the same amount. Each stops at its own audio.
- Dragging its fade gives all of them the same fade. Option-drag gives them the same shape.
- The Cut tool, or [[Cmd E]], cuts all of them.
- The right-click menu (fades, reverse, mute, split, delete) acts on all of them.

## The four edit modes

| Mode | Key | What it does |
|---|---|---|
| Slip | [[Opt 1]] | Clips move freely and may overlap |
| Grid | [[Opt 2]] | Clips, edges and fades land on the grid |
| Shuffle | [[Opt 3]] | Clips close up or make room, so nothing overlaps and no gap is left |
| Spot | [[Opt 4]] | A clip you take hold of asks for its exact start |

{{Edit > Spot Clip...}} [[Opt Cmd P]] types a clip's exact start in any mode.

## The grid

| To | Keys |
|---|---|
| Narrow the grid | [[Cmd 1]] |
| Widen the grid | [[Cmd 2]] |
| Triplet grid | [[Cmd 3]] |
| Snap on or off | [[Cmd 4]] |

Choose **Free** in the toolbar's grid menu and nothing snaps. Choose a value and everything does.

Hold [[Cmd]] while you drag to be free of the grid for that drag.

As you drag, the line you are on lights up, and the place you will land and the grid's value show beside the pointer. The clip rests on each line and slides to the next. A trackpad that can give a light tick gives one for each line you take. The clip shows its waveform all the way, over the grid of the track it will land on, so you can set an attack on a line by eye.

{{View > Grid Lines}} sets how the lines look: Dim, Standard or Bright, at 25 to 100 percent.

## Selecting time

Drag in the upper half of a clip with the Smart Tool, or anywhere with the Range tool. The selection is drawn as a band of light with a lit edge. [[Esc]] clears it.

A time selection is what many commands act on: Split cuts at both its edges, Loop Selection loops it, fades are created across it, and Consolidate renders every clip under it.

## Cut, copy, paste, duplicate

| To | Keys |
|---|---|
| Undo, redo | [[Cmd Z]], [[Shift Cmd Z]] |
| Cut, copy, paste | [[Cmd X]], [[Cmd C]], [[Cmd V]] |
| Duplicate | [[Cmd D]] |
| Delete | [[Delete]] |
| Select all clips | [[Cmd A]] |
| Split at the insert marker, or at both edges of the time selection | [[Cmd E]] |
| Insert silence | [[Cmd I]] |
| Delete time and close the gap | [[Shift Cmd Delete]] |

Paste goes to the insert marker on the selected track. The Edit menu names what Undo will undo.

**Duplicate** works as in Live. After a click on a track's header or strip it duplicates the track, with its plug-ins and automation. Otherwise it duplicates the time selection, or else the selected clips. Copies go right after the original and replace what lies there. The clipboard is untouched.

**Insert Silence** inserts the loop's length when the loop is on, or one bar.

## Nudge

[[←]] and [[→]] nudge the selected clips. {{Edit > Nudge}} sets the step: the grid, 1 sample, 1, 10 or 100 ms, 1 frame or 1 bar. Nudge moves clips, or the time selection, or the playhead while playing.

## Trim to the cursor

| To | Keys |
|---|---|
| Trim the clip's start to the cursor | [[Opt []] |
| Trim the clip's end to the cursor | [[Opt ]]] |
| Trim the clip to the time selection | [[Opt Shift Cmd T]] |

## Scrub and shuttle

The Audition tool plays the audio under the mouse as you drag. Holding Ctrl while trimming scrubs the edge you are moving.

{{Transport > Shuttle}} runs the transport from the keypad with Ctrl held: 1, 4 and 7 play backwards at 4 times, 1 time and a quarter speed; 3, 6 and 9 play forwards; 5 stops. **Back and Play** [[Ctrl Keypad 0]] backs up 2 seconds and plays.

**Tab to Transient** steps the edit cursor through the selected audio clip's attacks: [[Ctrl Tab]] to the next, [[Ctrl Opt Tab]] to the previous.

## Overwrite on drop

A clip dropped onto another overwrites what it lands on. Hold [[Shift Cmd]] as you release to put it on a take lane instead. {{Clip > Overwrite on Drop}} turns overwriting off for the session. A drop is one undo step.
