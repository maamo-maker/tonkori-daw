# Build 80: the work open after Build 79

The owner, 22 Dec: "fix it all", then "split the tasks into different branches and execute it". Each branch below is
its own pull request into main, and adds its section here. Every fix has its regression test, written first.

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
