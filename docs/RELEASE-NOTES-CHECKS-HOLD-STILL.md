# Two checks that could fail by chance wait for the window to hold still

Main's third try on 1 January (run 582) failed one check, and so did a run here in the night, a different one. Neither was a fault in Tonkori. Some windows draw their picture on a thread of their own, and both checks take two pictures of a window and compare them. Now and then a new picture came between the two.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| "Every plug-in's window, drawn by this machine's own painter, is what a plain painter makes of it" (group 250) | Milnesium's picture came after the first painting and before the second: 0.52 apart | The first is now taken again after the second, and all of it again until the window holds still. Two made-up windows test the check: one whose picture comes late passes, and one that really is painted otherwise is still caught |
| "Frequency colours: and nowhere they were not meant" (group 255) | The same, between a picture with the colours and one without | The same way; passes here on a loaded machine too |

## Built

Nothing else. Only the tests change, not the app.

## Deferred

Nothing. No new dependency.
