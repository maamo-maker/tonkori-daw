# What's new: Kelvin

Kelvin is a new built-in effect. It takes one control, a temperature from absolute zero (0 K) to a million kelvin, and applies what that temperature does to sound. It was built on its own branch (pull request `kelvin`) and takes a build number when it merges. The browser prototype it was ported from is the owner's Kelvin artifact; the sound here follows it, with the changes listed under "Defaults taken".

Kelvin is under **Tonkori Built-in > Creative & Multi-FX > Kelvin**.

## Built

| Item | Status | Tested by |
|---|---|---|
| K.1 Kelvin, a native built-in effect | **Built**: one temperature on a log scale from 0 K to 1,000,000 K. 0 K: the last 2.5 s loop forever. Below 273.15 K: four ice modes ring (feedback combs at a free bar's modes), echoes stretch at the speed of sound (0.09 x sqrt(293.15 / T) s) and sustain, the image narrows and darkens. 273.15 to 293.15 K: transparent. Above: Brownian drift, width, a diffuse room, a brighter spectrum; saturation from 373.15 K (4x oversampled); wavefolding, ring modulation and a crackling room from 10,000 K; bit depth collapsing toward 4 bits above 100,000 K. Thermal noise with power in proportion to T, when its control is above zero. Mix, Auto-gain, and the common strip (bypass, input and output gain, channels, quick slots, presets). | Self-test group 140 (below); run on Linux before pushing |
| K.2 64-bit throughout | **Built**: the DSP (`src/fx/KelvinDsp.h`) is double precision from the first sample in to the last sample out: every filter, delay line, comb, the oversampler, shaper, oscillator, noise source, mid-side matrix, reverb network, auto-gain detector, gain and mix. No stage narrows to 32 bits. The host runs Kelvin in double precision end to end (`processesInDouble`); a 32-bit host block is widened at its edges only. | Group 140: a change of 1e-12, far below a float's resolution, reaches the output in proportion at nine temperatures from 2.725 K to 90,000 K (a 32-bit stage anywhere on a path would erase it or turn it into a float step); compiled with float-conversion warnings on, none in the DSP |
| K.3 The temperature kept exactly in the session | **Built**: setting the temperature from the window (the scale or a landmark) keeps it as a 64-bit double beside the parameter, saved with the session (`.tki`) and restored to the last bit. When automation moves the parameter, the parameter's value takes over. | Group 140: 5,772.123456789012 K saved and restored bit for bit; automation then followed |
| K.4 Transparent at room temperature | **Built**: from 273.15 K (ice melts) to 293.15 K (room) every stage is out of the path and the output is the input, bit for bit, 32 samples later. The default is 293.15 K with thermal noise off, so a new Kelvin changes nothing until the scale moves. | Group 140: bit for bit at 273.15, 285 and 293.15 K, at 100, 50 and 0 % mix, in double and in float; again after a trip to 5,772 K once the tails have died; bypassed at 5,772 K, the input exactly |
| K.5 Latency reported | **Built**: a constant 32 samples, the oversampler's two filters (16 each); reported to the host, so delay compensation keeps it aligned. Channels past the stereo pair pass through 32 samples late, exactly, to stay aligned. | Group 140: an impulse arrives at sample 32; channels 3 to 6 of a 6-channel insert pass through exactly 32 samples late |
| K.6 The audio thread's rules | **Built**: nothing allocates once prepared (parameters held as pointers, not looked up by name); every control smoothed sample by sample, landing exactly on its target; derived settings (filter coefficients, decay times) follow every 16 samples. | Group 140: two minutes of random temperature, mix, noise and auto-gain moved every block, with a jump to 0 K every 97 blocks: finite, peak 1.82, 0 allocations |
| K.7 The window | **Built**: the temperature in large type with its phase and Celsius; the output spectrum (a 4096-point FFT in double), coloured by the temperature, under a dashed blackbody curve at that temperature scaled so 293.15 K peaks at 1 kHz; the scale itself drawn in blackbody colours (ice, grey at room temperature, unlit to about 700 K, then the blackbody's own colour toward violet). Drag, mouse wheel or arrow keys (Shift for fine; Home for 0 K, End for 1,000,000 K); near a landmark the pointer lands on it exactly; double-click for 293.15 K. Eleven landmarks: absolute zero, cosmic background (2.725 K), liquid nitrogen (77 K), ice melts, room, water boils, candle flame (1,900 K), tungsten lamp (3,200 K), the Sun's surface (5,772 K), plasma (10,000 K), solar corona (1,000,000 K). A line of physics: the speed of sound in air at T, the echo time, the noise floor, the auto-gain. | Group 11's check of every processor (silence in, silence out; the editor opens) and group 30's and 33's (the Tonkori tree in the header); the window checked on Linux at 900 x 566 |
| K.8 Factory presets | **Built**: 16 presets in `resources/presets/fx.kelvin.json`, from Room Temperature Unity (Starting Points) through Frozen Lake Vocal, Glacier Room Drums, Steam Width Pads, Candle Flame Warmth (Mix Bus, parallel), Tungsten Lamp Grit, to Solar Corona Blowout. | Group 115 (names, categories, descriptions, values in range, none the same, each plays finite); peaks measured on tones at the ice modes: at most +5.1 dB for the non-creative ones |

## Fixed

Nothing: Kelvin is new.

## Deferred

| Item | Why |
|---|---|
| Kelvin as an AU or VST3 for other DAWs | The owner chose the native effect first (12 December 2026). The DSP is standard C++ with no JUCE in it, so the plug-in version wraps the same file. |
| Processing more than two channels | Channels past the stereo pair pass through, time-aligned. An immersive Kelvin (per object or per bed channel) needs a design of its own. |
| Presets carry the exact double | A factory preset sets the temperature through the parameter, so it is exact to a float's seven digits (293.15 K loads as 293.149994 K, still inside the transparent band). The window's landmarks are exact. |

## Defaults taken

- **Mix is a straight crossfade, not equal power.** The prototype used equal power. Kelvin's wet path carries the direct sound, so equal power would lift the level by up to 3 dB at 50 % even where nothing is processing. A straight crossfade keeps 50 % at room temperature bit for bit.
- **Thermal noise is off by default** (it was 35 % in the prototype), so a fresh Kelvin is transparent. Turn it up for the hiss; its power still follows T.
- **The transparent band is 273.15 to 293.15 K**, not the single point 293.15 K: the tilt is zero there and every stage is out, so the room temperature is transparent however the parameter rounds it.
- **The room is an 8-line feedback delay network** whose decay and brightness follow the phase, not the prototype's generated impulse responses: it changes smoothly while the scale moves, with no impulse response rebuilt.
- **Ice modes at true pitch.** The prototype's combs had to be at least one Web Audio block long (2.67 ms), so they rang at sub-multiples of the bar modes; here they ring at 523.25 Hz x 1, 2.756, 5.404 and 8.933.

## Tests

- New self-test group **[140]** (`tests/KelvinTests.inc`; `TONKORI_ONLY=140` runs it alone): found and 64-bit with 32 samples of latency; transparent at 273.15 to 293.15 K bit for bit in double and float at any mix; bypass exact; no 32-bit stage at nine temperatures; the temperature saved and restored as an exact double; 0 K holds its loop (40 s on: -0.002 dB, repeating to within 1e-9); the echo on time at 100 K (sample 7,429 for 7,428.5); thermal noise power 1.0732 for the wanted 1.0732; the phases where they say; two minutes of random automation finite, bounded and allocation-free; channels past the pair aligned.
- Before pushing: the DSP alone under AddressSanitizer and UndefinedBehaviorSanitizer (clean), with float-conversion warnings on (none); group 140, the silence check and the window built and run on Linux against the pinned JUCE (all pass). The whole app and self-test build and run on the Mac in this pull request's checks.
- Cost: about 5 % of one core for stereo at 48 kHz with the temperature moving every block (measured on Linux).
