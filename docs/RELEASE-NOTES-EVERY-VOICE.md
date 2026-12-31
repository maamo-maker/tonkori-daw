# Every voice, in the clip

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Every Voice | In the note editor under the arrangement: the notes of a chord, a piano part or a mix, each a line of its own. All of the tools work on it: pitch, time, length, vibrato, slides, fades, a pitch drawn by hand, copies, splits; by the stretcher or by Tonkori's own voice engine | Self-test 268, robot `filemenu` |
| Harmonics told apart | Where the harmonic of one note lies on that of another, each keeps the level it has beside its own neighbours. A note moved in a chord is as loud in its harmonics as if it had been played there: 1 to 3 dB off with the voice engine, 2 to 5 with the stretcher, against 2 to 9 dB in the Tonkori Notes plug-in | Self-test 268 |
| A note heard while it is dragged | That note of the chord alone | Self-test 268 |
| One edit, one voice | What each voice changes is kept: a new edit makes that voice again and no other. Between edited notes the clip is the recording, bit for bit | Self-test 268 |
| In a layer | The guitar, the piano and the rest of a mix that was taken apart (Clip > Layers) open as every voice; the voice and the bass as one | Self-test 268 |

## Changed

- Nothing in the Tonkori Notes plug-in: its Every voice is as it was.

## Deferred

- The level of single harmonics, in the clip: in the plug-in for now.
- Drum hits and sound without pitch as notes.
- Moving a note from one layer to another.

## Licences

Nothing new.
