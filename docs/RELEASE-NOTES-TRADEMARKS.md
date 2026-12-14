# What's new: trademarks (Parhelion, the About window, Tonkori Triple Point)

The names in the app now match the Canadian trademark filings (docs/TRADEMARKS.md). Halo is now **Parhelion**, because Halo is another company's plug-in name. Tonkori DAW has an **About** window with the tree, the word TONKORI and the trademark notice. Outside the app, Triple Point is written **Tonkori Triple Point**. The Build 64 Miniatures plan uses the 13 filed names, before any code.

Nothing you saved changes: sessions, templates and presets that name Halo, or any of its old preset names, open as before.

## Built

| Item | Status | Tested by |
|---|---|---|
| T1 Halo becomes Parhelion | **Built**: "Parhelion" in the effect menu (Tonkori Built-in > Creative & Multi-FX), insert slots, its window and automation lanes. The id stays `fx.halo`, as do its state keys and `resources/presets/fx.halo.json`. A session saved with Halo opens with Parhelion running at its saved settings. A plug-in list kept from an earlier build shows one Parhelion entry. Search Plug-ins finds it by "parhelion" or "halo". | Group 142: 7 checks |
| T1 Preset and chain names | **Built**: the names that used Halo as the product's name now describe the sound: Ducked Vocal Bloom, Tight Pluck Ring, Major Pentatonic Ring, and the chain Piano Pedal Ring. Sitar Halo was already Thirteen Sitar Strings. Each keeps its old name in `formerly`, so templates and saved work still load it. Factory chains can now carry former names too. | Group 142 loads each old name through the template path |
| T2 About Tonkori DAW | **Built**: Tonkori DAW > About Tonkori DAW. The tree with TONKORI beneath it; Tonkori DAW, the version, "Created by Mamoru Kobayakawa", the copyright, and the line "TONKORI™, the Tonkori tree logo, Tonkori Triple Point™ and Parhelion™ are trademarks of Tonkori Recording Studio." | Group 143; the menus robot opens and closes it |
| T2 Owner constant | **Built**: the owner is one constant, `TONKORI_TRADEMARK_OWNER` in CMakeLists.txt, "Tonkori Recording Studio" for now. It appears in no source file. | Group 143 |
| T2 The app's copyright | **Built**: the macOS bundle's NSHumanReadableCopyright (Finder > Get Info) reads "© 2026 Tonkori Recording Studio. TONKORI is a trademark of Tonkori Recording Studio." | Group 143 reads the generated Info.plist and the built app's |
| T2 Where ™ goes | **Built**: only the About window, the app's copyright and release notes. No menu item, built-in name, window header, parameter (automation lane), preset or chain carries it. | Group 143 for the names; the menus robot for every menu item |
| T3 Tonkori Triple Point | **Built**: the README's product list now has a Tonkori Triple Point row (it had none), the Triple Point release notes' heading says Tonkori Triple Point, and so does the About line. In the app it stays Triple Point. | Group 143 |
| T4 Build 64 Miniatures plan | **Built**: on `plan-64-miniatures` (pull request #49), the 13 names and ids: Earthshine, Permeance, Springtide, Escapement, Noctiluca, Palimpsest; Quintile, Nodaline, Drumlin, Levanter, Cantoria, Volery; Ephemeris. Rule 1 now reads: "One idea. The name suggests it without describing it; a name that describes the product cannot be registered." Ideas, controls and tests are unchanged. | Group 143 checks the plan once it is on the same branch |
| T5 docs/TRADEMARKS.md | **Built**: the 17 marks and their status, the 48 plain names TONKORI covers, the five rules for new names, and the renames so far. | Group 143: every built-in's name must be cleared there, so a new name cannot enter code first |

## Fixed

Nothing was broken.

## Deferred

| Item | Why |
|---|---|
| CMake's COMPANY_NAME and the owner constant | They change once the applicant for the filings is confirmed. Both are one line in CMakeLists.txt. |
| Product pages and download pages | Outside the repository. When there is a product page, it carries the marks before the sale. |

## Defaults taken

- **New preset names**: Ducked Vocal Bloom (it blooms between phrases), Tight Pluck Ring, Major Pentatonic Ring, and the chain Piano Pedal Ring. Each says what you hear.
- **Quintile's description** in the plan no longer mentions the tonkori ("in the spirit of instruments played on open strings, the tonkori among them" became "in the spirit of instruments played on open strings"), following rule 4.
- **The copyright year** is the year the app is built.
- **Group 143 holds new names to docs/TRADEMARKS.md.** A lane that adds a built-in adds its cleared name there in the same pull request.

## Tests

- New groups **[142]** (`tests/ParhelionTests.inc`) and **[143]** (`tests/TrademarkTests.inc`). Labels that printed "Halo" in groups 40 and 118 now print "Parhelion".
- Before pushing, on Linux: groups 140 to 143 pass. The full self-test: 1,690 pass and 1 fails, Broadcast MXF IMX 50, because this workspace's FFmpeg has no MPEG-2 encoder (the Mac build's has; unrelated to this change). The menus robot: 1,323 of 1,323, including "No menu item carries the trademark sign" and About Tonkori DAW from every selection state. The File menu robot: 57 of 57.
- Group 143's check of the Build 64 plan was run against the renamed plan (passes) and the old one (fails on all 13 ids and rule 1), with the plan's files copied in for the test and then removed.
- No new dependencies, so no new licences.

## Try it on the Mac Studio

1. Download this pull request's app from its checks page (the "self-tests" run, Artifacts), unzip it, right-click Tonkori DAW and choose Open, then Open.
2. On a track, choose Plug-ins > Tonkori Built-in > Creative & Multi-FX > **Parhelion**.
3. Open a session saved with Halo on a track. The insert slot reads Parhelion, at the settings you saved.
4. Open **Tonkori DAW > About Tonkori DAW**. The tree, TONKORI, and the trademark line.
5. Plug-ins > Insert Plug-in… (Command-Option-B), then type "halo": Parhelion is found.
