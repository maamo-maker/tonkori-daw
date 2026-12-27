# What's new: Undo after an autosave

## Fixed

| Item | What was wrong | Tested by |
| --- | --- | --- |
| Undo after an autosave or a save, with automation in the session | The autosave notes where each automated control was left by hand. When the cursor had come to rest somewhere else since the last one, that note became an undo step of its own, so the next Undo seemed to do nothing and only the second took your edit back | Self-test 47, robot `menus` |

## Licences

Engine patch 0039. No new dependency.
