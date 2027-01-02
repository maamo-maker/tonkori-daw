# Charonia: where the brass comes from

Charonia plays seven brass instruments, from the piccolo trumpet to the contrabass tuba: a soloist, up to four in line, or a player for each note of a chord. *Charonia* is the triton, a sea snail whose shell was blown as a trumpet long before there was brass.

It is Donax with other instruments in its hands: the engine is the same one (`src/fx/winds`), and [DONAX.md](DONAX.md) tells how a note is made. Here is what the brass has of its own.

## What it is made of

| What | From | Licence |
| --- | --- | --- |
| Every sustained note: harmonics, how each begins and ends, the breath | TinySOL 6.0, 455 notes of the horn (134), the trumpet in C (96), the trombone (117) and the bass tuba (108), recorded at Ircam: Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg and Yan Maresz ([doi.org/10.5281/zenodo.3685367](https://doi.org/10.5281/zenodo.3685367)) | CC BY 4.0 |
| Staccato of the four, 239 notes, and what the mutes do | VSCO 2 Community Edition, Versilian Studios | CC0 |

The credit to TinySOL's authors has to stay wherever the recordings go: it is here, in Help > Licences and in the release that holds the full recordings. How long a slur takes and how deep it dips was measured on the separate parts of URMP; nothing of them is in Charonia.

## The three that are made from the others

| Instrument | The tube of | Longer by |
| --- | --- | --- |
| Piccolo trumpet | the trumpet | half as long |
| Bass trombone | the trombone | a fourth, as bass trombones were once built; today's is a wider tenor with a valve |
| Contrabass tuba | the bass tuba | a fifth |

**These three have been compared with no recording of the real instrument.**

## Valves, slides and lips

A brass instrument has no holes. Its tube sounds a row of harmonics, the lips choose one, and the valves or the slide make the whole tube longer, by up to six semitones, to reach the notes in between. For every note Charonia knows which harmonic it is and how much longer the tube is (`blownAs` in `WindBank.h`), leaving out the 7th, the 11th, the 13th and the 14th as players do. That is what the picture shows, and what a **rip** goes up through.

Slurs were measured on players: a trumpet's takes 12 ms and dips by 5.7 dB, a horn's 22 ms and 5.8, a tuba's dips by 5.8, and a trombone's, where the slide moves and the tongue hides it, 30 ms and 7.7. In Charonia a trumpet and a horn dip by about 4 dB, a trombone by 6.

## The mutes

Each is a curve of gain by frequency, taken from the same notes played with the mute and without it, in the middle of 16 pairs for the trumpet's two and of 11 for the horn's.

| Mute | On what it was measured | What it does |
| --- | --- | --- |
| Straight | a trumpet | takes away some 30 dB at the bottom and nothing above 2 kHz |
| Harmon | a trumpet | a hole of 30 dB between 700 Hz and 1.5 kHz, and more above 5 kHz |
| Stopped | a horn, with a stopping mute | adds up to 20 dB from 1 to 8 kHz |

On the other instruments the curve stands lower or higher in proportion to the bell, **which is a guess and not a measurement**. Half of the loudness a mute takes away comes back, as a player blows harder.

## How near the four are

Measured on the engine against the notes it was made from:

| | Harmonics, median difference | The worst note | Tuning within |
| --- | --- | --- | --- |
| Trumpet | 0.5 dB | 1.5 dB | 0.3 cents |
| Horn | 0.7 dB | 2.5 dB | 0.9 cents |
| Trombone | 0.7 dB | 4.0 dB | 0.9 cents |
| Tuba | 0.8 dB | 1.8 dB | 1.3 cents |

What it does not have yet:

- Flutter tongue, growl, lip trill, fortepiano, swell, glissando, rip and fall are shaped from ordinary notes and not recorded.
- No plunger or cup mute, no flugelhorn, euphonium or cimbasso.
- The tuba's loudest low notes were recorded short, under a second, so what moves in them comes round again sooner.

## The picture

The wave in the tube is the pressure: greatest at the lips, and nothing at the bell. The nth harmonic has n loops, the first of them half of one. The seven pictures (`resources/charonia`) were drawn for this, and are our own. A trombone's slide is a picture of its own and moves. The slide's travel is drawn a little shorter than it is.

## The recordings

The app holds a small set of each of the four, 1.0 to 1.5 MB. The full sets are fetched when asked for: 33 MB for the horn, 28 for the trumpet, 26 for the trombone, 15 for the tuba. They come from this project's release `charonia-v1`, are checked against the SHA-256 in `WindLibrary.cpp`, and stay in `~/Library/Application Support/Tonkori DAW/Instruments/Charonia`.

`scripts/donax/pack.py BANKS OUT charonia` makes both from the banks, `scripts/donax/presets_brass.py` writes the factory presets.
