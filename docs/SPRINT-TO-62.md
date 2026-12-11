# The sprint to Build 62

Four chats carry the remaining builds to the end of the Build 50 prompt's plan:

- the main line;
- lane B (recording and DSD, now free);
- lane C (interchange);
- lane D (scripting).

Lane A never opened, so video (57) moves to lane B. This file extends `docs/PLAN-52-TO-55.md`
and replaces it where they differ. Ambisonics (phase 9) moves from lane C to lane B.

## What is left

| Build | Scope | Owner | Into |
|---|---|---|---|
| 52 | The seven defaults and Build 51's conditional rows | main line, with B, C and D parts | `build-52` |
| 53 | Immersive phases 1 to 3 | main line (1, 3), B (2) | `build-53` |
| 54 | Immersive phases 4 to 6 | main line (4, 6), D (5) | `build-54` |
| 55 | Immersive phases 7 to 9 | C (7), B (9), D (8) | `build-55` |
| 56 | Control surfaces: HUI, then Mackie Control, over MIDI | D | `main` |
| 57 | Video | B | `main` |
| 59 | Interchange (under way) | C | `main` |
| 60 | Scripting and Extensions (under way) | D | `main` |
| 61 | Music tools: clip launcher, Sketch window, score editing and printing, MusicXML | C | `main` |
| 62 | Collaboration: `docs/DESIGN-collaboration.md` only, then the owner picks the storage | main line | `main` |

## Order for each chat

Each chat works its list top to bottom, and moves to the next item once its pull request is
open.

| | Main line | Lane B | Lane C | Lane D |
|---|---|---|---|---|
| 1 | 52: reference strip, take lanes, window configurations, hardware inserts | 52: Speech-to-Text | 59: finish | 60: finish |
| 2 | 53: phases 1 and 3; merge and release 52 | 53: phase 2, renderer core | 52: MusicXML import and export (61 reuses it) | 52: MIDI learn and controller mapping, MIDI clock out (56 reuses it) |
| 3 | 54: phases 4 and 6; release 53 | 55: phase 9, ambisonics | 55: phase 7, ADM BW64 | 54: phase 5, binaural |
| 4 | Release 54 and 55; feature map | 57: video | 61: music tools | 55: phase 8, immersive loudness |
| 5 | 62: the collaboration design note | | | 56: control surfaces |

## Rules for every chat

- **Starting point.** Work on your own branch, starting from the latest `origin/build-52`. It
  holds `docs/DESIGN-IMMERSIVE.md`, the speaker layouts, the scene and this file. Merge it,
  or main once Build 52 is on main, again before each pull request.
- **Where pull requests go.**
  - A part of Builds 52 to 55 goes into that build's branch (`build-52` … `build-55`).
  - A whole build (56, 57, 59, 60, 61) goes into `main`.
  - Main accepts only pull requests whose self-tests pass.
  - The main line merges after the owner has tried the build's app: once per build, not once
    per part.
- **Tests first.** Every fix and every item gets a regression test before the code.
  - Self-tests go in your own `tests/<Part>Tests.inc`, in your groups below.
  - Robot steps go in your own `src/testing/Robot<Part>.inc`.
  - Changes to the main window go in your own `src/Main<Part>.inc`.
  - Each needs one include line.
- **Before every push, run:**
  - your groups;
  - group 69;
  - the menus, filemenu and midi robots;
  - `scripts/check-mac-traps.sh`.
  - Before a whole build's pull request, also run a 15-minute chaos soak.
- **Files that aren't yours.** Don't edit the README build list, `docs/FEATURE-MAP.md`, or
  another part's files. The main line writes those from your pull request's description.
- **The pull request description is your release notes.** Each item is marked **Fixed**,
  **Built** or **Deferred**, in one plain sentence. Add:
  - how it was tested;
  - the menu path to try it;
  - every new dependency's licence.
- **Licences.** No vendor licences and no vendor contact. Use open standards, open-source code
  and our own code only. Anything that needs a vendor's agreement is marked Deferred. Don't
  change the project's licensing or its non-commercial status.
- **For the owner.** Instructions are menus and buttons only, with no terminal steps. No audio
  leaves the machine.
- **ARM.** For sizes, use `std::min` and `std::max`, never `jmin` or `jmax` on `size_t` or
  `int64`.

## Self-test groups

| Groups | Part | Owner |
|---|---|---|
| 69 | Build 52 | main line |
| 70, 72, 73, 75 | Immersive phases 1, 3, 4 and 6 | main line |
| 71, 78 | Immersive phases 2 and 9 | lane B |
| 76 | Immersive phase 7 | lane C |
| 74, 77 | Immersive phases 5 and 8 | lane D |
| 93 | Speech-to-Text | lane B |
| 97 | MusicXML | lane C |
| 103 | MIDI learn, controller mapping, MIDI clock | lane D |
| 104 to 106 | Control surfaces (56) | lane D |
| 107 to 109 | Video (57) | lane B |
| 110 to 112 | Music tools (61) | lane C |

Lane B's 90 to 92, lane C's 95 and 96, and lane D's 100 to 102 stay as they are.

## When each build is done

These come from the Build 50 prompt and `docs/DESIGN-IMMERSIVE.md`.

| Build | Done when |
|---|---|
| 52.4 Speech-to-Text | Runs on the Mac on Core ML with an openly licensed model, named with its licence. It gives a transcription lane, text search and Separate Clip by Word. No audio leaves the machine. Speaker labels and sentence splitting come later. |
| 53 to 55 | The tests in `docs/DESIGN-IMMERSIVE.md` section 4 pass, with each phase's tolerances. |
| 56 | A HUI or Mackie emulator moves faders and the transport, and receives level and name feedback. EUCON, Avid Control and Oasis are out of scope: they need vendor agreements. |
| 57 | Three video tracks with playlists play in sync with audio, and the overlay matches session timecode. Also built: several codecs per track, the Video Universe window, offline video satellite tracks, advanced video editing, and IMX, AVC-Intra and DNxHD 440 on MXF through FFmpeg (LGPL). |
| 59 | Each format round-trips a test session with clip positions within one sample at the session rate. |
| 60 | A script runs a macro that adds a track, renames it and bounces. Macros survive a restart, and an example extension loads. |
| 61 | A launched scene starts on the next bar. A score edit changes the MIDI clip and prints to PDF. |
| 62 | `docs/DESIGN-collaboration.md` only: storage location, identity, and what leaves the machine. The owner picks the storage, and nothing is built before that. |
