# Build 81: what the thread sanitizer found in Build 80

Build 80's sanitizer run (checks-macos, run 8) let the thread sanitizer finish on macOS 15 at its fifth try: 77
reports, 12 distinct data races. Two are Tonkori's and are fixed here. The rest are scalar reads inside Tracktion
Engine and JUCE, reported below and left alone. The menus robot's "exit 134" in that run is the sanitizer's own exit
after it reported races, following a clean quit, not a crash.

## Branch tap-handover-waits: a meter is never freed while the audio thread is inside it

| Item | Status | Proof |
| --- | --- | --- |
| Closing the mixer (or the pro meters) freed each strip's meter while the audio thread could still be inside it, reading levels from the fader's tap: a use-after-free. The meters cleared their taps and then slept 30 ms or 50 ms, hoping the audio thread had left. | Fixed | Engine patch 0034: a tap is handed to the audio thread through a slot that counts who is inside it; clearing a tap waits until no audio thread is. It covers level meters and the faders' before and after taps. The sleeps are gone. Group 226 holds the audio thread inside a tap and clears it: on Build 80's engine clearing returned while it was still inside ("it would be freed under it"); now it waits. |
| Progress windows (export, freeze, render, conversions, stem separation, video, time and pitch) took their progress from the job's own thread, writing a value the window's bar reads on the message thread: 56 of the 77 reports. | Fixed | Every job now derives from one progress window whose progress goes through an atomic and reaches the window on the message thread. Group 227: a worker reports 101 values; the window receives them only on the message thread (none from the worker), ending at 1.00. The pre-push check refuses a job built on JUCE's window directly. |

## Reported, not changed

The other nine distinct reports come down to six places inside Tracktion Engine or JUCE that read or write a single number: the fader's smoothing target, the loop range
read by a plug-in's play head, a plug-in's sample rate during its first preparation, the metronome switch, Ableton
Link's speed figures, and a JUCE message helper while the app quits. Each is a whole value written in one go; none
can free or corrupt anything. They stay on the list for the next engine update.

## Sources and licences

- No new dependency. One engine patch added, 0034 (a tap is cleared only when no audio thread is inside it), to
  Tracktion Engine (GPLv3); JUCE as before.
