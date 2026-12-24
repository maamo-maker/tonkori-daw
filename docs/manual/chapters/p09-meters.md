# Meters

Seven meters. They pass the sound through untouched, bit for bit, so you can leave them in. Put one last in a chain, or anywhere you want to know.

| You want to know | Use |
|---|---|
| Whether a programme meets a delivery standard | [Loudness Check](#fx-meters--loudness-check) |
| Levels, in the scale you are used to | [Level Meter](#fx-meters--level-meter) |
| Whether it survives in mono | [Phase Scope](#fx-meters--phase-scope) |
| What a surround mix is doing around the room | [Surround Meter](#fx-meters--surround-meter) |
| Level by the movement of a needle | [Modulometer](#fx-meters--modulometer) |
| Why an edit clicks, or a waveform sits off centre | [DC Meter](#fx-meters--dc-meter) |
| Whether a file is really 24 bit | [Wordlength Meter](#fx-meters--wordlength-meter) |

## Loudness Check

<div data-fx="meter.loudness"></div>

The measurement a broadcaster or a platform will make, with a verdict.

**How it works.** It measures loudness as ITU-R BS.1770-4 and EBU R 128 describe: the whole programme (integrated), three seconds (short-term), 0.4 seconds (momentary), the range, and the true peak between the samples. It compares them with the standard you choose and says pass or fail. It counts only while the song plays, so one pass from start to end gives the numbers for delivery. The history shows where it was loud. A PPM, a VU and the stereo picture stand beside it. **Save report...** writes the measurement to a text file.

| Standard | Loudness | True peak at most |
|---|---|---|
| EBU R 128 | −23 LUFS ±0.5 | −1 dBTP |
| EBU R 128 S1, short form | −23, short-term at most −18 | −1 |
| ATSC A/85 | −24 LKFS ±2 | −2 |
| ARIB TR-B32, Japan | −24 ±1 | −1 |
| OP-59, Australia | −24 ±1 | −2 |
| Netflix | −27 LKFS ±2 | −2 |
| Apple Music, podcasts | −16 ±1 | −1 |
| Spotify, YouTube | −14 ±1 | −1 |
| Amazon Music | −14 ±1 | −2 |
| Custom | What you set | What you set |

> **Caution** Platforms and broadcasters change their rules. Before you deliver, compare this table with the specification you were sent. Use Custom if it differs.

### Controls

```fx meter.loudness
standard | Standard | Which delivery to judge by
target | Custom target | Used by Custom
tol | Custom tolerance | Used by Custom
maxTp | Custom true-peak limit | Used by Custom
playing | Measure only while playing | Off, it also counts while stopped
ppm | PPM | The scale of the peak programme meter: German, Nordic, British or EBU
vuRef | 0 VU at | The level that reads 0 VU
span | History | How much time the graph shows
units | Show | LUFS, or LU above and below the target
layout | Layout | Which speaker weights to use. Auto follows the channel count
```

### How to use it

1. Put it last on the master. Choose the standard.
2. Press **Reset**. Play the whole programme from its first frame to its last.
3. Read Integrated. If it is 2 LU too loud, lower the master by 2 dB: loudness and level move together.
4. To master for a platform, do not chase the number with a limiter. A quieter master is turned up by some platforms and left alone by others.

<div data-fxpresets="meter.loudness"></div>

## Level Meter

<div data-fx="meter.level"></div>

Bars, in the scale you know.

**How it works.** Each channel has a peak bar and a VU bar, and the difference between them, which is how much the music moves. The scale can also be a PPM, RMS, or K-System, where 0 is a comfortable loudness and the headroom above it is 12, 14 or 20 dB.

### Controls

```fx meter.level
scale | Scale | Peak and VU, one of the PPMs, K-12, K-14, K-20 or RMS
ref | 0 VU at | −18 dBFS is common in Europe, −20 in the United States
peakRel | Peak return | How fast the peak bar falls
hold | Peak hold | How long the highest peak stays marked. At the end of its range, until you reset it
range | Range | How many decibels the scale shows
```

### How to use it

Mix with the average near 0 on K-14 for an album, or K-20 for film and classical music. If the peak and the VU are less than 8 dB apart, little is left of the dynamics.

<div data-fxpresets="meter.level"></div>

## Phase Scope

<div data-fx="meter.phase"></div>

A picture of the stereo sound.

**How it works.** The goniometer draws left against right, turned by 45 degrees. A vertical line is mono. A cloud is stereo. A horizontal line is a sound that vanishes in mono. The correlation bar says it in one number, from +1 to −1.

### Controls

```fx meter.phase
mode | Display | The phase oscilloscope, or a stereo meter with levels by direction
lines | Interpolate | Joins the points with lines. Prettier on slow sounds
a | Left channel | Any channel of the track
b | Right channel | Any other
```

### How to use it

Watch the correlation while you mix. Now and then under 0 is normal. Always under 0 means a microphone is reversed, or a widener went too far.

<div data-fxpresets="meter.phase"></div>

## Surround Meter

<div data-fx="meter.surround"></div>

Levels around the room.

**How it works.** Bars for each speaker, and a picture from above: the further the shape reaches toward a speaker, the louder it is. The loudest reaches the outer ring, and the centre is 40 dB under it. Each layer of speakers, top, ear and bottom, has its own shape. A phase bar follows any two channels.

### Controls

```fx meter.surround
scale | Scale | Peak, RMS or VU
top | Top layer | Shows the height speakers
mid | Ear layer | Shows the main ones
bottom | Bottom layer | Shows the low ones, in 22.2
a | Phase pair A | The first channel of the phase bar
b | Phase pair B | The second channel of the phase bar
```

### How to use it

Put it on the speaker bus. A shape that leans is a balance that leans. Use the phase pair on front left and front height left to see whether they carry the same sound.

## Modulometer

<div data-fx="meter.modulometer"></div>

A needle, as on a tape machine.

**How it works.** It reads a quasi-peak: a peak too short to matter does not move it far. The needle has mass. It accelerates and falls as a real one does, and that movement is easier for the eye to follow over a long day than a bar.

### Controls

```fx meter.modulometer
release | Return | How fast it falls
accel | Acceleration | How heavy the needle is
ref | 0 dB at | The level that reads 0
integ | Integration | How long a peak must last to be read fully
fps | Refresh | Redraws per second
```

### How to use it

Leave it as it is, with 0 dB at −9 dBFS. Keep the loud parts of a classical recording near 0. In the red now and then is what the red is for.

## DC Meter

<div data-fx="meter.dc"></div>

Finds a constant offset, and can remove it.

**How it works.** Sound should swing around zero. Faulty converters and some effects move it to one side, which wastes headroom and clicks at every edit. The meter shows the average of each channel, on a scale that magnifies small values.

### Controls

```fx meter.dc
time | Averaging | Longer is steadier. Since reset is for a whole file
unit | Show as | Percent, dBFS, or steps of 24 or 16 bits
remove | Remove DC (2 Hz filter) | Takes the offset out. The only control among the meters that changes the sound
```

### How to use it

Under 0.01% you can ignore it. If a track shows more, leave the DC Meter first in its chain with Remove DC on, and everything after it is clean.

<div data-fxpresets="meter.dc"></div>

## Wordlength Meter

<div data-fx="meter.wordlength"></div>

Shows the bits a sound really uses.

**How it works.** Each column is a channel and each row a bit. A row that lights is in use. A 24-bit file made from a 16-bit one shows sixteen rows and eight dark ones. Sound that has been processed is finer than any whole number of bits, and shows as floating point.

### Controls

```fx meter.wordlength
window | Window | The last second, the last ten, or since reset
```

### How to use it

- **Check a delivery:** put it after Redither. It should show 16 or 24, and never floating point.
- **Check a track you received:** put it first in the inserts, with every clip gain at 0. If it shows 16, the "24-bit" file is not.

<div data-fxpresets="meter.wordlength"></div>
