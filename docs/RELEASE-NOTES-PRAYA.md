# What's new: Praya, an orchestra on one keyboard

Thirteen sections, from the first violins to the tuba, each in its seat: 17, 31 or 45 players. Play a chord and it is dealt out among them as it would be written. The players are those of Chelys, Donax and Charonia, so there is nothing more to download.

Put one on a track with **Track > New Instrument Track...**, or from the **+** of a MIDI track's insert slots, under **Orchestra**.

## Built

| Item | What it does | Tested by |
| --- | --- | --- |
| **Praya**, an instrument | Violins I and II, violas, cellos, basses, flutes, oboes, clarinets, bassoons, trumpets, horns, trombones and a tuba, each with its own level, octave and seat | 289 |
| Three sizes | Chamber (17 players), Studio (31), Symphony (45) | 289 |
| Chords dealt out | The strings share a chord's notes, and so do the woodwinds and the brass: violins and flutes on the top, cellos, bassoons and trombones at the bottom, basses and tuba an octave under. Sections divide when there are more notes. Or every key goes to everyone who has it | 289 |
| Brass that opens wider than the strings | Soft, it sits in them; loud, it stands over them, by the wheel, the breath or your touch | 289 |
| Lines that are slurred | Whoever had the note you let go of takes the new one, in the same bow or breath | 289 |
| 10 ways to play | Legato, long, marcato, hushed, tremolo, trill, staccato, pizzicato, fortepiano, swell. From the window, the keys from C0 to A0, controller 32 or a program change | 289 |
| Its window | The stage as the conductor sees it, every player a point that lights as it sounds. Click a section to send it out or call it back. The keyboard shows which family has each key | 289, 128, 216 |
| The same four rooms | Chelys', so an orchestra and a soloist can sit in one place | 289 |
| 96 and 192 kHz at the cost of 48 | Worked out at 48 kHz, and the samples between drawn through them: the same orchestra, half a millisecond later | 289 |
| 64-bit, no latency | The buffer size changes nothing in the sound, and nothing is allocated while it plays | 289, 69 |
| 31 presets | Everyone, families, a few colours, and some for under a scene | 115 |
| A new place in the plug-in library | **Orchestra**, also for other makers' orchestras and symphonic libraries | 193 |
| The manual | A section in Instruments, with every control | 208 |

## Fixed

- **Chelys' tremolo.** It was a held note with its loudness shaken. Measured against a recorded violinist, each harmonic should be 10.4 cents wide and was 5.3. At each turn of the bow the string is now pulled the other way and starts again, each stroke a little off its note and with a colour of its own: 10.2 cents, and as irregular as the recorded one. Everything else Chelys plays is as it was.

## Deferred

- **An ear.** Everything here was checked by measurement and none of it by listening. What to listen to first: the balance of brass against strings when it is loud, the tremolo, and the seats at the back.
- **Percussion.** No timpani, cymbals or harp yet.
- **Larger string sections.** A symphony orchestra here has six first violins, where a concert orchestra has sixteen. Six are what one instrument can afford while you play.
- **Recorded sections to measure against.** The strings were compared with recorded sections of violins, violas and cellos. The woodwinds and the brass were not: none that is open could be reached.
- **Seats.** A seat is a level, a tone and a side. The room's first reflections are the same for all thirteen.
- **Pictures of the window in the manual**: they are taken by the app itself on the Mac, with the next edition.
- **Trademark**: a web search found no audio product called Praya. The Canadian Trademarks Database is still to be searched before it is sold.

## Licences

Nothing new comes in. The recordings are those of Chelys, Donax and Charonia (TinySOL 6.0, CC BY 4.0, and the CC0 libraries named there), and the credit in Help > Licences now names Praya too. VSCO 2's recorded string sections (CC0) were used to measure against, and nothing of them is in the app.

`docs/PRAYA.md` says who plays what and how, how near to recorded sections it is, and what it costs.

## How it was checked

- **On Linux, this version:** groups 69, 115, 128, 143, 193, 199, 207, 208, 216, 224, 250, 251, 255, 284 and 286 to 289: 321 checks, every one passed. Every control of every plug-in changes something, Praya's 66 too.
- **Against real sections:** 65 held notes and 60 in tremolo of recorded violins, violas and cellos (VSCO 2, CC0). On held notes each harmonic is as wide and as restless as theirs, to within 5 %. The tremolo is still smoother than theirs: 11 to 16 cents wide where they have 15 to 22 (`docs/PRAYA.md`).
- **Under the address and undefined-behaviour sanitizers:** all of group 289: nothing found.
- **What it costs,** of one core here, a chord of six every second at a 128-sample buffer: 29 to 37 % for 17 players, 40 to 49 % for 31, 46 to 57 % for 45.
- **The robots, on Linux:** File menu 148 of 148. The menus' and the MIDI robot's are in the pull request.
- **The Mac** runs everything again on this pull request.
