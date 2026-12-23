# Lapidary: the microphones and where each comes from

Lapidary is Tonkori's microphone simulator (Build 65). One plug-in holds the collection. Each microphone is rebuilt from
what its maker published, given a Tonkori name (minerals and stones) and drawn with an original body of its own. No
maker's name, model number, logo or look appears in the plug-in. This file is where each Tonkori name is linked to its
source.

## The rule

A microphone gets a model only when its maker has published enough to rebuild it:

- its on-axis frequency response, as measured
- its polar patterns
- the size of its capsule and its circuit (tube, FET, transformer, moving coil, ribbon)

A polar response at several frequencies is better still. Where none is published, the off-axis colour is calculated
(see below), and the window says "off axis: calculated". A published measurement replaces the calculation as soon as
it can be read in.

Sources: makers' data sheets and manuals, archived original sheets and catalogues, and independent measurements.
Each curve is stored as numbers with its source beside it, never as an image. Existing modelling systems are read for
their principles only.

## The models in this build

| Tonkori name | Built from | Type | Circuit | Patterns | Published curve |
| --- | --- | --- | --- | --- | --- |
| Reference | (flat by definition) | Measurement omni | none | Omni | flat |
| Moonstone | SOYUZ Silver 17 | Large diaphragm, 34 mm, edge-terminated | Tube, output transformer | Cardioid | 25 Hz to 19.9 kHz |
| Carnelian | SOYUZ 017 TUBE | Large diaphragm, 34 mm | Tube | Cardioid | 25 Hz to 19.8 kHz |
| Jade | SOYUZ 017 FET | Large diaphragm, 34 mm | FET | Cardioid | 25 Hz to 20.3 kHz |
| Hematite | SOYUZ 023 Bomblet | Large diaphragm, 33 mm | FET, toroidal output transformer | Cardioid | 25 Hz to 19.9 kHz |
| Onyx | SOYUZ 023 MALFA | Large diaphragm, 33 mm | FET | Cardioid | 25 Hz to 19.8 kHz |
| Citrine | SOYUZ 1973 | Large diaphragm, 33 mm, short body | FET | Cardioid | 24 Hz to 19.6 kHz |
| Topaz | SOYUZ 013 TUBE | Small diaphragm, 25 mm | Tube | Cardioid, hypercardioid, omni | 25 Hz to 20.1 kHz |
| Beryl | SOYUZ 013 FET | Small diaphragm, 25 mm | FET | Cardioid, hypercardioid, omni | 25 Hz to 20.1 kHz |
| Zircon | SOYUZ 011 FET | Small diaphragm, 18 mm | FET, transformerless | Cardioid | 25 Hz to 20.2 kHz |
| Slate | SOYUZ V1 | Moving-coil dynamic, flat body | none (passive) | Cardioid | 41 Hz to 15.2 kHz |
| Amber | Sony C-800G | Large diaphragm, two-part cooled body | Tube | Cardioid, omni (0, 90 and 180 degrees each) | 20 Hz to 19.6 kHz |
| Obsidian | Royer R-121 | Ribbon, 2.5-micron aluminium | none (passive) | Figure-8 | 21 Hz to 18.4 kHz |
| Basalt | Shure SM7B | Moving-coil dynamic, on a yoke | none (passive) | Cardioid; flat, bass roll-off, presence boost | 50 Hz to 19.9 kHz |
| Granite | Shure SM57 | Moving-coil dynamic, slim body | none (passive) | Cardioid | 42 Hz to 16.4 kHz |
| Galena | RCA 88-A | Pressure moving-coil, round head | output transformer | Omni | 53 Hz to 10.3 kHz |
| Graphite | Sony C-38B | Large diaphragm, flat-sided body | FET | Cardioid, omni (0, 90 and 180 degrees each); full range and three low cuts | 27 Hz to 20.2 kHz |

The curves, sizes, sensitivities, self-noise and maximum SPL come from the SOYUZ Microphones Open Technical Dataset
(`resources/mics/soyuz/`, with each model's metadata), published under CC BY 4.0. The transformer in Hematite and
Zircon's transformerless circuit are from the maker's product pages, read on 13 Dec 2026. The names follow each
model's published descriptors and uses ("full-bodied", "focused midrange", "broadcast style").

Topaz and Beryl share one capsule and one set of curves; the circuit is what differs (tube or FET). Their published
curves are the only ones in this set with three patterns.

The six classics of Build 68 are read from their makers' own sheets, one each (`resources/mics/shure/`, `sony/`,
`royer/`, `rca/`; each metadata file gives the sheet's address, page and figure, and every calibration point):

- **Vector sheets** (SM57, SM7B, C-800G, C-38B, R-121): the curves are the PDF's own drawing. Each page is turned into
  SVG (`pdftocairo -svg`), the curve's path is picked by its style and place, and its points are converted to Hz and
  dB on the graph's own gridlines, piecewise, so an uneven printed grid keeps each point where it was drawn. The
  C-38B's curves are outlined strokes, so their centre line is read. Every curve was drawn back onto a 300 to 600 dpi
  render of the page to check that it sits on the printed line.
- **A raster figure** (88-A): coutant.org's redraw of RCA's response, traced column by column. Its axis labels the
  60 Hz line "80"; RCA's own catalogue page (scanned on the same site) labels it 60, and the grid's spacing agrees.
- **Lines printed only where they leave the main line** (the SM7B's switches, the C-38B's M1 and V2 low cuts, its
  omni 90 and 180 degree lines) are spliced onto the main line; their joins differ by under 0.2 dB and are blended over
  1/6 octave. Off-axis lines and switch settings keep their level against the 0 degree line they were printed with.
- The tools are in `tools/mics/digitize/`, so every reading can be repeated.

Order rule: models are only ever added at the end of the list (`src/fx/mics/MicData.h`). A saved session keeps its
microphone by its place in the list.

## How the data becomes sound

Everything runs in 64-bit (`src/fx/mics/MicDsp.h`).

1. **The curve.** Each published curve is smoothed to 1/24 octave and sampled on a 1/24-octave grid from 20 Hz to
   20,480 Hz, 0 dB at 1 kHz (`tools/mics/make-curves.py` writes `src/fx/mics/MicCurves.inc`). Smoothing keeps the
   response's shape and drops the measurement's own ripple. Outside the published range the curve continues at the
   slope of its last third of an octave, for at most 12 dB.
2. **The response filter.** The curve, the off-axis colour at the angle, and the inverse of the "Recorded with"
   microphone (its boost limited to +12 dB) become one minimum-phase FIR, made by the real cepstrum. It runs by
   zero-latency partitioned convolution. A change designs a new filter off the audio thread and crossfades to it over
   1,024 samples.
3. **Angle and proximity.** A pressure-gradient capsule's pattern is p(θ) = a + (1 − a) cos θ (omni a = 1, cardioid
   0.5, hypercardioid 0.25, figure-8 0). For a point source at distance d, relative to the far field where the curves
   are measured (taken as 1 m), the response is

       H(s) = (A s + B) / (s + C),   A = a + (1 − a) cos θ,   B = (1 − a) c cos θ / d,   C = (1 − a) c / d0

   This is one first-order section, exact, which glides smoothly under automation. An omni has no gradient part and
   no proximity effect.
   Where a sheet prints the 90 and 180 degree lines (Amber, Graphite), the whole angle comes from them instead: at each
   frequency the gain is the quadratic in cos θ through 1 at 0 degrees, the 90 degree level, and the 180 degree level
   (in phase for a cardioid or wider, reversed for narrower patterns). Every first-order pattern is its own such
   quadratic, so each is given exactly; the C-800G's own polar plot, at 100 Hz to 10 kHz, lands within 2.4 dB of it
   between 30 and 150 degrees. The first-order section then adds proximity only: the near field at d against the near
   field at 1 m, at that angle, so a cardioid's side has none.
4. **The off-axis colour** (calculated, where no angle is published). Above the first-order pattern, the capsule narrows once the wavelength nears
   the diaphragm. This uses the envelope of a piston's directivity 2 J1(x) / x without its nulls, for x = k a sin θ,
   which is −3 dB at x = 1.616 and falls as x^−1.5. A side-address body shades the rear further, by the same envelope
   from the body's radius, growing toward the back.
5. **The switch**, where a sheet prints its settings (Basalt's bass roll-off and presence boost, Graphite's three low
   cuts): each setting adds its printed line's difference from the main line to the response filter. Basalt's two
   switches together are not printed; the two differences are added, as two independent filters add.
6. **Self-noise**, when switched on: white noise at the published A-weighted level, set against the level at the
   capsule.
7. **The electronics**, at four times the sample rate (linear-phase polyphase FIR, Kaiser β 12, about 120 dB).
   - At the published maximum SPL, a 1 kHz tone has 0.5 % THD. For a tube that is 0.4 % second harmonic and 0.3 %
     third; for a FET, 0.45 % and 0.15 %. The odd part is a tanh, so it stays bounded beyond.
   - A transformer adds about 1 % third harmonic at 50 Hz at the maximum SPL, falling as 1/f² above. This is
     Tonkori's voicing, since no maker gives a figure.
   - A moving coil has no electronics.
   - The whole path delays by exactly 96 samples, which is reported as latency.

Assumptions, each stated where it is used:
- The curves are taken as far-field measurements at 1 m. The dataset does not state a distance.
- The maximum SPL is taken at 0.5 % THD. The dataset does not state the THD.
- Slate's capsule size is not published, so 28 mm is assumed, the usual size for a cardioid vocal dynamic.
- Not on the classics' sheets, so assumed for the calculated off-axis colour and the portrait: Basalt's body (191 x 96
  mm) and capsule (28 mm), Granite's capsule (25 mm), Galena's capsule (40 mm, 0.55 of its 73 mm head). Amber's and
  Graphite's capsules are not published either, but their angles come from their sheets. Obsidian's ribbon size is not
  published, so it gets no narrowing beyond the figure-8.
- The C-800G's polar plot and its response chart disagree behind the microphone (at 1 kHz, 180 degrees, −19.5 dB on
  the plot, −25.7 dB on the chart). Lapidary follows the chart; the plot tests how the angle is drawn between.
- The C-38B's sheet lists one high-cut setting without saying which positions use it. Its V1 line is the only one
  that leaves the main line at the top (−5.6 dB at 20 kHz), so "Low cut" is used as printed, top included.

## Held to it (self-test group 191)

- **The null.** The Reference through the Reference, on axis at 1 m, gives the input bit for bit, 96 samples later.
- **The curves.** Every model and pattern is within 0.5 dB of its smoothed published curve and 1.5 dB of the
  published points, 30 Hz to 16 kHz, at 44.1, 48 and 96 kHz.
- **Proximity** follows the first-order physics within 0.3 dB, and an omni has none.
- **Off axis** follows the pattern and the calculated narrowing within 0.3 dB. A cardioid's rear is 31.3 dB down at
  1 kHz for a source 1 m away, as the physics gives.
- **"Recorded with"** one model and played as another matches the other recorded straight, within 0.5 dB.
- **THD** is 0.5 % at the maximum SPL and falls with level; a transformer adds more at 50 Hz.
- **Aliasing** stays below −100 dB, and the latency is reported.
- **Precision:** a change of 1e-12 comes through in proportion.
- **The audio thread** allocates nothing, and the output has no clicks under automation.
- **Saving:** every setting is saved and reopened.
- **No maker's name** appears anywhere the plug-in shows.
- **The classics (Build 68):**
  - the six follow the first ten in order, each naming its sheet;
  - the angle drawn through 0, 90 and 180 degree levels gives all six first-order patterns exactly (to 1e-12);
  - drawn from the C-800G polar plot's own 0, 90 and 180 degree levels, the angles between meet the plot within
    2.5 dB (30 to 150 degrees, 100 Hz to 10 kHz);
  - Amber and Graphite at 90 and 180 degrees give their printed lines within 1 dB (2 dB below −18 dB), 100 Hz to
    12 kHz, both patterns;
  - with published angles, proximity on axis is a first-order capsule's (within 0.3 dB) and a cardioid's side has
    none;
  - every switch setting gives its printed line within 0.5 dB, 40 Hz to 15 kHz, on every pattern, and a model
    without a switch ignores it; the setting is saved and reopened.

## Next

- **The rest of the classics.** The roster of 13 Dec lists 22 classics worldwide with published data. Build 68 adds
  six (above). Five more have all three parts, their sheets on hosts this workspace cannot reach yet (each needs the
  owner to allow it, or the PDF attached):
  - Schoeps MK 4 (schoeps.de)
  - DPA 4006 (fullcompass.com)
  - Sennheiser MKH 416 (its download host, bgzkwm.files.cmp.optimizely.com)
  - Beyerdynamic M 160 (im.static-thomann.de / img.static-thomann.de; soundhouse.co.jp refuses downloads)
  - Electro-Voice RE20 (im.static-thomann.de; products.electrovoice.com's certificate chain is incomplete)

  Ten more need one figure confirmed:
  - Neumann U 47, and the same microphone under the Telefunken badge
  - Neumann M 49 and U 67
  - Sony C-37A and C-100
  - RCA 44-BX and 77-DX
  - AEA R84 and R88 (aearibbonmics.com)
  - Coles 4038

  The Telefunken Copperhead has an on-axis curve only. Their Tonkori names (Mica, Quartz, Selenite, Flint, Jet,
  Garnet and more) are drawn in `resources/mics/lineup.jpg`.
- **Published polar plots for the rest.** The SM57's and SM7B's sheets draw vector polar plots (125 Hz to 8 kHz and
  250 Hz to 6.3 kHz); the C-38B's draws them at 400 Hz to 10 kHz; the 88-A's catalogue page has one. They can test the
  calculated off-axis colour as the C-800G's tests the drawn angle.
- **The 013 Ambisonic** is not a separate model: its published curve is the 013 cardioid's. Its four-capsule B-format
  belongs with Tonkori Immersive.
- **The watch list** waits for data: AKG C12, Telefunken ELA M 251, Neumann U 87, KM 84 and U 47 fet, Sennheiser
  MD 421, AKG C414, Neumann CMV 3, Western Electric 640AA.
