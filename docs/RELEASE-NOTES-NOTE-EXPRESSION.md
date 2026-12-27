# What's new: each note's own bend, slide and pressure

What an MPE controller plays into a note could be recorded, played and seen. Now it can be drawn.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| Lanes for note bend, note slide and note pressure | The selected notes' lines with their points; the others behind them | Self-test 230 |
| Points | Click to add, drag, click to take out. Shift is fine, Cmd is the grid and whole semitones, Opt bends the way or scales the line | Self-test 230 |
| Draw | Level steps on the grid, in every note under the hand | Self-test 230 |
| What plays between two points | As many steps as the ear needs: every fiftieth of a semitone, every half step of 127 | Self-test 230 |
| Lines that were played in | Shown as the few points they need (3 for 201 in the test) | Self-test 230 |
| Glide and Wave | Two tools: from each note to the next; vibrato, swell and other waves that grow in and die away | Self-test 230 |

## Fixed

| Item | Before | Now | Tested by |
| --- | --- | --- | --- |
| A stretched note's bend, slide and pressure | Kept their old times | Go with the note's new length | Self-test 230 |
| A bend drawn past its note in the piano roll | Dark on dark | Light over the rows | By eye |

## Deferred

| Item | Why |
| --- | --- |
| Clip envelopes in the MIDI editor | They are drawn on the clip in the arrangement, as before |

## Licences

No engine patch and no new dependency.
