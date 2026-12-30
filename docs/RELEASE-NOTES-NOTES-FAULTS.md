# The note editor, made right

Tonkori Notes keeps its window and its tools. What it does with them is now right: twelve faults are out. This is the first of the steps that bring the notes of a recording into the arrangement itself.

## Fixed

- **An export has your edits in it.** It waits for the notes of a session that was just opened, and for the sound of an edit that was just made. It used to write the recording without the edits, and said nothing.
- **A recording at another sample rate than the session sounds**, edited or not, at its own pitch and pace. It was silent in the note editor. An export at another rate than the session's was silent for such clips too.
- **Deleting a clip no longer stops the others.** The notes of the clips that were still being looked through were given up with it, for good.
- **A note sounds where it is drawn.** Dragged across its neighbour, it was drawn there and heard somewhere else. Of two neighbours that were both moved, one was not moved at all. Now a note stops at a neighbour that has not moved. Two notes that touch share their edge.
- **A note you move in time is the note that was sung**, sample for sample. Only the gaps, and notes you make longer or shorter, are stretched, and those begin as they did. The whole phrase went through the stretcher, and attacks were smeared by up to 40 milliseconds.
- **What follows a note you moved to another pitch keeps its own**, from its first moment. The last 60 ms that are made with a note were all moved as far as it was: heard as a yelp at the start of the next one.
- **Two notes that touch keep their level where they meet.** Both turned down, they were at full level for a hundredth of a second between them: a tick.
- **Low notes are found at every sample rate**, down to 50 Hz, each as one note. A held low E came out as fifteen. At 96 kHz nothing under 94 Hz was a note, at 192 kHz nothing under 188.
- **Every voice: a note on one side is taken out of that side**, and moved, it stays on it. Half of it was left behind, and it came back in the middle.
- **Every voice, and Convert to MIDI for chords: from a bass's open E to the piano's top C.** The lowest octave of a bass was missing.
- **Every voice: no edit is lost.** On a Mac without the stem models, the edits of all layers but one were thrown away, and the next Save made that lasting. An edit whose note is not found is now kept, and saved, until it is. Find layers divides a clip the same way every time, however busy the Mac is. A copy of a clip keeps its edits of every voice.
- **The selection stays on its notes** when another note is split or merged, and comes back with Undo. A note that had been moved stays where it is when it is split.
- **Correct Pitch leaves a note alone that is right already**: it plays as it was recorded, to the last bit.

## Changed

- Notes stored in a session at 88.2 kHz or more are placed anew in the longer frames when it is opened. Your edits stay as they were.
- A note moved in time, and a note turned down next to another edited note, and a chord's note that is louder on one side, sound different from the last build where the old result was wrong. Everything else is the same, to the last bit.

## Deferred

- The notes inside the app, docked under the arrangement, with the session's own Undo: the next steps.
- Correcting what the detector found by hand, and a better detector.

## Licences

Nothing new.
