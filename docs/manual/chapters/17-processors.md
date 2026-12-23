# Tonkori processors

Tonkori's own mixing, mastering and metering processors began as counterparts to Pyramix's native set and grew from there. They load like any plug-in: from the Plug-ins menu, the **+** slot, **Tonkori Built-in**, and the categories. All of them render in 64-bit float, and every one carries the Tonkori tree.

Their common top strip, presets, key input and Dry/Wet are described in [Plug-ins](#plugins).

## Equalizers

| Processor | What it is |
|---|---|
| Parametric EQ | 4 bands. Band 1 can be a low shelf or a high-pass, band 4 a high shelf or a low-pass, bands 2 and 3 a bell or a notch |
| Graphic EQ | 10 octave bands, 31.5 Hz to 16 kHz, ±24 dB |
| Precision EQ | 5 bands, each a bell, shelf, high-pass or low-pass (6 to 48 dB per octave), notch or band-pass. Q from 0.1 to 100 |
| Dynamic EQ | 4 bands, bell or shelf. Each has a fixed gain and a part that moves only while the band is loud |
| Passive EQ | Tonkori's model of a passive equalizer's published behaviour |
| Match EQ | Shapes one sound toward the spectrum of another |

The curves are **analog-matched**. The usual bilinear design squeezes everything near the top of the band: a 16 kHz bell at 44.1 kHz comes out 6 dB wrong. Here each band follows the analog curve to 20 kHz at any sample rate, within 0.4 dB in that worst case.

Drag a band's dot on the curve for frequency and gain. Right-drag, or use the wheel, for Q. Double-click a dot to switch its band off. Bands glide when moved and fade when switched, and the spectrum is drawn behind.

## Dynamics

| Processor | What it is |
|---|---|
| Dynamics | Gate, expander, two compressors and a limiter on one curve, a de-esser, peak or RMS, link, look-ahead, a key EQ with listen, auto gain |
| Compressor | Key input, look-ahead, automatic make-up, parallel mix |
| Limiter | True peak, look-ahead, and the loudness of its output |
| Multiband Dynamics | Four bands on a split that sums back flat |
| Transient Shaper | Reads the music, not its level, with a three-second trace of the gain it applies |
| De-esser | The same, for sibilance |
| Bridge Compressor | A diode-bridge design |
| Valve Limiter | Variable-mu, six time constants, mid-side |
| Opto Leveler | A light-cell leveller |

The last three, with the Passive EQ and Desk, are Tonkori's own models of published behaviour. Their sources and the decisions taken are in the repository's `docs/RESEARCH-VINTAGE.md`.

## Strips

| Processor | What it is |
|---|---|
| Channel Strip | A 5-band EQ before or after the dynamics. A compressor or an upward "de-compressor". An expander or an upward expander. The key comes from the track or a key input |
| Bus Strip | The same EQ and a look-ahead brick-wall limiter with true-peak detection and a program-dependent release. Its delay is reported to the session |
| Desk | A console channel: filters, four-band EQ, compressor, gate or expander |

## Mastering

| Processor | What it is |
|---|---|
| Master Shaper | The last stage of a master: program-dependent compression that keeps the attacks, lifts low-level detail, and has three release behaviours (Smooth, Lively, Manual), M/S width, linked trims, and Sub for 5.1 |
| Imager | Stereo width by band |
| Exciter | Harmonics by band |
| MS Encoder | Left and right to mid and side, with polarity, level and pan per input, or back again with width. Listen to Mid or Side |
| Redither | Word-length reduction to 24, 20, 18, 16, 14, 12 or 8 bits, with TPDF dither and noise shaping (gentle, moderate, strong) and auto-black. It shows the noise curve |

The same redither makes the 24-bit and 16-bit files of {{File > Export > Export Mix...}}, so an export is bit-identical to what the Redither plays.

## Time and space

| Processor | What it is |
|---|---|
| Delay | Delay, echo, comb filter or all-pass. Time in ms, metres or samples, or a note value at the session tempo. Feedback with damping. Sample-exact, for alignment |
| Echo | In time or to the tempo, ping-pong, filtered repeats, digital or tape |
| Flanger | Sine or triangle sweep, feedback of either polarity, stereo phase, tempo sync, through-zero |
| Spot Aligner | Places a spot microphone in the main pair's picture. Each capsule gets the delay and level it would have heard the source with |
| Reverb | An algorithmic reverb of 16 delay lines, whose decay is set separately for lows, mids and highs |
| Space | A convolution reverb with no latency |
| Binaural | Plays a speaker layout on headphones |

**Spot Aligner** takes the pair's spacing, angle and pattern, and the spot's position on a stage map. **Learn** measures it for you: put the main pair on the key input, play 6 seconds, and the delays are measured from the recording to a fraction of a sample. {{Track > Compute Spot Mic Positions...}} works them out from a clap.

Reverb and Space have a section of their own in [Microphones, preamps and originals](#collections).

## Meters and generators

The meters (Loudness Check, Level Meter, Phase Scope, Surround Meter, Modulometer, DC Meter, Wordlength Meter) are described in [Metering and loudness](#metering).

| Processor | What it is |
|---|---|
| Tone | An alignment sine (1 kHz at −18 or −20 dBFS), an EBU stereo ident, left or right only, opposite polarity |
| Generator | Sine, band-limited pulse of any width, triangle, sawtooth, DC, white and pink noise, a log sweep, and LTC timecode locked to the timeline |

The Generator's LTC runs at 24, 25, 29.97 drop and non-drop and 30 fps, and follows the session's timecode.

## Try it

1. Insert **Precision EQ** on a track. Drag a band's dot, then right-drag it to change its Q.
2. Insert **Compressor** after it. In the bar at the bottom of its window, choose another track as the key input.
3. Insert **Loudness Check** on the master, choose EBU R128, and play the whole song.
