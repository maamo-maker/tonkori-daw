# The Spectral Editor shows the sound, or says why it cannot

The owner, 30 December: "spectral editor doesn t show anything when I open it in the right click".

## Fixed

| Item | What it was | Self-test |
|---|---|---|
| **On a Mac the window was empty** | A picture of 24-bit pixels was asked for. A Mac gives 32 bits all the same, and the 24-bit pixels written into it left every one of them see-through. On Linux the picture showed, so nothing here noticed; and the Mac's own tests used the window's tools and never looked at its canvas. 32 bits are asked for and written now | 246 |
| Right-clicking another clip closed the window | With the editor already open, choosing **Spectral Editor...** on a second clip closed it. From a clip's right-click it now always opens, on the clip that was clicked | the File menu's robot |
| An empty picture for a file of many channels | Only the first two channels were drawn. A field recorder's file, a film's stem or a microphone array with nothing on its first two came out blank. Every channel counts now | 246 |
| An empty picture that stayed empty | A file that was away, or could not be read at that moment, was never looked at again, and nothing was said. It is looked for again every second | 246 |
| Nothing said when there is nothing to draw | The window says so: the sound is being drawn; this part is silent; the file is not where the session left it; it could not be read | 246 |
| With several clips selected, the first was shown | The one that was right-clicked is shown | 246, the robot |
| It opened on the main display | It opens over the session, on the screen the session is on | |

## Built

| Item | What it is | Self-test |
|---|---|---|
| A test that looks | The window was tested for its tools and never for its picture. Fifteen kinds of clip are opened, and the canvas is looked at: trimmed, sped, looped, reversed, following the tempo, quiet, past its end, 96 kHz, AIFF, FLAC, one to six channels | 246 |
| Nomos on an audio track | Nomos before Yenisei Mouth, with no instrument: the line is sung through the recording. It worked already; now it is checked in the engine, and the manual says how | 245 |
| The manual | The Spectral Editor's two pictures were empty and are taken again | 208 |

## Deferred

Nothing.

No new dependency.
