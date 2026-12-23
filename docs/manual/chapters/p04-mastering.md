# Mastering

Six processors for the end of the chain. A common order: Precision or Dynamic EQ, Multiband, Exciter, Imager, Master Shaper, Limiter, Redither, and Loudness Check after everything.

| You want to | Use |
|---|---|
| Punch and density without losing the hits | [Master Shaper](#fx-mastering--master-shaper) |
| Control the bottom without touching the top | [Multiband Dynamics](#fx-mastering--multiband-dynamics) |
| Narrow the bass and open the top | [Imager](#fx-mastering--imager) |
| Bring a dull region forward with harmonics | [Exciter](#fx-mastering--exciter) |
| Equalizer and limiter in one, on a bus | [Bus Strip](#fx-mastering--bus-strip) |
| Make a 16-bit file properly | [Redither](#fx-mastering--redither) |

The brick wall is the [Limiter](#fx-dynamics--limiter), in Dynamics.

**The four bands.** Multiband Dynamics, Imager and Exciter split the sound the same way: three crossovers at 24 dB per octave. The bands add back to a flat response, so a plug-in with nothing set changes nothing in level. Drag a crossover on the display, or type it.

## Master Shaper

<div data-fx="master.shaper"></div>

The last stage of a master. It lets the attacks through, thickens what is between them, and lifts quiet detail a little.

**How it works.** A compressor with a soft curve follows the loudness, not the peaks. Its release depends on the music: quick after a short burst, up to two and a half seconds when the reduction lasts. At high amounts, sound far below the threshold is lifted by up to 3 dB. The display shows the action growing from the middle line. Double-click it to change its scale between 6 and 12 dB.

### Controls

```fx master.shaper
drive | Input | How hard you go in
velocity | Velocity | How fast it breathes: higher is quicker and more alive
mode | Release | Smooth for most music; Lively reacts faster, for dance and hip-hop; Manual keeps one release time, set by Velocity
wideOn | Wide | Switches the width control in
wide | Width | Below 0 narrows, above 0 widens. In 5.1 it works on the front pair and the rear pair
amount | Amount | How much it does. 20 to 40 is a master, 70 is an effect
trim | Output | Used when the link is off
link | Link input and output | The output goes down as the input goes up, so you hear what it does and not that it is louder
sub | Include the LFE | In 5.1, lets the LFE take part
```

### How to use it

Keep the link on. Raise Input until the display moves 2 to 3 dB on the loud parts, then turn Velocity until it moves with the song. Compare with Bypass: the level is already matched.

<div data-fxpresets="master.shaper"></div>

## Multiband Dynamics

<div data-fx="master.multiband"></div>

A compressor in four bands.

**How it works.** Each band has its own threshold, ratio and gain. They share an attack and a release, but each keeps time with what it carries: the low band takes twice the attack and 1.6 times the release you set, the top band about half and four fifths. So one setting suits the whole spectrum. All the thresholds start at 0 dB: until you lower one, that band does nothing.

### Controls

```fx master.multiband
x1 | Low crossover | Between Low and Low-mid
x2 | Mid crossover | Between Low-mid and High-mid
x3 | High crossover | Between High-mid and High
t? | Threshold | One for each band
r? | Ratio | One for each band
g? | Gain | One for each band. With no compression it is a gentle four-band equalizer
attack | Attack | For the middle of the spectrum; the bands scale it
release | Release | For the middle of the spectrum; the bands scale it
knee | Knee | How gradually every band begins
mix | Mix | The dry side has the same phase as the wet, so they mix without combing
```

### How to use it

- **A bass that comes and goes:** only the Low band, threshold until it moves 3 dB, ratio 2.5.
- **Harsh choruses:** only High-mid, ratio 2, 2 dB.
- If all four bands work all the time, go back to the mix, or use one Compressor.

<div data-fxpresets="master.multiband"></div>

## Imager

<div data-fx="master.imager"></div>

Stereo width in four bands.

**How it works.** In each band the difference between left and right is made larger or smaller. The sum is never touched, so a mono listener hears exactly the same as before. Beside each band is its correlation: +1 is mono, 0 is wide, and under 0 the band disappears in mono.

### Controls

```fx master.imager
x1 | Low crossover | Where Low ends and Low-mid begins
x2 | Mid crossover | Where Low-mid ends and High-mid begins
x3 | High crossover | Where High-mid ends and High begins
w? | Width | One for each band. 0% is mono, 100% as it was, 200% twice as wide
```

### How to use it

Set Low to 0% with its crossover near 120 Hz: the bass gets firmer. Open High to 120 or 130%. Watch the correlation, and press mono in the monitor section to check.

<div data-fxpresets="master.imager"></div>

## Exciter

<div data-fx="master.exciter"></div>

Adds harmonics in four bands.

**How it works.** Each band goes through a curve that adds harmonics, and only what was added is mixed back in. **Warm** adds even harmonics, which sit on the note and its octave. **Tape** adds odd ones, which are firmer. **Tube** adds both. It all runs at four times the sample rate, so nothing folds back as noise.

### Controls

```fx master.exciter
x1 | Low crossover | Where Low ends and Low-mid begins
x2 | Mid crossover | Where Low-mid ends and High-mid begins
x3 | High crossover | Where High-mid ends and High begins
a? | Amount | One for each band. 0 leaves the band alone
char | Character | Warm, Tape or Tube
```

### How to use it

- **Air:** High 20, Warm.
- **A bass that vanishes on a phone:** Low 30 and Low-mid 15, Tape.
- Bypass often. The ear gets used to it in seconds, and too much tires.

<div data-fxpresets="master.exciter"></div>

## Bus Strip

<div data-fx="strip.bus"></div>

The five-band equalizer of the Channel Strip and a look-ahead brick-wall limiter, for a group or a stem.

**How it works.** The limiter knows what is coming by the anticipation time. Its release has two speeds: Release for short overs, and longer as limiting goes on, over the Velocity time. With the limiter off, the sound keeps the same delay, so buses stay aligned when you switch it.

### Controls

```fx strip.bus
b*.on | Band on | High-pass and low-pass start off
b*.type | Shape | Shelf or bell, for the low and the high band
b*.freq | Frequency | The centre of a bell, or the turning point of a shelf or filter
b*.gain | Gain | How much the band adds or takes away. Pass filters do not use it
b*.q | Q | How narrow the band is, up to 100
b*.slope | Slope | For the pass filters
eq.pre | EQ before dynamics | Off, the equalizer comes after the limiter and peaks can pass it again
l.on | Limiter on | Switches the limiter in. The delay stays either way
l.thr | Limiter threshold | Also its ceiling
l.rel | Release | How fast the gain returns after a short peak
l.tp | True peak | Reads the peaks between the samples
l.vel | Velocity | How long limiting must last before the release slows
l.off | Release offset | How long it waits before it releases
l.curve | Release curve | Under 1 begins quickly and ends slowly; above 1 the reverse
l.ant | Anticipation | How far ahead it looks. Longer is smoother
```

### How to use it

On a drum group: low shelf +1.5 dB, limiter at −3 with Release 60 ms. On a stem for delivery: limiter at −1, true peak on.

<div data-fxpresets="strip.bus"></div>

## Redither

<div data-fx="util.redither"></div>

Reduces the word length for delivery, properly. Always last.

**How it works.** Cutting a 64-bit sound to 16 bits leaves an error that follows the music: a rough edge on quiet tails. Dither, a very small noise, breaks that link, and what is left is a steady hiss far below the music. Noise shaping moves that hiss above 10 kHz, away from the 2 to 5 kHz where the ear is most sensitive. The display shows the noise that will be left. The export window uses the same process, so what you check here is what you get.

### Controls

```fx util.redither
bits | Word length | What the file will hold: 16 for CD, 24 for most deliveries
shape | Dither | Flat is right when the file will be processed again. The shaped ones are for a final file
black | Auto-black (silence stays silent) | Digital silence stays at zero instead of becoming hiss
```

### How to use it

Put it after the limiter. For a CD: 16 bit, shaped. For a 24-bit master: 24 bit, flat. Do not dither twice: if you use it here, choose no dither in the export window.

<div data-fxpresets="util.redither"></div>
