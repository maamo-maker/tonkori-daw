# Tonkori LLM: the map (audit and plan)

The owner's request (22 December 2026): map out the LLM inside the unplugged Tonkori; there is a 2-terabyte drive for it;
call it **Tonkori LLM**; all contained, without internet. A separate build session executes it from
`docs/prompts/TONKORI-LLM.md`. This document is the audit and the map. It changes no code.

Everything marked *read on 22 December 2026* was checked that day against its source. Figures marked *to measure* are
not known until they are measured on the owner's Mac (Mac Studio 2022, M1 Max, 32 GB, macOS 13.7.1).

## 1. What Tonkori LLM is, and what it is not

- **It is** the Assistant's own model: an open-weight language model that runs on this Mac, in a process of its own,
  and reads and changes the session through the tools the Assistant already has. No key, no account, no network.
- **It is not** a model trained from nothing. Training one takes a data centre and a large part of everything ever
  written; a Mac Studio cannot do it. What is Tonkori's own is everything around the weights: the tools, the rules
  (a plan first, one Undo), what it knows (the manual, the owner's sessions), the exam that decides which weights are
  admitted, and later, if the exam shows the need, an adapter trained on Tonkori's own work.
- **How good.** Weaker than Claude, and slower. A model of this size handles one-step and short multi-step requests
  ("bring the vocal down 3 dB", "which track is loudest", "put the plate preset on the snare"). Long plans go wrong
  more often. Tonkori does not guess how often: the exam (section 7, stage 3) measures it on the owner's Mac, per model.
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
  ├── knowledge ───────────────────▶ the manual · release notes · your sessions and transcripts (an index)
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

 THE DRIVE  /Volumes/<yours>/Tonkori LLM/   models · state · knowledge · library · exam · licences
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
  tools' own schemas, so a call is valid JSON for a tool that exists. Stage 3 makes that a tested rule for every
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
| Quick (second candidate) | Gemma 4 12B | `gemma-4-12b-it-Q4_K_M.gguf` | 7.12 GB | Apache-2.0 | tools; takes audio in, which stage 5 looks at |
| Deep (first candidate) | Qwen3.8-27B | `Qwen3.8-27B-UD-Q4_K_M.gguf` | 16.56 GB | Apache-2.0 | tools, 256K context; thinks before answering (set to low) |
| Search | Qwen3-Embedding-0.6B | `Qwen3-Embedding-0.6B-Q8_0.gguf` | 0.64 GB | Apache-2.0 | for the manual and the library index (stage 4) |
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

In the interface the models are **Tonkori LLM, Quick** and **Tonkori LLM, Deep**. The weights behind each, with
their licences and notices, are named under Help > Licences, as every dependency is.

## 5. The drive

- 2 TB is far more than Tonkori LLM needs. The models above are about 31 GB together. With saved state, the indexes
  and room for the next generation of models, plan for 100 GB. The rest of the drive stays free.
- Layout, in one folder the owner chooses (Settings > AI > Tonkori LLM > Folder):

  ```
  Tonkori LLM/
    models/       the weight files, and models.json (name, bytes, SHA-256, licence, where it came from)
    licences/     each model's LICENSE and NOTICE
    knowledge/    the manual's index and the release notes' index
    library/      the index of your sessions, clips, markers and transcripts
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
- **Decision for the owner (section 9):** whether to also ship a second app, *Tonkori DAW Unplugged*, built with the
  three network paths left out of the program altogether. The switch can be turned back on by its owner; the second app
  cannot go online at all.

## 7. The stages

Each stage is one pull request into main, tests first, with the app link and try-it steps for the owner.

1. **The engine: Tonkori LLM answers in Local.** The helper program; the transport over a private socket file; the
   folder and model list with SHA-256; load, unload, the memory check; start on demand, restart after a crash, stop a
   hang; low priority and a thread cap; answers streamed into the Assistant with the read tools only. "Check this Mac".
2. **Unplugged.** The gate, the switch, the sandbox, the proofs above. Resumable downloads through the gate.
3. **Acting, and the exam.** In Local, "Tonkori LLM may change the session": always a plan first (it cannot be
   waived for a model on the Mac), removals ask, one Undo per plan. Constrained tool calls; a wrong argument is
   handed back to the model once, then the exchange stops in plain words. The saved state for a fast first answer.
   **The exam**: at least 40 fixed tasks against scripted sessions, scored without a person: facts read from a
   session, one-step changes, short plans, things it must ask before doing, things it must say it does not know. Help >
   Tonkori LLM > Run the Exam writes a report: score per kind of task, words per second, time to first word, memory.
   A model is admitted to Quick or Deep only above the pass marks. **The owner runs the exam and sends the report
   (WAIT): the defaults are chosen from it.**
4. **What it knows.** `search_manual`: the user's manual (`docs/manual`, pull request #83) and the release notes,
   indexed at build time, answered with the chapter it came from. `search_library`: the owner's sessions, clips, markers,
   notes and transcripts, indexed on the Mac into the drive ("which session has the take where…"). Tested by fixed
   questions with known answers.
5. **Ears and a voice (audit first).** Whether a model that takes audio in can describe a clip on this Mac, behind the
   exam. Answers spoken by the Mac's own offline voice, off unless asked for.
6. **Tonkori's own adapter (audit first, only if the exam shows the need).** A small set of trained weights laid over
   the Quick model, made from the exam's transcripts and scripted sessions, trained on the Mac. Admitted only if it
   beats the plain model in the exam.

## 8. What does not change

- Off means no AI code runs. Audio never leaves the Mac. A plan first; removals ask; each approved plan is one Undo.
- The project's licence and its non-commercial status. No vendor licence and no vendor contact: every dependency
  here is MIT or Apache-2.0 and is downloaded without an account.
- The audio thread comes first. With Tonkori LLM answering, the 128-track stress session must miss no more audio
  deadlines than without it (*to measure* with the speed pass's benchmark, on the owner's Mac). By default a question
  asked while recording waits for the take to end.
- App only, no installer. The models are never inside the app: the app stays small, the weights live on the drive.

## 9. For the owner

Defaults are in bold; a one-word "go" takes them.

1. Unplugged as **a switch in the one app**, or also a second app with the network left out of the program?
2. Local may change the session, **always with a plan first**, or read-only until the exam's report is in?
3. Models to start with: **Quick and Deep as listed** (about 23 GB to download), or Quick alone first?
   Answered in part: the drive is spinning. Still open: how much room is free on the Mac's own disk (Quick's copy wants
   7 GB; both want 24 GB).
4. Merge the Assistant's four phases first (#63, #69, #70, #71). **Until then the build starts from `claude-phase4`.**

## Sources (read on 22 December 2026)

- llama.cpp, `tools/server/README.md` and `LICENSE` at commit b580dc1: https://github.com/ggml-org/llama.cpp
- The Messages endpoint in llama.cpp: https://huggingface.co/blog/ggml-org/anthropic-messages-api-in-llamacpp
- Qwen3.5-9B: https://huggingface.co/Qwen/Qwen3.5-9B · Qwen3.8-27B: https://huggingface.co/Qwen/Qwen3.8-27B
- Gemma 4: https://ai.google.dev/gemma/docs/core/model_card_4
- G-DRIVE ArmorATD: https://www.westerndigital.com/en-se/products/portable-drives/g-drive-armoratd-usb-3-1-hdd
- APFS and spinning drives: https://eclecticlight.co/2022/05/16/should-you-continue-using-hfs/
- Sizes and SHA-256: the Hugging Face file listings of the repositories linked in section 4.
