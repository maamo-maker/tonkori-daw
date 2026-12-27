# Updating the Tonkori DAW user's manual

The manual is read in two places, from the same files:

- **In the app**, Help > User's Manual. The build packs this folder into one HTML file (`tools/pack.py`), puts it in the
  app and tests it (self-test group 208). It needs no connection, and it is always the edition of that build.
- **As one page with a fixed address**, updated in place: only the files that change are sent again, and every reader sees
  the new edition at the same link.

## What each file is

| File | Made by | Change it when |
|---|---|---|
| `manual.json` | hand | a chapter is added, renamed or moved; every new edition (edition number, build, date, list of changes) |
| `chapters/*.md` | hand | the app's behaviour in that chapter changes |
| `ref/menus.json`, `ref/schemes.*`, `ref/measures.json`, `ref/edition.json` | `tools/build_ref.py`, from the source | every new build |
| `ref/fx.json`, `ref/presets.json`, `ref/chains.json`, `ref/shots.json`, `shots/*.webp` | `tools/build_app.py`, from a run of the app | every new build. The pictures are in the repository, since the app carries them: 11 MB, so send them once per edition and not per try |
| `index.html`, `img/*` | `tools/assemble.py`, from `tools/index.template.html` | the page's design changes, or the app's loading image or tree mark changes |
| `fig/*.svg` | `tools/make_figs.py` | a drawing changes |
| `manual.js` | hand | the reader itself changes. A file it loads goes through `text()` or `asset()`, so that the packed manual finds it |
| `vendor/marked.min.js` | marked 4.3.0, MIT | never by hand: the Markdown library, for the packed manual |

Ranges, defaults, presets, menus and pictures are never typed by hand. They come out of the app.

## For a new build of the app

1. Get the source at the build's commit: `maamo-maker/tonkori-daw`, branch `main`, and build the app.
2. Run its photographer: `--robot manual dir=RUN` with `TONKORI_MANUAL_PICS=1`. It plays a song, opens every window, every
   dialog and every plug-in in Paper and in Ink, and writes `RUN/pics` and `RUN/*.json`: the menus, the plug-ins with their
   controls and presets, and the chains.
3. Put the manual's files in a folder named `site`, then run in this order:
   - `python3 tools/build_ref.py REPO site`
   - `python3 tools/build_app.py --run RUN --repo REPO --site site`
   - `python3 tools/assemble.py REPO site`
   - `python3 tools/make_figs.py site`
   - `python3 tools/check_manual.py site`
   - `python3 tools/pack.py site REPO/resources/fonts out.html`, then `node tools/open_packed.js out.html`: it opens the packed
     file in Chrome with the network off, visits every chapter and says which pictures did not load
4. The check lists what the words no longer match: a menu path that was renamed, a command with no entry, a control with no
   description, a picture that is missing. Correct the chapters until it says 0 faults.
5. Read the build's release notes and edit the chapters they touch.
6. In `manual.json`: set `edition.version`, `edition.build`, `edition.updated`, add one to `edition.manual`, and add an entry
   at the top of `changes`.
7. Look at the page once, in a light and a dark scheme and at a phone's width. Then send the files that changed to the same artifact.

## A few new pictures

Set `TONKORI_MANUAL_ONLY` to words of the steps you want ("Window: routing,Asks: Export Stems") and run the photographer: it makes
its session, takes those and stops. Then `python3 docs/manual/tools/add_shots.py RUN docs/manual` puts them in, and the rest stay.
The song's parts are WAV files named as its tracks (Kick, Snare, ... Room), in the folder that `TONKORI_MANUAL_AUDIO` names.

## Writing rules for chapters

- `[[Opt Cmd M]]` draws key caps. Alternatives are separated by ` / `. Key order: Ctrl, Opt, Shift, Cmd, key.
- `{{Window > Show/Hide Mixer}}` draws a menu path. Use the exact names in `ref/menus.json`.
- `### {{File > Save}}` starts a command's entry: its name, its keys in the reader's chosen shortcut set, and its path.
- `<div data-ref="keyset"></div>` places the switch between shortcut sets.
- `<figure data-shot="win-mixer"><figcaption>…</figcaption></figure>` places a picture of the app. `shots/win-mixer-paper.webp`
  shows in the light schemes, `shots/win-mixer-ink.webp` in the dark ones.
- `<figure data-shot="win-menu-file">` draws a menu from the data. `win-menu-file--export` draws a submenu.
- `<div data-fx="space"></div>` places a plug-in's facts and picture. `<div data-fxpresets="space"></div>` places its presets.
- A table of controls is a block that starts with three backticks and `fx space`. Each line is `id | name | what it does`; the
  range and the default are filled in. `*` stands for a band's digits, and several ids are separated by commas.
- `<figure data-fig="fig/x.svg">` places a drawing; it takes the reader's scheme colours.
- `<div data-ref="menus"></div>` places a generated table: `menus`, `keys`, `schemes`, `measures`, `processors`, `chains` or `changes`.
- A blockquote that starts `**Note**`, `**Caution**` or `**Recording**` becomes a band of light, ochre or vermilion.
- A chapter starts with one `#` title. Its sections are `##`. A link to a chapter is `[text](#chapter-id)`.
- Describe only what is in the build. Work still in pull requests is left out.
