# The user's manual, edition 3, and two faults found on the way (Branch 1, 23 Dec)

Edition 2 showed Build 80 as it was, and warned of four things that were wrong in it. Those were corrected in pull request
#89, so the pictures are taken again from the corrected app and the warnings are gone. Taking them, and reading the robots'
reports, showed two more faults. The owner, 22 Dec: "fix all issues as they arise."

| What | State | How it is checked |
|---|---|---|
| Window > Power: a click on Freeze or Unfreeze could be lost. The window sorts its tracks by load four times a second, and made every button again when the order changed: a button pressed at that moment was deleted with its click, and the row under the pointer could become another track's | **Fixed**. Each track keeps its own button wherever its row goes, and the rows stay where they are while the pointer is on one | Self-test group 209, written first: it failed on both counts before. Found by the menus robot on the build Mac (run 391, "Unfreeze from the Power window's button: still frozen") |
| The menus robot: one failed Freeze step left its Cancel armed, and nine later steps failed for it (every render was cancelled) | **Fixed**. The Cancel is for its own step only | The menus robot |
| Springtide: the longest spring's length and time were written over the tank's end, and cut | **Fixed**. They stand under each spring's far end | Group 207: clear of the coils and of both ends, over the springs' tolerances |
| The manual, edition 3: 270 pictures of the corrected app; Chorus and Phaser with their controls and ranges; Session Info and Export Markers without their warnings; the rule for a file that follows the tempo (only "bpm" in its name, or loop data); Springtide's Tension; the Power window's rows; the right words under Export DDP's picture | **Built** | `check_manual.py`: 55 chapters, 594 menu paths, 477 commands, 758 controls, 313 pictures, 0 faults. Group 208 packs it; `open_packed.js` opened every chapter with the network off |

## Deferred

Nothing.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
