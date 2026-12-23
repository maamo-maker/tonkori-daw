# The user's manual: in the Help menu, and its source in the repository

The owner asked for a user's manual of Tonkori DAW (22 Dec), art-directed along the app's founding idea, and for it to
be updatable; then for "in detail description of all plugins" and "every file menu"; then (23 Dec) for it to be in the
Help menu. This puts the manual in the app, and its source and generators beside the app's, so each build carries the
manual that describes it. The app changes in one place, Help > User's Manual. The build number stays as it is.

## Built

| What | State | How it is checked |
|---|---|---|
| **Help > User's Manual**, the first item of the Help menu. It opens the manual in your browser from the copy inside the app: every chapter, table and picture, and the search, with no connection | **Built** | Written first: self-test group 208 (the packed file holds all 55 chapters and all 310 pictures, loads nothing from the web, and is found in the app) and a step of the menus robot (the item is first in Help, and its file is in the app that ships) |
| The build packs the manual into one HTML file (`docs/manual/tools/pack.py`), again only when a chapter or a picture changes. The app grows by about 13 MB zipped | **Built** | `tools/open_packed.js` opened it in Chrome with the network off: 56 pages, 355 pictures shown, none missing, no request outside itself |
| The manual, edition 2, for Build 80: 55 chapters (`docs/manual/chapters`), about 67,000 words | **Built** | `check_manual.py`: 0 faults |
| Every command of every menu has its own entry: 477 entries, with what the command asks, what each field means, and its keys in the shortcut set the reader chooses | **Built** | The check fails when a command of the app has no entry, or an entry names a command that is gone |
| All 58 of Tonkori's plug-ins in full: how each works, its 758 own controls with their ranges and defaults, how to use it, its 1,119 factory presets; the 56 factory chains; the engine's classics and the Hardware Insert | **Built** | The ranges, defaults, presets and chains are written out by the app. The check fails when a control has no description |
| Pictures of the app itself, in Paper and in Ink: every window, every plug-in with music passing through it, and the dialogs | **Built** | Taken by the robot below. They are in the repository (`docs/manual/shots`, 11 MB), since the app carries them |
| The manual's photographer, `--robot manual dir=RUN` (`src/testing/RobotManual.inc`): it makes a session, plays it, opens every window, dialog and plug-in in both schemes, and writes the menus, controls, presets and pictures the manual is made from | **Built** | Run here on Linux: 257 steps in 13 minutes, 394 pictures. It is not one of the build's robots and adds no time to a build |
| The page: laid out as the Edit window, in the app's two faces, on the Modulor ladders, in any of the app's eight schemes | **Built** | Every chapter opened in a browser at 1440 and 390 points wide: no error, nothing wider than the page |
| `docs/manual/UPDATING.md`: how the manual is brought up to date for a new build | **Built** | |

## Deferred

| What | Why |
|---|---|
| The check as a step of the build | It would fail a pull request that renames a menu command until the manual is edited: the owner's choice |
| Pictures of the Mac's own file choosers and title bars | The photographer runs on Linux here |
| Chapters for work still in pull requests | The manual describes the build you have |

## What the page loads, and its licences

- `marked` 4.3.0, MIT (`docs/manual/vendor`, with its licence): draws the chapters' Markdown. New in the app, inside the manual's file only; the page online loads the same version from jsDelivr.
- Instrument Sans and Geist Mono, SIL Open Font License: the two faces the app already bundles, copied into the manual's file; the page online loads them from Google Fonts.
- The build uses the Mac's own Python 3, as the shortcut booklet does. No licence change.
