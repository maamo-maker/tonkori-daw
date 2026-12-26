# Stereo and space

Tools for width, for microphones placed around a main pair, and for hearing speakers on headphones.

## MS Encoder

<div data-fx="spatial.ms"></div>

Turns left and right into middle and sides, and back.

**How it works.** The middle is what both sides share. The sides are what differs. **Encode** puts the middle on the left channel and the sides on the right, so any plug-in after it that works on each channel alone can treat them apart. **Decode** turns them back, exactly. Each input has its own polarity, level and pan. In Decode, Side level is the width.

### Controls

```fx spatial.ms
mode | Mode | Encode L/R to M/S, or Decode M/S to L/R
l.phase | Left polarity | Turns the left input over
l.level | Left level | Makes up for a pair that was recorded unevenly
l.pan | Left pan | Where the left input is placed before encoding
r.phase | Right polarity | Turns the right input over
r.level | Right level | As Left level, for the other side
r.pan | Right pan | Where the right input is placed before encoding
mid | Mid level | The middle's level
side | Side level (width) | Down narrows, up widens. −48 is mono
solo | Listen | Both, the middle alone, or the sides alone
```

### How to use it

- **Equalize the sides only:** MS Encoder (Encode), an equalizer on the right channel, MS Encoder (Decode).
- **Record with an MS pair:** the forward microphone on the left channel, the figure-8 on the right, then Decode. Set the width afterwards with Side level.
- **Hear what mono will lose:** Listen, Side only.

<div data-fxpresets="spatial.ms"></div>

## Spot Aligner

<div data-fx="spatial.spot"></div>

Places a close microphone inside the picture that the main pair made.

**How it works.** In a concert recording the main pair hears a soloist late, and from one direction. The close microphone hears it early and in the middle, so mixing it in pulls the soloist forward and smears the hall. Spot Aligner works out, for each capsule of the main pair, the delay and the level it would have heard from the spot's position, and gives that to the spot. The spot then adds clarity without moving anything.

You can type or drag the position. Or press **Learn from the recording**: with the main pair on the key input, it listens for six seconds, measures the delays from the recording itself, and places the spot.

### Controls

```fx spatial.spot
spacing | Pair spacing | The distance between the main pair's capsules. 0 for a coincident pair
angle | Pair angle | The angle between them
pattern | Pair pattern | Their directivity. You can also choose the microphone by name
x | Spot left / right | Where the spot is, from the centre
y | Spot distance in front | How far in front of the pair
z | Height difference | Below the pair is negative
src | Spot to source | How close the spot was to the instrument
input | Spot input | Mono, one side, or a stereo spot
width | Stereo spot width | The distance between a stereo spot's microphones
level | Spot level | How much of it you add
trim | Delay trim | Moves it by hand. A few milliseconds late hides a spot; early shows it
polarity | Polarity | Turns the spot over, if its microphone or cable was reversed
delayOn | Delay | Compares with and without
levelOn | Level difference | Compares with and without
temp | Temperature | The hall's, because it sets the speed of sound
```

### How to use it

1. Put it on the spot track, and send the main pair to its key input.
2. Choose the pair from **Main pair preset** (its spacing, angle and pattern), or type them. **Directivity preset** sets the pattern from a microphone's data sheet.
3. Find a passage where the instrument is clear in both. Press Learn from the recording and play it.
4. Turn Spot level down to nothing, and up again until you miss it when it is gone.

<div data-fxpresets="spatial.spot"></div>

## Tonkori Immersive Binaural

<div data-fx="immersive.binaural"></div>

Speakers on headphones. Each speaker of a layout is heard from its own direction.

**How it works.** Every channel goes through the pair of filters a head gives a sound from that speaker's place (an HRTF). The app ships a set measured on a dummy head by TH Köln. You can import one of your own ears as a SOFA file. The result is on channels 1 and 2. It adds 128 samples of delay, which the app makes up for. **Room** adds reflections, which help the sound leave the head.

### Controls

```fx immersive.binaural
room | Room | How loud the room is. At −60 it is off
roomDecay | Room decay | How long it rings. Longer sounds further
lfe | LFE in the ears | The low effects channel. −60 leaves it out, as the delivery renderers do
```

The window also has:

| Control | What it does |
|---|---|
| HRTF set | The shipped head, or one you imported |
| Import Personal HRTF... | Adds a SOFA file to the list |
| Speakers | The layout. Auto follows the channel count. Choose one if the count could mean two layouts |
| Output | The ears' level. A full-level mix can come out about 10 dB hot, because both speakers of a pair reach each ear, so the presets bring it down |

### How to use it

Put it last on the speaker bus, or use the headphone button in the [immersive monitor section](#menu-window). Set Room between −30 and −20 for an ordinary control room. Judge balance and movement here, and tone on loudspeakers.

<div data-fxpresets="immersive.binaural"></div>
