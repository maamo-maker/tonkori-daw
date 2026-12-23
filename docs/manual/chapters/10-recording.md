# Recording

Recording is written as 32-bit float WAV at the device's rate, up to 384 kHz. Takes go into the session's `<Session> Audio/` folder. You can edit while you record.

> **Recording** Vermilion is the record colour, in every scheme. In this manual, as in the app, it marks recording and overs and nothing else.

## Arm and record

1. Click a track's input button in its header and choose an input. A MADIface offers 64 mono inputs.
2. Arm the track: click its record button, or select it and press [[Shift C]]. Arming a track with no input assigns a free one.
3. Press [[F9]] to record. [[Space]] stops.

Recording starts at the cursor. With a pre-roll it starts that much earlier, and with a count-in it starts after the count. The status bar says where the take will start.

| Switch | Where |
|---|---|
| Pre-roll, post-roll, count-in | {{Record}} menu |
| Metronome | [[O]] |
| Punch in and out on the loop range | {{Record > Punch In/Out}} [[Shift Cmd P]] |
| Punch in and out on the fly, while playing | {{Record > Punch In/Out on the Fly}} [[Opt F9]] |

After a punch-out on the fly, playback continues.

## Takes and comping

Recording over a clip keeps the old one. The new take plays in the main lane, and the clip that was there is kept whole on a take lane.

| To | Do this |
|---|---|
| Show or hide the take lanes | [[Opt Cmd L]] |
| Comp a range from a take | Swipe across that take's lane |
| Use all of a take | Double-click it |
| Promote the selected take, or its time selection, to the main lane | [[Opt Cmd V]] |
| Delete a take | Click its name, then [[Delete]] |

When you delete a take, the lanes close up.

## Record one track into another

A track can record another track of the session, as Ableton Live's "Audio From" does. Click the recording track's input button and look under **Session tracks**. Point to the source and choose where to take its sound from.

<figure data-fig="fig/record-taps.svg"><figcaption>The three places a source track can be recorded from.</figcaption></figure>

| Tap | What you record |
|---|---|
| Pre FX | The clips as they play, before the plug-ins |
| Post FX | After the plug-ins, before the fader |
| Post Mixer | After the fader, pan and mute |

The button then reads, for example, "Bass · Post FX". Muting the source silences only Post Mixer. Buses and groups are sources too. A MIDI track's input menu lists the other MIDI tracks' MIDI.

A track whose sound already reaches this one is greyed, because recording it would make a loop. A send or an output that would make one is refused for the same reason.

## Background recording

{{Record > Background Recording}} writes every input to disk all the time, whether the transport runs or not. It keeps the last 30 minutes, in one-minute segments, and can mirror them to a second drive.

**Capture** turns what was just played into clips on the armed tracks. If the transport was running, they land where they were played.

| Capture the last | Choose |
|---|---|
| 10 seconds, 1 minute, 5 minutes | {{Record > Capture from Background Recording}} |
| 30 seconds | [[Opt Shift Cmd C]] |

{{Record > Background Recording Settings...}} sets how long to keep, the mirror drive, and a second folder that every new take is copied to and checked by size.

## Several recorders at once

<figure class="wide" data-shot="win-recorders"><figcaption>The Recorders window, before the first recorder is added.</figcaption></figure>

{{Record > Recorders...}} runs several multitrack recorders together, each to its own drive and format. They start with Record, on the same sample. **Run Recorders Now** starts them at once.

## DSD

DSD is recorded from a converter that sends it as DoP, or modulated from PCM. DSF and DSDIFF files (DSD64, 128 and 256) import as DXD, 352.8 kHz float, and are edited that way. [Export, CD and DDP](#export) covers writing DSD.

## Field recorder

{{Clip > Field Recorder}} expands a guide clip into its original channels by timecode, from the folder of field recordings you name.

## Notes, logs and locks

<figure class="wide" data-shot="win-take-log"><figcaption>The Take Log.</figcaption></figure>

| To | Choose |
|---|---|
| Add a take note, which becomes a marker | {{Record > Add Take Note...}} [[Opt Cmd N]] |
| See every take with its notes, star ratings and comments | {{Record > Take Log}} [[Opt Shift Cmd L]] |
| Make keys do nothing during a take | {{Record > Lock Keyboard While Recording}} |
| Stop anything from being recorded until it is switched off | {{Record > RecordLock (no recording until it is off)}} |

The Take Log exports as CSV. The keyboard lock protects a long concert take from a stray key.

## Buffer modes

{{Transport > Tracking Buffer (lowest latency)}} chooses the lowest latency the device offers. {{Transport > Mixing Buffer (most plug-ins)}} gives plug-ins the most time per block. With monitoring done in TotalMix FX, the Mixing buffer is safe while recording. See [The interface and TotalMix FX](#rig).

## Try it

1. Arm a track and press [[F9]]. Play eight bars and press [[Space]].
2. Put the insert marker back at the start and record again.
3. Press [[Opt Cmd L]]. Swipe across the first take's lane where it was better.
