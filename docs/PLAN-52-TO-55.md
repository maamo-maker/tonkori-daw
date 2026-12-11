# Builds 52 to 55 on four branches

`docs/SPRINT-TO-62.md` extends this plan to Build 62 and replaces it where they differ (ambisonics, phase 9, moved to lane B).

The aim: Builds 52, 53, 54 and 55 released today. Four chats work at once. The main line owns
the build branches and releases; each lane builds parts that go into a build branch.

## How parts move

- A lane works on its own branch, starting from the latest `main`.
- It opens a pull request into the build branch named for its part (`build-52`, `build-53`,
  `build-54` or `build-55`), not into `main`. The main line merges it there.
- Once a build branch holds all its parts, the main line opens one pull request from it into
  `main`. CI builds and tests that PR. The owner tests that build's app once, and the main line
  merges it.
- A build's numbers and the README build list stay one entry per build. Lane parts are named
  in that build's release notes.
- Each part keeps its code in new files: its self-tests in its own `tests/<Part>Tests.inc`, and
  its robot steps in its own `src/testing/Robot<Part>.inc`. Each needs one include line in
  `tests/EngineSelfTest.cpp` and `src/testing/Robot.inc`. Changes to the main window go in a
  `src/Main<Part>.inc` of its own, with as few lines as it can in `MainComponent`. This keeps
  merges trivial.
- Lanes don't edit the README build list, `docs/FEATURE-MAP.md`, or files owned by other parts.
  Each part's pull request description carries its release-note section (Fixed / Built /
  Deferred, with each dependency's licence).
- Every ground rule stays the same:
  - a regression test is written before every fix, and every part's tests come first;
  - no vendor licences;
  - no audio leaves the machine.
- For the immersive parts, the renderer's math tests come before any interface.

## Who does what

| Branch | Build 52 part | Immersive parts (Builds 53 to 55) |
|---|---|---|
| Main line | Reference strip A/B with loudness matching (52.7)<br>Take lanes (52.6, the source–destination layout)<br>Window configurations<br>Hardware inserts<br>Release notes | Step 0: `docs/DESIGN-IMMERSIVE.md` and the shared headers (first, within the hour)<br>Phase 1: scene model and layouts (53)<br>Phase 3: beds and speaker output (53)<br>Phase 4: object panner and automation (54)<br>Phase 6: fold-down and monitor section (54)<br>Integration, soak tests and every release |
| Lane B (recording and DSD, free now) | 52.4 Speech-to-Text:<br>• whisper.cpp (MIT), with an openly licensed Whisper model<br>• Core ML on the Mac, the CPU elsewhere<br>• a transcription lane, text search and Separate Clip by Word | Phase 2: renderer core, the BS.2127 object path against EAR's reference vectors (53) |
| Lane C (interchange) | Finish Build 59 first, then the MusicXML row (52) | Phase 7: ADM BW64 import and export (55)<br>Phase 9: ambisonics, ambiX third order and B-format files (55) |
| Lane D (scripting) | Finish Build 60 first, then MIDI learn and MIDI clock out (52) | Phase 5: binaural monitor (SOFA, a shipped openly licensed HRTF set, personal-HRTF import) (54)<br>Phase 8: immersive loudness (55) |

Immersive parts start from branch `immersive-base`: the design note and the shared headers
(`src/immersive/Layouts.h`, `src/immersive/Scene.h`). No immersive feature code is written
before that branch exists. Until then, each lane works on its Build 52 part.

## Self-test groups

| Group | Part | Owner |
|---|---|---|
| 69 | Build 52 | main line |
| 70 | Phase 1: scene and layouts | main line |
| 71 | Phase 2: renderer core | lane B |
| 72 | Phase 3: beds and output | main line |
| 73 | Phase 4: panner | main line |
| 74 | Phase 5: binaural | lane D |
| 75 | Phase 6: fold-down and monitor | main line |
| 76 | Phase 7: ADM | lane C |
| 77 | Phase 8: loudness | lane D |
| 78 | Phase 9: ambisonics | lane C |
| 93 | Speech-to-Text | lane B |
| 97 | MusicXML | lane C |
| 103 | MIDI learn and MIDI clock out | lane D |

Lane B's 90 to 92, lane C's 95 and 96, and lane D's 100 to 102 stay as they are.

## Order of release

1. **Build 52:** when the main line's part and the three lanes' Build 52 parts are merged into
   `build-52`.
2. **Build 53:** phases 1 to 3, with the 30-minute soak test (64 moving objects, a 64-sample buffer).
3. **Build 54:** phases 4 to 6.
4. **Build 55:** phases 7 to 9, then the immersive rows in `docs/FEATURE-MAP.md`.

Each build costs one CI run on its pull request and one on `main`, about 40 minutes each.
Four builds in a row set the day's floor at roughly five hours of CI, so each lane's parts
need to land by mid-afternoon.
