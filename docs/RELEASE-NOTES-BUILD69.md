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

(filled in after the runs)

## Sources and licences

- No new dependency. The engine change is patch 0031 to Tracktion Engine (GPLv3, as before).
- The near-field filter's design is unchanged: ported from EAR (BSD-3-Clause-Clear, BBC and EBU), as in Build 55.

## Try it on the Mac Studio

1. Open **Window > Power...**: the system line reads "64-bit engine".
2. Play a session you know well. It should sound the same: the change is below −140 dBFS, under any converter's own
   noise.
3. In the same window, note the audio load, and compare it with Build 68 on the same session: 64-bit arithmetic
   costs more, most in large immersive sessions.
