# What's new: two faults from 27 December

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Transform in the MIDI editor's panel ended the app | Pressing Transform or Generate switched the page before it off. That ran the old page's own action too, which built the panel again while the press was still being handled | Self-test 232, robot `midi` |
| Every other row of buttons | The same fault could have shown in any panel that builds itself again. The framework now copes with it everywhere | Self-test 232 |
| The interface stood still for 10 to 16 seconds when the session's disk had gone to sleep | Drawing a waveform in its frequency colours asked the disk about its file at every draw. It is asked away from the interface now, once every few seconds, and the drawing never waits | Self-test 232 |

Saving and playing still need the disk: with a disk asleep, those wait for it to wake.

## Licences

A small change to the framework (`patches/juce/0002`). No new dependency.
