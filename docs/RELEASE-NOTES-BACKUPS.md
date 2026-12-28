# What's new: a session's backups are its own

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| A session listed the backups of another | Backups sit together in Session File Backups and were found by the start of their name. With "Song" and "Song Mix" in one folder, File > Revert to Backup of "Song" also offered the versions of "Song Mix", with nothing to tell them apart. A session now lists only those made from it | Self-test 239 |
| Saving one session deleted backups of another | A session keeps its last 30 backups and 20 autosaves. "Song" counted those of "Song Mix" as its own, so each save of "Song" could delete the oldest of "Song Mix". Each session now tidies up only its own. The sessions themselves were never touched | Self-test 239 |
| The autosave was listed as a backup | The newest autosave appeared among the backups by its time alone, and could be deleted with the old ones. It is in the list's own Autosaves section, and saving never deletes it | Self-test 239, robot `filemenu` |
| Two saves in one second kept one backup | The second took the first one's name and replaced it. Both are now kept | Self-test 239 |

## What this explained

The File menu robot was stopped at its time limit on some Macs while exporting. The autosave had fallen between two of its steps, Revert to Backup went back to it, and the session was an hour long from an imported clip. The export itself was as fast as ever. The robot now says so if it ever goes back to the wrong version.

## Deferred

Backups deleted this way before this version cannot be brought back by Tonkori. A disk backup may still have them, in the Session File Backups folder beside the session.

## Licences

No new dependency.
