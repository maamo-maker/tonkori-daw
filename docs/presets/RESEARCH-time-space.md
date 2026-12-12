# The rooms family's presets: what was read, what was taken, what was decided

Build 57 gives lane D's family its factory presets (docs/PRESETS.md): Reverb (`fx.reverb`), Space
(`fx.space`), Halo (`fx.halo`) and the Tonkori Immersive Binaural processor (`immersive.binaural`).
This file records the documented practice they are built from, with its sources, and the decisions
taken where the sources disagree or say nothing. Sections 9 to 14 (delay and echo, flanging, mid and
side, spot microphones, width by frequency) were read before the lanes were rebalanced; they stay
here as reference for the lanes that now write those plug-ins' presets (B and C).

Rules the presets keep:

- No person, brand, studio, broadcaster or model number in a preset's name. A source may name
  them; the app does not. Where a technique is usually called by a broadcaster's or a person's
  name (a microphone pair, for example), the preset names its geometry instead.
- Space's convolution presets use only impulse responses Tonkori ships or makes: its five
  built-in spaces, which the app renders from its own algorithmic reverb, and the rooms of its
  room simulator (section 15). No downloaded or third-party impulse response is used or shipped.
- Every number a preset's description states is measured by the self-test (group 118) and must
  be within 10 % of the description: "Decay X s" (the mid-frequency T30 of the wet sound),
  "pre-delay Y ms" (its onset), "Cut off Z ms" (where a gated response ends), "Swells for X s"
  (where a reversed one peaks), "Rings for X s" (Halo's strings), "Room decay X s" (the Binaural
  room alone). The test reads the numbers out of the descriptions themselves.
- Nothing reaches 0 dBFS on the reference loops (drums, bass, keys, vocal and a mix, four bars at
  120 BPM, each peaking at -1 dBFS). A preset that would gets its output trimmed, in 0.5 dB steps,
  to stay below -1 dBFS, and its description says "Output -N dB for headroom".

## 1. How decay and pre-delay are measured

| Quantity | Published practice | In Tonkori |
|---|---|---|
| Reverberation time (RT60) | Time for the level to fall 60 dB. ISO 3382 derives it from a smaller range: T30 fits a line to the backward-integrated (Schroeder) curve from -5 to -35 dB and doubles it; T20 uses -5 to -25 dB; EDT uses 0 to -10 dB | T30 from the Schroeder curve, T20 where the response is too short or too quiet for 35 dB |
| Which frequencies | Rooms are compared at mid frequencies, the 500 Hz and 1 kHz octaves; large halls, fully occupied, run 1.8 to 2.2 s there | The mean of the 500 Hz and 1 kHz octave T30s ("mid-frequency reverberation time") |
| Short decays | Very short decays (a car cabin) are hard to measure with ordinary filters: the filter's own ring needs a bandwidth-time product of at least 16 | The octave filters run forward and backward (zero phase); the probe measured a 0.1 s setting at 0.106 s this way |
| Pre-delay | The time between the dry sound and the first early reflection; it tells the ear how far away the walls are | The onset: the first sample of the wet response within 40 dB of its peak, measured from the dry impulse |

What the reverb engine does (measured on this branch's code with a probe that renders the
engine's impulse response at 48 kHz; group 118 repeats these measurements for every preset):

- The mid-frequency T30 follows the Decay control closely: set 0.3, 0.8, 1.2, 4 and 10 s,
  measured 0.315, 0.772, 1.177, 3.996 and 9.982 s. Five of the existing presets measured
  within 5 % of their Decay.
- The first arrival is the Pre-delay control plus the engine's own first reflection: 7.1 ms
  times Size (20 to 250 %) with early reflections on, or the shortest delay line, 29.3 ms times
  Size, with early reflections off (as a plate). At Size 100 % and Pre-delay 0 the onset is
  7.10 ms with early reflections, 29.08 ms without.

Own decision: a description's "pre-delay" is the onset the listener hears, not the knob. Each
preset's Pre-delay control is set to the described onset less the engine's own first arrival,
so a vocal preset described as "pre-delay 62 ms, a 1/32 note at 120 BPM" starts its reverb
62 ms after the voice. The knob will read less than the description; the description is what
is heard and what the test measures.

Sources:
- https://www.prosoundweb.com/?p=39450 (Schroeder curve; T30 from -5 to -35 dB; EDT from 0 to -10 dB)
- https://www.ecophon.com/uk/about-ecophon/acoustic-knowledge/room-acoustic-descriptors/reverberation-time/ (T20 and T30 start after the first 5 dB; ISO 3382-1 and -2)
- https://standards.iteh.ai/catalog/standards/cen/14ace60d-11fd-4898-af8d-b502527c9790/en-iso-3382-1-2009 (ISO 3382-1 scope)
- https://acousticstoday.org/issues/2009AT/Apr2009/files/basic-html/page23.html (large halls 1.8 to 2.2 s in the 500 to 1000 Hz octaves, occupied)
- https://www.aes.org/e-lib/browse.cfm?elib=13005 (car cabins: decays too short for ordinary filters; bandwidth-time product at least 16)
- https://www.soundonsound.com/techniques/advanced-reverberation-part-1 (no early reflection until the sound reaches the nearest surface)

## 2. Reverberation times of real spaces

These set the decay of every preset named after a kind of space.

| Space | Published RT60 (mid frequencies) | Source |
|---|---|---|
| Recording studio, vocal booth | Under 0.3 s ("very soft" rooms, radio and TV studios: 0.2 to 0.25 s) | commercial-acoustics; engineeringtoolbox |
| Furnished living room | About 0.5 s (1960s survey); 0.29 s average in a 1983 survey of British homes | IOA, Burgess |
| Critical listening room | Shorter than a domestic room; the broadcasters' formula gives about 0.4 s for a typical room | IOA, Walker; Salford |
| Classroom | No more than 0.6 s unoccupied, adaptable to 0.3 s (ANSI S12.60) | Academy of Audiology |
| Meeting room | 0.5 to 0.7 s | commercial-acoustics |
| Restaurant | 0.5 to 0.9 s | commercial-acoustics |
| Office, library, flat ("normal" rooms) | 0.9 to 1.1 s | engineeringtoolbox |
| Lecture hall | 0.7 to 1.0 s | commercial-acoustics |
| Live theatre | About 1.0 s | Canadian Audiologist |
| Cinema | 0.8 to 1.2 s | commercial-acoustics |
| Chamber music | 1.0 to 1.5 s | Canadian Audiologist |
| Opera | 1.3 to 1.6 s | Canadian Audiologist |
| Church for music, gymnasium | 1.5 to 1.8 s at 500 Hz (1.8 to 2.0 s at 125 Hz) | Montana State EELE 217 |
| Concert hall | 1.7 to 2.0 s; 2.0 to 2.3 s for Romantic repertoire; the best-rated halls 1.9 to 2.0 s occupied (3.05 s empty for one of them) | Canadian Audiologist; Acoustics Today; IOA, Clements |
| Small arena | 2.0 s | Montana State EELE 217 |
| Corridor | About 2 s | Soundstripe (citing a measurement maker) |
| Large arena | 2.75 s | Montana State EELE 217 |
| Parking basement | About 3 s | Soundstripe |
| Large church, factory ("very hard" rooms) | 2.5 to 4.5 s | engineeringtoolbox |
| Churches and cathedrals | 2 to 10 s; a cathedral can run past 6 s | Soundstripe; commercial-acoustics |
| Car cabin | Very short; hard to measure with ordinary filters | AES; SAE |

Rooms decay longer at low frequencies than at mid (the 125 Hz column of the Montana table;
the "bass ratio" of concert halls), and air absorbs the highs. The presets keep that shape
(Low decay above 1x, High decay below 1x) except for plates, whose physics differs (section 3).

Sources:
- https://commercial-acoustics.com/guides/target-reverb-times/ (room-type targets; studios under 0.3 s; cathedrals past 6 s)
- https://www.engineeringtoolbox.com/room-absorption-sound-d_69.html (very soft to very hard room classes and their times)
- https://www.ioa.org.uk/system/files/publications/M%20BURGESS%20THE%20EFFECTS%20OF%20CURRENT%20REVERBERATION%20TIMES%20IN%20BRITISH%20LIVING%20ROOMS.pdf (living rooms 0.5 s, 1983 average 0.29 s)
- https://www.ioa.org.uk/system/files/proceedings/r_walker_acoustic_standards_for_listening_rooms_and_control_rooms.pdf (critical listening rooms shorter than domestic)
- https://salford-repository.worktribe.com/OutputFile/1501576 (the broadcasters' Tm formula; about 425 ms for a typical room)
- https://www.audiology.org/wp-content/uploads/2021/05/ClassroomAcousticsPosStatem.pdf_539953c8796547.05480496.pdf (ANSI S12.60: 0.6 s unoccupied, adaptable to 0.3 s)
- https://canadianaudiologist.ca/?p=3882 (opera, chamber music, concert hall, Romantic, theatre, conference rooms)
- https://www.montana.edu/rmaher/eele217_fl19/lectures/lecture_12a.html (criterion times at 125, 500 and 2000 Hz)
- https://acousticstoday.org/issues/2009AT/Apr2009/files/basic-html/page23.html (best-rated halls 1.9 to 2.0 s)
- https://www.ioa.org.uk/system/files/proceedings/pa_clements_reflections_on_an_ideal_tradition_and_change_at_the_grosser_musikvereinssaal_vienna.pdf (3.05 s empty, 2.0 s occupied)
- https://www.soundstripe.com/blogs/what-is-reverb-in-music (corridor, parking basement, church ranges, from a measurement maker's figures)
- https://saemobilus.sae.org/content/972032 (vehicle decays too short to measure easily)
- https://www.ioa.org.uk/system/files/proceedings/hv_fuchs_considering_the_bass_ratio_in_acoustically_outstanding_concert_halls.pdf (bass ratio in outstanding halls)
- https://ccrma.stanford.edu/courses/150-2001/auditorium_acoustics.html (air absorbs high frequencies; preference rises with early decay up to 2 s)

## 3. Characters: plate, chamber, room, hall, ambience

| Character | Published | How the presets use it |
|---|---|---|
| Plate | Neutral: suggests no particular space; density builds faster than in a room or hall, so no obvious early reflections; instant onset; the mid range sets the decay, the highs die sooner (a real plate decays in under 1 s at 10 kHz at any setting); a mechanical plate reaches about 5 s at 500 Hz at most (one software model of one offers 0.5 to 5.5 s) | Early reflections off, diffusion 100 %, small Size (dense, quick onset), High decay below 1x, decays 0.8 to 3.5 s |
| Chamber | Purpose-built reflective rooms with a loudspeaker and microphones, first improvised from washrooms and basements in the 1940s; the golden age of built chambers was about 1956 to 1958; often small (10 to 15 ft) yet with tails of several seconds; larger rooms decay longer; engineers pre-delayed the feed with a tape machine | Early reflections a little below the tail, moderate Size, 1.2 to 2.4 s, darker highs; one preset carries a tape-length pre-delay |
| Room | Short decay with pronounced early reflections; small rooms put the first reflections within 1 to 2 ms | Early reflections at or above the tail, small Size, 0.2 to 0.9 s |
| Hall | Smooth, long decay, around 1.8 s or more; first reflection 20 to 40 ms in a concert hall; a hall is "intimate" when its first reflection comes within 20 ms | Size 120 to 220 %, 1.6 to 2.8 s, Low decay above 1x |
| Church, cathedral | 2 to 10 s; first reflections 50 ms and more | Largest Size, 3 to 8 s |
| Ambience, early reflections | Ambience algorithms run 100 ms to 1 s; raising the early reflections against the tail gives shimmer without a dominant tail | Tail turned down, short decay |
| Non-linear (gated) | Mainly on drums; builds then cuts off | Not possible: the engine has no gate. Not offered |

Sources:
- https://www.soundonsound.com/node/4932118 (plate: neutral, fast density, no obvious early reflections)
- https://www.musicradar.com/reviews/tech/valhalla-dsp-valhalla-plate-636216 (plates: instant onset, short high-frequency decay, mid range defines the decay)
- https://valhalladsp.com/?p=74060 (damping plate sets the decay; a real plate under 1 s at 10 kHz)
- https://r2.gear4music.com/media/94/941400/download_941400.pdf (a mechanical plate: about 5 s at 500 Hz at most)
- https://help.uaudio.com/hc/en-us/articles/4419497304340 (a plate model: 0.5 to 5.5 s)
- https://www.soundonsound.com/techniques/golden-age-reverb-chambers (1940s washrooms; 1956 to 1958)
- https://www.soundonsound.com/node/4933937 (bathrooms, basements and storage rooms; tape pre-delay at 15 ips)
- https://valhalladsp.com/?p=187255 (chamber sizes; larger rooms, longer decay)
- https://www.bmi.com/news/entry/what-is-an-echo-chamber (chambers often 10 to 15 ft with tails of several seconds)
- https://beatkitchen.io/guides/mix-primer/25-reverb/ (first reflection: tiny room 1 to 2 ms, concert hall 20 to 40 ms, cathedral 50 ms and more)
- https://ccrma.stanford.edu/CCRMA/Courses/152/auditorium_acoustics.html ("intimate" under 20 ms; early decay matters more than total)
- https://splice.com/blog/what-is-reverb/ (hall decays around 1.8 s or more)
- https://www.soundonsound.com/techniques/reverb-what-do-all-those-knobs-do (hall and church 2 to 10 s; ambience 100 ms to 1 s; non-linear reverbs on drums)
- https://www.soundonsound.com/advanced-reverberation-0 (raise the early reflections for shimmer without a dominant tail)

## 4. Pre-delay, and why it follows the tempo

| Practice | Published | In the presets |
|---|---|---|
| Arithmetic | A quarter note lasts 60000 / BPM ms (500 ms at 120 BPM); dotted is 1.5 times, triplet 2/3 | The descriptions give each tempo-timed value at 120 BPM |
| Pre-delay to tempo | A 1/64 to 1/16 note keeps transients clear before the tail; some use 1/64 or 1/128 on fast vocals; matching the tempo matters more the longer the pre-delay | Vocal and drum presets use 1/64 (31 ms) and 1/32 (62 ms) at 120 BPM |
| Decay to tempo | Set the tail to die by the next beat (tighter) or bar (lusher) | Tempo-timed presets decay in 1 beat (0.5 s), 2 beats (1 s) or 1 bar (2 s) at 120 BPM |
| Fusion | Reflections within about 1 to 5 ms (clicks) or up to 40 ms (speech, piano) fuse with the direct sound; past about 50 ms for speech, 100 ms for music, they are heard as echoes | Natural presets keep pre-delay under 40 ms; longer pre-delays are effect presets |
| Too long | An overly long pre-delay is heard as an unnatural echo and detaches the source; no pre-delay at all lets the earliest reflections colour the dry tone | Pre-delays stay under 1/16 note (125 ms at 120 BPM) |

| Note at 120 BPM | ms |
|---|---|
| 1/64 | 31.25 |
| 1/32 | 62.5 |
| 1/16 | 125 |
| 1/8 triplet | 166.7 |
| 1/8 | 250 |
| 1/4 triplet | 333.3 |
| Dotted 1/8 | 375 |
| 1/4 | 500 |
| Dotted 1/4 | 750 |
| 1/2 | 1000 |
| 1 bar (4/4) | 2000 |

Sources:
- https://violetrecording.com/tools/reverb-calculator/ (1/64 to 1/16 note pre-delay; decay by the next beat or bar; 60000 / BPM)
- https://calculator.academy/bpm-reverb-calculator/ (dotted 1.5x, triplet 2/3; 500 ms at 120 BPM)
- https://www.oreilly.com/library/view/mixing-audio-4th/9781000884005/xhtml/appendix-c.xhtml (delay time chart)
- https://reverb.com/news/how-to-use-reverb-and-delay-tastefully-on-vocals (fast vocals: decay ends before the next word; pre-delay 1/64 or 1/128 note)
- https://attackmagazine.com/technique/tutorials/how-to-use-reverb-in-a-mix/2 (tempo matters more for longer pre-delays)
- https://en.wikipedia.org/wiki/Precedence_effect (fusion up to 40 ms for speech and piano; echoes past 50 ms speech, 100 ms music)
- https://www.cmu.edu/dietrich/psychology/shinn/publications/pdfs/2001/2001jasa_litovsky.pdf (precedence studies: 1 to 5 ms clicks, 30 to 50 ms speech and music)
- https://www.sfu.ca/sonic-studio-webdav/cmns/Handbook5/handbook/Precedence_Effect.html (40 to 50 ms heard as an echo)
- https://help.apple.com/logicpro/mac/9.1.6/en/logicpro/effects/chapter_11_section_5.html (overly long pre-delay perceived as an unnatural echo)
- https://www.soundonsound.com/node/4910076?page=2 (with no pre-delay, the first reflections alter the dry tone)

## 5. Decay by style and by source

| Practice | Published |
|---|---|
| Tempo and density | The faster and denser the track, the shorter the decay; up-tempo songs suit rooms, gates or early reflections up to about 1.5 s |
| Recent pop | Shorter decays and subtler reverbs than a couple of decades ago |
| Ballad and anthem | A 2 s decay for an intimate ballad's vocal; 4 to 5 s for an arena anthem |
| Lead vocal | Plate or hall, 1.5 to 2.5 s, pre-delay 30 to 80 ms |
| Snare | Plate, 1 to 1.5 s; anything from a subtle 1 s to an obvious 3 s, depending on the balance |
| Drum kit | Room, 0.4 to 1 s; reverb on the kick muddies the low end |
| Acoustic guitar, piano | Room or hall, 1 to 2 s |
| Depth | More reverb puts a source further away; an up-front source wants no pre-delay, mostly early reflections and a 10 kHz high cut; a distant one wants a longer pre-delay so the dry part stays forward |

Sources:
- https://www.soundonsound.com/advanced-reverberation-0 (faster and denser, shorter decay; kick drums)
- https://www.sweetwater.com/insync/reverb-enough-enough/ (up-tempo: up to 1.5 s)
- https://www.izotope.com/en/learn/6-tips-for-using-reverb-in-different-genres-of-music (shorter decays in recent pop)
- https://www.eventideaudio.com/?p=173500 (2 s ballad, 4 to 5 s anthem)
- https://audio.com/blog/what-is-reverb (vocal, snare, kit, acoustic guitar and piano settings)
- https://www.soundonsound.com/node/4923147 (snare reverb 1 s to 3 s and more; more reverb means more distance)
- https://www.soundonsound.com/techniques/how-create-depth-field-your-mixes (up-front and distant settings)

## 6. Early against late

| Measure | Published | Use |
|---|---|---|
| C50 (speech) | Energy in the first 50 ms against the rest; 0 dB or more is adequate for speech | Dialogue presets keep the early part strong |
| C80 (music) | Energy in the first 80 ms against the rest; -2 to +2 dB suits symphonic music | Hall presets sit near the late side of 0 dB |
| Small rooms | 50 and 80 ms suit large spaces; 20 ms or less may suit small rooms | Room presets have their reflections within 20 ms |
| Reflections and size | Early reflections are how the ear judges a room's size and the listener's distance | Size scales the reflection pattern with the room |

Sources:
- https://www.roomeqwizard.com/help/help/html/graph_clarity.html (C50 for speech, C80 for music, D50)
- https://www.roomeqwizard.com/betahelp/help/html/graph_clarity.html (20 ms or less for small rooms)
- https://arxiv.org/pdf/2602.12299 (C80 -2 to +2 dB for symphonic music)
- https://fiveable.me/architectural-acoustics/unit-2/room-acoustic-parameters/study-guide/8vMXLLFgm6jqnASi (C50 of 0 dB adequate for speech)
- https://help.apple.com/logicpro/mac/10.4.5/en.lproj/lgcef296924f.html (early reflections convey room size and shape)

## 7. Rooms for dialogue (post-production)

ADR and dry narration are placed in the picture's room with a reverb that matches the
production sound, plus the room tone underneath; dialogue-matching tools work with the early
reflections, the tail, the room's absorption ("density") and filters on the reverb's output.

The dialogue presets therefore aim at the spaces a scene is set in, with their measured times
from section 2: car interior (very short, reflections within a few ms), small office, living
room, kitchen-sized hard room, classroom, meeting room, corridor, stairwell, parking garage,
gymnasium, church. They keep the early reflections strong (C50 at or above 0 dB except where
the space itself smears speech) and use no pre-delay beyond what the room's size gives.

Sources:
- https://www.premiumbeat.com/blog/audio-editing-tip-matching-adr-and-location-audio-in-post/ (room tone under matched ADR)
- https://www.pro-tools-expert.com/production-expert-1/how-to-get-adr-to-sit-well-in-a-mix (matching ADR to production sound is the re-recording mixer's task)
- https://www.izotope.com/en/learn/reverb-in-post-production-and-sound-design (reverb to tie ADR into the scene)
- https://www.izotope.com/en/learn/how-to-use-dialogue-match (early reflections, tail, density, output filters)

Own decisions: the stairwell's time (about 2.5 s, between the corridor and the parking
basement) and the kitchen-sized hard room's (about 0.8 s, the "normal room" class) are this
design's; no measured figure for either was found. The dialogue presets cut the reverb below
120 Hz: no source gives a figure for voices; the one found warns that low-frequency reverb on
a kick drum muddies the low end, and a voice's reverb below 120 Hz carries little of the voice.

## 8. Immersive

| Practice | Published | Use |
|---|---|---|
| Reverb on the height channels | A reverb should feed the bed and the height channels; a 7.1.2 bed has only two height channels, so mixers build 7.1.4 "object beds" for the top layer | The Space and Reverb presets stay stereo (the engines are stereo); the immersive presets are the Binaural processor's |
| Distance on headphones | The Dolby Atmos renderer's headphone mode sets each element's distance (off, near, mid, far); mid is the default; rhythm often near, pads far; the LFE is never rendered binaurally | Not possible in Tonkori yet: the Binaural processor has no distance or room control (see "Deferred") |
| Room and externalization | Room reflections in the binaural response help sounds seem outside the head; a room that contradicts what the listener expects reduces it | Same |
| Personal HRTFs | For room simulation with fixed directions, a personal HRTF adds little over a generic one | The shipped set is the default of every preset |
| HRTF files | SOFA (AES69, 2015, updated 2022) stores HRTFs and room responses | Personal sets imported as SOFA |
| Layouts | ITU-R BS.2051 defines the production layouts up to 22.2 | The Binaural processor's layouts: 2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4, 9.1.6, 22.2 |

Sources:
- https://www.gear4music.com/blog/?p=37955 (reverb feeding bed and height channels)
- https://www.soundonsound.com/techniques/mixing-atmos-andy-bradfield (a 7.1.2 bed has two height channels)
- https://vintageking.com/blog/best-practices-dolby-atmos-mixing/ (object beds in 7.1.4 or larger)
- https://pro-tools-expert.com/home-page/2020/2/25/dolby-atmos-tutorial-part5-using-upmixers-3d-reverbs-and-objects (objects for heights; downmix compatibility)
- https://www.avid.com/resource-center/creating-your-dolby-atmos-mix-with-headphones (render modes; mid by default; rhythm near, pads far)
- https://archive.steinberg.help/nuendo/v11/en/cubase_nuendo/topics/surround_sound/surround_sound_adm_authoring_binaural_render_mode_for_beds_r.html (LFE never rendered binaurally)
- https://link.springer.com/article/10.1038/srep37342 (room cues and externalization)
- https://mdpi.com/2076-3417/11/21/10198 (a room that contradicts expectations degrades externalization)
- https://pmc.ncbi.nlm.nih.gov/articles/PMC2730711 (personal HRTFs add little for fixed-direction room simulation)
- https://www.oeaw.ac.at/isf/forschung/hoeren/laufende-projekte/sofa-spatially-oriented-format-for-acoustics (SOFA, AES69)
- https://www.itu.int/rec/R-REC-BS.2051/en (layouts for programme production)

## 9. Delay and echo

| Practice | Published | Use |
|---|---|---|
| Slapback | One quick repeat, mixed loud, read as a thicker single event: 40 to 120 ms; the tape machines of the 1950s gave fixed times of about 70 to 150 ms from their two speeds | Slapback presets at 80, 110 and 140 ms, feedback 0 to 10 % |
| Tape geometry | At one speed the record-to-play head gap gave about 66 ms; double the speed halves it (the double-tracking region), half the speed gives 133 ms | Double-tracking presets at 33 and 66 ms |
| Haas widening | Short delays add width and depth; they are not mixed loud, or the sound hollows out | Haas presets: one side 12 to 30 ms, wet level low |
| Tempo echoes | 1/4, dotted 1/8, 1/8 triplet and 1/2 at the song's tempo; dotted values are 1.5x, triplets 2/3 | Tempo-synced presets; the test checks each lands on its note at 120 BPM |
| Tape and dub echo | High- and low-pass filters in the feedback loop make dub echoes; tape saturation keeps building repeats musical; flutter is the transport's speed wobble | Echo's Tape character, filters in the repeats, Drive and Wow and flutter |
| Multi-head starting points | Three heads at about 100, 145 and 190 ms, shortened proportionally for faster music | A three-step "head" family at those times |

Sources:
- https://www.sweetwater.com/insync/slapback-delay/ (40 to 120 ms, mixed loud)
- https://www.premierguitar.com/articles/21267-state-of-the-stomp-a-brief-history-of-time--based-effects (two fixed times, about 70 to 150 ms; through-zero flanging from two decks)
- https://guitarworld.com/features/the-history-of-guitar-delay (66 ms; double speed for double tracking; 133 ms)
- https://ccrma.stanford.edu/~jos/pasp05/Slap_Back.html (slap back: a single echo, tens of milliseconds)
- https://www.sonarworks.com/soundid-reference/blog/learn/delay-magic-all-you-have-to-know-about-depth-and-ambience/ (Haas delays not mixed loud)
- https://help.apple.com/logicpro/mac/9.1.6/en/logicpro/effects/chapter_2_section_5.html (filters in the feedback loop for dub; saturation of building repeats)
- https://help.apple.com/logicpro-effects/mac/10.1/en.lproj/lgcef18b8994.html (flutter as transport speed irregularity)
- https://www.soundonsound.com/techniques/vintage-fx-faking-tape-loop-echo (100, 145 and 190 ms)
- https://calculator.academy/bpm-reverb-calculator/ (note arithmetic)

## 10. Flanging

| Practice | Published | Use |
|---|---|---|
| Delay range | A flanger sweeps about 0.5 to 16 ms (up to 20 ms at full modulation); a chorus uses longer delays, 3.2 to 60 ms, typically 20 to 30 ms | Flanger presets sweep within 0.3 to 15 ms; chorus-like presets 7 to 15 ms with little feedback |
| Feedback polarity | Inverting the feedback gives a second family of comb timbres, one of them vowel-like | Pairs of presets with positive and negative feedback |
| Through-zero | Two tape decks, one running ahead of the other, cross zero delay: the deepest "jet" sweep | Through-zero presets |
| Rotary-like | Faster rates with less depth approach a rotating-speaker effect | One fast, shallow preset |
| Stereo | A stereo sweep sounds wide on two speakers but its delayed parts cancel when summed to mono | Stereo-phase presets say so in their description |
| Tempo | An LFO cycle can be set in notes (1 / note length) | Synced presets at 1 bar, 1/2 and 1/4 cycles |

Sources:
- https://www.soundonsound.com/node/4913515 (flanger 0.5 to 16 ms, up to 20; chorus 3.2 to 60 ms; faster, shallower for rotary-like)
- https://www.soundonsound.com/reviews/moog-mf-flange-mf-chorus (feedback polarity; mono cancellation of stereo sweeps)
- https://mixdownmag.com.au/features/gear-101-the-difference-between-chorus-flanger-and-phaser/ (chorus typically 20 to 30 ms)
- https://www.premierguitar.com/articles/21267-state-of-the-stomp-a-brief-history-of-time--based-effects (through-zero from two decks)
- https://calculator.academy/bpm-reverb-calculator/ (LFO rate = 1000 / note length in ms)

## 11. Sympathetic strings (Halo)

| Instrument practice | Published | Use |
|---|---|---|
| Counts | A sitar has 11 to 13 sympathetic strings, a sarod 15, a sarangi about 37 (field studies: "sometimes up to over 30"); a fiddle with four main strings may carry four or five under-strings; baroque violas carried an extra set of wire strings | String counts per preset follow these (Halo's maximum is 24) |
| Tuning | Tuned to the raga, with part of the set chromatic or diatonic; the strongest response is at the unison and octave, then the fifth, fourth and major third | Scale presets; a "fifth and octave" choice through Chosen notes |
| Piano | With the dampers raised, a piano's own strings ring in sympathy | A pedal-down preset over the chromatic scale |

Sources:
- https://en.wikipedia.org/wiki/Sympathetic_string (counts; unison and octave strongest; piano dampers)
- https://hal.archives-ouvertes.fr/hal-00810608 (sarangi taraf: tuned to the rag, partly chromatic and diatonic)
- https://difusion.ulb.ac.be/vufind/Record/ULB-DIPOT:oai:dipot.ulb.ac.be:2013/336895/TOC (taraf sometimes over 30; curved bridges)
- https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/10891925 (four or five under-strings on a Norwegian fiddle)
- https://worddisk.com/wiki/Sympathetic_strings (resonance at fifth, fourth and major third)

Own decision: Halo's presets are named for the effect and the tuning ("Pentatonic shimmer",
"Fifth and octave drone"), not for instruments' trade names; instrument names as generic words
(sitar, sarangi, piano) are allowed, as they are not brands.

## 12. Mid and Side (MS Encoder)

| Practice | Published | Use |
|---|---|---|
| Matrix | L = M + S, R = M - S; M = L + R, S = L - R | Encode and decode presets |
| Width | The Side level sets the decoded width and the amount of room ambience | Decode presets at -6, -3, 0, +3, +6 dB Side |
| Equivalent pair | With a cardioid Mid, the decoded pair behaves as coincident hypercardioids whose angle follows the Side level | Descriptions name the equivalent |
| Image positions | A 3 dB inter-channel difference puts an image about a quarter of the way toward the louder speaker; 6 dB about half way | Mid/Side balance presets in 3 dB steps |
| Mono | Mid alone is the mono sum; MS recordings are always mono-compatible, which is why broadcast uses them | A "mono check" listen preset |
| Level | Each pass through a sum-and-difference matrix doubles the level unless it is scaled; a single matrix often shows a 3 dB loss | No preset adds gain through the matrix; the no-clipping test checks it |

Sources:
- https://www.soundonsound.com/node/4916160 (the matrix)
- https://www.soundonsound.com/techniques/introduction-mid-sides-recording (side level sets width and ambience)
- https://www.soundonsound.com/node/4916562 (cardioid Mid gives virtual hypercardioids; 3 dB and 6 dB image positions)
- https://www.prosoundweb.com/?p=43560 (MS mono-compatible; widely used in broadcast)
- https://www.soundonsound.com/node/4934094 (level through two matrices; 3 dB loss in one)

## 13. Spot microphones against the main pair (Spot Aligner)

| Main pair | Published geometry |
|---|---|
| Near-coincident cardioids, 17 cm, 110° | Recording angle about 96° |
| Near-coincident cardioids, 30 cm, 90° | Recording angle about 81° |
| Near-coincident cardioids, 20 cm, 90° | — |
| Near-coincident cardioids, 21 cm, 100° | — |
| Near-coincident cardioids, 25 cm, 90° | — |
| Near-coincident cardioids, 20 cm, 135° | — |
| Coincident cardioids, 90° | A "fish-eye" recording angle; 120° gives the most even spread of reverberation |
| Coincident figure-8s, 90° | — |
| Spaced figure-8s, 20 cm, both facing forward | — |
| Spaced omnis | 20 cm to 3 m to taste; wide spacing risks a hole in the middle |

| Alignment practice | Published |
|---|---|
| When | Consider delaying support microphones more than 4 m from the main pair; section spots sit 1 to 1.5 m from the players |
| How much | The geometric delay (sound covers a little less than 1 ft per ms; the Spot Aligner uses 331.3 + 0.606 T m/s) or a little more: one maker's guidance is about 25 % longer than the first arrival at the main pair; practitioners add "a couple of ms" so the main pair stays first |
| Level | Spots are commonly blended low, about -20 to -15 dB against the main pair |

Use: Spot Aligner presets pair a main-pair geometry with a typical spot position (soloist,
section, piano, choir, organ, timpani) and its trim: 0 ms (exact), +2 ms (main pair first),
and the 25 % rule expressed as a trim. The pair geometries are named by their numbers, not by
the broadcasters or people they are usually named after.

Sources:
- https://ocw.mit.edu/courses/21m-380-music-and-technology-recording-techniques-and-audio-production-fall-2016/0fb15661f58b7bbcfd4ef633a7e337bd_MIT21M_380F16_ses09_note.pdf (pair geometries; spaced omnis 20 cm to 3 m)
- https://en.wikipedia.org/wiki/ORTF_stereo_technique (17 cm, 110°, recording angle 96°)
- https://en.wikipedia.org/wiki/NOS_stereo_technique (30 cm, 90°, recording angle 81°)
- https://www.soundonsound.com/techniques/gerzon-array (coincident cardioids at 90°: a fish-eye recording angle)
- https://www.soundonsound.com/node/4922370 (coincident cardioids at 120°: most even reverberant spread)
- https://is.muni.cz/el/phil/podzim2023/ZD_16/um/TXT.pdf?lang=en (a little less than 1 ms per foot)
- https://www.soundonsound.com/techniques/stereo-microphone-techniques-explained-part-2 (spaced figure-8s at 20 cm)
- https://dpamicrophones.com/mic-university/multimiking-a-classical-orchestra (more than 4 m; 1 to 1.5 m; about 25 % longer than the first arrival)
- https://recording.org/comment/113365 (1 ms per foot plus a couple of ms)
- https://recording.org/comment/80230 (spots -20 to -15 dB)
- https://escholarship.mcgill.ca/downloads/n296x008d (an experimental study of delayed spot microphones)

## 14. Width by frequency (Imager)

| Practice | Published | Use |
|---|---|---|
| Sub and bass | Keep the sub (20 to 60 Hz) centred; bass mostly centred below about 100 Hz, a touch of width toward 150 Hz if mono holds | Mono-below presets at 80, 100, 120 and 150 Hz |
| Mids and highs | Most usable width lives in the mids; highs take width happily | "Open top" presets widen the high band only |
| Vinyl | Wide low frequencies move the stylus vertically and can make it skip; some cutting guidance monos below 100 Hz and narrows 100 to 500 Hz. One mastering house disagrees: mono the bass only when the cutting engineer asks | A vinyl-safe preset, described as "only if your cutting engineer asks" |
| Clubs | Mono club systems and moving listeners favour mono bass | Covered by the mono-below presets |

Sources:
- https://www.masteringthemix.com/pages/how-to-get-the-right-stereo-width (width by band)
- https://www.musicradar.com/how-to/how-to-break-the-rules-and-work-with-stereo-bass (mono below about 100 Hz; widen above 100 to 150 Hz)
- https://www.soundonsound.com/sound-advice/q-should-master-my-material-vinyl (low-frequency width and skipping)
- https://music.tutsplus.com/mastering-for-vinyl--cms-29480t (mono to 100 Hz; near mono 100 to 500 Hz)
- https://www.masterdisk.com/post/mastering-for-vinyl (only when the cutting engineer asks)
- https://www.pluginboutique.com/product/2-Effects/50-Mastering-/1712-Monofilter-?a_aid=wtyy4o0okurwb (mono bass for vinyl and for spaces listeners move through)

## 15. The room simulator and the Tonkori room library (group 120)

Space's "Room Simulator" choice renders a room's true-stereo response (LL, LR, RL, RR) from its
size, its surfaces and where the sources and microphones stand (`src/fx/RoomSim.h`). The Tonkori
room library is 18 such rooms, each a Space preset and, from Space's Load IR menu, a set of IR
files. What it rests on:

| Part | What the sources say | What Tonkori does |
|---|---|---|
| Early reflections | The image method computes the response between two points in a rectangular room by replacing each wall with a mirrored source (Allen and Berkley, 1979); each image carries the product of its walls' reflection factors | Image sources up to the handover time, each with its surfaces' octave-band absorption (reflection factor the square root of 1 - alpha), 1/r, the air over its path and the microphone's pattern toward it |
| Late reverberation | Eyring's decay formula, from image sources and the mean free path, holds for dead rooms as well as live ones; Sabine's is its low-absorption case | Noise per octave band decaying at that band's Eyring time, the air's 4mV term included |
| The late part's level | A diffuse field receives 4 pi c / V of energy a second for a source heard at 1 at 1 m (image-source density times 1/r^2) | That level, matched to the images' own energy over the handover where the room's shape keeps it stronger or weaker (at most 6 dB; within 1 dB in 17 of the 18 library rooms) |
| The handover | Polack's mixing time is sqrt(V) ms (V in m3); others propose 2 sqrt(V) ms | Early part fades out as the late part fades in, energy for energy, ending at 2 sqrt(V) ms (30 to 150 ms) |
| The air | ISO 9613-1 gives the pure-tone attenuation from frequency, temperature, humidity and pressure; ISO 9613-2 tabulates it for six climates | The ISO 9613-1 formula; checked against the ISO 9613-2 table (48 values, within the table's rounding) |
| Two microphones' tails | In a diffuse field two omnis d apart are correlated by sin(kd)/kd (Cook and others, 1955); coincident first-order patterns by their patterns' own overlap | Each band's two tails mixed to that correlation |
| Surfaces | Random-incidence absorption coefficients per octave, 125 Hz to 4 or 8 kHz | 20 finishes from the open-source pyroomacoustics database (MIT licence), and "Open doorways or arches" at 1.0 (sound that leaves does not return; Sabine's unit is an open window); the top bands repeat the last published value |

A shoebox with only its finishes is too live for a hard church or a cathedral: a real one loses
sound into aisles, chapels and doorways, and it has pews, people and furniture. The simulator
therefore takes two covers: part of the floor (seats, audience, rugs) and part of the walls
(windows, panels, curtains, stands, openings), each at a percentage of its surface.

The library: each room's dimensions and finishes chosen for its kind, then one cover's share
solved so its Eyring decay sits in the published range for that kind (section 2). Measured
(T30, mid frequencies) on the rendered response, every room is within 4 % of its Eyring time
and every octave from 250 Hz to 4 kHz within 10 % of its own.

| Room | Published for its kind | Eyring, mid | Measured through Space |
|---|---|---|---|
| Vocal Booth | under 0.3 s | 0.18 s | 0.16 s |
| Mixing Room | about 0.4 s | 0.38 s | 0.39 s |
| Living Room | 0.29 to 0.5 s | 0.42 s | 0.44 s |
| School Classroom | at most 0.6 s | 0.55 s | 0.55 s |
| Meeting Room | 0.5 to 0.7 s | 0.60 s | 0.61 s |
| Open-Plan Office | 0.9 to 1.1 s | 1.00 s | 1.04 s |
| Lecture Hall | 0.7 to 1.0 s | 0.85 s | 0.88 s |
| Cinema Auditorium | 0.8 to 1.2 s | 0.91 s | 0.96 s |
| Drama Theatre | about 1.0 s | 1.00 s | 1.04 s |
| Chamber Music Hall | 1.0 to 1.5 s | 1.30 s | 1.33 s |
| Opera House | 1.3 to 1.6 s | 1.45 s | 1.46 s |
| Full Concert Hall | 1.7 to 2.0 s | 1.90 s | 1.89 s |
| Music Church | 1.5 to 1.8 s | 1.65 s | 1.66 s |
| School Gymnasium | 1.5 to 1.8 s | 1.65 s | 1.68 s |
| Small Arena | about 2.0 s | 2.00 s | 1.99 s |
| Large Arena | about 2.75 s | 2.75 s | 2.69 s |
| Stone Church | 2.5 to 4.5 s | 3.52 s | 3.53 s |
| Stone Cathedral | past 6 s | 7.44 s | 7.44 s |

Own decisions:

- **Arenas seat their floor.** With a standing crowd the Large Arena's 125 Hz decay ran 1.8 times
  its mid decay and its preset reached -0.07 dBFS on the bass loop; a seated floor (concert
  seating) brings the bass ratio to about 1.3. The Large Arena still peaked at -0.2 dBFS, so its
  preset cuts Space's return below 120 Hz (its description says so): Space levels every response
  to the same energy, and in a room this large the air leaves most of it in the bass.
- **The microphones.** Spaced omnis 50 cm apart; near-coincident cardioids 17 cm apart at 110
  degrees; crossed figure-eights at 90 degrees. Named by their geometry, not by the broadcasters
  that standardised them.
- **Where things stand.** The microphones face the sources down the room's length, a little off the
  centre lines (0.42 of the spare length behind, heights 1.35 and 1.6 m or less) so the room's
  symmetries don't stack reflections.

Sources:

- https://doi.org/10.1121/1.382599 (Allen and Berkley, 1979: the image method for a rectangular room)
- https://jontalle.web.engr.illinois.edu/Public/%5C/Allen-pdf/AllenBerkley79.pdf (the paper)
- https://doi.org/10.1121/1.1915175 (Eyring, 1930: reverberation time in dead rooms)
- https://physics.byu.edu/docs/publication/2040 (Eyring's formula from image sources; Sabine's as its special case)
- https://core.ac.uk/download/13729908.pdf (transition time: Polack's sqrt(V) ms, others' 2 sqrt(V) ms)
- https://orbi.uliege.be/bitstream/2268/32829/1/CFA10_mixing.pdf (mixing time: sqrt(V) and 2 sqrt(V) ms)
- https://www.iso.org/standard/17426.html (ISO 9613-1: absorption of sound by the atmosphere)
- https://arxiv.org/pdf/2106.15888 (diffuse-field coherence of two omnis: sinc of kd, after Cook and others, 1955)
- https://ar5iv.arxiv.org/html/1608.07713 (diffuse-field coherence for directional sensors)
- https://pyroomacoustics.readthedocs.io/en/stable/pyroomacoustics.materials.database.html (absorption coefficients by octave)
- https://www.montana.edu/rmaher/eele217_fl19/lectures/lecture_12a.html (representative absorption coefficients; audience absorption)

## Decisions taken while building

- **Binaural room and LFE (built).** The Binaural processor had no continuous control, so its
  presets could only have chosen a layout. Following section 8, it gains Room (the ears' own
  signals through Tonkori's algorithmic reverb, -60 dB = off), Room decay and LFE in the ears
  (-60 dB = left out, as the delivery renderers do), and its window shows Output. At Room off and
  LFE 0 dB the render is unchanged, sample for sample (checked). Near, Mid and Far presets differ
  in the room's level (-20 to -24, -11 to -14, -6 to -8 dB).
- **Binaural level.** A full-level stereo mix rendered binaurally peaks about 10 to 11.5 dB over
  the input: both speakers of a pair reach each ear, and the shipped HRTF adds gain in the bass.
  Each Binaural preset therefore sets Output 12 to 13 dB down.
- **Halo's measured ring.** Halo's strings ring for about 0.7 to 0.9 of the Sustain control
  (above 20 Hz, broadband T30); the descriptions state what is measured. Found on the way: for its
  higher strings, Halo's loss compensation reaches the 0.99999 ceiling, which leaves each string's
  mode at 0 Hz almost undamped (about 500 s, near -90 dB). It is not heard; a DC blocker in the
  string loop would remove it. Reported, not changed here (Halo's processing is not this lane's).
- **Gated and reversed spaces.** The Reverb has no gate, but Space's Length control truncates its
  response: the gated presets are truncated built-in spaces, measured by where they end.
- **The freeze preset** has no modulation: the modulated delay lines' interpolation dulls the
  highs on each pass, and the frozen tail sank 1.2 dB in 3 s with it.

## Deferred

- Gated (non-linear) reverb in the Reverb. The engine has no gate (section 3); Space's truncated
  responses stand in.
- Tempo-following pre-delay. The Reverb's Pre-delay is in milliseconds; a tempo-timed preset
  is exact at 120 BPM and says so.
- Multichannel reverb. Reverb and Space are stereo; height reverb needs a multichannel engine.
