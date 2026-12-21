# What's new: the robots on main

Branch 1, item 5: the robot and self-test failures that came and went on main's Mac runs (robot reports of runs 167,
175, 179, 192 and 193). Each fix has its test first.

Since this pull request opened, main fixed several of the same failures in its own way (Build 70, through #74 and #75),
so main's fixes stand and this pull request no longer carries its own versions of them: the desk on the build Mac's short
screen (main gives the desk the room its steps were written for), Separate Stems' near-empty stem (main skips a stem 30 dB
under the clip, and a silent clip's stems), and the MIDI Clock Out steps opening the window only when it is closed. The
Chase LTC change from lane D's #16 is left to #16: main has its own rework of that step (Build 70), and the two need one
answer there. What this pull request still adds is below.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| Window configurations stored by one robot reached the next (the menus robot runs before the MIDI robot with the same settings): the MIDI robot found slots full, and a recalled configuration closed its Clip List (main's run on 70aeec0: "Store 3 … an empty slot closed the Clip List") and, before Build 70, left the MIDI Clock Out window open | **Fixed**: every robot sets the stored configurations aside when it starts and puts them back when it ends, so it starts with none and a person's own configurations come back after a robot run | The menus and MIDI robots' first step, "Window configurations: none left by an earlier robot", written first |
| Group 79's memory check failed by chance on a slower machine: the first 10 s of the soak touch the pages the scene plays from (43.7 then 46.4 MB, then flat), counted as 2.89 MB of growth | **Fixed**: growth is judged from the reading after the first 10 s; a start over 16 MB still counts as growth | Group 79: six judgements written first (the start touching its pages is not growth; a steady leak, a late leak and a big start are; a short soak is judged start to end; one reading fails) |

## Built

| Item | Status | Tested by |
|---|---|---|
| The chaos robot kept from hiding real results when the build machine's GPU driver stops it (runs 153 and 193: exit 134 inside the virtual GPU's driver) | **Built**, now in main's robots job: when the chaos run stops and the newest crash report names the build machine's virtual GPU, the report says so, keeps that run's log, and the chaos robot runs again with another seed; both are in robot.txt | The robots job's report |

## Deferred

| Item | Why |
|---|---|
| Chase LTC failing some runs | Lane D's #16, against main's Build 70 rework of the same step |

## Licences

No new dependency and no engine patch. The project's licensing and non-commercial status are unchanged.
