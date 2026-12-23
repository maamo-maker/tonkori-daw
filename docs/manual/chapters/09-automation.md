# Automation

Anything with a value can move by itself: volume, pan, sends, every plug-in parameter and every effect's Dry/Wet.

## Lanes

<figure class="wide" data-shot="main-automation"><figcaption>A volume lane open under the vocal.</figcaption></figure>

Right-click a track header and choose **Automation**, then **Show volume automation** or any other parameter. [[Opt Cmd A]] toggles the volume lane on the selected tracks.

Each lane sits under its track with a header of its own.

- Click the lane's name to switch its parameter.
- **+** adds another lane. **x** hides this one. Hidden automation keeps playing.
- The header shows the value at the playhead. An amber dot means the lane has points.

## Drawing

| To | Do this |
|---|---|
| Add a point, on the grid | Click |
| Move a point | Drag it. Shift locks the direction, Cmd ignores the grid |
| Delete a point | Double-click it |
| Draw freehand | Cmd-drag |
| Curve a segment | Option-drag it |
| Move a segment whole | Drag the segment |
| Make a fine move | Hold Option |

A point's value can also be typed.

With a time selection, right-click the lane for fade in, fade out and hold across the selection, shapes and grid steps drawn into it, delete the points in it, thin out points, clear the lane, or hide it.

## Read and write

{{Transport > Automation Read}} turns the playing of automation on or off. {{Transport > Automation Mode}} chooses what a pass does.

<figure data-fig="fig/automation-modes.svg"><figcaption>The five modes. The thin line is the lane as it was, the heavy line what a pass writes.</figcaption></figure>

| Mode | What a pass does |
|---|---|
| Read | Plays the lanes and writes nothing |
| Touch | Records whatever you move while playing, and lets go when you release |
| Latch | From the first touch, holds the last value until Stop |
| Write | Writes the whole pass. Lanes you show keep their starting value, and controls you touch keep their moves |
| Trim | Your move becomes an offset over the lane's own shape, in dB on volume |

A pass is one undo step. Faders, pan and plug-in controls are all recorded, from the mixer, from a plug-in's window or from a MIDI controller.

> **Note** Sessions open in Read. A fader you move then stays where you put it. If a lane with two or more points exists for that control and Read is on, the lane drives the control, and the status bar says so when you let go.

Right-click a mixer strip, a track header or an empty part of a lane and choose **Automation** to turn one track's automation off without losing its curves, or to clear it.

## Snapshots and versions

{{Transport > Automation Snapshots}} keeps the automation's state under a name.

- **Take Automation Snapshot...** stores it.
- **Automation Versions (Recall)...** brings a stored one back.
- **Delete Automation Snapshot...** removes one.

A lane can also be **isolated**, so that no pass writes to it.

## Automation and clips

Two switches in the Transport menu tie automation to the clips.

- **Automation Moves with Clips:** move, copy or delete a clip and the automation under it goes with it.
- **Envelopes on Clips:** with lanes folded, the automation is drawn on the clips and can be worked there as in a lane.

## Clip envelopes

Right-click a clip and choose **Clip envelope**, then any parameter of its track. The envelope is drawn and worked on the clip, and it goes where the clip goes.

## Dry/Wet lanes

Every effect has a Dry/Wet control. Right-click a track or its mixer strip and choose **Automation > Dry/Wet Lanes**, then the effect. The lane opens under the track like the volume lane. A clip envelope can draw it over one clip.

## Try it

1. Select a track and press [[Opt Cmd A]].
2. Click three points into the lane and Option-drag a segment to curve it.
3. Choose {{Transport > Automation Mode > Automation Mode: Touch}}, play, and ride the fader. Stop, and press [[Cmd Z]]: the whole pass is gone.
