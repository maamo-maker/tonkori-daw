# Donax: where the woodwinds come from

Donax plays nine woodwinds, from the piccolo to the contrabassoon: a soloist, up to four in line, or a player for each note of a chord. *Arundo donax* is the giant cane that reeds are cut from.

It is made the way Chelys is ([CHELYS.md](CHELYS.md)): of recordings, and not as a player of them.

## What it is made of

| What | From | Licence |
| --- | --- | --- |
| Every sustained note: harmonics, how each begins and ends, the breath, the small movements of a held note | TinySOL 6.0, 477 notes of the flute (118), the oboe (107), the clarinet (126) and the bassoon (126), recorded at Ircam: Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg and Yan Maresz ([doi.org/10.5281/zenodo.3685367](https://doi.org/10.5281/zenodo.3685367)) | CC BY 4.0 |
| Staccato of the four, 209 notes | VSCO 2 Community Edition, Versilian Studios | CC0 |

The credit to TinySOL's authors has to stay wherever the recordings go: it is here, in Help > Licences and in the release that holds the full recordings. How wide and how fast players' vibrato is, how long a slur takes and how deep it dips was measured on the separate parts of URMP; nothing of them is in Donax.

## How a note is made

1. **The harmonics** (`src/fx/winds/WindDsp.h`). For every fingering, at three loudnesses, the recordings say how strong each harmonic is. Every 2.7 ms they are set for the pitch, the fingering and the loudness of that moment. So a breath can go on for as long as a key is held, and a swell opens the sound.
2. **The beginning.** A tongued note begins as a recorded one of that fingering did, or, so that no two are one, as a neighbour's did.
3. **The breath.** Recorded too, and kept in step with the tube's period, so that it follows any pitch.
4. **The musician** (`WindPlayers.h`). The line, the slur, the tongue, the vibrato, trills, flutter, double tongue, growl, glissando and falls. A player has one tube and one note at a time.
5. **Staccato** is the recordings.
6. **The room** is Chelys' own (`src/fx/chelys/ChelysRoom.h`), made once for both.

All of it is 64-bit, adds no delay, and starts a note at its own sample. The host's block size changes nothing.

## The five that are made from the others

| Instrument | The tube of | Longer by |
| --- | --- | --- |
| Piccolo | the flute | half as long |
| Alto flute | the flute | a fourth |
| Cor anglais | the oboe | a fifth |
| Bass clarinet | the clarinet | an octave |
| Contrabassoon | the bassoon | an octave |

No recording of these was found that is open and could be reached. Each is the recorded instrument at the same fingering with every length in proportion, which is how the families are built. What is different in the real ones, such as the cor anglais' bulb, a bass clarinet's metal bell or a contrabassoon's wider cone, is not in it, except for broad corrections of tone.

One of the five could be checked. VSCO 2 has five notes of a piccolo. The shortened flute's harmonics are 2.5, 3.0, 2.4, 6.4 and 0.6 dB from them (the median over the harmonics of each note). Two recordings of two real flutes are 2.7 dB apart by the same measure. **The other four have been compared with nothing.**

## How near the four are

Measured on the engine against the notes it was made from:

| | Harmonics, median difference | Tuning |
| --- | --- | --- |
| Flute | 0.6 dB | |
| Oboe | 1.1 dB | |
| Clarinet | 0.9 dB | |
| Bassoon | 1.1 dB | |
| All four | the worst note 3.4 dB | within 0.9 cents |

Vibrato, as measured on players and as it is set when Donax opens:

| | Speed | To each side | Level |
| --- | --- | --- | --- |
| Flute | 5.0 Hz | 12.6 cents | 2.3 dB |
| Oboe | 5.3 Hz | 5.5 cents | 1.6 dB |
| Clarinet | 5.0 Hz | 3.0 cents | 0.6 dB |
| Bassoon | 4.6 Hz | 7.8 cents | 0.9 dB |

What it does not have yet:

- Flutter tongue, growl, bisbigliando, echo tone, glissando and falls are shaped from ordinary notes and not recorded.
- No key noise, and no multiphonics.
- No saxophones.

## The picture

The wave drawn in the tube is the note's own: it ends at the hole for the fingering, and has as many loops as the register has. In the flutes it is the movement of the air, open at both ends; in the others the pressure, which is greatest at the reed. In the flutes, the oboes and the clarinets each hole is where the length for its note puts it. A bassoon's keys are not where its holes are, so there only the length is true.

The nine pictures (`resources/donax`) were drawn for this, and are our own.

## The recordings

The app holds a small set of each of the four, 1.3 to 1.7 MB. The full sets are fetched when asked for: 33 MB for the flute, 29 for the oboe, 36 for the clarinet, 27 for the bassoon. They come from this project's release `donax-v1`, through the one gate every connection goes through (`src/net/Gate.h`), are checked against the SHA-256 in `WindLibrary.cpp`, and stay in `~/Library/Application Support/Tonkori DAW/Instruments/Donax`. A piccolo and an alto flute take the flute's, and so on.

`scripts/donax/pack.py` makes both from the banks, `scripts/donax/presets.py` writes the factory presets.

## What it costs

A soloist takes about one hundredth of a core, and its room as much as Chelys' does. Chords cost a player for each note.
