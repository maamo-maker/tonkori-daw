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

The curves, sizes, sensitivities, self-noise and maximum SPL come from the SOYUZ Microphones Open Technical Dataset
(`resources/mics/soyuz/`, with each model's metadata), published under CC BY 4.0. The transformer in Hematite and
Zircon's transformerless circuit are from the maker's product pages, read on 13 Dec 2026. The names follow each
model's published descriptors and uses ("full-bodied", "focused midrange", "broadcast style").

Topaz and Beryl share one capsule and one set of curves; the circuit is what differs (tube or FET). Their published
curves are the only ones in this set with three patterns.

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
4. **The off-axis colour** (calculated). Above the first-order pattern, the capsule narrows once the wavelength nears
   the diaphragm. This uses the envelope of a piston's directivity 2 J1(x) / x without its nulls, for x = k a sin θ,
   which is −3 dB at x = 1.616 and falls as x^−1.5. A side-address body shades the rear further, by the same envelope
   from the body's radius, growing toward the back.
5. **Self-noise**, when switched on: white noise at the published A-weighted level, set against the level at the
   capsule.
6. **The electronics**, at four times the sample rate (linear-phase polyphase FIR, Kaiser β 12, about 120 dB).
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

## Next

- **The classics.** The roster of 13 Dec lists 22 classics worldwide with published data. Ten have all three parts:
  - Sony C-800G
  - Schoeps MK 4
  - DPA 4006
  - Sennheiser MKH 416
  - RCA 88-A
  - Royer R-121
  - Beyerdynamic M 160
  - Shure SM57 and SM7B
  - Electro-Voice RE20

  Eleven more need one figure confirmed:
  - Neumann U 47, and the same microphone under the Telefunken badge
  - Neumann M 49 and U 67
  - Sony C-37A, C-38B and C-100
  - RCA 44-BX and 77-DX
  - AEA R84 and R88
  - Coles 4038

  The Telefunken Copperhead has an on-axis curve only.

  Their data sheets are on sites this build's workspace cannot reach. They go in as soon as the sheets can be read and
  their curves stored. Their Tonkori names (Amber, Mica, Quartz, Selenite, Flint, Basalt, Jet, Garnet and more) are
  drawn in `resources/mics/lineup.jpg`.
- **The calculated off-axis colour** is to be checked against published polar plots (the 013's, the C-800G's and the
  MK 4's) within 2 dB at 90 and 180 degrees, at 1, 4 and 8 kHz.
- **The 013 Ambisonic** is not a separate model: its published curve is the 013 cardioid's. Its four-capsule B-format
  belongs with Tonkori Immersive.
- **The watch list** waits for data: AKG C12, Telefunken ELA M 251, Neumann U 87, KM 84 and U 47 fet, Sennheiser
  MD 421, AKG C414, Neumann CMV 3, Western Electric 640AA.
