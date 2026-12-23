# The library's files: what was proved before building (23 December 2026)

`tests/llm/prove_library.py`, first against a small file of the same kind, then against the publishers' own files
(GitHub runs 51277237717 and 51285350764). The two encyclopedias were mounted over the web and read in place.

## 1. The reader finds words with the index the file carries: true

| File | Asked | First page found |
|---|---|---|
| Encyclopedia, English, 52.7 GB | Ravel orchestration Boléro | *Boléro* |
| | Duke Ellington orchestra Strayhorn | *Billy Strayhorn* |
| | harmon mute trumpet stem | *Mute (music)* |
| | ondes Martenot Messiaen | *Ondes Martenot* |
| Encyclopedia, French, 12.9 GB | Nadia Boulanger élèves composition | *Nadia Boulanger* |
| | contrepoint fugue Bach | *L'Art de la fugue* |
| | musique acadienne | *Musique acadienne* |
| Music books, 4.0 GB | Rimsky-Korsakov principles of orchestration | *The Russian Opera*; his own book is second |
| Music, sound and film questions | one each | a question on the subject |

What the build has to allow for:
- Accents and capitals do not matter; "oeuvre" does not find "œuvre". Both spellings are searched.
- A book comes back whole (over 500,000 characters), so its pages are cut into passages before any reaches the model.
- Opening the English file took 11 minutes over the web, in thousands of small reads. On the owner's spinning drive that is
  the number to watch: open it once, keep it open, and read ahead as little as the library allows. *To measure on his drive.*

## 2. Sizes and licences as in the plan's section 5: true

| Shelf | Newest edition | Bytes | Licence, and where it is said |
|---|---|---|---|
| Encyclopedia, English | 2026-06 | 52,690,706,555 | CC BY-SA 4.0, the encyclopedia's own site (the file leaves it blank) |
| Encyclopedia, French | 2026-05 | 12,912,822,846 | the same |
| Music books | 2026-03 | 3,994,272,104 | public domain in the United States (the file leaves it blank) |
| *Open Music Theory* | version 2 | 17,906,219 (PDF) | CC BY-SA 4.0, its own site |
| Questions: music, sound, film | 2026-10 | 345,164,234; 76,194,048; 289,873,946 | CC BY-SA, in the files |
| Songs; string quartets | 9 September; 6 October 2026 | 302 MB; 578 MB with their history | CC0, licence files |
| Harmonic analyses | 27 May 2026 | 189 MB with its history | CC BY-SA 4.0, its README; the scores it links to vary and are left out |
| Jazz solos | release 2 | 42,512,384 | ODbL 1.0, its download page |

## 3. Each publisher gives a SHA-256 for its newest edition: **false for five sources**

- **True** for the encyclopedias, the music books and the three question shelves: a file beside each, at the same address with
  `.sha256` added, for the newest edition. For the music and sound questions the whole file was downloaded and its sum is that one.
- **False** for *Open Music Theory*, the songs, the string quartets, the harmonic analyses and the jazz solos. Their
  publishers give no SHA-256 anywhere on their download pages. The three on GitHub give a commit number, which is a
  fingerprint of another kind.

So the plan's rule ("the newest edition, checked against its publisher's SHA-256") cannot hold for those five, about 1 GB of the 70.

**Proposed:** Tonkori's list names one exact edition of each of the five, with a SHA-256 measured by this project when the row is
added, as `src/speech/Recognizer.cpp` already does for the Core ML encoders. A file that no longer matches is not kept, and the
shelf says that its publisher has changed it and that the next Tonkori brings the new one. The other shelves keep the plan's rule.

By the prompt's own words, nothing is built on this until the owner has answered.
