# What's new: the MIDI editor answers at once

The first part of the editing feel. A click on a note was slow to show: the press drew nothing itself, a message or two
later the whole editor was drawn again, and every step of a drag had the engine build the session's playback afresh.

Times below are from the workspace this was written on (shapes drawn in software, slower than the Mac), with 2,000 notes in
view at a Retina screen's scale, from the mouse to the last pixel. Self-test group 229 measures the same on the build Mac and
holds it to one frame of a 60 Hz screen.

## Fixed

| Item | Before | Now | Tested by |
| --- | --- | --- | --- |
| A press on a note | shown a message later, by drawing the whole editor: 316 ms | shown by the press itself: the note, and the one let go, 20 ms | Group 229 |
| Each step of dragging one note | 411 ms | 20 ms | Group 229 |
| Each step of dragging 200 notes | 413 ms | 43 ms | Group 229 |
| The whole editor drawn (a scroll, a zoom) | 316 ms | 79 ms | Group 229 |
| The drum view: a press on a step | the whole view | the hit | Group 229 |
| With Snap on, a step of a drag that moves nothing | wrote every note again | does nothing | Group 229 |
| Dragging notes, lengths, velocities or a controller while playing: the engine built its playback again at every step | every step | once the mouse rests for 150 ms, or lets go | Group 229 |
| The playhead in the MIDI editor stayed where it was when the cursor was moved elsewhere while stopped | until something else changed | it follows | Group 229 |

What made it so: the rows were worked out again for every note looked at, in the search under the mouse and in every
drawing; each view now keeps what it shows and draws only what differs; notes are drawn in batches; the velocity caps are
drawn once and stamped; chord names are found with bit patterns.

The picture kept up to date piece by piece is compared with one drawn afresh, pixel for pixel, after each of thirty-two
kinds of edit (moves, lengths, velocities, a marquee drawn and drawn back, Undo and Redo, mutes, chances, bends, Fold,
controllers, the drum view).

## Changed

| Item | Now |
| --- | --- |
| Notes that lie over one another | They are laid down by their start, then their pitch, the longer first, so a shorter one is on top and can be reached; the click takes the one on top. Before, their order could change with any edit |
| Stems of a chord in the velocity lane | The taller stand behind; those of one value are drawn once |

## Deferred

| Item | Why |
| --- | --- |
| The score view | It lays its bars out afresh at every change, as before |

## Licences

No engine patch and no new dependency.
