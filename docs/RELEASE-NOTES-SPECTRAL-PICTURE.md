# The Spectral Editor shows the sound; every plug-in looked at and listened to

The owner, 30 December: "spectral editor doesn t show anything when I open it in the right click", "yes an empty window appears", and "test all plugins for this issue. fix other issues along the way."

## Fixed

| Item | What it was | Self-test |
|---|---|---|
| **On a Mac the window was empty** | A picture of 24-bit pixels was asked for. A Mac gives 32 bits all the same, and the 24-bit pixels written into it left every one of them see-through. On Linux the picture showed, so nothing here noticed; and the Mac's own tests used the window's tools and never looked at its canvas. 32 bits are asked for and written now | 249 |
| Right-clicking another clip closed the window | With the editor already open, choosing **Spectral Editor...** on a second clip closed it. From a clip's right-click it now always opens, on the clip that was clicked | the File menu's robot |
| An empty picture for a file of many channels | Only the first two channels were drawn. A field recorder's file, a film's stem or a microphone array with nothing on its first two came out blank. Every channel counts now | 249 |
| An empty picture that stayed empty | A file that was away, or could not be read at that moment, was never looked at again, and nothing was said. It is looked for again every second | 249 |
| Nothing said when there is nothing to draw | The window says so: the sound is being drawn; this part is silent; the file is not where the session left it; it could not be read | 249 |
| With several clips selected, the first was shown | The one that was right-clicked is shown | 249, the robot |
| It opened on the main display | It opens over the session, on the screen the session is on | |

In the plug-ins' windows, found by a painter that watches every word (group 250):

| Item | What it was | Self-test |
|---|---|---|
| Parhelion | Its thirteen knobs were 21 points across. 44 to 45 now, in a window 70 points taller | 250 |
| Generator | The Session timecode button lay on the Starts at knob | 250 |
| Loudness Check | PASS lay on the words TRUE PEAK MAX. It stands under them | 250 |
| Parametric, Graphic and Precision EQ, Channel Strip, Bus Strip | 20k was cut at the edge and lay on the lowest number of the scale; curves were drawn over the numbers; in the light schemes a band's name and its number were too pale. The decibels stand on the left now, on small plates | 250 |
| Level Meter, Phase Scope, Surround Meter, Loudness Check | The number at the top of the scale was cut in half; the correlation's number was lost in its own bar | 250 |
| Imager, Exciter, Multiband Dynamics | The numbers and names could not be read on the bars | 250 |
| Dynamics, Channel Strip | The curve began on top of its own scale's first figure, −72 | 250 |
| Redither | Both ends of the frequency scale were cut | 250 |
| Lapidary, Modulometer | A mark stood on the 0 of the polar scale; the needle's pivot on LEFT and RIGHT | 250 |
| Cantoria, Drumlin, under the lid | The list of their parts ran out of the page, and over Cantoria's knobs. Two columns now | 250 |
| Instruments | An In gain that could do nothing, as no sound comes in, is no longer shown; nor In and Out on Ephemeris, which plays notes. Sessions keep the values | 251 |

## Built

| Item | What it is | Self-test |
|---|---|---|
| A test that looks | The window was tested for its tools and never for its picture. Fifteen kinds of clip are opened, and the canvas is looked at: trimmed, sped, looped, reversed, following the tempo, quiet, past its end, 96 kHz, AIFF, FLAC, one to six channels | 249 |
| Nomos on an audio track | Nomos before Yenisei Mouth, with no instrument: the line is sung through the recording. It worked already; now it is checked in the engine, and the manual says how | 245 |
| Every plug-in's window, on every machine | What this machine's own painter draws is what a plain painter in memory makes of it, patch by patch: 74 pages (13 of them under a lid), in Paper and in Ink. This is the difference that emptied the Spectral Editor on a Mac | 250 |
| Every plug-in's window, by its words | No word cut, covered, crossed or too faint (7,300 of them); no control covered; no knob under 28 points; every control sets something (1,675) | 250 |
| Every plug-in's Bypass | The sound passes to the bit, at the same delay; instruments fall silent; note tools let the keys by; switched while it plays, no click | 251 |
| Every control changes something | 1,066 controls, each tried where it has something to do: over 1,000 are heard or played, the others seen in the window. 44 more are set aside by name, each with its reason, in the test | 251 |
| A guard before every push | 24-bit pixels written by hand are refused (`scripts/check-mac-traps.sh`) | |
| The manual | The Spectral Editor's two pictures were empty; they and 49 pictures of plug-ins are taken again | 208 |

## Deferred

Nothing.

No new dependency.
