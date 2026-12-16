# What's new: Claude's reach (Phase 2)

Branch 1, item 9. The plan is `docs/PLAN-CLAUDE-IN-DAW.md` (pull request #59). The owner chose Phase 2 first and Claude
Opus 5.5 as the default (14 Dec). Phase 1 (streaming, waiting when busy, the US$5 daily cap), Phase 3 (conversations
kept with the session) and Phase 4 (voice beside typing) come next, in that order.

All of it works in Window > Assistant. Advise is given the tools that read; Act is given all of them, with a plan
first, one Undo step for each change, and removals always asked.

## Built

| Item | Status | Tested by |
|---|---|---|
| `track_detail` | **Built**: one track whole: fader, pan, mute, solo, frozen, its output and folder, its inserts (with the preset last loaded on Tonkori's own, and whether it was changed since), its sends, its clips (the first 100) and which parameters are automated | Group 210, written first: the track, its Compressor in slot 1, its send to Plate at -10 dB, its clip; a track that isn't there is answered in words |
| `routing` and `set_output` | **Built**: every track's output (Master, a bus, a hardware output), its folder and its sends, and where an output can go. `set_output` moves a track's output, one Undo step | Group 210: Synth to Plate and back by one Undo; an output that isn't there is answered with those that are |
| `find_presets` and `apply_preset` | **Built**: the factory presets are searched by words (name, category, description, basis, tags), by processor and by category; with nothing asked, the categories and processors are listed. `apply_preset` sets every setting of a preset (the rest to their defaults) as one Undo step, and the preset's name shows in the plug-in's window as if it had been chosen there | Group 210: a Compressor preset that differs from a new Compressor in 6 settings is applied whole (0 differ after); one Undo puts the defaults back; a name that isn't there is answered with the processor's presets |
| `automation`, `draw_automation` and `clear_automation` | **Built**: a curve read as points, the values as the parameter shows them (-6.0 dB, 2.50 kHz). Drawn as points (those between the first and last are replaced) or as a straight ramp (the curve outside it is kept), on the fader, the pan or any insert's parameter, one Undo step. `clear_automation` removes a curve or the part between two times; it is always asked first | Group 210: two points and a ramp on the fader, read back; one Undo takes the ramp alone; an insert's Threshold drawn; the track's automated parameters listed; a curve cleared and brought back by one Undo |
| `set_fade` | **Built**: an audio clip's fade in or out, its length and its shape (linear, equal_power, s_curve, exponential, db_linear), one Undo step | Group 210: a 500 ms S-curve fade in, and back by one Undo; a shape that isn't there is answered with those that are |
| `set_tempo` and `move_marker` | **Built**: the tempo (20 to 300 BPM; where a session changes tempo, the one in effect at a time). A marker moved or renamed, found by name or number | Group 210: 96 BPM and back by one Undo; a marker moved to 7.5 s and renamed, and back by one Undo; out-of-range tempo and a missing marker answered in words |
| `freeze_track` | **Built**: a track frozen or unfrozen. A freeze is a render, so Undo does not undo it; the tool says to unfreeze instead | Group 210: Synth frozen and unfrozen |
| `measure_track` | **Built**: one track rendered alone (its clips through its own inserts, fader and pan; without the other tracks and without the master's inserts), over the loop or the session, and measured as `measure_mix` measures the mix. Numbers only leave the Mac | Group 210: a -12 dBFS track measured alone stays under -9 dBTP while a -1 dBFS track beside it measures above -6 dBTP |
| A short `session_overview` on big sessions | **Built**: above 32 tracks, each track is listed by name and level only, with a note that points to `track_detail` and `routing`. At 128 tracks the whole view had reached the 20,000-character cut | Group 210: 128 tracks fit (the figure is in the check's line); a two-track session keeps the whole view |
| Claude Opus 5.5 by default | **Built**: first in Settings > AI's list and the default. A Sonnet 5.5 kept from before (it was the default, and every save wrote it) moves to Opus 5.5 once; a model chosen in Settings since stays | Group 210: a new settings file, an old default, a model chosen; group 47's request carries Opus 5.5 |

## Deferred

| Item | Why |
|---|---|
| Measuring a bus alone | What reaches a bus comes from other tracks' sends, whose own paths also reach the master, so a render of those tracks would measure both. The tool says so and offers measure_track on each source, or measure_mix |
| Phase 1, Phase 3, Phase 4 | Next, in the owner's order: the cap and streaming, then conversations kept with the session, then voice |

## Licences

No new dependency and no engine patch.
