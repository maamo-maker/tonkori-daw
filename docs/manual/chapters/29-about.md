# About this manual

This manual describes Tonkori DAW as it is in one build. The build is named in the bar at the foot of this page and on the cover. When the app changes, the manual is updated in place, at the same address.

## How it is made

The manual is a small set of files.

| File | What it is |
|---|---|
| `manual.json` | The contents: the parts, the chapters, the edition and the list of changes |
| `chapters/*.md` | One plain-text file for each chapter |
| `ref/*.json` | The menus, the four shortcut sets, the eight schemes and the measures, read from the app's source |
| `fig/*.svg` | The drawings, made by a script to the app's own measures |
| `img/*` | The app's loading image, and plates cut from it |
| `index.html`, `manual.js` | The page that reads all of the above |

The page draws itself from these files each time it is opened. Changing one chapter means changing one file.

## What comes straight from the app

Three things are generated, so they cannot drift from the app.

- **Every menu and every shortcut** comes from the app's command table and its key sets.
- **The eight schemes** you can dress this page in are the app's palettes, colour for colour.
- **The measures** are the app's Modulor ladders.

The illustrations are the app's own: its loading image, its tree mark, and Lapidary's microphone portraits. The diagrams are drawn to the app's measures and take the colours of the scheme you choose.

## How it is updated

For a new build:

1. The reference files are generated again from the new source: `tools/build_ref.py`.
2. The page and the plates are assembled again: `tools/assemble.py`, then `tools/make_figs.py`.
3. The chapters that the build changes are edited. A new feature gets a new chapter file and one line in `manual.json`.
4. The edition number and the list of changes in `manual.json` are brought up to date.
5. The changed files are published to the same address.

The chapter text is written from the app's README and its release notes, and checked against the source.

## What is in this edition

<div data-ref="changes"></div>

## What the manual does not cover

The manual describes what is in the published build. Work that is still in pull requests is left out until it is merged: the later phases of Claude in the DAW, control surfaces, scripting, and the clip launcher.

## What the app is built on

| Part | Used for | Licence |
|---|---|---|
| Tracktion Engine | The audio engine | GPLv3 |
| JUCE | The application framework | AGPLv3 |
| Rubber Band | Time stretching | GPL |
| FFmpeg | Video decoding and encoding | LGPL build |
| LibAAF | Reading AAF | GPL-2.0-or-later |
| Ableton Link | Tempo sync over the network | GPL-2.0-or-later |
| pyaaf2 | The model for the AAF that Tonkori writes | MIT |
| Instrument Sans, Geist Mono | The interface type | SIL Open Font License |
| SOYUZ Microphones Open Technical Dataset | Lapidary's SOYUZ curves and specifications | CC BY 4.0 |

Lapidary's curves for the six classic microphones are measurements read from their makers' published data sheets. Microphone and product names belong to their owners and are used to say what was measured.

Tonkori Immersive is not Dolby Atmos and does not read or write Dolby's proprietary formats.

## Credits

Tonkori DAW is created by Mamoru Kobayakawa. The app's icon and mark are the Tree Mountain Studios tree.

© 2026 Mamoru Kobayakawa.
