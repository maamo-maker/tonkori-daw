# EQ and channel-strip technique: research for Build 57's presets (lane C)

This is the research behind lane C's presets (docs/PRESETS.md): the EQs `eq.parametric`, `eq.graphic`, `eq.precision`, `eq.passive`, `eq.dynamic` and `eq.match`; the strips `strip.channel`, `strip.desk`, `strip.deskEq` and `strip.deskDyn`; and the stereo tools `spatial.ms`, `spatial.spot` and `master.imager`. It covers publicly documented technique by instrument, bus and genre, plus room and dialogue correction. The sources are listed at the end. A preset's `basis` names the technique and the section of this file it comes from (for example "§4 kick").

**Naming rule (the owner's).** No real person's name, brand, console or model number appears in a preset's name. Where a technique is known by a product's name (the passive-EQ "low-end trick", a late-1970s console channel), the preset is named for what it does, and the history goes in `basis`. The sources below name brands and people only so the reader can check them.

**How the numbers are used.** Published figures are ranges, such as "kick weight 60–80 Hz". A preset takes one value inside the range and states it in its description. Gains are deliberately smaller than the "up to 15 dB" an EQ offers, because every source below says to start with broad, small boosts and to cut before boosting. Group 117 then measures each preset against its own description (§11).

---

## 1. Conventions

- **Shelf frequency.** The EQs' shelves are second-order (the cookbook prototype, slope 1 at Q 0.707). At the stated frequency a shelf gives exactly half its gain, and it reaches about all of its gain two octaves beyond. A preset that says "+2 dB shelf from 10 kHz" means +1 dB at 10 kHz, rising to +2 dB.
- **Pass filters.** They are Butterworth (Q 0.707) at any slope, so they are 3 dB down at their stated frequency.
- **Bells.** A bell gives its full gain at its centre. Q 1.4 is about one octave wide; Q 0.7 is about two octaves.
- **Levels.** Gain staging is measured at the EBU alignment level, −18 dBFS RMS (§2).

## 2. Gain staging and reference level

- **The digital alignment level is −18 dBFS.** EBU R68 puts the analogue alignment level, 0 dBu, at −18 dBFS. That leaves 9 dB of headroom above the old analogue programme peak of +9 dBu, so programme peaks sit near −9 dBFS. [SOS: aligning meters; Wikipedia: Alignment level]
- **ITU-R BS.1726 recognises two reference levels:** −18 dBFS (EBU R68) and −20 dBFS (SMPTE RP 155). It asks programme peaks to stay at or below −9 dBFS on a quasi-peak meter. [ITU-R BS.1726]
- **What this means for the strips.** A channel strip that is "gain-staged" gives out what it takes in at that level. Group 117 feeds pink noise at −18 dBFS RMS and expects the same RMS out, within ±1 dB, unless the preset's description states a different level.
- **Compressors.** Gain reduction is set against the material's loud parts:
  - for subtlety, about 4 dB of reduction or less [SOS, compression];
  - for "tonal" vocal compression, 2–3 dB with slow attack and release;
  - for leveling a vocal, 4–6 dB at about 4:1 with a medium attack and release [Produce Like A Pro, vocal compression].

## 3. General EQ practice (all sources agree)

- **Cut before you boost.** Use narrow cuts for problems and broad, gentle boosts for tone. To find a problem, boost with a Q of about 1 and sweep. [SOS "What's the frequency"; Yamaha Hub; Sweetwater live-sound EQ]
- **Bracket a sound with high- and low-pass filters.** Slopes of 12–24 dB/oct usually work. Be firm on electric guitar and synth pads and careful on acoustic instruments. [SOS "What's the frequency"]
- **Mains hum** is at 50 Hz (Europe) or 60 Hz (North America), with harmonics at whole multiples. [SOS "What's the frequency"]
- **Mastering-scale moves are about 1 dB or less.** Engineers send a mix back if it needs more than 2–3 dB. A gentle high-pass at 30–40 Hz (6 dB/oct) is a common first move. [iZotope "How to EQ your master"; Waves "10 tips for EQ in mastering"; Sonarworks; B&H "4 tips for EQ in mastering"]
- **Gloss and resonances need opposite settings.** About 1 dB of broad high boost adds gloss to a mix; a vocal resonance may need several dB of narrow cut. [SOS "Using EQ"]

## 4. By instrument

Figures from SOS "What's the frequency?" unless marked. "+" means where a boost brings the quality out; "−" where a cut cures the problem.

| Source | Low | Low-mid | Presence and attack | Top |
|---|---|---|---|---|
| Kick | weight 60–80 Hz (+) | boxiness 400–600 Hz (−3 to −4 dB) [Dummies] | beater 2.5–5 kHz (+) [Dummies; Sonicbids] | — |
| Snare | body ≈ 240 Hz (+); 120–240 Hz [PLAP] | ring 400–800 Hz (−) [Sonicbids; Nail The Mix] | bite 2 kHz; crisp 4–8 kHz | snap 10 kHz [PLAP] |
| Rack tom | fullness ≈ 240 Hz | boxiness 400–800 Hz (−) [Reverb] | attack 5 kHz | — |
| Floor tom | fullness 80–120 Hz | boxiness 400–800 Hz (−) | attack 5 kHz | — |
| Hi-hat | "gong" 200 Hz (−) | — | — | shimmer 7.5–12 kHz |
| Overheads/cymbals | clunk 100–300 Hz (−) | — | ring 1–6 kHz | sizzle 8–12 kHz |
| Bass guitar | bottom 60–80 Hz (+) | mud 200–300 Hz (−3 to −4 dB) [Dummies] | pluck 700 Hz–1 kHz; pop 2.5 kHz | — |
| Electric guitar | (high-pass) | fullness 240 Hz | bite 2.5 kHz | — |
| Heavy rhythm guitar | high-pass 80–120 Hz [Nail The Mix] | mud 200–500 Hz (−); grind 800 Hz–1.5 kHz | pick 1.5–4 kHz (+) | low-pass 6–12 kHz [Mastering The Mix; Nail The Mix] |
| Acoustic guitar | weight 80–100 Hz | body 240 Hz | clarity 2–2.5 kHz | — |
| Classical guitar | high-pass 60 Hz, 6 dB/oct [K. Margaritis] | — | — | low-pass 18 kHz, 6 dB/oct |
| Piano | bottom 80–120 Hz | — | presence 2.5–5 kHz; shrill 5–7.5 kHz (−) | attack ≈ 10 kHz |
| Organ | bottom 80–120 Hz | — | presence 2.5 kHz | — |
| Brass | warmth 200–400 Hz | honk 1–3.5 kHz (−) | rasp 6–8 kHz | shrill 8–12 kHz (−) |
| Trumpet, sax | warmth 200–400 Hz | nasal 1–3 kHz (−) | — | — |
| Strings | fullness 200–300 Hz | — | — | scratch 7.5–10 kHz (−) |
| Vocal | fullness ≈ 120 Hz; boom 200–240 Hz (−) | — | presence 5 kHz | sibilance 7.5–10 kHz (−) |
| Congas | resonance 200–240 Hz | — | slap 5 kHz | — |
| 808 / sub bass | fundamental 40–100 Hz [EDMProd] | — | — | — |

Notes:

- **Proximity effect.** A close directional microphone lifts the bass, by up to 16 dB below about 100 Hz depending on the design. That is why vocal and close-mic presets start with a high-pass. Microphones offer a gentle (6 dB/oct) "proximity" filter at about 120–160 Hz beside a steeper rumble filter. [Wikipedia "Proximity effect"; Sweetwater; SOS Q&A on proximity filters]
- **Kick and bass share the same octave.** A common fix is to high-pass the kick at about 60 Hz and focus it an octave higher, at about 120 Hz, leaving the sub to the bass. [PLAP "Sub bass"]

## 5. Vocals, dialogue and spoken word

- **Where speech lives.** Speaking voice spans about 50 Hz–5 kHz, with most energy at 300 Hz–3 kHz. Vowels carry 350 Hz–2 kHz; consonants 2–4 kHz; sibilance 5–8 kHz. For intelligibility, 1–4 kHz matters most. [Live Design "Corporate Audio 101"; ANSI S3.5 Speech Intelligibility Index, as cited in JASA papers]
- **Telephone band.** 300–3400 Hz (ITU-T P-series, G.712); "wideband" is 50–7000 Hz (G.722). [ITU-T; NTIA ITS]
- **Chest-worn (lavalier) microphones.**
  - Placement on the chest loses the consonant range. Boosting 3–4 kHz by 5–10 dB is suggested for a flat microphone on the chest. [TV Technology, "Proper microphone placement"]
  - Purpose-built chest microphones carry a 5 dB "soft boost" at 4–6 kHz and a 100 Hz low cut. [DPA 4071/4671 specifications]
  - Chest placement adds a narrow boost near 730 Hz, which one maker countered with a dip filter. [ProSoundWeb on lavalier microphones]
- **Podcast and voice-over chain.**
  - High-pass at 80–100 Hz, 12 dB/oct.
  - Cut 200–400 Hz by 2–4 dB for mud; boost 3–5 kHz for clarity.
  - Compress at 3:1–4:1 with a 5–10 ms attack, then de-ess. [Ruah Creative House; RØDE; B&H podcast tips; zZounds voice-over]
- **De-essing.** Sibilance sits at about 6–8 kHz. A dynamic band there acts only on the "s". [MasteringBOX dynamic EQ; RØDE]
- **Matching dialogue.** Matching a lavalier to a boom, or ADR to production sound, is a standard re-recording task. A full (100%) spectral match often sounds unnatural, and 10–40% is usually enough. [iZotope RX "EQ Match"; iZotope "Dialogue Match"; Production Expert on ADR]

## 6. Buses and the mix

- **Mix bus.** EQ there is subtle: boosts of about 1 dB, high shelves for air (about 16 kHz) and slight low boosts (about 33 Hz). A typical move is a 1 dB cut near 350 Hz or a 0.5 dB shelf at 8 kHz. [Puremix on a stereo-bus EQ; B&H "4 tips for EQ in mastering"; MusicRadar "Mix bus EQ"]
- **Mastering.** A nasal or honky mix takes a gentle cut near 800 Hz–1 kHz; 2 dB is a lot at this stage. A gentle mid cut has the same effect as small low and high shelf boosts once level is matched (a "smile"). [Computer Music, "How to use EQ when mastering"; MusicRadar mastering EQ]
- **Low end in mono.** Below about 150–250 Hz the low end is kept mono, and non-bass instruments are high-passed at 80–100 Hz. EQ alone can't make a signal mono; the presets only do the high-pass part. [Waves "Mixing low end"; LWMR wiki; eMastered "How to EQ sub bass"]

## 7. Genre notes

- **Rock and pop.** Use the instrument table (§4) as it stands.
- **Metal.**
  - High-pass the rhythm guitars at 80–120 Hz and low-pass them at 6–12 kHz.
  - Cut mud at 200–500 Hz; the grind lives at 800 Hz–1.5 kHz.
  - Use narrow cuts rather than broad boosts, and high-pass almost everything but the kick and bass at 80–100 Hz. [Nail The Mix; Mastering The Mix; SOS "Mixing metal"]
- **Hip-hop and electronic.**
  - The 808 or sub owns 40–100 Hz; everything else is high-passed to make room.
  - Kick and sub are separated by octave.
  - Sub layers are low-passed near 130 Hz and kept mono. [EDMProd; PLAP "Sub bass"; MusicRadar "Ultimate guide to sub bass"]
- **Jazz.** Use restraint: gentle EQ and minimal compression; keep the natural sound of the room and instruments. [Produce Like A Pro, jazz quartet; Major Mixing; iZotope "9 tips for mixing jazz"]
- **Classical.** EQ is "generally minimal and subtle"; gentle 6 dB/oct filters at the extremes. [*Classical Recording* (Routledge), ch. 17; K. Margaritis on classical guitar]

## 8. Passive program EQ technique (for `eq.passive`)

- **The technique.** On a 1950s-style passive program EQ, boosting and attenuating the same low-frequency setting together does not cancel. The boost and the cut have different frequencies and shapes: the attenuation sits higher and is broader. The result is a low boost with a dip above it, which clears the low mids under a bigger bottom. [Sweetwater inSync; Puremix; MusicRadar; A-Designs; Production Expert, citing manufacturer plots]
- **Typical use.** Kick drum and bass at 30, 60 or 100 Hz, with boost and attenuation set to about the same amount. One worked example at 100 Hz shows a dip of about 6 dB near 600 Hz. [MusicRadar; Computer Music]
- **Our Passive EQ models this.** Its attenuation turns at three times the marked frequency and its boost at 1.5 times (`FxVintage.cpp`). The trick's dip is therefore built in, and group 117 measures it.

## 9. Console channel and dynamics (for the Desk and the Channel Strip)

- **What the Desk follows.** It follows published figures for late-1970s large-format console channels (already in `FxVintage.cpp`):
  - a soft-knee channel compressor with an attack of 30 ms or 3 ms for 20 dB;
  - a gate or expander with up to 40 dB of range;
  - a four-band EQ whose outer bands switch between shelf and bell;
  - an 18 dB/oct high-pass and a 12 dB/oct low-pass.
- **Vocal compression starting points.**
  - 4:1, medium attack and release, 4–6 dB of reduction [PLAP];
  - an attack of 1–3 ms with a release of 250–350 ms [SOS Q&A];
  - "tonal" compression: 2–3 dB at a slower attack [PLAP].
- **Drum gates.**
  - Fast attack for percussive sources, with a hold to stop chatter.
  - A range of about 10 dB for a natural result; a full close for tight toms.
  - Toms: attack 2 ms, hold 5 ms, release 300 ms as a start.
  - Kick and snare release faster than toms. [SOS "Gates and expanders"; SOS "Advanced gating techniques"; ProSoundWeb on toms; Reverb "How to mix drums"; PLAP noise-gate tips]
- **Bus.** Gentle EQ; the presets make no bus "glue" claims beyond level.

## 10. Room and system correction (for `eq.graphic`, `eq.precision`, `eq.parametric`)

- **The room governs the bass.** Below the Schroeder frequency (about 100–250 Hz in small rooms, 150–200 Hz typical) the room behaves as a set of resonances. [PS Audio; Sound & Vision; autoeq notes]
  - Modal peaks store energy, and EQ can reduce them with narrow cuts (room modes have a Q of about 5–15).
  - Nulls are position-dependent cancellations, and boosting into them wastes headroom and makes other seats worse.
  - So: cut peaks, don't fill dips. [ProSoundWeb on room correction; autoeq notes]
- **Target curves are not flat.** Listeners prefer an in-room response that falls gently, about 1 dB per octave from 20 Hz to 20 kHz. Older "house curves" fall about 6 dB from 100 Hz to 10 kHz. [Acoustics Today, Spring 2022; Toole, IOA 2003; AV Nirvana on the B&K curve; Archimago 2026]
- **Cinema X-curve** (SMPTE ST 202 / ISO 2969): flat to 2 kHz, then falling 3 dB per octave, about 7 dB down at 10 kHz. [NFSA glossary; SMPTE ST 202; US patents 5,043,970 and 5,222,059 describing the curve]
- **Ringing out a PA or monitors.** Bring the gain up until a tone rings, pull that band down on the graphic, and repeat. This typically gains 3–9 dB before feedback. Use broad filters to tune, narrow ones to fix. [Yamaha Hub; Sweetwater; Guitar Center; ProSoundWeb]
- **Loudness compensation.** At low listening levels the ear loses bass, and some treble, relative to the midrange (ISO 226). A "loudness" curve raises both ends for quiet playback. [Wikipedia "Equal-loudness contour"; Wikipedia "Loudness compensation"; SAE 2009-01-0958]

## 11. Stereo: mid-side, width and spot microphones (for `spatial.ms`, `master.imager`, `spatial.spot`)

- **Mid-side and width.** Mid is the sum, side the difference; decoding is L = M + S, R = M − S. Width is the side's level against the mid:
  - no side is mono;
  - equal mid and side is full width;
  - side above mid pushes sounds outside the speakers, unstably. [SOS "This is stereo!" part 4; SOS Q&A on mid-side]
- **What the side level changes.** Raising the side changes ensemble balance, depth and reverberance as well as width. Small moves are the safe ones. [SOS "The mid-sides myth"]
- **Mid-side recording.** A forward mid microphone (often cardioid) with a sideways figure-8 is mono-compatible by construction. That is why broadcast uses it, and its width can be set after the recording. [ProSoundWeb on mid-side recording; SOS glossary]
- **Image positions.** About 3 dB of level difference between channels places a sound roughly a quarter of the way toward the louder side, and 6 dB about halfway. [SOS "Double mid-sides array"]
- **Width by band.** Keep the low end mono (below about 120-250 Hz, §6) and leave the mid sum untouched, so mono playback is unchanged. Widen the top with care. The Imager works this way: each band's side is scaled by its width, and the mid is never changed.
- **Near-spaced pairs:**
  - ORTF: cardioids 17 cm apart at 110°;
  - NOS: 30 cm at 90°;
  - DIN: 20 cm at 90°;
  - spaced omnis (AB): from about 20 cm to 3 m. [MIT OCW 21M.380 notes; SOS Gerzon array; DPA via Bates]
- **Time-aligning spot microphones.** Sound travels about 1 ft (0.3 m) per millisecond, so a spot closer to the source than the main pair is early by its distance divided by the speed of sound. Delaying the spot so it lands with the main pair keeps one coherent picture. [SOS "Making multi-mic recordings work"; AES e-library, time-delay compensation of distributed microphones; recording.org discussion]
  - When to delay: consider it once a section is more than about 4 m from the main pair. Delaying a little longer than the straight path is a known refinement, to account for early reflections. [DPA Mic University, multimiking a classical orchestra]
  - Temperature: the speed of sound rises with it (about 331 m/s at 0 °C plus 0.6 m/s per °C), which the Spot Aligner takes as a setting. [McGill thesis on time-delay compensation]

## 12. What the presets take from this, and how group 117 checks it

**Each description's first sentence is its claims,** separated by semicolons (at most 140 characters with the advice that follows):

| Claim | What group 117 measures |
|---|---|
| "HP 90 Hz", "LP 10 kHz" | 3 dB down at that frequency |
| "notch 60 Hz" | at least 20 dB down there |
| "−2.5 dB at 300 Hz" | the curve at that frequency |
| "+2 dB above 10 kHz", "−3 dB below 150 Hz" | a shelf: half its gain there, all of it two octaves on (25 Hz to 16 kHz) |
| "−6 dB at 7.5 kHz when loud" (Dynamic EQ) | a −6 dBFS tone; the other claims at −60 dBFS |
| "level −2 dB" (strips) | pink noise from 20 Hz at −18 dBFS RMS, out against in; unity when not stated |
| "40% of the difference, 80 Hz to 12 kHz, at most 9 dB" (Match EQ) | a known tilt between the spectra: the amount, the range, nothing an octave outside |
| "mid 0 dB; side +3 dB" (MS Encoder) | a pure mid tone and a pure side tone |
| "mono below 120 Hz", "side −2 dB at 2 kHz" (Imager) | a side-only tone |
| "L 11.7 ms; R 12.9 ms; R −1.5 dB" (Spot Aligner) | an impulse for each delay, a 200 Hz tone for each level |

**Tolerances:** within 0.5 dB on a stepped sine sweep (the strips with their dynamics off for the curve), 1 dB for a strip's level, 0.1 ms for a delay. Items without a frequency (a ratio, "auto gain") are information.

**Where the numbers came from:** every claimed gain is the curve's own value at that frequency, rounded to 0.5 dB. A filter's setting was solved so that the whole curve is 3 dB down at the claimed frequency. The Desk's thresholds were tuned until its dynamics alone hold the level; a Desk preset whose EQ moves the level states it.

**What each plug-in gets:**
- **Parametric, Precision and Channel Strip EQ:** instrument and voice settings (§4, §5), genre and bus settings (§6, §7), and repairs: hum, rumble, telephone, chest microphone, room modes, cinema playback (§5, §10).
- **Graphic EQ:** broad octave shapes: tilts, loudness, radio, house curves, a wedge's starting point (§6, §10).
- **Passive EQ:** the low-end technique at its settings, air and soften moves (§8).
- **Dynamic EQ:** de-essing, plosives, proximity and resonances only when loud (§5, §9).
- **Match EQ:** partial matches for dialogue (10-60%), reference matching for mixes (25-50%), full matches (§5, §6).
- **Desk and its modules:** console channel settings by source (§9 with §4).
- **MS Encoder, Imager and Spot Aligner:** mid-side width, mono bass and the top's width, and spot delays by geometry (§11).

**Two behaviours noted for the main line:**
- **The EQs' 18 dB/oct pass filter is not Butterworth.** The section Q for order 3 is 0.577 where 1.0 is Butterworth, so it is 7.8 dB down at its frequency. No new preset uses that slope; "Mastering Polish" (the base's) does, and its description states what it measures.
- **The Passive EQ's attenuation is deeper than its boost** (17.5 dB to 13.5 dB at full). Equal settings net a small cut at the very bottom, where published units show a lift. The presets set Boost about 1.3 times Atten.

## Sources

- Sound On Sound, "What's The Frequency? A Guide To Effective EQ" (Paul White and Matt Houghton, 2008). https://www.soundonsound.com/techniques/whats-frequency
- Sound On Sound, "Using EQ". https://www.soundonsound.com/techniques/using-eq
- Sound On Sound, "Q. How should I align my meters…" (EBU −18 dBFS alignment). https://www.soundonsound.com/sound-advice/q-how-should-align-meters-when-working-both-hardware-and-software
- ITU-R BS.1726, reference levels −18 / −20 dBFS and the −9 dBFS permitted maximum. https://itu.int/dms_pubrec/itu-r/rec/bs/R-REC-BS.1726-0-200504-I!!PDF-E.pdf
- Wikipedia, "Alignment level" (EBU R68). https://en.wikipedia.org/wiki/Alignment_level
- Dummies, "Home recording EQ frequency guidelines". https://www.dummies.com/article/technology/software/music-recording-software/general-music-recording-software/home-recording-eq-frequency-guidelines-179779/
- Sonicbids, "The Ultimate EQ Cheat Sheet for Every Common Instrument". https://blog.sonicbids.com/the-ultimate-eq-cheat-sheet-for-every-common-instrument
- Produce Like A Pro, "EQ cheat sheet". https://producelikeapro.com/blog/eq-cheat-sheet/
- Produce Like A Pro, "Sub bass". https://producelikeapro.com/blog/sub-bass/
- Produce Like A Pro, "Vocal compression for beginners". https://producelikeapro.com/blog/vocal-compression-beginners/
- Reverb, "Home recording basics: how to mix drums in your DAW". https://reverb.com/news/home-recording-basics-how-to-mix-drums-in-your-daw
- Wikipedia, "Proximity effect (audio)". https://en.wikipedia.org/wiki/Proximity_effect_(audio)
- Sweetwater inSync, "Proximity effect". https://www.sweetwater.com/insync/proximity-effect/
- Sound On Sound, "Q. Will a mic's high-pass filter counter the proximity effect?" https://www.soundonsound.com/sound-advice/q-will-mics-high-pass-filter-counter-proximity-effect
- Live Design, "Corporate Audio 101" (speech ranges). https://www.livedesignonline.com/sound/corporate-audio-101
- Warren, Bashford and Lenz, on the Speech Intelligibility Index (ANSI S3.5). https://pmc.ncbi.nlm.nih.gov/articles/pmid/20822302
- ITU-T, "Transmission characteristics for telephone-band (300-3400 Hz) digital telephones". https://www.itu.int/itu-t/recommendations/rec.aspx?lang=en&rec=5077
- NTIA ITS, speech passbands (G.712 narrow-band, G.722 wide-band). https://its.ntia.gov/publications/download/scw97b.pdf
- TV Technology, "Proper microphone placement" (chest-worn microphones). https://www.tvtechnology.com/equipment/proper-microphone-placement
- ProSoundWeb, "Going incognito: headset and lavalier microphones" (730 Hz chest boost). https://www.prosoundweb.com/going-incognito-choices-applications-of-headset-lavalier-microphones/2/
- DPA 4660 series specification sheet (4–6 kHz soft boost for chest placement). https://www.fullcompass.com/common/files/62354-4660SeriesSpecSheet.pdf
- Ruah Creative House, "Podcast mixing". https://ruahcreativehouse.org/blog/podcast-audio-mixing/
- RØDE, "A guide to audio processing and FX for podcasting". https://rode.com/en/about/news-info/a-guide-to-audio-processing-and-fx-for-podcasting
- B&H Explora, "Tips for mixing and mastering your podcast". https://www.bhphotovideo.com/explora/node/121956
- zZounds, "How to mix voiceover audio". https://blog.zzounds.com/2018/08/29/how-to-mix-voiceover-audio/
- iZotope RX, "EQ Match" (amount 10–40%). https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/eq-match/index.html
- iZotope, "How to use Dialogue Match". https://www.izotope.com/en/learn/how-to-use-dialogue-match
- Production Expert, "How to get ADR to sit well in a mix". https://www.pro-tools-expert.com/production-expert-1/how-to-get-adr-to-sit-well-in-a-mix
- Music Guy Mixing, reference matching at 25% or less. https://www.musicguymixing.com/?p=1920
- iZotope, "How to EQ your master". https://www.izotope.com/en/learn/how-to-eq-your-master
- Waves, "10 tips for effective EQ in mastering". https://www.waves.com/10-tips-effective-eq-mastering
- Sonarworks blog, mastering EQ. https://www.sonarworks.com/blog/?p=6493
- B&H Explora, "4 tips for EQ in mastering". https://www.bhphotovideo.com/explora/node/47371
- Puremix, stereo-bus EQ. https://www.puremix.com/blog/mick-guzauski-stereo-bus-eq
- MusicRadar, "Mix bus EQ". https://www.musicradar.com/how-to/mix-bus-eq
- MusicRadar, "How to use EQ when mastering". https://www.musicradar.com/how-to/how-to-use-eq-when-mastering
- Computer Music (PressReader), "How to use EQ when mastering". https://www.pressreader.com/australia/computer-music/20180808/282235191468805
- Waves, "Mixing low end". https://www.waves.com/mixing-low-end
- LWMR wiki, "Low end management". https://tuttopassastudios.github.io/LWMR-wiki/Topics/Mixing/Low-End-Management
- eMastered, "How to EQ sub bass". https://emastered.com/blog/how-to-eq-sub-bass
- EDMProd, "Sub-bass" and "EQ kick drums". https://edmprod.com/sub-bass and https://www.edmprod.com/eq-kick-drums/
- MusicRadar, "The ultimate guide to sub bass". https://musicradar.com/news/ultimate-guide-to-sub-bass
- Nail The Mix, metal EQ cheat sheet and guides. https://nailthemix.com/eq-cheat-sheet and https://nailthemix.com/eq-frequency-chart
- Mastering The Mix, "How to mix distorted guitar". https://www.masteringthemix.com/blogs/learn/how-to-mix-distorted-guitar
- Sound On Sound, on subtractive EQ for heavy guitars. https://www.soundonsound.com/node/4918912
- Produce Like A Pro, "Mixing a jazz quartet". https://producelikeapro.com/blog/mixing-a-jazz-quartet-with-jake-holt/amp/
- iZotope, "9 tips for mixing jazz". https://www.izotope.com/en/learn/9-tips-for-mixing-jazz
- Major Mixing, "10 tips for mixing jazz music". https://majormixing.com/10-tips-for-mixing-jazz-music
- *Classical Recording* (Routledge), chapter 17, "Mixing". https://www.oreilly.com/library/view/classical-recording/9781000194845/xhtml/Ch17.xhtml
- K. Margaritis, "Shaping classical guitar recordings with EQ". https://pumpkin-krill-ww6j.squarespace.com/home/tag/classical+guitar+eq
- Sweetwater inSync, "Boost and attenuate on Pultec EQs". https://www.sweetwater.com/insync/boost-and-attenuate-on-pultec-eqs/
- Puremix, "The low end trick: boost and attenuate explained". https://www.puremix.com/blog/fab-dupont-pultec-low-end-trick
- MusicRadar, "How to use the low-end trick". https://www.musicradar.com/how-to/pultec-low-end-trick
- A-Designs, "How to do the trick for bigger, tighter low end". https://adesignsaudio.com/pultec-trick-for-kick-and-bass
- Production Expert, the low-end trick demonstrated. https://www.pro-tools-expert.com/production-expert-1/fab-dupont-demonstrates-the-pultec-low-end-trick-free-puremix-video
- Computer Music (PressReader), low-frequency shelving step by step (600 Hz dip). https://www.pressreader.com/australia/computer-music/20221102/285112822681424
- Sound On Sound, "Q. How should I set my compressor for recording vocals?" https://www.soundonsound.com/sound-advice/q-how-should-set-my-compressor-recording-vocals
- Sound On Sound, "Using gates and expanders". https://www.soundonsound.com/techniques/production-techniques-using-gates-expanders
- Sound On Sound, "Advanced gating techniques, part 1". https://www.soundonsound.com/techniques/advanced-gating-techniques-part-1
- ProSoundWeb, mixing toms (gate starting point). https://www.prosoundweb.com/?p=233955
- Produce Like A Pro, "Noise gate tips". https://producelikeapro.com/blog/noise-gate-tips-cleaner-mixes/amp/
- MasteringBOX, "Dynamic equalization techniques". https://masteringbox.com/learn/dynamic-eq-techniques
- Mastering The Mix, "Fixing a mix using a dynamic EQ". https://www.masteringthemix.com/blogs/learn/fixing-a-mix-using-a-dynamic-eq
- Waves, "How and when to use dynamic EQ". https://www.waves.com/how-and-when-to-use-dynamic-eq
- PS Audio Copper, "Dealing with small room acoustics". https://www.psaudio.com/copper/article/dealing-with-small-room-acoustics-part-one
- Sound & Vision, "Taming the room monster". https://www.soundandvision.com/content/taming-room-monster
- ProSoundWeb, "Assessing room correction products". https://www.prosoundweb.com/assessing-room-correction-products-dirac-and-acourate/
- autoeq documentation, room EQ notes. https://docs.rs/crate/autoeq/0.4.44/source/docs/asr-202604.bbcode
- Acoustics Today, Spring 2022 (in-room response falls about 1 dB/oct). https://acousticstoday.org/issues/2022AT/Spring2022/files/basic-html/page60.html
- F. E. Toole, "Art and science in the control room", Proc. IOA 25(8), 2003. https://www.ioa.org.uk/system/files/proceedings/fe_toole_art_and_science_in_the_control_room.pdf
- Archimago, "Room target curves: then, now and options" (2026). https://archimago.blogspot.com/2026/07/room-target-curves-then-now-and-options.html
- AV Nirvana, house-curve values. https://www.avnirvana.com/threads/harman-curve-and-rew.8131/latest
- NFSA glossary, "X-curve". https://www.nfsa.gov.au/preservation/preservation-glossary/x-curve
- SMPTE ST 202:2010. https://pub.smpte.org/pub/st202/st0202-2010.pdf
- US patent 5,222,059 (the X-curve described). https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/5222059
- Yamaha Hub, "How to fight feedback, part 2". https://hub.yamaha.com/how-to-fight-feedback-part-2
- Sweetwater inSync, "EQ stage monitors". https://www.sweetwater.com/insync/eq-stage-monitors/
- Guitar Center, "Ringing out a sound system". https://www.guitarcenter.com/faq/ringing-out-a-sound-system
- Wikipedia, "Equal-loudness contour" and "Loudness compensation". https://en.wikipedia.org/wiki/Equal-loudness_contour and https://en.wikipedia.org/wiki/Loudness_compensation
- SAE 2009-01-0958, "Loudness compensation in automobiles". https://saemobilus.sae.org/papers/loudness-compensation-automobiles-2009-01-0958
- Sound On Sound, "This is stereo! Part 4" (mid-side). https://www.soundonsound.com/techniques/stereo-part-4
- Sound On Sound, Q&A on mid-side width. https://www.soundonsound.com/node/4934094
- Sound On Sound, "The mid-sides myth". https://www.soundonsound.com/techniques/mid-sides-myth
- Sound On Sound, "Double mid-sides array" (level difference and image position). https://www.soundonsound.com/techniques/double-mid-sides-array
- ProSoundWeb, "Mid-side microphone recording basics". https://www.prosoundweb.com/in-the-studio-mid-side-microphone-recording-basics/
- MIT OpenCourseWare 21M.380, stereo recording techniques (ORTF, NOS, DIN, AB). https://ocw.mit.edu/courses/21m-380-music-and-technology-recording-techniques-and-audio-production-fall-2016/0fb15661f58b7bbcfd4ef633a7e337bd_MIT21M_380F16_ses09_note.pdf
- Sound On Sound, "The Gerzon array" (near-spaced arrays). https://www.soundonsound.com/techniques/gerzon-array
- Sound On Sound, "Making multi-mic recordings work" (time alignment). https://www.soundonsound.com/node/4921497
- AES e-library, "Time-delay compensation of distributed multiple microphones in recording". https://www.aes.org/e-lib/browse.cfm?elib=6522
- DPA Mic University, "Multimiking a classical orchestra". https://www.dpamicrophones.com/mic-university/multimiking-a-classical-orchestra
- McGill eScholarship, time-delay technique for blending main and spot microphones. https://escholarship.mcgill.ca/downloads/n296x008d
