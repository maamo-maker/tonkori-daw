# A session opened during an export waits for it

Found by the chaos robot on 15 Dec 2026, in run 251 (#33's run).

## Why it happened

A render, an export, a freeze or a conversion runs behind a progress window. That window keeps the message loop going, so other things can still happen while it is up: a menu command, a session double-clicked in the Finder, or the robot's next step.

The chaos robot pressed Export Stems..., then opened another session while a stem was rendering. Opening it freed the old session's tracks. The export then went on reading the track it had just rendered, and the app crashed (SIGSEGV in Export Stems' folder callback).

## Fixed

- **Opening a session while a job is running waits until the job ends.** The status bar says "Opens <session> when the job in progress ends", and the session opens once the last job is done.
- **Export Stems reads each track's name before rendering it**, not after, so a track that goes during its own render can't be read.

## Tests

Written first:

- **The File menu robot** exports stems and opens another session while one renders, just as chaos did. It needs these to hold:
  - the session is not replaced during the export;
  - the stems are all written;
  - the session that was asked for opens afterwards.

  The robot also runs this File menu pass with freed memory scribbled (MallocScribble).
- **Self-test group 167** checks that jobs behind a progress window are counted, nested jobs too, and that what waits runs once, when the last one ends.

## Try it

1. File > Export > Export Stems..., then choose a folder.
2. While the stems render, open another session from the Finder (double-click a .tki).
3. The export finishes, the status bar says the session opens when the job ends, and then it opens.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
