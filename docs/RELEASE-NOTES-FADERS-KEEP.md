# A fader keeps what you set

The owner, 14 Dec 2026, 21:36: "fader settings don't save. This is an ongoing issue. Please fix this first."

## Why it happened

Automation writing was on in every session nobody had set it in.

- The engine's own setting for writing starts on.
- Tonkori's session mode started as Touch, and each track records as Touch (engine patch 0016).

So a fader moved while the session played was recorded as Touch automation. When it was let go, it glided back to where it had been. After one pass like that, the track's volume lane set the level at every playback and every reopening, not the fader.

## Fixed

- **A session plays its automation back and writes none until you choose otherwise.** This is the Read mode, and it applies to new sessions.
- **A session saved by an earlier build opens in Read too**, unless a mode was chosen in it (with Transport > Automation Write (Touch), or the Mode menu). A chosen mode is kept.
- **A fader moved while playing now stays where you put it.** It is saved, and it opens again where it was.
- To record a fader's moves, choose Automation Write (Touch) or a mode, as before. Recording works exactly as it did.

## Built

- **A note when a move won't last.** You might move a fader or pan with the session stopped, on a track whose lane holds automation points. The lane takes the fader back when the session plays. The status bar now says so, names the track, and says how to keep a fixed level: right-click the track > Automation > Clear This Track's Automation, or turn Automation On (this track) off. Shown for the mixer's faders and pans, and for the track header's volume.

## Deferred

- **Lanes already written by accident.** Sessions saved before this fix can still hold volume lanes recorded by the old default. Those lanes can't be told apart from lanes written on purpose, so nothing is removed automatically. The note above shows which tracks have such lanes, and how to clear them.

## Tests

Self-test group 166 was written first. It also runs in a Linux harness, against main's behaviour and against this fix:

1. A new session is in Read: it plays automation back and writes none.
2. A session saved before this build, with no mode chosen, opens in Read.
3. A session whose mode was chosen (Touch) keeps it.
4. While playing, a fader drag is not recorded. When it is let go and the session stops, the fader stays at −14 dB with no automation point. Saved and opened again, it is still at −14 dB.
5. With Automation Write chosen, a fader moved while playing is recorded, as before.
6. A fader that follows a lane of 2 points: the note names the track and how to keep a fixed level.

## Try it

1. Open a session and play it.
2. Move a track's fader and let go. It stays where you put it.
3. Save, close the session and open it again. The fader is where you left it.
4. On a track that already had volume automation: stop, move its fader, and read the status bar. To keep a fixed level, right-click the track > Automation > Clear This Track's Automation.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
