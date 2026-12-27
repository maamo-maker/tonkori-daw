# The Edit menu

The Edit menu cuts, copies and moves what is on the timeline, and chooses the tool, the edit mode and the grid. Everything here works while the session plays or records, and everything that changes the session is an undo step.

<figure class="wide" data-shot="win-menu-edit"><figcaption>The Edit menu.</figcaption></figure>

<div data-ref="keyset"></div>

## What a command acts on

Most edit commands look for their target in this order:

1. **A time selection**, on the tracks it covers.
2. **The selected clips.**
3. **The clips under the cursor**, on the selected tracks, or on every track when none is selected.

The cursor is the insert marker when the transport is stopped, and the playhead when it is playing. That is why [[Cmd E]] cuts where you hear, if you press it while listening.

Edits act on the **main lane**. Takes on their lanes stay as they are unless you select them.

## Undo

### {{Edit > Undo}}

Takes back the last step. The menu item names it, so you can read what will go. A session keeps at least the last 200 steps since it was opened, and Save does not clear them. (Build 79 kept 30.) Plug-in settings saved by an autosave are not steps, so Undo always takes back something you did.

### {{Edit > Redo}}

Puts back what Undo took away, until you make a new change.

> **Note** What cannot be undone says so before it happens: Revert to Saved, deleting files, and writing files to disk.

## Cut, copy, paste

### {{Edit > Cut}}

Copies, then removes. With a time selection, it takes exactly that range from the tracks it covers, and splits clips at its edges.

### {{Edit > Copy}}

Copies the time selection, or the selected clips, with their fades, gain, stretch and the automation that belongs to them.

### {{Edit > Paste}}

Pastes at the start of the time selection, or at the cursor, on the selected track. Clips copied from several tracks paste onto the same number of tracks from there down. Pasted clips from a clip group form a new group of their own.

### {{Edit > Duplicate}}

Makes a copy right after the original. What it duplicates depends on what you clicked last:

| You last clicked | It duplicates |
|---|---|
| A track header or a mixer strip | The track, with its clips, plug-ins, sends and automation, under itself. Press it again to copy the copy |
| A time selection | The range, on its tracks. The selection moves on to the copy, so pressing it again repeats the bar |
| Clips | The clips, end to end |

Duplicate leaves the clipboard alone, so what you copied earlier is still there.

### {{Edit > Delete}}

Removes the time selection from the tracks it covers, or the selected clips, or the selected tracks. In [Shuffle](#menu-edit--edit-mode) mode the gap closes, on the main lane and on the take lanes together, so takes stay aligned with the comp. In the other modes a gap is left.

## Selecting

### {{Edit > Select All}}

Selects every clip on the main lanes of every track.

### {{Edit > Clear Selection}}

Lets go of clips, tracks and the time selection. [[Esc]] also closes Listen Mode and cancels a running job.

## Dividing and joining

### {{Edit > Split at Insert Marker / Selection}}

Cuts the selected clips at the cursor. With a time selection, cuts at both of its edges on its tracks. With nothing selected, cuts every clip under the cursor. A split changes no sound: the two pieces play what the clip played. A clip in a clip group is split in every clip of its group.

### {{Edit > Heal Separation}}

Joins pieces that were one clip. The pieces must touch, come from the same file, follow on in that file, and have the same gain, speed and direction. The last piece's fade-out is kept. The status bar says how many joins were healed.

### {{Edit > Consolidate}}

Makes one clip of what is selected, on each track.

- **Pieces of one take, end to end:** they are healed. Nothing is rendered.
- **Anything else:** the audio is rendered to a new 32-bit file in the session's audio folder, and one clip replaces the pieces. The render is taken before the track's plug-ins and fader, so the mix does not change.
- **With a time selection:** the new clip is exactly as long as the selection, silence included.
- **MIDI clips** become one MIDI clip.

A muted clip is rendered as silence, as it plays. One Undo puts the pieces back.

## Trim

<figure data-shot="win-menu-edit--trim"><figcaption>Edit › Trim.</figcaption></figure>

### {{Edit > Trim > Trim Clip Start to Cursor}}

Moves the start of the clip to the cursor. The sound stays where it is in time. The audio before it is hidden, not deleted: drag the edge to bring it back.

### {{Edit > Trim > Trim Clip End to Cursor}}

The same, for the end.

### {{Edit > Trim > Trim Clip to Selection}}

Trims every clip that overlaps the time selection, so that only what is inside is left.

## Cursor and selection

The arrow keys, for moving and selecting without the mouse. After a click on the loop, Up and Down move the loop instead: see {{Transport > Loop Selection}}.

<figure data-shot="win-menu-edit--cursor-and-selection"><figcaption>Edit › Cursor and Selection.</figcaption></figure>

### {{Edit > Cursor and Selection > Track Above}}

Goes to the track above. The insert marker keeps its time. Selected time goes with it.

### {{Edit > Cursor and Selection > Track Below}}

The same, below.

### {{Edit > Cursor and Selection > Extend Selection Left}}

Selects time from the insert marker back to the grid line before. Each press goes one line further. It also takes back what {{Edit > Cursor and Selection > Extend Selection Right}} selected.

### {{Edit > Cursor and Selection > Extend Selection Right}}

The same, forwards.

### {{Edit > Cursor and Selection > Extend Selection Up}}

Adds the track above. With time selected, the selection reaches that track too.

### {{Edit > Cursor and Selection > Extend Selection Down}}

Adds the track below.

## Nudge

<figure data-shot="win-menu-edit--nudge"><figcaption>Edit › Nudge.</figcaption></figure>

### {{Edit > Nudge > Nudge Left}}

Moves the selected clips earlier by one nudge step. With no clip selected, it moves the time selection. With neither, it moves the insert marker, and while the session plays it moves the playhead. After a click on the loop, it moves the loop.

### {{Edit > Nudge > Nudge Right}}

The same, later.

The seven commands below choose the step. The chosen one is ticked, and the app remembers it.

### {{Edit > Nudge > Nudge by the Grid}}

One division of the current grid. This is the default.

### {{Edit > Nudge > Nudge by 1 Sample}}

One sample at the session's rate. For lining up two microphones by phase.

### {{Edit > Nudge > Nudge by 1 ms}}

One millisecond, about 34 cm of air.

### {{Edit > Nudge > Nudge by 10 ms}}

Ten milliseconds. For feel.

### {{Edit > Nudge > Nudge by 100 ms}}

A tenth of a second.

### {{Edit > Nudge > Nudge by 1 Frame}}

One frame at the session's timecode rate. For moving a sound against picture.

### {{Edit > Nudge > Nudge by 1 Bar}}

One bar, at the metre where the clip is.

## Time

### {{Edit > Insert Silence}}

Opens time. Everything after moves later.

| There is | It inserts | On |
|---|---|---|
| A time selection | Its length, at its start | The tracks it covers |
| No selection, and Loop is on | The loop's length, at the cursor | Every track |
| Neither | One 4/4 bar (4 beats), at the cursor | Every track |

### {{Edit > Delete Time}}

Removes the time selection, or the loop range if there is none, and closes the gap: everything after moves earlier.

> **Caution** Delete takes the sound out and leaves the time. Delete Time takes the time out too. Use Delete Time to shorten a song, not to clean a track.

### {{Edit > Spot Clip...}}

<figure data-shot="ask-spot-clip"><figcaption>Spot Clip takes any of the time formats named in its line.</figcaption></figure>

Places the selected clip at a time you type.

| You can type | Example |
|---|---|
| Bars, beats and ticks | 17.1.000 |
| Timecode | 01:02:03:04 |
| Minutes and seconds | 1:23.456 |
| Samples | 96000 |
| Seconds | 1.5 s |

## Source-destination editing

The full method, with a drawing, is in [Source-destination editing](#source-destination). A point is set where the playhead is while you listen, or at the insert marker when stopped. Select the track first; the point remembers it.

<figure data-shot="win-menu-edit--source-destination-pyramix"><figcaption>Edit › Source-Destination (Pyramix).</figcaption></figure>

### {{Edit > Source-Destination (Pyramix) > Set Source In}}

Marks where the wanted part of a take begins. With a take selected on its lane, that lane becomes the source, and a grouped take is taken from every track of its group.

### {{Edit > Source-Destination (Pyramix) > Set Source Out}}

Marks where it ends.

### {{Edit > Source-Destination (Pyramix) > Set Destination In}}

Marks where it goes in the master.

### {{Edit > Source-Destination (Pyramix) > Set Destination Out}}

Marks where it must end, or where the material it replaces ends. As soon as three points are set the status bar says "ready" and which kind of edit it will be.

### {{Edit > Source-Destination (Pyramix) > Source-Destination Edit (Overwrite)}}

Copies the source over the destination, with a crossfade at each end (10 ms unless changed). The insert marker and Destination In move to the end of the edit, ready for the next one.

### {{Edit > Source-Destination (Pyramix) > Source-Destination Edit (Insert)}}

Copies the source in at Destination In, and moves what follows later by its length.

### {{Edit > Source-Destination (Pyramix) > Clear Source-Destination Points}}

Removes all four points.

### {{Edit > Source-Destination (Pyramix) > Take Layout}}

Shows the take lanes of the selected tracks, or of the selected take's group, and makes the takes the source and the main lanes the destination. Mark Source In and Out on a take, Destination In on the main lane, and make the edit.

## Tool

Each tool has a number and a letter. What each does on a clip is in [Tools and edit modes](#tools).

<figure data-shot="win-menu-edit--tool"><figcaption>Edit › Tool.</figcaption></figure>

### {{Edit > Tool > Smart Tool}}

The everyday tool: it changes with where the pointer is on a clip. Upper half: select time. Lower half: move. Edges: trim. Top corners: fades.

### {{Edit > Tool > Range Tool}}

Selects time across one or more tracks.

### {{Edit > Tool > Grab Tool}}

Moves clips. Option copies.

### {{Edit > Tool > Trim Tool}}

Trims clip edges.

### {{Edit > Tool > Fade Tool}}

Draws fades and crossfades.

### {{Edit > Tool > Cut Tool}}

Splits clips where you click.

### {{Edit > Tool > Audition Tool}}

Plays the audio under the pointer as you drag, forwards or backwards.

## Edit Mode

The mode says what happens to the clips around an edit.

<figure data-shot="win-menu-edit--edit-mode"><figcaption>Edit › Edit Mode.</figcaption></figure>

### {{Edit > Edit Mode > Slip Mode}}

Clips go exactly where you put them. Nothing else moves.

### {{Edit > Edit Mode > Grid Mode}}

Clips, edges, fades and selections land on the grid. Hold [[Cmd]] while you drag to be free of it.

### {{Edit > Edit Mode > Shuffle Mode}}

Clips butt up against each other. Deleting closes the gap; inserting pushes what follows along.

### {{Edit > Edit Mode > Spot Mode}}

Clicking a clip opens the Spot window, so you type its time instead of dragging it.

## Grid

<figure data-shot="win-menu-edit--grid"><figcaption>Edit › Grid.</figcaption></figure>

### {{Edit > Grid > Narrow Grid}}

The next finer division.

### {{Edit > Grid > Widen Grid}}

The next coarser division.

### {{Edit > Grid > Triplet Grid}}

Turns the current division into its triplet, and back.

### {{Edit > Grid > Snap to Grid}}

Switches between Grid mode and Slip mode.
