# Microphones, preamps and originals

Two plug-ins rebuild hardware from its published figures, each under Tonkori's own names. Three more are originals that exist nowhere else. All run in 64-bit.

## Lapidary: the microphones

<figure class="dark wide" data-img="img/lapidary-portraits.jpg"><figcaption>The sixteen microphones of Lapidary, each with an original body of its own. Top row: Moonstone, Carnelian, Jade, Hematite, Onyx, Citrine, Topaz, Beryl. Bottom row: Zircon, Slate, Amber, Obsidian, Basalt, Granite, Galena, Graphite.</figcaption></figure>

Lapidary is one plug-in for a collection of microphones. Each is rebuilt from its published data: its measured on-axis response, its polar patterns, the angle and the distance, and its electronics. A pressure-gradient capsule's proximity effect is computed exactly. The electronics (tube, FET or transformer) are set by the microphone's published maximum SPL.

Find it in an insert slot's **+** menu, under **Tonkori Built-in > Saturation & Colour > Lapidary**. Its window opens on Moonstone.

- **Choose a microphone:** click its name at the top left and pick from the groups: Large condenser, Small condenser, Tube, Ribbon, Dynamic, Overhead.
- **Angle:** drag the blue dot on the polar plot around the capsule. The bright response curve loses its top as you go off axis.
- **Distance:** turn it down to 5 cm and the low end grows.
- **Level at the capsule:** raise it toward 150 dB SPL to drive the electronics. The display shows the distortion at full scale.
- **Recorded with:** if the track was recorded with a microphone that is in the list, set this to it. Lapidary takes that microphone out first.

The six classics (Amber, Obsidian, Basalt, Granite, Galena and Graphite) are read from their makers' own data sheets. Where a sheet prints the 90 and 180 degree lines, the angle comes from them. Where it prints a switch, such as a low cut or a presence boost, the switch is in the window. Choose **Basalt**, for instance, and a row of buttons appears under the patterns: Flat, Bass roll-off, Presence boost, and both.

Controls that do nothing for a model are dimmed: Electronics, Level at the capsule and Self-noise on a passive microphone, and Distance with an omni pattern.

The repository's `docs/MICS.md` lists the source of each model.

## Propylaea: the preamps

Propylaea is one plug-in for a collection of microphone preamps, and an original. Each model is rebuilt from its published figures:

- its gain law and its steps;
- its input impedance against the microphone's, whether a flat source, a dynamic or a ribbon;
- its transformers: the core's saturation and hysteresis, a gapped core's bias;
- its class A, op-amp or transimpedance stages;
- its equalizer, its rails and its noise.

| Model | What it is |
|---|---|
| Boulder | Transformerless and transparent |
| Saul | A discrete op-amp with transformers |
| Rupert | A class A, transformer-coupled console preamp, with its equalizer |
| Front Range | An original in the Grace tradition, built nowhere else |

**Oversampling** has three modes: linear phase, minimum phase, or none at all, for zero latency while tracking.

**Calibration** and **Recorded at** read the track as the microphone's own signal, so the gain works the preamp as the hardware's would.

Gain stops at each model's own range. 48 V is on Front Range only. The equalizer's knobs are dimmed while **EQ in** is off. Every switch and step is a short transition, so nothing clicks.

Ten factory presets come with it. The repository's `docs/PREAMPS.md` lists the source of each model and every figure it is held to.

### Prooimion

The factory chain **Prooimion** puts Lapidary and Propylaea in one slot: a microphone, then its preamp. Add it with {{Track > Presets > Add Factory Chain...}}.

## Triple Point

**Tonkori Triple Point** is one control: a temperature, from absolute zero to a million kelvin, applied to a mix. It is under Creative & Multi-FX.

Cold, the sound is frozen and crystalline. At room temperature it is transparent. Hotter, it grows wider, then saturated, then ionized. The triple point of water, 273.16 K, is marked on the scale.

Sessions made when it was called Kelvin still load.

## Parhelion

**Parhelion** is a set of sympathetic strings. Up to 24 tuned strings resonate with whatever passes through, as a piano's open strings do with the pedal down, or a sitar's taraf.

Tune them three ways: to a key and scale, to notes you choose, or with **Listen**, which follows the music's harmony and retunes the strings as it changes.

Each string is a physical model, tuned to within 0.05 cents. Its controls are Sustain, Brightness, Stiffness (piano-like inharmonicity), Detune (a chorus between the courses of a string), Excite tilt, Spread, Duck (the strings get out of the way while the source plays), Tone and Mix.

Presets include Piano Pedal Down, Thirteen Sitar Strings, Following Vocal Shimmer, Tuned Drums, Gamelan Shimmer and Harmonic Drone. Sessions that name it Halo still load.

## Reverb

An algorithmic reverb: a feedback delay network of 16 lines whose decay is set per band. **Decay**, with Low and High multipliers and their crossovers, lets a hall's lows ring longer and its highs die sooner, as in a real room. It cannot run away: each band's loop gain is held below 1.

Also: Size, Pre-delay, Diffusion, Modulation, Early reflections and Late reverb levels, Width, Low and High cut, and **Freeze**, which holds the tail indefinitely.

## Space

A convolution reverb with no latency. The first 128 samples of the impulse response are applied directly, and the rest by partitioned FFT in growing blocks.

- **Built-in spaces:** Concert Hall, Chamber, Studio Room, Plate, Cathedral.
- **Any impulse response file:** mono, stereo, or true-stereo in 4 channels, at any rate.
- **Room Simulator:** renders a room from its size, its surfaces and its microphones, with a library of 18 rooms, from a vocal booth to a stone cathedral.
- **Your own captures**, below.

Its controls are Pre-delay, Length, Damping, Early and Late levels, Low and High cut, Width and Reverse.

### Capture a Space

{{Window > Capture a Space...}} records your own impulse responses.

1. Put a loudspeaker where the source would be, and one or two microphones where the listener would be.
2. Choose the sweep (5, 10 or 20 seconds, from 15 Hz) and how long to record the decay (2 to 12 seconds).
3. Run it. Tonkori plays the sweep, records the room and deconvolves the recording into an impulse response.

The result is saved as a 32-bit float WAV in Music/Tonkori/Impulse Responses, where Space finds it. **True stereo** measures each of two speakers in turn into both microphones, for 4 channels.

## Try it

1. Put Lapidary on a vocal track. Choose **Amber** and drag the source behind the capsule.
2. Add the chain **Prooimion** to another track and raise the preamp's gain.
3. Put Triple Point on a drum bus and sweep from 273 K to 5,000 K.
