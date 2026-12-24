# Tonkori LLM, stage 3: the library

It looks before it answers. Every answer names the pages it rests on, and what no page has is marked "from memory, not checked".

## Try it

1. Open Settings (Command comma), **AI**, **Models**, and click **Download** beside **Tonkori LLM, Search** (639 MB). It finds passages by what they mean.
2. **Library**, in the same place. Click **Download** beside the shelves you want: *Open Music Theory* (12 MB) and *Sound design* (76 MB) are the quickest to have, the two encyclopedias (52.7 and
   12.9 GB) the most use. Each stops and goes on when you like.
3. Open **Window > Tonkori LLM…** and ask one question of each of five shelves. Click a number under an answer to open its page:
   - *Who wrote Boléro, and when was it first performed?* (Encyclopedia, English)
   - *Quelle est l'histoire de la musique acadienne en Nouvelle-Écosse ?* (Encyclopedia, French)
   - *What are parallel fifths, and why are they avoided in part writing?* (Open Music Theory)
   - *How do I record convincing footsteps for a film?* (Sound design)
   - *What notes does Charlie Parker play at the start of his solo in Donna Lee?* (Jazz solos)
4. Under an answer, click **That's wrong…** and write what is right. Ask the same thing in other words.
5. **Library**, further down: **Found on this Mac** has the manuals your programs brought with them, and **Programs on this Mac, without their manual** opens each maker's page. Save the PDF into the
   drive's `library/manuals` folder and it is read in by itself.
6. Drop a book, a score or your notes on that page.
7. **Help > Tonkori LLM > Check This Mac…** now writes down how long a first and a second search take on each shelf.

## Built

- **The reader** (`Contents/Helpers/Tonkori Library`): a program of its own that reads the shelves and nothing else, in the system's sandbox, over a private socket file, behind the session. A damaged file is refused
  in a sentence and Tonkori goes on.
- **Twelve shelves**, every one optional: the encyclopedia in English and in French, music books, *Open Music Theory*, three shelves of questions and answers (music, sound, film), songs, string quartets, harmonic
  analyses, jazz solos, and Tonkori's own release notes, which come with the app. The newest edition is taken where its publisher gives a SHA-256. For the five sources whose publishers give none, Tonkori names one
  exact edition and its own measured SHA-256: if the publisher changes the file, the shelf says so and keeps nothing until the next Tonkori.
- **Yours:** any PDF, EPUB, text, web page, MusicXML or MIDI file, with its own page numbers. A page that is only a picture is read by the system's text recognition. Copies stay on the drive.
- **The manuals** of 49 programs: a question that names a program is looked up in its manual first, also under the name another program gives the same thing. The answer has the program, the version and the page, and an
  older manual is pointed out. Audacity's downloads like a shelf. For every other, Tonkori opens the maker's page and never fetches the manual itself.
- **The notebook:** "That's wrong…" and "Remember this…" under every answer. One plain text file a note on the drive, with a copy on the Mac. Your notes are read first and shown as yours. **Settings > AI > Notebook** lists them.
- **An answer that looks first:** at most three searches, in English and French; the best passages, some 4,000 tokens; the answer with its numbers; then a check in code of every name, date and number. A question about
  the session does not search the library, and a page that gives orders has no tool to give them to.
- **Window > Tonkori LLM…:** a place for general questions that needs no session, with its conversations kept on this Mac, searched and removed one by one, **Think longer**, the page beside the answer, and
  **Use this in the session**.
- **Automatic**, now the setting for which model answers: Deep when nothing is playing and it fits in memory, otherwise Quick. While Deep would first have to be read from a turning disk, which takes minutes, Quick
  answers; tick "Keep a copy on this Mac" beside Deep and that ends.
- **The drive:** while the session plays or records from the library's drive, the encyclopedias are left alone and it says so. The small shelves' indexes are on the Mac's own disk.
- **Check This Mac** times a first and a second search on each shelf.

## Fixed

- Fourteen questions were put to the real Quick with real shelves, and its answers read against their pages. Five things were wrong and each has its test now: pages of another subject went with the question
  (song texts, for Boléro); an answer that named none of its pages passed as checked, and it is marked as from memory now; a score that gives a signature and no mode was called major, and an analysis's "d:"
  was not read as D minor; a solo was found without its notes; and where the library has nothing, it filled the gap with invented names and dates, which it is now told not to do.
- A shelf that could not be read passed for one that has nothing on the question. It is named under the answer now, with the reason, and the model is told too.
- Asked who played the saxophone on *Baker Street* with no page that says so, it named somebody. A question for a name, a date, a number or a title now gets one sentence that says the library does not have it, and
  where the encyclopedias are had. How a thing works is still explained, marked "from memory, not checked".
- One download at a time, with the others greyed out: a shelf asked for while another comes now waits its turn, says so, and begins by itself. Tonkori keeps the Mac awake while a shelf or a model comes or is
  read in; the screen may go dark.
- The search library stops a program when two words of a question meet in one passage in a certain way (a null pointer in its version 1.4.33). Found by a test here, and avoided.

## Not as the plan has it

- The harmonic analyses: 556 of the 1,663 carry a non-commercial licence in their own text and are left out.
- *Open Music Theory* is taken as the book's own XML export, which keeps its chapters and headings, and not as the PDF.
- The string quartets are a 613 MB download for 40 MB of notation: their publisher packs them with pictures of every page.
- Three manuals are open but have no fingerprint from their publishers (Csound, Kdenlive, Blender): Tonkori opens their page, as for the makers'.
- No manual was found at the makers of Sound Forge, Vital, RipX and Soundminer. Theirs come with the program, or not at all.
- This stage's tests are all in self-test group 219: 207, 208 and 209 came into main with other pull requests while this one was open.

## Deferred

- Changing the session, and the exam: stage 4.
- A search that opens a manual at its page in the program that shows PDFs: it opens the file, and names the page.

## Licences

- In the reader: [libzim](https://github.com/openzim/libzim) 9.9.1, GPL-2.0-or-later; [Xapian](https://xapian.org) 1.4.33, GPL-2.0-or-later; [ICU](https://icu.unicode.org) 78.3, Unicode-3.0;
  [Zstandard](https://github.com/facebook/zstd) 1.5.7, BSD-3-Clause; [liblzma](https://tukaani.org/xz/) 5.8.4, 0BSD. SQLite, public domain, is the system's own.
- The shelves are not in the app; you download them, and Help > Licences names each with its licence and where it is from: CC BY-SA 4.0 (the encyclopedias, the questions, the theory book, the analyses), CC0 1.0 (the
  songs and quartets), ODbL 1.0 (the jazz solos), public domain in the United States (the music books).
- No maker's manual is in the app, in the repository or in a test.
