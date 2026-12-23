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

Checked here (Linux): the whole engine self-test, 2,586 checks pass. Two fail, neither from this branch: the MP3 export
(this machine's FFmpeg was built without the MP3 encoder) and group 199's overshoot check on Springtide's tension,
which depends on the serial each fresh Springtide draws (here: pass, fail at +3.9 dB, pass, in three runs of the
group; every build-Mac run so far passed). It is fixed on its own branch.

## Sources and licences

No new dependency.
