# Undo after an autosave undoes what you did

On this pull request's Mac run two steps of the MIDI walk-through failed: an Undo left Nomos' new track where it was, and the step after it then looked at the wrong track. It was Tonkori's fault, and has been there since tracks could play to tracks.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| Edit > Undo did nothing, now and then | A track that plays to another (a bus, a folder's sum) stores the other's number. Put a track in above it and the number is a different one; the autosave, once a minute, brings it up to date. That became the newest step of Undo, so the next Undo took back the number and left the edit. Pressed again, it worked. Autosave no longer touches the history (engine patch 0049) | Self-test group 47: before, Undo left the new track; now it takes it away, the routing stays, and an autosave after an Undo leaves the Redo. In the app, with an autosave forced at that moment: the same two failures as on the Mac before, none now |

## Built

| Item | What it does |
|---|---|
| The walk-through's Undo of Nomos' Write to Track | An autosave now comes just before it every time, not by chance |

An autosave was forced 731 times through the whole MIDI walk-through: that number was the only thing any of them left in the history.

## Deferred

Nothing. No new dependency (the engine stays under its GPLv3 licence).
