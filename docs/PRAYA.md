# Praya: an orchestra on one keyboard

Praya is thirteen sections, from the first violins to the tuba, each in its seat, played from one keyboard. *Praya* is a siphonophore of the deep sea, longer than a whale: not one animal but a colony, where each body does one thing and together they swim as one.

It brings no recordings of its own. Its strings are [Chelys](CHELYS.md)' players, its woodwinds [Donax](DONAX.md)' and its brass [Charonia](CHARONIA.md)'s, so what those have fetched, Praya plays. What is new here is who plays what, where they sit, and how forty-five people begin a note together without being on the beat (`src/fx/orchestra`).

## Who is there

| | Sounds from | Chamber | Studio | Symphony |
| --- | --- | --- | --- | --- |
| Violins I | G3 to E7 | 2 | 4 | 6 |
| Violins II | G3 to A6 | 2 | 4 | 6 |
| Violas | C3 to C6 | 2 | 3 | 5 |
| Cellos | C2 to F5 | 2 | 3 | 5 |
| Basses | E1 to A#3 | 1 | 2 | 4 |
| Flutes | B3 to C7 | 1 | 2 | 2 |
| Oboes | A#3 to F#6 | 1 | 2 | 2 |
| Clarinets | D3 to F6 | 1 | 2 | 2 |
| Bassoons | A#1 to C5 | 1 | 2 | 2 |
| Trumpets | F#3 to C6 | 1 | 2 | 3 |
| Horns | A#1 to F5 | 1 | 2 | 4 |
| Trombones | A#1 to A#4 | 1 | 2 | 3 |
| Tuba | F#1 to C4 | 1 | 1 | 1 |
| **Players** | | **17** | **31** | **45** |

A concert orchestra's string sections are larger than these: sixteen first violins, not six. Six are what one instrument can afford while you play. A second Praya on the same notes does not add players: it has the same ones, and is only louder.

## Who plays what

**Divided, top to bottom** deals a chord out among each family: the strings share it, and so do the woodwinds and the brass.

- The highest section takes the top note, the next ones what is under it, down to the cellos, the bassoons and the trombones.
- The first violins and the flutes stay on the top together. Other sections divide when there are more notes than sections: a string section into two, a wind section into as many as it has players.
- When there are fewer notes than sections, they double.
- The basses and the tuba play the lowest note an octave under.
- A note is never given to a section that does not have it.

**All play what they reach** gives every key to everyone who has it in range, for one line, or for two.

When a key is slurred to, whoever held the old note takes the new one in the same bow or breath. What comes at the same sample is one chord, and is dealt out as one.

## How loud they are

They are balanced as an ear weighs them (BS.1770), each section on all of its notes in the symphony's size. Soft, everyone is about as loud as the violins: the trumpets 5 dB under them, the horns level. Loud, the brass opens wider than the strings do, as orchestrators have always reckoned: the trumpets, the trombones and the tuba are some 4 dB over six first violins at fff, the horns a little under them, and the woodwinds 6 under.

This is a reckoning and not a measurement of an orchestra. Each section has a level of its own.

## Nobody is on the beat

Chelys, Donax and Charonia start a note at its own sample. An orchestra does not: **Loose** sets how far apart its players come in, and the first of them starts with the next step of his own work, some 5 ms after the note at the most. That is the one promise of the others that Praya does not keep, and it is what makes an orchestra affordable: each of the forty-five does his sums at a moment of his own, so that they never all come at once.

The rest holds: 64 bits throughout, no latency, nothing allocated while it plays, and the host's block size changes nothing in the sound (measured at 64, 480, 37, 512 and 400 samples, 48 and 96 kHz: the same to -259 dBFS).

## Where they sit

As the conductor sees them: violins on the left, violas, cellos and basses on the right, woodwinds in the middle, horns behind the violins, trumpets, trombones and the tuba at the back. **Width** brings them together, **Depth** moves the winds and the brass forward or back. Further back is a little duller. All of them play into one of Chelys' four rooms, through its four pairs of microphones.

This is a seat made with level, tone and the room. It is not a room's answer worked out for thirteen places: the early reflections are the same for everyone.

## How near to a recorded section

VSCO 2 Community Edition has real sections of violins, violas and cellos (CC0). They are not in Praya: they were kept to measure it against. Same notes, soft and loud, 48 kHz; the recorded ones have their room with them and ours were played dry.

| Held notes | Violins (22) | Violas (22) | Cellos (21) |
| --- | --- | --- | --- |
| How wide the players make a harmonic, recorded | 9.7 cents | 9.9 | 9.6 |
| ours | 9.9 cents | 10.1 | 10.0 |
| How much each harmonic comes and goes, recorded | 0.53 | 0.49 | 0.44 |
| ours | 0.53 | 0.51 | 0.41 |
| The harmonics' balance, median difference | 4.2 dB | 4.2 dB | 4.9 dB |

The last line is two different groups of players on different instruments in different rooms, and not an error to be brought to nothing. On the violins ours are about 4 dB brighter above the sixth harmonic.

**The tremolo was wrong, and that is how it was found.** Ours was a chord with its loudness shaken: a recorded violinist's trembling harmonic is 10.4 cents wide, and Chelys' was 5.3. At each turn of the bow a string is pulled the other way, and starts again where it will. Each stroke now begins anew, a little off its note and with a colour of its own.

| Tremolo | Recorded | Before | Now |
| --- | --- | --- | --- |
| One violin: how wide a harmonic is | 10.4 cents | 5.3 | 10.2 |
| How regular the strokes are, 0 to 1 | 0.32 | 0.70 | 0.30 |
| One double bass: how wide | 22.8 cents | 18.8 | 22.2 |
| How regular | 0.10 | 0.29 | 0.17 |
| Violins together: how wide | 15.0 cents | 4.9 | 11.3 |
| Violas | 17.2 cents | 5.4 | 12.7 |
| Cellos | 21.9 cents | 8.2 | 15.7 |

The sections are still smoother than the recorded ones. This is the same player in Chelys, so Chelys' tremolo is better by it too.

The woodwind and the brass sections were compared with no recorded section, because none that is open could be reached.

## What it costs

One core of the machine it was made on, a chord of six every second in a room, blocks of 2.7 ms: 33 to 37 % for a chamber orchestra, 46 to 49 % for a studio orchestra, 46 to 53 % for a symphony orchestra, and 83 % in the longest block of several runs. That is most of what one track may take, so a symphony orchestra is for a fast machine or a larger buffer, or to be frozen.

**At 96 and 192 kHz it costs the same.** Nobody in an orchestra sounds above 20 kHz, so Praya is worked out at 48 kHz (44.1 in a session of 88.2 or 176.4) and the samples between are drawn through the ones on either side. Every second or fourth sample is the same as in a 48 kHz session, half a millisecond later, and what does not belong to the sound is 120 dB under it.

A section that is sent out costs nothing, and one that rests costs nothing.

## What it does not have

- **Percussion.** No timpani, no cymbals, no harp.
- **The doubling instruments**: piccolo, cor anglais, bass clarinet, contrabassoon, bass trombone. They are in Donax and Charonia.
- **Mutes** for the whole section. Chelys and Charonia have them.
- **Brass does not tremble**: in Tremolo and Trill it holds, and the woodwinds flutter.

`scripts/praya/presets.py` writes the factory presets.
