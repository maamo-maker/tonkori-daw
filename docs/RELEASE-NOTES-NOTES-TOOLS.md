# What can be done to a note

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| A note sounds while you drag it | At the pitch it is at, in its own colour, with the next block of audio. Hold a note to listen to it, sideways to go through it | Self-test 264 |
| One tool by where you take hold | The middle, the ends, the top corners, the ring between two notes. A double-click brings a note to the scale | Self-test 264, robot `filemenu` |
| From one note to the next | A note you move is reached by the way that was sung, as much steeper as the step is wider. The ring makes it longer or shorter, down to none | Self-test 264 |
| Pitch by hand | Drawn over a note, and it is what is heard: 2 cents off in the middle, whatever was sung there | Self-test 264 |
| Handles inside a note | A place in it is moved, its ends stay | Self-test 264 |
| Fades, mute, the "s" | Of each note; the "s" against the tone | Self-test 264 |
| Copies | Option-drag, copy, paste, duplicate, inside one recording. A copy that is not changed is the note itself, sample for sample | Self-test 264 |
| Vibrato and drift turned over | From -100 to 200 % | Self-test 264 |
| Held together, or free | Notes that touch share their edge; made free of each other there is silence where one leaves | Self-test 264 |
| Levels brought nearer | Loud and quiet notes, half way at a time. What lies between them stays | Self-test 264 |
| Figures in the Inspector | Eleven of them, typed | Self-test 264 |
| What was heard wrongly | An octave up or down, or not a note at all. No sound changes by it | Self-test 264 |

## Changed

- A double-click brings a note to the scale. To split it, double-click its upper third, or use Cut.
- An "s" is not moved with its note's pitch.
- From one moved note to the next the pitch went over at once, in the middle of the way that was sung.

## Deferred

- Hearing the note through the track's plug-ins while it is dragged.
- The other pitches the detector weighed, shown to choose from.
- Notes pasted into another recording.
- Figures dragged in the Inspector.
- Tonkori's own way of moving a note, in 64 bits: `RELEASE-NOTES-NOTES-VOICE.md`.

## Licences

Nothing new.
