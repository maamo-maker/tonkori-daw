# Actions, macros and scripts

Everything Tonkori can be told to do is an action with a name, an ID and, if you want, a key. A macro is a list of them. A script decides what to do. An extension adds actions of its own.

## The Actions list

{{Window > Actions List...}} shows every action: the commands of the menus, the tools the Assistant works with, and your macros, scripts and extensions. Type in the filter to find one by its name, ID, category or key.

| Button | What it does |
|---|---|
| Run | Runs the chosen action. A double-click does too |
| Key... | Press a key for it. If another action had that key, it says which, and that one lets it go |
| Remove Keys | Takes its keys away |

An action keeps its ID when a later build gives it another name, so a macro made today goes on working.

## Macros

1. {{Actions > Record Macro}}.
2. Do the things, by menu, key or toolbar. What you type into a dialog is kept with the step.
3. The same command again, now named **Stop Recording Macro**. Give it a name.

It is then in {{Actions > Macros}} and in the Actions list, where it can have a key. The list also edits it: add a step, move it, remove it, or change its values. A dialog you cancelled leaves no step.

Macros are files, in a folder that {{Actions > Show the Macros and Scripts Folder}} opens. They belong to this Mac and are there for every session.

## Scripts

{{Actions > Script Console...}} is for JavaScript. Write a script, press [[Cmd Return]] to run it, and save it to have it in {{Actions > Scripts}} and in the Actions list.

```js
// put a number before the name of every selected track
const names = {};
tonkori.session().tracks.forEach (t => names[t.number] = t.name);
tonkori.selection().tracks.forEach ((track, i) =>
    tonkori.tool ("set_track", { track: track, name: (i + 1) + " " + names[track] }));
```

| A script can | With |
|---|---|
| Run any action, with values | `tonkori.run ("track.insertAudioTrack", { name: "Vocal" })` |
| Run a macro | `tonkori.runMacro ("My macro")` |
| Use the session's tools | `tonkori.tool ("add_marker", { ... })` |
| Ask for values, in a dialog | `tonkori.ask ("Bounce", [{ name: "take", label: "Take" }])` |
| Say something | `tonkori.log (...)`, in the console, or `tonkori.message (...)`, in the status bar |

A script has no way to the network or to your files. One that never comes to an end is stopped after 30 seconds of its own work. Tonkori stays live while it runs, and each change it makes is a step of Undo, as if you had made it by hand.

## Extensions

An extension is a folder ending in `.tkext`: a description and a script. Its actions are in the **Extensions** menu, which works with no session open.

**Session Tools** comes with Tonkori: number the selected tracks, add a set of vocal tracks with their bus, bounce the mix with today's date, and write a report of the session. {{Extensions > Copy the Example Extension to the Extensions Folder}} gives you a copy to change. {{Extensions > Reload Extensions}} reads them again.

The interface is written down in `docs/EXTENSIONS.md`, in the source.
