# Extensions, scripts and macros: the interface

Tonkori DAW can be extended without touching its code. There are three ways, from the simplest:

- **Macros**: a list of actions, recorded (Actions > Record Macro) or put together in Window > Actions List.
- **Scripts**: JavaScript, written and run in Actions > Script Console, kept as files.
- **Extensions**: a folder with a manifest and a script, adding its own actions to the **Extensions** menu. Like Pro
  Tools 2026.11's Extensions, they work across the whole session rather than on one track, and they are there even
  before a session is open.

All three run on the Mac. Nothing they do leaves it: the script engine (QuickJS, through JUCE) has no network and no
file access of its own; a script reaches the session only through the `tonkori` functions below, and the Claude
Assistant is not involved.

This page is the documented interface: interface version **1** (`"tonkoriExtension": 1` in a manifest,
`tonkori.apiVersion` in a script).

## Actions and their IDs

Everything Tonkori can be told to do is an action with an ID. **Window > Actions List** (Ctrl-Opt-Cmd-A) shows every
one, with its ID in the third column; type in the filter box to find one by name, ID, category or key.

| Kind | ID | Example |
|---|---|---|
| A menu command | its category and name | `file.exportMix`, `track.insertAudioTrack`, `edit.rename`, `clip.warpMarkersOnTheAttacks` |
| A session tool | `tool:` and its name | `tool:add_track`, `tool:set_clip`, `tool:export_mix` |
| A macro | `macro.` and its uid | `macro.3f2c...` (run a macro by name with `tonkori.runMacro`) |
| A script | `script.` and its file name | `script.Number my tracks` |
| An extension's action | `ext.`, the extension's id, and the action's id | `ext.studio.tonkori.session-tools.numberTracks` |

A command's ID does not change when a later build renames the command, so macros, scripts and extensions keep
working.

### Commands that take values

Most commands act on the selection, as from the menu. A few open a dialog; given values, they run without it:

| Command | ID | Values |
|---|---|---|
| Rename | `edit.rename` | `name`: the selected clip's or track's new name |
| Export Mix | `file.exportMix` | `name` (the file's, in the Exports folder; a number is added rather than writing over a file), `format` (`wav`, `aiff`, `caf`, `flac`, `alac`, `aac`, `mp3`, `ogg` or `opus`), `bits` (16, 24 or 32), `range` (`session`, `loop` or `selection`) |
| Insert Audio Track, Insert MIDI Track | `track.insertAudioTrack`, `track.insertMidiTrack` | `name` |
| Track Comment | `track.trackComment` | `comment` |

A command run without values opens its dialog, as from the menu; in a macro, the next step waits until it is closed.

### Session tools

The tools the Assistant uses are actions too, each with named values: `session_overview`, `track_clips`,
`plugin_parameters`, `midi_notes` (they read); `add_track`, `set_track`, `set_clip`, `split_clip`, `set_send`,
`add_insert`, `set_plugin_parameter`, `bypass_insert`, `add_marker`, `set_loop`, `transport`, `add_midi_note`,
`transpose_midi_clip`, `export_mix`, `measure_mix`, `propose_master` (and `remove_clip`, `remove_insert`,
`remove_midi_notes`). `tonkori.tools()` lists each with what it does and the values it takes.

Tracks are numbered from 1 as in the mixer (buses included), 0 being the master; clips from 1 along their track, in
the order they start.

## Scripts

A script is JavaScript (ES2023). Write one in **Actions > Script Console** and press **Run** (Cmd-Return). **Save**
keeps it in the Scripts folder (Actions > Show the Macros and Scripts Folder), where it becomes an action: it is in
Actions > Scripts and in the Actions List, where it can be given a key.

```js
// Add a guitar track, name it, and bounce the mix
tonkori.run ("track.insertAudioTrack", { name: "Guitar" });
const mix = tonkori.tool ("export_mix", { name: "Guitar idea", bits: 24 });
tonkori.log ("Bounced " + mix.file + ", " + mix.seconds + " s");
```

### The `tonkori` object

| Function | Does | Returns |
|---|---|---|
| `tonkori.run (id, values)` | Runs any action by its ID; `values` is optional | `true` |
| `tonkori.runMacro (name)` | Runs a macro by its name | `true` |
| `tonkori.tool (name, values)` | Runs a session tool | what the tool returns (an object) |
| `tonkori.tools ()` | Lists the session tools | `[{ name, description, values, changes }]` |
| `tonkori.actions (filter)` | Lists the actions, those whose name, ID or category contain `filter` if given | `[{ id, name, category, kind }]` |
| `tonkori.macros ()` | Lists the macros | `[{ name, id, steps }]` |
| `tonkori.session ()` | The session: rate, tempo, length, loop, every track (number, name, fader, pan, mute, solo, clips, inserts, sends), the master's inserts, the markers | an object |
| `tonkori.selection ()` | What is selected | `{ tracks: [numbers], clips: [{ track, clip }] }` |
| `tonkori.select (what)` | Selects tracks and clips (`{ tracks: [1, 2] }`, `{ clips: [{ track: 1, clip: 3 }] }`, `{}` for nothing) | `true` |
| `tonkori.message (text)` | Shows a line in the status bar | |
| `tonkori.log (...)` | Writes a line in the Script Console (objects as JSON); `console.log` does the same | |
| `tonkori.ask (title, fields)` | Asks for values in a dialog. Each field: `{ name, label, value, choices }` (`choices`: a list makes it a menu) | `{ name: value, ... }` as text, or `null` for Cancel |
| `tonkori.apiVersion` | The interface version | `1` |

### Errors, limits, Stop

- A call that cannot be done (an action that does not exist, a step that fails, a track that is not there) throws an
  `Error` with the reason. `try { ... } catch (e) { tonkori.log (e.message); }` can handle it; an error nobody
  catches stops the script and is reported in the console and the status bar, with the script's line.
- A script stops by itself when its own code has run for **30 seconds** without coming back from Tonkori (an endless
  loop, say). Time spent in Tonkori's hands (a bounce, a render, a dialog you are filling in) does not count.
- **Stop** in the Script Console stops the script that runs.
- Scripts, macros and extension actions run one at a time, in the order they were asked for, on a thread of their
  own: Tonkori stays live while they run. Each change they make is an undo step, as if done by hand.
- A macro may run other macros, scripts and extension actions, 16 deep at most.

## Extensions

An extension is a folder whose name ends in `.tkext`, holding a manifest, `extension.json`, and the script it names.

```
Session Tools.tkext/
    extension.json
    main.js
```

### The manifest

```json
{
  "tonkoriExtension": 1,
  "id": "studio.example.track-tools",
  "name": "Track Tools",
  "version": "1.0.0",
  "author": "Your name",
  "description": "What it is for, in a line.",
  "main": "main.js",
  "actions": [
    { "id": "numberTracks", "name": "Number the Selected Tracks", "function": "numberTracks",
      "description": "Puts 01, 02... before the selected tracks' names." }
  ]
}
```

| Field | Required | What it is |
|---|---|---|
| `tonkoriExtension` | yes | The interface version it is written for: `1`. A higher number is refused (made for a newer Tonkori) |
| `id` | yes | A unique id in reverse-domain form: letters, digits, dots, `-` and `_`, with at least one dot |
| `name` | yes | Its name in the Extensions menu (80 characters at most) |
| `version`, `author`, `description` | no | Shown in its submenu |
| `main` | no | Its script, a `.js` file in its own folder (`main.js` if left out) |
| `actions` | no | Up to 200 actions: each an `id` (letters, digits, `-`, `_`), a `name`, the `function` in the script that does it, and a `description` |

### Its script

The script runs once when the extension loads. It defines a function for each action, and it may define two more:

```js
function numberTracks (values) {          // an action: values are what it was given (an object, empty from the menu)
  const all = tonkori.session ().tracks;
  tonkori.selection ().tracks.forEach ((number, i) => {
    const track = all.find (t => t.number === number);
    tonkori.tool ("set_track", { track: number, name: String (i + 1).padStart (2, "0") + " " + track.name });
  });
}

function onSessionOpened (session) {      // optional: { name, file } of the session that just opened
  tonkori.log (session.name + " is open");
}

function onSessionClosed () {}            // optional
```

An extension has the whole `tonkori` object, and one of its own:

| `extension.` | What it is |
|---|---|
| `id`, `name`, `version` | From its manifest |
| `folder` | Its folder's path (empty for one inside the app) |
| `settings.get (key, fallback)` | A value it kept, or `fallback` |
| `settings.set (key, value)` | Keeps a value (text, number, true or false, a list or an object), across launches |

### Where they come from

- **Inside the app**: Session Tools, the example. It loads at every launch.
- **The Extensions folder**: Extensions > Show the Extensions Folder opens it in the Finder
  (`~/Library/Application Support/Tonkori DAW/Extensions`). Put a `.tkext` folder there, then choose
  Extensions > Reload Extensions. An extension there with the same id as one inside the app replaces it, so
  Extensions > Copy the Example Extension to the Extensions Folder gives you Session Tools to read and change.

### What it gets

- A submenu of the **Extensions** menu with its actions, even with no session open.
- Its actions in Window > Actions List, where each can be given a key, added to a macro or run; and from any script,
  as `tonkori.run ("ext.<its id>.<action id>", values)`.
- A JavaScript world of its own: its functions and variables stay between calls, and nothing it defines reaches
  another extension or a script.

### When it does not load

An extension that cannot load is shown in the Extensions menu as "(not loaded)" with the reason, and in the Script
Console; the others load. The reasons: no `extension.json`, or one that is not valid JSON; no id or name; a newer
interface; a `main` outside its folder; its script missing, or larger than 4 MB; a syntax error; an action naming a
function the script does not define; another extension with the same id; and a script that runs for more than
10 seconds when it loads.

An extension is a script, not compiled code: a fault in it stops it and never the session.

## Macros

A macro is a `.tkmacro` file (JSON) in the Macros folder, one per macro:

```json
{ "tonkoriMacro": 1, "uid": "3f2c0a...", "name": "Add, name and bounce", "created": "2026-12-11T09:30:00.000-05:00",
  "steps": [ { "action": "track.insertAudioTrack" },
             { "action": "edit.rename", "values": { "name": "Lead" } },
             { "action": "file.exportMix", "values": { "name": "Lead bounce", "format": "wav", "bits": 24, "range": "session" } } ] }
```

Every macro in the folder is read at launch. A recorded Export Mix plays back into the Exports folder, at the
session's rate, with the dither chosen last in Export Mix.

## The example: Session Tools

Its four actions show the interface at work: **Number the Selected Tracks** (the selection, `set_track`),
**Add a Vocal Track Set** (`add_track` with a bus, `set_send`, names kept in `extension.settings`),
**Bounce the Mix with Today's Date** (`ask`, `export_mix`) and **Write a Session Report to the Console**
(`session`, `log`). Its source is `resources/extensions/session-tools.tkext` in this repository.
