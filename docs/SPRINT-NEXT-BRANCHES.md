# The next branches (after the first round of the sprint)

Each lane has opened a pull request for every part on its list in `docs/SPRINT-TO-62.md`. This round hands the main
line's remaining immersive phases to the lanes, so all four chats keep building while the main line merges, tests
and releases. The rules in `docs/SPRINT-TO-62.md` hold unchanged: tests first, new files only, one include line
each, pull request descriptions as release notes, no vendor licences.

Start every branch from the latest `origin/build-53`. It holds Build 52, `immersive-base`, phases 2 and 3, and
`src/immersive/ImmersivePlugins.h`: the Object plug-in (X, Y, Z and Size are automatable parameters), the Bed
plug-in and the speaker bus. It also holds `src/immersive/Monitor.h`: the basic monitor (trim, delay, mute and solo
per speaker).

| Branch | Chat | Part | Groups | Pull request into |
|---|---|---|---|---|
| `lane-foldown` | Lane B | Immersive phase 6: fold-down (ITU-R BS.775 tables for 5.1 to 2.0, documented and editable tables down the 7.1.4 → 5.1 → 2.0 chain), bass management (adjustable crossover, 4th-order Linkwitz-Riley, the low band to the sub), speaker solo, and the monitor's speaker-set selection. Extend `src/immersive/Monitor.h` (it is yours from now on) | 75 | `build-54` |
| `lane-soak` | Lane B, after `lane-foldown` | The immersive soak: 64 moving objects at a 64-sample buffer for 30 minutes, no dropout and no growth in memory, run as group 79 (the length set by `TONKORI_SOAK_MINUTES`, 1 in CI, 30 on demand). Then measure the CPU use of 128 objects to 7.1.4 and to binaural; if the soak fails, the object limit is lowered and the interface shows "objects used of limit" | 79 | `build-53` |
| `lane-panner` | Lane C | Immersive phase 4: the 3D panner window (top, side and front views; X, Y and Z handles; size; snap to speakers; orbit and spin helpers), opened from an object track. Read, touch, latch, write and trim on the position lanes; every panner edit undoable; an automated orbit at the expected position at five checked blocks within 1e-4. New files `src/ui/ImmersivePanner.h` and `src/MainImmersivePanner.inc` | 73 | `build-54` |
| `lane-stability` | Lane D | Find and fix: the soak crash Build 52's notes record (Beat Detective's Conform, while playing, seed 52), by running the sanitizer workflow on the `checks` branch against `build-53`; the mixer's fader drag that is not undoable; MTC quarter frames sent at their block's start. Each fix with its regression test | 104 to 106 stay lane D's; use 113 and 114 | `build-53` |
| Main line | this chat | The immersive interface for Build 53: Track > Tonkori Immersive (Make Object, Make Bed in a layout, Speaker Bus), Track > Tonkori Immersive > Tonkori Immersive Monitor (the output layout and its speakers' trim, delay and mute: the layout editor), the speaker bus to device channels. Then merge and release 52, 53, 54 and 55, and write `docs/DESIGN-collaboration.md` for 62 | 70, 72 | `build-53` |

The order of release stays 52, 53, 54, 55, then the whole builds 56, 57, 59, 60 and 61 in the order they pass.
