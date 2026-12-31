# Dynamics

Nine processors that change level over time. Two are clean tools with every control. Three are characters from the history of recording. The others each do one thing.

| You want to | Use |
|---|---|
| Even out a track without hearing it | [Compressor](#fx-dynamics--compressor) |
| Stop peaks, or make a master louder | [Limiter](#fx-dynamics--limiter) |
| Gate, expand, compress and limit in one curve | [Dynamics](#fx-dynamics--dynamics) |
| Thicken a drum bus | [Bridge Compressor](#fx-dynamics--bridge-compressor) |
| Hold a mix together slowly | [Valve Limiter](#fx-dynamics--valve-limiter) |
| Level a voice with two knobs | [Opto Leveler](#fx-dynamics--opto-leveler) |
| Change the hit of a drum, not its level | [Transient Shaper](#fx-dynamics--transient-shaper) |
| Make a hit land harder, with a second blow behind it | [Squilla](#fx-dynamics--squilla) |
| Soften an S | [De-esser](#fx-dynamics--de-esser) |
| Work as on a console | [Desk Dynamics](#fx-dynamics--desk-dynamics) |

**Words used here.** The **threshold** is the level where the processor starts to act. The **ratio** says how much: at 4 : 1, a sound 4 dB over the threshold comes out 1 dB over. The **knee** is how gradually it begins. **Attack** is how fast the gain comes down, **release** how fast it comes back. The **key** is the sound the processor listens to, which can be another track.

## Compressor

<div data-fx="dyn.compressor"></div>

A transparent compressor. It adds no colour of its own.

**How it works.** The key is the track itself, or another track on the key input. It is high-passed if you ask, then read as RMS or as peak. The curve gives the gain, the attack and release shape it, and the look-ahead delays the sound so the gain can be there before a peak. Automatic make-up gives back half of what a full-scale signal would lose. The display shows the curve with the level moving on it.

### Controls

```fx dyn.compressor
thr | Threshold | Where compression starts
ratio | Ratio | 2 is gentle, 4 is firm, 10 and more is limiting
knee | Knee | How many decibels the change of slope is spread over. 0 is hard
attack | Attack | Slow lets the start of each note through; fast holds it
release | Release | Too fast and the sound pumps or distorts in the bass; too slow and it never comes back
autoRel | Auto release | Returns at the set time after one peak, and up to five times slower after a long loud passage
look | Look-ahead | Hears the peak before it arrives. Adds this much delay, which the app makes up for
det | Detector | RMS follows loudness; Peak follows the waveform. A sine reads the same on both
link | Stereo link | At 100% both sides get the same gain and the picture stays still. At 0% each side works alone
keyHp | Key high-pass | Keeps the bass from driving the compression. It filters only what is listened to
keyExt | External key | Listens to the key input instead of the track
keyListen | Listen to key | Plays the key, so you can set the filter. Turn it off again
makeup | Make-up | Gain after the compression
autoMakeup | Auto make-up | Makes up half of the loss automatically, on top of the knob
mix | Mix | 100% is all compressed. Less mixes the dry sound in: parallel compression
```

### How to use it

- **A lead vocal:** ratio 3, knee 10, attack 8 ms, Auto release, key high-pass 90 Hz. Lower the threshold for 3 to 6 dB on the loud words.
- **A drum bus in parallel:** ratio 10, attack 1 ms, release 80 ms, threshold low, Mix 30%.
- **Duck music under a voice:** put it on the music, send the voice to its key input, External key on, ratio 4, attack 20 ms, release 400 ms.
- **To choose the attack:** start at 50 ms and shorten it until the sound loses its front, then go back a little.

<div data-fxpresets="dyn.compressor"></div>

## Limiter

<div data-fx="dyn.limiter"></div>

Holds the sound under a ceiling, between the samples too. It ends a master, or protects a bus.

**How it works.** For each sample, it works out the gain that keeps the true peak under the ceiling. It takes the lowest of those gains over the look-ahead, and averages them over the same length. By the time a peak leaves the delay the gain has reached what it needs, so nothing overshoots, by construction. The release is quick after one peak and slower while the limiting goes on. The window also measures the loudness of what leaves.

### Controls

```fx dyn.limiter
gain | Gain | How hard you push into the ceiling. This is what makes it louder
ceiling | Ceiling | The highest true peak that can leave. −1 dBTP suits streaming, −2 suits broadcast
look | Look-ahead | Longer is smoother; shorter is punchier and can be heard to work. It is the plug-in's delay
release | Release | How fast the gain returns
tp | True peak | On, it reads the peaks between the samples. Off, only the samples: up to a decibel or two louder, and it can clip a converter
```

### How to use it

1. Put it last on the master, before Redither.
2. Set the ceiling for the delivery.
3. Raise Gain until the loudness reads what you want. Watch the reduction: 2 to 3 dB on the loudest hits is clean, 6 dB is a sound.
4. Turn Gain back to 0 and match the level by ear before you decide that it is better.

<div data-fxpresets="dyn.limiter"></div>

## Dynamics

<div data-fx="dyn.dynamics"></div>

A gate, an expander, two compressors and a limiter on one curve, and a de-esser. For complete control of a difficult source.

**How it works.** All five stages are drawn as one line on the display: what comes in along the bottom, what goes out up the side. From the quietest up, the gate closes the sound, the expander pushes it down, compressor 1 begins, compressor 2 takes over higher up, and the limiter ends it. Because they share one detector and one attack and release, they never fight each other. The de-esser follows on its own band.

### Controls

```fx dyn.dynamics
ref | Reference level | The level that reads as 0 dB on the curve. Set it to your working level and every threshold follows
g.on | Gate on | Closes the sound under its threshold
g.thr | Gate threshold | Below this level the gate closes
g.range | Gate range | How far it closes. −10 is a gentle dip; −90 is silence
g.hold | Gate hold | Stays open this long after the sound falls
g.att | Gate attack | How fast it opens
g.rel | Gate release | How fast it closes
e.on | Expander on | Makes quiet sounds quieter, gradually. More natural than a gate on speech
e.thr | Expander threshold | Below this level the expander starts to push down
e.ratio | Expander ratio | At 2 : 1, a sound 5 dB under the threshold comes out 10 dB under
c1.on | Compressor 1 on | The main compressor
c1.thr | Compressor 1 threshold | Where the first slope begins. Set it on the body of the sound
c1.ratio | Compressor 1 ratio | The first slope. Low, from 1.5 to 3, does most of the work unnoticed
c2.on | Compressor 2 on | A second, steeper slope above the first
c2.thr | Compressor 2 threshold | Set it above compressor 1's
c2.ratio | Compressor 2 ratio | The second slope. Higher than the first, for the loud moments
l.on | Limiter on | Holds everything above its threshold
l.thr | Limiter threshold | Nothing goes much above this. For a true ceiling, end the chain with the Limiter
knee | Knee | How rounded every corner of the curve is
det | Detector | Peak or RMS, for the compressors and the limiter
rms | RMS window | How long the RMS average is
link | Channel link | 100% moves every channel together
delay | Look-ahead delay | Lets the gain move before the sound arrives
att | Attack | For the compressors and the limiter
rel | Release | For the compressors and the limiter
hold | Hold | Waits this long before releasing. Stops the gain rippling on low notes
auto | Auto gain | Keeps the output as loud as the input, so you judge the sound and not the level
sc.src | Key source | This track, or the key input
sc.eq | Key EQ on | Filters what is listened to
sc.type | Key EQ type | Bell, High-pass, Low-pass or Band-pass
sc.freq | Key EQ frequency | Where the key filter works
sc.gain | Key EQ gain | For the bell: raises the region you want it to react to
sc.q | Key EQ Q | How narrow the bell or band-pass is
sc.listen | Listen to key | Plays the filtered key
ds.on | De-esser on | Switches the de-esser in, after the curve
ds.freq | De-esser frequency | Where the S begins
ds.thr | De-esser threshold | How loud the S band must be before it is turned down
ds.range | De-esser range | The most it takes off
ds.mode | De-esser mode | Split band lowers only the top; Wide band lowers the whole voice for a moment
ds.listen | Listen to sibilance | Plays only what the de-esser hears
```

### How to use it

- **A noisy interview:** Expander at −45 dB, ratio 2; Compressor 1 at −20, ratio 2.5; Auto gain on; De-esser on.
- **A tom track:** Gate at −35 dB, range −25, hold 60 ms, release 200 ms. Turn the Key EQ to Low-pass at 200 Hz so the cymbals do not open it.
- **A concert recording:** Compressor 1 at −30, ratio 1.3, knee 20; Limiter at −1.

<div data-fxpresets="dyn.dynamics"></div>

## Bridge Compressor

<div data-fx="dyn.bridge"></div>

A diode-bridge compressor and limiter, after console designs of the late 1960s. Dense and forward: the tone thickens the harder it works.

**How it works.** The ratios are steps. The slope is reached gradually, within 8 dB above the threshold. The compressor's attack is 5 ms, and the recovery is 400 ms, 800 ms, 1.5 s, or automatic, which follows the music in two speeds. After it, a limiter works at 100 : 1 on what is left. The bridge adds third harmonic in proportion to the reduction, and the amplifier behind it adds a little second. The makers published these figures; how the automatic recovery behaves is this design's own.

### Controls

```fx dyn.bridge
thr | Threshold | The level at which the slope begins. It is fully reached 8 dB above
ratio | Ratio | Five steps
rec | Recovery | Auto is quick after a peak and slow after a loud passage
fast | Fast attack | 1.5 ms instead of 5
limOn | Limiter | Switches the limiter in after the compressor
limLevel | Limit level | The limiter's ceiling. It is not a brick wall: it lets the first millisecond through
limRec | Limiter recovery | How fast the limiter lets go. Auto is quick for a peak and slow for a passage
limFast | Limiter fast attack | A tenth of a millisecond instead of one
makeup | Make-up | Level after the reduction, up to 24 dB
link | Link | Both sides move together
color | Color | How much of the harmonics is heard. 0 leaves only the gain
mix | Mix | Dry against compressed
```

### How to use it

- **Drum bus:** ratio 3, recovery 400 ms, threshold for 4 to 6 dB, Mix 60%.
- **Electric guitar:** ratio 4, recovery Auto, 5 dB.
- **Mix bus:** ratio 1.5 or 2, recovery Auto, no more than 2 dB.

<div data-fxpresets="dyn.bridge"></div>

## Valve Limiter

<div data-fx="dyn.valve"></div>

A variable-mu limiter, after designs of the 1950s. Slow, wide and hard to catch at work.

**How it works.** There is no ratio knob. The slope begins at 1 : 1 and steepens as the sound goes further over, toward 20 : 1. Curve sets how many decibels that takes. The time constant is a switch with six positions. Positions 1 to 4 have one recovery. Positions 5 and 6 have two and three: a lone peak recovers at once, repeated peaks more slowly, and a long loud passage over 10 to 25 seconds. The valves add odd harmonics, a little more as the gain comes down.

### Controls

```fx dyn.valve
input | Input | Drives the valves. More input is more limiting and more tone
thr | Threshold | The level at which reduction begins
time | Time constant | 1 and 2 for voices and drums, 3 and 4 for buses, 5 and 6 for whole mixes
curve | Curve | Small steepens quickly, near a limiter; large is so gradual you hear only weight
output | Output | Level after the valves. Bring it down by as much as you raised Input
mode | Mode | Stereo moves both sides together. Dual lets each side work alone. Mid-Side limits the middle and the sides apart: more on the middle holds a vocal, more on the sides narrows a loud chorus
color | Color | How much of the valves' harmonics is heard
mix | Mix | Below 100% the dry sound comes back in, for parallel limiting
```

### How to use it

- **Mix bus:** time 5, curve 10, 1 to 2 dB of reduction, all the time.
- **Mastering:** time 6, Mid-Side, with the Limiter after it.
- **A loud bass:** time 3, input +6, 4 dB.

<div data-fxpresets="dyn.valve"></div>

## Opto Leveler

<div data-fx="dyn.opto"></div>

A light-cell leveling amplifier, after designs of the early 1960s. Two knobs, and a release that remembers.

**How it works.** The level lights a cell, and the cell turns the sound down. The attack is near 10 ms. Half of the reduction is let go in about 60 ms, and the rest takes from half a second to five, depending on how long and how hard the cell has been lit. That is why it can work deeply on a voice without pumping. As a compressor it is about 3 : 1, as a limiter about 12 : 1.

### Controls

```fx dyn.opto
reduction | Peak reduction | The threshold and the drive in one. Turn it until the needle moves as much as you want
gain | Gain | Makes up the level
mode | Mode | Compress for most work; Limit for a steadier line
emph | HF emphasis | Makes the cell more sensitive to the top, so bright words are held more than dark ones
link | Link | Both sides move together
color | Color | How much of the tube stage's harmonics is heard
mix | Mix | Below 100% the dry sound comes back in
```

### How to use it

On a voice, turn Peak reduction for 3 to 7 dB on the loud phrases, then match the level with Gain. That is all. For a very uneven singer, put a faster Compressor before it to catch the peaks and let the Opto do the levelling. On a bass, Limit mode with 5 dB holds every note.

<div data-fxpresets="dyn.opto"></div>

## Transient Shaper

<div data-fx="dyn.transient"></div>

Changes the attack and the sustain of each sound, louder or softer, whatever its level. There is no threshold.

**How it works.** Two followers watch the sound, one fast and one slow. While they part at the start of a sound, that is the attack. While they part as it dies away, that is the sustain. Each is turned up or down on its own. A new hit ends the last one's tail, so a lifted sustain never carries onto the next hit.

### Controls

```fx dyn.transient
attack | Attack | Up for more hit, down to push a sound back
sustain | Sustain | Up for more body and room, down to dry a sound out
focus | Attack length | How long the start of a sound is taken to be. Short for a click, long for a thump
length | Sustain length | How long the tail is
mix | Mix | Below 100% the untouched sound comes back in
```

### How to use it

- **A flat snare:** Attack +40, Attack length 8 ms.
- **A roomy drum kit:** Sustain −50 closes the room without a gate.
- **A picked guitar that pokes out:** Attack −30.
- It changes peaks. Watch the level after it, and leave room for a limiter.

<div data-fxpresets="dyn.transient"></div>

## Squilla

<div data-fx="fx.squilla"></div>

A mantis shrimp's strike, as sound. The animal loads a spring in its arm, lets it go at once, and hits twice: first with its club, then, half a millisecond later, with the collapse of the bubble the club leaves behind. Squilla does the same to each hit in the music. The eye that chooses which sounds to strike, and the picture side for video tracks, follow in later builds.

**How it works.** The sound is delayed by 3 ms, so a hit is found before it arrives. Seven parts follow, named for the animal's own.

- **Saddle**, the spring. It fills over **Load**, and each hit spends all of it. With a long Load only a hit after a rest lands hard. With a short one every hit does.
- **Dactyl**, the club. It raises the attack of the hit by what the spring held, up to 12 dB. A **Smasher**'s blow starts with the hit and stays for the body of the sound. A **Spearer**'s is already up when the hit arrives and gone a few milliseconds later, and it has no second blow.
- **Cavitation**, the second blow. A short ring follows the hit, at the pitch of a bubble of the size you set: 3.26 divided by its radius in metres, in hertz. A 1 mm bubble rings at 3.26 kHz. Under water the pitch rises with the square root of the pressure: 1.4 times at 10 m, 3.3 times at 100 m. **Depth** also dulls the top of everything the strike adds.
- **Rumble**, the low voice. Each hit can call a note from 20 to 60 Hz with a strong second harmonic, once or in a group of up to eight, a sixteenth apart at the tempo.
- **Fluoresce**. The top of the sound, above 5 kHz, is given back an octave and two octaves lower.
- **Helicoid**. Up to twelve layers each turn the phase a little. The level of every frequency stays as it was, and a peak is spread out in time, so it is lower.
- **Telson**, the tail plate. A true-peak ceiling: nothing leaves above it, between the samples either.

With Strike at 0, Fluoresce at 0, no layers and nothing over the ceiling, what leaves is exactly what came in.

### The animal is the window

The window is a peacock mantis shrimp in three dimensions, modelled from its published descriptions. Each group of controls has a line to the part of the body it belongs to. You can also take hold of the body itself.

| Take hold of | and drag up or down for |
|---|---|
| The club | Strike |
| The saddle, on the arm above it | Load |
| The orange antennal scales | Fluoresce |
| The carapace, the spotted shield | Rumble |
| The abdomen | Helicoid layers |
| The tail | Ceiling |
| The bubble, in front of the club | Bubble size |

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the water to turn the animal, and double-click the water to turn it back.

It also shows what the sound is doing:

- **The saddle glows** and the arm draws tight as the spring fills.
- **Each hit throws the club**, as far as the spring was full. The bubble swells, falls in and sends out a ring.
- **The carapace glows** with the low voice.
- **One band of the abdomen lights** for each layer.
- **The tail lights** while the ceiling takes peaks down, with the amount beside it in dB.
- **Depth darkens the water**, and the reds go first, as they do in the sea.
- **Spearer changes the arm**: the club becomes a long barbed blade, and the bubble goes.

The eyes move apart from each other, as a mantis shrimp's do. They watch the pointer.

When you turn the animal, the picture follows your hand quickly and roughly. Let go, and it is drawn again in full detail over the next few seconds, down to the pits in its shell and the grains of the sand.

### Controls

```fx fx.squilla
strike | Strike | How much of the spring goes into the blow. At 0 nothing is struck: no blow, no second blow, no low voice
load | Load | How long the spring takes to fill. Each hit empties it
mode | Mode | Smasher: blunt, with a second blow. Spearer: thin, up before the hit, no second blow
blowAt | Second blow | None, a time after the hit, or a note after it at the tempo
blowMs | After | The time from the hit to the second blow. Under a millisecond, as in the animal, it thickens the attack. Longer, it becomes a flam
bubble | Bubble | The bubble's radius, which sets the second blow's pitch: small is high
depth | Depth | How deep under water. Deeper: the bubble rings higher, and what the strike adds is duller
rumble | Rumble | How loud the low voice is beside the hit that calls it
rumbleHz | Pitch | The low voice's pitch, when Key is Pitch as set
rumbleKey | Key | Pitch as set, or a key: the low voice plays that key's note, where it falls from 20 to 39 Hz
group | Group | How many times the low voice answers each hit
fluoresce | Fluoresce | How much of the top is given back lower
layers | Layers | How many layers the sound passes. 0 is none
turn | Turn | How sharply each layer turns the phase. More spreads a peak further
ceiling | Ceiling | The most that leaves, in dBTP
```

### How to use it

- **A snare that should crack:** Smasher, Strike 65, the second blow 0.5 ms after, Bubble 0.8 mm. Preset *Snail Shell*.
- **Only the first hit of a phrase:** Load 1 to 2 s. Hits that follow closely find the spring nearly empty.
- **Hats and plucks:** Spearer. The blow is thin and exactly on the hit.
- **A kick with weight under it:** Rumble 60, Pitch 45 Hz, or set Key to the song's key.
- **A flam:** the second blow 15 to 30 ms after, with a larger bubble.
- **Peaks too high for the bus:** Strike 0, Layers 8. The peaks come down and the tone stays. Preset *Spread the Peak*.
- It delays the sound by 6.25 ms at 48 kHz. The app makes up for it.

<div data-fxpresets="fx.squilla"></div>

## De-esser

<div data-fx="dyn.deesser"></div>

Turns sibilance down only while it is too loud.

**How it works.** The voice is split at a frequency into two bands that add back up exactly. When the upper band crosses the threshold it comes down at 6 : 1, as far as the range allows, and returns as soon as the S ends. Whole signal turns the voice down for that moment instead of only its top.

### Controls

```fx dyn.deesser
freq | Frequency | Where the band begins. Lower voices from 4 to 6 kHz, higher ones from 6 to 9
thr | Threshold | How loud an S may be
range | Range | The most it takes off. 6 dB is natural; past 10 dB a voice starts to lisp
mode | Mode | Split band, or Whole signal
listen | Listen to the band | Plays the band alone, to find the frequency
```

### How to use it

1. Turn on Listen to the band and move Frequency until you hear the S sounds and little else. Turn it off.
2. Lower the threshold on the worst word until it stops hurting.
3. Check a phrase with no S: nothing should move.

Put it after a compressor, which brings sibilance up, and before a bright equalizer or a reverb.

<div data-fxpresets="dyn.deesser"></div>

## Desk Dynamics

<div data-fx="strip.deskDyn"></div>

The dynamics of the [Desk](#fx-strips--desk) on their own, as the Classic Console puts them on each channel: a compressor, and a gate or expander.

**How it works.** Attack and opening are rates, as on the consoles they come from: 20 dB in 30 ms, or in 3 ms with Fast. A small step is quick and a big step takes longer, which is why it can work hard and still sound easy. The make-up gain is set for you by the ratio and the threshold. An expander closes by 1 dB for each decibel below its threshold; a gate closes by the whole range. The gate has 3 dB between opening and closing, so it does not chatter.

### Controls

```fx strip.deskDyn
cRatio | Compressor ratio | At 1 : 1 it is out. Fully right it limits
cThr | Compressor threshold | Where compression begins
cRel | Compressor release | How long the gain takes to come back
cFast | Compressor fast attack | 20 dB in 3 ms instead of 30. For peaks
cHard | Compressor hard knee | Off, the knee is 10 dB wide
gThr | Gate threshold | Below this level the gate or expander closes
gRange | Gate range | How far it closes. At 0 it is out
gRel | Gate release | How long it takes to close
gFast | Gate fast attack | Opens in a tenth of a millisecond per 40 dB instead of 1.5 ms. For drums
gGate | Gate (not expander) | A gate shuts; an expander leans
```

### How to use it

Turn the ratio up from 1 : 1 to about 4, lower the threshold until the meter moves 3 to 5 dB, and leave the rest. On drums, switch Gate and Fast on and raise the range to 20.

<div data-fxpresets="strip.deskDyn"></div>
