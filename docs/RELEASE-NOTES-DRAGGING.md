# What's new: dragging, the grid and scrolling

The third part of the editing feel. The dragging robot (`--robot feel`) tries all of it in the app with real presses, and times
each step from the hand to the pixels.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| Free | In the grid menu of the arrangement and of the MIDI editor: nothing snaps. A value turns snap on again. Cmd 4 switches between the two, as before | Robot |
| Cmd held while dragging | Free of the grid for that drag: clips, trims, stretches, fades, time selections, the loop. MIDI notes had it | Robot |
| The whole clip on the move | A clip you drag shows its waveform (or its notes), its fades and its name where it would land, over the grid of that track. It was an empty frame | Robot: its picture on the way is its picture once landed, 100 % of the pixels |
| The grid felt | What you drag rests on a line and slides to the next; the line lights up; where you will land and the grid's value show beside the pointer; a trackpad that can gives one light tick for each line taken, and no second one if your hand trembles between two | Robot |
| Fades on the grid | In Grid, a fade lands on a line, as a trim does | Robot |

## Fixed

| Item | Before | Now | Tested by |
| --- | --- | --- | --- |
| Several clips dragged by one that was not selected first | The first one selected stayed behind | All go, by the same amount | Robot |
| A trim or a fade under the hand | The whole arrangement and every track header were drawn again at each step, twice | That clip's row | Robot, times |
| Two places changing at once (a clip under the hand, and the meters) | The window drew everything between them as well: 29 to 46 frames a second on the build Mac, forty tracks in view | Each place by itself: 59 to 84 | Robot: the middle of six drags at 50 frames a second or more |
| Playing | The whole arrangement was drawn again 30 times a second for the playhead | Only the playhead's strip, and what is being recorded | Robot, times |
| A slow scroll with a trackpad | Steps of less than a pixel (a row, in the MIDI editor) were cut off: the view stood still | Every pixel of the hand moves the view one pixel | Robot, over every part of the headers and over the lanes |
| A trim pressed beside the edge | The edge jumped to the pointer | It moves with the hand from where it was | Robot |

## Changed

| Item | Now |
| --- | --- |
| A clip dropped on a take lane | Hold Shift and Cmd as you let go. It was Cmd, which now means free of the grid, as it already did for MIDI notes and warp markers |
| Scrolling with a trackpad | One pixel for one pixel, as elsewhere on the system: about 1.7 times as far as before |

## Licences

No engine patch and no new dependency.
