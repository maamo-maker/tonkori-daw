# What's new: Detect Tempo, Warp and Time & Pitch on clips of any length

The last clip tools that held a whole file in memory now read it a stretch at a time, as Separate Stems does. What they give is the same as before, to the last bit.

## Fixed

| Item | What was wrong | Now | Tested by |
| --- | --- | --- | --- |
| Detect Tempo on a long clip | The whole clip and its spectra were held in memory: about 9 GB for two hours. The app stood still while it worked, with no Cancel and no memory guard | It takes about 10 MB for any length. From a minute and a half of audio on, it works behind a progress window, with Cancel, under the guard | Self-test 242 (1, 10 and 120 minutes) |
| Warp on a long clip | The file was held twice: about 5 GB for two hours. There was no Cancel | Read and written a third of a second at a time. Cancel stops it: the clip plays the audio it did, and its markers go back to where that audio has them | 242, robot `midi` |
| Offline Time and Pitch on a long clip | The same, over 5 GB for two hours at 110 % | The same. Nothing of a cancelled file stays | 242 |
| Warp Markers on the Attacks, Tab to Transient and Beat Detective | Each read the whole file into memory, on the thread that draws the app | Read as it is needed. Long clips behind a progress window, with Cancel, under the guard | 242, robot `midi` |
| A warp or a Time and Pitch that failed said nothing | With the disk full, the clip only stayed as it was | The reason is said. The room on the disk is checked before it starts | 242 |
| Tab to Transient on a warped clip | The cursor went to where the attacks were before the warp | It goes to where they play. Beat Detective hears them there too | 242 |
| Tab to Transient on a reversed clip | It went by the audio played forwards | It goes by the audio as it is heard | 242 |
| Detect Tempo on a clip at another speed | It gave the file's tempo | It gives the tempo you hear: a 100 BPM file played a quarter faster is 125 | 242 |
| Files that vanish in the middle of a job | Separate Stems with MIDI, and the DSD export, ended the app when a file they had just made was gone (its disk taken out) | They stop, and say so | 241 |

## Fixed: the clip launcher

Found by this pull request's own Mac run. Both were in the app before it.

| Item | What was wrong | Now | Tested by |
| --- | --- | --- | --- |
| Back to Arrangement could leave a track silent | When no audio was played for about a tenth of a second after the click (a very large buffer, a busy Mac), the track went back to its slots, which then stopped. Neither was heard | The track stays with its arrangement until its slots have stopped, however long that takes (engine patch 0045) | 110 |
| A scene launched straight after Back to Arrangement didn't start | Within a tenth of a second, the first click cancelled the launch | The launch counts | 110 |

## What stays the same

Tempo and first beat, warped audio, and stretched or shifted audio in Good, Better and Best are bit for bit what Build 81 gave: its own code is kept in the tests and compared.

## Deferred

These still read a whole file into memory, and are for other pull requests: the reference track of the A/B strip, Tonkori Notes opening a clip, the MXF export's audio, spot loudness checks, and Ambisonics file import and conversion. Exports, imports and conversions behind a progress window are under the guard.

## Licences

No new dependency. Rubber Band (GPL-2.0-or-later), as before.
