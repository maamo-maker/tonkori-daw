# What's new: the robots on main

Branch 1, item 5: the robot and self-test failures that came and went on main's Mac runs (robot reports of runs 167,
175, 179, 192 and 193). Each fix has its test first; the two robot fixes from lane D's #16 come with their commits.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| Separate Stems made a MIDI track of false hits from a near-empty Drums stem (runs 167 and 193): a stem 27 dB under the clip, all bleed, passed the old rule (30 dB under the clip) | **Fixed**: a stem gets MIDI only within 20 dB of the strongest stem (and still within 30 dB of the clip). A quiet part you can hear, 14 dB under the strongest, still gets its MIDI | Group 200, written first: bleed 27 and 29.5 dB under the clip get none; the strongest stem, a quiet audible part get MIDI; 40 dB under and an empty stem get none |
| Window configurations stored by one robot reached the next (the menus robot runs before the MIDI robot with the same settings): the MIDI robot found slot 9 full, and a recalled configuration left the MIDI Clock Out window open, which caused its two failures in every run | **Fixed**: every robot sets aside the window configurations it finds, starts with none, and puts them back when it ends, so a robot never changes the owner's own | Robot step, first in the menus and MIDI robots: "Window configurations: none left by an earlier robot (all nine slots empty)" |
| The MIDI Clock Out steps toggled the window, so an already open window was closed by the step meant to open it | **Fixed** (lane D, #16, commit d5f020f): the steps open it if it is closed and close it if it is open | MIDI robot |
| Chase LTC failed some runs (-31.1 ms in run 175): it read a fixed window, 3.0 to 4.8 s, though a busy machine can need more than one correction | **Fixed** (lane D, #16, commit c1ccfc2): judged on the first settled stretch within 15 s | File-menu robot |
| Group 79's timing comparison failed by chance (run 179, "Cartesian 1.1 times less"): one timing each, so a pause of the machine in one decided it | **Fixed on main** by lane B's #31 (each path's fastest of seven, interleaved). This pull request's own version of the same fix (quickest of nine) is withdrawn in the merge with main | Group 79 (main's) |
| On the build Mac, 71 menus-robot steps failed in every run on main and on every pull request since the desk (Build 67): every master-strip insert step ("no + button showing"), the desk's sizes, its bus band's fold, its colour pictures in the eight schemes, and the mixer's insert slot. The build Mac's screen is short: the mixer's window, asked for 1400 x 1040, is cut to the screen, and the desk then folds bands for room (the outputs to a row of meters, so the master strip has no + button), as it should for a person at that screen. On Linux the robot's screen holds the whole window, so it passed there | **Fixed**: the robot lays the desk out at its full size whatever the window (Mixer::setDeskLayoutAtLeast, a seam for the robot: the desk is drawn past the window's edge, and clicked as usual), and logs "the screen gave the mixer window ...". It does so where the mixer is shown, after the text-size steps remake it, and before each scheme's picture. The MIDI robot's stability steps start with no desk band folded by the robot before them | Robot steps, written first: "Mixer: the desk laid out at its full size (1400 x 1040 points), whatever the screen" and the same check in the desk's first step and in "Stability: show the mixer". On Linux, with the window cut to 1400 x 640 as the Mac cuts it, they failed with all the steps the Mac fails; after the fix, the menus robot passes through the desk and the insert slot. On a 1024 x 768 screen, the menus robot then passes every step, and the MIDI robot after it (same settings) every step but the two Separate Stems steps, which need the models only the Mac has |
| Group 79's memory check failed by chance on a slower machine: the first 10 s of the soak touch the pages the scene plays from (43.7 then 46.4 MB, then flat), counted as 2.89 MB of growth | **Fixed**: growth is judged from the reading after the first 10 s; a start over 16 MB still counts as growth | Group 79, written first: that start passes; a steady leak, a late leak and a large start fail |

## Built

| Item | Status | Tested by |
|---|---|---|
| The chaos robot kept from hiding real results when the build machine's GPU driver stops it (runs 153 and 193: exit 134 inside the virtual GPU's driver) | **Built**: when the chaos run stops and its crash report names the build machine's virtual GPU, the report says so, keeps that run's log as robot-chaos-gpu, and runs the chaos robot once more with another seed; the second run's result is the one reported | The workflow file loads; its robot step passes a shell syntax check |

## Deferred

| Item | Why |
|---|---|
| The two Separate Stems steps of the MIDI robot on Linux | They need the stem models, which only the Mac run has; they pass there |
| Group 79's deeper soak performance work | That is lane B's #31; this change only keeps group 79's checks from failing by chance |

## Licences

No new dependency and no engine patch. The project's licensing and non-commercial status are unchanged.
