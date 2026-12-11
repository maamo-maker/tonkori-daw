# Tonkori Immersive: design note (Step 0)

This note is the output of Step 0 of the Tonkori Immersive build prompt. It records the
sources read, the audit of Tonkori, the answers to the six design questions, and the tests
with their tolerances for the nine phases. No immersive feature code is written before this
note. Builds 53, 54 and 55 follow it, and are split across four branches as set out in
`docs/PLAN-52-TO-55.md`.

## 1. Sources

All of these are open standards or openly licensed code. No vendor was contacted and no
vendor licence is used.

| Source | What it is | How it was read |
|---|---|---|
| ITU-R BS.2051 | Speaker layouts and positions | Through EAR's `2051_layouts.yaml`, which encodes the BS.2051 tables. The full PDF is checked clause by clause in phase 1 for 22.2 and two other layouts. |
| ITU-R BS.2076 | The Audio Definition Model | Read in phase 7, which writes and reads it. Its block-format fields are listed below. |
| ITU-R BS.2088 | BW64 | Read in phase 7. Its chunks are `axml` (the ADM) and `chna` (the track map). |
| ITU-R BS.2127 | The reference renderer | Through its reference code, EAR. EAR's object, direct-speakers and HOA paths are the test oracle for phases 2, 3 and 9. |
| EBU Tech 3388 | The renderer before BS.2127 | Superseded. Read only where EAR's changelog refers to it. |
| AES69 (SOFA) | HRTF file format | Read in phase 5, through libmysofa. |
| ambiX | Ambisonic channel order and normalisation | ACN order, SN3D normalisation. Read in phase 9. |
| ITU-R BS.775 | Downmix coefficients | Phase 6 starts from it for 5.1 to 2.0. |
| ITU-R BS.1770 | Loudness, channel weights | Phase 8 uses it. |

**EAR (the EBU ADM Renderer).** BSD-3-Clause-Clear. Pinned at commit
`5bb17b4278e8e67f24f90efb7a81a8aea7aed4f3`. It is the Python reference implementation of
BS.2127. It runs here, without installing anything, beside two small stand-ins of our own in
`tools/ear-oracle/`: `importlib_resources` (the standard library's) and a minimal
`multipledispatch`. As a check, an object at azimuth 30°, elevation 10° on 4+5+0 renders to
M+030 0.89166 and U+030 0.45271, with every other speaker at 0. The reference vectors for
phases 2, 3 and 9 are generated with it and stored in `tests/immersive/`.

**libear.** Apache-2.0, C++14. Pinned at commit `2db69f8fcea0bc5db8a78e14a9c2ae6ed4283c15`.
It implements:

- BS.2127's polar point-source panner, extent, direct speakers and HOA decoding.

It leaves these out (its code throws `not_implemented` on each):

- Cartesian (allocentric) objects;
- divergence;
- zone exclusion;
- channel lock;
- screen reference.

It depends on Eigen (MPL-2.0), xsimd (BSD-3-Clause) and Boost headers (BSL-1.0).

**Link or port: port.** BS.2127's object path has two stages:

1. **Configure.** Once per output layout, it builds the panner's regions from the layout's
   speakers: virtual speakers, triangles and quads.
2. **Calculate.** Once per block, it computes the gains.

libear's calculate stage keeps Eigen and std::vector work on the heap, and the audio-thread
rules forbid allocation. So Tonkori ports the algorithm into its own C++:

- **From libear's C++** (Apache-2.0, credited in the file headers): the parts libear has.
- **From EAR's Python:** the parts libear lacks (divergence, zone exclusion, the Cartesian
  path, channel lock).
- **When each part runs:**
  - Configure stays off the audio thread and may allocate.
  - Calculate works only in storage sized once for the largest layout (24 speakers plus
    virtual ones). Its allocation count on the audio thread is a test (phase 2).
- **libear in testing:** it is linked into the self-test only, as a second oracle beside
  EAR's vectors. It never ships in the app.

**Other references for later phases** (each lane names the licence in its release notes):

- libmysofa (BSD-3-Clause), for SOFA reading (phase 5).
- libbw64 and libadm from the EBU (Apache-2.0), for BW64 and ADM (phase 7).
- A shipped HRTF set whose licence allows use in this project, chosen in phase 5. The
  candidate is SADIE II (Apache-2.0); the choice is confirmed against the set's own licence
  text.

## 2. Audit of Tonkori

**Channels on tracks and buses.**

- Tonkori's tracks are Tracktion Engine audio tracks. A track's node carries as many channels
  as its clips and plug-ins produce: a 12-channel file on a track plays 12 channels into its
  chain.
- The fader is the engine's VolumeAndPan. It pans channels 1 and 2 and scales the rest.
- Buses (`src/model/Routing.h`) are tracks with an Aux Return.
  - Aux sends and returns are stereo, and Tonkori allows 32 buses.
  - A track can also output to another track (a subgroup), which sums every channel.
- **An immersive bus is therefore a track that other tracks output to, not an aux bus.**

**Outputs.**

- The engine version Tonkori pins describes each output device with a `WaveDeviceDescription`,
  covering any number of contiguous device channels. Its builder remaps a node to the
  device's channel count at the device boundary.
- So a speaker set can be one output device of N channels, for example "Tonkori Immersive
  7.1.4" on device channels 1 to 12. Tracks and buses output to it like any other device.
- Phase 3 adds speaker sets as such devices.

**Summing.**

- Tonkori renders its own processors in 64-bit (`src/fx/Fx64.h`), and its summing path
  carries 64-bit through the engine's summing node.
- The renderer accumulates its gain matrix in 64-bit and converts to float once at the
  speaker bus.

**What exists already.**

- **Surround Meter** (`src/fx/FxMeters.cpp`): levels by speaker layer and the phase of any
  pair. It knows up to 7.1 through JUCE's channel sets.
- **Loudness** (`src/engine/Loudness.cpp`): BS.1770 with 5.1 weights. Its core is limited to 8
  channels; phase 8 raises the limit to 24.
- **Panners:** the stereo panner on every fader, and the Spatial suite (`src/fx/FxSpatial.cpp`,
  stereo placement and the Build 51 spot computation).
- No object panner, scene or speaker-layout model exists.

**MADIface Pro outputs.** These come from RME's specification, and must be measured on the
build Mac in phase 3 before any limit is set from them:

| Rate | MADI output channels | Plus |
|---|---|---|
| 48 kHz | 64 | its analog outputs |
| 96 kHz | 32 | its analog outputs |
| 192 kHz | 16 | its analog outputs |

Phase 3 shows the count Core Audio reports in Settings > Audio, and the release notes record
the measured numbers. 22.2 (24 channels) fits at every rate up to 96 kHz, and at 192 kHz only
with the analog outputs added.

## 3. Design answers

**Coordinate system and units.** Tonkori uses the ADM's conventions (BS.2076) unchanged, so
that export and import never convert:

- **Polar:**
  - azimuth in degrees, 0° straight ahead and positive to the left (counter-clockwise seen
    from above), −180° to 180°;
  - elevation in degrees, positive up, −90° to 90°;
  - distance 0 to 1, where 1 is the speaker sphere.
- **Cartesian:** x from −1 (left) to 1 (right), y from −1 (back) to 1 (front), z from −1
  (down) to 1 (up).
- **Which form an object uses:**
  - Each object keeps the form it was made in, and its `cartesian` flag decides BS.2127's path.
  - Objects made in Tonkori are Cartesian, rendered by BS.2127's allocentric path.
  - Imported polar objects stay polar, rendered by the point-source path.
- **Layouts without allocentric positions.** BS.2127's allocentric path is defined only for
  BS.2051 layouts. On a layout outside BS.2051 (9.1.6, or any custom layout), a Cartesian
  object is converted to polar with BS.2127's conversion functions and rendered by the polar
  path. The panner says so.
- Positions beyond the range are clamped. NaN positions render as the last valid one.

**Object limit.**

- 128 objects per session, plus beds up to 24 channels each.
- The soak test (64 moving objects at a 64-sample buffer, 30 minutes) sets whether 128
  stands. If it fails, the limit drops to what passes, and the interface shows "objects used
  of limit".
- The CPU use of 128 objects to 7.1.4 and to binaural, measured on the Mac Studio at 64
  samples, goes in Build 53's and 54's release notes.

**How a bed is stored, and the presets.**

- A bed is a track (or a subgroup track) whose channel count equals its layout's speaker
  count, tagged with the layout's id.
- The layouts live in the session's scene (`TKIMMERSIVE`), with label, azimuth, elevation and
  distance per speaker, and per-speaker trim, delay and mute for the output layout.
- Eight presets ship:

| Preset | BS.2051 system | Channels |
|---|---|---|
| 2.0 | 0+2+0 (A) | 2 |
| 5.1 | 0+5+0 (B) | 6 |
| 7.1 | 0+7+0 (I) | 8 |
| 5.1.4 | 4+5+0 (D) | 10 |
| 7.1.4 | 4+7+0 (J) | 12 |
| 9.1.4 | 4+9+0 (G, with its screen pair) | 14 |
| 22.2 | 9+10+3 (H) | 24 |
| 9.1.6 | Tonkori's own: 4+7+0's speakers, the wides M±060 and the side heights U±090 | 16 |

- The channel order is BS.2051's, as EAR lists it. Custom layouts take any speaker count up to
  64 and any positions.

**How positions are automated, and at what rate.**

- An object is a mono track whose last plug-in, after the fader, is the Tonkori Immersive
  Object.
- It has four automatable parameters: X, Y, Z and Size. Polar objects show azimuth,
  elevation and distance in their place.
- Each is an ordinary automation lane, so read, touch, latch, write and trim (Build 50) apply.
- The engine evaluates automation once per block. The renderer computes the object's gains
  for the block's end position, and interpolates each gain linearly from the previous
  block's across the block. No gain steps at a block boundary.
- ADM export writes one block format per automation segment, with `interpolationLength`
  equal to the segment. Linear lanes therefore round-trip exactly, and curved segments are
  sampled every 10 ms.

**Where the renderer sits in the audio graph.**

- **Objects and beds.** Each object's plug-in renders its own column of the gain matrix (the
  object's gains to the N speakers) and outputs N channels. A bed's plug-in maps its channels
  to the N speakers:
  - straight through when its layout is the output layout;
  - otherwise through BS.2127's direct-speakers gains.
- **The speaker bus.** Objects and beds output to the speaker bus, a track of N channels named
  "Tonkori Immersive". The engine's summing node sums them, which is the matrix product
  done column by column.
- **Why per object.** BS.2127's object gains depend only on that object's metadata and the
  layout, so this is the same arithmetic as one central matrix. It also uses the engine's
  parallel graph, delay compensation, freeze and offline render as they are. Offline equals
  real time because both run the same graph.
- **The monitor stage.** The speaker bus carries it:
  - per-speaker trim, delay, mute and solo;
  - bass management;
  - fold-down to a smaller speaker set;
  - or the binaural stage to headphones.
- **Output and export.**
  - The bus outputs to the speaker set's output device.
  - Export renders the speaker bus to discrete stems.
  - ADM export writes the objects' and beds' own audio with their metadata.

**When an older build opens a session from this one.**

- The scene is a child tree `TKIMMERSIVE` with `schema="1"`. Engines ignore children they do
  not know and keep them on save, so the scene survives a round trip through an older build.
- The object and bed plug-ins are unknown types there. The engine leaves them out of the
  chain, so an object track plays its mono signal to the master, and nothing crashes.
- Build 52, the build before Tonkori Immersive, gets one reader: on opening a session with
  `TKIMMERSIVE` it says "This session uses Tonkori Immersive (scene schema 1), which this build
  cannot play: its objects and beds play as plain tracks."
- A later build reading a newer schema says the same, with the schema number.

## 4. Tests for the nine phases

Each phase's tests are written first, in this order. The tolerances in the prompt are kept;
those that depend on measurement are set here. Self-test groups are in
`docs/PLAN-52-TO-55.md`.

| Phase | Build | Tests, with tolerances |
|---|---|---|
| 1. Scene and layouts | 53 | • A scene of 2 beds and 16 objects saves, reopens and compares equal (every field; positions exactly).<br>• Each preset's speaker count and positions match BS.2051, checked for 5.1, 7.1.4 and 22.2 (24 channels, two LFE). Exact to 1e-9°.<br>• Undo restores each edit.<br>• Build 52's reader names the schema, and the session opens without a crash. |
| 2. Renderer core | 53 | • 500 positions on each of 4 layouts (5.1, 5.1.4, 7.1.4, 22.2): gains equal EAR's within 1e-4. Polar and Cartesian, with extent, divergence and zone exclusion among them.<br>• Where power is normalised, the squared gains sum to 1 within 1e-6.<br>• An object on a speaker's position drives that speaker as EAR does.<br>• Zero allocations on the audio thread for one minute of rendering.<br>• Edges: silent input, denormals, NaN positions and a one-speaker layout never produce NaN or inf. |
| 3. Beds and output | 53 | • A 7.1.4 bed to 7.1.4 is bit-identical to its input.<br>• The same bed to 5.1.4 equals EAR's direct-speakers render within 1e-4.<br>• A moving object on a 1 kHz tone: above 5 kHz stays below −100 dBFS (no clicks).<br>• Bounce and real-time capture null below −120 dBFS.<br>• Soak: 64 moving objects at a 64-sample buffer for 30 minutes, no dropout, no memory growth. |
| 4. Panner and automation | 54 | • An automated orbit puts the object at the expected position at five checked blocks, within 1e-4.<br>• Every panner edit is undoable.<br>• Read, touch, latch, write and trim each work on a position lane. |
| 5. Binaural | 54 | • An object at 90° azimuth: the interaural time difference at the output equals the HRTF's own within one sample.<br>• Straight ahead: left and right within 0.5 dB.<br>• The convolution's latency is reported to delay compensation, and the null with its compensation is exact.<br>• An invalid SOFA file is refused with a message, and nothing else changes. |
| 6. Fold-down and monitor | 54 | • The 7.1.4 to 5.1 to 2.0 chain equals the product of the documented tables within 1e-6.<br>• Bass management: the low band sums to the sub within 0.1 dB at 40 Hz, for a 4th-order Linkwitz-Riley crossover at 80 Hz. Its sum with the highs is flat within 0.1 dB from 20 Hz to 20 kHz.<br>• Per-speaker delay is exact to one sample. |
| 7. ADM import and export | 55 | • 8 bed channels and 16 moving objects export and reimport with positions equal at ten checked times, within 1e-4.<br>• EAR renders the exported file within −80 dB RMS of Tonkori's own render.<br>• Tonkori imports and renders EAR's test files to the same tolerance. |
| 8. Immersive loudness | 55 | • A −23 LUFS stereo file reads −23.0 within 0.1 LU on 2.0.<br>• On 5.1 the weights equal BS.1770's.<br>• Height channels take BS.1770's weight for their azimuth (1.41 between 60° and 120° when below 30° elevation, else 1.0). The weight is recorded in the release notes. |
| 9. Ambisonics | 55 | • A plane wave encoded from 12 directions to third order and decoded to 7.1.4 peaks at the speaker nearest each direction, within 20° (the layout's widest gap between neighbours is 45°).<br>• A B-format file round-trips with identical ACN order and SN3D normalisation. |

## 5. Names and scope

- **Naming.** Every menu, window, file and README line says "Tonkori Immersive". The README
  carries one sentence on Dolby, as the rules give it.
- **Out of scope:**
  - Dolby's formats and tools;
  - streaming codecs;
  - head tracking;
  - room correction beyond TotalMix FX;
  - live object streaming;
  - hardware.
- **Delivery:** ADM in BW64, or discrete multichannel stems.
