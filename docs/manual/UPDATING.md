# Updating the Tonkori DAW user's manual

The manual's source is this folder. The owner reads it as one published page (a Claude artifact titled
"Tonkori DAW user's manual") with a fixed address: an update publishes only the files that changed, to that
same artifact, and every reader sees the new edition at the same link.

To read it from a checkout, serve this folder with any local web server and open `index.html` (the page loads
its chapters, so opening the file straight from disk shows nothing).

## What each file is

| File | Made by | Change it when |
|---|---|---|
| `manual.json` | hand | a chapter is added, renamed or moved; every new edition (edition number, build, date, list of changes) |
| `chapters/NN-name.md` | hand | the app's behaviour in that chapter changes |
| `ref/menus.json`, `ref/schemes.json`, `ref/schemes.css`, `ref/measures.json`, `ref/edition.json` | `tools/build_ref.py` | every new build |
| `index.html`, `img/*` | `tools/assemble.py` (from `tools/index.template.html`) | the page's design changes, or the app's loading image or tree mark changes |
| `fig/*.svg` | `tools/make_figs.py` | a drawing changes |
| `manual.js` | hand | the reader itself changes |

`ref/base-tokens.txt` is a working file for `assemble.py`. It is not committed and not published.

## For a new build of the app

From the repository's root, at the build's commit:

1. Run, in this order:
   - `python3 docs/manual/tools/build_ref.py . docs/manual`
   - `python3 docs/manual/tools/assemble.py . docs/manual` (needs ImageMagick; it prints a note if `manual.json` names another build)
   - `python3 docs/manual/tools/make_figs.py docs/manual`
2. Read the build's release notes (`docs/RELEASE-NOTES.md` points to them) and edit the chapters they touch.
   A new feature gets a new chapter file and one entry in `manual.json`.
3. In `manual.json`: set `edition.version`, `edition.build`, `edition.updated`, add one to `edition.manual`,
   update the cover's `lead` if it names the build, and add an entry at the top of `changes`.
4. Run `python3 docs/manual/tools/check_manual.py docs/manual`. It names every menu path in a chapter that is no
   longer in the app's menus, every key that changed, and every link, drawing or picture that is missing.
5. Look at the page once, at a desktop width and a phone's.
6. Commit by pull request, then publish the changed files to the same artifact.

## Writing rules for chapters

- `[[Opt Cmd M]]` draws key caps. Alternatives are separated by ` / `. Key order: Ctrl, Opt, Shift, Cmd, key.
- `{{Window > Show/Hide Mixer}}` draws a menu path. Use the exact names in `ref/menus.json`.
- `<figure data-fig="fig/x.svg"><figcaption>…</figcaption></figure>` places a drawing; it takes the reader's scheme colours.
- `<figure class="dark wide" data-img="img/x.jpg">…</figure>` places a picture.
- `<div data-ref="menus"></div>` places a generated table: `menus`, `keys`, `schemes`, `measures` or `changes`.
- A blockquote that starts `**Note**`, `**Caution**` or `**Recording**` becomes a band of light, ochre or vermilion.
- A chapter starts with one `#` title. Its sections are `##`. A link to a chapter is `[text](#chapter-id)`.
- Describe only what is in the published build. Work still in pull requests is left out.

## What the page loads from outside

- `marked` 4.3.0 (MIT), from jsDelivr, turns the chapters' Markdown into the page. Without it the reader falls back
  to a plain renderer of its own.
- Instrument Sans and Geist Mono (SIL Open Font License), from Google Fonts: the app's two bundled faces.

## Screenshots

Edition 1 has no screenshots of the running app. The build Mac's robots already photograph the app's windows
in both schemes (the "shots" robot). To add them: take those pictures from a build's run, put them in `img/`,
and place them with `<figure class="wide" data-img="img/…">`.
