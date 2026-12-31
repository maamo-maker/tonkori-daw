# A sung note at another pitch, made by Tonkori itself

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Voice, beside Stretcher | A second engine for moving notes, 64-bit throughout. You choose it for each clip, in the note editor's bar. The stretching library stays the one a clip begins with | Self-test 265 |
| How it works | The voice is taken apart into its harmonics and what is not one. The harmonics move, under the colour the voice has. Breath, noise and consonants stay where they are | Self-test 265 |
| No seam | After a moved note each harmonic turns back to where the recording has it. A fifth of a second later it is the recording again, to the last bit | Self-test 265 |
| Only for one voice | Where less than 70 % of the sound follows the pitch that was found, the stretcher does the work | Self-test 265 |

Measured against the same voice sung at the new pitch, over six moves of 3 and 7 semitones: what differs is 19 dB down at the worst, and 6 dB less than with the library at the least. A move lands within a cent. On recordings of real voices it is less rough than the library by about 1 dB, and keeps the pulse of the voice nearer to what was sung. Ears decide.

## Deferred

- Longer and shorter notes: the stretcher makes those still, and Voice then moves their pitch.
- The same for each note of a chord.
- A phrase of more than 90 seconds without a gap: the stretcher moves it.

## Licences

Nothing new.
