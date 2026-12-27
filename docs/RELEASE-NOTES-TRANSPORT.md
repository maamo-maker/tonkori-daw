# What's new: one rule for the transport

The second part of the editing feel. Where Play and Record start, what a click does to the cursor, what the loop changes and
what can end a take are now one set of rules, the same with the loop on or off. Self-test group 228 holds the engine to them;
the transport robot (`--robot transport`) tries them in the app as a hand would.

## Fixed

| Item | Before | Now | Tested by |
| --- | --- | --- | --- |
| A clip chosen, then Play, with the loop on | From the loop's start, or from where in the clip you clicked | From the clip's start, loop on or off | Group 228, robot |
| Recording with the loop on | Always from the loop's start: the cursor was thrown away | From the cursor. The first take runs to the loop's end, each later pass covers the loop | Group 228, robot |
| Takes recorded round the loop | Every lane could hold the first pass's sound | Each lane has its own pass, compared sample for sample | Group 228 |
| Loop and Punch both on | Record was refused by the engine while the app went on as if recording | It records only inside the range, pass after pass | Group 228 |
| A take punched in while playing | Its first block was lost, and it lay one block early | Whole, and in place | Group 228 |
| The Loop button with something selected | Moved the loop onto the selection, and could not turn Loop off | A switch: it moves nothing | Robot |
| A click, a marker key, Home, the counter, Loop or a drag of the loop while recording | Some ended the take | None moves the playhead or ends the take, and the status bar says why | Robot |
| Loop turned on with the playhead outside it | The playhead jumped into the loop | It plays on; the loop is obeyed once the playhead is in it | Group 228 |
| Count-in | The session played under the click | The click alone | Group 228 |
| A loop too short to record round | Nothing happened, without a word | The status bar says so | Group 228 |

## Built

| Item | What it does |
| --- | --- |
| The ruler | A click puts the cursor there (playing, it plays on from there). A drag across moves the timeline at any zoom, up and down zooms, Shift-drag selects time on every track, a double-click shows the whole selection or the whole session |
| The cursor goes to the start of what you choose | A clip clicked on its bar, a time selection. Play, Record, Paste and Split agree |
| Shift-click on a lane | The time selection reaches to there, from its far end or from the cursor |
| Play Selection (Opt Shift Space) | The selection once, from its start to its end |
| Loop On/Off (Shift L; Shift Cmd L and C in two of the sets) | The switch by itself. Loop Selection (Cmd L) is the command that moves the loop; pressed again, it is the switch |
| A click on the loop | Selects what is in it. The arrow keys then move the loop, by the nudge step or by its own length |
| Longer, Shorter, Double and Halve Loop | Cmd with the arrow keys (Opt Cmd ← and → in the set where Cmd ← and → zoom) |
| Up and Down | The track above or below, the cursor's time kept |
| Shift with the arrow keys | Selects time from the cursor, a grid line at a time, and tracks above and below |
| Stop when stopped | Back to the start of the session |

## Changed

| Item | Now |
| --- | --- |
| Loop on, Play with the cursor outside the loop | It started at the loop's start (Builds 36 and 45). It starts at the cursor: before the loop it plays into it, after the loop it plays straight on |
| A drag across the ruler | It selected time. It moves the timeline; with Shift it selects |
| Follow | An edit by hand while playing pauses it, as a scroll does. Its key is Opt Shift F, and Shift Cmd F still works |

## Deferred

| Item | Why |
| --- | --- |
| Tonkori's own choice of "start at the loop" as a setting | Nobody has asked for it; Set the cursor at the loop's start with a click on the loop |

## Licences

Engine patch 0038 (the engine is under the GPL v3 or its commercial licence). No new dependency.
