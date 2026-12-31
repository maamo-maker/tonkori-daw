# The notes of a recording, under the arrangement

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Notes in the app | Select an audio clip and press the MIDI editor's key: its notes open under the arrangement, on the same time axis | Robot `filemenu` |
| One Undo | Every edit of a note is a step of the session's Undo, and is saved and copied with the clip | Self-test 263, robot `filemenu` |
| An edit costs what its note costs | Only the stretch around the note is made again, in a clip of an hour as in one of a minute. Ten edits one after the other are the same, to the bit, as all of them at once | Self-test 263 |
| With everything else a clip has | After the Spectral Editor's regions, before the warp. A reversed or stretched clip is edited where you hear it | Self-test 263 |
| The key of the take | Correct Pitch begins with it | Self-tests 262, 263 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Two edited notes with a gap between them were one render | An edit of one had the whole phrase made again. A gap of 40 ms or more parts them now | Self-test 263 |

## Deferred

- Hearing a note while it is dragged, transitions between notes, drawing a pitch line, copy and paste of notes: `RELEASE-NOTES-NOTES-TOOLS.md`.
- Chords and layers. The plug-in window has them, as before.
- Clips edited in the plug-in keep their edits there.

## Licences

Nothing new.
