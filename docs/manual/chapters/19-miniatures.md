# Tonkori Miniatures

A Miniature is one idea, made small enough to play. There are six effects, six instruments and a note tool. Each is an original, and each runs in 64-bit.

## What every Miniature has

- **A face** with four controls.
- **A lid** with a few more underneath.
- **A picture** of what it is doing, drawn from the same numbers the sound is made from.
- **Hands:** controls that act only while you hold them.
- **A serial.** Each copy has its own, and it makes that copy a little different, the way two units off a bench differ. **Recast** gives a copy a new serial, as one undo step. **Exact** makes every copy the same.
- **Twelve presets.**

Hold a hand with the mouse or its key. MIDI notes from middle C up also hold a Miniature effect's hands, so you can play them from a keyboard.

Find them in an insert slot's **+** menu, under **Tonkori Built-in > Miniatures**. The instruments are under **Tonkori Built-in > Instruments**, or at {{Track > New Instrument Track...}}.

## The six effects

| Effect | What it is | Face | Hands |
|---|---|---|---|
| Earthshine | How far away the sound is, from 1 m to the Moon on one control: air, then a telephone line, shortwave, and space | Distance, Weather, Return, Mix | Call |
| Permeance | A tape machine whose reels you hold: speed, wear, and how hard the tape is hit | Level, Wear, Speed, Mix | Brake, Reverse, Half, Loop |
| Springtide | A spring tank you can kick: one to three springs whose echoes are chirps, highs first, longer each time round | Drive, Springs, Tension, Mix | Kick |
| Escapement | A double pendulum moves two resonant filters. A gentle push swings steadily, a hard one never repeats | Push, Friction, Length, Depth | Nudge |
| Noctiluca | Sixteen things that happen only while you hold them, locked to the tempo: repeats, speeds, octaves, sweeps, a throw | Depth, Tone, Rate, Mix | The sixteen pads |
| Palimpsest | It remembers the last minutes, recorded or not. Wind back to any of it, loop it, drift through it, lift it onto the timeline | Back, Speed, Length, Mix | Loop, Drift, Lift to Timeline |

### What the hands do

- **Earthshine, Call:** the far end answers while you hold it. What arrived comes back again and again, a round trip apart. Under the lid, **Level follows distance**.
- **Permeance, Brake:** the reels coast to a stop in 0.8 s. Let go and they spin back up in 0.25 s. **Reverse** runs the tape backwards from where it is. **Half** is half speed, an octave down. **Loop** plays the last stretch round and round, and its length is under the lid.
- **Springtide, Kick:** jolts the tank while you hold it, a thump and a rattle every 90 to 150 ms. Let go, and what it set ringing rings out.
- **Escapement, Nudge:** pushes the lower arm along its swing while you hold it. Under the lid: **Lock to tempo** and **Resonance**.
- **Palimpsest, Loop:** plays the stretch that is Length long and ends Back ago, round and round at Speed. **Drift** is a slow drone out of fragments of the memory, chosen by this copy's serial. **Lift to Timeline** puts that stretch on the track as an audio clip, where it played. **Memory**, under the lid, sets how many minutes it keeps.

## The six instruments

An instrument picked for a track takes the place of the one there. Effects, and the console's EQ and dynamics, go after it. A note tool goes before it.

| Instrument | What it is | Face | Hand |
|---|---|---|---|
| Quintile | Plucked strings over one hollow body, with five open strings that ring in sympathy | Body, Pluck, Decay, Sympathy | Strum |
| Nodaline | Bars, plates, bowls and bells, struck or bowed | Material, Shape, Strike, Ring | Bow |
| Drumlin | Eight drums from one membrane, the pitch falling after a hard hit, with snares | Size, Bend, Rattle, Damp | The eight pads |
| Levanter | One breath in one pipe: a reed, a straight bore's odd harmonics or a cone's all, legato | Breath, Bite, Bore, Bell | Breath |
| Cantoria | Up to six singers who share out the chord you hold, each in range, moving as little as possible | Vowel, Singers, Air, Ensemble | Hum |
| Volery | A flock of up to 64 small tones that gathers on the note you play | Flock, Pull, Scatter, Wind | Startle |

Drumlin's face shows the controls of the drum you last chose.

## The note tool

**Ephemeris** turns the keys you hold into planets on Kepler orbits. A note sounds as each planet crosses a line. Its face is Year, Spacing, Eccentricity and Lines, and its hand is Hold.

Put it on an instrument track before the instrument, and it plays that instrument.

## Try it

1. Put **Springtide** on a snare track. Hold **Kick** for a bar, then let go.
2. Put **Palimpsest** on a guitar track and play for a minute without recording. Turn **Back** to the best phrase and press **Lift to Timeline**.
3. Make an instrument track with **Cantoria**, hold a four-note chord, and turn **Singers** from two to six.
4. Click **Recast** on any of them and listen to the same passage again.
