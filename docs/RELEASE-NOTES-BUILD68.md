# Build 68: Lapidary's first six classics, read from their makers' own sheets

On 15 Dec the owner asked to recall the research and build the classics into Lapidary ("do a better job than what I
just witnessed"). He allowed the data-sheet sites, then said "Done. Proceed." His earlier rulings still hold:
- where data is partial, fill the gaps with the best calculation;
- no maker's name, logo or look in the plug-in;
- mineral names;
- tests first.

Six classics are in. Their curves are read from each maker's own sheet, from the sheet's drawing itself where it is
vector, and every curve was drawn back onto the page to check it sits on the printed line.

The app still names itself "Build 57" (the owner, 14 Dec: keep it going as is).

| Item | Status | Proof |
| --- | --- | --- |
| Six classics, appended after the first ten: **Amber** (Sony C-800G), **Obsidian** (Royer R-121), **Basalt** (Shure SM7B), **Granite** (Shure SM57), **Galena** (RCA 88-A), **Graphite** (Sony C-38B) | **Built**: each pattern within 0.5 dB of its smoothed curve and 1.5 dB of the read points, 30 Hz to 16 kHz, at 44.1, 48 and 96 kHz (66 responses with the first ten) | Group 191 |
| The curves, digitized from the sheets: vector paths (SM57, SM7B, C-800G, C-38B, R-121), an outlined stroke's centre line (C-38B), a raster trace (88-A) | **Built**: each calibrated on its own graph's gridlines and drawn back onto a 300 to 600 dpi render of the page | `resources/mics/<maker>/*.metadata.json`; `tools/mics/digitize/` |
| The angle from the published 90 and 180 degree lines, where a sheet prints them (Amber and Graphite, cardioid and omni) | **Built**: the printed lines within 1 dB (2 dB below −18 dB), 100 Hz to 12 kHz | Group 191 |
| How the angle is drawn between 0, 90 and 180 degrees: a quadratic in cos θ | **Built**: exact for all six first-order patterns; the C-800G's own polar plot within 2.5 dB at 61 points, 30 to 150 degrees, 100 Hz to 10 kHz | Group 191 |
| Proximity with published angles | **Built**: on axis a first-order capsule's (within 0.3 dB), none at a cardioid's side | Group 191 |
| The microphones' own switches: Basalt's bass roll-off and presence boost (and both), Graphite's full range and its slight, normal and strong low cut | **Built**: each setting as its printed line within 0.5 dB, 40 Hz to 15 kHz, on every pattern; saved and reopened; a microphone without a switch ignores it | Group 191 |
| An original body for each, rendered to its sheet's size | **Built**: six portraits (Amber and Basalt are the lineup's own bodies) | Group 191 checks each is in the app |
| Six factory presets (23 in all) | **Built** | Group 191 |
| Schoeps MK 4, DPA 4006, Sennheiser MKH 416, Beyerdynamic M 160, Electro-Voice RE20 | **Deferred**: their sheets are on hosts this workspace still cannot reach (schoeps.de, www.fullcompass.com, bgzkwm.files.cmp.optimizely.com, im.static-thomann.de, img.static-thomann.de), or attach the PDFs | `docs/MICS.md` |
| The ten that need one figure confirmed (U 47 under both badges, M 49, U 67, C-37A, C-100, 44-BX, 77-DX, R84, R88, 4038) and the Copperhead | **Deferred** | `docs/MICS.md` |
| The calculated off-axis colour checked against the SM57's, SM7B's and C-38B's polar plots | **Deferred**: the plots are vector and can be read the same way | `docs/MICS.md` |
| 64-bit audio through the whole engine (the owner, 15 Dec: "all 64 bit processing", end to end) | **Next build** | |

## What the sheets showed

- **The C-800G's two figures disagree behind the microphone.** At 1 kHz, 180 degrees, its polar plot shows −19.5 dB
  and its response chart −25.7 dB. Lapidary follows the chart. The polar plot is used for what it shows best, how the
  level moves between 0, 90 and 180 degrees.
- **A cardioid's rear lobe adds in phase.** Drawn from the C-800G polar plot's own 0, 90 and 180 degree levels, the
  angles between land within 2.4 dB with the rear in phase. With it reversed, as a hypercardioid's is, they miss by up
  to 33 dB.
- **The 88-A redraw has one wrong label.** coutant.org's redraw labels the 60 Hz gridline "80". RCA's catalogue page,
  scanned on the same site, labels it 60, and the grid's spacing agrees.
- **The C-38B's high cut.** The sheet lists one high-cut setting without saying which positions use it. Only the V1
  line leaves the main line at the top (−5.6 dB at 20 kHz), so "Low cut" is used as printed.
- **The C-38B's grid is drawn by hand.** It has extra lines at 150 Hz and 1.5 kHz, and decades that are not quite
  logarithmic. Every gridline is a calibration point, so each curve keeps its place on it.

## Names

The lineup image reserves Flint for a short shotgun and Jet for a large louvred ribbon. The SM57-like model is
therefore **Granite** and the R-121-like one **Obsidian**. As `docs/TRADEMARKS.md` says, the microphones' names are
names inside the plug-in, as presets are, and are not filed.

## Linux results, 15 Dec

- **The full self-test:** 2,189 checks passed and 2 failed.
  - One is the known Linux-only MXF IMX 50 check: this Linux build's FFmpeg has no MPEG-2 encoder, and the check
    passes on the Mac.
  - The other was a new preset name over the guide's 28 characters ("Close Vocal, Roll-off and Presence"). It is now
    "Close Vocal, Both Switches", and groups 115 and 191 pass again (34 of 34).
- **Group 191:** 23 of 23 (16 from Build 65, 7 new).
- **Robots:** menus 1,431 of 1,431; screenshots 31 of 31, with Lapidary's window in Ink and Paper.
- The polar plot's caption now says "off axis: as published" for Amber and Graphite, and "calculated" for the rest.

## Sources and licences

- **The six sheets.** The curves and specifications are measurements read from their makers' published data. Each
  sheet's address, page and figure are in `resources/mics/<maker>/`. No sheet is copied into the repository.
  - Shure SM57 (2010): collegeofsanmateo.edu
  - Shure SM7B (2009): media.sweetwater.com
  - Sony C-800G (2020): cdn1.soniccircus.com
  - Sony C-38B brochure (2007): coutant.org
  - Royer R-121 (2000): media.sweetwater.com
  - RCA 88-A response, coutant.org's redraw, checked against RCA's scanned catalogue page
- **Poppler** (`pdftocairo`, `pdftoppm`, `pdftotext`; GPL) read the sheets. It is a tool, and nothing of it ships.
- **Blender** (GPL; a tool) rendered the portraits from Tonkori's own models in `tools/mics/render/`.
- No new code dependency.

## Try it on the Mac Studio

1. Put Lapidary on a vocal track: **Plug-ins > Tonkori Built-in > Saturation & Colour > Lapidary**.
2. Click the microphone's name (top left). The six new ones are under Large condenser (Amber, Graphite), Tube
   (Amber), Ribbon (Obsidian) and Dynamic (Basalt, Granite, Galena).
3. Choose **Basalt**. A row of buttons appears under the patterns: Flat, Bass roll-off, Presence boost, and both.
   Move close (Distance 5 cm) and switch the roll-off in and out.
4. Choose **Amber** and drag the source behind the capsule. The response follows the C-800G's own 90 and 180 degree
   lines, and the top comes back behind it, as the sheet shows.
5. Choose **Graphite**, then Omni, then each low cut.
