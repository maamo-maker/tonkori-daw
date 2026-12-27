# The Record menu

The Record menu starts recording, sets what surrounds a take, and keeps what you played when you were not recording. The method, from arming a track to comping, is in [Recording](#recording).

<figure class="wide" data-shot="win-menu-record"><figcaption>The Record menu.</figcaption></figure>

<div data-ref="keyset"></div>

## Recording

### {{Record > Record}}

Starts recording on the armed tracks. Press it again, or Stop, to finish. The take is kept, filed on its lane, and the session is saved.

Where it starts:

| | Record starts |
|---|---|
| Nothing special on | Where Play would start, less the pre-roll |
| Loop on | The same. The first take runs from there to the loop's end. Each pass after it covers the loop. Every pass is on its own lane, and the last whole one is on the main lane |
| Punch on | It plays from the insert marker, or from before the range when the marker is inside it, and records only inside the range |
| Loop and Punch on | It records only inside the range, pass after pass |
| Already playing | At once, where the playhead is |

While you record, nothing you click on the timeline moves the playhead or ends the take. The status bar says so. A loop shorter than two seconds cannot be recorded round, and the status bar says that too.

If the interface's clock looks wrong, a warning shows in the status bar. Recording goes on: the decision is yours.

### {{Record > Punch In/Out on the Fly}}

While playing, starts recording on the armed tracks without stopping. Press it again to stop recording and go on playing. The status bar shows where you punched. Nothing happens if the transport is stopped.

### {{Record > Punch In/Out}}

Ticked, recording happens only inside the loop range, however early you start.

## Around the take

### {{Record > Pre-Roll On/Off}}

Plays some seconds before the point where you record or play. Two seconds, unless changed in {{Settings > Editing & transport}}.

### {{Record > Post-Roll On/Off}}

Plays on after the end of a selection or a punch. One second, unless changed.

### {{Record > Count-In On/Off}}

Counts one bar before recording starts. You hear the click alone, not the session.

### {{Record > Metronome}}

Turns the click on or off, while playing and recording.

## Background Recording

Every open input is recorded all the time, whether the transport runs or not. Nothing appears in the session until you ask for it.

### {{Record > Background Recording}}

Turns it on or off. The status bar says how many inputs, how many minutes are kept, and where.

<figure data-shot="win-menu-record--capture-from-background-recording"><figcaption>Record › Capture from Background Recording.</figcaption></figure>

### {{Record > Capture from Background Recording > Capture Last 10 Seconds}}

Turns the last 10 seconds into clips, on the armed tracks, or on the selected tracks if none is armed. Each track takes its own inputs.

If the transport was running, the clips land where you played them, with the interface's delay taken off. If it was stopped, they land at the insert marker. Where a track already has a clip, the capture becomes a take.

### {{Record > Capture from Background Recording > Capture Last 30 Seconds}}

The last 30 seconds. This one has a key, for the moment you hear "were we rolling?".

### {{Record > Capture from Background Recording > Capture Last Minute}}

The last 60 seconds.

### {{Record > Capture from Background Recording > Capture Last 5 Minutes}}

The last 300 seconds.

### {{Record > Background Recording Settings...}}

<figure data-shot="ask-background-recording-settings"><figcaption>Background recording settings.</figcaption></figure>

| Field | What it is |
|---|---|
| Folder | Where the running recording is kept |
| Mirror folder | An optional second copy, best on another drive |
| Minutes to keep | 1 to 600. Older audio is let go. 30 by default |
| Format | 32-bit float or 24-bit |
| Also copy every new take to | An optional folder where every take you record is copied as soon as it is made |

> **Caution** Sixty-four inputs at 96 kHz in 32-bit float is about 88 GB an hour. Check the space on the drive before you raise the minutes.

## Recorders

### {{Record > Recorders...}}

Opens the list of recorders. Each records the inputs you choose to its own folder, in its own format, beside the session. Use them for a safety copy, or for an archive in DSD.

<figure class="wide" data-shot="win-recorders"><figcaption>The Recorders window.</figcaption></figure>

| On each row | What it is |
|---|---|
| On | Records when Record starts, or with Run Now, while ticked |
| Name | The recorder's name, used in its file names |
| Inputs | The interface's inputs, typed as 1-8, 11, 13-14 |
| Format | The file format. For DSD, a second list chooses DSD64, DSD128 or DSD256, made from PCM as it records, or taken from a converter that sends DoP |
| Files | A file per input, or one multichannel file |
| With Record | Ticked, it starts and stops with Record. Unticked, only Run Now starts it |
| Folder | Where its files go |
| x | Removes the recorder |

Under each row the window says whether it can record with the interface as it is now, or why not. At the bottom: add a recorder, **Run Now**, reveal the last pass, and import the last pass into the session where it was recorded. The list belongs to the Mac, not to a session.

### {{Record > Run Recorders Now}}

Starts the recorders that are on, without the transport. Choose it again to stop them.

## Notes and logs

### {{Record > Add Take Note...}}

<figure data-shot="ask-add-take-note"><figcaption>Add Take Note.</figcaption></figure>

Saves a line of text at the playhead, or at the insert marker when stopped. Notes are markers that begin with "Note:", so they show in the Marker List, in the Take Log and in the CSV. The transport does not stop.

### {{Record > Take Log}}

Opens the log: every take, with its track, its time and length, when it was recorded, and the notes. See [Recording](#recording).

## Safety

### {{Record > Lock Keyboard While Recording}}

Ticked, the keyboard does nothing during a take, so a knocked key cannot stop it or edit the session. The mouse still works: click Stop to finish.

### {{Record > RecordLock (no recording until it is off)}}

Ticked, Record does nothing, and neither do the recorders. For mixing a session whose tracks may still be armed. It belongs to the session.

### {{Record > Arm Selected Tracks}}

The same command as in the Track menu. See [Arm, solo, automation](#menu-track--arm-solo-automation).
