# What's new: Kelvin is now Tonkori Triple Point

Kelvin is renamed **Triple Point of specially prepared ocean water**, "Triple Point" for short. The look and the sound are Kelvin's, unchanged. The rename adds three things: an emblem, a mark on the scale at the triple point of water (273.16 K), and a line for it in the window. It was built on its own branch (pull request `triple-point`) and takes a build number when it merges.

It is under **Tonkori Built-in > Creative & Multi-FX > Triple Point**.

## Built

| Item | Status | Tested by |
|---|---|---|
| T.1 The name | **Built**: "Triple Point" in the effect menu, insert slots, the mixer, automation lanes, the preset browser and the window title. The full name appears only in the effect's own window: "Triple Point" on the header's first line, with "of specially prepared ocean water" beneath it, one size down, in the dim text color, aligned with the name. That second line used to hold the description, which is now the tooltip on both lines. | Group 141: the catalogue name, the full title, and the header's name and tail (aligned, the tail beneath, smaller) |
| T.2 Nothing breaks | **Built**: the id stays `fx.kelvin`, as do the state keys and `resources/presets/fx.kelvin.json`. A session saved with Kelvin opens with the effect running under the new name, at the exact temperature it was saved at. A plug-in list kept from a build where it was Kelvin is updated to the new name at start-up. Search Plug-ins finds it by "triple", "ocean water" and "kelvin". | Group 141: a session written with the old name, reopened (Mac); a kept plug-in list with a stale entry; search |
| T.3 The emblem | **Built**: the junction of water's phase diagram, a dot where three hairlines meet. The melting line rises almost straight up and leans a little left (ice is lighter than water, so pressure melts it). The boiling curve rises to the right. The sublimation curve falls to the left and is steeper at the junction. It is drawn as vectors in one color. It appears before the name in the window's header (18 px) and in insert slots, between the bypass dot and the name, in the name's color (10 to 14 px). | Group 141: the three lines and the dot, inside the given area, legible at 12 px; the header draws it before the name; the insert slot draws it, and a built-in without an emblem draws none (Mac) |
| T.4 The triple point on the scale | **Built**: the landmark "Ice melts" (273.15 K) becomes **Triple point** at 273.16 K, the triple point of specially prepared ocean water (Vienna Standard Mean Ocean Water). It is still inside the transparent band. Its button and its tick land on 273.16 K exactly. Below the scale, a dot marks it. The dot is hollow, and fills only when the temperature is exactly 273.16 K (set exactly, or the nearest float through automation). | Group 141: the landmark at exactly 273.16 K; the button sets exactly 273.16 K; the dot filled at the triple point and hollow at room temperature |
| T.5 The phase line | **Built**: at exactly 273.16 K the line under the temperature reads "Ice, water and vapor, all at once   0.01 °C". At 273.15 K and 273.17 K it reads as before. The word "transparent" makes way at that one point, because the line below already says the signal passes bit for bit. | Group 141: the phase line at 273.15, 273.16 and 273.17 K |
| T.6 Still transparent | **Built**: nothing in the sound changed. At 273.16 K the input comes out bit for bit, 32 samples later, whether the temperature is set exactly or through the parameter as a float. | Group 141's null test at 273.16 K; all of group 140 unchanged and passing |

## Fixed

| Item | What |
|---|---|
| F.1 A renamed built-in kept its old name in a stored plug-in list | Built-ins were registered only when missing, so a list kept from an earlier build would have shown "Kelvin" in menus until the effect was inserted. Registering now replaces an entry stored under another name. This covers any built-in renamed later as well. |

## Deferred

Nothing.

## Defaults taken

- **The tail goes beneath the name, not beside it.** The header's first line has 252 px for the name. "Triple Point" with the tail beside it needs about 320 px, so the tail sits on the second line, aligned with the name.
- **The dot sits below the scale**, under the triple point's tick. The Room tick is 4 px away, and above the scale the pointer's halo would cover the dot.
- **Search reads a built-in's descriptive name** (its full name, and "formerly Kelvin") only for Tonkori's own effects. Other plug-ins are searched by name, vendor, category and format, as before.
- **Favorites and use counts are kept by name.** Any made for Kelvin since it was added today start fresh under Triple Point.

## Tests

- New self-test group **[141]** (`tests/TriplePointTests.inc` and `tests/TriplePointSessionTests.inc`; `TONKORI_ONLY=141` runs it alone): 13 checks, listed in the table above.
- Before pushing: groups 140 and 141 (the parts without the engine), the window and its pictures, built and run on Linux against the pinned JUCE. All pass: 11 in group 140, 10 in group 141. The session half and the insert slot were checked to compile with clang and gcc against the pinned engine headers with the project's engine patches. They run in this pull request's Mac checks, with the whole app and self-test.

## Try it on the Mac Studio

1. Download this pull request's app from its checks page (the "self-tests" run, Artifacts).
2. Open a session that has Kelvin on a track. The insert slot now reads Triple Point with the emblem, and the temperature is where you left it.
3. Open its window. The header reads Triple Point, with "of specially prepared ocean water" beneath it.
4. Click **Triple point** in the landmark row. The temperature reads 273.16 K, the dot under the scale fills, and the line reads "Ice, water and vapor, all at once   0.01 °C".
5. Plug-ins > Insert Plug-in… (Command-Option-B), then type "kelvin": Triple Point is found.
