# What's new: Chelys, the strings

A violin, a viola, a cello and a contrabass, one player or up to ten, in one instrument. It is made from open recordings of real players, and it does not play them back: each note is made as you play it, so a bow lasts as long as the key, and a swell changes the colour and not only the level.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Chelys**, an instrument | Violin, viola, cello, contrabass, chosen by four buttons | 286 |
| 15 ways to play | Legato, long, marcato, flautando, sul ponticello, tremolo, trill, harmonics, staccato, spiccato, pizzicato, snap pizzicato, col legno, harmonic slide, body taps. From the window, from keys outside the instrument's range, controller 32 or a program change | 286 |
| Slurs, slides and chords | Two keys that overlap are one bow. A chord goes on neighbouring strings, and is rolled as a bow rolls it | 286 |
| Dynamics as a bow makes them | The modulation wheel goes from ppp to fff, and each step is brighter as well as louder. Until it moves, your touch decides | 286 |
| Players, 1 to 10 | Each has an instrument, a place and a sense of time of their own. Ten are about as loud as one | 286 |
| The room, on or off | **Reverb** off leaves the instrument alone. On, one of four places is heard by four pairs of microphones, each with its level | 286 |
| The full recordings, fetched when asked | The app holds a small set of each, which plays at once. A button fetches the rest for one instrument (47 to 67 MB) from Tonkori's own releases, checks its SHA-256, and what is open takes it up as it plays. With Unplugged on nothing is fetched, and it says why | 286, 224 |
| Its window | The instrument itself: press on the fingerboard to play, drag to slide, drag the bow to the bridge. It shows the string, the finger and the way the bow goes | 128, 216 |
| 35 presets | Soloists, sections, and a few for under a scene | 115 |
| 64-bit, no delay, at the sample | The reverb too. A note starts at its own sample, and the buffer size changes nothing in the sound | 286, 69 |
| The manual | A section in Instruments, with every control | 208 |

## Fixed

Nothing outside Chelys was changed in what it does.

## Deferred

- **An ear.** Everything here was checked by measurement and none of it by listening. What to listen to first: slurs across strings, the first tenth of a second of a loud note, and ten violins.
- **The recordings' release.** The full sets are to be published once, as the release `chelys-v1`. Until they are, **Get the full ...** says that it could not fetch them, and the small set plays.
- **The viola's short notes** are the cello's, an octave up and matched to the viola's tone. Recorded ones would be better.
- **Sul ponticello, flautando, harmonics and the mute** are shaped from ordinary bowing and not recorded.
- **Pictures of the window in the manual**: they are taken by the app itself on the Mac, with the next edition.
- **Large sections at 192 kHz**: four players take about half of one core there, so ten are for Freeze.
- **The woodwinds and the symphonic ensembles**: next, by the same way.
- **Trademark**: two web searches found no audio product called Chelys. The Canadian Trademarks Database is still to be searched before it is sold.

## Licences

- **New**: *TinySOL 6.0* (Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg, Yan Maresz), Creative Commons Attribution 4.0. The sustained notes are made from it. The credit has to stay, and is in Help > Licences, `docs/CHELYS.md` and the recordings' release.
- **New**: *Karoryfer x bigcat cello*, *VSCO 2 Community Edition*, *D. Smolken double bass*, all CC0 1.0. The short and plucked notes.
- No new code from others.

`docs/CHELYS.md` says how it is made, how near to the recordings it is, and how to make the files again.

## How it was checked

- **Group 286**, 23 checks: sixteen notes on the four instruments within 0.1 cents; a note at sample 1,237 is silent before it and sounds from there, in all fifteen ways to play; buffers of 64, 480 and 1,000 samples give the same sound to -250 dBFS or better, at 48 and 96 kHz, for one player and for ten; half a minute of random settings, notes and rooms stays finite and allocates nothing while it plays; 400 damaged files are refused or played without a read past their end.
- **On the build Mac**, the first version of this branch with `main` of 1 January: the whole self-test, 5,124 checks, all passed. Of one core there a soloist takes 2 %, in a room 12 %, ten players in a room 28 %.
- **What that run found**: the average was fine and the longest block was not. All ten players worked out what comes next at the same sample, so ten cellos in chords at a 64-sample buffer were late about once in 90 blocks. Each player now has a moment of their own, and comes in with one movement for a whole chord: on the same machine, which is not a quiet one, 0 to 4 blocks of 7,500 are late instead of about 85. A soloist sounds as before to 1e-13.
- **On Linux**: the File menu robot 148 of 148, the menus robot 1,702 of 1,702, the MIDI robot 296 of 298 (the other two need the stem models, which were not there). `check-mac-traps.sh` found nothing. The engine alone was also run under the address and undefined-behaviour sanitizers, without a word from them.
