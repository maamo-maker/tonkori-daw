# A frozen track keeps its freeze; walk-throughs that tell a slow Mac from a fault

The colours of the sound (`docs/RELEASE-NOTES-FREQUENCY-COLOURS.md`) and the Spectral Editor's repair (#116) came into main with #125 on 31 December. This is what was still to come after them.

## Fixed

| Item | What it was | Test |
|---|---|---|
| A frozen track lost its freeze by chance | Sending into a frozen track freezes it again with the send in it. A check that runs every 400 ms could come first and unfreeze it instead. Now it waits for the re-freeze | 238 |
| The Spectral Editor's message about a file it cannot read | It named the file made by Warp. It names the recording | |
| Two groups of self-tests with the number 254 | Squilla keeps it. The colours' group is 255 | 255 |
| The colour tests of a level's history | They waited so many seconds, and a slow Mac drew too little in them: main's own run of 31 December failed on it (Dynamics, in Paper). They count what is drawn | 255 |
| The transport walk-through | It took a slow start for a start in the wrong place. The place is read from the engine, and the delay is told by itself | the transport robot |
| The colours' walk-through in the File menu's session | Its clips were on a track below the window. The track is brought into view | the File menu robot |
| Import OMF, and the local AI's exam | A slow Mac was not done when they were looked at. They are looked at again until they are, up to a limit | the File menu and AI robots |

## Deferred

Nothing.

No new dependency.
