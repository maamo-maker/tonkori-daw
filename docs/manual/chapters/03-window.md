# The Edit window

The Edit window is where a session is laid out in time. Everything in it works while the session plays or records.

<figure class="wide" data-shot="main-edit"><figcaption>The Edit window, with a song playing. Click any picture in this manual to see it full size.</figcaption></figure>

## What stands where

<figure class="wide" data-fig="fig/edit-window.svg"><figcaption>The Edit window in plan, with its measures in points. Every size is a rung of the Modulor ladders.</figcaption></figure>

- **The skin light** is the 3-point line along the very top. It is the master level as light, averaged over 3 seconds: ink when quiet, ochre above −18 dBFS. Where the master goes over (above −0.3 dBFS) a vermilion mark stays at that place in the session. Click the line to clear the marks.
- **The bars** at the top hold the transport, the counters and the tools. They carry the Tonkori tree.
- **The ruler** carries the markers, the loop, punch points and, when shown, the tempo strip and the CD strip.
- **Track headers** stand at the left: name, colour, input, record, mute and solo, and the track's insert slots.
- **The lanes** hold the clips. Automation lanes and take lanes open under their track.
- **The Inspector** at the right shows what is selected: a clip's gain, fades, stretch and pitch, a track's settings, and the session's frame rate and start timecode. [[Opt Cmd I]] shows and hides it.
- **The mixer** docks under the tracks, or floats in its own window. [[Opt Cmd M]] shows and hides it. The MIDI editor docks in the same place.
- **The status bar** at the bottom reports what just happened, and the state of the timecode chase.

## The transport bar

| Control | What it does |
|---|---|
| The tree | The app's mark |
| To the start | Puts the insert marker at the start. [[Home]] |
| Play | Plays from the insert marker, and stops. [[Space]] |
| Record | Records on the armed tracks. [[F9]] |
| Loop | Turns the loop on or off. The loop is the range you drag in the strip above the ruler. [[Shift L]] |
| Punch | Records only inside that range. [[Shift Cmd P]] |
| Metronome | The click. [[O]] |
| Follow | Keeps the playhead in view. [[Opt Shift F]] |
| The counter | Two readings of the position. Click for the next format, double-click to type a place to go to |
| bpm | The tempo. Double-click to type it |
| 4/4 | The meter. Change it in the Inspector with nothing selected |
| Inspector, Mixer | Show and hide them |
| Audio | The Audio page of Settings |
| Plug-ins | The Plug-in Manager |

## The tool bar

| Control | What it does |
|---|---|
| Smart | One tool for most work: near the top corners it fades, at the edges it trims, on the upper half it selects time, on the lower half it moves. Keys S or 1 |
| Range | Selects time across tracks. R or 2 |
| Grab | Moves clips. G or 3 |
| Trim | Moves clip edges. T or 4 |
| Fade | Drags fades from either half. [[Opt]]-drag bends the curve. F or 5 |
| Cut | Cuts a clip in two where you click. C or 6 |
| Audition | Drag to hear the sound under the mouse, forwards or backwards. A or 7 |
| Slip, Grid, Shuffle, Spot | The four edit modes. [Tools and edit modes](#tools) describes them |
| 1/16 | The grid's value, from a bar to a sixty-fourth, or **Free**: nothing snaps. [[Cmd 1]] narrower, [[Cmd 2]] wider, [[Cmd 4]] snap on or off |
| 3 | Triplets. [[Cmd 3]] |
| Auto-fade | Shows the session's shortest edge fade, and switches it. [[Shift F]] |
| Insert | Where the insert marker is |
| Import | Brings in audio. [[Shift Cmd O]] |
| Collapse | Every track to one thin row, and back. [[Opt U]] |
| Export | {{File > Export > Export Mix...}} |

With several clips selected, Trim, Fade and Cut act on all of them.

## A track header

| Control | What it does |
|---|---|
| The coloured edge | The track's colour. Right-click the header to change it |
| The arrow | Collapses this track. [[Opt]]-click for every track |
| The name | Double-click to rename |
| FX | The track's plug-ins, and how many. Click for each one's window, bypass, or to add another |
| A | Shows and hides the automation lanes. They play either way |
| R | Arms the track for recording |
| I | Input monitoring: automatic, on or off |
| M, S | Mute and solo |
| No input | What the track records: an input of the interface, a MIDI device, or another track, before its effects, after them, or after the mixer |
| L | Opens the take lanes. Dimmed until there are takes |
| The slider and the knob | Volume and pan, on tracks tall enough to show them. Double-click for 0 dB and for the centre |
| The number | The track's place in the list. A bus says BUS |

## Moving through time

| To | Do this |
|---|---|
| Play from the insert marker, or stop | [[Space]] |
| Continue from where you stopped | [[Shift Space]] |
| Play from the session's start | [[Shift Return]] |
| Put the insert marker at the start or the end | [[Home]] or [[End]] |
| Put the insert marker where the playhead is | [[Shift Cmd Space]] |
| Play the selection once | [[Opt Shift Space]] |
| Put the loop on the selection | [[Cmd L]] |
| Follow the playhead | [[Opt Shift F]] |

What a click does to the insert marker:

| You click | The marker goes |
|---|---|
| An empty part of a track | There. If the session is playing, it plays on from there |
| The ruler | There, and it plays on from there |
| A clip's bar | To the clip's start. What is playing plays on |
| The upper half of a clip | To the place you clicked. What is playing plays on |

Drag to select time, and the marker goes to the start of what you selected. [[Shift]] and a click makes the selection reach to there.

Play starts at the marker, with the loop on or off. While you record, no click moves the playhead.

A zoom, a scroll or an edit by hand while playing pauses Follow. Stop, or [[Opt Shift F]], brings it back.

## With the arrow keys

| To | Keys |
|---|---|
| Move the selected clips, else the selected time, else the marker | [[←]] and [[→]] |
| Go to the track above or below, at the same time | [[↑]] and [[↓]] |
| Select time from the marker on, a line of the grid at a time | [[Shift ←]] and [[Shift →]] |
| Select the track above or below too | [[Shift ↑]] and [[Shift ↓]] |
| Move the loop, after a click on it | [[←]] and [[→]]; by its own length, [[↑]] and [[↓]] |
| Make the loop longer or shorter; double or halve it | [[Cmd →]], [[Cmd ←]]; [[Cmd ↑]], [[Cmd ↓]] |

## Zoom

Press in the ruler and drag. Down zooms in, up zooms out, and the moment you pressed stays under the mouse. Across moves the timeline, at any zoom. With [[Shift]], a drag across selects time on every track. Double-click the ruler to see the whole of the time selection, or the whole session when there is none. The mouse wheel or a pinch over the ruler also zooms.

| To | Keys |
|---|---|
| Zoom in, zoom out | [[+]] and [[-]] |
| Fit the whole arrangement to the window | [[W]] |
| Zoom to the selection, and back | [[Z]] and [[X]] |
| Full screen | [[Ctrl Cmd F]] |

Zoom commands and page turns ease into place. {{Settings > Appearance > Motion}} can reduce that movement.

## Track heights

Drag a track's bottom edge to size it. The selected tracks size together, and with Option held, every track does. The arrow left of a track's name collapses it to one row. Option-click that arrow, or press [[Opt U]], to collapse every track. Press it again and each returns to its own height.

## Everything answers a right-click

Right-click anything to see what you can do with it. Menu items show their shortcuts.

- **A clip:** edit, trim, fades, gain, takes, ARA editors, convert to MIDI, find similar, source-destination.
- **Empty space on a track:** insert a marker, play from here, paste, time-selection edits, new tracks, import, tools, modes, grid, zoom.
- **The ruler:** loop, punch, markers, zoom, time format.
- **Also:** markers, track headers, take lanes, the video track, mixer strips, plug-in slots, sends, the toolbar and the Inspector.

## Windows

Tool windows float above the main window while Tonkori is the active application. When you switch to another application they let it cover them. Keyboard shortcuts work from every window.

| Window | Open it with |
|---|---|
| Mixer, floating | {{Window > Show/Hide Mixer}} [[Opt Cmd M]] |
| Mixer, docked under the tracks | {{Window > Dock Mixer in the Main Window}} |
| Floating Transport | {{Window > Floating Transport}} [[Opt Cmd 1]] |
| Meter Bridge | {{Window > Meter Bridge}} [[Opt Cmd J]] |
| Track List | {{Window > Track List...}} [[Ctrl Opt Cmd T]] |
| Marker List | {{Window > Marker List}} [[Opt Cmd K]] |
| Clip List | {{Window > Clip List...}} |
| Content Browser | {{Window > Content Browser}} |

**The Floating Transport** has a counter that reads timecode, bars and beats, both at once, or minutes and seconds. Click it for the next format, right-click to choose, double-click to type a position to go to. Its text grows with the window, so it reads from across the room.

**Window configurations** save an arrangement of the windows under a name and bring it back: {{Window > Window Configurations}}.

**The Content Browser** searches, auditions and inserts from a library folder of your own. Sessions refer to those files; they do not copy them.

## Markers

Press [[M]] to add a marker at the insert marker. [[Opt ←]] and [[Opt →]] step through them. In the ruler's marker strip, double-click to add or rename a marker, drag to move it, Option-click to delete it. The **Markers** menu lists every marker with its position.

## Text you can read

{{Window > Text Size}} offers four sizes, for every window at once. [[Ctrl Opt =]] makes text larger and [[Ctrl Opt -]] smaller. The mixer grows whole, so its parts keep their proportions.

For the colour schemes, relief and Listen Mode, see [Appearance and settings](#appearance).
