# Chelys: where the strings come from

Chelys plays a violin, a viola, a cello and a contrabass, one player or up to ten. *Chelys* is the Greek for the tortoise, and for the lyre made from its shell.

It is an instrument made of recordings, and not a player of them. This is how the one becomes the other, and what is whose.

## What it is made of

| What | From | Licence |
| --- | --- | --- |
| Every sustained note: harmonics, bow noise, the movement of a stroke, vibrato, the body, how strings ring | TinySOL 6.0, 1,193 notes of the four recorded at Ircam: Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg and Yan Maresz ([doi.org/10.5281/zenodo.3685367](https://doi.org/10.5281/zenodo.3685367)) | CC BY 4.0 |
| Staccato, pizzicato, knocks and slides of the viola and the cello | Karoryfer x bigcat cello, played by Kamila Borowiak | CC0 |
| Staccato and pizzicato of the violin, and some of the contrabass | VSCO 2 Community Edition, Versilian Studios | CC0 |
| Pizzicato and more of the contrabass | D. Smolken double bass, Karoryfer Samples | CC0 |

The credit to TinySOL's authors has to stay wherever the recordings go: it is here, in Help > Licences and in the release that holds the full recordings. How far players slur, change bow and sway was also measured on MusicNet and URMP; nothing of them is in Chelys.

## How a note is made

1. **The harmonics** (`src/fx/chelys/ChelysDsp.h`). For every semitone of every string, at three loudnesses, the recordings say how strong each of up to 256 harmonics is where the string meets the bridge. Every 2.7 ms they are set for the pitch, the string and the loudness of that moment, and made into one period of the string, which goes over into the next. So a bow can go on through any number of notes, and a swell is the real change of colour and not a louder copy of one.
2. **The bow.** Each stroke moves as a recorded stroke did: ten bands of harmonics, the pitch, the vibrato. Its noise is recorded too, kept in step with the string's period so that it follows any pitch.
3. **The body.** One curve of resonances for each instrument, worked out from all of its notes together by least squares, and played as a filter. Ten players have ten bodies, each a little larger or smaller.
4. **The musician** (`ChelysPlayers.h`). Which string, where the hand is, when the bow turns, how chords are rolled, how a slur dips and a shift slides: the sizes of these were measured.
5. **Short notes** are the recordings.
6. **The room** (`ChelysRoom.h`). Four places that were never built: image sources up to the point where reflections are too many to tell apart, then a field that dies away octave by octave as the walls take it. Four pairs of microphones. No recording of any hall is used.

All of it is 64-bit, adds no delay, and starts a note at its own sample. The host's block size changes nothing. In a section the first player comes in at the note's own sample and the others when they do, each with one movement for a whole chord; and each works out what comes next at a moment of their own, so that ten players are not ten times the work in one of a small buffer's blocks.

## How near it is

Measured on the engine against notes it was made from: the balance of the harmonics is within 2.4 dB of the recording for the violin, 2.3 for the viola and the cello, 2.4 for the contrabass (the median over 95 to 103 notes of each); tuning is within 0.7 cents.

What it does not have yet:

- The viola's short and plucked notes are the cello's, an octave up and matched to the viola's tone.
- Sul ponticello, flautando, harmonics and the mute are shaped from ordinary bowing and not recorded.
- Between notes a real violinist's level moves by about +5 and -7 dB, Chelys' by about 4.

## The recordings

The app holds a small set of each instrument: all of its harmonics and its body, four takes and a few short notes for each string. It plays at once and sounds like the same instrument; played for long, its strokes come round again sooner.

The full sets are fetched when asked for, one instrument at a time: 47 MB for the violin, 56 for the viola, 67 for the cello, 65 for the contrabass. They come from this project's release `chelys-v1`, through the one gate every connection goes through (`src/net/Gate.h`), are checked against the SHA-256 in `ChelysLibrary.cpp`, and stay in `~/Library/Application Support/Tonkori DAW/Instruments/Chelys`. A session says which instrument it plays and not which set, so it opens on any Mac.

`scripts/chelys/pack.py` makes both from the banks, `scripts/chelys/presets.py` writes the factory presets.

## What it costs

A soloist takes two or three hundredths of a core, and its room as much again. A section of ten takes ten times a soloist. In a large session, turn Reverb off in each and send them to one room.
