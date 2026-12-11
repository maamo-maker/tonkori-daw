# What's new in build 54

Build 54 is the second of Tonkori Immersive's three builds: phases 4 to 6 of the Tonkori Immersive build prompt, the panner, the binaural monitor and the monitor section. Tonkori Immersive is Tonkori's own bed and object system on open standards; it is not Dolby Atmos and does not read or write Dolby's proprietary formats. Lane C built phase 4 (the panner), lane D phase 5 (binaural) and lane B phase 6 (fold-down and bass management); the main line merged, tested and released them. Every item's tests were written before its code.

Notes for build 53 are in `docs/RELEASE-NOTES-BUILD53.md`.

## Fixed

None new in this build. Build 53's fixes (lane D's Conform, fader undo and MTC timing) are carried.

## Built

| Item | Status | Tested by |
|---|---|---|
| Phase 4: the 3D panner (lane C) | **Pending**: lane C's `lane-panner` branch. This row is filled in when it is merged | Self-test 73 |
| Phase 5: the binaural monitor (lane D) | **Built**: a Tonkori processor, "Binaural" (Plug-ins > Insert Plug-in...), plays a speaker layout on headphones. Each speaker goes through the head-related impulse responses for its direction; LFE goes to both ears unfiltered. Its window chooses the HRTF set and the layout (Auto follows the channel count), shows the set's directions, rate, licence and latency, and has Import Personal HRTF.... SOFA files (AES69) are read through libmysofa, resampled to the session's rate, interpolated between measurements. The shipped set is TH Köln's Neumann KU100 (2,354 directions). Convolution is partitioned in 128-sample blocks in the frequency domain; latency is 128 samples, reported to delay compensation; the audio thread allocates nothing | Self-test 74 (20 checks): an object at 90° gives an interaural time difference of 33 samples, the HRTF's own 33; straight ahead L and R within 0.5 dB; −135.8 dB against a direct convolution; blocks of 64, 333 and 1 sample give the same output; an invalid SOFA file (text, empty, cut short) is refused with its reason and nothing changes; the engine compensates the latency in a rendered session |
| Phase 6: fold-down and the monitor section (lane B) | **Built**: Window > Tonkori Immersive Monitor Section. The speaker set monitored is the output layout or one its tables fold it down to (7.1.4 offers 5.1 and 2.0), played on the room's own nearest speakers. 5.1 to 2.0 is ITU-R BS.775's table; 7.1.4, 5.1.4 and 7.1 to 5.1 are Tonkori's documented tables in `src/immersive/FoldDown.h`; every gain is an editable cell (one Undo each) with Back to the Documented Tables. Bass management: a 4th-order Linkwitz-Riley crossover from 40 to 200 Hz, each speaker's lows to the sub (22.2: each side to its own sub), the LFE's own content at −10 to +10 dB. Speaker solo and Clear Solo. Order: fold-down, bass management, then each speaker's trim, delay and mute. The speaker set, bass management and solo are how the session is listened to, so they are kept with the session but are not Undo steps | Self-test 75: 7.1.4 to 2.0 equals BS.775 × the 7.1.4 to 5.1 table within 1e-6; the full set bit for bit; 40 Hz on five mains reaches the sub as the sum of their LR4 low bands within 0.1 dB; a speaker plus the sub flat from 20 Hz to 20 kHz within 0.1 dB; delay exact to 7 samples after a fold-down; a minute at 64 samples with everything on makes no allocation. Robot: a 7.1.4 bus monitored on 2.0 with bass management, a gain edited and undone |

## Deferred

| Item | Status |
|---|---|
| Head tracking | **Out of scope**, as the design note says |
| Objects rendered straight to binaural, without virtual speakers | **Deferred**: binaural plays the speaker bus, after phase 2's renderer, as the design note places it |
| Fold-down tables for 9.1.4, 9.1.6 and 22.2 down to 7.1.4 | **Deferred**: those layouts monitor only themselves until their tables are written |
| A headphone output of its own beside the speakers (the binaural render on its own device pair while the speakers play) | **Deferred**: the Binaural processor plays the speaker bus where it is inserted; a separate headphone feed needs a second output from the bus |
| SADIE II as the shipped HRTF set | **Not shipped**: the files' own licence attribute is the University of York's non-commercial licence, which disagrees with the licence file beside them. TH Köln's set has one licence, in the file and beside it. `resources/hrtf/README.md` has the details |

## Try it

1. Window > Tonkori Immersive Monitor, choose 7.1.4.
2. Window > Tonkori Immersive Monitor Section, choose "2.0 (fold-down)", switch Bass management on; double-click a gain to edit it, then Undo.
3. Solo a speaker; Clear Solo.
4. On the "Tonkori Immersive" track (the speaker bus), Plug-ins > Insert Plug-in..., "Binaural"; listen on headphones. In its window, Import Personal HRTF... reads your own SOFA file.

## Licences

- libmysofa: BSD-3-Clause (Symonics GmbH, Christian Hoene), pinned in `deps.lock`, built from source and linked
- TH Köln Neumann KU100 HRIR set (B. Bernschütz): CC BY-SA 3.0, shipped unmodified with its attribution in `resources/hrtf/LICENSE-TH-Koeln-KU100-L2354.txt` and in the processor's window
- ITU-R BS.775 and BS.2051 are open recommendations
- Everything else as in build 53. No vendor licence was requested and no vendor was contacted
