# Tonkori LLM: the map (audit and plan)

The owner's request (22 December 2026): map out the LLM inside the unplugged Tonkori; there is a 2-terabyte drive for it;
call it **Tonkori LLM**; all contained, without internet. And, the same evening: it is to be **a general model with a
Tonkori specialty**, one that answers questions on most software, on music, film and sound, on music history, theory
and orchestration, from Ravel and Duke Ellington to every modern style. On 23 December: it is to know **every audio
workstation, sound design program and video editor**, and it is to be **upgraded steadily, so that it grows in time**. A
separate build session executes it from
`docs/prompts/TONKORI-LLM.md`. This document is the audit and the map. It changes no code.

Everything marked *read on 22 December 2026* was checked that day against its source. Figures marked *to measure* are
not known until they are measured on the owner's Mac (Mac Studio 2022, M1 Max, 32 GB, macOS 13.7.1).

## 1. What Tonkori LLM is, and what it is not

- **It is** the Assistant's own model: an open-weight language model that runs on this Mac, in a process of its own,
  and reads and changes the session through the tools the Assistant already has. No key, no account, no network.
- **It is general first, Tonkori's second.** It answers any question, with or without a session open, in English or
  French. What makes it Tonkori's: it can read and change the session, it has a library of music, film, sound and
  software beside it on the drive (section 5), and what it says about music can be seen as notes, heard, and put on a
  track.
- **It grows.** The model is the part that gets replaced. What makes it his (the notebook of his corrections, the library,
  the exam) is kept outside the model, as files on the drive, and every new model inherits it (section 5, "How it grows").
- **It is not** a model trained from nothing. Training one takes a data centre and a large part of everything ever
  written; a Mac Studio cannot do it. What is Tonkori's own is everything around the weights: the tools, the rules
  (a plan first, one Undo), the library it looks things up in, the exam that decides which weights are
  admitted, and later, if the exam shows the need, an adapter trained on Tonkori's own work.
- **How good.** Weaker than Claude, and slower. A model of this size handles one-step and short multi-step requests
  ("bring the vocal down 3 dB", "which track is loudest", "put the plate preset on the snare"). Long plans go wrong
  more often. Tonkori does not guess how often: the exam (section 7, stage 4) measures it on the owner's Mac, per model.
- **How much it knows by itself: too little to be trusted on facts.** This is the finding that shapes the plan. In one
  published test of facts answered from memory (section 4), the Quick candidate got about 15 in 100 right, and when it
  did not know, it made an answer up about 8 times in 10. A model this size explains, compares and writes well; it does
  not hold the dates, the names, the scorings and the menu commands. So Tonkori LLM looks facts up in a library on the
  drive before it answers, shows the page, and marks what comes only from its own memory.
- **Claude stays.** Advise and Act with Claude remain for when the Mac is online and the owner wants them. Unplugged
  takes them away by a switch, with a test that proves it.

## 2. What is there today (main at 37902c7; the Assistant's four phases on `claude-phase4`)

- **The Assistant** (`src/ai/AiCore.h`): four modes. Off; Local ("only what runs on this Mac"); Advise and Act (Claude).
  Local today only measures (Measure the Mix, Propose a Master): a typed or spoken question in Local gets no answer,
  because there is no model on the Mac to answer it. That gap is Tonkori LLM's place.
- **The seam is already there.** A conversation is given a `Transport`: a function that takes a request (the Messages
  wire format, as JSON) and returns the response. The real one is HTTPS to Claude; the tests and the robots hand it a
  scripted one. A third transport, to a model on this Mac, needs no change to the conversation, the tools, the plan,
  the one-Undo rule, the kept conversation, "Ask about this", or Talk.
- **The tools** (`src/ai/AiDawTools.h`): 33. Nine read (the session's overview, a track whole, routing, clips, notes,
  automation, a plug-in's parameters, presets, a track measured), twenty change, four remove. Removals always ask. Each
  approved plan is one Undo step.
- **Voice** (`src/ai/AiVoice.h`, Phase 4): Talk is heard on this Mac by the speech model already in the app. With a
  model on the Mac to answer, the whole spoken exchange is offline.
- **Phases 1 to 4 are not in main yet** (pull requests #63, #69, #70, #71; each passes on the Mac). Tonkori LLM stands
  on them: streaming, one Undo per plan, the kept conversation, Talk.
- **The network today.** Three places reach the internet: Claude (`src/ai/AiPlatform.cpp`), the speech model's
  download (`src/speech/Recognizer.cpp`), the stem model's download (`src/stems/ModelDownload.h`). Three items in the
  Help menu open a web page in the browser (`src/MainComponent.cpp`). One more opens a socket that never leaves the
  Mac (`src/hw/TotalMix.cpp`, to the interface's mixer). There is no single gate.
- **Model downloads today** check the file against a published hash (SHA-256 for the stem model, SHA-1 for the speech
  model) and throw a wrong file away. They do not resume. A 16 GB file needs resume.
- **The speech library and the language-model library cannot share a program.** Both carry their own copy of the same
  tensor library, and linking both into one binary collides. Tonkori LLM therefore lives in a helper program of its
  own, which is also what stability asks for.

## 3. The map

```
 you ── type, or hold Talk (heard on this Mac)
  │
  ▼
 THE ASSISTANT (in Tonkori)         modes · a plan first · one Undo · removals ask · kept with the session
  │
  ├── tools ───────────────────────▶ THE SESSION (read, change, measure)
  │
  ├── the library ─────────────────▶ encyclopedia · music books · scores and solos · questions and answers ·
  │                                   Tonkori's manual · your own books and manuals   (all on the drive)
  │
  ├── the notebook ────────────────▶ your corrections, read first; every new model inherits them
  │
  ├── the music desk ──────────────▶ notes shown, checked by code, heard, put on a track
  │
  ▼
 THE GATE   Unplugged: nothing below the line exists
  │
  ├── Local ──▶ TONKORI LLM  a helper program inside the app
  │               · a private socket file, never a network port
  │               · cannot reach the network (the system's sandbox; its own offline switch)
  │               · low priority, capped threads; a crash or a hang never touches the session
  │               · reads its weights from the drive, or from a copy on the Mac's own disk
  │
 ─┼──────────────────────────────── the line ────────────────────────────────
  │
  └── Advise, Act ──▶ Claude (online; text and numbers only; your key)
                      model downloads (once, checked by SHA-256)

 THE DRIVE  /Volumes/<yours>/Tonkori LLM/   models · library · notebook · sessions · exam · licences
```

### The engine

- **llama.cpp** (MIT; *read on 22 December 2026*, commit b580dc1), the sibling of the speech library already in the app.
  Its server speaks the same wire format the Assistant already sends: `POST /v1/messages`, streamed as server-sent
  events, with `tools`, `tool_choice`, `system` as text or blocks, and token counting. So the Assistant's request goes
  to it nearly unchanged. Two differences found: it has no field for `cache_control` (the transport removes it; the
  server reuses a prompt's unchanged beginning by itself), and it "makes no strong claim" of full compatibility, so
  stage 1 proves each event the Assistant's stream reader depends on with a test.
- **No network port.** The server can listen on a UNIX socket file instead of an address (`--host` with a path
  ending in `.sock`). Tonkori gives it a socket file in a private folder readable only by the owner. It also has
  an offline switch (`--offline`), a priority setting (`--prio`), a thread cap (`--threads`), an idle sleep
  (`--sleep-idle-seconds`) and saved prompt state (`--slot-save-path`, save and restore per slot).
- **Built with the app**, pinned to one tagged commit, as `Tonkori LLM` in the app's `Contents/Helpers`. Its built-in
  chat page and its proxy for outside tool servers are left out. Upstream builds its own macOS releases for 13.3 and
  later with the Metal library embedded, so macOS 13.7.1 is inside what upstream ships. CI now runs macOS 26, so the
  first run on the owner's Mac is the real test of Ventura: the app carries a "Check this Mac" button for it.
- **Tool calls that cannot be malformed.** The engine can hold what the model writes to a grammar built from the
  tools' own schemas, so a call is valid JSON for a tool that exists. Stage 4 makes that a tested rule for every
  admitted model. A call can still be the wrong call; the plan, the approval and Undo are for that.

### Memory on a 32 GB Mac (a budget, *to measure*)

| | Weights | Working memory at 16,000 tokens | Beside a session |
|---|---|---|---|
| Quick | about 6.6 GB | 2 to 4 GB | Yes, with most sessions |
| Deep | about 16.6 GB | about 4 GB | Only when the session is light; never while recording |

- One model is loaded at a time. Before loading, Tonkori reads the memory the Mac has free and what the session
  holds, and refuses in plain words ("Deep needs 21 GB; 14 GB is free with this session open") rather than push the Mac
  into swapping, which is what makes audio stutter.
- The model is unloaded after ten idle minutes (a setting), when the mode goes to Off, and on quit. A model loaded from
  a spinning drive (section 5) stays loaded until the session needs the memory: loading it again costs minutes.
- The first answer after loading is slow unless the unchanged beginning of every request (the system prompt and the
  tools) is kept: Tonkori saves that state on the Mac's own disk, per model, and restores it. *To measure*: time to first word,
  cold and restored.

## 4. The models (*read on 22 December 2026*)

Rules for admitting a model: an open licence that needs no account, no click and no vendor contact (Apache-2.0 or
MIT); a file anyone can download; tool calling in its own chat template; not below 4 bits per weight (in one
published measurement on the 27B model, tool calling was the first thing to break when it was squeezed harder); and a
pass in Tonkori's exam on the owner's Mac.

| Role | Model | File | Size | Licence | Notes |
|---|---|---|---|---|---|
| Quick (first candidate) | Qwen3.5-9B | `Qwen3.5-9B-Q5_K_M.gguf` | 6.58 GB | Apache-2.0 | tools, 256K context, images |
| Quick (second candidate) | Gemma 4 12B | `gemma-4-12b-it-Q4_K_M.gguf` | 7.12 GB | Apache-2.0 | tools; takes audio in, which stage 6 looks at |
| Deep (first candidate) | Qwen3.8-27B | `Qwen3.8-27B-UD-Q4_K_M.gguf` | 16.56 GB | Apache-2.0 | tools, 256K context; thinks before answering (set to low) |
| Search | Qwen3-Embedding-0.6B | `Qwen3-Embedding-0.6B-Q8_0.gguf` | 0.64 GB | Apache-2.0 | for the library (stage 3) and your sessions (stage 5) |
| CI only | Qwen3.5-0.8B | `Qwen3.5-0.8B-Q4_K_M.gguf` | 0.53 GB | Apache-2.0 | proves the plumbing on the build machine, not quality |

Direct links and SHA-256, each confirmed to answer with the stated size:

- Quick: https://huggingface.co/unsloth/Qwen3.5-9B-GGUF/resolve/main/Qwen3.5-9B-Q5_K_M.gguf
  (6,577,841,376 bytes; `dc2a39aef291f91a9116ad214058da0d86eb648743a124bd8c333787c4b9c91c`)
- Deep: https://huggingface.co/unsloth/Qwen3.8-27B-GGUF/resolve/main/Qwen3.8-27B-UD-Q4_K_M.gguf
  (16,564,259,744 bytes; `1bce504dfecd84153666928a41d8a66706f0158d3a317bc5196b72819d7dc529`)
- Quick, second: https://huggingface.co/unsloth/gemma-4-12b-it-GGUF/resolve/main/gemma-4-12b-it-Q4_K_M.gguf
  (7,121,861,440 bytes; `0a270ec9fe6b34f4a0d33992b6135117b484ebc4766ab76b51d4ae8c457e4c42`)
- Search: https://huggingface.co/Qwen/Qwen3-Embedding-0.6B-GGUF/resolve/main/Qwen3-Embedding-0.6B-Q8_0.gguf
  (639,150,592 bytes; `06507c7b42688469c4e7298b0a1e16deff06caf291cf0a5b278c308249c3e439`)
- CI: https://huggingface.co/unsloth/Qwen3.5-0.8B-GGUF/resolve/main/Qwen3.5-0.8B-Q4_K_M.gguf
  (532,517,120 bytes; `bd258782e35f7f458f8aced1adc053e6e92e89bc735ba3be89d38a06121dc517`)

The base models (`Qwen/Qwen3.5-9B`, `Qwen/Qwen3.8-27B`) are Apache-2.0 and open to anyone on their own pages. Their
makers publish no files in this format; the files above are conversions by a third party, under the same licence. The
SHA-256 in Tonkori's list is what makes a file the expected one, whoever served it.

Not chosen: the newest 35B model of 4 December 2026 needs about 27 GB, which leaves no room for a session on a 32 GB
Mac. It can be admitted later on a bigger Mac by adding one row to the list and passing the exam.

### What these models know by themselves (published figures, *read on 22 December 2026*)

One independent test asks hard questions across many fields with no library and no search. It is not a music test, and
it ran the models as they are hosted, not our compressed files, so it says what kind of model this is, not how Tonkori LLM
will score.

| | Right from memory | When not right, made something up instead of saying so |
|---|---|---|
| Quick, first candidate | 14.7 % | 82 % |
| Quick, second candidate | not found | 81 % |
| Deep, first candidate, thinking little | 18.3 % | 49 % |
| Deep, first candidate, thinking longest | 17.3 % | 29 % |

(Quick's figures are from the test's first version, Deep's from its current one.) What follows from them:

- **A bigger model does not fix it.** Deep knows barely more than Quick. What it does better is admit it. A mixture
  model of the same size as Deep (26B, faster) was looked at for this role and makes things up as often as Quick does.
- **The library fixes it, not training.** Training facts into weights this size teaches a model to sound sure. Looking
  them up gives a page that can be opened and read.
- **Deep is the default for general questions** when no session is playing and it fits in memory; Quick beside a session.
  "Think longer" is a button on the answer, off by default: on this Mac it can mean minutes (*to measure*).

In the interface the models are **Tonkori LLM, Quick** and **Tonkori LLM, Deep**. The weights behind each, with
their licences and notices, are named under Help > Licences, as every dependency is.

## 5. The drive, and the library on it

- 2 TB is far more than Tonkori LLM needs. The models above are about 31 GB together, the library about 70 GB. With the
  indexes, the owner's own books and room for the next editions, plan for 200 GB. The rest of the drive stays free.
- Layout, in one folder the owner chooses (Settings > AI > Tonkori LLM > Folder):

  ```
  Tonkori LLM/
    models/       the weight files, and models.json (name, bytes, SHA-256, licence, where it came from)
    licences/     each model's LICENSE and NOTICE
    library/      the shelves (below), each with its licence, its edition's date and its index
    notebook/     his corrections and "remember this", one plain text file each
    sessions/     the index of your sessions, clips, markers and transcripts
    exam/         each exam's report
  ```
- **The owner's drive** (his answer, 22 December 2026): a G-DRIVE ArmorATD, 2 TB, spinning, "for now". It is a portable
  hard disk rated at up to 130 MB/s, so at best Quick takes about 50 seconds to read and Deep a little over 2 minutes
  (arithmetic from the rated speed; *to measure*). What follows from it:
  - **The drive is the store; the model in use runs from the Mac's own disk where there is room.** Settings > AI > Tonkori
    LLM > "Keep a copy on this Mac", per model: on for Quick (6.6 GB), off for Deep (16.6 GB). A copy is made in the
    background, checked by SHA-256, and never made if it would leave less than 20 GB free. It is one click to remove.
  - **Never read a model from the drive the session is playing from.** One spinning drive cannot feed both. While a
    session whose audio is on that drive plays or records, loading waits and the Assistant says so.
  - The saved beginning of a conversation and the search index's working copy live on the Mac's own disk; the drive
    keeps the models, the index's store and the exam's reports.
  - **Format:** leave the drive as it is if it already works with the Mac. For a spinning drive, Mac OS Extended
    (Journaled) suits it better than APFS, which is made for solid-state drives. A Windows format (exFAT) also works for
    storing the files. Check This Mac reports the format and the drive's measured speed.
  - A solid-state drive later needs no change: choose the new folder, and Deep loads from it in seconds, not minutes.
- Drive not connected: the Assistant says so in plain words. Nothing else in Tonkori depends on the drive.
- Getting the files: once, while online, Settings > AI > Tonkori LLM > Models > Download (resumed if interrupted,
  kept only if its SHA-256 matches). Or download a link above in a browser and choose "I have the file…". After that
  the drive never needs the internet again.

### The library (sizes *read on 22 December 2026*)

| Shelf | What is on it | Size | Licence |
|---|---|---|---|
| Encyclopedia | The whole English Wikipedia as text (52.7 GB) and the whole French one (about 13 GB): people, works, styles, instruments, films, software, everything else | about 66 GB | CC BY-SA 4.0 |
| Music books | Project Gutenberg's music class in English, whole (among its books: Rimsky-Korsakov's *Principles of Orchestration*, Berlioz on conducting, *The Art of Music*; histories, memoirs, methods). And *Open Music Theory*, version 2: harmony, counterpoint, form, jazz, popular music, rhythm, twelve-tone music, orchestration | about 4 GB | public domain in the United States; CC BY-SA 4.0 |
| Questions and answers | What working people asked and had answered: music practice and theory (329 MB), sound design (73 MB), film and television (276 MB) | about 0.7 GB | CC BY-SA |
| Scores and solos | About 1,300 songs and a corpus of string quartets as notation a program can read; 456 transcribed jazz solos by 78 players with their chords; harmonic analyses of classical movements | *to measure*, small | CC0; ODbL; CC BY-SA 4.0 |
| Tonkori | The user's manual and the release notes | small | the project's |
| Manuals | Every audio workstation, sound design program and video editor whose manual can be had: 49 listed to start with, 39 of them found (below) | *to measure*, small | open ones as marked; the rest are his own copies from their makers |
| Yours | Any book, score or notes the owner adds (PDF, EPUB, text, web page, MusicXML, MIDI) | as he likes | his copies, never leave the drive |

- **Software** has a shelf of its own, the manuals (below). Without a program's manual, Tonkori LLM says that a menu path
  is from memory and may be from another version.
- **Ravel and Ellington are not in the same position.** In Canada the works of anyone who died before 1972 are in the
  public domain (the music itself; a modern edition can have rights of its own), so Ravel's (d. 1937) scores can sit on
  the shelf; Ellington's (d. 1974) are protected until the end of 2044. The library holds what is written *about* his music, and the solos in the jazz set; the scores and
  transcriptions the owner has bought go on "Yours". The same holds for most music since the 1930s.
- **Modern styles** are covered by the encyclopedia and the questions, unevenly: strong on history and names, thin on how
  a sound is made. That gap is best filled by the owner: his own notes on "Yours" are read like any other book.
- **How a question is answered.** Tonkori does this itself; it does not wait for the model to think of it:
  1. The notebook is read first. Then the model turns the question into two or three searches, in English and French.
  2. The shelves' own word indexes are searched. The small search model puts the passages found in order of meaning.
  3. The best few pages go in front of the model with the question, inside its 16,000 tokens.
  4. The answer streams, each fact with a small number that opens its page.
  5. A check in code, not in the model: every name, date and number in the answer is looked for in those pages. What is
     not there is shown as "from memory, not checked".
  6. Nothing found, and it is a question of fact: it says so.
  A question of craft or opinion ("how would you voice this for four horns?") is answered freely, with its sources where
  there are any.
- **The reader** is libzim (GPL-2.0-or-later, the licence family the app is already under; *read at version 9.9.1*)
  with its search library Xapian (GPL-2.0-or-later). Files of this kind carry their own word index, so 66 GB should be
  searchable without indexing them on the Mac (stage 3 proves it on the real files). The reader is a helper program of its own, like the engine: a damaged
  file cannot touch the session. Only the smaller shelves get a meaning index, made once in the background.
- **On a spinning drive** a search is many small reads; a second or a few, *to measure*. The indexes of the smaller
  shelves live on the Mac's own disk. While a session whose audio is on that drive plays or records, the library waits
  and the answer says so.
- **Getting it, once, online:** about 70 GB; roughly 3 hours at 50 Mbit/s, resumed if interrupted. Shelf by shelf, each
  one optional. The publisher replaces these files with newer editions every few months and removes older ones, so the
  list names the series and takes the newest edition, checked against the SHA-256 its publisher gives (stage 3 confirms
  where). The edition's date is shown
  with each answer: an unplugged library does not know last month.

### The manuals (his answer, 23 December 2026: all audio workstations, sound design and video editing)

| Program | Where its maker gives the manual | Form |
|---|---|---|
| Ableton Live 12 | https://www.ableton.com/en/manual/welcome-to-live/ ("Download PDF") | PDF |
| Pro Tools 2026.11 | https://kb.avid.com/pkb/articles/en_US/user_guide/Pro-Tools-Documentation | PDF, also installed with it |
| Logic Pro | https://support.apple.com/guide/logicpro/welcome/mac (guide, instruments, effects) | PDF |
| Cubase, Nuendo, WaveLab, SpectraLayers | https://www.steinberg.help | PDF |
| REAPER 7.86 | https://www.reaper.fm/userguide/ReaperUserGuide786c.pdf | PDF |
| Pyramix 15 | https://www.merging.com/support/downloads#pyramix | PDF, also in its Help menu |
| Bitwig Studio | https://www.bitwig.com/userguide/latest/welcome_to_bitwig_studio/ ("Download PDF") | PDF |
| Digital Performer 12 | https://motu.com/en-us/techsupport/manuals/ | PDF |
| Studio One Pro 7 | http://my.presonus.com (with an account), or from its own installation window | with the program |
| FL Studio | https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/help_offline.htm | web pages, an installer |
| Audacity | https://manual.audacityteam.org/ | open, CC BY 3.0 |
| RX 11 | https://www.native-instruments.com/fileadmin/ni_media/downloads/manuals/RX/RX_11_Manual_English.pdf | PDF; for RX 12 none was found to keep |
| Kontakt 8 | https://native-instruments.com/en/products/komplete/samplers/kontakt-8/downloads | PDF |
| Csound | https://flossmanual.csound.com/build/csound-flossmanual-8.1.1.pdf | open, GPL-3.0 |
| DaVinci Resolve 21.1 | https://www.blackmagicdesign.com/welcome/en/W-DRE-03 | PDF, over 4,400 pages |
| Final Cut Pro | https://help.apple.com/pdf/final-cut-pro/en_US/final-cut-pro-user-guide.pdf | PDF |
| Media Composer 2026 | https://kb.avid.com/pkb/articles/en_US/Knowledge/Media-Composer-2026-Documentation (editing, effects and colour) | PDF |
| Premiere Pro, After Effects, Audition | https://helpx.adobe.com/pdf/premiere_pro_reference.pdf and its siblings | old PDFs (Premiere's last is from about 2019); today's help is online only |
| Kdenlive, Blender | https://docs.kdenlive.org · https://docs.blender.org/manual/en/latest/ | open, CC BY-SA 4.0 |
| Reason 14 | https://help.reasonstudios.com/hc/en-us/articles/360002216673 | PDF, also in its Help menu |
| Max 9 | https://docs.cycling74.com/api/pdfs/Max9-UserGuide/?locale=en (the rest: https://docs.cycling74.com/pdfs/) | PDF |
| Melodyne 5 | https://helpcenter.celemony.com/M5/pdf/melodyneEditor5/en?env=standAlone | PDF |
| LUNA 3.1 | https://help.uaudio.com/hc/en-us/articles/360041758592-Download-LUNA-Manual | PDF |
| Mixbus 11 | https://rsrc.harrisonconsoles.com/mixbus/mixbus-live-manual/11/en/topic/about-this-manual | PDF |
| Waveform 14 | https://www.tracktion.com/training/manuals | on that page |
| Cakewalk Sonar | https://bandlab.github.io/cakewalk/docs/Cakewalk%20Sonar%20Reference%20Guide.pdf | PDF |
| Wwise | its launcher's offline documentation; https://www.audiokinetic.com/download/documents/Wwise_Fundamentals.pdf | PDF |
| SuperCollider | https://doc.sccode.org/ | open, CC BY-SA 3.0, comes with the program |
| Pure Data | http://msp.ucsd.edu/Pd_documentation/index.htm | comes with the program, under its own open licence |
| Ardour | https://manual.ardour.org/ | web pages; licence and offline copy not confirmed |
| RipX | its Help menu; no manual found on its maker's site | with the program |
| GarageBand | https://support.apple.com/guide/garageband/welcome/mac | online only |
| Lightworks | https://cdn.lwks.com/docs/2020.1/Lightworks_2020.1_User_Guide.pdf | an old PDF (2020.1) |
| VEGAS Pro, Sound Forge, Samplitude, Sequoia, Reaktor, Serum, Vital, FMOD Studio, Soundminer, Shotcut | not yet found at their makers | stage 3 looks |

- **Two kinds.** An open manual is downloaded like any shelf. Any other is the maker's: Tonkori opens the maker's own page in
  the browser, the owner saves the PDF into the drive's `library/manuals/` folder, and whatever appears there is read and
  indexed. Tonkori never fetches, copies or passes on a maker's manual itself.
- **Found on this Mac.** Several programs install their manual with themselves. Tonkori looks for those in the programs he has,
  and offers each one: one click, no download.
- **The version is part of the answer** ("Pro Tools 2026.11, page 412"). When the program on the Mac is newer than its
  manual, the shelf says so. That is how this shelf keeps up.
- **The same thing under another name.** One program warps what another stretches, flexes or conforms. A table of Tonkori's
  own, in its own words, joins the names, so that a question in one program's language finds the page in another's: "how do
  I do in Resolve what I do with playlists in Pro Tools?"
- **The gap:** the programs whose current help is online only (Premiere Pro, After Effects, Audition, GarageBand). What the
  owner saves from their pages is read; the rest is marked as from memory.
- **"All" stays open.** The table is a start, not a limit: any program's manual saved into the folder joins the shelf.

### The music desk

- **What the model says about notes is checked by code.** Models this size misspell chords and miscount intervals. The desk
  names chords and spells them, transposes for transposing instruments, checks each part against the instrument's
  range and comfortable register, and finds crossed voices and parallel fifths and octaves. The table of instruments is
  Tonkori's own, with its sources.
- **An example is notes, not a description.** The answer can carry a short example: drawn as notation, played with Play,
  and with "Put it on a track" it becomes clips in the session, one part per track, one Undo.
- **Examples are written fresh.** Asked for a texture "like" someone, it writes new notes that show the technique. It does
  not write out passages of protected works; a passage from a score on the shelf is shown from the score.

### How it grows

Six things grow, each at its own pace. The first three are his, and no upgrade ever touches them.

| What | How it grows | When |
|---|---|---|
| **The notebook** | "That's wrong" or "Remember this" keeps a note in plain words, with its date and the question it came from. It is read before every shelf. He can read, change or remove each note | every day he uses it |
| **The library** | New editions of the shelves; a manual when its program is updated; his books | every few months |
| **The exam** | "Add to my exam" on a correction makes it a question with its right answer. What it once got wrong, every later model is asked | with the corrections |
| **The models** | A newer model of the same size takes over Quick or Deep, if it beats the old one | when one appears: several a year so far |
| **The engine** | New kinds of models need a newer engine, which comes with a Tonkori release | with the releases |
| **The Mac** | More memory opens a third role, Large. The notebook, library and exam carry over | one day |

- **How a model is changed.** Settings > AI > Tonkori LLM > Upgrades:
  1. **Look.** Once a month when online, or when he clicks. With Unplugged on it never looks by itself: "Look now" opens
     the gate for this one look, and says so. It reads one file, the project's own list of models that have been tried,
     each with its size, licence, SHA-256, the memory it needs and the oldest engine that runs it. Nothing about him is
     sent. On a Mac that never goes online: fetch the files on another computer, then "I have the file…".
  2. **Beside, not over.** The new model is downloaded next to the old one, which goes on answering.
  3. **The same exam, both models,** on his Mac, with his library and his own questions, at night if he likes.
  4. **Better, or not.** The two are compared question by question. A few points apart is luck, so the list of questions
     only one of them got right decides: of 20 such questions, the new model has to take at least 15. It may not make up
     more than the old one, and must-ask stays at 100 %. Otherwise the page says "about the same" or "worse", and shows where.
  5. **He switches.** Never by itself. The conversations, the notebook and the library stay as they are.
  6. **Go Back** stays, one click, until the next change. Two generations of both models are about 50 GB; the drive has room
     for dozens.
- **A page of its own, "How it has grown":** each change with its date and its scores, as a line that goes up or does not.
- **What to expect, honestly.** Models of one size do get better: one maker's 9B model of March 2026 scored 32 on a published
  index where its 8B model from the generation before scored 17. They get better at reasoning, language and using tools. The
  facts they hold hardly grow, because that depends on size. So the library stays, however good the models get.
- **What it does not do.** It does not train itself on its own answers: errors would feed on errors. A note that
  contradicts a page is shown beside that page, the note first. Twice a year it lists the notes that disagree with a newer
  edition, or with each other, for him to settle.
- **Who keeps the list of models.** The project does: a new row goes in by pull request, after the engine has run the model
  and its licence has been read. A session once a month can do the looking; that is the owner's to decide.

## 6. Unplugged

- **One switch** (Settings > AI > Unplugged, and shown in the Assistant and the status bar). On: Advise and Act with
  Claude cannot be chosen, model downloads and the Help menu's three web links say why they are off, and no part of
  Tonkori opens a connection that leaves the Mac. The interface's own mixer control (a socket that stays inside the
  Mac) keeps working.
- **One gate.** Every place that reaches the internet goes through one function. A new place added later that goes
  around it fails a test (the test reads the source for the calls that open a connection, outside the gate's file).
- **Proved, not promised.** Tests: with Unplugged on, each of the three network paths is asked to go out and none
  opens a connection (the gate counts attempts: 0 reach the system). The helper is asked to connect out from inside
  its sandbox and fails. The helper listens on no network port (the test lists its open sockets).
- The switch can be turned back off by its owner. The app of its own, below, cannot go online at all.

### Its own app (the owner, 23 December 2026: yes)

**Tonkori LLM**, an app beside Tonkori DAW: its own icon in the Dock, and it opens without Tonkori.

- **What it is:** the conversation, in a window of its own, typed or spoken, for any question. It is the same window that
  Tonkori opens under Window > Tonkori LLM, built once and used in both, so the library, the manuals, the notebook and
  the music desk arrive in it as their stages are built.
- **Never online.** It has no download, no web link and no Claude in it, and it enters the system's sandbox when it opens, as
  the engine does: macOS itself refuses it any connection. Models and shelves are fetched by Tonkori, or on another
  computer and then "I have the file…".
- **Everything is shared:** the folder on the drive, the copy of Quick on the Mac's own disk, the library, the notebook and the
  general conversations. What he corrects in one, the other knows.
- **One engine, not two.** Two copies of Quick would take up to 22 of the Mac's 32 GB. So whichever app is open first runs the
  engine, and the other borrows it. If the first quits, the other starts its own and carries on.
- **The session still comes first.** While Tonkori plays or records, a question asked in the app follows the same rules as
  one asked in Tonkori: low priority, it waits for a take, and nothing is read from the drive the session plays from.
- **It has no session.** It cannot read or change one. "Open in Tonkori" hands the conversation to the Assistant, which can.
- **How it comes:** a zip of its own beside Tonkori's, no installer. It can sit in Applications or on the drive.

## 7. The stages

Each stage is one pull request into main, tests first, with the app link and try-it steps for the owner.

1. **The engine: Tonkori LLM answers in Local.** Any subject from the first build, each answer marked "from memory, not
   checked" until the library is in. The helper program; the transport over a private socket file; the
   folder and model list with SHA-256; load, unload, the memory check; start on demand, restart after a crash, stop a
   hang; low priority and a thread cap; answers streamed into the Assistant with the read tools only. "Check this Mac".
2. **Unplugged.** The gate, the switch, the sandbox, the proofs above. Resumable downloads through the gate.
   **2b. Its own app.** The window for general questions, with its conversations; the app around it; one engine for both apps;
   never online. It needs nothing from stage 3, so it can be built while that waits.
3. **The library.** The reader; the shelves and their downloads; "Yours"; the six steps of an answer; pages that open;
   "from memory, not checked". The manuals shelf and its table of names. The notebook: "That's wrong", "Remember this". The page
   opens beside the answer, in Tonkori and in the app of its own.
4. **Acting, and the exam.** In Local, "Tonkori LLM may change the session": always a plan first (it cannot be
   waived for a model on the Mac), removals ask, one Undo per plan. Constrained tool calls; a wrong argument is
   handed back to the model once, then the exchange stops in plain words. The saved state for a fast first answer.
   **The exam, in two halves**, scored without a person. *The desk*: at least 40 fixed tasks against scripted sessions:
   facts read from a session, one-step changes, short plans, things it must ask before doing, things it must say it does
   not know. *The world*: at least 135 questions with known answers, a quarter of them in French: theory, orchestration,
   jazz arranging, music history, modern styles, film and sound, recording and mixing, and twice as many on software (audio
   workstations, sound design, video editing); each asked with the library and without. Beside them, twelve open questions whose two answers, Quick's and Deep's, the owner compares
   without knowing which is which. Help > Tonkori LLM > Run the Exam writes the report. A model is admitted to Quick or
   Deep only above the pass marks. **Upgrades**: the list of models, a new one tested against the old, the switch, Go Back,
   "Add to my exam", "How it has grown". **The owner runs the exam and sends the report (WAIT): the defaults are chosen from
   it.**
5. **The music desk, and your sessions.** Chords, spelling, ranges and voice leading checked by code; examples as notation,
   heard, put on a track. `search_sessions`: the owner's sessions, clips, markers, notes and transcripts, indexed on the
   Mac into the drive ("which session has the take where…"). Tested by fixed questions with known answers.
6. **Ears and a voice (audit first).** Whether a model that takes audio in can describe a clip on this Mac, behind the
   exam. Answers spoken by the Mac's own offline voice, off unless asked for.
7. **Tonkori's own adapter (audit first, only if the exam shows the need).** A small set of trained weights laid over
   the Quick model, made from the exam's transcripts and scripted sessions, trained on the Mac. It teaches manners (when to
   look up, how to call a tool), never facts. Admitted only if it beats the plain model in the exam.

## 8. What does not change

- Off means no AI code runs. Audio never leaves the Mac. A plan first; removals ask; each approved plan is one Undo.
- The project's licence and its non-commercial status. No vendor licence and no vendor contact: every dependency
  here is MIT, Apache-2.0 or GPL-2.0-or-later (as parts of the app already are), and every shelf is public domain or
  under an open licence that is shown with it. All of it is downloaded without an account.
- The audio thread comes first. With Tonkori LLM answering, the 128-track stress session must miss no more audio
  deadlines than without it (*to measure* with the speed pass's benchmark, on the owner's Mac). By default a question
  asked while recording waits for the take to end.
- Two apps, each a zip; no installer. The models and the library are never inside the app or the repository: the app stays small,
  they live on the drive.

## 9. For the owner

Defaults are in bold; a one-word "go" takes them.

1. Unplugged as a switch in the one app, or also a second app? *Answered, 23 December 2026: both. The switch in Tonkori, and
   Tonkori LLM as an app of its own that is never online.*
2. Local may change the session, **always with a plan first**, or read-only until the exam's report is in?
3. Models to start with: **Quick and Deep as listed** (about 23 GB to download), or Quick alone first? General questions
   make Deep worth having: it admits what it does not know far more often.
   Answered in part: the drive is spinning. Still open: how much room is free on the Mac's own disk (Quick's copy wants
   7 GB; both want 24 GB).
4. The library to start with: **every shelf, English and French** (about 70 GB), or without the encyclopedia at first?
5. Which programs' manuals? *Answered, 23 December 2026: all audio workstations, sound design and video editing.*
6. How often does it look for upgrades? **Once a month when online; never by itself with Unplugged on.**
7. Merge the Assistant's four phases first (#63, #69, #70, #71). **Until then the build starts from `claude-phase4`.**

## Sources (read on 22 December 2026)

- llama.cpp, `tools/server/README.md` and `LICENSE` at commit b580dc1: https://github.com/ggml-org/llama.cpp
- The Messages endpoint in llama.cpp: https://huggingface.co/blog/ggml-org/anthropic-messages-api-in-llamacpp
- Qwen3.5-9B: https://huggingface.co/Qwen/Qwen3.5-9B · Qwen3.8-27B: https://huggingface.co/Qwen/Qwen3.8-27B
- Gemma 4: https://ai.google.dev/gemma/docs/core/model_card_4
- What the models know from memory: https://artificialanalysis.ai/articles/qwen3-5-small-models (Quick, first) ·
  https://benchlm.ai/benchmarks/omnisciencehallucinationrate (Quick, second) ·
  https://openrouter.ai/qwen/qwen3.8-27b:tee (Deep, thinking little) · https://artificialanalysis.ai/models/qwen3-8-27b (Deep,
  thinking longest) · https://benchmarklist.com/benchmarks/aa_omniscience/ (the 26B mixture)
- Models of one size getting better: https://artificialanalysis.ai/articles/qwen3-5-small-models
- The manuals: the pages in their table, read on 23 December 2026
- The encyclopedia files: https://dumps.wikimedia.org/other/kiwix/zim/wikipedia/ · https://lb.download.kiwix.org/zim/wikipedia/
- The music books: https://lb.download.kiwix.org/zim/gutenberg/ (`gutenberg_en_lcc-m`) ·
  https://www.gutenberg.org/ebooks/33900 (Rimsky-Korsakov) · https://viva.pressbooks.pub/openmusictheory/
- Questions and answers: https://ftp.fau.de/kiwix/zim/stack_exchange/ (`music`, `sound`, `movies`)
- Scores and solos: https://github.com/OpenScore/Lieder · https://github.com/OpenScore/StringQuartets (both CC0, licence
  files read) · https://github.com/MarkGotham/When-in-Rome (CC BY-SA 4.0; the scores it points to vary) ·
  https://jazzomat.hfm-weimar.de/download/download.html (ODbL)
- libzim: https://github.com/openzim/libzim (source headers and `COPYING` read)
- Canada's copyright term: https://www.lib.sfu.ca/node/37644
- G-DRIVE ArmorATD: https://www.westerndigital.com/en-se/products/portable-drives/g-drive-armoratd-usb-3-1-hdd
- APFS and spinning drives: https://eclecticlight.co/2022/05/16/should-you-continue-using-hfs/
- Sizes and SHA-256: the Hugging Face file listings of the repositories linked in section 4.
