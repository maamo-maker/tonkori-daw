# Build 70: Propylaea, the microphone preamps, phase 1

On 15 Dec the owner asked for a plug-in that replicates the best recording preamps ever made, "according to the most
detailed data we can find", all 64-bit, with the data and strategy gathered first and the work started "at the next
build, not before". His decisions, written into the concept document: a native Tonkori effect only; 64-bit through
the whole engine (Build 69); each unit's full equalizer in the first release; none of the units available to capture;
creative names ("call the Neve a Rupert"); all three oversampling modes; and an original in the Grace tradition,
Front Range, which joins the library. On 16 Dec: "resume the build".

This build is phase 1 of the plan: the engine of the plug-in and four models, the three anchors and the original. It is
built on Build 69 (pull request #73), which carries the engine's 64-bit buffers, and merges after it.

The tests were written with the figures beside them (self-test group 194). `docs/PREAMPS.md` lists every figure, its
source, every assumption and what the bench measured.

| Item | Status | Proof |
| --- | --- | --- |
| Propylaea, one plug-in for the collection, in Channel Strip & Console, 64-bit; no maker's name in what it shows. Named by the owner on 16 Dec (the gateway of the Acropolis), cleared in the Canadian Trademarks Database and the plug-in market (`docs/TRADEMARKS.md`); its working name, Preamps, kept as a former name | **Built** (`src/fx/FxPreamps.cpp`) | Group 194: built in, double precision, formerly Preamps; the names, families, characters, parameters and choices checked against makers' names and model numbers. Group 143: the name cleared |
| Ten factory presets, two or three per model | **Built** (`resources/presets/fx.preamps.json`) | The preset groups: names, categories, values in range, each plays within 18 dB of its input |
| Prooimion, a factory chain: Lapidary into Propylaea, a tube vocal microphone at 20 cm and then the British class A preamp with its equalizer. Named by the owner (the prelude before the song) | **Built** (`resources/chains/factory-chains.json`) | The chains group: each preset found, the chain inserted in order |
| Oversampling in three modes: linear phase (8x live at 44.1 and 48 kHz, 16x rendering, 130 dB half-band filters, 108 samples, the same live and rendering), minimum phase (about 8 samples), zero latency (none; anti-aliased clippers) | **Built** (`src/fx/preamps/PreampDsp.h`) | Group 194: the impulse arrives where reported, live and rendering, at 44.1, 48 and 96 kHz, in every mode |
| The transformer: saturation and Prandtl-Ishlinskii hysteresis on the core's flux, a gapped core's bias, the source impedance in the loop; Newton each sample | **Built** | Groups 194's distortion figures (Saul's and Rupert's 50 Hz) |
| The class A stage (Ebers-Moll inside its loop) and the discrete op-amp (class AB crossover, rails, slew); Newton each sample, bracketed so it cannot leave the solution | **Built** | Group 194: distortion, clip points; finite output under every change |
| Boulder (Grace Design m801mk2), Reference tier: gain law, 8.1 k / 20 k / 1.3 k input, 3.2 Hz and 500 kHz corners, distortion from the published THD+N, +28 dBu rails, noise | **Built** | Group 194: gain law; -3 dB at 3.2 Hz and -0.2 dB at 15.4 Hz; THD+N under 0.0004, 0.0008, 0.007 % at 20, 40, 60 dB; 1 % THD at +28 dBu; input noise -130 dBu; the null |
| Saul (API 312): 1:7 iron in, the op-amp, 1:3 iron out and its 3:1 tap; +34 to +69 dB continuous; -20 dB pad | **Built** | Group 194: gain law; flat to 0.5 dB from 20 Hz to 40 kHz; THD under 0.05 % at +4 dBu and 0.1 % at +28; THD+N 0.03 % at 60 dB as Sound On Sound measured; 1 % at +31 dBu; input noise -127.5 dBu |
| Rupert (Neve 1073): mic transformer strapped 1200 or 300 ohm, line input, the extra stage from +50 dB, preamp and output class A stages, the gapped output transformer, the 18 dB/octave high-pass and the full equalizer | **Built** | Group 194: gain law; flat to 0.5 dB from 20 Hz to 20 kHz, -3 dB at 40 kHz; under 0.07 % from 50 Hz to 10 kHz at +20 dBu with the second harmonic leading; more than +26 dBu; input noise -125 dBu |
| Front Range, the original: load 1.2 to 40 k ohm, ribbon mode, constant-load pad, capacitors only with phantom on, two stages, +30 dBu | **Built** | Group 194: gain law in 1 dB steps; -3 dB at 0.15 Hz; within 1 degree of linear phase from 20 Hz to 20 kHz; 0.00015 % THD at every gain; input noise -133 dBu (50 ohm), -129.8 dBu (150 ohm) |
| Calibration, Recorded at, Source (flat, dynamic or ribbon impedance), Unit noise, Polarity | **Built** | Group 194: the null (Recorded at = gain); input noise |
| Model and mode changes crossfaded on the audio thread, every model and mode built at prepare; controls smoothed every 32 samples | **Built** | Group 194: nothing allocated under a gain sweep, equalizer changes and model changes |
| The window: the controls by section (those a model does not have are dimmed), the model's name and tier, the gain it is set to, the latency, where it is working (each stage's drive), its published figures | **Built** | |
| The bench, `tools/preamps/bench.cpp`: every figure printed, with the cost per channel | **Built** | |
| Return (Front Range): undo a library model's linear response | **Deferred** to phase 2 | `docs/PREAMPS.md`, Next |
| Rupert's equalizer curves read from the maker's published curves | **Deferred**: the shapes are the circuit types' for now | `docs/PREAMPS.md` |
| Saul's and Rupert's stages from their schematics' component values | **Deferred**: the stages are set from the published figures, with the assumptions listed | `docs/PREAMPS.md` |
| Front Range proved against a SPICE netlist | **Deferred** | |
| CPU cost measured on the M1 Max (the plan's gate) | **Measured by the self-test on the build Mac** | Group 194 prints each model's cost per channel |
| The menus robot: every insert from the floating mixer's master strip failed on the build Mac with "the menu item didn't run" (61 steps here, 60 on Build 69). The floating desk takes the screen's height less 80 points; on the build Mac's short screen it folds the Outputs band for room, and a folded band's strips have no +. The robot now opens the band with its Fold button first, as a person does, and a missing + is said in the report rather than only in the robot's log | **Fixed** (`src/testing/Robot.inc`) | The menus robot's new step: the master strip's + shows once the Outputs band is open; then every master-strip insert |
