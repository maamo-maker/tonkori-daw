# The Transport menu

The Transport menu plays, loops and moves through the session, says how automation is written, and ties the transport to other machines.

<figure class="wide" data-shot="win-menu-transport"><figcaption>The Transport menu.</figcaption></figure>

<div data-ref="keyset"></div>

## Play and stop

### {{Transport > Play from Insert Marker / Stop}}

Plays from the insert marker: where you last clicked. Press it again to stop. The playhead goes back to the marker, so you can hear the same place again.

Where Play starts:

| There is | It plays |
|---|---|
| A time selection | From its start. With pre-roll or post-roll on, it stops at the end of the selection plus the post-roll |
| A clip you clicked on its bar | From the clip's start, because the click put the marker there |
| None of these | From the insert marker on |

Loop does not change where Play starts. It changes what happens after:

| Loop is on, and Play starts | It plays |
|---|---|
| Inside the loop | To the loop's end, then round |
| Before it | Into the loop, then round |
| After it | Straight on |

Pre-roll, when on, starts it earlier. Stopping a recording keeps the take and saves the session.

### {{Transport > Continue Play from Stop Point}}

Plays on from where you stopped, not from the marker. Pressed while playing, it stops and leaves the playhead where it is.

### {{Transport > Play Selection}}

Plays the time selection, or the selected clips, from the start to the end, and stops there.

### {{Transport > Stop}}

Stops. Press it again when stopped and the marker goes to the start of the session. Your selection and the loop stay as they are.

### {{Transport > Play from Session Start}}

Goes to the beginning and plays.

## Loop

The loop is the bar in the strip above the ruler. Drag its ends to size it, drag it to move it, or drag in an empty part of the strip to draw a new one. Double-click the strip to turn Loop on or off.

Click the loop to select what is in it. The loop is then outlined, and the arrow keys move it: [[←]] and [[→]] by one nudge step, [[↑]] and [[↓]] by its own length.

While you record, the loop stays as it is.

### {{Transport > Loop On/Off}}

A switch. It never moves the loop, whatever is selected.

### {{Transport > Loop Selection}}

Puts the loop on the time selection, or on the span of the selected clips, and turns Loop on. When the loop is there already, or nothing is selected, it turns Loop on or off.

### {{Transport > Select Loop Range}}

Makes the loop range a time selection on every track.

### {{Transport > Set Loop Start}}

Puts the start of the loop at the cursor. Works while playing, so you can mark a loop by ear.

### {{Transport > Set Loop End}}

Puts its end at the cursor, if that is after the start.

<figure data-shot="win-menu-transport--loop-length"><figcaption>Transport › Loop Length.</figcaption></figure>

### {{Transport > Loop Length > Longer Loop}}

Moves the loop's end to the next line of the grid.

### {{Transport > Loop Length > Shorter Loop}}

Moves it to the line before. The loop never gets shorter than one step of the grid.

### {{Transport > Loop Length > Double Loop}}

Twice as many beats, from the same start.

### {{Transport > Loop Length > Halve Loop}}

Half as many.

## Go To

These work while the session plays: the playhead jumps and playback goes on.

<figure data-shot="win-menu-transport--go-to"><figcaption>Transport › Go To.</figcaption></figure>

### {{Transport > Go To > Move Insert Marker to Beginning}}

Goes to the start of the session.

### {{Transport > Go To > Move Insert Marker to End}}

Goes to the end of the last clip.

### {{Transport > Go To > Move Insert Marker to Playhead}}

Brings the marker to where you are listening, so the next Play starts there.

### {{Transport > Go To > Previous Marker}}

Goes to the marker before the cursor.

### {{Transport > Go To > Next Marker}}

Goes to the next one.

### {{Transport > Go To > Tab to Previous Transient}}

Moves the marker to the previous attack in the selected audio clip, or in the clip under the cursor on the selected track. Before the first attack it goes to the clip's start.

### {{Transport > Go To > Tab to Next Transient}}

Moves it to the next attack, then to the clip's end. Use it to place a cut just before a drum hit.

## Shuttle

The shuttle plays at a fixed speed, forwards or backwards, with the sound following like tape. On the numeric keypad with Control held, the keys lie as they move: left backwards, right forwards. [[Space]] ends it.

<figure data-shot="win-menu-transport--shuttle"><figcaption>Transport › Shuttle.</figcaption></figure>

### {{Transport > Shuttle > Shuttle Back 4x}}

Four times backwards.

### {{Transport > Shuttle > Shuttle Back 1x}}

Normal speed backwards.

### {{Transport > Shuttle > Shuttle Back 1/4x}}

A quarter speed backwards.

### {{Transport > Shuttle > Shuttle Stop}}

Stops the shuttle.

### {{Transport > Shuttle > Shuttle Forward 1/4x}}

A quarter speed forwards. For finding a click.

### {{Transport > Shuttle > Shuttle Forward 1x}}

Normal speed.

### {{Transport > Shuttle > Shuttle Forward 4x}}

Four times forwards.

### {{Transport > Shuttle > Back and Play}}

Goes back two seconds and plays. For checking what you just did.

## Automation

How to draw and edit lanes is in [Automation](#automation).

### {{Transport > Automation Read}}

Ticked, the lanes play. Unticked, every control stays where you put it, and the lanes are kept.

### {{Transport > Automation Write (Touch)}}

Ticked, moving a fader, a knob or a plug-in control while the session plays writes it. It sets the mode to Touch; unticking it sets it to Read.

### {{Transport > Automation Moves with Clips}}

Ticked, moving or copying a clip takes the automation under it along. Unticked, automation stays where it is in time. The app remembers this.

### {{Transport > Envelopes on Clips}}

Ticked, a track whose lanes are folded shows its first lane over its clips.

<figure data-shot="win-menu-transport--automation-mode"><figcaption>Transport › Automation Mode.</figcaption></figure>

### {{Transport > Automation Mode > Automation Mode: Read}}

The lanes play and nothing is written.

### {{Transport > Automation Mode > Automation Mode: Touch}}

A control writes while you hold it and goes back to the lane when you let go. For correcting a moment.

### {{Transport > Automation Mode > Automation Mode: Latch}}

A control writes from its first touch and holds its last value to the end of the pass. For setting a new level from here on.

### {{Transport > Automation Mode > Automation Mode: Write}}

The whole pass is written. The lanes that are shown hold their starting value, and the controls you touch write their moves. For a first pass.

### {{Transport > Automation Mode > Automation Mode: Trim}}

Your move is an offset. The lane keeps its shape and goes up or down with you. For a finished ride that is 1 dB too low.

<figure data-shot="win-menu-transport--automation-snapshots"><figcaption>Transport › Automation Snapshots.</figcaption></figure>

### {{Transport > Automation Snapshots > Take Automation Snapshot...}}

<figure data-shot="ask-take-automation-snapshot"><figcaption>Take Automation Snapshot.</figcaption></figure>

Keeps every lane as it is now, under a name. The window says how many lanes have points.

### {{Transport > Automation Snapshots > Automation Versions (Recall)...}}

Opens a menu of the snapshots. The one you choose becomes the automation. Isolated lanes are left as they are, and the status bar says how many lanes were set.

### {{Transport > Automation Snapshots > Delete Automation Snapshot...}}

The same menu, for deleting one. One Undo brings it back.

## Sync

### {{Transport > Timecode Sync (MTC, LTC, MMC)...}}

Follows another machine, or drives one. The top of the window shows the session's rate and start, and, when timecode is coming in, its position, its rate, whether it is running, and how closely the transport is locked.

<figure data-shot="ask-timecode-sync-mtc-ltc-mmc"><figcaption>Timecode Sync.</figcaption></figure>

| Field | Choices | What it does |
|---|---|---|
| Chase | Off; MIDI timecode (MTC); Linear timecode (LTC) | What the transport follows |
| MIDI input (MTC and MMC) | Your MIDI inputs | Where MTC and MMC arrive |
| LTC input | The interface's inputs | Where LTC arrives, as sound |
| Offset | + or −, as timecode | Added to the incoming timecode. For a tape whose code does not match the session |
| Relock when it drifts more than | Half a frame; 1 frame; 2 frames; 5 frames; Only on a jump | How far the transport may drift before it jumps to catch up. Raise it if the source is unsteady |
| Send MTC to | Your MIDI outputs | Sends timecode as the session plays |
| Send MMC to | Your MIDI outputs | Sends play, stop, record and locate |
| MMC in | Obey; Ignore | Whether incoming MMC moves this transport |
| MMC device ID | 0 to 127 | 127 speaks to every device |

To send LTC, put the Generator on a track, choose LTC with the session's timecode, and send the track to an output.

### {{Transport > Ableton Link}}

Ticked, this session shares tempo, beat and start and stop with every Link app on the network. It is off when the app starts for the first time.

### {{Transport > MIDI Clock Out...}}

Sends MIDI beat clock to the outputs you tick: 24 pulses a quarter note, with Start, Stop, Continue and Song Position. It follows the tempo map, ramps included. **Offset (ms, early)** sends it earlier, for gear that plays late.

### {{Transport > MIDI Learn...}}

Opens the list of the session's mappings: each hardware control, what it moves, and how it is read.

<figure class="wide" data-shot="win-midi-learn"><figcaption>MIDI Learn.</figcaption></figure>

**Learn** starts learning. **Map To...** picks the target from a menu: each track's volume, pan, mute and solo, the master, and the transport's play, record, return to start and loop. Each mapping can be read as **Absolute** (a fader or a knob with ends) or **Relative** (an endless encoder), in the way your hardware sends it.

### {{Transport > MIDI Learn On / Off}}

Starts learning, with the window open. Touch a control in the app, then move one on the hardware, or the other way round.

### {{Transport > Control Surfaces...}}

Faders, knobs and buttons on the desk, over MIDI. See [Control surfaces](#rig).

| Control | What it does |
|---|---|
| Add Surface | A new line: its protocol (HUI, Mackie Control or its Extender), its MIDI input and its MIDI output |
| On | Untick it to leave a surface out without removing it |
| Remove | Takes the line away |
| Apply | Opens them. The line under the list says which ports each one opened |

## Buffers and engine

### {{Transport > Tracking Buffer (lowest latency)}}

Sets the interface to its small buffer: for playing and singing through the app. The status bar shows the size and the delay in milliseconds.

### {{Transport > Mixing Buffer (most plug-ins)}}

Sets it to its large buffer: the Mac has the most time for plug-ins. If you are recording and listening through the app, a message warns about the delay. When TotalMix FX carries the monitoring, it is safe.

If the device refuses a size, the message says so and the old size stays.

### {{Transport > Audio Engine On/Off}}

Lets go of the audio interface so that another app can use it, and takes it back.
