# Generators

Two sources for testing, lining up and calibrating. Both can replace what comes in, or be added to it.

> **Caution** Turn your monitors down before you insert either. A tone at −18 dBFS on a loud system can hurt you and your tweeters.

## Tone

<div data-fx="gen.tone"></div>

A line-up tone.

**How it works.** A pure sine at an exact level. The EBU ident breaks the left channel for a quarter of a second every three seconds, so whoever receives the programme knows which side is which.

### Controls

```fx gen.tone
on | Tone on | Silences the tone without taking the plug-in out
freq | Frequency | 1 kHz for line-up
level | Level | In dBFS, as a peak. −18 is EBU line-up, −20 is SMPTE
ident | Ident | The EBU ident, one side only, or the right side turned over, to test for phase
mode | Output | Replace the input, or add to it
```

### How to use it

Put it first on a track with nothing else, at −18 dBFS, and set your interface and your desk so the meters agree. For a delivery, print one minute before the programme.

<div data-fxpresets="gen.tone"></div>

## Generator

<div data-fx="gen.function"></div>

Every other test signal.

**How it works.** Sine, pulse, triangle and sawtooth are band-limited, so they contain nothing that should not be there. White noise has the same power at every frequency; pink has the same in every octave. The log sweep runs from one frequency to another in the time you set. **LTC** is timecode as sound, from the session's own timecode, for a machine or a camera to follow.

### Controls

```fx gen.function
on | Generator on | Silences the generator without taking the plug-in out
wave | Waveform | Which signal
freq | Frequency | The pitch, or where a sweep begins
level | Level | Peak for the waves, RMS for the noises
width | Pulse width | For Pulse. 50% is a square
f2 | Sweep to | Where a sweep ends
dur | Sweep time | How long one sweep takes. It then starts again
fps | LTC frame rate | Used when LTC does not follow the session
offset | LTC start (hours) | Used when LTC does not follow the session
mode | Output | Replace the input, or add to it
invert | Last channel in opposite polarity | On stereo, turns the right side over: a test for phase
session | LTC follows the session timecode | On, it takes the session's rate and start
```

### How to use it

- **Calibrate a room:** pink noise, −20 dBFS, one loudspeaker at a time, and a sound level meter at your seat. The Room page of {{Window > RME TotalMix FX...}} keeps the calibration.
- **Find a rattle:** a log sweep from 20 to 300 Hz over 30 seconds.
- **Send timecode to a recorder:** LTC on a track whose output is one line of your interface, with no other plug-in, at −10 dBFS.

<div data-fxpresets="gen.function"></div>
