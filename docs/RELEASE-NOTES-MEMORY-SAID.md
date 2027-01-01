# The check of four chunks at a time says how much memory is held

Main's run of 1 January (591) passed every check but one: in group 241, "Four chunks at a time with room for them, and one at a time without". It is not a fault in Separate Stems. The check read how much memory the test held, set a limit a little above it, and expected one chunk at a time. Jobs of earlier checks had freed a good deal by then, and the system took it back in its own time, in the middle of this one. So there really was room for four, and four ran.

It was mended once before, on 31 December, by waiting until the memory no longer fell. On a busy build Mac that was not enough.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| "Four chunks at a time with room for them, and one at a time without" (group 241) | It measured what was held, and that fell during the job | How much is held is now said, as how much the Mac has always was. The job asks the same question as before and gets a fixed answer |

## Built

`memory::held()`, beside `memory::total()`: what the app holds now. In the app it is the same number as before, from the same place.

## Deferred

Nothing. No new dependency.
