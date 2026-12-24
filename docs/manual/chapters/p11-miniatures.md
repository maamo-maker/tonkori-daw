# Miniatures

Six effects that each do one thing you can hold. Named for what they borrow: light, magnetism, springs, clocks, the sea at night, and a page written over twice.

## What they share

Every Miniature has the same face.

- **The stage** at the top. It is drawn from the numbers the sound is made with, so what you see is what is happening.
- **The hands** under it. A hand acts while you hold it: with the mouse, or with its key while the window is in front. Shift-click keeps it held; Shift-click again lets go. Hands can be automated like any control. MIDI notes hold them too: middle C is the first, C sharp the second, and so on.
- **Four controls**, always in the same order and the same colours: how much, what shape, how long, and the mix.
- **The plate**, at the lower right, with the instance's serial.
- **The lid.** Lift it for up to six more settings, and for the serial.

**The serial.** When you insert a Miniature it gets a number of its own, and the number sets small differences within stated limits, as two machines from the same bench differ. Two springs are not quite the same length. The session keeps the serial, so a song always sounds the same. Presets never change it.

| Under the lid | What it does |
|---|---|
| Recast | A new serial. {{Edit > Undo}} brings the old one back |
| Match Serial... | Type another instance's sixteen digits to make this one the same. Click a plate to copy its number |
| Exact | Turns the differences off: every instance is alike |

## Earthshine

<div data-fx="fx.earthshine"></div>

How far away the sound is, from one metre to the Moon, on one control.

**How it works.** The way a sound travels changes with the distance, and you hear each way in turn.

| Distance | Path | What it does |
|---|---|---|
| 1 m to 1 km | Air | The sound arrives late, at 343 m/s, and the air takes the top, by the standard for outdoor sound |
| to 100 km | Telephone line | 300 to 3,400 Hz, eight bits |
| to 10,000 km | Shortwave | Two paths off the ionosphere that fade and comb against each other |
| to 384,400 km | Space | A narrow, fluttering channel, 1.28 seconds late at the Moon |

At 1 m it is the input, bit for bit. Between the paths, one hands over to the next.

### Controls

```fx fx.earthshine
dist | Distance | On a logarithmic line: half way is a long telephone call
weather | Weather | Moves the air, dries it, and adds static to the radio
return | Return | The echo from the far end: twice as far, filtered twice
mix | Mix | Dry against distant
call | Call | A hand: the far end answers again and again while you hold it
follow | Level follows distance | Under the lid. In air, the sound gets quieter as it goes, 60 dB at 1 km
exact | Exact | Under the lid. Turns off this instance's own differences
```

### How to use it

- **Someone shouting from the next field:** 200 m, Weather 40, Level follows distance off, Mix 100.
- **A phone voice:** 20 km. It is the real band and the real coding, not an equalizer.
- **An intro from orbit:** automate from 384,400 km to 1 m over four bars. The delay shortens too, so the pitch rises as it arrives.

<div data-fxpresets="fx.earthshine"></div>

## Permeance

<div data-fx="fx.permeance"></div>

A tape machine whose reels you hold.

**How it works.** The sound is written on a loop of tape and read 1.5 ms later. How hard it is hit saturates it. The heads add a bump in the bass, at 48 Hz when the tape runs at 19 cm/s, and lose the top as the tape slows. Wear adds wow, flutter, hiss and drop-outs. The two reels turn at their true speeds, the full one slowly and the empty one fast. **Drag a reel** and you move the tape by hand.

### Controls

```fx fx.permeance
speed | Speed | From 4.76 to 38.1 cm/s. Faster is brighter and tighter; slower is darker, with a lower bump. It does not change the pitch
wear | Wear | From a new machine to a tired one
level | Level | How hard the tape is hit. Past +6 dB it rounds the peaks
mix | Mix | Dry against tape. The dry sound is delayed to match
brake | Brake | A hand: the reels coast to a stop in 0.8 s, and spin up when you let go
reverse | Reverse | A hand: the tape runs backwards from where it is
half | Half | A hand: half speed, exactly an octave down
loop | Loop | A hand: the last stretch goes round and round
looplen | Loop length | Under the lid
exact | Exact | Under the lid
```

### How to use it

- **Warmth on a bus:** 38.1, Wear 10, Level +4.
- **A tape stop at the end of a phrase:** hold Brake on the last beat. Record it as automation.
- **A lo-fi piano:** 9.5, Wear 70, Level +6.
- With no hand held, the machine carries on as if none had been. So you can play it freely and always land back in time.

<div data-fxpresets="fx.permeance"></div>

## Springtide

<div data-fx="fx.springtide"></div>

A spring tank you can kick.

**How it works.** A wave runs along a spring and back, and comes out at each trip. In a spring, low sounds travel slower than high ones, so each echo is a small chirp, top first, and longer every time round. There are three springs, 18, 23 and 28 cm long: the first in the middle, the others left and right.

### Controls

```fx fx.springtide
springs | Springs | One is splashy and clear; three are dense
tension | Tension | Tighter springs answer faster, ring longer (1.2 to 4.5 seconds) and chirp more. Turn it while they ring and the sound bends in pitch on its way
drive | Drive | How hard the tank is driven, into saturation
mix | Mix | 100% on a send
kick | Kick | A hand: jolts the tank, with a thump and a rattle for as long as you hold it. What it sets ringing rings out
exact | Exact | Under the lid
```

### How to use it

- **Surf guitar:** three springs, Tension 60, Drive 40, Mix 35.
- **Dub snare:** on a send at 100%, one spring, Tension 80, and Echo after it.
- **Thunder:** hold Kick on an empty track.
- Set Tension before the take. Large moves of it while the tank is ringing can jump in level.

<div data-fxpresets="fx.springtide"></div>

## Escapement

<div data-fx="fx.escapement"></div>

A double pendulum moves two resonant filters. A gentle push swings steadily. A hard one never repeats.

**How it works.** One arm hangs from another. The full equations of their motion are solved four thousand times a second. The upper arm moves one filter between 70 Hz and 2.3 kHz, the lower one a second filter between 400 Hz and 6.4 kHz. Past a certain push the motion is chaotic: no two swings are alike, yet from the same start it is always the same, so your song is the same at every playback.

### Controls

```fx fx.escapement
length | Length | A longer pendulum is slower: 1 m takes two seconds for a swing
push | Push | The energy. Under 40 it is regular; over 60 it is chaotic
friction | Friction | Smooths the motion. The clockwork gives back what friction takes, so it never stops
depth | Depth | How much of the filters you hear. At 0 it is the input
nudge | Nudge | A hand: pushes the lower arm along its swing
lock | Lock to tempo | Under the lid. Sets the length so that a swing takes a beat, two beats or a bar
resonance | Resonance | Under the lid. How sharp the two filters are
exact | Exact | Under the lid
```

### How to use it

- **Movement in a pad:** Length 2 m, Push 30, Depth 50.
- **A rhythm guitar that walks:** Lock to a swing a beat, Push 35, Resonance 8.
- **Something alive under a drone:** Push 85, Friction 20, Depth 80.

<div data-fxpresets="fx.escapement"></div>

## Noctiluca

<div data-fx="fx.noctiluca"></div>

Sixteen things that happen only while you hold them. Named for the sea creature that lights up when something touches it.

**How it works.** It always keeps the last twenty seconds. With nothing held, it is the input, exactly. Hold a pad and it plays from what it kept, or changes what passes, in time with the session. Hold several and they combine. Let go and the song is where it should be.

| Pad | Key | What it does |
|---|---|---|
| Repeat | [[1]] | Loops the last Rate |
| Double | [[2]] | Loops it at twice the speed |
| Half | [[3]] | Plays on at half speed |
| Reverse | [[4]] | Plays backwards from here |
| Brake | [[Q]] | Slows to a stop over two Rates |
| Freeze | [[W]] | Holds the last 60 ms as a sustained sound |
| Shuffle | [[E]] | The last bar's sixteenths, in this instance's own order |
| Oct Down | [[R]] | An octave down, in time |
| Oct Up | [[A]] | An octave up, in time |
| Sweep Down | [[S]] | A low-pass closes over four Rates |
| Sweep Up | [[D]] | A high-pass opens over four Rates |
| Pump | [[F]] | Ducks at each Rate and swells back |
| Chop | [[Z]] | Gates each Rate on and off |
| Crush | [[X]] | Fewer bits and a lower rate |
| Spin | [[C]] | Turns around the stereo field |
| Throw | [[V]] | Sends to an echo while held. What you threw echoes on |

### Controls

```fx fx.noctiluca
rate | Rate | The note value the pads work in
depth | Depth | How far each pad goes
tone | Tone | Darkens or brightens what the pads make
mix | Mix | How much of it replaces the input
repeat, double, half, reverse, brake, freeze, shuffle, octdown, octup, sweepdown, sweepup, pump, chop, crush, spin, throw | The pads | One switch for each, to automate or to play from MIDI
exact | Exact | Under the lid. Every instance shuffles in the same order
```

### How to use it

Put it on the drum bus or the master, record automation in Touch, and play the pads with the left hand during the last bar of each section. Repeat, then Rate from 1/8 to 1/32 while you hold it, is the classic build.

<div data-fxpresets="fx.noctiluca"></div>

## Palimpsest

<div data-fx="fx.palimpsest"></div>

It remembers the last minutes, recorded or not.

**How it works.** Everything that passes is kept, playing or stopped, in a memory of 2 to 30 minutes. The stage draws all of it, with now at the right. **Drag along it** to go back. Two minutes take 92 MB of memory at 48 kHz, and thirty take 1.38 GB; the window shows the exact number.

### Controls

```fx fx.palimpsest
back | Back | How long ago you are listening to. At 0 it is the input
length | Length | The stretch that Loop and Lift to Timeline take
speed | Speed | For Loop and Drift
mix | Mix | Now against then
loop | Loop | A hand: that stretch, round and round
drift | Drift | A hand: a slow drone out of fragments of the memory
memory | Memory | Under the lid. How many minutes it keeps
exact | Exact | Under the lid
```

**Lift to Timeline** puts the stretch on the track as an audio clip, where it was played, or at the insert marker if the transport was stopped.

### How to use it

- **The take you did not record:** put one on every instrument's input track. When something good happens, drag back to it, set Length, and press Lift to Timeline.
- **A bed from your own song:** hold Drift, Speed 0.5, Mix 30.

For the whole room rather than one track, see [Always Listening](#menu-record).

<div data-fxpresets="fx.palimpsest"></div>
