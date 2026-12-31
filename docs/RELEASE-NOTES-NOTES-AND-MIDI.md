# Notes, MIDI and the Spectral Editor together

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Notes to a MIDI track | The notes of a recording, as they are after your edits, as a MIDI clip on a track under it, with an instrument. At their nearest keys, or with every slide and vibrato (MPE) | Self-test 269, robot `filemenu` |
| Follow a MIDI clip | The notes go to the pitches of a MIDI clip, or to its pitches and times, in the octave they were sung in. Each voice of a chord finds its own | Self-test 269, robot `filemenu` |
| The sound behind the notes | Sound, or B: each tone at the pitch it really has, thinner than a spectrum's bins | Self-test 269, robot `filemenu` |
| The notes over the sound | Notes, in the Spectral Editor: each a thin line, its harmonics with the mouse | Self-test 269, robot `filemenu` |
| A note as a region | From either editor: along its line, with its harmonics | Self-test 269, robot `filemenu` |
| A stroke finds its tone | Painted roughly along a tone, it takes the tone's own line: within 5 cents, from 140 cents off by hand, in the test. Over noise, or with Cmd, it stays as drawn | Self-test 269 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Regions on a clip whose notes were moved | The Spectral Editor showed the sound with the notes moved, and its regions act before that: a region drawn on a moved note caught the place it had left. The sound before the notes' edits is shown now | Self-test 269 |

## Deferred

- The Spectral Editor inside the notes' dock.
- Bends in the MIDI clip that is followed: its keys are followed.

## Licences

Nothing new.
