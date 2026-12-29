# What's new: every file, whatever its length

The last parts of the app that held a whole recording in memory now read it a stretch at a time. What they give is the same as before, to the last bit.

## Fixed

Memory is what the step takes over what the app holds already. "Before" is for two hours at 48 kHz.

| Item | Before | Now | Tested by |
| --- | --- | --- | --- |
| Reference Strip | 2.6 GB, twice that while a file at another rate was read. Over 30 minutes it was refused | 1 MB. Any length. It plays from a working copy on the Mac's own disk | 243, 52 |
| Tonkori Notes, one voice | The source and an edited copy of all of it: 5 GB in stereo. Each edit made the whole copy again | About 15 MB for 15 minutes and little more for longer: only the notes are held. Only what an edit changes is kept, on disk; the rest plays from the source | 243, 6, 22 |
| Tonkori Notes, every voice | A spectrum 16 times the size of the audio, twice: over 40 GB | One frame at a time | 243, 66 |
| Tonkori Notes, Find layers | The four stems in memory: 10 GB. As many chunks in the models as the Mac has cores, up to 18 GB more | On disk, and as many chunks as the Mac has room for beside the host | 66 |
| Export MXF | The mix, twice when it was at another rate: up to 5 GB | Read along with the picture | 243, 109 |
| Compute Spot Mic Positions | About 50 GB, or a crash, on a selection of two hours | Under 100 MB. In a selection over 20 s the clap is looked for first | 243 |
| Import B-format, Convert to Ambisonics | Up to 21 GB for third order, and more than once | 2 MB. A long file is read behind a progress window, with Cancel | 243, 78 |
| Export B-format | 24 speakers and 16 channels in full: over 90 GB | 2 MB, with Cancel. A track is written the same way | 243, 78 |
| Import and export ADM BW64 | Every bed and object at full length: 1.3 GB for each | 8 MB for 12 objects of an hour. An import is read once, however many objects it has | 243, 76 |
| Transcribe | The recording at its own rate, beside what Whisper hears | Only what Whisper hears: 0.6 GB for two hours | 93 |

Found on the way:

| Item | What was wrong | Now | Tested by |
| --- | --- | --- | --- |
| A session opened while the last one's reference was still being read | The old session's reference arrived in the new one | It is dropped | |
| Tonkori Notes on a long clip, several quick edits | Each one's work was done to the end before the last was heard | A later edit stops the earlier one's work at once | 243 |
| Tonkori Notes with the disk full | | The window says why, and what to do | |

## What stays the same

Each result is compared with Build 81's own code, which is kept in the tests: the reference and its loudness in four formats, 21 kinds of B-format file, ADM files byte for byte, the MXF mix at three rates, six kinds of note edit in mono and stereo, and five in a chord.

One thing differs on purpose. With layers found in Tonkori Notes, a clip used to differ from its source in the last bit even where nothing was edited. It is now the source itself there.

## What it asks of the disk

The Reference Strip and Tonkori Notes keep working copies on the Mac's own disk while they are used: about 1.4 GB for an hour of stereo at 48 kHz, and in Tonkori Notes up to as much again for the edits. The files have no name, so nothing of them can be left behind, even after a crash. 1 GB is always left free.

## Deferred

Nothing of this kind is left that is known. Whisper itself still takes about 0.6 GB for two hours, which is how it works.

## Licences

No new dependency. Rubber Band (GPL-2.0-or-later), Demucs v4 and demucs.cpp (MIT), Eigen (MPL-2.0) and whisper.cpp (MIT), as before.
