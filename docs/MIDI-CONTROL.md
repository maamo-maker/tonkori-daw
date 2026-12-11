# MIDI learn and MIDI clock out

Lane D's part of Build 52. Self-test group 103; robot steps in `src/testing/RobotMidiControl.inc`.

## MIDI learn

**To map a control**

1. Choose Transport > MIDI Learn On / Off. The MIDI Learn window opens, learning.
2. In Tonkori, touch what the control should move:
   - a fader, a pan or a send in the mixer;
   - a knob in a plug-in's window;
   - a track's mute or solo button.
3. Move the control on your MIDI device.

You can also do it the other way round: move the control first, then touch the target. Map To... in the window
picks a target from a menu instead: each track's volume, pan, mute and solo, the master, or the transport (Play /
Stop, Record, Return to Start, Loop On / Off). Choose MIDI Learn On / Off again to stop learning. Learning moves
nothing.

**What it learns**

| Control | How it is read |
|---|---|
| 7-bit CC | 0 to 127 |
| 14-bit CC | CC 0 to 31 with its LSB, CC 32 to 63 (16384 steps) |
| NRPN | CC 99 and 98 select it, CC 6 and 38 carry its value, CC 96 and 97 step it. RPNs are left alone. |
| Pitch bend | 14-bit |
| Notes | A pad or key: a press and a release |

- **Mode.** It sets the mode from the first few moves:
  - **Absolute,** for knobs and faders.
  - **Relative,** for endless encoders, in their three common forms: 1 up and 127 down; 1 up and 65 down; 65 up and 63 down. A step is 1/128 of the range.
  - **Toggle,** for buttons and pads.
  - **Momentary,** on while held, if you choose it.
- **Pick-up.** An absolute control doesn't make its parameter jump. The parameter follows once the control passes
  its value, and again after the mouse or automation has moved it. Click Pick-up in the window to switch it off.
- **Range.** Click Range in the window to set the part of the target's range the control covers, and to invert it.

**How mapped controls behave**

- **Taken from the tracks.** A mapped control's messages reach no track and no recording: a knob mapped to a fader
  isn't also recorded into a MIDI clip.
- **Unmapped messages.** Unmapped controls and notes go on as before.
- **Automation.** A control moving a parameter is a touch, as a drag is. Automation in touch, latch or write
  records it.
- **Undo.** Each move is one step of Edit > Undo.

**Where the mappings are kept**

The mappings belong to the session and are saved with it. A mapping whose target is deleted (a plug-in, a track)
is kept and shown as missing; its control does nothing.

## MIDI clock out

Choose Transport > MIDI Clock Out..., then tick each MIDI output that should receive clock.

**What is sent**

- 24 clocks per quarter note, each at its own time on the session's tempo map, tempo changes and ramps included.
  A 6/8 bar carries 72.
- **On play:** Song Position, then Start from the top or Continue from anywhere else. The first clock falls on
  the sixteenth note Song Position names.
- **On a loop or a locate while playing:** Stop, Song Position, Continue. Song Position is only sent while stopped.
- **On stop:** Stop.

**Settings**

- **Offset.** It sends the clock early, for gear that plays late. Up to 200 ms early, or 50 ms late.
- **Where they are kept.** The outputs and the offset belong to the Mac, not to a session.

## Engine patch 0018

Patch 0018 (`patches/0018-tonkori-midi-learn-filter-and-clock-source.patch`) adds two hooks to the engine:

- **A MIDI input filter.** Every physical and virtual MIDI input asks it first. A message it takes goes no
  further.
- **A clock source.** It works like patch 0007's timecode source. Its messages carry the edit time each is due
  at, so the engine's MIDI dispatcher (a 1 ms timer) sends each clock at its own time.

The engine's own clock generator gave a block's clocks one time, the start of the block. Its timing was off by up
to one block: 10.7 ms at 512 samples.
