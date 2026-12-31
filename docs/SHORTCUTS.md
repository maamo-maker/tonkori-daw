# Tonkori DAW keyboard shortcuts

Tonkori has four shortcut sets: **Ableton Live (default)**, **Pro Tools**, **Logic Pro** and **Pyramix**. Pick one in **Help → Shortcut Set**, or in **Tonkori DAW → Settings (Cmd ,) → Shortcuts**. In that tab you can also click any command's key to change it, or press + to add a second key. Your changes are saved separately for each set, and **Reset this set** restores it. The menu bar always shows the keys of the current set.

Each set starts from the Live keys below. The set then puts its own keys on the commands it knows (tables at the end). A Live key that the set uses for something else is removed from the other command, so no key ever does two things.

A printable A5 booklet of all four sets, generated from the app's own key tables, ships with every release (`Tonkori-DAW-Shortcuts.pdf`) and opens from **Help → Shortcut Booklet**.

# Ableton Live set (default)

Live 12's default Mac shortcuts (Live manual, ch. 42 "Live Keyboard Shortcuts"). The "Live" column says whether the binding is Live's own or a Tonkori addition placed on a key Live leaves free.

## Transport

| Action | Keys | Live |
|---|---|---|
| Play from insert marker / Stop (playhead returns to the insert marker) | Space | ✓ |
| Continue play from stop point | Shift Space | ✓ |
| Play the selection once, from its start to its end | Opt Shift Space | Tonkori (Live: Opt Space) |
| Stop; pressed again, back to the start | Keypad 0 | Tonkori |
| Record | F9 | ✓ |
| Move insert marker to beginning | Home | ✓ |
| Move insert marker to playhead | Cmd Shift Space | ✓ |
| Metronome | O | ✓ |
| Audio engine on/off | Cmd Opt Shift E | ✓ |
| Tab to next / previous transient in the selected clip | Ctrl Tab / Ctrl Opt Tab | Tonkori (Pro Tools' Tab to Transient) |
| Shuttle back 4x / 1x / 1/4x, stop, forward 1/4x / 1x / 4x | Ctrl keypad 1 / 4 / 7, 5, 9 / 6 / 3 | Tonkori (Pro Tools' shuttle) |
| Back and Play (2 s) | Ctrl keypad 0 | Tonkori |

Play and Record start at the insert marker, with the loop on or off. A click on an empty part of a track puts it there (playing, it plays on from there); a click on a clip's bar puts it at the clip's start; a time selection puts it at its start. While recording, no click moves the playhead.

The ruler: a click puts the marker there, a drag across moves the timeline, down and up zoom in and out, Shift-drag selects time on every track, a double-click shows the whole selection or the whole session.

## Tools and edit modes

| Action | Keys | From |
|---|---|---|
| Smart / Range / Grab / Trim / Fade / Cut tool | S / R / G / T / F / C, or 1 / 2 / 3 / 4 / 5 / 6 | Tonkori (first letters), Cubase (numbers) |
| Audition tool (hear the audio under the mouse; was Scrub) | A or 7 | Tonkori |
| Collapse all tracks / each back to its own height | Opt U | Tonkori |
| Slip / Grid / Shuffle / Spot mode | Opt 1 / 2 / 3 / 4 | Pro Tools modes |
| Narrow / widen grid, triplet, snap on/off (Free, in the grid menu, is snap off) | Cmd 1 / 2 / 3 / 4 | Live |
| Free of the grid for one drag | hold Cmd while dragging | Live |
| Drop a clip on a take lane instead of overwriting | hold Shift Cmd as you let go (it was Cmd) | Tonkori |
| Clear selection | Esc | |

Smart Tool (mouse): the top corners of a clip drag its fades, Opt-drag bends the curve, the edges trim, the upper half selects time, the lower half moves (Opt copies), and a double-click on a fade opens the fade editor.

Several clips at once, as in Live: with clips selected (Cmd- or Shift-click, or drag across tracks), dragging one selected clip's edge trims all of them by the same amount (each stops at its own audio), dragging its fade gives all of them the same fade (Opt-drag, the same shape), the Cut tool or Cmd E cuts all of them, and the clip's right-click menu (fades, reverse, mute, split, delete) acts on all of them.

Track heights, as in Live: drag a track's bottom edge to size it; the selected tracks size together; with Option, every track. The arrow left of a track's name collapses it to one row (Option-click: every track); the Collapse button or Opt U does every track, and again brings each back.

Automation and nodes: a double-click on a node of a fader, pan or plug-in curve (a lane, the curve over the clips, or a clip envelope) deletes it. Right-click a mixer strip, a track header or an empty part of a track's lane > Automation: this track's automation on or off (the curves are kept), its lanes, the session's Read and Write and mode, Clear this track's automation.

## Fades

| Action | Keys | From |
|---|---|---|
| Fade editor (numeric) | Cmd F | Pro Tools |
| Create fades / crossfade from the time selection | Cmd Opt F | Live + Pro Tools |
| Delete fades | Cmd Opt Delete | Live |
| Fades on/off for the selected clips (kept, bypassed) | Opt F (F is the Fade tool) | Tonkori |
| Session auto-fades on/off | Shift F | Tonkori |

## Editing

| Action | Keys | Live |
|---|---|---|
| Undo / Redo | Cmd Z / Cmd Shift Z | ✓ |
| Cut / Copy / Paste (paste goes to the insert marker on the selected track) | Cmd X / C / V | ✓ |
| Duplicate, as in Live: the track (after a click on its header or strip, or a track selected alone, with all its plug-ins and automation), else the time selection, else the clips; copies go right after and replace what lies there; the clipboard is untouched | Cmd D | ✓ |
| Batch rename (find and replace, prefix, suffix, numbering) | Ctrl Shift R | Tonkori |
| Delete clip or track | Delete | ✓ |
| Select all clips | Cmd A | ✓ |
| Rename clip, track or marker (the name is selected, ready to type; Enter keeps, Esc cancels) | Opt R or Cmd R | Tonkori (Opt R), ✓ (Cmd R) |
| Split at insert marker, or at both edges of the time selection | Cmd E | ✓ |
| Spot clip (type its exact start) | Cmd Opt P | Pro Tools |
| Insert silence (loop length if the loop is on, else 1 bar) | Cmd I | ✓ |
| Delete time (loop range, closes the gap) | Cmd Shift Delete | ✓ |
| Create fades (10 ms in/out) / Delete fades | Cmd Opt F / Cmd Opt Delete | ✓ |
| Reverse audio clip | Shift R (R is the Range tool) | ✓ |
| Nudge the selected clips, else the selected time, else the insert marker; after a click on the loop, the loop | ← / → | ✓ |
| Track above / below, the insert marker's time kept; after a click on the loop, the loop by its own length | ↑ / ↓ | ✓ |
| Select time from the insert marker, a grid line at a time | Shift ← / Shift → | ✓ |
| Select the track above / below too | Shift ↑ / Shift ↓ | ✓ |
| Deactivate selection (clip or track mute) | 0 | ✓ |
| Cmd-click / Shift-click a clip to add it to the selection | | ✓ |

## Loop and view

| Action | Keys | Live |
|---|---|---|
| Loop on / off (it never moves the loop) | Shift L | Tonkori |
| Loop selection: the loop goes to the time selection or the clips; there already, on / off | Cmd L | ✓ |
| Longer / shorter loop, by the grid | Cmd → / Cmd ← | ✓ |
| Double / halve the loop | Cmd ↑ / Cmd ↓ | ✓ |
| Punch in/out on the loop range | Cmd Shift P | Tonkori |
| Follow playhead (a zoom, a scroll or an edit by hand while playing pauses it; Stop or this key brings it back) | Opt Shift F (✓) or Cmd Shift F | ✓ |
| Show/hide Inspector, Mixer | Cmd Opt I, Cmd Opt M | ✓ |
| Select loop range as a time selection | Cmd Shift L | ✓ |
| Set loop start / end at insert marker | Cmd F10 / Cmd F11 | ✓ |
| Zoom in / out | + / − | ✓ |
| Optimize arrangement width | W | ✓ |
| Zoom to selection / zoom back | Z / X | ✓ |
| Full screen | Ctrl Cmd F | ✓ |
| Larger text / smaller text (four sizes, all windows) | Ctrl Opt = / Ctrl Opt − | Tonkori |

## Tracks

| Action | Keys | Live |
|---|---|---|
| Insert audio track | Cmd T | ✓ |
| Insert MIDI track | Cmd Shift T | ✓ |
| Arm selected tracks (assigns a free input if none) | Shift C (C is the Cut tool) | ✓ |
| Solo selected tracks | Shift S (S is the Smart tool) | ✓ |
| Activate/deactivate tracks 1–8 | F1 … F8 | ✓ |
| Group tracks / Ungroup | Cmd G / Cmd Shift G | ✓ |
| Folder tracks (basic) | Ctrl Opt Cmd G | Tonkori |
| New mix/edit group from selected tracks | Cmd Opt Shift G | Tonkori |
| Track list window | Ctrl Opt Cmd T | Tonkori |
| Group clips / Ungroup clips (build 51) | Ctrl Cmd G / Ctrl Shift Cmd G | Tonkori |

## Files

| Action | Keys | Live |
|---|---|---|
| New / Open / Save / Save As | Cmd N / O / S / Shift S | ✓ |
| Export mix | Cmd Shift R | ✓ |
| Settings (audio, latency, shortcuts, editing) | Cmd , | ✓ |
| Import audio or DSD | Cmd Shift O | Tonkori |

## Plug-ins

| Action | Keys | From |
|---|---|---|
| Insert plug-in on the selected track (type to search, Return inserts) | Cmd Opt B | Live browser search |
| Plug-in Manager, scan for new plug-ins, rescan, retry failed | Plug-ins menu | |

## Recording, takes and comping

| Action | Keys | From |
|---|---|---|
| Pre-roll / post-roll / count-in on/off | Transport menu | Pro Tools |
| Show/hide take lanes on the selected track | Cmd Opt L | Tonkori |
| Promote the selected take (or its time selection) to the main lane | Cmd Opt V | Tonkori |
| Swipe across a take lane to comp that range | mouse | Logic, Pro Tools |
| Double-click a take to use all of it | mouse | |
| Capture MIDI (the last phrase played, stopped or playing) | Cmd Shift C | Live |
| Insert MIDI clip | Cmd Shift M | Live |

## Clip gain, crossfades, healing

| Action | Keys | From |
|---|---|---|
| Crossfade editor for the selected overlap (or double-click the overlap) | Cmd Opt X | Tonkori |
| Clip gain +1 / −1 dB | Cmd Opt ↑ / ↓ | Tonkori |
| Show/hide clip gain lines | Cmd Opt G | Tonkori |
| Consolidate (audio rendered as it plays into one clip; MIDI merged) | Cmd J | Tonkori (Pro Tools' Consolidate) |
| Heal separation | Cmd Shift J | Pro Tools |
| Separate stems | Cmd Opt Shift U | Tonkori |
| Trim clip start / end to the insert marker | Opt [ / Opt ] | Pro Tools |
| Time-stretch: Opt-drag a clip edge | mouse | Pro Tools TCE |

Gain line (mouse): click to add a point, drag to move, Opt-click to delete, Cmd-drag to move the whole line, Shift to move vertically only.

## Source-destination editing (Pyramix)

| Action | Keys | From |
|---|---|---|
| Set Source In / Out (playhead while playing, else insert marker; selected tracks) | Ctrl 1 / Ctrl 2 | Tonkori |
| Set Destination In / Out | Ctrl 3 / Ctrl 4 | Tonkori |
| Edit, overwrite / insert | Ctrl Return / Ctrl Shift Return | Tonkori |
| Clear the points | Ctrl 0 | Tonkori |

## Recording extras (Pyramix)

| Action | Keys | From |
|---|---|---|
| Punch in / out on the fly (playback continues) | Opt F9 | Pro Tools QuickPunch |
| Capture the last 30 s from background recording | Cmd Opt Shift C | Tonkori |
| Add take note (marker with text) | Cmd Opt N | Pyramix take logger |
| Take Log window | Cmd Opt Shift L | Pyramix |
| Session Notes (in the pad: Cmd Opt 1 title, Cmd Opt 2 heading, Cmd B bold, Cmd Z its own Undo) | Cmd Opt Shift N | Tonkori |
| Background recording, capture 10 s / 1 min / 5 min, keyboard lock | Record menu | Pyramix |

## Colour waveforms and similar sounds

| Action | Keys | From |
|---|---|---|
| Find similar sound (time selection, or 300 ms after the insert marker) | Cmd Opt Shift F | Samplitude / Sequoia |
| Next / previous similar sound | Cmd Opt . / Cmd Opt , | Tonkori |
| Waveform colours (track, frequency, pitch) | View menu | |

## Markers

| Action | Keys | From |
|---|---|---|
| Add marker at the insert marker | M | Tonkori |
| Previous / next marker | Opt ← / Opt → | |
| Marker list | Cmd Opt K | |

Ruler (mouse): double-click the marker strip to add or rename a marker, drag to move, Opt-click to delete, right-click for a menu.

## Buses, video, metering, export

| Action | Keys | From |
|---|---|---|
| Insert bus | Cmd Opt T | Live (return track) |
| Import video | Cmd Opt O | Tonkori |
| Video window | Cmd Opt 9 | |
| Loudness meter window | Cmd Opt U | |
| Meter bridge (VU needles, goniometer, correlation, spectrum) | Cmd Opt J | Tonkori |
| Measure loudness (live re-render, no file written) | Ctrl Opt Cmd U | Tonkori |
| Export mix | Cmd Shift R | Live |
| Export stems | Cmd Opt R | Tonkori |
| Export video | Cmd Opt Shift R | Tonkori |
| Move insert marker to end | End | |

## In the MIDI editor

These work while the editor has the keyboard, in every set. In the table, "notes" are the selected ones.

| Action | Keys |
|---|---|
| Open the clip in the piano roll | Cmd Opt E, Cmd Opt 3 |
| Notes by the grid; none selected: the cursor | ← / → |
| Notes up or down a semitone, or a step of the scale; an octave | ↑ / ↓; Shift ↑ / ↓ |
| Notes longer or shorter; none selected: select time from the cursor | Shift → / Shift ← |
| The same moves by a sixteenth of the grid | Cmd ← / → |
| Next or previous note; in its own row; add it to the selection | Opt ↑ / ↓; Opt ← / →; with Shift |
| Velocity; velocity range; chance | Cmd ↑ / ↓; Cmd Shift ↑ / ↓; Cmd Opt ↑ / ↓ |
| That velocity | a number, then Return |
| The time selected, or the notes in it | Return |
| Cursor to the clip's start / end | Home / End |
| Draw; Split (held: only while held) | B; E |
| Select, Draw, Erase, Split, with no note selected | 1, 2, 3, 4 |
| Chop the notes on the grid, then more or fewer parts; none selected: split at the cursor | Cmd E, then Cmd ↑ / ↓ |
| Select all; the opposite | Cmd A; Cmd Shift A |
| Find and select | Cmd F |
| Deactivate | 0 |
| Fold to the pitches in use; to the scale; shade the scale | F; G; K |
| Probability group; ungroup | Cmd G; Cmd Shift G |
| Focus on the clip in front (held: while held) | N |
| Zoom to the selection; back; the clip's length; its notes' height | Z; X; W; H |
| Zoom; the rows' height | + / -; Opt + / - |
| An octave up or down; a row; across | Page Up / Page Down; with Shift; with Cmd |
| Join; fit to the time selection | Cmd J; Cmd Opt J |
| Finer grid; wider; triplets and back; snap; a grid that follows the zoom | Cmd 1; Cmd 2; Cmd 3; Cmd 4; Cmd 5 |
| Quantise to the value chosen for it (the toolbar's box, or a right-click: Quantise to); its settings | Q or Cmd U; Cmd Shift U |
| Legato | L |
| Apply the open tool | Cmd Return |
| The time selected again, after itself | Cmd Shift D |
| Take the time selected out | Cmd Shift Delete |
| Put empty time in | Cmd I |
| Keep only the time selected | Cmd Shift J |
| Split the clip in the arrangement | Cmd Shift E |
| With the clip's loop clicked in the ruler: move it; by its length; longer, shorter; double, half; doubled with its notes | ← / →; ↑ / ↓; Cmd ← / →; Cmd ↑ / ↓; Cmd D |
| With the clip's start or end clicked: move it | ← / → |
| Let go of all of it | Esc |

## Not mapped yet in the Live set (arrive with their features)

- Tab: Session/Arrangement toggle (M3, clip launcher)
- Cmd Shift J: crop. Cmd 5: adaptive grid. Cmd 6–0: global quantization
- A: automation mode. B: draw mode
- Cmd M / Cmd K: MIDI and key map modes

# Pro Tools set

Pro Tools' own keys for these commands. Everything else keeps its Live key.

| Command | Keys |
|---|---|
| Save Session As... | Shift Cmd S |
| Import Audio / DSD... | Shift Cmd I |
| Import Video... | Opt Cmd I |
| Export Mix... | Opt Cmd B |
| Export Stems... | Opt Shift Cmd B |
| Duplicate | Cmd D |
| Split at Insert Marker / Selection | Cmd E or B |
| Heal Separation | Cmd H |
| Consolidate | Opt Shift 3 |
| Trim Clip Start to Cursor | A |
| Trim Clip End to Cursor | S |
| Trim Clip to Selection | Cmd T |
| Fade Editor... | Cmd F |
| Create Fades / Crossfade from Selection | Ctrl Cmd F or F |
| Insert Silence | Shift Cmd E |
| Rename | Opt R or Shift Cmd R |
| Deactivate Selection | Cmd M |
| Nudge Left | , or Keypad − |
| Nudge Right | . or Keypad + |
| Clip Gain +1 dB | Ctrl Shift ↑ |
| Clip Gain -1 dB | Ctrl Shift ↓ |
| Show Clip Gain Lines | Ctrl Shift - |
| Range Tool | F7 |
| Grab Tool | F8 |
| Trim Tool | F6 |
| Shuffle Mode | F1 |
| Slip Mode | F2 |
| Spot Mode | F3 |
| Grid Mode | F4 |
| Loop On/Off | Shift Cmd L |
| Punch In/Out | Shift Cmd P |
| Zoom In | Cmd ] |
| Zoom Out | Cmd [ |
| Optimize Arrangement Width | Opt A |
| Zoom to Selection | Opt F |
| Show/Hide Mixer | Cmd = |
| Show/Hide Video Window | Cmd 9 |
| Marker List | Cmd 5 |
| Insert Audio Track | Shift Cmd N |
| Arm Selected Tracks | Shift R |
| Solo Selected Tracks | Shift S |
| Promote Selection to Main Lane | Ctrl Opt V |
| Record | Cmd Space or F12 or Keypad 3 |
| Move Insert Marker to Beginning | Return or Home |
| Move Insert Marker to End | Opt Return or End |
| Pre-Roll On/Off | Cmd K |
| Metronome | Keypad 7 |
| Count-In On/Off | Keypad 8 |

# Logic Pro set

| Command | Keys |
|---|---|
| Import Audio / DSD... | Shift Cmd I |
| Export Mix... | Cmd B |
| Export Stems... | Shift Cmd E |
| Duplicate | Cmd R |
| Split at Insert Marker / Selection | Cmd T |
| Consolidate (Logic's Join; Heal Separation has no key in this set) | Cmd J |
| Trim Clip Start to Cursor | Cmd [ |
| Trim Clip End to Cursor | Cmd ] |
| Crossfade Editor... | Opt X |
| Create Fades / Crossfade from Selection | Ctrl Opt X |
| Rename | Opt R or Shift N |
| Deactivate Selection | Ctrl M |
| Nudge Left | Opt ← |
| Nudge Right | Opt → |
| Add Marker | Opt ' |
| Previous Marker | Opt , |
| Next Marker | Opt . |
| Loop On/Off | C |
| Longer Loop | Opt Cmd → |
| Shorter Loop | Opt Cmd ← |
| Select Loop Range | Cmd U |
| Punch In/Out | Ctrl Opt Cmd P |
| Zoom In | Cmd → |
| Zoom Out | Cmd ← |
| Zoom to Selection | Z |
| Zoom Back | Shift Z |
| Show/Hide Mixer | X |
| Show/Hide Inspector | I |
| Insert Audio Track | Opt Cmd A |
| Insert MIDI Track | Opt Cmd S |
| Arm Selected Tracks | Ctrl R |
| Solo Selected Tracks | S |
| Show/Hide Take Lanes | Opt F |
| Record | R |
| Move Insert Marker to Beginning | Return or Home |
| Metronome | K |
| Count-In On/Off | Shift K |
| Reverse Audio Clip | (unmapped) |

# Pyramix set

Pyramix's default keyboard layout for these commands (keypad transport, F-key edits).

| Command | Keys |
|---|---|
| Undo | Cmd Z or F5 |
| Redo | Shift Cmd Z or F6 |
| Cut | Cmd X or F2 |
| Copy | Cmd C or F3 |
| Paste | Cmd V or F4 |
| Delete Time | Opt Cmd X |
| Split at Insert Marker / Selection | Cmd T |
| Cut Tool | C |
| Duplicate | D |
| Trim Clip to Selection | Shift Cmd X |
| Create Fades / Crossfade from Selection | Cmd F9 or Shift F9 or Opt F9 |
| Fade Editor... | Shift F10 or Opt F10 |
| Crossfade Editor... | Cmd F10 |
| Deactivate Selection | Shift Cmd M |
| Insert Silence | Opt Cmd S |
| Nudge Left | Opt ← |
| Nudge Right | Opt → |
| Previous Marker | Opt Shift ← |
| Next Marker | Opt Shift → |
| Add Marker | Keypad 9 |
| Loop Selection | Cmd F3 |
| Set Loop Start | F7 or Keypad 7 |
| Set Loop End | F8 or Keypad 8 |
| Zoom In | Opt 3 |
| Zoom Out | Opt 4 |
| Optimize Arrangement Width | Opt 1 |
| Zoom to Selection | Shift F4 |
| Show/Hide Mixer | Opt M |
| Marker List | Opt F4 |
| Stop | Keypad 0 |
| Record | Keypad . or F9 |
| Move Insert Marker to Beginning | Home or Shift F5 |
| Move Insert Marker to End | End |
