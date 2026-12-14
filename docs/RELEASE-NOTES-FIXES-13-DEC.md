# What's new: the owner's fixes of 13 December

Seven things the owner asked for on 13 December, built on the main line as one build, to be tried on the Mac Studio
before it is merged. Each was tested first: self-test groups 125, 126, 127, 129 and 130 were written before the code,
and the File menu robot runs the new steps through the keys and commands.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| Cmd-D was not Ableton Live's: it went through the clipboard (overwriting it), placed copies without replacing what lay under them, and never duplicated a track | **Fixed**: Cmd-D now does what Live does. After a click on a track header or mixer strip, or with a track selected on its own, it duplicates the track right under it with everything on it: clips, every plug-in and its settings, automation, fader, pan, mute, solo, colour, sends, routing, comments, height. A group comes with all its members, nested ones too, and the copies belong to and play into the copied group; a member on its own stays in its group. The copy keeps the name, as in Live. Otherwise it duplicates the time selection (clips and automation inside it, copied right after and replacing what was there; the selection moves on to the copy), or the selected clips (right after them, replacing what lay under them). The clipboard is never touched. One Undo, named for what it did ("Undo Duplicate Track") | Group 125: placement, names, groups, clips, time, automation, and a compare of the copy's whole track state with the original's (ids aside) and of every parameter; robot (File menu): Cmd-D on a track header, a clip and a time selection, and Undo |
| File > Save stayed enabled after saving (every other Mac app greys it) | **Fixed**: Save is greyed while there is nothing to save, and so is Revert to Saved. Undoing back to the saved point makes the session clean again (the title loses "Edited", the close button its dot, Save greys); redoing makes it edited again. Moving the playhead is not an edit; an autosave never counts as a save | Group 127; robot: Save, an edit, Undo back |
| Save came back by itself after saving, with plug-ins on the tracks (the owner, 14 Dec: "the save function still doesn't seem to get greyed out when the save has been done") | **Fixed**: many plug-ins tell the host something changed when nothing did: as their window opens, with a general refresh, a knob touched and let go where it was. The engine counted each report as an edit half a second later. Now the report counts only if that plug-in's settings differ from those saved, so a real change in a plug-in's window (a knob moved, a preset loaded) still makes Save available. A plug-in changed and then saved within half a second no longer makes Save come back. Save As now gives the session its new saved point too (before, Save could come back a moment later). Engine patch `patches/0022-tonkori-plugin-reports-checked-before-they-mark-the-edit.patch` | Group 127: the cause shown (without the check the engine marks the session edited), then a refresh, the same value sent again and a knob touched and let go leave it clean, a moved setting and a setting without a knob make it edited; robot (File menu): a plug-in with its window open, Save, its reports, a moved setting, Save As and back |
| Menus offered items that would do nothing | **Fixed**: Undo and Redo are named for what they do; Cut, Copy, Delete and Duplicate grey out with nothing to act on (Paste already did) | Group 127; robot (menus) |
| A double-click on an automation node did not reliably delete it: the first click could move it to the grid, and on a clip envelope a double-click did nothing | **Fixed**: a double-click on a node of a fader, pan or plug-in curve deletes it, in an automation lane, on the curve drawn over the clips, and on a clip envelope. A click no longer moves a node until the mouse actually drags. Option-click still deletes. One Undo brings it back | Group 126 |

## Built

| Item | Status | Tested by |
|---|---|---|
| Automation in the right-click menus | **Built**: right-click a mixer strip, a track header, or an empty part of a track's lane > Automation: this track's automation On or Off (off bypasses its curves through the engine's own switch, so the parameters hold their manual values; the curves are kept and saved), Show or Hide its lanes, the Volume and Pan lanes, the session's Read and Write and the mode, and Clear This Track's Automation (one Undo). A track whose automation is off shows it on its header: its A dims and is struck through | Group 126: off holds the manual value, on follows the curve again, saved and reopened, Clear and Undo |
| Track heights as in Live | **Built**: drag a track's bottom edge to size it; the selected tracks size together; with Option, every track. A new collapsed height (22 px: the colour, the arrows and the name). The arrow left of each track's name collapses it (Option-click: every track); View > Collapse All Tracks (Opt-U) and the Collapse button in the toolbar (lit while every track is collapsed) do every track, and again bring each back to its own height. Heights are saved with the session and are not undo steps | Group 129; robot: Collapse All and back |
| The tools on their first letters | **Built**: S Smart, R Range, G Grab, T Trim, F Fade, C Cut (was Split), A Audition (was Scrub), as well as 1 to 7. In the default set, four commands moved off those letters: Solo Selected Tracks to Shift-S, Reverse Audio Clip to Shift-R, Arm Selected Tracks to Shift-C, Fades On/Off to Opt-F. The Pro Tools, Logic and Pyramix sets keep their own keys. The command Split at Insert Marker / Selection (Cmd-E) keeps its name | Group 130: each letter is its tool's first letter; no two commands share a key in any of the four sets (read from the command table); robot: R, C, A, S |
| Editing many clips at once, as in Live | **Built**: with several clips selected (Cmd- or Shift-click, or a drag across tracks), dragging one selected clip's edge trims all of them by the same amount, each stopping at its own audio; dragging its fade gives all of them the same fade (Option-drag: the same shape); the Cut tool cuts all of them at that point; the clip's right-click menu (fades on or off, 10 ms fades, remove fades, reverse, mute, split here, delete) acts on all of them. Moving, nudging, clip gain, deactivate, consolidate and quantize already acted on the whole selection. Each edit is one Undo | Group 130: trims, limits, fades, shapes, cuts and their Undo on three clips across three tracks |

## Deferred

| Item | Why |
|---|---|
| The copies of a Cmd-D glowing where they land | Build 63's Glow is not on main yet; the copies are selected and the status bar says what was duplicated |
| Grabbing a track's edge in the lane area (not only its header) | The lane's bottom edge is where clips are trimmed and moved; taking it for resizing needs its own look and its own tests first |
| An "automation off" mark on the mixer strip | The header shows it; the strip's menu says "Automation (off)" |
| Multi-clip trims in Shuffle mode closing each track's gap | A single clip's trim still ripples in Shuffle; several clips at once trim without rippling |

## Licences

No new dependency, and no engine patch: the per-track automation switch is Tracktion Engine's own AutomationCurve
bypass. The project's licensing and non-commercial status are unchanged.
