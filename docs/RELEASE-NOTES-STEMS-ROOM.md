# Separate Stems: two chunks no longer begin where there is room for one

Main's run 591 of 1 January failed one check of the stems: with room for one chunk at a time, four ran. The check measured what the app really held, and that fell in the middle of the job by what an earlier one had freed. With the figures given instead of measured, it still failed here, now and then: two ran. That one was Tonkori's.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| More chunks at once than the memory has room for | Before a chunk begins beside others, Tonkori looks at what it holds. A chunk that has only just begun holds nothing yet, so two that asked in the same moment both found the room there was for one. Each that runs is now reckoned at what it will take. The guard that stops a job before the Mac runs short was there all along, and is unchanged | Self-test group 241, with the memory given: before, two at a time where one fits; now one, and four where four fit |
| The check itself | It hung on when the system takes back freed memory | What the app holds is given to it, as what the Mac has already was |

## Built

Nothing else.

## Deferred

Nothing. No new dependency.

On a Mac with little room left a long separation may run fewer chunks at once than before, and take longer. With room, nothing changes.
