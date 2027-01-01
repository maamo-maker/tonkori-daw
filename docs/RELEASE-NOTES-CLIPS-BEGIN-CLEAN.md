# A clip that begins in the middle of a sound begins exactly

Two checks of main's Mac run of 1 January failed by a hair: a recording in a launcher slot, heard again, was off by -69.6 dB for seven samples, and -70 was the limit. It had passed by chance before. The limit was not the fault.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| The first 2 ms of a clip that begins in the middle of a sound | A clip read with the high-quality resampler (sinc) begins with a filter that looks at some 145 samples before the one it makes. Started in the middle of a sound, where a slot's clip goes over to its whole recording, or playback starts inside a clip, it had none, and was off by up to a 1500th of the level there. It is now begun that much earlier, and what it makes until then is thrown away (engine patch 0050) | Self-test group 248, its limit now -100 dB instead of -70: before, off by -72 to -88 dB, different each time; now -133 dB or less, the same each time |

## Built

Nothing else.

## Deferred

A clip that begins within the first 145 samples of its file is read as before: there is not enough before it.

No new dependency (the engine stays under its GPLv3 licence).
