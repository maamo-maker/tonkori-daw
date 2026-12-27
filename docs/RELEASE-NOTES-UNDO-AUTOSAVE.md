# Undo after an autosave

| Item | State |
|---|---|
| With automation on a track, the next Undo after an autosave or a save could seem to do nothing. The autosave notes where each automated control was left by hand, and that note was written as an undo step of its own whenever the cursor had come to rest somewhere else since the last one. Undo then took back the note, and the edit only at the second press. It is no longer an undo step: Undo takes back your last edit. | Fixed |

Engine patch 0039. Tested in group 47 with the three snapshots corrected before it (a plug-in's settings, its bus layout, the built-in synth's matrix).
