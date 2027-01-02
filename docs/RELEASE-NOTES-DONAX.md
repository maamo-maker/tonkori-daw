# What's new: Donax, the woodwinds

Piccolo, flute, alto flute, oboe, cor anglais, clarinet, bass clarinet, bassoon and contrabassoon in one instrument: a soloist, up to four in line, or a player for each note of a chord. It is made the way Chelys is, from open recordings of real players, and each note is made as you play it.

Put one on a track with **Track > New Instrument Track...**, or from the **+** of a MIDI track's insert slots, under **Winds & Brass**.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Donax**, an instrument | Nine woodwinds, chosen by nine buttons. Four are made from their own recordings, five from the tube of one of those, longer or shorter | 287 |
| 14 ways to play | Legato, long, portato, accent, echo, flutter tongue, growl, trill, bisbigliando, staccato, double tongue, glissando, fall, breath alone. From the window, from keys outside the instrument's range, controller 32 or a program change | 287 |
| A line, or chords | One note at a time, as a wind instrument has: two keys that overlap are one breath. Or a player for each note, up to twelve | 287 |
| A breath controller | Controller 2 or the modulation wheel sets how hard it is blown, and each step opens the sound as well as its level. Until one moves, your touch decides | 287 |
| The room, on or off | Chelys' four rooms and four pairs of microphones, so that strings and woodwinds can sit in one place | 287 |
| The full recordings, fetched when asked | The app holds a small set of each, which plays at once. A button fetches the rest (27 to 36 MB) from Tonkori's own releases, checks its SHA-256, and what is open takes it up as it plays. With Unplugged on nothing is fetched, and it says why | 287, 224 |
| Its window | The instrument, with the wave that stands in it: it ends at the first open hole, and has one more loop in each register. Press on the tube to play that hole, over it for the next register, drag to slur | 287, 128, 216 |
| 36 presets | Soloists, chords, sections, and a few for under a scene | 115 |
| A place in the library | Instruments now have **Winds & Brass**. A bassoon or a bass clarinet of another maker goes there, and no longer with the basses | 287 |
| 64-bit, no delay, at the sample | The reverb too. A note starts at its own sample, and the buffer size changes nothing in the sound | 287, 69 |
| The manual | A section in Instruments, with every control | 208 |

## Fixed

- **Basses and bassoons.** The plug-in library put any instrument with "bass" in its name under Guitar & Strings, so a bassoon went with the bass guitars.
- Chelys' window and Donax' share their parts (`src/fx/PlayedPanel.h`). Chelys looks and plays as it did.
- **The note editor could end the app when a clip was deleted.** Tonkori Notes reads a clip on a thread of its own while it looks for the notes, and that thread also ended the reader when it was done. A clip deleted at that very moment waited for a reader that was gone, and the program was ended. It happened twice in the Mac's self-tests (group 261: once on 31 December in the branch `stems-faster`, and once in this one's first run), so it is older than this branch. The reader is now made and ended on the message thread, and never by the job that reads with it (`src/notes/NotesPlugin.cpp`).
- **Three checks that take times** (groups 202, Sepia's window and the immersive objects' cost) look again after a pause before they fail. Their limits are as they were, and the quickest time counts, as before. The same commit passed and failed each of them on 2 January, in two runs on a build Mac that was busy.

## Deferred

- **An ear.** Everything here was checked by measurement and none of it by listening. What to listen to first: slurs over the break of the clarinet, the first tenth of a second of a loud oboe, and the alto flute, which no recording was compared with.
- **The four long ones.** The alto flute, the cor anglais, the bass clarinet and the contrabassoon have been compared with no recording, because none that is open could be reached. The piccolo has: five notes of a real one, 2.5 dB apart in the middle, where two real flutes are 2.7 apart.
- **The recordings' release.** The full sets are to be published once, as the release `donax-v1`. Until they are, **Get the full ...** says that it could not fetch them, and the small set plays.
- **Flutter tongue, growl, bisbigliando, echo, glissando and falls** are shaped from ordinary notes and not recorded. There is no key noise, and there are no saxophones.
- **Pictures of the window in the manual**: they are taken by the app itself on the Mac, with the next edition.
- **The brass and the symphonic ensembles**: next, by the same way.
- **Trademark**: a web search found no audio product called Donax. The Canadian Trademarks Database is still to be searched before it is sold.

## Licences

- **TinySOL 6.0** (Carmine-Emanuele Cella, Daniele Ghisi, Vincent Lostanlen, Fabien Lévy, Joshua Fineberg, Yan Maresz), Creative Commons Attribution 4.0, already in the app for Chelys: 477 notes more, of the flute, oboe, clarinet and bassoon. The credit has to stay, and is in Help > Licences, `docs/DONAX.md` and the recordings' release.
- **VSCO 2 Community Edition**, CC0 1.0, already in the app: 209 short notes more.
- No new code from others.

`docs/DONAX.md` says how it is made, how near to the recordings it is, and how to make the files again.

## How it was checked

- **Group 287**, 27 checks: forty-five notes of the nine within 0.1 cents of their pitch; a note at sample 1,237 is silent before it and sounds from there, in all fourteen ways to play; seventy notes of every kind give the same sound in buffers of 37 to 1,000 samples, to -263 dBFS or better, at 48 and 96 kHz, in line and in chords; low on the clarinet and the bass clarinet the second harmonic is 32 dB down, as a tube closed at one end has it, and on the oboe and the bassoon it is not; set to 27 Hz the tongue flutters at 27.0; half a minute of random settings, notes and rooms stays finite and allocates nothing while it plays; 400 damaged files are refused or played without a read past their end; the picture is pressed at 27 places and plays the note of each hole.
- **The groups that cover every plug-in**, 69, 115, 128, 143, 193, 199, 207, 208, 216, 224, 250, 251, 255 and 284, and Chelys' 286, all passed on Linux.
- **On Linux**: the File menu robot 148 of 148, the menus robot 1,704 of 1,704, the MIDI robot 296 of 298 (the other two need the stem models, which were not there). `check-mac-traps.sh` found nothing. The engine alone was also run under the address and undefined-behaviour sanitizers, all nine instruments, without a word from them.
- **What it costs, there**: a soloist 0.7 % of one core, in a room 7 %. Ten clarinets in a chord, in a room, at a 64-sample buffer: 19 % on average, and the longest of 7,500 blocks 38 % of its time.
- **The Mac**: this pull request's own run.

