# LTC chase: right on a busy machine too

In one of the Mac's walk-throughs of 31 December the transport, chasing LTC, held 22.6 ms off the timecode. The simulated sound card there had been late, up to 34 ms, and it looked like the test's fault. It was partly Tonkori's.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| LTC chase on a card whose blocks come late | On a busy machine the audio thread wakes late, then runs the overdue blocks back to back. The chase stamped each block with the wall clock. The timecode, an average over half a second of late blocks, then read as behind the transport, which is read at the newest. So a transport that was right was moved, and heard to move. Both are now compared by the card's own count of samples, where a late block is no different from one on time | Self-test group 282, through the controller itself: before, up to 10 ms off with 34 ms late blocks, and up to 43 ms off and moved four times in blocks of 1024. Now within 2.3 ms, and not moved once |

On a card whose blocks come evenly nothing changes: 1.3 ms at the worst before, and 1.3 ms now.

## Built

| Item | What it does |
|---|---|
| The late card, on purpose | The File menu walk-through chases LTC a second time with the simulated card made up to 34 ms late, and must hold as closely as the first time |

## Deferred

- If the card itself loses 60 ms of sound, the transport stops, and starts again on the timecode. It did so before. It could be moved instead.
- MTC comes by MIDI, by the wall clock, and is chased as before.

No new dependency.

**Try it:** **Transport > Timecode Sync (MTC, LTC, MMC)...**, chase LTC, and choose the input the timecode comes in on. Start the timecode, then work the Mac hard (Separate Stems on another clip). Open the window again: beside the incoming timecode it says "locked" and how far off, which should stay within a few milliseconds, with no relocks.
