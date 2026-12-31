# A recording is whole however busy the Mac is: now tested

The audio engine Tonkori is built on leaves out whole blocks of sound while its load reads over 98 %, and takes no input in them. A recording made then comes out short.

## Fixed

Already, on 27 December: Tonkori lifts that limit for playing and recording alike (it is in every app since pull request #109). What was missing was a test that records. Nothing in the app changes here.

## Built

| Item | What it does |
|---|---|
| Self-test group 283 | Records a sound card's input through an engine set up as the app's, with the audio thread held up for 40 ms, 22 times in six seconds, and looks for every sample that came in. Tonkori's way: 288,000 samples, none missing. The engine's own way, for comparison: 22 gaps, 5,632 samples (117 ms) missing |

## Deferred

Nothing. Sound the interface itself drops, when a Mac is too busy for it, never reaches Tonkori: the status bar counts those as xruns.

No new dependency.
