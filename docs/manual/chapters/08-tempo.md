# Tempo and warp

A session has a tempo map and a metre. Audio clips can ignore it, follow it, or be bent to it with warp markers.

## The tempo and metre strip

{{View > Show Tempo Track}} opens a strip under the ruler that shows the tempo as it plays.

| To | Do this |
|---|---|
| Add a tempo change on the nearest beat | Click in the strip |
| Change a tempo | Drag its point up or down. Shift moves in hundredths |
| Move a change | Drag its point sideways |
| Delete a change | Double-click its point |
| Type a tempo | Double-click empty space |

Right-click the strip for the rest:

- a tempo change here;
- a **time signature change** here (3/4, 6/8, 7/8 and so on);
- a ramp to the next change;
- the tempo from the time selection, given how many bars it is;
- **tap tempo**.

## Clips and the tempo

Right-click an audio clip and choose **Tempo and warp**.

- **Detect tempo** finds the clip's tempo and its first beat, as you hear them: at the clip's speed, and backwards if it is reversed. Then you choose: set the session to it, set it and line the clip's first beat up with a bar, or make the clip follow the session.
- **Follow the session tempo** stretches the clip with the session's tempo and its changes, in real time. A file that says its tempo comes in with this on: "bpm" in its name, or loop data inside it. No other file does.

## Warp markers

Warp markers pin moments of the audio to moments of the timeline. The audio between two markers stretches.

| To | Do this |
|---|---|
| Add a marker | Double-click at the bottom of the clip |
| Move that moment in time | Drag the marker's handle, at the bottom of the clip |
| Remove a marker | Option-click its handle |

The same menu offers:

- **Warp markers on the attacks**, which places one on every hit.
- **Quantise the warp markers to the grid**, fully or half way. This is audio quantise.
- **Clear warp**, which returns the clip to the original.

A clip of any length can be warped, and takes no more memory for being long. A long one works behind a progress window, and so do Detect tempo and finding the attacks. **Cancel** stops it at once: the clip plays the audio it did, and its markers go back to where that audio has them.

Warped audio is rendered with Rubber Band's R3 engine into the session's "Warped Audio" folder. Clips that must stretch live (tempo-synced, warped and pitched ones) are resampled with the best sinc filter.

## Ableton Link and MIDI clock

{{Transport > Ableton Link}} joins a Link session on the network, so the tempo and the beat are shared with other Link applications. It is off by default.

{{Transport > MIDI Clock Out...}} sends the session's tempo to hardware as MIDI clock.

## Try it

1. Drop a drum loop into an empty session.
2. Right-click it, choose **Tempo and warp > Detect tempo**, and set the session to it.
3. Open the tempo strip, click at bar 9 and drag the new point up. The loop follows.
