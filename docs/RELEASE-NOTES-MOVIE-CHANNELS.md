# What's new: every channel of a movie's sound

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| A movie's channels on tracks of their own | File > Import > Import Video. A movie with more than two channels comes in with left and right on one stereo track and each other channel on a mono track: "L R", "C", "LFE", "Ls", "Rs" for 5.1. The window also offers one track for each stream, and a mono track for every channel. Each track is panned to its side at the level it has in the movie. C and LFE play from both sides, 3 dB lower in each | Self-test 240, robot `filemenu` |
| Clip > Split Channels | The same for a clip already in the session, with the front pair in stereo or everything in mono. Nothing is copied or rendered. The clip stays, muted, and one Undo takes it all back | Self-test 240, robot `filemenu` |
| Channels have names | The files made from movies say which speaker each channel is, and other applications can read it. A recorder's own names (Boom, Lav 1) are used where a file has them | Self-test 240 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| A 5.1 clip looked like a stereo one | Only the first two channels of a clip were drawn. Each channel now has its own row | Robot `filemenu` |
| A clip that plays one channel of its file drew another | A clip made by Expand Channels to New Tracks showed the first two channels of the recording. It now shows its own | Robot `filemenu` |
| Some movies' sound was refused, or its channels mixed | A 7.1 QuickTime movie was refused. In 3.0, quad, 6.0, 7.0 and wide 7.1, some channels were blended into others and some came out empty. The same was true of sound files that Tonkori converts on import. 15 layouts are now checked, channel by channel | Self-test 240 |
| A stream that could not be read went unmentioned | The message was written over at once. A window now says which stream did not come in | Not tested by a robot: every stream it has can be read |

## Deferred

| Item | Why |
| --- | --- |
| A 5.0 clip on a 5.1 bed | A bed takes its channels in order, so a clip without an LFE would put Ls on it. Split the clip instead |

## Licences

No new dependency.
