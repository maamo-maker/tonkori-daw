# Spectral editing

Some sounds cannot be cut out in time: a chair that creaks under a held chord, a hum, a squeak on a string. The Spectral Editor shows the clip as a picture, time across and pitch upwards, and lets you take hold of one part of it.

Select an audio clip and choose {{Clip > Spectral Editor...}}, or right-click the clip. The window follows the selection: click another clip to see that one. If there is nothing to draw, it says why: the recording is silent there, or its file is away.

<figure class="wide" data-shot="win-spectral"><figcaption>A squeak healed, and a tone turned down by 24 dB. Outside the boxes, nothing has changed.</figcaption></figure>

## Turn a sound down, or heal it

1. Choose **Box**, **Stroke** or **Time**.
2. Draw over the sound.
3. Set the level, or press **Heal**.

What you hear is the new sound as soon as it is made. A line at the bottom right says how far it is.

| Control | What it does |
|---|---|
| Box | A stretch of time and a range of pitch |
| Stroke | Paint over a sound that moves, such as a slide or a bird. Where a tone stands out under it, the stroke takes that tone's line. Hold [[Cmd]] as you let go, and it stays as you drew it |
| Time | A stretch of time, at every pitch |
| The level | How much louder or quieter the region is, from silence to +24 dB. Double-click for −24 dB |
| Heal | Whatever stands out in the region comes down to what is around it. The gap is filled with the sound beside it, not with silence |
| Itself only, With 1 harmonic... | The same region again at two, three, four times its pitch. For a hum or a whistle with its overtones |
| Off | The region does nothing until you switch it on again |
| Delete | Takes the region away. So does the [[Delete]] key |
| Sharp in time, Balanced, Sharp in pitch | How the sound is taken apart: short for clicks and attacks, long for tones close together |
| Colours | Each pitch in the colour it has on the waveforms, from blue for sub-bass to white for air; the louder, the stronger. The strip beside the scale is the key. Off: the scheme's own ink. The window opens as you left it |
| Notes, above the scale | The notes that were sung or played, each a thin line on its sound. With the mouse on one, its harmonics are lined too. Double-click it: a region along it, with its harmonics |
| Before | Shows the picture of the recording as it was. What you hear does not change |

## In the picture

| To | Do this |
|---|---|
| Move a region | Drag inside it |
| Change its size | Drag an edge |
| Start a new region over another | [[Opt]]-drag |
| Move through time | Scroll |
| Zoom in time | [[Cmd]]-scroll |
| Zoom in pitch | [[Cmd]]-scroll over the numbers at the left |
| See the whole clip | Double-click an empty place |
| Move the cursor | Click the ruler |

The line at the bottom reads the pitch under the mouse in hertz and as a note, and the time.

## What it does to the recording

Nothing. The recording stays as it is, on the disk and in the clip. The clip keeps the list of regions, and plays a file made from the two, in the folder **Spectral Edits** beside the session.

- Outside a region, every sample is the recording's own. Only the time a region covers, and the edge of one window on each side of it, is taken apart and put back together.
- Undo goes back one region at a time. With no region left, the clip plays the recording itself again.
- Splitting, trimming, fading and stretching the clip work as before, on what you hear.
- A copy of the clip has its own list.
- [Notes](#notes) that were edited are made after the regions, from what the regions leave. So the picture is the sound before the notes were moved: draw where a note was sung, not where it is now.

A clip that is warped or reversed is edited in the same way. The picture is the recording as you hear it: a reversed clip runs backwards in it, and the time along the top follows the warp. The regions belong to the recording, so they stay with the sound they are on when you move a warp marker, clear the warp or turn the clip round. The warp is made again after each change, which takes a moment on a long clip.

## Try it

Record a held note and knock on the table. Open the Spectral Editor, choose **Time**, drag over the knock and press **Heal**. Then press **Before** to see what was there.
