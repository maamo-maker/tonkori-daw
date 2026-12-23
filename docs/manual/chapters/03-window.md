# The Edit window

The Edit window is where a session is laid out in time. Everything in it works while the session plays or records.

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

## Moving through time

| To | Do this |
|---|---|
| Play from the insert marker, or stop | [[Space]] |
| Continue from where you stopped | [[Shift Space]] |
| Play from the session's start | [[Shift Return]] |
| Put the insert marker at the start or the end | [[Home]] or [[End]] |
| Put the insert marker where the playhead is | [[Shift Cmd Space]] |
| Follow the playhead | [[Shift Cmd F]] |

Clicking on an empty part of a track, or on a clip, sets the insert marker. A click also relocates while playing. With the loop on, Play starts at a click inside the loop.

A zoom or a scroll while playing pauses Follow. Play, or [[Shift Cmd F]], resumes it.

## Zoom

Zoom works the way Ableton Live's does. Press in the ruler and drag down to zoom in, or up to zoom out. The moment you pressed stays under the mouse, so drag sideways at the same time to steer. A sideways drag on its own still selects time. The mouse wheel or a pinch over the ruler also zooms.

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
