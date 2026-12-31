# Layers under a clip

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Clip > Layers | What a clip is made of, each on a lane under it: level, pan, mute, solo, inside the one clip | Self-test 266, robot `filemenu` |
| In the background | They are looked for while you work. The clip shows how far it is, and gets them when they are there. Stopped, nothing is left behind | Self-test 266 |
| Nothing is separated twice | What is found is kept beside the session, named after the sound. Another clip of the recording, and the session the next day, has it at once | Self-test 266 |
| The recording itself | With nothing changed the clip plays its recording. A muted layer is the recording less that layer, to -130 dB. With the Rest they always add up | Self-test 266 |
| A stretch of one layer | Drag across its lane: Delete makes it silent there, the clip gain keys louder and softer | Self-test 266, robot `filemenu` |
| Clip > Layers to Tracks | Each layer as a clip on a track of its own, in a group, with the clip's place, stretch and fades | Self-test 266 |

The layers come first in what a clip plays: then the Spectral Editor's regions, then its notes, then its warp.

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Undo that did nothing | After a clip was added or moved past another, or a track was added, the first Undo could do nothing one could see: putting them in order a moment later was a step of its own. It is part of the same step now | Self-test 266 |
| A session saved elsewhere | After Save As into another folder, Save a Copy, Save a Copy with All Audio, a restored autosave or an import of tracks, a clip with spectral regions, moved notes or a plug-in rendered into it played on, but no longer knew the recording it was made from: it could not be edited on, or taken back. All of its files go along now | Self-test 266 |
| Files renamed in a batch | The same, for what was made of a renamed recording | Self-test 266 |

## Changed

- Nothing in Separate Stems: it works as before.

## Deferred

- Moving a stretch of sound from one layer to another.
- Opening the note editor on one layer: next.
- A change of level is heard when the clip's file is made again: well under a second for a song, longer for a clip of an hour.

## Licences

Nothing new.
