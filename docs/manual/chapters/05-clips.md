# Clips, fades and gain

A clip is a window onto a file. Trimming, fading, gaining and stretching change how the clip plays. The file is not touched.

## Fades

Drag a clip's top corner with the Smart Tool to make a fade. Option-drag bends its curve.

| To | Keys |
|---|---|
| Open the fade editor, with numbers | [[Cmd F]] |
| Create fades, or a crossfade from the time selection | [[Opt Cmd F]] |
| Delete fades | [[Opt Cmd Delete]] |
| Switch the selected clips' fades off and on, keeping them | [[Opt F]] |
| Session auto-fades on or off | [[Shift F]] |

The **fade editor** takes a length and a curve as numbers, so a fade can be repeated exactly. Fades are programmable and work live: you hear a change as you make it, even while recording.

**Session auto-fades** put a fade of a length and shape you choose on clip edges. A fade's shape can be saved as a preset, or set as the auto-fade shape. With auto-fades off, an untouched clip renders bit for bit.

## Crossfades

Overlap two clips, select the overlap as time, and press [[Opt Cmd F]]. Double-click the overlap, or press [[Opt Cmd X]], for the **crossfade editor**. It sets the length and both curves, and a **splice-point offset** that slides the join without moving either clip.

## Clip gain

<figure class="wide" data-shot="main-clips-close"><figcaption>Clips close up.</figcaption></figure>

Every clip has a gain of its own, applied before the track's plug-ins.

| To | Keys |
|---|---|
| Clip gain up or down 1 dB | [[Opt Cmd ↑]] and [[Opt Cmd ↓]] |
| Show or hide clip gain lines | [[Opt Cmd G]] |

The **gain line** is drawn on the clip. Click it to add a point and drag to move it. Option-click deletes a point. Cmd-drag moves the whole line, and Shift keeps a move vertical. {{Clip > Clip Gain > Clear Clip Gain Line}} removes it.

In the Inspector a clip's gain is a knob. Hold Option, or Option and Command, for fine steps, as on every knob in the app.

## Time and pitch

Option-drag a clip's edge to stretch it. The Inspector takes a percentage and a pitch. {{Clip > Time & Pitch > Reset Time & Pitch}} returns the clip to itself.

For the best quality, right-click an audio clip and choose **Time & pitch**. The offline process takes:

- a new length as a percentage, a length in seconds, or a tempo change;
- pitch in semitones and cents, with formants kept if you ask;
- a quality (Good, Better, Best);
- a localisation from 1, where attacks stay sharp, to 5, where sustained tones stay smooth.

The whole source is processed once in the background into the session's "Processed Audio" folder, and the clip plays that. **Restore the original audio** undoes it.

## Split, heal and consolidate

| To | Keys |
|---|---|
| Split | [[Cmd E]] |
| Heal a separation | [[Shift Cmd J]] |
| Consolidate | [[Cmd J]] |

**Heal Separation** rejoins pieces that still line up with their file.

**Consolidate** makes one clip of several. Audio clips are rendered as they play, with their gain and fades, before the track's plug-ins and fader, into the session's Audio Files. MIDI clips merge into one. Over a time selection, Consolidate takes every clip under the range on every track it covers, cuts at the edges and keeps the parts outside.

## Clip groups

{{Clip > Group Clips}} [[Ctrl Cmd G]] makes clips move, split, copy and delete as one. [[Ctrl Shift Cmd G]] ungroups them.

{{Clip > Save Clip Group to Library...}} keeps a group, and {{Clip > Insert from Library...}} places it in this session or another. The library holds named items inside the session and in a shared folder.

## The Clip List

<figure class="wide" data-shot="win-clip-list"><figcaption>The Clip List.</figcaption></figure>

{{Window > Clip List...}} lists every clip of the session. Select one there and choose {{Clip > Replace Clip with Clip List Selection}} to swap it for the selected clip on the timeline.

## Rename, many at once

[[Opt R]] or [[Cmd R]] renames a clip, a track or a marker. The name is selected, ready to type.

{{Clip > Batch Rename...}} [[Ctrl Shift R]] renames by find and replace, prefix, suffix and numbering. It can rename the audio files too, inside the session's folder, with every clip following. One Undo puts back the names and the files.

## Remove silence

{{Clip > Remove Silence...}} cuts clips at their silences without touching the files. It has presets, and the whole pass is one undo step.

## Process with a plug-in

{{Clip > Process with Plug-in...}} renders a clip through any plug-in. The plug-in's latency is compensated and the original is kept. {{Clip > Revert to Unprocessed}} goes back.

## Remove one sound

{{Clip > Spectral Editor...}} takes hold of a cough, a squeak or a hum by its pitch and its place in time. The recording is kept. See [Spectral editing](#spectral).

## Beat Detective

<figure data-shot="dialog-beat-detective-7"><figcaption>Beat Detective.</figcaption></figure>

{{Clip > Beat Detective...}} works across a drum kit's tracks. Every microphone is cut at the same beats and moved alike, so the phase between them is kept.

## Reverse and deactivate

[[Shift R]] reverses an audio clip. [[0]] deactivates the selection: a clip or a track is muted without being removed.

## Colour waveforms and similar sounds

{{View > Waveform Colours}} draws waveforms three ways.

- **Track colour.**
- **Frequency colours**, in the colour of what is sounding: blue for sub-bass, magenta for bass, red for lows, orange for low mids, then yellow, green, cyan, and white for air.
- **Pitch colours:** red low, green mid, blue high, grey for noise.

Each file is analysed once, in the background.

{{Clip > Find Similar Sound}} [[Opt Shift Cmd F]] marks every place in the session that sounds like the time selection, or like the 300 ms after the insert marker, with a similarity score. [[Opt Cmd .]] and [[Opt Cmd ,]] step through the marks.

## Try it

1. Split a clip in two with [[Cmd E]] and drag the second piece over the end of the first.
2. Select the overlap and press [[Opt Cmd F]].
3. Double-click the crossfade and move the splice offset while it plays.
