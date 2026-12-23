# Equalizers

Seven equalizers, each for a different job. Reach for the Parametric first. Use the Precision for surgery, the Passive for colour, the Dynamic when a problem comes and goes, and Match when you have a sound to aim at.

| You want to | Use |
|---|---|
| Shape a track | [Parametric EQ](#fx-eq--parametric-eq) |
| Take out one ringing tone, or build a steep filter | [Precision EQ](#fx-eq--precision-eq) |
| Push broad regions quickly, or tune a monitor feed | [Graphic EQ](#fx-eq--graphic-eq) |
| Add weight and air with one hand on each | [Passive EQ](#fx-eq--passive-eq) |
| Turn a region down only while it is too loud | [Dynamic EQ](#fx-eq--dynamic-eq) |
| Give a sound the balance of another | [Match EQ](#fx-eq--match-eq) |
| Work as on a console | [Desk EQ](#fx-eq--desk-eq) |

**What they share.** All run in 64-bit. The filters are matched to their analogue shapes all the way up to the top of the band, so a boost at 16 kHz is as wide at 44.1 kHz as at 96. Frequency and Q glide when they move and a band crossfades when it is switched, so nothing clicks. None of them delays the sound, except where noted. The common header, with bypass, input and output gain and presets, is in [Tonkori processors](#processors--the-header).

## Parametric EQ

<div data-fx="eq.parametric"></div>

The everyday equalizer: four bands over a live spectrum. The outer two can be a bell, a shelf or a pass filter.

**How it works.** The four bands run one after the other. Above them, the curve is the sum of what they do, drawn over the spectrum of the sound leaving the plug-in. Each band has a node in its own colour on the curve:

- drag a node to set its frequency and gain;
- scroll over it, or drag it sideways with the right button, to change its Q;
- double-click it to switch the band off or on.

### Controls

```fx eq.parametric
b*.on | Band on | Switches the band in or out, with a crossfade. A band that is off is not in the path
b1.type | Band 1 shape | Bell, low shelf, or a high-pass filter to clear what is under the sound
b2.type | Band 2 shape | Bell, or a notch that takes one frequency out completely
b3.type | Band 3 shape | Bell or notch
b4.type | Band 4 shape | Bell, high shelf, or a low-pass filter
b*.freq | Frequency | The centre of a bell or notch, the turning point of a shelf, or the corner of a filter
b*.gain | Gain | How much the band adds or takes away. Pass filters and notches do not use it
b*.q | Q | How narrow the band is. 0.7 is broad and musical, 3 is a region, 10 and more is a single tone. On a shelf, above 0.7 adds a bump at the corner
b*.slope | Slope | For the pass filters: how steeply they fall
```

### How to use it

1. Switch band 1 to High-pass and raise it until the sound thins, then come back a little.
2. To find a problem, give band 2 or 3 a Q of 4 and +10 dB, and sweep. Where it is worst, turn the gain down to −3 or −4 dB and widen the Q.
3. Use band 4 as a high shelf near 8 kHz for air. Two decibels is often enough.
4. Match the level with the output gain, then compare with Bypass.

<div data-fxpresets="eq.parametric"></div>

## Graphic EQ

<div data-fx="eq.graphic"></div>

Ten faders, one for each octave.

**How it works.** Each fader is a bell one octave wide (Q 1.41) at a fixed frequency: 31.5, 63, 125, 250, 500 Hz, 1, 2, 4, 8 and 16 kHz. Neighbouring bells overlap, so the curve above the faders shows what they add up to, which is more than any one fader says.

### Controls

```fx eq.graphic
g*.on | Band on | Whether the band is in
g*.gain | Fader | The gain at that frequency. Double-click for 0 dB
```

### How to use it

Move few faders, by small amounts, and look at the curve. Two neighbours at +4 dB make a hump of more than +5. It suits broad work: a loudspeaker feed, a telephone effect, a quick balance on a reference. For one narrow problem, use the Parametric or the Precision.

<div data-fxpresets="eq.graphic"></div>

## Precision EQ

<div data-fx="eq.precision"></div>

Five bands, each of any shape, with a Q up to 100. For surgery, for mastering and for measured curves.

**How it works.** Every band can be a bell, a low or high shelf, a high-pass, a low-pass, a notch or a band-pass. At Q 100 a bell at 1 kHz is 10 Hz wide. The pass filters go to 48 dB per octave.

### Controls

```fx eq.precision
b*.on | Band on | Switches the band in or out. Band 1, the high-pass, starts off
b*.type | Shape | Bell, Low shelf, High shelf, High-pass, Low-pass, Notch or Band-pass. Band-pass leaves only that region: use it to hear what is there
b*.freq | Frequency | 10 Hz to 40 kHz. Above half the sample rate it has no effect
b*.gain | Gain | For bells and shelves
b*.q | Q | 0.1 is wider than the whole spectrum; 100 is one tone
b*.slope | Slope | For the pass filters
```

### How to use it

- **Hum:** a notch at 60 Hz (50 in Europe) with Q 30, then at 120 and 180. Use the smallest number that works.
- **A ring in a snare:** a bell, Q 15, −6 dB, swept until the ring goes.
- **A subsonic filter for vinyl:** high-pass, 20 Hz, 24 dB per octave.
- **To hear a region alone:** set a band to Band-pass, listen, then put it back.

> **Caution** Very steep and very narrow filters ring. If a cut makes a note hang on, lower the Q or the slope.

<div data-fxpresets="eq.precision"></div>

## Passive EQ

<div data-fx="eq.passive"></div>

A tone control on the scale of a studio: big, smooth, and hard to make ugly. Its figures come from the published behaviour of passive program equalizers of the 1950s. No circuit, name or panel is copied.

**How it works.** Three parts that overlap.

- **Low end:** a shelf boost of up to 13.5 dB and a shelf cut of up to 17.5 dB at the same marked frequency. The cut turns twice as high as the boost. So turning both up does not cancel: it lifts the bottom and leaves a dip just above it. This is the sound the type is known for.
- **High peak:** a bell of up to 18 dB at one of seven frequencies, from sharp to broad.
- **High cut:** a shelf that softens the top by up to 16 dB.

After them comes a make-up stage with a little second harmonic. The knobs are marked 0 to 10, not in decibels, as on the hardware: listen, do not read.

### Controls

```fx eq.passive
lowFreq | Low frequency | Where the low boost and the low cut work
lowBoost | Low boost | 10 is +13.5 dB
lowAtten | Low atten | 10 is −17.5 dB. Together with the boost it tightens the bottom
highFreq | High frequency | The centre of the high peak
highBoost | High boost | 10 is +18 dB at the sharpest bandwidth
bandwidth | Bandwidth | 0 is sharp, 10 is broad
attenFreq | Atten frequency | Where the high cut begins
highAtten | High atten | 10 is −16 dB
color | Color | How much of the make-up stage's harmonics is heard. At 0 it is a clean equalizer
```

### How to use it

- **Kick or bass:** 60 Hz, boost 4, atten 3. More weight, less mud.
- **Vocal:** 10 or 12 kHz, boost 3, bandwidth 7. Air without edge. Add a De-esser after it.
- **Mix bus:** 30 Hz boost 2, 16 kHz boost 2 at bandwidth 8, Color 50. Move in half steps.

<div data-fxpresets="eq.passive"></div>

## Dynamic EQ

<div data-fx="eq.dynamic"></div>

Four bands. Each has a fixed gain, like any equalizer, and a part that moves only while its own region is too loud.

**How it works.** Each band listens to its own part of the spectrum. While that part is over the threshold, the band moves by three quarters of a decibel for each decibel over, up to the amount you set. A negative amount holds a region down. A positive one pushes it up when it is played harder. When the region is quiet the moving part is at zero. A band at rest is not in the path at all.

### Controls

```fx eq.dynamic
on? | Band on | Switches the band in or out
type? | Shape | Bell, Low shelf or High shelf. A low shelf listens to everything under its corner
f? | Frequency | The centre or the corner
q? | Q | The width of a bell, for the change and for the listening
g? | Gain | The fixed part: always there
t? | Threshold | The level in this band above which the moving part starts
d? | Dynamic | The furthest the band may move, down or up
attack | Attack | How fast every band moves in
release | Release | How fast every band returns
```

### How to use it

- **A boomy note in a bass:** a bell on the note, Q 2, Gain 0, Dynamic −6. Lower the threshold until only that note is touched.
- **A voice that gets hard when it is loud:** 3 kHz, Q 1.5, Dynamic −4, attack 5 ms, release 120 ms.
- **Cymbals in overheads:** a high shelf at 7 kHz, Dynamic −4.
- **Make room for a vocal:** gentle negative Dynamic at 2 to 4 kHz on the music bus.

It is slower to set than a fixed cut and more natural when it is right, because the sound is untouched the rest of the time.

<div data-fxpresets="eq.dynamic"></div>

## Match EQ

<div data-fx="eq.match"></div>

Gives a sound the tonal balance of a reference: a master you admire, another take, the other microphone.

**How it works.** It takes two long spectra. The **reference** comes from a file, or from what arrives at the key input. The **source** is what passes through. The correction is the reference minus the source, smoothed, kept within a range, and centred so that it changes the colour and not the level. It is applied by a minimum-phase filter with no delay. A new curve fades in over 30 ms, so you can turn the knobs while it plays. With nothing to correct, the plug-in is not in the path.

The top display lays the two spectra over each other. The bottom one shows the correction around its zero line.

### Controls

```fx eq.match
amount | Amount | How much of the correction is applied. 50% is often better than 100%
smooth | Smoothing | How fine the curve is, in octaves. One third follows the character; one twelfth follows every bump, which is too much for music; one octave gives a broad tilt
range | Range | The most the curve may add or take away. It bends towards this limit and never passes it
low | From | Below this frequency nothing is corrected
high | To | Above this frequency nothing is corrected
```

The buttons:

| Button | What it does |
|---|---|
| Hear the source | Starts listening to what passes through. Play the busiest part of the song, then press it again |
| Hear the reference (key input) | Starts listening to the key input. Send the reference track there first |
| Reference from a file... | Reads the reference from an audio file, up to its first twenty minutes. You can also drop one on the window |

### How to use it

1. Put it on the mix. Drop in a reference of the same style.
2. Press Hear the source and play the loudest chorus. Press it again.
3. Set Smoothing to about half an octave and Amount to 50%.
4. Set From near 40 Hz and To near 15 kHz: the ends of a spectrum depend on the master, not on the balance.
5. Compare at the same loudness.

> **Note** A match copies a balance, not an arrangement. If the reference has a bass drum and your song has none, limit the range at the bottom.

<div data-fxpresets="eq.match"></div>

## Desk EQ

<div data-fx="strip.deskEq"></div>

The equalizer of the [Desk](#fx-strips--desk) on its own, as the Classic Console puts it on each channel: two filters and four bands, whose outer bands are shelves or bells.

**How it works.** The ranges and the ±15 dB come from the published figures of large consoles of the late 1970s. The bands overlap on purpose. The two middle bands have a Q from 0.5 to 3: broad to moderate, made for balance and not for surgery.

### Controls

```fx strip.deskEq
hp | High-pass | Clears the bottom. Fully left it is off
lp | Low-pass | Softens the top. Fully right it is off
lfFreq | Low frequency | Where the low band turns
lfGain | Low gain | Up to 15 dB either way
lfBell | Low bell | Makes the low band a bell instead of a shelf: for one drum note instead of the whole bottom
lmFreq | Low-mid frequency | The centre of the low-mid bell
lmGain | Low-mid gain | Up to 15 dB either way. The place to take mud out
lmQ | Low-mid Q | 0.5 broad, 3 narrow
hmFreq | High-mid frequency | The centre of the high-mid bell
hmGain | High-mid gain | Up to 15 dB either way. Presence, and harshness
hmQ | High-mid Q | 0.5 broad, 3 narrow
hfFreq | High frequency | Where the high band turns
hfGain | High gain | Up to 15 dB either way
hfBell | High bell | Makes the high band a bell
```

### How to use it

Work as on a console: filters first, then one move with each band, all while the mix plays. If a band is past 8 dB, ask whether the microphone or the sound is wrong.

<div data-fxpresets="strip.deskEq"></div>
