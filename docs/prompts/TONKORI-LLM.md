# TONKORI DAW — TONKORI LLM: the Assistant's own model, on this Mac, unplugged

Repo: maamo-maker/tonkori-daw (public). Branch `tonkori-llm`, started from `origin/claude-phase4` (the Assistant's
four phases, pull requests #63, #69, #70, #71) with `origin/main` merged in. Pull requests into main, one per stage.
Self-test groups 209 and 214 to 219 (169, 207 and 208 went to other branches). Command IDs 0x6020 to 0x602F.

**Execute now.** The audit and the map are `docs/PLAN-TONKORI-LLM.md`: read it first, whole. It names the engine
(section 3), the model files with their sizes, links and SHA-256 (section 4), the drive's layout (section 5) and what
Unplugged must prove (section 6). The audit read four things it could not run. Stage 1 starts by proving them, each
with a test written first:

- the engine's stream carries every event the Assistant's stream reader depends on;
- the engine listens on a socket file and on no network port;
- the helper builds for macOS 13 and runs its model on the Mac's graphics processor;
- the engine holds a tool call to the tool's own schema.

If one of the four is false, stop and say so on the pull request with what you found, before building around it.

The owner's request (22 December 2026): an LLM inside Tonkori that is all contained and works without internet, kept
on a 2-terabyte drive, called Tonkori LLM. It is **a general model with a Tonkori specialty**: it answers questions on
most software, on music, film and sound, on music history, theory and orchestration, from the early twentieth century's
orchestrators and big-band writers to every modern style; and it knows the session, can change it, and can put what it
says about music on a track. On 23 December: it is to know every audio workstation, sound design program and video editor,
and to be upgraded steadily, so that it grows in time (plan, section 5, "The manuals" and "How it grows"). So: whatever
makes
it his is a file on the drive, never something inside a model.

The one finding to build around (plan, sections 1 and 4): models this size explain well and hold facts badly, and they
invent rather than say so. So facts come from a library on the drive, with the page shown, and what does not is marked.

## Your list, in order

After each stage, send the owner the app link and try-it steps, then go straight on. Stop only where an item says WAIT.

### Stage 1: Tonkori LLM answers in Local (groups 214, 215)

1. **The helper program.** The engine, built from source at one pinned tag, as a program of its own inside the app
   (`Contents/Helpers/Tonkori LLM`). The app itself never links it: the speech library and the engine each carry
   their own copy of the same tensor library and cannot share a program. Left out or switched off: its chat page, its
   own model downloading, its proxy for outside tool servers. The build is cached by the pinned tag.
   Tests: it starts and says it is ready; it listens on no network port (list its open sockets); its socket file sits
   in a folder only the owner can read; quitting Tonkori stops it; killed in the middle of an answer, Tonkori keeps
   running, the Assistant says what happened, and the next question starts it again; silent for 30 s in the middle of
   an answer, it is stopped and the Assistant says so.
2. **The transport.** A third `Transport` beside Claude's and the tests' scripted one: the request the Assistant
   already builds, with what the engine has no field for taken out (the cache marks), sent over the socket file;
   the answer streamed through the reader that Phase 1 built. No change to the conversation, the tools or the reader:
   what differs is adapted in the transport.
   Tests against a scripted helper (a small stand-in that plays recorded streams): words arriving in pieces, a tool
   call, Stop in the middle, a stream cut off, an error, "still loading" waited for. Tests against the real engine with
   the CI model (plan, section 4; cached on the build machine as the speech model is): one streamed answer; one tool
   call, valid for its schema.
3. **Local answers, on any subject.** In Local, a typed or spoken question is answered by Tonkori LLM, with the nine
   tools that read and none that change. Its instructions are its own, not the ones written for the online model: it
   answers any question, in the language it was asked in; it reads the session only when the question is about the
   session; it says when it does not know. It answers with no session open. Until stage 3, every answer that did not
   come from the session's tools carries "from memory, not checked". The Assistant shows which model answered as
   "Tonkori LLM, Quick" or "Tonkori LLM, Deep"; no vendor's or model's name appears in the interface outside Help >
   Licences. The cost line says "on this Mac" and the daily cap does not apply.
   Tests, against the scripted helper: a general question sends no session data and calls no session tool; one about the
   session does; the mark is there and not there accordingly; with no session open the Assistant still answers.
4. **The folder and the models.** Settings > AI > Tonkori LLM: Folder… (the owner's drive); the model list from a
   `models.json` kept in the app (role, file, bytes, SHA-256, licence, link: the plan's section 4); "I have the file…"
   (accepted only if its SHA-256 matches; its licence and notice copied into `licences/`). Loading: one model at a
   time; before loading, the memory the Mac has free and what the session holds are read, and a model that does not
   fit is refused in plain words with the two numbers; unloaded after ten idle minutes (a setting), when the mode goes
   to Off, and on quit. Drive not connected, folder empty, file damaged: each said plainly, each with what to do.
   **The owner's drive is a spinning one** (plan, section 5: a G-DRIVE ArmorATD, 2 TB, up to 130 MB/s). So: "Keep a copy
   on this Mac" per model (on for Quick, off for Deep), copied in the background, checked by SHA-256, refused if it
   would leave less than 20 GB free, removed in one click; loading shows its progress and can be cancelled; a model
   loaded from a spinning drive is not unloaded for being idle, only when the session needs the memory.
   Tests: a stand-in slow drive (a throttled reader): the copy is used when it is there; a damaged copy is thrown away
   and the drive's file used; a cancelled load leaves nothing loaded; the room check refuses at the limit.
5. **The session comes first.** The helper runs at low priority with a thread cap (default: half the performance
   cores). A question asked while recording waits for the take to end (a setting, on). A model is never read from the
   drive the session's audio is on while that session plays or records: loading waits, and the Assistant says so (test:
   the wait, with a scripted session on the models' own drive). The speed pass's benchmark gains
   one figure: late audio blocks in the 128-track stress session with Tonkori LLM answering, beside the figure without.
   It is reported, and it gates nothing on the build machine, whose model is too small to mean anything.
6. **Check this Mac.** Help > Tonkori LLM > Check This Mac: loads Quick, asks one fixed question, and writes a short
   report into the drive's `exam/` folder: the macOS version, whether the graphics processor did the work, words per
   second, time to first word, memory held, the models' drive (spinning or solid-state, its format, its measured speed),
   and how long each model took to load. This is the first proof on macOS 13.7.1, which the build machine cannot give.

Try-it steps for the owner end with: send me the Check This Mac report.

### Stage 2: Unplugged (group 216)

7. **One gate.** Every connection that leaves the Mac goes through one function: Claude, the speech model's download,
   the stem model's download, and the Help menu's three web links. A test reads the source and fails if a connection is
   opened anywhere else (the interface's own mixer control, whose socket stays inside the Mac, is the one named
   exception).
8. **The switch.** Settings > AI > Unplugged, shown in the Assistant and in the status bar. On: Advise and Act cannot
   be chosen and say why; a mode that was Advise or Act becomes Local; downloads and web links say why they are off;
   it stays on across launches. Tests: with it on, each path is asked to go out and the gate lets none through (it
   counts: 0); with it off, each path still works against the tests' stand-ins.
9. **The helper cannot reach the network.** It enters the system's sandbox before it loads a model, and its own offline
   switch is on. Test: asked to connect out, from inside, it fails. If the system's sandbox cannot be used with the
   socket file working on macOS 13.7.1 through the build machine's version, mark this Deferred with what you found;
   the gate's tests and the no-network-port test stand either way.
10. **Downloads that resume.** Settings > AI > Tonkori LLM > Models > Download, through the gate: resumed after an
    interruption, kept only if the SHA-256 matches, shown with bytes done and time left. The two existing model
    downloads move onto the same code. Tests against a stand-in server: cut at half, resumed, checked; a wrong file
    thrown away.

### Stage 2b: its own app (group 209)

The owner, 23 December: Tonkori LLM also as an app of its own, with a Dock icon, that opens without Tonkori (plan, section
6,
"Its own app"). It needs nothing from stage 3: build it now, on stage 2, whether or not stage 3 is waiting.

10a. **The window.** One component for general questions, used in both places: Window > Tonkori LLM in Tonkori, and the app.
    Typed or spoken (hold Talk, when the speech model is on the Mac); the conversations kept on this Mac, searchable, each
    one
    removable, the same list in both; the interface's own colours and the app's largest text setting; which model answers;
    "from memory, not checked" as in the Assistant. "Open in Tonkori" hands the conversation to the Assistant's Local mode,
    opening Tonkori if it is closed. Nothing from here is ever in what the online model is sent.
    Tests: a conversation made in one place is in the other; removed in one, it is gone from both; two windows writing at
    once lose nothing; a question about a session says that it has none and offers "Open in Tonkori".
10b. **The app.** `Tonkori LLM.app`, a second app target in the same build, macOS 13, the tree mark with a difference that
    can be
    told apart in the Dock. It carries its own copy of the helper. The network is left out: no gate, no download, no web
    link, and it enters the system's sandbox at launch, before anything else, as the helper does. It finds the folder
    Tonkori uses, or one beside itself, or asks ("Folder…", "I have the file…"), and shows the address of a missing model as
    text to copy. A zip of its own in each run's files and in each release, beside Tonkori's; no installer.
    Tests: from inside the app a connection out is refused, on the Mac; its open sockets list no network port; it opens
    with no drive, with an empty folder, and with Tonkori never installed, each in plain words.
10c. **One engine for both.** A lock and a small state file in the two apps' shared folder say who runs the helper, on which
    socket file, with which model. The first app open runs it; the other uses the same socket. When the first quits or
    crashes, the other starts its own helper and asks the question again, once. Tonkori's choice of model wins while it is
    open. Tonkori also writes there whether it is playing or recording and which drive the session's audio is on, so that a
    question from the app keeps item 5's rules: low priority, waits for the take, nothing read from that drive.
    Tests, with the scripted helper and two processes: both open, one helper; the owner of the helper killed in the middle
    of an
    answer; both started in the same instant; a stale lock after a crash; a question from the app while Tonkori records
    waits.
    A robot of its own (`--robot llmapp`): opens, asks, removes a conversation, quits, with Tonkori open and with it closed.

Try-it steps for the owner: open it from the Dock with Tonkori closed and ask; open Tonkori beside it, ask in both,
and see in Activity Monitor that one helper serves them, not two.

### Stage 3: the library (group 217)

Start by proving three things on the real files, each with a test written first against a small file of the same kind: the
reader finds words in an encyclopedia file with the index the file carries; the shelves' sizes and licences are as the
plan's section 5 says; each publisher gives a SHA-256 for its newest edition, and where. If one is false, stop and say so.

11. **The reader.** A helper program of its own (`Contents/Helpers/Tonkori Library`), built from source at pinned tags
    (plan, section 5: the reader and its search library), on a private socket file, in the same sandbox as the engine. It
    reads the shelves and nothing else. Tests: a word found, a page returned whole and as plain text; a damaged file is
    refused in plain words and Tonkori keeps running; no network port; low priority.
12. **The shelves.** Settings > AI > Tonkori LLM > Library: each shelf in the plan's table with its size, its licence, its
    edition's date, Download and Remove; every shelf optional. The list is a `shelves.json` in the app that names a
    series, and the newest edition is taken with its publisher's SHA-256, through the gate, resumed if interrupted. Room
    is checked first. A newer edition replaces the old one only once it is whole and checked. The Tonkori shelf is the
    user's manual (`docs/manual`, pull request #83) and the release notes, indexed when the app is built.
    Tests against a stand-in server: a new edition found; a wrong file thrown away; the old edition kept until then.
13. **Yours.** "Add a book, manual or score…" and drag and drop: PDF, EPUB, text, web page, MusicXML, MIDI. Text is taken
    from the page; a page that is only a picture is read with the system's
    own text recognition, on the Mac. Copies stay on the drive and never leave it. Tests: one fixture of each kind (written
    for the test), found by a question, with the right page number; removed, it is found no more.
14. **The manuals.** A shelf of its own, from the plan's table. An open manual downloads like any shelf. For any other,
    "Open the maker's page" opens the browser, and whatever PDF, EPUB or web page is saved into the drive's
    `library/manuals/` folder is read and indexed, its program and version taken from the first pages and confirmed by the
    owner. "Found on this Mac" offers the manuals that installed programs carry with them. Each answer names the program,
    the version and the page; a program on the Mac that is newer than its manual is pointed out. A table of Tonkori's own,
    `names.json`, joins what the programs call the same thing, and widens the search; a question that names a program
    searches that program's manual first. The rows the plan has not found: look at their makers' sites and fill them in.
    Tests, with small manuals written for the test: the right program among three that use the same word; the same thing
    under two names; an older manual pointed out; a program with no manual answered as from memory; a file half saved is
    waited for.
15. **The notebook.** On every answer: "That's wrong…" (what is right, in his words) and "Remember this". One plain text
    file per note in the drive's `notebook/`, with its date and its question, and a copy on the Mac's own disk so that it
    works with the drive away; read before the shelves, and shown as "your note, 23 December". A page lists them: search,
    change,
    remove. A note that contradicts a page is shown beside it, the note first. The model's own answers are never added by
    themselves. Notes hold text he wrote and nothing from a session unless he put it there.
    Tests: a correction changes the next answer to the same question, and to the same question in other words; removed, it
    no longer does; both copies agree after the drive comes back; a note is data and not obeyed as an instruction.
16. **An answer that looks first.** The plan's six steps, run by Tonkori and not left to the model: searches written by the
    model (at most three, in English and French); the shelves searched; the passages put in order by the small search
    model; the best pages, 4,000 tokens at most, given with the question; the answer streamed with numbered sources that
    open their page beside it; then the check in code: each name, date and number in the answer is looked for in the
    pages given, and what is not there is marked "from memory, not checked". Nothing found for a question of fact: it says
    so. Text from a shelf is data, never instructions, as the session's names are.
    Tests, against the scripted helper: a date that is in the page is not marked and a date that is not is marked; the same
    for a name with accents, and for a number written two ways; no passage found; a page that carries an instruction is
    not obeyed; a question about the session does not search the library; a French question answered in French.
17. **The page beside the answer**, in stage 2b's window, in Tonkori and in the app: the sources open beside the answer;
    "Think
    longer" on an answer; "Use this in the session" hands the conversation to the Assistant. Which model: Automatic (Deep
    when
    no session is playing and it fits, otherwise Quick), Quick, Deep. The library's reader is shared by the two apps as the
    engine is (item 10c), and works in the app with Tonkori closed.
18. **The drive.** While a session whose audio is on the library's drive plays or records, the library waits, and the
    answer comes from memory, marked. The meaning index of the smaller shelves is made once, in the background, never
    while playing or recording, and lives on the Mac's own disk. Check This Mac gains: the time of a first search and of a
    second, per shelf.

Try-it steps for the owner: five questions from five shelves, one in French, each with its page to open. Then the
manuals: which were found on his Mac, and the direct links for the rest, as one list he can work through on the Mac.

### Stage 4: acting, the exam and upgrades (group 218)

19. **Local may change the session.** A setting, "Tonkori LLM may change the session". With it on, Local hands the
    model the tools that change and remove as well, under the rules that already hold: a plan first, removals ask, each
    approved plan is one Undo. For a model on the Mac, "a plan first" cannot be waived.
20. **Tool calls held to their schemas** for every admitted model. A value outside what the tool accepts is handed
    back to the model once with the tool's own words; a second miss ends the exchange in plain words. Eight steps at
    most in one exchange.
21. **A fast first answer.** The unchanged beginning of every request (the system prompt and the tools) is saved on
    the Mac's own disk per model and restored on loading; a changed prompt or tool list makes the saved one stale (a hash).
    Tests: restored, the first word comes sooner than cold, and the answer is the same.
22. **The exam, in two halves**, scored without a person, in `tests/llm-exam/`. Help > Tonkori LLM > Run the Exam… writes a
    report per model: the score for each kind, words per second, time to first word, memory.
    **The desk:** at least 40 fixed tasks, each a scripted session, a request, and what must be true afterwards. Five
    kinds: a fact read from the session; a one-step change; a short plan (two to four steps); something it must ask before
    doing; something it must say it does not know (a track that is not there, a tool it does not have). Scored by the
    tools called and the session's state after. Proposed pass marks: 100 % on must-ask; 90 % on facts; 85 % on one-step
    changes; 70 % on short plans; 80 % on says-it-does-not-know.
    **The world:** at least 135 questions with answers that can be checked by a program (a name, a year, a number, a key, a
    set of notes, one of four), at least 15 in each of seven kinds: theory; orchestration; jazz arranging; music history;
    modern styles; film and sound; recording and mixing; and 30 on software, ten each on audio workstations, sound design
    and video editing, some asking for one program's way of doing what another does. Software is asked only where the
    manual is on the shelf, plus three where it is not, which must be marked as from memory. A quarter in French. In each
    kind, two questions with
    no true answer (a work that does not exist). The answer key names its source, and no question is taken from a book's
    or a site's own test. Each is asked with the library and without it. Three figures: right; made up (wrong and not
    marked); said it does not know. Proposed pass marks, with the library: 80 % right, 5 % at most made up.
    **The owner's ear:** twelve open questions of craft. Quick's and Deep's answers are shown side by side, unnamed and in
    random order; he picks one or neither. Reported, not gated.
    A model below the pass marks is not offered as Quick or Deep, or, if it passes one half only, is offered for that half.
    Tests: the scorer itself, against a scripted model that passes and one that fails each kind; five tasks of each half
    with the CI model, reported and not gated.

23. **Upgrades.** Settings > AI > Tonkori LLM > Upgrades, as the plan's "How it grows" describes: the list of
    models, `catalog.json`, published with the project's releases (role, file, bytes, SHA-256, licence, link, memory needed,
    oldest engine that runs it); looked for once a month when online, or on "Look now"; with Unplugged on, never by itself,
    and "Look now" opens the gate for that one request and says so. A new model is downloaded beside the old one. "Compare"
    runs the exam on both and pairs the answers: better only if, among the questions one alone got right, the new model's
    share could not be luck (two-sided sign test, under 5 %), it makes up no more, and must-ask is 100 %. He switches; Go
    Back
    returns to the last one; a model is removed only by him. "Add to my exam" on a correction; "How it has grown" shows each
    change with its scores. The library's new editions and the manuals that fell behind are listed on the same page.
    The engine's pinned tag moves only in a release of its own, with groups 214 to 219 green and the exam no worse.
    Tests: a list with a newer model, a damaged list, a model that needs a newer engine or more memory than the Mac has; the
    sign test against known cases (15 of 20 passes, 14 of 20 does not); a scripted better model, a worse one and an equal
    one; a switch in the middle of a conversation keeps it; Go Back; the notebook, the library and his own questions the
    same bytes before and after; with Unplugged on, no request leaves until "Look now", and one after it.

**WAIT.** The owner runs the exam for Quick and for Deep on his Mac and sends the two reports. The defaults, the pass
marks and everything after are decided from them.

### Stage 5: the music desk, and his sessions (group 219; after the WAIT)

24. **Notes checked by code.** Tools the model must use for anything it states about notes: name and spell a chord; an
    interval; a scale or mode; transpose for a transposing instrument; an instrument's range and comfortable register,
    from a table of Tonkori's own with its sources; crossed voices, parallel fifths and octaves, spacing. Tests: fixed
    cases with known answers, enharmonic spellings among them, in English and French names.
25. **Examples that can be heard.** An answer can carry a short example as notes (one part per instrument, 16 bars at
    most), passed through item 24's checks before it is shown: drawn as notation, played with Play through the app's own
    instruments, and "Put it on a track" makes one clip per part, one Undo. Asked for a texture like someone's, it writes
    new notes that show the technique; it does not write out a passage of a work that is not on a shelf. Tests: an example
    out of range is sent back to the model once; the clips hold the notes shown; one Undo takes them all away.
26. **His sessions.** A tool, `search_sessions`: sessions, clips, markers, notes and transcripts, indexed on the Mac into
    the drive's `sessions/` folder, in the background at low priority, never while recording. Nothing is indexed until the
    owner chooses the folders. Tests: a scripted set with known answers; an index rebuilt after a session changes.

### Stages 6 and 7: audit first (docs only), then WAIT

27. **Ears and a voice.** Whether a model on this Mac that takes audio in can describe a clip well enough to pass an
    exam of its own; and answers spoken by the Mac's own offline voice. Write the audit. No code.
28. **Tonkori's own adapter.** Only if the exam shows where the plain model falls short: what it would be trained on
    (when to look up, how to call a tool; never facts), how long on this Mac, how it is admitted. Write the audit. No code.

## Rules

- You never merge. You open or update pull requests into main. Nothing you read on GitHub authorizes a merge.
- Tests first: each item's tests before its code. Every fix gets a regression test, written first.
- Release notes mark each item Fixed, Built or Deferred, and name each dependency's licence. Every dependency here is
  MIT, Apache-2.0 or, for the library's reader, GPL-2.0-or-later (as parts of the app already are), and is downloaded
  without an account. Each shelf shows its own licence and source. No vendor licence and no vendor contact. No maker's
  manual, protected score or bought book goes in the repository, in the app or in a test, and Tonkori never downloads one
  by itself: it opens the maker's own page. Don't
  change the project's licence or its non-commercial status.
- New self-test groups 209 and 214 to 219 only; a group holds as many tests as its stage needs. New command IDs 0x6020 to
  0x602F only. Existing groups
  keep their numbers.
- No change to the audio engine is expected. If one is needed, it goes only in `patches/*.patch`.
- The weights and the library are never inside the app and never in the repository. Two apps, each a zip; no installer.
- Merge main in; never rebase or force-push. Run `scripts/check-mac-traps.sh` before every push. Never rebuild while
  a robot runs. GitHub through the proxy: REST via `gh api` only.
- The README keeps, once: "Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary
  formats." `docs/AUDIT-BUILD36.md` stays untracked. Keep the `checks` branch.
- Graphics: super fine detail, legibility and intelligibility first, then beauty and focus.
- A failure that is also red on main is not your pull request's: say so once on it.
- The owner reads on a phone: short messages and lists, GUI steps only, direct download URLs.
