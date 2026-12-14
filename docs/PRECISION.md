# Precision in Tonkori

The owner's policy (13 Dec 2026):

- 32-bit float buffers between processors.
- 64-bit for filter state and coefficients, feedback paths, oscillators, time counters and the
  mix-bus accumulator.
- Each choice is proved with a null test. If float32's residue is below −140 dBFS, float stays.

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
| Audio buffers between processors | the engine, every plug-in's `process` | float | float | −156.5 dBFS | — |
| Gain ramps and parameter smoothing | processors | float | float | −150.5 dBFS | — |
| Biquad state and coefficients (EQ, filters, crossovers, K-weighting) | `src/fx/dsp/Filters.h`, `src/engine/Loudness.h` | double | double | −38.4 dBFS (20 Hz HPF at 192 kHz) | −227.7 dBFS |
| Delay line (Delay, Chorus feedback; look-ahead) | `src/fx/dsp/Filters.h` `DelayLine` | **float** | **double** | −113.6 dBFS (0.995 feedback, 10 s) | −290.6 dBFS |
| Other feedback paths (reverbs, Space, tape echo, dynamics) | `Fx64.h`, `SpaceDsp.h`, `DynamicsDsp.h` | double | double | same test | same test |
| Meters' 4× true-peak filter (12 taps a phase) | `src/engine/Meters.h` | **float** | **double** | −131.3 dBFS | −305.9 dBFS |
| Loudness 4× true-peak filter (24 taps a phase) | `src/engine/Loudness.{h,cpp}` | **float** | **double** | −129.7 dBFS | −303.4 dBFS |
| DSD encoder interpolators (64 and 24 taps a phase) | `src/dsd/DsdCore.h` | **float** | **double** | −125.1 / −130.6 dBFS | −298.9 / −303.1 dBFS |
| Sample-rate converter coefficients (199 taps, 44.1 → 48 kHz) | `src/engine/Resample.h` | **float** (sums were already double) | **double** | −122.8 dBFS | −296.5 dBFS |
| Binaural convolution (7.1.4 into two ears, near full scale) | `src/immersive/Binaural.h` | **float**, JUCE's FFT | **double**, Tonkori's 64-bit FFT | −134.0 dBFS | −150.5 dBFS (the float output's own rounding included) |
| Monitor fold-down (24 channels into one) | `src/immersive/Monitor.h` | **float** | **double** | −126.9 dBFS | −301.2 dBFS |
| Mix bus: every bus and the master (128 tracks) | the engine's summing node, `SettingID::use64Bit` | double | double | −109.7 dBFS | exact |
| Immersive renderer's gain matrix and sums | `src/immersive/*Renderer*.h`, `AdmRender.h`, `BFormatSession.h` | double | double | (mix-bus test) | (mix-bus test) |
| Oscillators' phase (generators, LFOs) | `src/fx/FxGenerators.cpp`, `FxEffects.cpp` | double | double | +6.0 dBFS after an hour (the phase is lost) | −155.0 dBFS |
| Time and sample counters | the transport, generators | 64-bit | 64-bit | a float sample counter stops at 2^24 (87 s at 192 kHz) | exact |
| Plug-ins that support double precision | `ExternalPlugin::useDoublePrecisionWhenSupported` | double | double | — | — |

**Bold** marks what changed. The rest was already in the right precision, and the test now
proves it.

## Left as they are, and why

- **Analysis only** (spectrum displays, the lag finder in Spot Aligner, pitch and note
  detection, audio-to-MIDI, mix analysis, the latency probe): these use float FFTs. What they
  measure is shown or used as a number, and none of it reaches the audio.
- **Stem separation and Purify**: the separating model computes in float32 (its published
  weights are float32). The model sets the precision of its output, not the FFT around it.
- **File conversion to ambisonics** (`AmbiConvert.h`): at most two sources are summed into
  each B-format channel. That is one rounding, the same as a buffer.

## When a new processor is added

Its filter state, coefficients, feedback and phase go in 64-bit (`src/fx/Fx64.h` has the
helpers). Its buffers stay float. If a new kind of filter or sum appears, group 128 gets a check
for it.
