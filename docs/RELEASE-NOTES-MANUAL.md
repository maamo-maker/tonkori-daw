# The user's manual: its source in the repository

The owner asked for a user's manual of Tonkori DAW (22 Dec), art-directed along the app's founding idea, and for it
to be updatable. It was made as one published page; this puts its source and its generators beside the app's, so
each build can bring it up to date. Nothing in the app changes: no source file, test or build setting is touched,
and the build number stays as it is.

## Built

| What | State | How it is checked |
|---|---|---|
| The manual, edition 1, for Build 79: 29 chapters in 9 parts (`docs/manual/chapters`), about 24,000 words, written from the README and the release notes | **Built** | Read against the source; 11 statements corrected before the first edition |
| The page: laid out as the Edit window (chapters as track headers, a ruler whose bars are the chapters, an Inspector for the sections, a status bar with the build), in the app's two faces, on the Modulor ladders, in any of the app's eight schemes | **Built** | Looked at in a browser at 1440 and 390 points wide, in Paper and Ink |
| Every menu and every shortcut, in all four sets, read from `commandTable()`, the menu bar and `KeyProfiles.h` by `docs/manual/tools/build_ref.py`: 367 commands in 12 menus | **Built** | The generator reports 0 commands with keys outside the menus |
| The eight schemes and the measures, read from `src/ui/Theme.h` | **Built** | The page's swatches are the palettes, colour for colour |
| Illustrations: the loading image, nine plates cut from its elements, the tree mark, Lapidary's sixteen portraits (`assemble.py`), and nine plans drawn to the app's measures (`make_figs.py`) | **Built** | Each drawing looked at; run again from this folder, the generators reproduce every file byte for byte |
| `docs/manual/tools/check_manual.py`: every menu path a chapter names is in the app's menu table, every key written beside one is that command's key, every link, drawing and picture is there | **Built** | 29 chapters, 193 menu paths, 0 problems |
| `docs/manual/UPDATING.md`: how the manual is brought up to date for a new build | **Built** | |

## Deferred

| What | Why |
|---|---|
| Screenshots of the running app | The robots' pictures could not be fetched where the manual was made. `UPDATING.md` says how they go in |
| The check as a step of the build | It would fail a pull request that renames a menu command until the manual is edited: the owner's choice |
| Chapters for work still in pull requests (the later phases of Claude in the DAW, control surfaces, scripting, the clip launcher) | The manual describes the published build |

## What the page loads, and its licences

- `marked` 4.3.0, MIT: the chapters' Markdown, loaded by the page from jsDelivr. Not part of the app.
- Instrument Sans and Geist Mono, SIL Open Font License: loaded by the page from Google Fonts; the same two faces the app bundles.
- Nothing is added to the app or to its build: no dependency, no licence change.
