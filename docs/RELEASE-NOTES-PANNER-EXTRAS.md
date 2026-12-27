# What's new: the immersive panner's Undo, handles and polar fields

Pull request #36 (lane C, 11 Dec), brought up to date with main on 26 Dec on the owner's word. The panner's own work is as
it was; its Undo fix now shares one handler with the soak's write-back guard (fb7542a), which main gained since.

| Item | Status | Tested by |
| --- | --- | --- |
| After an Undo of a move made outside the panner (a controller, MIDI learn, a script), an object kept playing the undone position while the session held the other; it jumped when the session was opened again. It now plays what the session holds. A parameter with an automation lane plays its lane, as before | Fixed | Group 73: on main before this, X played -1 with 0 stored, from the wrong speaker; now 0, the centre speaker alone |
| A handle for each axis at the edge of every view: drag it and the object moves along that axis alone | Built | MIDI robot; group 73 |
| Alt-drag from the object in any view sets its size; the ring follows | Built | MIDI robot; group 73 |
| Azimuth, Elevation and Distance for a polar object (one imported from an ADM file), dragged or typed, one Undo each | Built | MIDI robot; group 73 |
| An orbit written by the panner, checked at the speakers: each one's share is the renderer's gain within 1e-4 | Built (a test) | Group 73 (worst 0.0000414) |

## Deferred

| Item | Why |
| --- | --- |
| Shift-drag along the larger move | The handles do it for now |

## Licences

- No new dependency and no engine patch.
