# The check of four chunks at a time says how much memory is held

Main's run of 1 January (591) passed every check but one: in group 241, "Four chunks at a time with room for them, and one at a time without". It is not a fault in Separate Stems.

The check set a limit half a gigabyte above what was held, and expected one chunk at a time. But it measured what was held, and by then that is the self-test's own memory, which is not the same from run to run. Above 1.8 GB another rule of the guard's comes in: a large session may take a quarter of the Mac's memory more than it holds. That is room for four, and four ran, rightly. Repairs on 31 December had looked for the cause in memory that is given back late. That was not it.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| "Four chunks at a time with room for them, and one at a time without" (group 241) | It went by what the self-test happened to hold | How much is held is now said, as how much the Mac has always was: 600 MB, a session of usual size. The bench showed the fault again with 2 GB said, and not with 600 MB |

## Built

- A check of its own for the large session: with 2 GB held, four chunks go on at once.
- `memory::held()`, beside `memory::total()`: what the app holds now. In the app it is the same number as before, from the same place.

## Deferred

Nothing. No new dependency.
