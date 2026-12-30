# What's new: the clip launcher records, follows on and answers to pads

## Built

| Item | What it is | Tested by |
| --- | --- | --- |
| Recording into a slot | Arm a track and click one of its empty slots. It records from the next bar until you click again, or for 1, 2, 4 or 8 bars, and goes round from the very sample it ended on. Audio and MIDI | Self-test 248 |
| Follow actions | Right-click a slot > Follow Action. After so many times round, or beats, the clip goes on: the next one, the first, any other, stop, back to the arrangement. Two choices can share the turn, each with its chance | Self-test 248, robot `filemenu` |
| Launching from pads | Pads, in the launcher's window. Three presses teach it the grid of any device, eight by eight or four by four. Scene buttons and Stop All can be learnt too. Lit pads show what is stopped, waiting, playing and recording | Self-test 248, robot `filemenu` |
| Envelopes on launched clips | A clip in a slot has its envelopes. They run from the clip's own start and round its own loop, and on another track they move the same control there | Self-test 248 |
| A grid larger than the window | The wheel moves it, with Shift for sideways | Not tested by a robot |

## Deferred

| Item | Why |
| --- | --- |
| Playing more into a clip that is going round | Recording is into empty slots for now |
| Follow actions on whole scenes | Each clip has its own |
| An envelope drawn in the launcher itself | It is drawn on the clip in the arrangement, and the slot has it |

## Not yet tried

- No real pads have been connected. The grids were tested as four common layouts of note numbers, and the lights as the messages sent.

## Licences

No new dependency. Recording into a slot uses engine patch 0047.
