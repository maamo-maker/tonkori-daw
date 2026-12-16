# Propylaea: the microphone preamps and where each comes from

Propylaea is Tonkori's microphone preamp plug-in (Build 70). One plug-in holds the collection. Each preamp is rebuilt
from what its maker published, under a Tonkori name, and one, Front Range, is an original. No maker's name, model
number or look appears in the plug-in. This file links each Tonkori name to its source and lists every figure the
models are held to, and every value that is assumed because nothing is published.

The plan for all 48 models (47 rebuilt units and the original), the method and the build order are in the concept
document, *Tonkori preamp plug-in: concept and modeling strategy*. This build is its first phase: the engine and four
models.

The name is the gateway of the Athenian Acropolis: every visitor passed through it before the temples, as every sound
passes through a preamp before anything else (cleared in `docs/TRADEMARKS.md`). The factory chain **Prooimion**, Greek
for the prelude sung before the song, puts Lapidary and Propylaea in one slot: a microphone, then its preamp.

## The models in this build

| Tonkori name | Built from | Tier | Chain |
| --- | --- | --- | --- |
| Boulder | Grace Design m801mk2 ([manual](https://manualshive.com/en/manual/grace/m801mk2/2249676?page=10)) | Reference | transformerless, fully differential, current feedback |
| Saul | API 312 ([maker](https://apiaudio.com/product/312-mic-preamp), [Sound On Sound's measurements](https://www.soundonsound.com/reviews/api-312)) | Circuit | input transformer 1:7, discrete op-amp (class AB), output transformer 1:3 (1:1 on the 3:1 tap) |
| Rupert | Neve 1073 ([maker](https://www.ams-neve.com/?p=1562)) | Circuit | mic transformer 1:2 (1:4 strapped for 300 ohm), the extra class A stage from +50 dB, class A preamp stage, 18 dB/octave high-pass, equalizer, class A output stage into a gapped output transformer (1:1.5) |
| Front Range | an original in the Grace tradition | Original | transformerless, fully differential, two current-feedback stages, any load from 1.2 to 40 k ohm |

The names follow the library's style: a designer's first name or a place. Boulder is Grace's home town; Saul is Saul
Walker, who designed the 312; Rupert is Rupert Neve; the Front Range is the line of mountains above Boulder.

Factory presets (`resources/presets/fx.preamps.json`): Clean Reference Gain, Ribbon, Open and Quiet, Hear the Noise
Floor (Boulder); Drums Through Iron, Bass DI, 3:1 Tap (Saul); Warm Vocal, Class A, Kick Weight, Line Bus Colour
(Rupert); Dynamic Mic, Low Load, Ribbon, Front Range (Front Range).

Order rule: models are only ever added at the end of the list (`src/fx/preamps/PreampModels.h`). A saved session keeps
its preamp by its place in the list.

## What each model is held to

| | Boulder | Saul | Rupert | Front Range (targets) |
| --- | --- | --- | --- | --- |
| Gain | 18 to 64 dB, 2 dB steps; ribbon mode +10 dB | +34 to +69 dB, continuous; +14 to +49 with the pad | +20 to +80 dB, 5 dB steps; line -10 to +20 | 14 to 70 dB, 1 dB steps; ribbon mode 24 to 80 |
| Input impedance | 8.1 k; 20 k ribbon; 1.3 k with pad | 1.5 k | 1200 or 300 ohm; line 10 k | 1.2 to 40 k, continuous; the pad keeps it |
| Response | -3 dB at 3.2 Hz; -0.2 dB at 15.4 Hz | within 0.5 dB, 20 Hz to 40 kHz | within 0.5 dB, 20 Hz to 20 kHz; -3 dB at 40 kHz | -3 dB at 0.15 Hz (phantom off); within 1 degree of linear phase, 20 Hz to 20 kHz |
| Distortion | THD+N under 0.0004, 0.0008, 0.007 % at 20, 40, 60 dB (+20 dBu, 1 kHz) | THD under 0.05 % at +4 dBu, 0.1 % at +28 dBu; THD+N 0.03 % at 60 dB, +4 dBu (measured) | under 0.07 % from 50 Hz to 10 kHz at +20 dBu | 0.0002 % or less at +20 dBu, every gain; THD+N about 0.003 % at 60 dB |
| Maximum output | +28 dBu | +31 dBu | more than +26 dBu | +30 dBu |
| Input noise, 60 dB | -130 dBu (50 ohm, 22 Hz to 22 kHz) | -127.5 dBu (150 ohm, 20 Hz to 20 kHz, measured) | under -125 dBu (22 Hz to 22 kHz) | -133 dBu (50 ohm), -130 dBu (150 ohm), 20 Hz to 20 kHz |

Saul's distortion limits at +4 and +28 dBu are API's figures for the 512c, which uses the same 312 card. Its input
noise and its THD+N at 60 dB are Sound On Sound's bench measurements of the 312. Its 3:1 tap is a 1:3 to 1:1 change of
the output transformer's ratio, 9.5 dB.

## How the figures become sound

Everything runs in 64-bit (`src/fx/preamps/PreampDsp.h`, `PreampModels.h`). The input is read as the microphone's
signal: **Calibration** says what a 0 dBFS sine is in dBu, and **Recorded at** says the gain the track was recorded
with. With the preamp at the recorded gain, a track comes out at its own level; turn the gain up and it comes out
louder and works the preamp harder, as the hardware does. **Source** puts a microphone's impedance in front of the
input: a flat 150 or 200 ohm, a generic dynamic (its impedance rising with frequency) or a generic ribbon (its
impedance peaking at its resonance). How much that colours the sound depends on the preamp's input impedance.

1. **Oversampling.** Three modes, as the owner asked:
   - Linear phase: Kaiser half-band filters, 130 dB stop band, polyphase. 8x at 44.1 and 48 kHz (4x at 88.2 and 96,
     2x at 176.4 and 192), and twice that when rendering. Its latency is a whole number of samples and the same live
     and rendering: 108 samples at 44.1 and 48 kHz, 106 at 96 kHz.
   - Minimum phase: the same filters made minimum phase by the real cepstrum; about 8 samples.
   - Zero latency: no oversampling. The clippers on the rails use antiderivative anti-aliasing where they bend.
2. **Transformers.** Each core's magnetizing current is a function of its flux, the integral of the primary's voltage:
   an anhysteretic saturation curve plus a Prandtl-Ishlinskii hysteresis operator, which gives the Rayleigh law at low
   flux. The current flows through the source's impedance, so distortion rises as frequency falls and as the source
   impedance rises. A gapped output core carries the stage's standing current, which biases it and adds even
   harmonics. Solved each sample by Newton's method on the flux, with the trapezoidal rule. The plan named the
   Jiles-Atherton model; this form is used instead because a flux-driven core is what a voltage-driven transformer
   needs, and it gives the Rayleigh law exactly.
3. **Class A stages.** A single-ended transistor stage, its collector current exponential in its base voltage
   (Ebers-Moll), inside its feedback loop: even harmonics, a hard cut-off on one side and a softer limit on the other.
   The loop gain falls as the gain rises, so the stage distorts more at high gain. Newton each sample.
4. **The op-amp.** A discrete op-amp in its feedback loop, with a class AB crossover region, rails and a slew-rate
   limit. Newton each sample.
5. **Equalizer (Rupert).** High shelf at 12 kHz (first order, +/-16 dB), mid bell at 360 Hz to 7.2 kHz (+/-18 dB, its Q
   widening with gain), low shelf at 35 to 220 Hz (second order, +/-16 dB), high-pass at 50 to 300 Hz (18 dB/octave),
   all at the positions the unit has. The curves are the shapes of the circuit types; they are to be checked against
   the maker's published curves (see Next).
6. **Noise**, when Unit noise is on: the published input noise, less the source's own thermal noise (it is already
   in the recording), added at the input; and an output floor.
7. **Return** (Front Range, plug-in only) is in the plan and not in this build.

Every change of model or oversampling mode is crossfaded over 10 ms on the audio thread: every model and mode is built
when the plug-in is prepared, so nothing is allocated while it plays.

## Assumptions, each where nothing is published

- Boulder: its pad is -20 dB; its distortion is split evenly between second and third harmonic; ribbon mode, which
  bypasses the coupling capacitors, puts its low corner at 1 Hz; output noise floor -100 dBu.
- Saul: the op-amp's open-loop gain 80 dB, its crossover region and slew rate (6 V/us) set so the measured THD+N and
  the published THD hold; its swing set by a 500-series rack's +/-16 V rails, for +31 dBu out; output floor -95 dBu
  (API's metered noise for the 512c).
- Rupert: the extra stage is +25 dB from +50 dB, the output stage +10 dB, the preamp stage the rest; the mic
  transformer reaches 1 % THD at 2.68 V rms at 40 Hz (the measured saturation, whose frequency is not given); its
  hysteresis gives 0.08 % at 20 Hz at -10 dBu; the output transformer's bias gives 0.03 % (second harmonic) at 50 Hz at
  +20 dBu; input noise taken at the published bound, -125 dBu, with a 150 ohm source; output floor -84 dBu.
- All: the output drives 10 k ohm; the generic dynamic is 300 ohm and 4.8 mH, the generic ribbon 300 ohm with a 600 ohm
  peak at 40 Hz (Q 1.5).

## Held to it (self-test group 194)

- **Built in**, 64-bit, the latency reported; the four models in their saved order.
- **No maker's name** or model number in a name, family, character, parameter or choice.
- **Latency:** the impulse arrives where reported in linear phase, live and rendering, at 44.1, 48 and 96 kHz;
  within a sample in minimum phase; none in zero latency.
- **Gain law:** every step of every model (102 settings) as published, within 0.1 dB at 1 kHz.
- **Response** at the published points (Boulder's 3.2 Hz and 15.4 Hz, Saul and Rupert 20 Hz to their published top,
  Rupert's 40 kHz, Front Range's 0.15 Hz) and Front Range's phase.
- **Distortion** at the published operating points, with Rupert's second harmonic leading.
- **Maximum output:** 1 % THD at 1 kHz at the published level, within 0.5 dB.
- **Input noise** at 60 dB as published, within 0.5 dB.
- **Aliasing:** a 15 kHz tone 3 dB under the maximum output, below -120 dB oversampled; without oversampling, as
  measured (about -70 dB for Rupert, -100 to -130 dB for the others).
- **The Reference null:** Boulder is linear to within its published distortion (under -100 dB at +4 dBu out).
- **64-bit:** a change of 1e-12 reaches the output in proportion.
- **The audio thread:** nothing allocated under a gain sweep, equalizer changes and model changes.
- **Saving:** every setting saved and reopened.
- **Cost** per channel, printed (the plan's gate measures it on the M1 Max).

## Measured on the bench (`tools/preamps/bench.cpp`, 48 kHz, linear phase)

| | Boulder | Saul | Rupert | Front Range |
| --- | --- | --- | --- | --- |
| THD, +20 dBu, 1 kHz, 40 dB | 0.0004 % | 0.00001 % | 0.021 % (H2 0.017, H3 0.012) | 0.00015 % |
| THD, +20 dBu, 50 Hz, 40 dB | 0.0004 % | 0.012 % | 0.020 % | 0.00015 % |
| THD+N, 60 dB | 0.0028 % (+20 dBu) | 0.026 % (+4 dBu) | 0.027 % (+20 dBu) | 0.0016 % (+20 dBu) |
| 1 % THD at 1 kHz | +28.1 dBu | +31.3 dBu | +26.5 dBu | +30.0 dBu |
| Input noise, 60 dB | -130.0 dBu | -127.6 dBu | -125.0 dBu | -133.0 dBu (50 ohm), -129.8 (150 ohm) |
| Cost per channel, one core of the build machine | 1.1 % | 6.4 % | 10.9 % | 1.1 % |

Front Range's THD+N leaves out the 50 ohm source's own noise; with it, 0.0022 %.

## Next

- **Return** for Front Range: the inverse of a library model's linear response, its boost limited to +12 dB.
- **Rupert's equalizer curves** read from the maker's published curves, as Lapidary's microphones were read from their
  sheets.
- **The schematics** of the 312 card and the 1073's BA283, BA284 and B182 read in, so Saul's and Rupert's stages take
  their component values in place of the assumptions above.
- **Front Range's netlist** in SPICE, to prove the model within 0.1 dB and 1 dB per harmonic.
- **The next phase:** the families built from these anchors (18 models), then the tubes.
