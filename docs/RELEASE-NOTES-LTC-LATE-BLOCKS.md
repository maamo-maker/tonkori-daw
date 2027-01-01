# LTC chase: right on a busy machine too

In one of the Mac's walk-throughs of 31 December the transport, chasing LTC, held 22.6 ms off the timecode. In another, on a card made late on purpose, it was moved 16 times in six seconds. The simulated sound card was late both times, and it looked like the test's fault. It was Tonkori's.

On a busy machine the audio thread wakes late, then runs the overdue blocks back to back. The chase went by the wall clock, which such blocks do not keep to.

## Fixed

| Item | What it was | How it is known |
|---|---|---|
| A transport that was right was moved | The timecode, an average over half a second of late blocks, read as behind the transport, which is read at the newest. Both are now read as of the end of the card's last block, by its own count of samples | Self-test group 282, through the controller itself, with blocks up to 34 ms late: before, up to 10 ms off, and up to 43 ms off and moved four times in blocks of 1024. Now 0.0 ms, and not moved once |
| A move landed off, and was made again | A jump takes effect with the card's next block. It was aimed at where the timecode was by the wall clock, so it landed off by as much as the thread was late. It is now aimed at where the next block begins | Group 282, the transport moved by hand on the late card, twelve times: before, up to 27 ms off after three moves. Now 0.0 ms off after one |
| The z that rises from Milnesium asleep | It was written as a word, and is nearly gone as its bubble comes and goes. The test that every word stands out caught it at 1.1:1 on this pull request's Mac run, and had passed by chance before. It is drawn as part of the picture now, and looks the same | Group 250 reads the sleeping window 24 times through a breath, in Paper and in Ink: 18 faint words before, none now |

On a card whose blocks come evenly it is closer too: 1.3 ms at the worst before, 0.0 ms now.

In the app itself, on the simulated card with the audio thread held up besides, 20 chases of 20 locked and were not moved again.

## Built

| Item | What it does |
|---|---|
| The late card, on purpose | The File menu walk-through chases LTC a second time with the simulated card made up to 34 ms late, and must hold as closely as the first time |
| A walk-through's step on its own | `--robot filemenu only=LTC` runs only the steps with that in their name. The LTC step's report says how late the card was, and how much sound the engine left out |

## Deferred

- If the card itself loses 60 ms of sound, the transport stops, and starts again on the timecode. It did so before. It could be moved instead.
- MTC comes by MIDI, by the wall clock, and is chased as before.

No new dependency.

**Try it:** **Transport > Timecode Sync (MTC, LTC, MMC)...**, chase LTC, and choose the input the timecode comes in on. Start the timecode, then work the Mac hard (Separate Stems on another clip). Open the window again: beside the incoming timecode it says "locked" and how far off, which should stay within a few milliseconds, with no relocks.
