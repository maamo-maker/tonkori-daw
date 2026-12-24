# Build 80: the work open after Build 79

The owner, 22 Dec: "fix it all", then "split the tasks into different branches and execute it". Each branch below is
its own pull request into main, and adds its section here. Every fix has its regression test, written first.

His answers the same evening: undo keeps 200 steps; Build 62's shared sessions live in a private GitHub repository;
the code is closed source. The click when switching tools still needs which tool, by key or toolbar, and what was
playing.

## Branch build80-fixes: undo depth, the Orbit's undo, trim coverage

| Item | Status | Proof |
| --- | --- | --- |
| Undo keeps 200 steps (the engine's default was 30). Past a budget of 1,000 units a step the oldest steps go, down to 200; small edits never reach it, large ones (an Orbit writes 1,086 changes) did, at 30. Every session gets it where it opens (new, opened, recovered). | **Fixed** | Group 223: of 250 large steps, 200 undo, the oldest kept whole (30 before the fix). File menu robot: the live session keeps 200 |
| Undo after Orbit sometimes undid a step with no name and left the orbit (build Mac: Build 70, PR #80's run 340). The orbit writes in its own named step; the engine starts a new unnamed step 350 ms after any undoable change, so a change landing later than that is what Undo takes. Nothing undoable follows the write here. | **Deferred**: cause not found. The robot step now names it when it fails: the newest steps, the transport, the automation recorder and mode, and every change that moved the undo history in the wait | MIDI robot, Orbit step |
| Trim flash on plain clips. A plain clip trimmed with the Trim tool stayed fully drawn on the build Mac (runs 337, 338, 340). The robot now trims seven ways, both edges: Trim tool at two zooms, Smart tool at an edge, Shuffle, Grid, a clip with fades, while playing. A drag that did not shorten the clip fails, so a clip that stayed drawn because nothing moved proves nothing. | **Not reproduced**: all 14 drags 100 % drawn here, each 0.51 to 0.83 s off. Which kind of clip still flashes would find it | File menu robot, Trim step |

Checked here (Linux): group 223 passes (it failed before the fix: 30 of 250); File menu robot 96 of 97 (the MP3
export fails only on this machine, whose FFmpeg was built without the MP3 encoder); MIDI robot 240 of 242 (Separate
Stems: no stem models on this machine). The build Mac checks the rest.

## Branch exports-long-session: exports repeat however long the session has played

| Item | Status | Proof |
| --- | --- | --- |
| Exports getting worse the longer a session is open (Build 79 notes, item 12). Before every export the engine flushes each plug-in (a reset, then silence until it is quiet), and prepares one again only if the rate or block changed. Tonkori's processors ignored the reset, so what silence does not clear (envelopes, LFO phases, filter, noise and random states) went from the session's playback into the export. 27 of 58 processors carried it, from the first sample, up to -0.8 dBFS (Propylaea), -0.9 (Delay), -1.0 (Exciter, Triple Point). Every processor now answers the reset: its running state cleared, nothing allocated. | **Fixed** | Group 224: all 58, after 3 s of other audio and the reset, play as fresh ones, bit for bit; a range exported, another, then the first again: the same file (with the fix taken out it parted at sample 0) |
| The reset is quick. The engine also resets an effect as it is switched in or out, holding the lock the audio thread waits on; preparing again would have taken up to 121 ms (Binaural). | **Built** | Group 224: the slowest 1.38 ms here (Earthshine, Noctiluca, clearing their long rings), under 2 ms |
| Quintile: a fresh one tuned its sympathetic strings with the defaults, not its own serial's tolerances, and kept them until the tuning, key or serial changed. | **Fixed** | Group 224 |
| The miniatures each draw a serial of their own when made (kept with the session, as a hardware unit's), so two fresh ones differ by design. With one serial, every processor plays the same twice, bit for bit. | **Checked** | Group 224 |
| On the build Mac the reset check still parted, by a hair: Spot Aligner from sample 7,425 (-162.6 dBFS), Parhelion from sample 0 (-150.5 dBFS), and the export check at sample 77,805. Five delay lines cleared their samples but kept their write position, so a reset one read between samples at a different fraction from a fresh one, and Apple silicon rounds that differently (its compiler fuses multiply and add; this machine's did not, so it passed here). Every delay line's clear now puts its position back too; Spot Aligner's and Delay's glides start on their targets again, and Parhelion's reset restores all that preparing sets (its strings retuned at once, filters, duck and listening as new) | **Fixed** | Group 224 with the effects compiled to fuse multiply and add, as the Mac does: Parhelion failed before, all 58 pass after |

Checked here (Linux): the whole engine self-test, 2,586 checks pass. Two fail, neither from this branch: the MP3 export
(this machine's FFmpeg was built without the MP3 encoder) and group 199's overshoot check on Springtide's tension,
which depends on the serial each fresh Springtide draws (here: pass, fail at +3.9 dB, pass, in three runs of the
group; every build-Mac run so far passed). See the branch springtide-overshoot below.

## Branch springtide-overshoot: group 199 the same every run; Springtide's retunes

| Item | Status | Proof |
| --- | --- | --- |
| Group 199 (every control moved while playing) passed or failed by the serial each fresh miniature drew: Springtide's Tension overshot 3 dB on some units (pass, fail, pass in three local runs). Each miniature is now moved as the same 16 units every run; before the change, units 9 and 13 failed on Tension every time | **Fixed** | Group 199 (run 358 on the build Mac) |
| Springtide's Tension and Exact retune its springs, and a spring is a sharp resonator (at 200 Hz its peaks stand about 26 dB over its troughs): the old ringing and the new build-up add for a few round trips. Measured on the engine over 2,000 units: 241 overshot 3 dB, the worst by 6.4 dB. A glide of 0.5 to 300 ms in place of the jump overshot as often or more, so the DSP is unchanged. With the owner's agreement, these two controls are held to 9 dB, not 3 | **Built** (the check) | Group 199: all 300 units tried pass on Tension |
| Mix, 35 to 100 %: one unit in 100 tops 3 dB (up to 4.2 dB), as a 3-second tank hasn't settled from the tones' start by half a second. Needs longer windows for long-ringing processors | **Deferred** | |

## Branch propylaea-lowband: Rupert's low EQ at every step, and a soak

| Item | Status | Proof |
| --- | --- | --- |
| Distortion at every low-band step against the published figure (Build 79 notes, item 1, deferred): Rupert, EQ in, 35/60/110/220 Hz, cut, flat and +16 dB, at 40 and 60 dB of gain, 50 Hz to 10 kHz. All 90 points under 0.07 %; the worst boost 0.0650 % (35 Hz +16 dB, at 50 Hz). Cuts are measured at the drive that gives +20 dBu flat, their harmonics against 0.07 % of +20 dBu (a cut lowers the fundamental far more than its harmonics, so the plain ratio reads up to 0.15 % with no harmonic louder) | **Built** (the check; no DSP change) | Group 197 |
| A 10-minute soak in the owner's setting (Rupert on a voice, EQ in, 35 Hz, +16 dB): the same 10 s passage 60 times; passes 3 to 60 match the second within -217 dB, every sample finite | **Built** | Group 197 |

## Branch speed-baseline-macos26: the speed check on macOS 26

| Item | Status | Proof |
| --- | --- | --- |
| A macOS 26 speed baseline (deferred in Build 79 until three green runs): each figure the slowest of runs 343, 345 and 358, open 18.395 and render 40.459 (against macOS 15's 13.258 and 33.78: the build Macs changed, not the code). macOS 26 builds are now held to their own figures | **Built** | `perf/baseline-macos26-arm64.json`; group 202 |

## Branch freeze-rack-diagnostics: why a Freeze check failed now and then on the build Mac

| Item | Status | Proof |
| --- | --- | --- |
| Freeze 165's shared-rack null failed once on the build Mac (+2.1 dBFS) and passed in every other run. Not Freeze: the test named its noise files after random seeds, and the engine took "noise-168" for a 168 bpm loop (10 s = 28 beats), so that clip followed the tempo, stretched, and played silent until its stretched copy was made, which on a busy Mac came after the "live" render and before the "frozen" one. The files are named "seed168" now, the test's clips must play their own files unstretched, and the null explains itself when it fails (where the renders part, each track's peak alone, the freeze file read from disk) | **Fixed** (the test) | Group 165: it failed every time with extra renders before the fix, passes after; green on the build Mac |

## Branch import-tempo-needs-bpm: a file follows the tempo only when it says it is a loop

| Item | Status | Proof |
| --- | --- | --- |
| The engine read a tempo from any number from 51 to 249 in a file's name, when the length came to whole bars at it: "Take 96.wav", 10 s long, came in following the session's tempo, stretched to 8 s at 120 bpm and silent until its stretched copy was made. The owner, 23 Dec: a tempo comes from an explicit "bpm" in the name (joined to the number or beside it: "120bpm", "Drums_96_BPM", "bpm 100") or from the file's own loop data, and from nothing else | **Fixed** (engine patch 0033) | Group 225: "Take 96", "noise-168" and "Vocal_take_120" came in following the tempo before; after, they play as recorded, and the four "bpm" names and a file with loop data still follow |

## Sources and licences

- No new dependency. One engine patch added, 0033 (a tempo from a file's name only with "bpm"), to Tracktion Engine
  (GPLv3); JUCE as before.
- Springtide's model: Parker and Valimaki's parametric spring reverberation (2010), as before; the figures above are
  measurements of Tonkori's own engine.
- Rupert's distortion figure: the published specification of the unit it is modeled on, under 0.07 % from 50 Hz to
  10 kHz at +20 dBu, as in Build 70.
