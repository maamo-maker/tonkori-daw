# What's new: Charonia, the brass

Piccolo trumpet, trumpet, horn, trombone, bass trombone, tuba and contrabass tuba in one instrument: a soloist, up to four in line, or a player for each note of a chord, open or with a mute. It is made the way Chelys and Donax are, from open recordings of real players, and each note is made as you play it.

Put one on a track with **Track > New Instrument Track...**, or from the **+** of a MIDI track's insert slots, under **Winds & Brass**.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Charonia**, an instrument | Seven brass instruments, chosen by seven buttons. Four are made from their own recordings, three from the tube of one of those, longer or shorter | 288 |
| 14 ways to play | Legato, long, portato, marcato, fortepiano, swell, flutter tongue, growl, lip trill, staccato, double tongue, glissando, rip, fall. From the window, from keys outside the instrument's range, controller 32 or a program change | 288 |
| Mutes | A straight mute, a harmon mute, or stopped, each as it was measured. They go in and out while a note sounds, without a click | 288 |
| A swell as long as you say | From soft to loud in 0.2 to 8 seconds, so that it arrives on the downbeat | 288 |
| Valves and slides | For every note it knows which harmonic the lips have and how much longer the valves or the slide make the tube. A rip goes up through those harmonics | 288 |
| A line, or chords; a breath controller; the four rooms | As in Donax | 288 |
| The full recordings, fetched when asked | The app holds a small set of each, which plays at once. A button fetches the rest (15 to 33 MB) from Tonkori's own releases, checks its SHA-256, and what is open takes it up as it plays | 288, 224 |
| Its window | The instrument, with the wave that stands in it from the lips to the bell, and the valves that are down. A trombone's slide goes where a player would have it, and you can drag it | 288, 128, 216 |
| 33 presets | Soloists, chords, sections, mutes, and a few for under a scene | 115 |
| 64-bit, no delay, at the sample | The reverb too. A note starts at its own sample, and the buffer size changes nothing in the sound | 288, 69 |
| The manual | A section in Instruments, with every control | 208 |

## Fixed

Nothing outside Charonia was changed in what it does, but for the note editor's fix, which comes with the woodwinds. Donax' processor now plays either family, and Donax sounds as it did: its group 287 gives the same numbers.

## Deferred

- **An ear.** Everything here was checked by measurement and none of it by listening. What to listen to first: loud horns, the trombone's slurs, and the harmon mute.
- **The three that are made.** The piccolo trumpet, the bass trombone and the contrabass tuba have been compared with no recording of the real one.
- **Mutes on the other instruments.** The straight and the harmon mute were measured on a trumpet and the stopping mute on a horn. On the others they are those, moved in proportion to the bell, which is a guess.
- **The recordings' release.** The full sets are to be published once, as the release `charonia-v1`. Until they are, **Get the full ...** says that it could not fetch them, and the small set plays.
- **Flutter tongue, growl, lip trill, fortepiano, swell, glissando, rip and fall** are shaped from ordinary notes and not recorded.
- **Pictures of the window in the manual**: they are taken by the app itself on the Mac, with the next edition.
- **The orchestra**: next. It puts the strings, the woodwinds and the brass on one keyboard.
- **Trademark**: a web search found no audio product called Charonia. The Canadian Trademarks Database is still to be searched before it is sold.

## Licences

- **TinySOL 6.0** (Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg, Yan Maresz), Creative Commons Attribution 4.0, already in the app for Chelys: 455 notes more, of the horn, trumpet, trombone and tuba. The credit has to stay, and is in Help > Licences, `docs/CHARONIA.md` and the recordings' release.
- **VSCO 2 Community Edition**, CC0 1.0, already in the app: 239 short notes more, and the mutes' measurements.
- No new code from others.

`docs/CHARONIA.md` says how it is made, how near to the recordings it is, and how to make the files again.

## How it was checked

- **On Linux, all of it:** groups 69, 115, 128, 143, 193, 199, 207, 208, 216, 224, 250, 251, 255, 284, 286, 287 and 288, every check passed. They were run on the next branch, which adds the orchestra to this one and leaves what Charonia plays as it is.
- **The robots, on Linux:** File menu 148 of 148, menus 1,706 of 1,706, MIDI 296 of 298 (the other two need the stem models, which were not there). That app was older by one preset and by the spelling of two preset names.
- **What the first pass found, and was put right:** no preset used the lip trill, so the check that every control changes something could not hear its two (*Baroque Lip Trills* is new); and a stopped horn grew louder instead of edgier.
- **The Mac** runs everything again on this pull request.
