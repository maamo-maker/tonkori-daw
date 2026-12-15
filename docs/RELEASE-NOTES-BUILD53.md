# What's new in build 53

Build 53 is the first of Tonkori Immersive's three builds: phases 1 to 3 of the Tonkori Immersive build prompt, the scene, the renderer and the output. Tonkori Immersive is Tonkori's own bed and object system on open standards (ITU-R BS.2051, BS.2076 and BS.2127); it is not Dolby Atmos and does not read or write Dolby's proprietary formats. `docs/DESIGN-IMMERSIVE.md` is the design note Step 0 asked for: the sources, the audit, the six design answers and every phase's tests with their tolerances. The main line built phases 1 and 3 and the interface; lane B built phase 2 (the renderer) and the soak. Every item's tests were written before its code.

Notes for build 52 are in `docs/RELEASE-NOTES-BUILD52.md`.

## Fixed

| Item | Status | Tested by |
|---|---|---|
| On a session's first render, the Object plug-in said it had one channel (it read its layout only once prepared), so the engine folded its output to mono and copied it to every speaker | **Fixed**: it asks the session's output layout while the graph is built | Self-test 72: a moving object is loudest at 7 different speakers over a turn |
| Beat Detective's Conform, with a beat's grid line at the session's start, moved that beat's piece to before 0:00; the engine put it at 0 with its length, over the piece before, and the next Conform could leave an empty clip (the likely cause of Build 52's soak crash, found under AddressSanitizer by lane D) | **Fixed** (lane D): a piece moved before 0 starts at 0 and plays from the same point in its audio, so its attack still lands on the grid; one that would end before 0 or be shorter than a millisecond is removed | Self-test 113: three Conforms with the first beat on the start, no clip under another, none empty, every attack within 1 ms of its grid line; Conform while the session plays on its own audio thread, seeds 52 and 55 to 75 |
| A fader or pan drag in the mixer was not undoable: Undo put back the stored level, but the fader kept playing where the drag left it | **Fixed** (lane D): a drag, a typed level and the strip menu's Fader to 0 dB and Pan to centre are each one undo step, in the mixer, the track header and the Inspector | Self-test 114 |
| MTC quarter frames left at their block's start, all of a block's at once | **Fixed** (lane D): each leaves at its own time | Self-test 114 |
| Objects with a size cost 57 µs a render (polar) or 18 µs (Cartesian) on 7.1.4: sixty-four could not play in real time | **Fixed** (lane B): sources beyond an extent's reach are set aside before any trigonometry (polar, 4 times cheaper); speakers with the same grid gains share one sum (Cartesian, 1.9 times). The gains are the same bit for bit | Self-test 79: 2,400 objects with sizes on four layouts equal phase 2's gains exactly |

## Built

| Item | Status | Tested by |
|---|---|---|
| Phase 1: scene and layouts | **Built**: beds, objects (with the ADM's metadata: gain, extent, divergence, zone exclusion, channel lock, screen reference) and the output layout, saved in the session with a schema version. Eight presets: 2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4 and 22.2 from BS.2051's tables, and 9.1.6, Tonkori's own. The layout editor is the Monitor window (below). A build that cannot play a scene says so and plays its tracks plainly | Self-test 70: 2 beds and 16 objects save, reopen and compare equal; 5.1, 7.1.4 and 22.2 (24 channels, two LFE) speaker by speaker against BS.2051; three Undos restore a scene |
| Phase 2: the renderer (lane B) | **Built**: BS.2127's object path ported to real-time C++: the point-source panner, polar and Cartesian extent, divergence, zone exclusion, channel lock and screen reference. A Cartesian object on a layout outside BS.2051 (9.1.6, a custom one) is converted to polar by BS.2127's functions. It allocates nothing on the audio thread | Self-test 71: 3,360 objects on seven layouts within 1e-4 of EAR's gains (worst under 1e-7); squared gains sum to 1 within 1e-6 where BS.2127 normalises; an object on each of 69 speakers drives that speaker alone; a minute at 64 samples, no allocation |
| Phase 3: beds and output | **Built**: Track > Tonkori Immersive > Make Bed, in any preset. A bed in the output layout plays channel to channel; in another, by BS.2127's direct-speakers path (EAR's mapping rules, then by label, by position, LFE to LFE, then the point-source panner). Objects and beds play to the speaker bus, a track named "Tonkori Immersive", which plays to the device outputs you choose | Self-test 72: all 644 bed channels of every preset to every BS.2051 output within 1e-4 of EAR's direct-speakers gains (worst 1e-9); a 7.1.4 bed to 7.1.4 bit for bit; the same bed to 5.1.4 equal to the mix within 2e-8 |
| Objects | **Built**: Track > Tonkori Immersive > Make Object. The Object plug-in, last on the track, renders the track's first channel to the output layout. Its X, Y, Z and Size are automation lanes. Gains are computed on a grid of 32 samples of session time and interpolated between, so a bounce equals playback at any buffer size | Self-test 72: an object orbiting at 1 kHz leaves nothing above 5 kHz higher than -151 dBFS (the limit is -100); a bed and 8 moving objects bounced at 512-sample blocks and played at 64 are identical; silent, denormal and NaN input and NaN positions give finite samples |
| The basic monitor | **Built**: Track > Tonkori Immersive > Tonkori Immersive Monitor: the output layout (a preset, or edited into one of your own: speakers added, removed, named and placed), each speaker's trim, delay, mute and solo, and the device output the speakers start at. Changing the layout while playing takes effect at once. Every edit is one Undo step | Self-test 72: trim -6 dB, a 10-sample delay exact to the sample, a mute, a solo. Robot: 5.1.4 chosen, a speaker trimmed, undone |
| The soak and the load test (lane B) | **Built**: self-test 79 plays 64 moving objects (a quarter with a moving size) to 7.1.4 in real time at 64 samples for as long as `TONKORI_SOAK_MINUTES` says (1 in CI, 30 on demand through the "Tonkori Immersive soak" workflow), checking every block arrives, finite, with no memory growth and no allocation. Help > Tonkori Immersive Load Test... measures on your own Mac and sound card | Self-test 79; robot |

## Deferred

| Item | Status |
|---|---|
| The soak in real time on GitHub's Mac runner | **Measured, not gated there** (the owner's choice): on the shared macos-15 runner (run 104), 64 moving objects took 101.3% of a 64-sample block on average (99th percentile 408.8%), and the runner itself woke the audio thread up to 3.66 ms late, longer than a 1.33 ms block, so 18,955 of 45,000 blocks were late. Every pull request's run still checks that the audio flows, never silent, always finite, with no memory growth (1.17 MB, under 2) and no allocation (0), and prints the late count. No dropout is a check in the soak workflow (`TONKORI_SOAK_STRICT=1`) and in Help > Tonkori Immersive Load Test on the Mac Studio. Lane B is cutting the render's cost |
| The 30-minute soak and the CPU of 128 objects on the Mac Studio | **Deferred to the owner**: Help > Tonkori Immersive Load Test, 64 then 128 objects at a 64-sample buffer. The object limit stays 128 unless it shows dropouts there |
| The MADIface Pro's output count at 48, 96 and 192 kHz, measured on the Mac Studio | **Deferred to the owner**: Help > Tonkori Immersive Load Test names the sound card and its outputs; RME's specification gives 64, 32 and 16 MADI channels |
| The 3D panner window | **Phase 4, Build 54** (lane C). Until then an object is placed by its X, Y, Z and Size lanes |
| Fold-down, bass management | **Phase 6, Build 54** (lane B) |

## Try it

1. Select a mono track, then Track > Tonkori Immersive > Make Object.
2. Select a multichannel track, then Track > Tonkori Immersive > Make Bed > 7.1.4.
3. Track > Tonkori Immersive > Tonkori Immersive Monitor: choose your speakers' layout and the output they start at (on the MADIface, the first MADI channel of your speaker feeds).
4. Show the object track's automation, pick X, Y or Z, and draw a movement; play.
5. Help > Tonkori Immersive Load Test..., 128 objects, Run.

## Licences

Build 53 ports two openly licensed references; neither is linked into the app. No vendor licence was requested and no vendor was contacted.

- EAR, the EBU ADM Renderer (BS.2127's reference): BSD-3-Clause-Clear, at `5bb17b4`. Parts ported to C++ are credited in each file's header; its gains for the tests are generated by `tools/ear-oracle/` into `tests/immersive/`
- libear: Apache-2.0, at `2db69f8`. Parts ported are credited in each file's header
- Everything else as in build 52
