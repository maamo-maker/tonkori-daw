# The robots: each starts from the settings the first found (Branch 1, 21 Dec; brought up to Build 79 on 22 Dec)

The owner, 21 Dec: "If they failed then fix them." The MIDI robot had failed seven steps on main since about run 302.
None of the causes was in the app. This pull request found them and fixed them; before it was merged, Build 79 fixed
the same three on main another way. On 22 Dec this pull request was brought up to main and reduced to the one thing
main does not have. The app itself does not change.

## Already fixed on main, by Build 79 (taken out of this pull request)

| What | How main fixed it |
|---|---|
| Speech-to-Text's four steps ("no transcript yet") and the File menu robot's two AAF imports that passed untried | `scripts/fetch-fixtures.sh` fetches the files the robots read from the source tree; a step whose file is missing fails and names it. This pull request's own way (the self-tests job's cached `libs/`, `TONKORI_REQUIRE_FIXTURES`) is taken out |
| Consolidate (Cmd-J) rendered the split phrase silent, and Separate Stems failed after it | The menus and the chaos robot put back, as they finish, the settings they changed; Convert Melody to MIDI's step fails if it muted the phrase. This pull request's own check at that step, and its larger probe of the silent render, are taken out |

## Built

| What | State | How it is checked |
|---|---|---|
| Each robot starts from the app's settings as the first robot found them (`src/testing/RobotSettings.h`; the robots step sets `TONKORI_ROBOT_SETTINGS`). Main's put-back runs when a robot finishes. A robot that the watchdog kills when it hangs, or that crashes, never gets there, and until now the robots after it started with whatever it had changed | **Built** | Self-test group 168 (6 checks): a changed setting gets its first value back, one made since goes, one removed comes back, the engine's (its plug-in list) stay, those put back are named, and without the variable nothing happens. Each robot's report names what was put back |
| One definition of "the app's own settings" (the keys that start with `tk`, and the fade presets) for this and for main's put-back | **Built** | Group 168: the fade presets are kept and put back |

## Deferred

Nothing.

## Licences

No new dependency. Nothing about the project's licence or its non-commercial status changes.
