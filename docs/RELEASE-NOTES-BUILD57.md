# What's new in build 57

Build 57 brings video tracks (lane B), Tonkori's factory preset library (907 presets on 40 plug-ins, each named by
the naming guide and measured against what its description says), 55 factory chains, Space's room simulator with the
Tonkori room library (lane D), File > Convert to Ambisonics, and three fixes that the preset measurements found. It
was tried on the Mac Studio as one build (run 164) before it was merged.

Build 56 (control surfaces) is still to be merged; notes for build 55 are in `docs/RELEASE-NOTES-BUILD55.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| The Bus Strip's true-peak limiter let about 0.2 dB through: a -1 dBTP ceiling read -0.79 dBTP on the session's own meter (main line) | **Fixed**: its detector is now the meter's interpolator (96-tap Kaiser sinc, beta 8), and in true-peak mode it holds the gain flat 12 samples either side of a peak. True-peak latency grows by 18 samples, which is reported and compensated | Group 119: every Bus Strip preset driven 12 dB over stays under its ceiling; group 27 |
| The EQs' 18 dB/oct high- and low-pass were 7.8 dB down at their frequency instead of 3 (odd-order Butterworth sections used the even-order formula) (found by lane C, fixed on the main line) | **Fixed**. Sessions with an 18 dB/oct pass filter now sound as the slope says: a gentler knee | Group 27: every slope from 12 to 48 dB/oct, high and low, is 3 dB down at its frequency (within 0.15 dB) |
| The Dynamics plug-in's gate never opened on held notes or speech, its expander pulled a bass line down 88 dB, and its look-ahead limiter let a hot drum mix 1.1 dB over (lane B) | **Fixed**: the gate and expander read a held peak; the gate opens in its attack time and closes after its hold; the look-ahead gain is the lowest asked for across the window | Group 116 (`DynamicsGateTests.inc`), written first |

## Built

| Item | Status | Tested by |
|---|---|---|
| Video tracks and playlists, video editing, satellite and offline tracks, Video Monitor, timecode overlay, Video Universe, Broadcast MXF (IMX 50/40/30, DNxHD 440) (lane B) | **Built** | Groups 107 to 109 |
| Presets in the plug-in window (main line) | **Built**: the preset name, with * once a setting moves; < and > step through factory and your own presets; Find a Preset... searches name, category, description, basis and tags; categories; Save As, Rename, Delete, Show Folder. Presets are data in `resources/presets`, and old names still work | Group 115; MIDI robot |
| Dynamics family, 228 presets (lane B) | **Built**: Dynamics, Compressor, Bridge, Valve, Opto, Transient Shaper, De-esser, Limiter | Group 116: each preset's gain reduction, attack and tail, gate, de-esser band and ceiling measured on reference loops |
| EQ, strips and stereo, 232 new presets (lane C) | **Built**: Parametric, Graphic, Precision, Passive, Dynamic and Match EQ, Channel Strip, Desk and its modules, MS Encoder, Spot Aligner, Imager | Group 117: every curve, level, width and delay that a description states |
| Rooms family (lane D) | **Built**: Reverb 39, Space 48, Halo 24, Binaural 16. Binaural gains Room, Room decay and LFE in the ears | Group 118: decay, pre-delay and level as described |
| Space's room simulator and the Tonkori room library (lane D, #40) | **Built**: Space > Room Simulator renders a rectangular room's true-stereo response from its size, 21 finishes, floor and wall covers, source distance and spread, microphone pair and humidity (image sources after Allen and Berkley, 1979, with octave-band absorption and ISO 9613-1 air absorption; an Eyring-timed diffuse tail). 18 rooms from a vocal booth (0.16 s) to a stone cathedral (7.4 s), each a Space preset; Load IR... writes them as IR files, and saves whatever Space is playing | Group 120: the physics, each room's decay against what is published for its kind, the presets and the IR files |
| Mastering, delivery, meters and generators, 163 new presets (main line) | **Built**: Master Shaper, Multiband, Exciter, Bus Strip, Redither, Tone, Generator, Loudness Check and meters. Delivery figures come from EBU R 128 and s1, ATSC A/85, ARIB TR-B32, OP-59 and AES TD1004/TD1008 | Group 119: ceilings, loudness targets, tones, timecode rates and word lengths measured |
| Factory chains, 55 (main line) | **Built**: Track > Presets > Add Factory Chain... (vocals, dialogue, drums, bass, guitars, keys, strings, mix bus, mastering, delivery, immersive, creative); placed before the fader, one Undo | Group 119 |
| File > Convert to Ambisonics (main line) | **Built**: mono or stereo files to ambiX or FuMa, order 1 to 3; mono at an azimuth and elevation, stereo at ±30/45/90 degrees or a custom width and height; next to the originals or into the session as ambisonic beds | Group 121 |

## Deferred

| Item | Why |
|---|---|
| Measured real rooms from open-licence collections | The library is computed rooms for now; only clearly open licences will be added |
| Rooms other than rectangles (fan-shaped halls, balconies, domes); scattering in the early part | The image method used is exact only for a rectangle; the late part stands in for scattered sound |
| Delay, Echo and Flanger presets (lane B) | Next on lane B |
| Measuring the Match EQ's smoothing; the two stereo spot presets | Described, not measured (lane C) |
| A gated reverb inside Reverb | The engine has no gate; Space's truncated responses stand in |

## Licences

No new dependency. The room simulator's absorption coefficients are numbers from the pyroomacoustics materials
database (MIT licence); no code was taken. Binaural's HRTF set is unchanged: TH Köln KU100 (CC BY-SA 3.0), read with libmysofa (BSD-3-Clause).
Video uses the FFmpeg already in the build (LGPL-2.1). Preset names carry no person's, brand's or platform's name;
each preset's technique and source are in its `basis`, and the research notes are in `docs/presets/`. The project's
licensing and non-commercial status are unchanged.
