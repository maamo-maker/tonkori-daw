# The notes of one layer

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Notes of a layer | In the note editor, a row of names for a clip with layers: the clip, and each of them. A note is moved in that layer alone, inside the mix; the rest is the recording, bit for bit | Self-test 267, robot `filemenu` |
| From the lane | A double-click on a layer's lane, or Notes of This Layer in its right-click, opens them | Robot `filemenu` |
| What it is sung against | The notes of the other layers lie faintly behind | Self-test 267 |
| Layers to Tracks | Takes the notes along, still to be edited | Self-test 267 |

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Clip > Layers to Tracks (new in this build) | With a clip that begins before its layers do, is turned round or warped, the new clips were in the wrong place, or played the whole recording | Self-test 267 |

## Deferred

- The voices of a chord in the note editor: in the Tonkori Notes plug-in for now.
- Moving a note from one layer to another.

## Licences

Nothing new.
