# Engine classics and hardware

Under **+ > Tonkori Built-in** there are two more things: nine small effects that come with the engine, and a slot for a unit in your rack.

## Engine classics

Light, simple effects, in {{+ > Tonkori Built-in > Engine classics}}. Tonkori's own processors do all of this better and in 64-bit. These are here for sessions from other programs built on the same engine, and for a computer that is short of power.

### EQ (4-band)

<figure data-shot="win-classic-eq-4-band"><figcaption>EQ (4-band).</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Low-shelf freq | 20 Hz to 20 kHz | 80 Hz | Where the low shelf turns |
| Low-shelf gain | ±20 dB | 0 dB | |
| Low-shelf Q | 0.1 to 4 | 0.5 | How steeply it turns |
| Mid freq 1 | 20 Hz to 20 kHz | 3 kHz | The first bell |
| Mid gain 1 | ±20 dB | 0 dB | |
| Mid Q 1 | 0.1 to 4 | 0.5 | |
| Mid freq 2 | 20 Hz to 20 kHz | 5 kHz | The second bell |
| Mid gain 2 | ±20 dB | 0 dB | |
| Mid Q 2 | 0.1 to 4 | 0.5 | |
| High-shelf freq | 20 Hz to 20 kHz | 17 kHz | Where the high shelf turns |
| High-shelf gain | ±20 dB | 0 dB | |
| High-shelf Q | 0.1 to 4 | 0.5 | |

### Compressor

<figure data-shot="win-classic-compressor"><figcaption>Compressor.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Threshold | −40 to 0 dB | −6 dB | Where it starts |
| Ratio | 1.05 : 1 to infinite | 2 : 1 | How much |
| Attack | 0.3 to 200 ms | 100 ms | |
| Release | 10 to 300 ms | 100 ms | |
| Output gain | −10 to +24 dB | 0 dB | Makes up the level |
| Sidechain gain | ±24 dB | 0 dB | Makes the key louder or softer |

### Reverb

<figure data-shot="win-classic-reverb"><figcaption>Reverb.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Room Size | 0 to 1 | 0.3 | The length |
| Damping | 0 to 1 | 0.5 | How fast the top dies |
| Wet Level | 0 to 1 | 0.33 | |
| Dry Level | 0 to 1 | 0.5 | |
| Width | 0 to 1 | 1 | |
| Freeze | 0 or 1 | 0 | Holds the tail |

### Delay

<figure data-shot="win-classic-delay"><figcaption>Delay.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Length | In milliseconds | 150 ms | The time between repeats |
| Feedback | −30 to 0 dB | −6 dB | How much goes round again |
| Mix proportion | 0 to 1 | 0.3 | |

### Chorus

<figure data-shot="win-classic-chorus"><figcaption>Chorus.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Speed | 0.05 to 10 Hz | 1 Hz | How fast the copies move |
| Depth | 0 to 20 ms | 3 ms | How far they move |
| Width | 0 to 100% | 50% | How far apart left and right are |
| Mix | 0 to 100% | 50% | |

Each move is one Undo step, and the settings are kept with the session. They cannot be automated. For a chorus you can automate, use [Flanger](#fx-delay--flanger) with a longer delay.

### Phaser

<figure data-shot="win-classic-phaser"><figcaption>Phaser.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Speed | 0.02 to 10 Hz | 0.4 Hz | How fast it sweeps |
| Depth | 0 to 8 octaves | 5 octaves | How far it sweeps |
| Feedback | 0 to 95% | 70% | How sharp the notches are |

As on Chorus, a move is one Undo step, and the settings cannot be automated.

### Low/High-pass

<figure data-shot="win-classic-low-high-pass"><figcaption>Low/High-pass.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Frequency | 10 Hz to 22 kHz | 4 kHz | The corner |
| Mode | Low-pass or high-pass | Low-pass | Which side is kept |

### Pitch shift

<figure data-shot="win-classic-pitch-shift"><figcaption>Pitch shift.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Semitones | ±24 | 0 | Moves the pitch and keeps the time |
| Mode | The stretch algorithms on this Mac | The engine's own | Which one is used |

For a clip, use its pitch in [the Clip menu](#menu-clip). For notes, use [Tonkori Notes](#fx-notes).

### Impulse response

<figure data-shot="win-classic-impulse-response"><figcaption>Impulse response.</figcaption></figure>

| Control | Range | Default | What it does |
|---|---|---|---|
| Gain | −12 to +6 dB | 0 dB | |
| Low Cut | 10 Hz to 20 kHz | 10 Hz | |
| High Cut | 10 Hz to 20 kHz | 20 kHz | |
| Mix | 0 to 1 | 1 | |
| Filter Q | 0.1 to 14 | 0.71 | How sharp the two cuts are |

[Space](#fx-reverb--space) does the same with more control.

## Hardware Insert

A compressor or a tape machine from your rack, in the middle of a track's plug-ins.

**How it works.** At this place in the chain, the track goes out of a pair of outputs of your interface. What comes back on a pair of inputs carries on down the chain. The round trip takes time, and the app moves everything else to match.

<figure data-shot="win-classic-hardware-insert"><figcaption>The Hardware Insert's window, before a unit is chosen.</figcaption></figure>

| Control | What it does |
|---|---|
| Send (to the unit) | The outputs that feed the unit |
| Return (from the unit) | The inputs it comes back on |
| Extra round-trip delay (ms) | Added to what the driver reports, for the converters and the unit itself. From −100 to 2,000 |
| The line under them | The whole delay the app compensates, now |

### Set it up

1. Cable a pair of outputs to the unit and the unit to a pair of inputs. In TotalMix, make sure nothing else goes to those outputs, and that the inputs are not routed back to them.
2. Insert {{+ > Tonkori Built-in > Hardware Insert}}. Choose the send and the return.
3. Set the unit to bypass. Open {{Settings > Latency & Sync}}, measure the round trip through the same path, and type the difference into Extra round-trip delay.
4. Check: play a click on the track and on a second track with no insert, turn one over in polarity. They should cancel.
5. Switch the unit in.

> **Caution** The unit is in the chain only while the song plays. Exports, bounces and freezes are calculated without your interface, so the unit is not in them. Before you export, record the track onto a new one: set the new track's input to the unit's return, and take the Hardware Insert out.

## Plug-ins from other makers

Any AU or VST3 works in a slot. [Plug-ins](#plugins) describes the scan, the library, the process of its own, and Dry/Wet for them all. Their controls are described by their makers.
