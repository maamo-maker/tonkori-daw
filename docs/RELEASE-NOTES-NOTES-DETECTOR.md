# The note editor hears better

Tonkori Notes has a new detector for one voice. The tools and the window are the same.

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| The pitch, in 64-bit | From 27.5 Hz to 4.2 kHz at any sample rate. It was 50 Hz to 1.5 kHz. On a voice with vibrato and a scoop, 95 frames in 100 are within 0.9 cents. It was 22 | Self-test 262 |
| Octaves are held | One path is chosen through the whole take, so a frame or a note with a weak fundamental does not jump an octave. With the even harmonics five times the odd ones, 82 % of the old frames were an octave out. None are now | Self-test 262 |
| Notes start on their attack | Within 4 ms on a voice, 0.5 ms on a plucked string. It was 13 and 10 | Self-test 262 |
| A note is named by the pitch it holds | The scoop into it and the fall out of it do not count | Self-test 262 |
| What lies between | Sibilants, breaths and silence are told apart, and are not notes | Self-test 262 |
| The key, and the tuning | Found from the notes. A take tuned to 432 Hz reads 432. The window does not show it yet | Self-test 262 |
| Kept for the next time | What was found in a recording is read the next time it is opened, in any session. An hour's worth opens in under a tenth of a second. The folder keeps itself under 1 GB | Self-test 262 |
| The note bench | `--note-bench` prints these figures, and the same for a folder of recordings | |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Vibrato taken out left half of it | It was averaged over a fixed eighth of a second, and four tenths of a vibrato counted as drift. It is averaged over whole turns of the vibrato now | Self-test 262 |
| A note moved far kept more of its vibrato | The change of pitch reached the stretcher at the wrong moment, by 6 ms for three semitones and 20 for an octave | Self-test 262 |

## Changed

- A clip opened before keeps its notes and your edits. The pitch line under them is the new one.
- Convert to MIDI and the cleaning of stems hear as they did.

## Deferred

- The key and the sibilants in the window. Correcting by hand what the detector found.
- The sound of a note moved far is still the stretching library's. The bench has its figures now, and Tonkori's own way of making it is measured against them next.

## Licences

Nothing new.
