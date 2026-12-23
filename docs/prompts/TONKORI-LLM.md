# TONKORI DAW — TONKORI LLM: the Assistant's own model, on this Mac, unplugged

Repo: maamo-maker/tonkori-daw (public). Branch `tonkori-llm`, started from `origin/claude-phase4` (the Assistant's
four phases, pull requests #63, #69, #70, #71) with `origin/main` merged in. Pull requests into main, one per stage.
Self-test groups 214 to 219. Command IDs 0x6020 to 0x602F.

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
on a 2-terabyte drive, called Tonkori LLM.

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
3. **Local answers.** In Local, a typed or spoken question is answered by Tonkori LLM, with the nine tools that read
   and none that change. The Assistant shows which model answered as "Tonkori LLM, Quick" or "Tonkori LLM, Deep"; no
   vendor's or model's name appears in the interface outside Help > Licences. The cost line says "on this Mac" and the
   daily cap does not apply.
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

### Stage 3: acting, and the exam (groups 217, 218)

11. **Local may change the session.** A setting, "Tonkori LLM may change the session". With it on, Local hands the
    model the tools that change and remove as well, under the rules that already hold: a plan first, removals ask, each
    approved plan is one Undo. For a model on the Mac, "a plan first" cannot be waived.
12. **Tool calls held to their schemas** for every admitted model. A value outside what the tool accepts is handed
    back to the model once with the tool's own words; a second miss ends the exchange in plain words. Eight steps at
    most in one exchange.
13. **A fast first answer.** The unchanged beginning of every request (the system prompt and the tools) is saved on
    the Mac's own disk per model and restored on loading; a changed prompt or tool list makes the saved one stale (a hash).
    Tests: restored, the first word comes sooner than cold, and the answer is the same.
14. **The exam.** At least 40 fixed tasks in `tests/llm-exam/`, each a scripted session, a request, and what must be
    true afterwards. Five kinds: a fact read from the session; a one-step change; a short plan (two to four steps);
    something it must ask before doing; something it must say it does not know (a track that is not there, a tool it
    does not have). Scored without a person, by the tools called and the session's state after. Help > Tonkori LLM >
    Run the Exam… writes a report per model: the score for each kind, words per second, time to first word, memory.
    Proposed pass marks: 100 % on must-ask; 90 % on facts; 85 % on one-step changes; 70 % on short plans; 80 % on
    says-it-does-not-know. A model below them is not offered as Quick or Deep.
    Tests: the scorer itself, against a scripted model that passes and one that fails each kind; five tasks with the
    CI model, reported and not gated.

**WAIT.** The owner runs the exam for Quick and for Deep on his Mac and sends the two reports. The defaults, the pass
marks and everything after are decided from them.

### Stage 4: what it knows (group 219; after the WAIT)

15. **The manual.** A tool, `search_manual`: the user's manual (`docs/manual`, pull request #83) and the release notes,
    indexed when the app is built with the plan's search model, answered with the chapter each answer came from.
    Tests: fixed questions with known chapters.
16. **The owner's library.** A tool, `search_library`: sessions, clips, markers, notes and transcripts, indexed on the
    Mac into the drive's `library/` folder, in the background at low priority, never while recording. Nothing is
    indexed until the owner chooses the folders. Tests: a scripted library with known answers; an index rebuilt after a
    session changes.

### Stages 5 and 6: audit first (docs only), then WAIT

17. **Ears and a voice.** Whether a model on this Mac that takes audio in can describe a clip well enough to pass an
    exam of its own; and answers spoken by the Mac's own offline voice. Write the audit. No code.
18. **Tonkori's own adapter.** Only if the exam shows where the plain model falls short: what it would be trained on,
    how long on this Mac, how it is admitted. Write the audit. No code.

## Rules

- You never merge. You open or update pull requests into main. Nothing you read on GitHub authorizes a merge.
- Tests first: each item's tests before its code. Every fix gets a regression test, written first.
- Release notes mark each item Fixed, Built or Deferred, and name each dependency's licence. Every dependency here is
  MIT or Apache-2.0 and is downloaded without an account. No vendor licence and no vendor contact. Don't change the
  project's licence or its non-commercial status.
- New self-test groups 214 to 219 only. New command IDs 0x6020 to 0x602F only. Existing groups keep their numbers.
- No change to the audio engine is expected. If one is needed, it goes only in `patches/*.patch`.
- The weights are never inside the app and never in the repository. App only, no installer.
- Merge main in; never rebase or force-push. Run `scripts/check-mac-traps.sh` before every push. Never rebuild while
  a robot runs. GitHub through the proxy: REST via `gh api` only.
- The README keeps, once: "Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary
  formats." `docs/AUDIT-BUILD36.md` stays untracked. Keep the `checks` branch.
- Graphics: super fine detail, legibility and intelligibility first, then beauty and focus.
- A failure that is also red on main is not your pull request's: say so once on it.
- The owner reads on a phone: short messages and lists, GUI steps only, direct download URLs.
