# Audit: lane D, scripting and Extensions (build 60 in the Build 50 prompt)

Audited at commit `94bd868` (main after Build 51, #5), before any code was changed. Each item of the "scripting and
Extensions" row was searched for under its own name and under the names it could have in the code (action, command,
macro, recorder, script, JavaScript, Lua, console, extension, plug-in format, key mapping, shortcut, custom action).

| Item | Status | Evidence | What is missing |
|---|---|---|---|
| Actions list | Partial | `src/MainComponent.cpp:44` `commandTable()`: every menu command has a name, a category and default keys (the "every action has a name" that Build 50 and 51 left); `src/ui/SettingsWindow.h:341` Settings > Shortcuts shows them by category in JUCE's key editor | A window that lists every action in one place (menu commands, the session tools, and the macros, scripts and extension actions to come), searchable by name, category or key, that runs the one chosen; and an ID for each command that stays the same from build to build (the command numbers in `src/MainComponent.h:103` shift whenever one is added in the middle, so a macro or script cannot be keyed to them) |
| Macro recorder | Absent | No macro, recorder or custom-action code in `src/` (`git grep -i macro` finds only a comment in `src/notes/NotesCore.h:22`) | Recording the commands run (menu, key, toolbar, the list) into a named macro, the values typed into their dialogs with them; macros kept as files that survive a restart; running, editing, renaming and deleting them |
| Scripting (a script that runs a macro) | Absent | No script engine in `src/`; `juce_javascript` is not linked (`CMakeLists.txt:173`). The closest thing is the Assistant's tool layer: `src/ai/AiDawTools.h:150` `dawTools` (add_track, set_track, set_clip, split_clip, set_send, add_marker, set_loop, transport, MIDI notes...) and `src/MainComponent.cpp:3565` (measure_mix, propose_master, export_mix), each a named operation with typed values that changes the session in one undo step | A script language on the Mac, an API that runs any action with values, macros and those tools, a console to write and run scripts, scripts kept as files and run as actions, and a time limit so a script that never ends cannot hang the app |
| Keyboard-assignable edit functions | Partial | Settings > Shortcuts (`src/ui/SettingsWindow.h:386`, `juce::KeyMappingEditorComponent`) assigns keys to every command of the table, per key set (`src/ui/KeyProfiles.h:29`), saved in the preferences (`src/MainComponent.cpp:4905`) | (1) Edit functions that live only in right-click menus have no command, so no key: clip mute (`src/ui/ArrangeView.cpp:4484`), offline time and pitch and its restore (`:4523`, `:4524`), follow the session tempo, warp markers on the attacks, quantise the warp markers to the grid or half way, clear warp (`:4557` to `:4563`), select the whole track's clips (`:846`), track mute (`:849`), solo, mute and record safe (`:876` to `:878`), duplicate track (`:884`), track comment (`:896`). (2) Macros, scripts and extension actions, once they exist, need keys too. (3) No search and no conflict warning when assigning a key (Pro Tools' Keyboard Shortcuts window has both) |
| Extensions plug-in format with a documented interface | Absent | No extension loader, folder or menu in `src/`; plug-in formats are AU, VST3 and Tonkori's own processors (`src/MainComponent.cpp:402`), all audio inserts on a track | A format for tools that work across the session rather than on one track, with a documented interface, loaded at launch, with a menu of their own that works with no session open, and an example that loads |

## "Extensions", defined

The build prompt names the item; Avid defines it. Pro Tools 2026.11 (November 2026) introduced Pro Tools Extensions:
a plug-in format separate from AAX, for tools and services that work across several tracks or the whole session
rather than inside one track's signal chain, reached from an Extensions menu in the menu bar and available even
when no session is open (Avid's announcement, Mix and Production Expert's reports of 12 and 9 November 2026). Avid's
SDK for it is a vendor agreement, and its first extensions are partner integrations (Pro Sound Effects, Soundly,
Splice, SoundFlow, Pibox, Forte), which the prompt puts out of scope.

Tonkori's version, as built in this lane:

1. **The format.** A folder whose name ends in `.tkext`, holding `extension.json` (the manifest: interface version,
   id, name, version, author, description, the script file, and its actions) and the script it names. It is
   documented in `docs/EXTENSIONS.md`, with the scripting API it shares with scripts.
2. **Where they load from.** At launch, the extensions inside the app and those in
   `~/Library/Application Support/Tonkori DAW/Extensions`. Each runs in a script engine of its own, with the same
   time limit as scripts, so a broken or endless one stops itself and the rest load.
3. **What they can do.** Anything a script can (run any action with values, macros, the session tools, read the
   selection, ask for values in a dialog), across the whole session. Their actions are in the **Extensions** menu,
   which works with no session open, and in the Actions list; each can have a key, be recorded into a macro and be
   run from a script. An extension may also answer when a session opens or closes.
4. **Not compiled code.** An extension is a script, not a library loaded into the app: a compiled extension would run
   inside Tonkori's own process, where a fault in it takes the session down, which rule 1 of the prompt forbids.
5. **The example.** "Session Tools" ships inside the app and loads at every launch.

## Definitions taken for the rest of the row

- **Actions list**: Reaper's Action List (its "every action scriptable" is Tonkori's spine in the README): every
  action, its ID and its keys in one filtered list, with Run, a key to assign, and the macros built there.
- **Macro recorder**: Pro Tools has none of its own (SoundFlow's macros, now a panel in Pro Tools 2025.10, are a
  partner's); Reaper's custom actions are lists of actions. Tonkori records what is done into such a list.
- **Script language**: JavaScript (ES2023), through the QuickJS engine that JUCE 9 already ships as its
  `juce_javascript` module (MIT): no new dependency, nothing leaves the Mac.
- **Bounce** (in "a script runs a macro that adds a track, renames it and bounces"): Bounce Mix, Pro Tools' name for
  what Tonkori's File > Export Mix does: the mix through the master written to a file.

## Out of scope here, as the build prompt says

- Partner integrations (Splice, Soundly and the like).
- Avid's own Extensions SDK and its PTSL scripting protocol: vendor agreements (rule 6).
