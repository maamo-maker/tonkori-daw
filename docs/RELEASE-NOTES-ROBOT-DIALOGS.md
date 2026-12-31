# The robot waits for a file dialog; two menus' worth is thirteen menus, twice

Two steps of the walk-throughs failed now and then on the build Macs, and neither was a fault in Tonkori.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| Import OMF: "tracks 9, expected 18" (runs 543 and 560) | The robot pressed Cancel. Tonkori's first Import OMF opens in the person's own folder, which a Mac can take seconds to read; the dialog can leave it only then, and the robot's six seconds had gone, though the file had just become ready. Its patience runs from the moment the dialog is in the right folder, a ready file is always opened, and a dialog that is given up is named in the report | Reproduced here with a home folder that takes 8 seconds to read: the same failure before, none after. Fifty imports in a row on a loaded machine bring everything in |
| The menus "made 26 times" (runs 530 and 558) | The limit, 24, was twice twelve menus. There are thirteen since Extensions came | the speed robot |

The note of 31 December that called the OMF's own unpacking slow was wrong, and is taken out.

## Deferred

Nothing. No new dependency. Nothing in the app itself changes.
