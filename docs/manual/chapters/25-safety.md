# When something goes wrong

The first rule of the app is that a session stays up. This chapter says what happens when a plug-in crashes, when the app itself stops, and how to get back to where you were.

## A plug-in crashes

Every call into a third-party plug-in runs under a guard: processing audio, loading, saving or restoring its state, preparing, opening its window. A bad memory access, an abort, a trap or an exception inside the plug-in stops that plug-in only.

- Its track carries on without it. The audio passes through unprocessed.
- Its window closes and its slot reads "(crashed)".
- A message says what happened.
- Its last saved settings stay in the session.

The dead plug-in is never called again. Quit and reopen the app before using it again.

**Crashed plug-ins are remembered.** Loading one again asks first, and says when and how it crashed.

## Give a plug-in a process of its own

For a plug-in you do not trust, right-click its insert and choose **Run in its own process**. If it crashes or hangs, only its helper goes. The session plays on, the insert lets the sound through, and **Restart** brings it back with its last settings.

{{Settings > Audio}} can do this for every new plug-in.

## A job that takes too much memory

Anything that works behind a progress window is watched: exports, renders, imports, Separate Stems, Convert to MIDI, warping. If the app comes to hold more than about two thirds of the Mac's memory while the job runs (three quarters on a Mac with 16 GB or less), the job is stopped, as if you had pressed Cancel. The session stays as it was, and a message says what was reached. A session that already holds a lot is given room above that.

## Autosave

An autosave is written every minute, when something has changed, in the background. It goes to the session's "Session File Backups" folder as "*name* (autosave).tki". It never writes over the session itself.

If the app did not quit normally, the next launch says so. It names the last action, offers the autosave when it is newer than your last save, and shows the crash report. If you take the autosave, the saved version is kept as a backup.

## Backups of every save

Every Save keeps the previous version in "Session File Backups". The last 30 of each session are kept.

| To | Choose |
|---|---|
| Go back to the last save | {{File > Revert to Saved}} |
| Go back to an earlier one | {{File > Revert to Backup}}, then the version |

## Missing files and plug-ins

- A clip whose file is missing is still placed, offline. It plays once its file is where the clip expects it.
- A file that reappears at its path is read again.
- {{File > Export > Missing Plug-ins Report...}} lists the plug-ins this Mac could not find.

## Cancel

Every render, export, conversion and measurement has a **Cancel**, and [[Esc]] does the same. A cancelled job leaves no half-written file. A session you ask to open while a job is running opens when the job is done.

## Reports

Crash reports go to `~/Library/Logs/Tonkori DAW`. In Finder choose **Go > Go to Folder...** and paste that path. A report holds the version and build, the last 40 actions, and the stack of the thread that stopped.

When a crash happened inside a plug-in's own code that the app cannot guard, such as its window's drawing, the report names the plug-in, and the next launch sets that plug-in aside.

A **freeze report** is written to the same folder when the interface stops responding for 10 seconds. It says what the interface was doing.

## What to send when you report a problem

1. The newest file in `~/Library/Logs/Tonkori DAW`.
2. The build number, from {{Tonkori DAW > About Tonkori DAW}}.
3. What you were doing, in a sentence.

## How the app is tested

Each build is tested before it is published, on the Mac that builds it.

- **Self-tests** prove the engine's claims: bit-identical playback of untouched audio, the meters' ballistics, every processor's figures, every file format read back.
- **Robots** drive the real app on a virtual audio device. One runs every File menu function in turn. One runs every command in every menu three times while playing. One edits at random while playing: moving and splitting clips, inserting and removing plug-ins, automation, undo and redo, saving and reopening, exports.

The results ship with each release.

## Try it

1. Make a change and wait a minute.
2. In Finder, open the session's "Session File Backups" folder. The autosave is there.
3. Choose {{File > Revert to Backup}} and look at the list of versions.
