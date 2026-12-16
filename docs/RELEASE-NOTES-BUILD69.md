# Build 69: 64-bit audio through the whole engine

On 15 Dec the owner asked for "all 64 bit processing". Asked how far, he chose "Whole engine, end to end": the
engine's 32-bit audio paths rewritten so the buffers between processors and the mix bus are 64-bit, and every
plug-in that accepts 64-bit gets it. On 16 Dec: "Start the 64 bit engine build now". This replaces the policy of
13 Dec, which kept 32-bit buffers between processors.

The tests were written first (self-test group 193). They play an exact 64-bit sine and measure what arrives. A
32-bit buffer anywhere on the way leaves about −150 dBFS of rounding; 64-bit all the way leaves less than −250 dBFS.

The app still names itself "Build 57" (the owner, 14 Dec: keep it going as is).

| Item | Status | Proof |
| --- | --- | --- |
| The engine's buffers between nodes are 64-bit: clips, plug-ins, sends, returns, racks, buses, the master | **Built** (engine patch 0031) | Group 193: 10 gain stages (11 hand-offs); two tracks with faders, a send and its return, and the master; both below −250 dBFS |
| A clip of a 32-bit file plays its samples exactly, its clip gain applied in 64-bit | **Built** | Group 193 |
| A plug-in that takes 64-bit is given the 64-bit block; one that cannot gets a 32-bit copy, and its neighbours stay 64-bit | **Built** | Group 193: the 32-bit plug-in sees only 32-bit, the ones beside it only 64-bit |
| The engine's own fader, meter, sends, returns, racks, patch bay, channel mapper and the plug-ins that only pass audio take 64-bit; the fader's gain and pan ramps, the send and rack gain ramps are 64-bit | **Built** | Group 193 (the fader and send on the measured path) |
| Every Tonkori processor is given 64-bit blocks. 22 catalogue entries that rendered in 32-bit now render in 64-bit: Parametric, Graphic and Precision EQ, Dynamics, Channel Strip, Bus Strip, Master Shaper, M/S Encoder, Spot Aligner, Delay, Flanger, Loudness Check, the six meters, Tone, Signal Generator, Redither and Binaural | **Built** | Group 193: each catalogue processor declares 64-bit, and after a render has had 64-bit blocks and no 32-bit ones |
| Every processor's input and output trims and its bypass crossfade ramp in 64-bit | **Built** | |
| Tonkori Immersive in 64-bit: the object panner (its gain ramps were 32-bit), the bed, the monitor (fold-down, bass management, speaker delays and trims), the ambisonic decoder and the headphone stage | **Built** | Group 193's processor check; groups 70 to 90 (immersive) unchanged |
| The ambisonic near-field filter on Tonkori's own 64-bit convolver, with no added latency, in place of JUCE's 32-bit one | **Built** (`src/engine/Convolver64.h`) | Group 193: each order's 1,024 taps exact from an impulse at blocks of 64, 37 and 512; no allocation in a minute |
| Fix: the Spot Aligner rounded every sample to 32-bit on its way into its 64-bit delay line | **Fixed** | Group 193: a centred source passes exactly |
| Fix: the Wordlength Meter would have judged a 64-bit sample after rounding it to 32-bit | **Fixed**: it reads the 53-bit significand | Group 193: 24-bit and 16-bit values carried in 64-bit, a 37-bit one and one third |
| Window > Power... says "64-bit engine" | **Built** | |
| docs/PRECISION.md and group 128 updated to the new policy | **Built** | |
| The engine's stock effects in the plug-in menu (EQ (4-band), Compressor, Reverb, Delay, Chorus, Phaser, Low/High-pass, Pitch shift, Impulse response), the Four Osc synth and the sampler | **Deferred**: they still process in 32-bit and get 32-bit copies; Tonkori's own processors cover each of them in 64-bit | `docs/PRECISION.md` |
| Time-stretched and sinc-resampled clips | **Deferred**: the stretchers and libsamplerate work in 32-bit; their output is widened at once | `docs/PRECISION.md` |
| Automation modifiers (LFOs, envelope followers) read a 32-bit copy of the audio | **Deferred**: they shape control values, not audio | `docs/PRECISION.md` |
| The remaining Lapidary classics (MK 4, 4006, MKH 416, M 160, RE20) | **Deferred**: their sheets' hosts are still refused, or attach the PDFs | `docs/MICS.md` |

## Where audio is 32-bit now

Only where the session meets the outside:

- the audio device's own samples;
- a take being recorded (its file is 32-bit float);
- an exported file written as 32-bit (dither, when chosen, is applied in 64-bit first);
- the headphone output.

## How it works

- **The engine (patch 0031).** The graph's sample type is 64-bit (`tracktion::graph::AudioSampleType = double`), so
  every buffer the nodes pass is 64-bit. File readers and the input devices widen at the edge; the device output,
  the recorder and file writers narrow at the edge. The plug-in render context carries a 64-bit buffer, and a plug-in
  says whether it takes it (`takesDoubleBuffers`). Hosted AU and VST3 plug-ins that support double precision take it.
- **Tonkori's processors** are templates over the sample type, with their internal state in 64-bit, as before.
- **The convolver** (`src/engine/Convolver64.h`) computes the filter's first 64 taps directly, sample by sample, and
  the rest by 64-bit FFT partitions one block ahead, so it adds no latency.

## Linux results, 16 Dec

- **Group 193:** 8 of 8. Through 10 gain stages, and through two faders, a send, its bus and return to the master, the
  sine arrives within −311 and −313 dBFS of exact. A plug-in that takes only 32-bit leaves its one rounding,
  −152 dBFS, which shows the probe would see a 32-bit buffer anywhere on the way.
- **The full self-test:** 2,193 checks passed and 6 failed. Each failure, and what was done:
  - **Tonkori Notes through ARA played silence** (two checks: an untouched clip, and a note muted in a chord). The
    engine's ARA node handed the 64-bit block straight to the plug-in, and a plug-in running in 32-bit makes nothing
    of it. **Fixed** in patch 0031: such an instance gets a 32-bit copy, as on an insert. Both checks pass.
  - **"Hosted: one that doesn't [support 64-bit] runs in 32-bit (Parametric EQ)"** described the old build. Rewritten:
    Reverb and Parametric EQ both run in 64-bit. A new check keeps the 32-bit hosting path covered: with the host's
    64-bit option off, a hosted processor runs in 32-bit, gets only 32-bit blocks and is heard.
  - **The Immersive monitor's trim** was compared bit for bit with a 32-bit multiply; it is now a 64-bit multiply
    rounded once. The check computes it that way, and a second check runs the monitor on a 64-bit block.
  - **A timing ratio** (a sized object's update against a point's: 16.9 for at most 16) is noise on this shared
    machine: 12.4 to 14.0 in the runs after. The maths it times did not change.
  - **MXF IMX 50**: this Linux build's FFmpeg has no MPEG-2 encoder; the check passes on the Mac, as before.
- **Re-runs after the fixes:** groups 22, 40, 66, 128 and 193 pass, and every immersive group (70 to 81, 118, 121):
  223 of 224. The one left is a timing ratio in group 79, below.
- **Group 79's timing ratios on this machine.** Each compares two ways of doing one job on the same machine, and this
  one's load varies. Over today's eight runs: a sized object against a point failed once (16.9 for at most 16); a
  still object against phase 3's loop failed once before the panner's rework and not after; **64 clips played
  as they are against 64 resampled failed three times** (117 to 121% for at most 90%) and passed five (76 to 87%).
  Playing a clip as it is does strictly less work than resampling it, and both now widen from the same 32-bit file
  cache, so the margin between them is smaller than in Build 68 (80.7%) and the machine's noise can flip it. The
  check is left as it was; the Mac's run of group 79 will show whether it holds there.

- **Robots:** menus 1,431 of 1,431; screenshots 31 of 31. Window > Power... reads "64-bit engine".
- **Patch 0031** applies, after 0001 to 0030, to a fresh checkout of the pinned engine, and gives exactly the tree
  that was built and tested.

## The Mac's first run, 16 Dec

The pull request's first Mac self-test failed 28 checks that pass on Linux, all of one kind: a processor that should
pass audio untouched was one 32-bit step off (Redither 0.002 of a 16-bit step off its grid, the Miniature family
7.5e-8, De-esser and Dynamic EQ 1.19e-7). **One cause, now fixed.** A processor's input and output trims are
snapped to 0.01 dB; on the Mac the snap reads 0 dB back as −5.36e-7 dB (Apple's compiler fuses the snap's multiply
and add, Linux's does not). Build 68 treated a trim within 1e-6 of unity as unity; the 64-bit trims of this build at
first compared with exactly 1, and so multiplied by 0.99999994. The slack is back. **Regression check (group 193):**
trims read as the Mac reads them leave a measuring processor's 32-bit and 64-bit blocks bit for bit; it failed on
Linux before the fix and passes after, with the 247 checks of the groups behind the 28 (30, 53, 54, 59, 119, 140,
141, 150, 155, 156, 191). The spot aligner's 64-bit check now measures what is left after its overall gain (its own
level at 0 dB reads 0.99999994 on the Mac: a level, not rounding).

On the Mac, group 79's timing checks held: clips 84% of resampled (at most 90%), a still object 3.6 times under
phase 3's loop, a sized object 12.8 points.

## What 64-bit costs

On the Mac CI runner (Apple silicon), Build 68's pull-request run against this build's first run:

| | Build 68 | Build 69 |
| --- | --- | --- |
| Immersive soak: 64 moving objects at 64 samples, mean load of a block | 53.5% | 56.2% |
| 128 moving point objects to 7.1.4, mean load of a block | 55 to 63% | 50 to 51% |
| 64 clips playing, the median block | 55 µs | 74 µs |
| A still object's audio, 20 s | 3.04 ms | 1.83 ms |

On Apple silicon the immersive load hardly moved (the panner's rework paid for the wider arithmetic), and clips cost
about a third more. On this Linux machine (two shared cores), the same tests against Build 68's run of 15 Dec:

| | Build 68 | Build 69 |
| --- | --- | --- |
| Immersive soak: 64 moving objects at 64 samples, mean load of a block | 43.5% | 53 to 56% |
| 128 moving point objects to 7.1.4, mean load of a block | 67.6% | 76 to 87% |
| 64 clips playing, the median block | 67 µs | 112 to 123 µs |
| A still object's audio, 20 s | 2.77 ms | 3.6 to 5.5 ms |

About a fifth more for the immersive stress tests, and about two thirds more for reading clips, which are widened
from the 32-bit file cache and travel in buffers twice the size. The object panner's loops were reworked once
(a still object takes one multiply a sample; a moving one shares its ramp across the speakers), which brought a
still object from 2.5 to about 1.6 times Build 68's cost. The Mac's own numbers will differ; Window > Power... shows
the load of a real session.

## Sources and licences

- No new dependency. The engine change is patch 0031 to Tracktion Engine (GPLv3, as before).
- The near-field filter's design is unchanged: ported from EAR (BSD-3-Clause-Clear, BBC and EBU), as in Build 55.

## Try it on the Mac Studio

1. Open **Window > Power...**: the system line reads "64-bit engine".
2. Play a session you know well. It should sound the same: the change is below −140 dBFS, under any converter's own
   noise.
3. In the same window, note the audio load, and compare it with Build 68 on the same session: 64-bit arithmetic
   costs more, most in large immersive sessions.
