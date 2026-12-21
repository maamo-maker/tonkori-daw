# The MIDI robot's seven failures (Branch 1, 21 Dec)

The owner, 21 Dec: "If they failed then fix them." The MIDI robot had failed seven steps on main and on every branch
since about run 302. None of the causes was in the app. Two were in how the build Mac runs the robots.

## Fixed

- **Speech-to-Text (4 steps).**
  - **Cause:** since the robots moved to a job of their own (run 309), that job's checkout had no `libs/`, so
    Whisper's sample speech (`libs/whisper.cpp/samples/jfk.wav`) wasn't there. The robot made a clip of the missing
    file, Transcribe skipped it, and the robot reported "no transcript yet".
  - **Fix:** the robots' job restores the self-tests job's cached `libs/`, or fetches it if the cache doesn't have it.
- **The File menu robot's two AAF imports.** They read LibAAF's reference AAFs from `libs/` too, and had been passing
  without being tried ("not in a build tree"). They now really run.
- **Consolidate (Cmd-J) rendered the split phrase silent, and Separate Stems (2 steps) failed because of it.**
  - **Cause:** settings carried over from one robot to the next. The menus robot runs every command three times, once
    per selection. So Clip > Convert to MIDI > Mute Source When Converting to MIDI ended up on, and stayed on with the
    app. The chaos robot sometimes switched it back off, which is why it failed in 10 of 14 runs, not every run.
  - **What it did:** the MIDI robot's first Convert Melody to MIDI then muted the phrase. Consolidate rendered the
    muted pieces as silence, as it should, and Separate Stems was given that silence.
  - **Fix:** each robot now starts from the app settings the first robot found. The engine's own settings, including
    its plug-in list, are left alone. The report lists any setting it put back.

## Built

- The robots fail when a test file they need is missing on the build Mac, and name the file.
- The Consolidate step's probe now names what the pieces and the track carry when its render is silent. That is how
  the muted pieces were found (run 330).
- Self-test group 168: what "put back as the first robot found them" changes and what it leaves alone.

## Deferred

Nothing.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
