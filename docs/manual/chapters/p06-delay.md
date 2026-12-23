# Delay and modulation

## Delay

<div data-fx="fx.delay"></div>

An exact delay. For alignment, for combs, and for a clean repeat.

**How it works.** One line per side, in one of four modes.

| Mode | What you hear |
|---|---|
| Delay | The sound later, and nothing else. For moving a track in time |
| Echo | The sound, and its repeats |
| Comb filter | A very short delay added to the sound: a row of notches, metallic or hollow |
| All-pass | Every frequency at the same level, at slightly different times. For thickening |

Whole samples are read exactly, so an alignment is exact. Changes of time glide, so they do not click.

### Controls

```fx fx.delay
mode | Mode | One of the four above
time | Time | The left side's time, or both when linked
timeR | Time right | The right side's
link | Link left and right | Both sides use the left time
unit | Show time as | Milliseconds, metres (at 343 m/s) or samples. Metres suit microphones
gain | Delay gain | The level of the delayed sound. Below 0 it is turned over
fb | Feedback | How much goes round again. Below 0 turns it over each time
damp | Damping | Softens the top of what goes round
sync | Tempo sync | Takes the time from the note below
note | Note | From a bar to a sixty-fourth, dotted and triplet
mix | Mix | Dry against delayed
```

### How to use it

- **Align a room microphone 4 metres away:** mode Delay on the close track, show metres, type 4.
- **Slap:** Echo, 90 ms, feedback 0, mix 20%.
- **Width from mono:** link off, 11 ms left, 17 ms right, mix 30%. Check mono.

<div data-fxpresets="fx.delay"></div>

## Echo

<div data-fx="fx.echo"></div>

Echo as an instrument. In time or to the tempo, clean or like tape.

**How it works.** Each repeat passes through a low cut and a high cut, so it gets thinner as it goes. **Digital** keeps the repeats clean. **Tape** saturates them by Drive, moves them by Wow and flutter, and takes a little top off at every pass of the head. When you change the time in Tape, the pitch bends, as a tape's speed would do. **Ping-pong** sends the first repeat left and the next right.

### Controls

```fx fx.echo
time | Time | Used when sync is off
sync | Tempo sync | Follows the session's tempo
note | Note | The repeat's note value
fb | Feedback | How many repeats. At 95% they last for a very long time
ping | Ping-pong | Left, right, left
lowCut | Low cut | Keeps the repeats out of the bass
highCut | High cut | Lower sounds further away
char | Character | Digital or Tape
drive | Drive | How hard the tape is hit
flutter | Wow and flutter | How unsteady the tape is
mix | Mix | 100% when it is on a send
```

### How to use it

- **Vocal throw:** put it on an aux at 100%, dotted eighth, feedback 35, low cut 300, high cut 4 kHz. Automate the send on one word.
- **Dub:** Tape, feedback 80, and play Time by hand.
- **Depth without hearing an echo:** 1/16, feedback 0, high cut 2.5 kHz, mix 10%.

<div data-fxpresets="fx.echo"></div>

## Flanger

<div data-fx="fx.flanger"></div>

A copy of the sound that slides against it.

**How it works.** The delayed copy moves back and forth by Depth around Delay. Added to the original, it makes a row of notches that sweeps. Feedback sharpens them. In **Through-zero** the dry sound is delayed too, so the copy can overtake it, and at the crossing the sound cancels completely, as with two tape machines. While the transport runs, the sweep is locked to the song's position, so every bounce is the same.

### Controls

```fx fx.flanger
rate | Rate | How fast it sweeps. 0.01 Hz takes 100 seconds
depth | Depth | How far it sweeps
delay | Delay | The middle of the sweep. Under 2 ms is a flange, 8 ms and more is a chorus
fb | Feedback | Above 0 is bright and ringing; below 0 is hollow
mix | Mix | 50% has the deepest notches
phase | Stereo phase | How far the right side is behind the left
wave | Wave | Sine is smooth, triangle is even
sync | Tempo sync | Takes the rate from the cycle below
note | Cycle | How long one sweep lasts
tz | Through-zero | Lets the copy cross the original
```

### How to use it

- **Tape flange on a drum fill:** Through-zero, rate 0.1 Hz, depth 3 ms, feedback 0, 50%.
- **Chorus on a clean guitar:** delay 9 ms, depth 1.5, rate 0.6, feedback 0, mix 40, phase 120.
- **Jet:** delay 1 ms, depth 2, feedback 80.

<div data-fxpresets="fx.flanger"></div>
