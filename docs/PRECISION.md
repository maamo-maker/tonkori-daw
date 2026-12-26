# Precision in Tonkori

The owner's policy (16 Dec 2026): "all 64 bit processing". Asked how far: "Whole engine, end to
end".

- 64-bit audio between processors, from a clip through every plug-in, send, return and bus to
  the master.
- Every Tonkori processor renders in 64-bit, and the engine gives it 64-bit blocks.
- A plug-in that takes 64-bit is given 64-bit. One that cannot gets a 32-bit copy of its block
  and gives it back; everything around it stays 64-bit.
- 32-bit only where the session meets the outside: the audio device, the recorder's file, an
  exported file written as 32-bit, and the headphone output.

Self-test group 193 (`tests/Engine64Tests.inc`) proves it on the running engine. A source plays
an exact 64-bit sine and a probe compares what reaches it. A 32-bit buffer anywhere on the way
leaves about −150 dBFS of rounding; 64-bit all the way leaves less than −250 dBFS. It checks:

- 10 gain stages on one track (11 hand-offs between nodes);
- two tracks, their faders, a send to a bus and its return, and the master;
- a plug-in that cannot take 64-bit, with 64-bit on either side of it;
- a clip of a 32-bit file with a clip gain;
- every processor in Tonkori's catalogue: declares 64-bit, and is given only 64-bit blocks.

The policy before it (13 Dec 2026) kept 32-bit buffers between processors, with 64-bit filter
state, feedback, oscillators, counters and the mix bus. Its audit below still holds: that
earlier policy's 64-bit parts are still 64-bit.

Self-test group 128 (`tests/PrecisionTests.inc`) runs every check below on every build. Each
check runs the same work in float and in double and compares both against an exact `long double`
reference. Where Tonkori's own class can run on its own, the check runs that class. Where it
can't (a meter's private coefficients), the check runs the same filter at the same size, and a
second check confirms the class declares 64-bit storage.

## Why −140 dBFS

24 bits reach −144 dBFS in theory. Real converters reach about −120 to −130 dBFS. A residue
below −140 dBFS sits under every converter's own noise floor, so no one can hear it or measure
it at an output.

## The audit

The residues are from the Linux run; the Mac run reports its own.

| What | Where | Before 13 Dec | Now | float32 residue | 64-bit residue |
|---|---|---|---|---|---|
| Audio buffers between processors | the engine, every plug-in's `process` | float | **double** (16 Dec) | −156.5 dBFS | group 193: below −250 dBFS |
| Gain ramps and parameter smoothing | the fader, sends, rack channels, processors' trims and bypass | float | **double** (16 Dec) | −150.5 dBFS | group 193 |
| Biquad state and coefficients (EQ, filters, crossovers, K-weighting) | `src/fx/dsp/Filters.h`, `src/engine/Loudness.h` | double | double | −38.4 dBFS (20 Hz HPF at 192 kHz) | −227.7 dBFS |
| Delay line (Delay, Chorus feedback; look-ahead) | `src/fx/dsp/Filters.h` `DelayLine` | **float** | **double** | −113.6 dBFS (0.995 feedback, 10 s) | −290.6 dBFS |
| Other feedback paths (reverbs, Space, tape echo, dynamics) | `Fx64.h`, `SpaceDsp.h`, `DynamicsDsp.h` | double | double | same test | same test |
| Meters' 4× true-peak filter (12 taps a phase) | `src/engine/Meters.h` | **float** | **double** | −131.3 dBFS | −305.9 dBFS |
| Loudness 4× true-peak filter (24 taps a phase) | `src/engine/Loudness.{h,cpp}` | **float** | **double** | −129.7 dBFS | −303.4 dBFS |
| DSD encoder interpolators (64 and 24 taps a phase) | `src/dsd/DsdCore.h` | **float** | **double** | −125.1 / −130.6 dBFS | −298.9 / −303.1 dBFS |
| Sample-rate converter coefficients (199 taps, 44.1 → 48 kHz) | `src/engine/Resample.h` | **float** (sums were already double) | **double** | −122.8 dBFS | −296.5 dBFS |
| Binaural convolution (7.1.4 into two ears, near full scale) | `src/immersive/Binaural.h` | **float**, JUCE's FFT | **double**, Tonkori's 64-bit FFT; since 16 Dec 64-bit in and out | −134.0 dBFS | −150.5 dBFS (with the old float output's rounding) |
| Ambisonic near-field filter (1024 taps) | `src/immersive/NearField.h`, `src/engine/Convolver64.h` | float, JUCE's convolution | **double**, Tonkori's zero-latency 64-bit convolver (16 Dec) | — | group 193 |
| Monitor fold-down (24 channels into one) | `src/immersive/Monitor.h` | **float** | **double** | −126.9 dBFS | −301.2 dBFS |
| Mix bus: every bus and the master (128 tracks) | the engine's summing node, `SettingID::use64Bit` | double | double | −109.7 dBFS | exact |
| Immersive renderer's gain matrix and sums | `src/immersive/*Renderer*.h`, `AdmRender.h`, `BFormatSession.h` | double | double | (mix-bus test) | (mix-bus test) |
| Oscillators' phase (generators, LFOs) | `src/fx/FxGenerators.cpp`, `FxEffects.cpp` | double | double | +6.0 dBFS after an hour (the phase is lost) | −155.0 dBFS |
| Time and sample counters | the transport, generators | 64-bit | 64-bit | a float sample counter stops at 2^24 (87 s at 192 kHz) | exact |
| Plug-ins that support double precision | `ExternalPlugin::useDoublePrecisionWhenSupported` | double | double | — | — |

**Bold** marks what changed. The rest was already in the right precision, and the test now
proves it.

## Where audio is still 32-bit (16 Dec)

- **The edges**: the audio device's own samples, the recorder writing a take, an export written
  as a 32-bit file (dither is applied in 64-bit before it), the headphone output.
- **Plug-ins that cannot take 64-bit**: a VST3 or AU without double-precision support, and the
  engine's own stock effects in the plug-in menu (EQ (4-band), Compressor, Reverb, Delay, Chorus,
  Phaser, Low/High-pass, Pitch shift, Impulse response), the Four Osc synth and the sampler.
  Each gets a 32-bit copy of its block; the rest of the track stays 64-bit.
- **Time-stretching and sinc resampling of clips**: the stretchers and libsamplerate work in
  32-bit; their output is widened at once. Clips played at their own rate, and the engine's own
  Lagrange resampler, are 64-bit.
- **Automation modifiers** (LFOs, envelope followers driving parameters) read a 32-bit copy of
  the audio. They shape control values, not the audio.
- **The timecode generator's signal**: the LTC encoder writes its two-level signal in 32-bit.
- **Parameter values.** A fader's, a send's or a clip's gain is a 32-bit number, as every engine parameter is; the
  multiplication by it is 64-bit. A gain held to 32-bit is off from what was typed by at most 6 parts in 100 million
  (−144 dB of itself): a level that differs by that much, not noise added to the audio.

## Left as they are, and why

- **Analysis only** (spectrum displays, the lag finder in Spot Aligner, pitch and note
  detection, audio-to-MIDI, mix analysis, the latency probe): these use float FFTs. What they
  measure is shown or used as a number, and none of it reaches the audio.
- **Stem separation and Purify**: the separating model computes in float32 (its published
  weights are float32). The model sets the precision of its output, not the FFT around it.
- **File conversion to ambisonics** (`AmbiConvert.h`): at most two sources are summed into
  each B-format channel. That is one rounding, the same as a buffer.

## When a new processor is added

It renders in 64-bit: `processesInDouble()` returns true and its `process` works on
`juce::AudioBuffer<double>` (a template over the sample type, or `Wide64` in `src/fx/Fx64.h`).
Its filter state, coefficients, feedback and phase are 64-bit too. Group 193 fails for any
processor in the catalogue that doesn't. If a new kind of filter or sum appears, group 128 gets
a check for it.
