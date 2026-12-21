# Build 65: Lapidary, the microphone simulator

The owner asked for this on 12 Dec ("a 64 bit mic simulator... all the best and the classics in one plugin"), and on
13 Dec added the Soyuz range and the research into the best microphones of every type worldwide. On 14 Dec he asked to
begin building it. Each microphone is rebuilt from what its maker published and renamed with Tonkori's own take.
Minerals and stones were the theme proposed on 13 Dec; it is used here and is easy to change.

The app still names itself "Build 57" (the owner, 14 Dec: keep it going as is).

| Item | Status | Proof |
| --- | --- | --- |
| Lapidary: one plug-in for the collection, under Plug-ins > Tonkori Built-in > Saturation & Colour | **Built** | Self-test group 191, 16 checks |
| Ten microphones from published data, with the Reference: Moonstone, Carnelian, Jade, Hematite, Onyx, Citrine, Topaz, Beryl, Zircon, Slate | **Built**: each within 0.5 dB of its published curve (1/24-octave smoothed) and 1.5 dB of the published points, 30 Hz to 16 kHz, at 44.1, 48 and 96 kHz | Group 191 |
| Pattern (the model's own: cardioid, hypercardioid, omni), angle 0 to 180 degrees, distance 2 cm to 3 m | **Built**: angle and proximity by a first-order capsule's physics (within 0.3 dB), smooth under automation; off-axis colour above it calculated from the capsule's size | Group 191 |
| Recorded with: takes out the microphone a track was recorded with (its boost limited to +12 dB) | **Built**: recorded with one and played as another matches the other within 0.5 dB | Group 191 |
| The electronics: tube, FET and transformer, at four times the sample rate | **Built**: 0.5 % THD at each published maximum SPL, set by Level at the capsule; aliasing below −100 dB; 96 samples of latency, reported | Group 191 |
| Self-noise at the published level | **Built**: within 1.5 dB(A) | Group 191 |
| 64-bit end to end; no allocation on the audio thread; filters designed off it and crossfaded in | **Built** | Group 191 |
| The window: the microphone's portrait, its polar pattern at five frequencies with the source on it (drag to set the angle), the response as set, the backlit display | **Built** | Screenshots robot (Ink and Paper) |
| An original body for every microphone, rendered in 3D to its published length and diameter | **Built**: 11 portraits, plus the line-up of the classics to come | Group 191 checks each is in the app |
| 17 factory presets, by instrument (vocals, guitars, drums, piano, strings, room, broadcast) | **Built**, from each microphone's published uses | Group 191 |
| The 22 classics on the roster (Sony C-800G, Schoeps MK 4, DPA 4006, Sennheiser MKH 416, RCA 88-A, Royer R-121, Beyerdynamic M 160, Shure SM57 and SM7B, Electro-Voice RE20; Neumann and Telefunken U 47, M 49, U 67; Sony C-37A, C-38B, C-100; RCA 44-BX and 77-DX; AEA R84 and R88; Coles 4038; Telefunken Copperhead) | **Deferred**: their data sheets are on sites this build's workspace cannot reach. Each goes in when its sheet can be read and its curves stored | `docs/MICS.md` |
| The calculated off-axis colour, checked against published polar plots | **Deferred**, for the same reason | `docs/MICS.md` |
| 013 Ambisonic | **Deferred**: its published curve is the 013 cardioid's; its B-format belongs with Tonkori Immersive | `docs/MICS.md` |
| Credit for the microphone data in the About window | **Deferred**: the credit is in the README, `docs/MICS.md` and `resources/mics/soyuz/` with the licence | |

The name Lapidary was cleared on 15 Dec: the Canadian Trademarks Database has no mark in classes 9, 15, 41 or 42 that
contains it, and the plug-in market has no audio product of that name (`docs/TRADEMARKS.md`).

## Linux results, 15 Dec

- **The full self-test:** 2,100 checks passed and 1 failed. The failure is the known Linux-only MXF IMX 50 check: this
  Linux build's FFmpeg has no MPEG-2 encoder, and the check passes on the Mac.
  - In the first full run, the 300-input background-recording check failed. The workspace disk had fallen below the
    recorder's free-space reserve: three segments of 300 channels, about 10 GB. With space freed, it passes.
  - The first run also caught Lapidary missing from `docs/TRADEMARKS.md`. It was cleared and added.
- **Group 191:** 16 of 16.
- **Robots:** menus 1,429 of 1,429, with Lapidary opened while playing, in 64-bit; screenshots 31 of 31, with its
  window in Ink and Paper.

## Sources and licences

- **SOYUZ Microphones Open Technical Dataset**, CC BY 4.0. It provides the curves and specifications of the ten
  models, read from github.com/Soyuzmicrophones/soyuz-microphones-open-data at commit 5603e5b. It is copied unmodified
  into `resources/mics/soyuz/` with its licence and smoothed into `src/fx/mics/MicCurves.inc` by
  `tools/mics/make-curves.py`.
- **The portraits and the line-up** are rendered with Blender (GPL; a tool, nothing of it ships) from Tonkori's own
  models in `tools/mics/render/`.
- No new code dependency.

## Try it on the Mac Studio

1. Put Lapidary on a vocal track: **Plug-ins > Tonkori Built-in > Saturation & Colour > Lapidary**. Its window opens
   on Moonstone.
2. Click the microphone's name (top left) and choose from the groups: Large condenser, Small condenser, Tube, Dynamic,
   Overhead.
3. Drag the blue dot on the polar plot around the capsule. The bright response curve loses its top as you go off
   axis. Turn **Distance** down to 5 cm and listen to the low end grow.
4. If the track was recorded with a microphone that is in the list, set **Recorded with** to it.
5. Raise **Level at the capsule** toward 150 dB SPL to drive the electronics. The display shows the THD at full scale.
