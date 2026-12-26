# Dynamics presets: research

Build 57 presets, lane B. This file covers eight plug-ins: `dyn.dynamics`, `dyn.compressor`, `dyn.bridge`, `dyn.valve`, `dyn.opto`, `dyn.transient`, `dyn.deesser` and `dyn.limiter`. Section 4 covers the family's three delays: `fx.delay`, `fx.echo` and `fx.flanger`.

It gathers the publicly documented mixing and mastering technique that the presets are built from, sorted by source type and then by plug-in. Every figure is paraphrased from the source named beside it.

The rules the presets follow:

- No preset name carries a real person's name, a brand, a model number or a platform (docs/PRESETS.md; group 115 refuses the names it knows).
- Where a technique comes from a named engineer, a product or a classic unit, the name stays here and in the preset's `basis`, never in its `name`.
- Each preset's `basis` says which technique it applies and where that technique is documented.

Figures from vendors' blogs and retailers' pages are marked *secondary*. They describe common practice or a unit's published specification; they are not measurements of ours.

---

## 1. Sources by type

### 1.1 Standards and recommendations

| Ref | Document | What it sets | Link |
|---|---|---|---|
| S1 | EBU R 128 (v5.0) | Programme loudness −23 LUFS; true peak no higher than −1 dBTP in production, measured to ITU-R BS.1770 and EBU Tech 3341; distribution limits may be lower (EBU Tech 3344) | https://tech-qual.ebu.ch/files/live/sites/tech/files/shared/r/r128v5_0.pdf |
| S2 | ITU-R BS.1770 | The algorithms for programme loudness and true-peak level (oversampled inter-sample peak) | cited in S1 |
| S3 | ITU-R BS.1864 | −24 LKFS for the international exchange of digital television | https://www.itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1864-0-201003-S!!MSW-E.docx |
| S4 | ITU-R Report BS.2434 | Regional table: A/85 −24 ± 2 LKFS and −2 dBTP; R 128 −23 ± 0.5 LUFS and −1 dBTP; Japan TR-B32 −24 LKFS and −1 dBTP; Australia OP-59 −24 LKFS and −2 dBTP | https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-BS.2434-2018-PDF-E.pdf |
| S5 | ATSC A/85 | US television: −24 LKFS, true peak no higher than −2 dBTP | https://www.atsc.org/atsc-documents/a85-techniques-for-establishing-and-maintaining-audio-loudness/ |
| S6 | AES TD1004.1.15-10 | Streaming and network file playback: a −16 to −20 LUFS window and a −1 dBTP ceiling | summarised at https://www.pro-tools-expert.com/production-expert-1/aes-update-loudness-recommendations-for-audio-only-streaming |
| S7 | AES TD1008 (2021) | Internet streaming and on-demand: true peak no higher than −1 dBTP at a lossy codec's input; speech and "assorted" content at −18 LUFS | https://productionadvice.co.uk/td1008/ ; §4 as quoted in https://raw.githubusercontent.com/M-Igashi/baken/main/docs/true-peak-ceiling.md |
| S8 | Audiobook submission requirement (a major audiobook distributor), as published in audiobook mastering guides | Peaks no louder than −3 dB; RMS between −23 and −18 dB; noise floor under −60 dB. A guide's recipe limits at −3.5 dB for margin | https://support.audacityteam.org/au3/audio-editing/audiobook-mastering ; https://us.auphonic.com/blog/2026/01/15/rms-loudness-normalization-for-audible-acx/ |

Secondary platform guidance, as reported:
- Podcasts: −16 LUFS with −1 dBTP, Apple's podcast guidance (https://auphonic.com/blog/2019/06/12/the-new-loudness-target-war/).
- Music services: masters normalised near −14 LUFS, keeping true peak below −1 dBTP, or −2 dBTP for a louder master (https://audio.com/blog/what-are-lufs).
- A Sound On Sound answer argues true peak should never pass −1 dBTP, with a case for −3 dBTP before lossy encoding (https://www.soundonsound.com/sound-advice/q-how-loud-should-master-tracks-intended-streaming).

### 1.2 AES papers

| Ref | Paper | What the presets take from it | Link |
|---|---|---|---|
| A1 | Giannoulis, Massberg, Reiss, "Digital Dynamic Range Compressor Design — A Tutorial and Analysis", JAES 60(6), 399–408, 2012 | What threshold, ratio, knee width, attack and release do; peak against RMS detection; a log-domain detector after the gain computer gives a smooth envelope | https://www.aes.org/e-lib/browse.cfm?elib=16354 |
| A2 | Giannoulis, Massberg, Reiss, "Parameter Automation in a Dynamic Range Compressor", JAES 61(10), 716–726, 2013 | Listening tests with nine expert mixing engineers and seven amateurs on preferred compressor settings for music; ratio, knee and time constants follow from the programme, leaving threshold as the user's "how much" | https://aes2.org/publications/elibrary-page/?id=16965 |
| A3 | Ma, De Man, Reiss et al., "Intelligent Multitrack Dynamic Range Compression", JAES, 2015 | Best-practice rules for multitrack compression, evaluated against human mixes | https://joshreiss.github.io/documents/2015/Ma%202015%20-%20Intelligent%20Multitrack%20Compression.pdf |
| A4 | Floru, "Attack and Release Time Constants in RMS-Based Feedback Compressors", JAES 47, 788–804, 1999 | How attack and release combine with RMS detection (cited by A1's author) | https://secure.aes.org/forum/pubs/journal/?ID=174 |

### 1.3 Books (cited through the sources that report them)

- **Upward compression:** B. Katz, *Mastering Audio* (Focal Press). Cited by the encyclopaedia entry on parallel compression for describing it as upward compression, which raises the audibility of softer passages (https://en.wikipedia.org/wiki/Parallel_compression).
- **The name:** R. Izhaki, *Mixing Audio* (Focal Press). Cited by the same entry for the name "New York compression" and for its use by New York mix engineers.
- **The trick:** B. Owsinski, *The Mixing Engineer's Handbook* (1999). Credited with naming the "New York compression trick" (https://flypaper.soundfly.com/?p=22825).

### 1.4 Magazine technique articles and interviews

**Sound On Sound**

| Ref | Article | Technique | Link |
|---|---|---|---|
| M1 | P. White, "Compression & Limiting" | Musical attack usually 1–20 ms to start; auto attack/release for complex mixes and vocals; RMS detection lets short peaks pass | https://www.soundonsound.com/techniques/compression-limiting |
| M2 | "How & When To Use Mix Compression" | Mix compression: a very low ratio, around 1.5:1 to 2:1, with a low threshold, so it works gently most of the time | https://www.soundonsound.com/techniques/how-when-use-mix-compression |
| M3 | "The SOS Guide To Mix Compression" | Optical, variable-mu, VCA and FET designs are all used on the mix bus; a programme-dependent ("auto") release suits it | https://soundonsound.com/node/4910242 |
| M4 | "Multi-Stage Compression" | The classic vocal chain: a fast, high-ratio peak stage feeding a slow optical leveller | https://www.soundonsound.com/techniques/multi-stage-compression |
| M5 | Two-compressor vocal article | Peak catcher at 2 ms attack, 8:1, 10 ms release, then a slower, gentler second stage | https://www.soundonsound.com/node/4918997 |
| M6 | Stacking compressors on vocals (Cubase) | First stage fast with a high ratio on the biggest peaks; later stages slower, gentler ratios, lower thresholds | https://www.soundonsound.com/techniques/cubase-vocals-stacking-different-compressors |
| M7 | Drum compression | Start at about 1 ms attack, 100 ms release and 3:1, then lower the threshold | https://www.soundonsound.com/node/4915760 |
| M8 | "Parallel Compression" (glossary) and Reason workshop | Blend a heavily compressed copy under the dry signal; the "New York drum trick" | https://www.soundonsound.com/node/4926574 ; https://www.soundonsound.com/techniques/reason-parallel-compression |
| M9 | M. Senior, "Techniques For Vocal De-essing", May 2009 | Turn the vocal down only on the esses: split-band, wide-band, or by automation | https://www.soundonsound.com/techniques/techniques-vocal-de-essing |
| M10 | "Managing Sibilance" | Female voices usually have higher esses than male; deal with sibilance early in the chain | https://www.soundonsound.com/techniques/managing-sibilance |
| M11 | Sibilance spectrum example | Main sibilant energy around 4–6 kHz in the example, with content past 10 kHz | https://www.soundonsound.com/node/4922187 |
| M12 | "Advanced Gating Techniques", parts 1 and 2 | Release is the most important setting after threshold; hysteresis and hold; a key filter keeps the kick off a snare gate; very fast gates can click | https://www.soundonsound.com/techniques/advanced-gating-techniques-part-1 |
| M13 | "Using Gates & Expanders" | Fast attack and release for drums: too short clicks, too long dulls the hit; hold allows a shorter release; range sets how far the gate closes | https://www.soundonsound.com/techniques/production-techniques-using-gates-expanders |
| M14 | "Mixing Multitracked Drums" | Fast gates on kick and snare; stereo-link tom gates; roll off low end in the key against kick spill | https://www.soundonsound.com/techniques/mixing-multitracked-drums |
| M15 | M. Senior, "Using Transient Processors", June 2023 | Boosting attack raises peak level; boosting attack in parallel and low-passing it focuses the extra attack on the low end; attack reduction can tidy layered drums | https://www.soundonsound.com/techniques/using-transient-processors |
| M16 | P. White, transient designer review, 1998 | Attack and sustain controls with no threshold; sustain tightens a kit to a dry decay, or makes it ring with the room | https://www.soundonsound.com/reviews/spl-transient-designer |
| M17 | Look-ahead limiters (Q&A) | The ultimate peak control is a look-ahead brickwall limiter: a short delay before the gain element, infinite ratio | https://www.soundonsound.com/sound-advice/q-there-more-limiter-compressor-infinite-ratio |
| M18 | Limiter review (inter-sample peaks) | A limiter that detects inter-sample peaks avoids D-A clipping on reconstruction | https://www.soundonsound.com/reviews/sony-oxford-limiter |
| M19 | Variable-mu compressor review | Its six time-constant positions, quoted in §1.5 | https://www.soundonsound.com/node/4929851 |
| M20 | Optical leveller clone review | Compress mode is a soft knee near 4:1; Limit is effectively infinite; peak reduction up to 40 dB | https://www.soundonsound.com/node/4913644 |
| M21 | Diode-bridge compressor review | Two-stage auto recovery: fast for loud transients, then a slow curve as gain reduction falls | https://www.soundonsound.com/reviews/rupert-neve-designs-5254 |

**Other magazines and vendors' teaching pages**

| Ref | Source | Technique | Link |
|---|---|---|---|
| M22 | Tape Op, "Noise Gates" | Filter the key so a kick gate opens only on the kick; release is stated per 20 dB; hold about 0.5 s rides out a note's decay | https://tapeop.com/tutorials/33/noise-gates |
| M23 | Home Studio (archive), "Gating Techniques" | Drum gates need attack of 500 µs or less; release depends on drum size and tuning; don't cut a tom's resonance | https://www.muzines.co.uk/articles/gating-techniques/4199 |
| M24 | *Secondary:* mix-bus guides | 2:1, attack around 10–30 ms, 1–4 dB of gain reduction | https://www.musicradar.com/how-to/compress-mix-bus ; https://www.waves.com/how-to-use-ssl-bus-compressor-classic-mix-glue ; https://uaudio.com/blog/learn-how-to-use-mix-bus-compression |
| M25 | *Secondary:* Apple support, Logic de-esser | Sibilance usually 5–8 kHz in female voices, 3–6 kHz in male | https://support.apple.com/en-vn/102006 |
| M26 | *Secondary:* encyclopaedia entry on de-essing | Sibilance anywhere between 2 and 10 kHz, by voice | https://en.wikipedia.org/wiki/De-essing |
| M27 | *Secondary:* mastering compression guide | Mastering compressors are often variable-mu or optical, at low ratios (2:1, sometimes 1.2:1) | https://musictech.com/2013/11/mastering-part-2/ |
| M28 | *Secondary:* mid-side mastering compression | A few dB on the mid holds the centre and low end while the sides keep their size | https://www.sonarworks.com/blog/learn/pro-mastering-tips-compression-pt-iii-mid-side-compression |
| M29 | *Secondary:* bass compression guides | 2:1 to 4:1 common on bass; slow attack and faster release for punch, medium attack and slow release for smoothness | https://www.izotope.com/en/learn/bass-compression |
| M30 | *Secondary:* serial vocal compression | Fast peak stage at 4:1 to 8:1, then slow levelling | https://www.uaudio.com/blogs/ua/uad-spotlight-ua-1176-la-2a ; https://www.waves.com/how-and-why-to-use-serial-compression |
| M31 | *Secondary:* loud mastering | Look-ahead and oversampling against inter-sample distortion; about 50 ms release for loud masters | https://sageaudio.com/articles/how-to-master-loud-and-clear-without-sounding-harsh |
| M32 | "Using Your DAW's Gates & Expanders" | A look-ahead delays the audio so the gate is open before the transient arrives; an advantage only on sounds with a very fast attack | https://www.soundonsound.com/techniques/using-your-daws-gates-expanders |
| M33 | Gate pre-open on a close snare mic (ReaGate workshop) | A threshold high enough to ignore spill slices the snare's onset even at the fastest attack; a few milliseconds of pre-open keep the onset crisp | https://www.soundonsound.com/techniques/reagate-noise-reduction-media |

### 1.5 Published behaviour of the classic designs

The four vintage-style plug-ins follow the behaviour these designs' documentation gives. The presets use those modes as documented.

| Ref | Design | Documented behaviour | Link |
|---|---|---|---|
| D1 | Variable-mu tube limiter (the classic two-channel unit) | Six time-constant positions, attack / release: 1 = 0.2 ms / 0.3 s; 2 = 0.2 ms / 0.8 s; 3 = 0.4 ms / 2 s; 4 = 0.4 ms / 5 s; 5 = 0.4 ms / programme-dependent, 2 s for single peaks and 10 s for repeated peaks; 6 = 0.2 ms / programme-dependent, 0.3 s up to 25 s. Lateral/vertical (mid-side) operation was a designed mode | M19; https://www.thomann.de/be/fairchild_670.htm ; https://www.soundonsound.com/node/4913505 |
| D2 | Electro-optical leveller | Attack about 10 ms; release about 60 ms for the first half, then 0.5–5 s (some sources: 1–15 s) for the rest, depending on programme and history; Compress (soft, near 4:1) or Limit; up to 40 dB of reduction | https://www.scan.co.uk/PDFs/Products/76516.pdf ; https://www.sweetwater.com/insync/?p=232928 ; M20 |
| D3 | Diode-bridge compressor/limiter | Compressor ratios 1.5, 2, 3, 4 and 6:1; recovery 100, 400, 800 and 1500 ms, plus two programme-dependent autos (about 50 ms on peaks, about 0.5 s or 1.5 s on sustained programme). Separate limiter: fast attack 100 µs–2 ms or slow 5 ms; recovery 100, 200 or 800 ms, or auto | https://www.zzounds.com/item--HEAHA609A?siid=273171 ; https://www.ams-neve.com/?p=3474 ; M21 |
| D4 | Two-knob transient designer | Attack and sustain from two envelope followers with different speeds; no threshold, so every hit is treated alike whatever its level | M16; https://www.soundonsound.com/node/4924336 |

---

## 2. How each plug-in's presets use it

All values below are plain values as the knobs show them. Choice parameters take the choice the panel shows.

### 2.1 `dyn.compressor` (feed-forward compressor: key filter, look-ahead, auto make-up, mix)

- **Ratio and knee** (A1, A2). Gentle levelling at 1.5:1 to 2:1 with a wide knee for buses and mixes (M2, M24). 3:1 to 4:1 for vocals, bass and instruments (M7, M29, M30). 8:1 and above for peak catching and parallel crush (M5, M8).
- **Attack** (M1, M7). 0.1–2 ms to catch peaks. 5–15 ms to keep a hit's front while controlling its body. 20–30 ms to pass transients on a bus (M24).
- **Release.** 40–100 ms to follow drum hits. 100–250 ms for vocals and instruments. Auto release for mixes and uneven programme (M1, M3).
- **Detector** (A1, M1). RMS for musical levelling; Peak for peak control.
- **Key high-pass** (M12, M14). 60–150 Hz so bass and kick don't drive the gain on a bus or vocal.
- **Look-ahead** (M17). 1–5 ms in peak-control presets.
- **Mix** (M8; Katz, Izhaki). 20–50 % for parallel (upward) compression.
- **Ducking.** The external key ducks a music bed under a voice. Broadcast practice: the voice is the anchor that is measured (S5, S7).

### 2.2 `dyn.dynamics` (gate, expander, two compressor stages, limiter, key EQ, de-esser)

- **Gate on drums** (M12–M14, M22, M23). Attack ≤ 0.5 ms. Hold 10–50 ms. Release by drum: kick 60–120 ms, snare 80–150 ms, toms 200–500 ms so their ring survives. Range −15 to −40 dB for a natural kit, full range for effect.
- **Key EQ.** High-pass on the snare gate against the kick (M12). Low-pass or band-pass on the kick gate against snare and cymbals (M22).
- **Look-ahead on a gate** (M32, M33). A filtered key, or a threshold set high above the spill, opens the gate late and clips the hit's onset; a millisecond or a few of look-ahead opens it before the hit. Tonkori's Dynamics opens its gate in its attack time (range to 0 dB), and its look-ahead delay applies to the gate as well.
- **Expander for dialogue and noise** (M13). 1.5:1 to 2:1 below the voice, so room tone and breaths drop without chopping.
- **Two compressor stages in one** (M4–M6). Stage 1 at a low threshold and gentle ratio; stage 2 higher, with 6:1 to 10:1 for peaks.
- **Broadcast dialogue chain** (S1, S5, S7). Expander, gentle compression, then a limiter below the delivery ceiling: −2 dB for A/85, −1 dB for R 128.
- **De-esser band** (M9–M11, M25). 5–8 kHz for higher voices, 3–6 kHz for lower ones.

### 2.3 `dyn.bridge` (diode-bridge style: stepped ratio and recovery, separate limiter)

- **Ratios and recovery** (D3). Recovery steps are 400 ms, 800 ms, 1.5 s and Auto.
- **Drums and bass.** Faster recovery (400 ms) with 3:1 to 4:1 for density on drums and bass.
- **Bus and mix.** 1.5:1 to 2:1, 1.5 s or Auto recovery, 1–3 dB of reduction (M2, M24).
- **Two-stage auto recovery** (M21, D3). Lets peaks go quickly and sustained passages slowly, which suits vocals and mixes.
- **The separate limiter** (D3). Set a few dB above the compressor's working level as peak protection, or used alone.

### 2.4 `dyn.valve` (variable-mu: six time constants, curve, stereo, dual or mid-side)

- **Time constant** (D1). 1–2 for percussive sources and bass. 3–4 for vocals and buses. 5–6 programme-dependent for mixes and masters.
- **Mastering use** (M27, M3). Low gain reduction, about 1–2 dB, on mixes.
- **Mid-side mode** (D1 lateral/vertical; M28). Holds the centre while the sides keep their width.
- **Heavier vocal and bass settings** (D1 practice). 6–12 dB of reduction with a fast time constant; the published vintage examples run 8–14 dB on vocals and bass.

### 2.5 `dyn.opto` (electro-optical: peak reduction, gain, compress or limit, HF emphasis)

- **The cell's character** (D2). Slow attack and two-stage release make it a leveller, not a peak catcher.
- **Vocal, bass, strings and horns** (D2, M20). 3–6 dB of reduction is the usual levelling range; Limit mode for firmer control.
- **Late in a chain** (M4, M30). As the second, slower stage after a fast peak stage.
- **HF emphasis** (D2). The broadcast pre-emphasis option makes the cell react more to bright sources: sibilant singers, cymbals.

### 2.6 `dyn.transient` (attack and sustain, attack length, sustain length, mix)

- **Snap** (M15, M16, D4). Attack up shortens and sharpens hits. Boosting attack raises peaks, so leave headroom or follow with a limiter (M15).
- **Tightening** (M16, M15). Sustain down tightens a room or a loose kit and reduces spill. Sustain up brings out the ring and the room.
- **Attack down** (M15). Softens picking and plucking, and tidies flams between layered drums.
- **Parallel transient boost** (M15). The mix control below 100 % gives a gentler version.

### 2.7 `dyn.deesser` (frequency, threshold, range, split band or whole signal)

- **Band** (M10, M11, M25, M26). Higher voices 6–8 kHz; lower voices 4–6 kHz; harsh bright mics or cymbals 8–10 kHz.
- **Range** (M9). 3–6 dB keeps the lisp away. 8–12 dB for strong sibilance.
- **Split band** cuts only the band; **whole signal** turns the voice down for the ess, which is gentler on dialogue (M9).

### 2.8 `dyn.limiter` (true-peak, look-ahead, ceiling in dBTP, release)

| Delivery | Ceiling | Sources |
|---|---|---|
| EBU R 128 production | −1 dBTP | S1 |
| ATSC A/85 and OP-59 | −2 dBTP | S4, S5 |
| Japan TR-B32 | −1 dBTP | S4 |
| Streaming at a lossy codec's input | −1 dBTP | S6, S7 |
| A loud master for a music service | −2 dBTP | audio.com, secondary |
| Before lossy encoding with margin | −3 dBTP | SOS Q&A |
| Podcasts | −1 dBTP | Apple guidance, secondary |
| CD | about −0.3 dBTP | common practice, kept from the existing preset |

- **Look-ahead** (M17, M31). A few milliseconds lets the gain come down before the peak.
- **Release.** Short (about 50 ms) for loud masters (M31, secondary). Longer, 200–300 ms or more, for transparent safety limiting.
- **True-peak detection** (S2, M18). Always on where a delivery limit is in dBTP. Off only for the fastest bus safety preset, which says so in its description.

---

## 3. How the presets are checked

`scripts/presets/dynamics.py` writes the eight files and `tests/presets/dynamics-intents.json` from one table. Group 116
(`tests/PresetsDynamicsTests.inc`) loads each preset as the app does and measures its intent on reference loops made in
the test at 48 kHz (`tests/PresetsDynamicsLoops.inc`): drums, a voice with esses at 6.5 kHz (and versions at 8 and
4.5 kHz), a bass line, a mix with a quiet bridge, dialogue with pauses over room tone, single hits, and a close drum mic
with spill.

- **Gain reduction**: the output's level against the input's per 20 ms window, less the gain of the windows nothing
  reduced (make-up and trims), averaged over the loud part.
- **Attack and tail**: on single hits, the first 3 ms against the body (30–60 ms), and 120–300 ms against the first
  20 ms, each as output less input.
- **Gates and expanders**: how far the gap between the wanted sound (speech, hits) and what is between (room tone,
  spill) grows.
- **De-essers**: the sibilant band's cut on the esses, the vowels within 1 dB; or a band's cut over a whole loop with
  the lows untouched.
- **Limiters**: the loop pushed 6 dB too loud, the output's true peak (or sample peak) at the ceiling.
- **Ducking**: the mix, keyed by the dialogue, lower while the voice speaks.

Measuring the presets found three faults in the Dynamics plug-in, fixed with this set (tests in
`tests/DynamicsGateTests.inc`): its Peak detector read each sample's own level, so a gate on a held note never opened
and an expander under a bass line took it down by 88 dB (the gate and the expander now read a held peak); the gate
closed at its attack speed and opened at its release speed (it now opens in its attack time, from its range to 0 dB,
holds, then closes at its release speed); and with look-ahead the limiter let a drum mix 6 dB too loud through 1 dB
over its threshold (the gain is now the lowest the curve asks for over the look-ahead window).

---

## 4. Delays: `fx.delay`, `fx.echo`, `fx.flanger`

`scripts/presets/delays.py` writes the three files and `tests/presets/delay-intents.json` from one table: 35 presets for
`fx.delay`, 33 for `fx.echo`, 24 for `fx.flanger`. The presets already in the files keep their names, former names,
categories and descriptions; their basis now names the technique and its source.

### 4.1 Sources

| Ref | Source | What the presets take from it | Link |
|---|---|---|---|
| D1 | Wallach, Newman and Rosenzweig, "The Precedence Effect in Sound Localization", American Journal of Psychology, 1949 | A copy arriving within a few tens of milliseconds is heard as one sound, placed by the first arrival | — |
| D2 | Encyclopaedia entry "Precedence effect" (Haas, 1949) | The window for one sound reaches about 30–40 ms; the mono wideners stay inside it (12, 25 ms) | https://en.wikipedia.org/wiki/Precedence_effect |
| D3 | Sound On Sound, "Six Practical Uses For Delay" | Delay on a send, 100 % wet; a low-pass on the repeats when they sound too bright | https://www.soundonsound.com/techniques/six-practical-uses-delay |
| D4 | Sweetwater, "Supercharge Your Vocals with Delay Processing" (*secondary*) | Slapback: one short repeat, usually 60–140 ms | https://www.sweetwater.com/insync/supercharge-your-vocals-with-delay-processing/ |
| D5 | PreSonus, "Delay Time" (*secondary*) | Slap-back from about 30–100 ms; shorter times thicken rather than echo | https://support.presonus.com/hc/en-us/articles/210045563-Delay-Time |
| D6 | Sweetwater, "Musical Formulas for Delay Times" (*secondary*) | A beat lasts 60000 / BPM ms; note values divide it | https://www.sweetwater.com/insync/musical-formulas-for-delay-times/ |
| D7 | P. White, "Using Your Plug-in Delay Effects", Sound On Sound, 2003 | Ping-pong: two lines, one to each side; feedback raised until repeats build, a dub move | https://www.soundonsound.com/techniques/using-your-plugin-delay-effects |
| D8 | J. O. Smith III, *Physical Audio Signal Processing*, CCRMA | A feedback comb resonates at 1 / delay and its multiples; a Schroeder all-pass has unity gain at every frequency, and only very short ones (under about 10 ms) sound colourless on hits | https://ccrma.stanford.edu/~jos/pasp/Allpass_Two_Combs.html |
| D9 | Schroeder and Logan, "Colorless Artificial Reverberation", JAES 9(3), 1961 | All-pass diffusers; delays in a series near 100 ms / 3^i (the presets' 3.7 and 11 ms) | — (through D8) |
| D10 | P. White, "Vintage FX: Faking Tape Loop Echo", Sound On Sound, 1995 | Tape echo's warmth includes wow and flutter, a slight chorus on the repeats | https://www.soundonsound.com/techniques/vintage-fx-faking-tape-loop-echo |
| D11 | Apple, Logic Tape Delay (*secondary*) | Filters in the feedback loop act more on each repeat | https://help.apple.com/mainstage-effects/mac/3.2/en.lproj/lgcef18b8994.html |
| D12 | Premier Guitar, "Get More Out of Your Flanger" | A flanger's delay runs about 0.5–10 ms; filter-like at the short end, pitch-like (chorus) at the long end | https://www.premierguitar.com/articles/Get_More_Out_of_Your_Flanger |
| D13 | Sound On Sound, "Vintage Flanging" | Through zero: one copy polarity-inverted, the sound cancels where the two delays cross | https://www.soundonsound.com/sound-advice/vintage-flanging |
| D14 | MusicRadar, "The ultimate guide to modulation effects" | Flanger delay up to about 10 ms; chorus 20–50 ms | https://musicradar.com/news/ultimate-guide-modulation-effects |
| P1 | Speed of sound in air at 20 °C, 343 m/s | Align presets: 1 m is 2.92 ms | — |
| P2 | 25 fps video | One frame is 40 ms: 1920 samples at 48 kHz | — |

### 4.2 How each plug-in's presets use it

- **`fx.delay`** (delay, echo, comb, all-pass; ms, metres or samples; tempo sync). Alignment by distance (P1) and by
  whole frames (P2); a 1 ms nudge; mono wideners and a double inside the precedence window (D1, D2); slaps (D3–D5);
  tempo echoes from a sixteenth to a bar (D6, D7); unlinked stereo times; combs tuned to A2, A4, 220, 330 Hz and 1 kHz
  (D8); all-pass diffusers at 1.3, 3.7, 7.3 and 11 ms (D8, D9).
- **`fx.echo`** (feedback with low and high cut in the loop, digital or tape, ping-pong). Vocal echoes and throws,
  slaps (D3–D5), tempo echoes (D6), ping-pong (D7), tape (D10, D11), telephone and radio bands, instrument echoes.
- **`fx.flanger`** (rate or synced cycle, depth, delay, feedback, stereo phase, sine or triangle, through-zero).
  Jets and sweeps in the 0.5–10 ms range (D12, D14), positive and negative feedback, synced cycles, stereo and mono
  sweeps, through-zero (D13), and one longer, chorus-like setting (D14).

### 4.3 How they are checked

Group 116 (`tests/PresetsDelayTests.inc`) loads each preset as the app does, at 48 kHz with no host (120 BPM):

- **Times**: an impulse's first echo, on each side, to within 0.05 ms (0.1 ms for the echo, more for tape's wow); a
  pure delay moves a tone by exactly its samples.
- **Repeats**: the second echo against the first at 1 kHz, by what the description says: one or two (-20 to -11 dB),
  a few (-13 to -6), long (-6 to -0.5); a slap's later echoes 18 dB or more down; ping-pong's first echo on the left
  alone and its second on the right; repeats that lose top.
- **Combs and all-passes**: the resonance within 1–1.5 % of the named pitch; an all-pass within 0.1 dB of flat from
  30 Hz to 18 kHz.
- **Flangers**: a 3 kHz tone's level every 5 ms: it repeats at the sweep's period, within 4 %, and swings by what the
  description says (1 dB subtle, 3 quick, 5 a sweep or jet, 12 through zero).

Measuring found one fault, fixed with this set (test first, in the same group): the delay's all-pass read between
samples inside its loop, so at most times it was not flat (the All-Pass Diffuser preset, 7.3 ms at 48 kHz, was 8.3 dB
off at 18 kHz). It now reads whole samples.
