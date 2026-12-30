# Nomos and Yenisei: where each language comes from

Nomos is a note tool: it goes before an instrument and plays it. A playhead crosses a wave, and where the wave is high the note is high. Over that, a **tongue**, the language of a musician, can speak the line. Yenisei is a throat singer that sings overtones, and Yenisei Mouth is the same mouth for any sound.

A Greek *nomos* was both a law and a melody. The Yenisei is the river that rises in Tuva.

## How a line is made

Everything is a function of the bar (`src/fx/NomosDsp.h`). The same bar plays the same notes however playback got there, so a loop repeats and an export is what was heard. Times, waves and weights are 64-bit throughout.

1. **The wave.** 120 tables in ten families, each a formula in two directions (`src/fx/NomosWaves.h`), or a WAV of 2,048-sample cycles of your own.
2. **Four sequencers**, each with its own length (2 to 16 steps) and rate: Gate (which steps sound), Tie (which run on), Frame (where in the table), Mod (how hard, how likely or how long).
3. **The scale**: 68, on any root; or the keys held are the only notes there are.
4. **The tongue.** For each beat of a phrase it draws a rhythm from those its musician used. For each note it weighs every pitch within an octave by three things: how often this musician goes that way from here, how often on that degree of the chord, on or off the beat, and how near it is to where the wave points. Now and then it plays a device: an enclosure, 1-2-3-5, a sequence, a side-slip.
5. **The process.** What a composer does with a whole line: a phase, an added note, a row, a canon.

## What was measured, and what was written by hand

**Measured.** 43 improvisers come from the Weimar Jazz Database: solos transcribed note by note, with their chords, by the Jazzomat Research Project at the Hochschule für Musik Franz Liszt Weimar. `scripts/nomos/measure.py` counts how often things happen in them. No solo, phrase, melody or title is in Nomos. From its lines alone, 41 of the 43 are told from all the others by the self-test (group 244).

**Written by hand.** Players who are not in the database, traditions and composers: their tables are set from what is generally written about each style, summed up in the table below. The sources were not looked up one by one, and nothing was measured. Each is a study of a style, to be corrected by anyone who knows it better: `scripts/nomos/tongues.py` is made to be edited.

**Rows, patterns and figures are made new.** A twelve-tone tongue makes rows of the kind its composer made (a half that mirrors the other; triads inside; one three-note atom four times). It holds none of theirs. The same goes for the phase pattern, the additive figure and the interlocking halves.

## Names

A tongue is named for a place in its story, as the preamps are named for a designer's first name or a place. The person's name is here and in the browser's search, and never in the window or a preset (`docs/PRESETS.md`, Names).

<!-- tongues -->
| Tongue | Studied from | What it does | From |
| --- | --- | --- | --- |
| **New Orleans to Swing** | | | |
| New Orleans | Louis Armstrong | Triads and rips up to a long high note, the beat leaned on: the first soloist's grammar. | measured: 8 solos, 1,157 notes (Weimar Jazz Database) |
| Antibes | Sidney Bechet | Wide arpeggios, phrases that hardly breathe, notes scooped from below. | measured: 5 solos, 1,078 notes (Weimar Jazz Database) |
| Saint Joseph | Coleman Hawkins | Every chord spelled out, up and down, with the chromatic notes between. | measured: 6 solos, 2,609 notes (Weimar Jazz Database) |
| Woodville | Lester Young | Floating sixths and ninths over the barline: long horizontal lines, few notes. | measured: 7 solos, 1,787 notes (Weimar Jazz Database) |
| 57th Street | Benny Goodman | Clean arpeggios and scales in long even eighths. | measured: 7 solos, 1,144 notes (Weimar Jazz Database) |
| Liberchies | Django Reinhardt | Fast minor-sixth arpeggios with a chromatic lead-in, tremolo and a laugh at the end. | by hand: sixth and diminished arpeggios, chromatic runs, enclosures |
| **Bebop to Hard Bop** | | | |
| Kansas City | Charlie Parker | Chord tones on the beat, reached from both sides; 3-5-7-9 arpeggios that fall by scale. | measured: 17 solos, 5,672 notes (Weimar Jazz Database) |
| Cheraw | Dizzy Gillespie | Long waits, then a double-time rush through flat fives and half steps. | measured: 6 solos, 1,808 notes (Weimar Jazz Database) |
| Key West | Fats Navarro | Bebop at its most even: long singing lines, no wasted notes. | measured: 6 solos, 1,968 notes (Weimar Jazz Database) |
| Saginaw | Sonny Stitt | Double time as a home speed: scales, thirds and turns that never stumble. | measured: 6 solos, 1,759 notes (Weimar Jazz Database) |
| Copenhagen | Dexter Gordon | Behind the beat, broad and diatonic, with a story's pacing. | measured: 6 solos, 4,147 notes (Weimar Jazz Database) |
| Detroit | Milt Jackson | Blues turns inside bebop lines, ringing on. | measured: 6 solos, 2,302 notes (Weimar Jazz Database) |
| Indianapolis | J.J. Johnson | Short clear motifs, repeated and moved: every note placed. | measured: 8 solos, 3,324 notes (Weimar Jazz Database) |
| Amsterdam | Chet Baker | Stepwise and vocal, thirds filled in, nothing forced. | measured: 8 solos, 1,427 notes (Weimar Jazz Database) |
| San Francisco | Paul Desmond | Dry, diatonic counterpoint: a line answers itself a third higher. | measured: 8 solos, 2,169 notes (Weimar Jazz Database) |
| Chicago | Lee Konitz | Very long even lines that hide the barline; accents where none are due. | measured: 8 solos, 3,519 notes (Weimar Jazz Database) |
| Ipanema | Stan Getz | Melody first: smooth steps, late resolutions, a breath in the tone. | measured: 6 solos, 3,705 notes (Weimar Jazz Database) |
| Queens Village | Gerry Mulligan | Easy counter-lines in the low register, one idea at a time. | measured: 6 solos, 2,621 notes (Weimar Jazz Database) |
| Wilmington | Clifford Brown | Bright turns and long eighths, each phrase finished. | measured: 9 solos, 4,232 notes (Weimar Jazz Database) |
| Williamsburg Bridge | Sonny Rollins | A small motif worked over, teased, broken and brought back. | measured: 13 solos, 5,397 notes (Weimar Jazz Database) |
| Tampa | Cannonball Adderley | Joyful, blues-soaked double time over a hard swing. | measured: 5 solos, 2,640 notes (Weimar Jazz Database) |
| Philadelphia | Lee Morgan | Brash half-valve blues, sudden double time, stabs of one note. | measured: 4 solos, 2,243 notes (Weimar Jazz Database) |
| Indiana Avenue | Wes Montgomery | Single notes, then octaves, then chords: a solo that climbs in three storeys. | by hand: octave doubling, block chords, blues inflection, arpeggio superimposition |
| **Modal and Free** | | | |
| Alton | Miles Davis | Few notes and long silences; half steps and one well-chosen colour. | measured: 19 solos, 6,732 notes (Weimar Jazz Database) |
| Hamlet | John Coltrane | Sheets of sixteenths; 1-2-3-5 cells through keys a major third apart; fourths and pentatonics. | measured: 20 solos, 19,419 notes (Weimar Jazz Database) |
| Los Angeles | Eric Dolphy | Leaps wider than an octave, bebop at speech's speed. | measured: 6 solos, 3,328 notes (Weimar Jazz Database) |
| Fort Worth | Ornette Coleman | Folk-plain cells, each free to start its own key; no chord to answer to. | measured: 5 solos, 2,856 notes (Weimar Jazz Database) |
| Paris | Steve Lacy | Bare intervals turned over and over, dry and exact. | measured: 6 solos, 2,330 notes (Weimar Jazz Database) |
| Newark | Wayne Shorter | Oblique fragments, sharp elevens and silences: a sentence with words missing. | measured: 10 solos, 3,814 notes (Weimar Jazz Database) |
| Lima | Joe Henderson | Trills, flurries and twisting sequences inside the changes. | measured: 8 solos, 4,928 notes (Weimar Jazz Database) |
| Sherman Oaks | Freddie Hubbard | Lip-trill shakes, wide arpeggios and side-slips at full power. | measured: 6 solos, 2,222 notes (Weimar Jazz Database) |
| Laurinburg | Woody Shaw | Pentatonics in fourths and fifths that step out of the key and back. | measured: 8 solos, 3,192 notes (Weimar Jazz Database) |
| Stroudsburg | David Liebman | Chromatic lines laid over a pedal, tension by design. | measured: 11 solos, 7,518 notes (Weimar Jazz Database) |
| Corona | Cecil Taylor | Energy in units: clusters, whirling cells and stops, the keyboard as eighty-eight drums. | by hand: unit structures, cells and their transpositions, clusters |
| **Piano** | | | |
| South Side | Herbie Hancock | Crisp, chromatic lines with rhythmic games across the bar. | measured: 5 solos, 2,769 notes (Weimar Jazz Database) |
| Toledo | Art Tatum | Cascades: arpeggios and pentatonic runs that fall the whole keyboard between two melody notes. | by hand: falling pentatonic and arpeggio runs, passing harmony |
| Harlem | Bud Powell | Horn lines on a piano: hard-swung bebop with sudden stops. | by hand: enclosures, arpeggios from the third, off-beat accents |
| Rocky Mount | Thelonious Monk | Bare seconds, whole-tone falls and an elbow of silence: the wrong note, exactly right. | by hand: minor seconds, whole-tone runs, displaced motifs, silence |
| Plainfield | Bill Evans | Rootless light: lines that start after the beat and cross the bar, triplets against eighths. | by hand: rootless voicings, motivic sequence, metric displacement in threes |
| West Philly | McCoy Tyner | Pentatonics in hammered fours over an open fifth, slipping a half step out and home. | by hand: pentatonic groups of four, quartal voicings, side-slipping |
| Allentown | Keith Jarrett | A sung line: long diatonic breaths, gospel turns, grace notes into every arrival. | by hand: long-breathed diatonic lines, ornaments, gospel cadences |
| West Hartford | Brad Mehldau | Two hands thinking apart: a tenor melody crossed by odd groups of five and seven, Brahms behind the blues. | by hand: polyphony between the hands, motivic sequence in odd groupings across the bar |
| Albany | Vijay Iyer | Cells counted in Fibonacci: 3, 5, 8, 13, the same shape re-timed until it locks. | by hand: Fibonacci rhythm and additive cycles |
| Gyumri | Tigran Hamasyan | Armenian modes hammered in 3+3+2+3+2, ornaments like a voice. | by hand: Armenian folk modes, asymmetrical cycles, vocal ornament |
| **Now** | | | |
| Lee's Summit | Pat Metheny | Long legato eighths with chromatic notes tucked in, then a wide-open folk melody. | measured: 4 solos, 2,374 notes (Weimar Jazz Database) |
| Cheltenham | Michael Brecker | Patterns in four keys at once: pentatonic side-slips, diminished ladders, alternate-fingered repeats. | measured: 10 solos, 7,600 notes (Weimar Jazz Database) |
| Cleveland | Joe Lovano | Loose, breathy, sideways motion through every register. | measured: 8 solos, 6,103 notes (Weimar Jazz Database) |
| Brooklyn | Steve Coleman | Symmetrical cells round an axis, rhythms in odd groups. | measured: 10 solos, 5,549 notes (Weimar Jazz Database) |
| Breaux Bridge | Branford Marsalis | Motifs burned through many keys, blues underneath. | measured: 6 solos, 4,691 notes (Weimar Jazz Database) |
| Kenner | Wynton Marsalis | Enormous phrases: a line that keeps finding one more clause. | measured: 7 solos, 3,070 notes (Weimar Jazz Database) |
| Motor City | Kenny Garrett | Short pentatonic cries, bent, repeated and pushed out of the key. | measured: 2 solos, 763 notes (Weimar Jazz Database) |
| Berkeley | Joshua Redman | Conversational: from the lowest honk to the highest note in one question. | measured: 5 solos, 2,422 notes (Weimar Jazz Database) |
| Columbia | Chris Potter | Dense sixteenths with wide hinges, every group of notes reharmonised. | measured: 7 solos, 7,154 notes (Weimar Jazz Database) |
| South Philly | Pat Martino | Unbroken sixteenths: minor lines over everything. | measured: 1 solos, 849 notes (Weimar Jazz Database) |
| Toronto | Kenny Wheeler | Melancholy leaps to a far high note, then a slow fall. | measured: 3 solos, 843 notes (Weimar Jazz Database) |
| Bradford | Allan Holdsworth | Liquid legato: wide stretches inside one scale, no accent anywhere, chord after chord dissolving. | by hand: legato scale fragments of three and four notes a string, odd groupings |
| Doncaster | John McLaughlin | Picked sixteenths in additive groups: blues, bop and tala in one hand. | by hand: alternate-picked runs, Indian additive rhythm |
| Berlin | Kurt Rosenwinkel | Singing legato with wide arpeggios, triads from the chord's far side. | by hand: upper-structure triads, long legato lines |
| Oakland | Ambrose Akinmusire | Half-spoken: smears, sudden leaps and hushed held notes. | by hand: microtonal inflection, wide leaps, space |
| Houston | Robert Glasper | A loop that nods: minor-ninth fragments behind a late beat. | by hand: repeated cells, extended minor harmony, laid-back sixteenths |
| **The World** | | | |
| Varanasi | Ravi Shankar | Alap to jhala: the raga unfolded step by step, bent notes, then sixteenths over a ringing drone, and a tihai home. | by hand: aroha and avaroha, vadi and samvadi, meend, gamak, tihai |
| Maihar | Ali Akbar Khan | Grave and slow-blooming: one note visited from every side before the next is allowed. | by hand: alap, meend on the sarod, note-by-note unfolding |
| Dumraon | Bismillah Khan | Dawn at the temple gate: long blown notes, shaken, sliding into the next. | by hand: shehnai ornament, long tones, morning raga |
| Chennai | L. Subramaniam | Carnatic arithmetic: oscillated notes, then five, seven and nine inside the beat and a korvai to land. | by hand: gamaka, kalpanaswara, nadai (3, 4, 5, 7, 9) and korvai |
| Faisalabad | Nusrat Fateh Ali Khan | Sargam at full flight: scale cells thrown up and caught, faster each time. | by hand: sargam cells in sequence, taan, accelerating density |
| Mosul | Munir Bashir | One oud in a quiet room: a tetrachord explored, a silence, the next one opened. | by hand: jins by jins, tremolo, cadence (qafla), silence |
| Bamako | Toumani Diabaté | Kora: thumbs keep a cycle while the fingers pour a scale down over it. | by hand: kumbengo (cycle) and birimintingo (falling runs) |
| Niafunke | Ali Farka Touré | Desert blues: one pentatonic cell circling a drone string. | by hand: cells round a drone, hammered ornaments |
| Jimma | Mulatu Astatke | Ethiopian five-note modes over a twelve-eight sway. | by hand: qenet modes in five notes, 12/8 |
| Algeciras | Paco de Lucía | Picado: Phrygian scales at the edge of the possible, cut dead on the accent of twelve. | by hand: picado, the Andalusian cadence, compas of twelve |
| Mar del Plata | Astor Piazzolla | 3+3+2 with teeth: chromatic slides, suspended sevenths, a fugue under a tango. | by hand: 3+3+2, descending chromatic basses, fugal sequence |
| Ubud | Balinese gamelan | Two halves of one melody, interlocked faster than either could play it. | by hand: kotekan, polos and sangsih |
| Kyzyl | Tuvan throat singing | A melody made only of overtones, whistled above one unmoving note. Made for Yenisei. | by hand: melodies on harmonics 6, 8, 9, 10, 12 and 13 |
| **Vienna and Twelve Tones** | | | |
| Leopoldstadt | Arnold Schoenberg (Schönberg) | Twelve notes, none before its turn: a row whose halves mirror each other, sung in long expressive leaps. | by hand: hexachordal combinatoriality, the four row forms, developing variation |
| Carinthia | Alban Berg | A row with triads hidden inside: twelve tones that remember a waltz. | by hand: rows of overlapping minor and major triads with a whole-tone tail |
| Mittersill | Anton Webern | Three-note atoms, each a mirror of the last, flung across five octaves and surrounded by silence. | by hand: rows derived from one trichord, octave displacement, symmetrical forms |
| Montbrison | Pierre Boulez | Row, length and loudness each counted separately: brilliant fragments with an edge. | by hand: integral serialism: ordered series of pitch, duration and dynamics |
| Cologne | Karlheinz Stockhausen | Points become groups: each burst has its own speed, register and loudness. | by hand: group composition |
| **Repetition** | | | |
| New York | Steve Reich | Two players, one pattern: one of them slips ahead by a sixteenth, and new tunes appear between them. | by hand: a twelve-step pattern of few pitches, one part drifting a step at a time |
| Baltimore | Philip Glass | A figure grows by one note, then another, then shrinks: arithmetic that turns into weather. | by hand: a cell of 3 to 8 notes, each length played twice |
| Colfax | Terry Riley | Small modules, each repeated until it is time to move on, a pulse above. | by hand: short modules repeated freely over a common pulse |
| Worcester | John Adams | Pulsing chords that swing onto a new harmony like a gate. | by hand: pulse, layered cycles of unequal length, gated harmony |
| **Colour and Rhythm** | | | |
| Eisenach | Johann Sebastian Bach | One line that is two: sequences falling by fifths, a bass note and a melody taking turns. | by hand: compound melody, the sequence by falling fifths |
| Saint-Germain | Claude Debussy | Whole tones and pentatonics in parallel chords: harmony as weather, not grammar. | by hand: parallel chords, whole-tone and pentatonic fields, repeated fragments |
| Ciboure | Maurice Ravel | Clockwork and water: ninth-chord arpeggios, a modal tune, everything exact. | by hand: added ninths, modal melody, precise ornament |
| Moscow | Alexander Scriabin | One six-note chord, turned until it glows; leaps like sparks. | by hand: the mystic chord as scale and harmony, dotted flight figures |
| Oranienbaum | Igor Stravinsky | Tiny folk cells, chopped and re-barred; the accent is never where it was. | by hand: octatonic cells, shifting accents, block form |
| Banat | Béla Bartók | Peasant song and golden section: major against minor third, bars of 2+2+3. | by hand: axis system, Fibonacci proportion, additive metres, the acoustic scale |
| Avignon | Olivier Messiaen | Birds and stained glass: modes that cannot be moved, rhythms the same backwards. | by hand: modes of limited transposition, non-retrogradable rhythm, added values, birdsong |
| Transylvania | György Ligeti | Four voices, one tune, four speeds: a cloud with a melody inside it. | by hand: canons too close to hear as canons |
| Texarkana | Conlon Nancarrow | A canon at five against four: the follower starts late and arrives together. | by hand: voices at simple ratios with a point of convergence |
| Braila | Iannis Xenakis | A gas of notes: speeds and leaps drawn from laws, held in a sieve. | by hand: exponential durations, random walks, sieves |
| **Chance and Silence** | | | |
| Kyoto | Shakuhachi honkyoku | One breath, one phrase: a note that arrives bent, blooms and is gone. | by hand: one breath to a phrase, meri and kari bends, ma |
| Bern | La Monte Young | A fifth, held for a long time. | by hand: sustained intervals in just intonation |
| Paide | Arvo Pärt | Two voices as one: a scale that walks, and a bell that only knows three notes. | by hand: tintinnabuli, a stepwise voice and a triad voice bound to it |
| Honfleur | Erik Satie | Slow, modal, unhurried: a melody with its coat on. | by hand: modal melody, unresolved sevenths, even quarters |
| Tokyo | Tōru Takemitsu | A garden walked slowly: a rising three-note motif, resonance, and the space between. | by hand: octatonic harmony, a semitone and a fourth as motif, ma |
| Stony Point | John Cage | Coins decide. Between two sounds, everything else in the room. | by hand: chance operations by hexagram, durations including silence |
| Buffalo | Morton Feldman | Very soft, very slow: almost the same thing again, with one stitch changed. | by hand: quiet patterns repeated with one change at a time, as in woven rugs |

| Measured player | Notes a beat | Phrase (beats) | Breath (beats) | Long to short eighth | Length | Range (semitones) | Out of the major scale |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Louis Armstrong | 1.73 | 6.6 | 1.3 | 1.50 : 1 | 78 % | 16 | 11 % |
| Sidney Bechet | 1.75 | 8.0 | 0.9 | 1.29 : 1 | 90 % | 15 | 11 % |
| Coleman Hawkins | 2.54 | 5.9 | 1.0 | 1.36 : 1 | 82 % | 16 | 27 % |
| Lester Young | 1.46 | 9.9 | 2.1 | 1.37 : 1 | 87 % | 17 | 18 % |
| Benny Goodman | 1.37 | 13.8 | 1.8 | 1.20 : 1 | 86 % | 17 | 15 % |
| Charlie Parker | 2.46 | 6.5 | 1.6 | 1.36 : 1 | 92 % | 17 | 13 % |
| Dizzy Gillespie | 1.94 | 11.9 | 3.7 | 1.32 : 1 | 83 % | 20 | 20 % |
| Fats Navarro | 2.09 | 13.8 | 3.1 | 1.26 : 1 | 84 % | 17 | 17 % |
| Sonny Stitt | 3.11 | 5.0 | 1.3 | 1.43 : 1 | 89 % | 18 | 9 % |
| Dexter Gordon | 2.06 | 6.1 | 1.7 | 1.41 : 1 | 87 % | 19 | 12 % |
| Milt Jackson | 2.16 | 11.5 | 1.1 | 1.34 : 1 | 83 % | 21 | 18 % |
| J.J. Johnson | 1.50 | 8.9 | 2.4 | 1.30 : 1 | 79 % | 15 | 11 % |
| Miles Davis | 1.51 | 6.3 | 3.2 | 1.13 : 1 | 88 % | 17 | 25 % |
| Chet Baker | 1.44 | 11.3 | 2.3 | 1.30 : 1 | 83 % | 17 | 11 % |
| Paul Desmond | 1.35 | 8.0 | 2.3 | 1.34 : 1 | 83 % | 14 | 7 % |
| Lee Konitz | 1.83 | 12.9 | 3.0 | 1.47 : 1 | 88 % | 16 | 11 % |
| Stan Getz | 1.77 | 8.3 | 2.5 | 1.22 : 1 | 85 % | 18 | 17 % |
| Gerry Mulligan | 1.59 | 11.2 | 2.2 | 1.37 : 1 | 83 % | 15 | 17 % |
| Clifford Brown | 2.01 | 7.3 | 2.2 | 1.28 : 1 | 83 % | 19 | 13 % |
| Sonny Rollins | 1.76 | 6.7 | 2.3 | 1.29 : 1 | 86 % | 18 | 10 % |
| Cannonball Adderley | 2.05 | 6.8 | 1.5 | 1.54 : 1 | 88 % | 18 | 17 % |
| Lee Morgan | 2.03 | 12.4 | 2.7 | 1.04 : 1 | 86 % | 17 | 22 % |
| John Coltrane | 1.87 | 6.2 | 1.8 | 1.20 : 1 | 88 % | 18 | 11 % |
| Eric Dolphy | 3.62 | 5.5 | 1.3 | 1.35 : 1 | 87 % | 22 | 22 % |
| Ornette Coleman | 1.48 | 6.7 | 2.5 | 1.23 : 1 | 84 % | 17 | 17 % |
| Steve Lacy | 1.58 | 8.6 | 1.6 | 1.32 : 1 | 84 % | 20 | 15 % |
| Wayne Shorter | 1.73 | 6.6 | 2.0 | 1.23 : 1 | 88 % | 18 | 26 % |
| Joe Henderson | 2.03 | 6.9 | 2.0 | 1.29 : 1 | 88 % | 20 | 21 % |
| Freddie Hubbard | 2.34 | 6.2 | 2.1 | 1.14 : 1 | 84 % | 21 | 25 % |
| Woody Shaw | 2.04 | 5.9 | 2.8 | 1.22 : 1 | 82 % | 18 | 17 % |
| Herbie Hancock | 1.53 | 9.6 | 3.4 | 1.19 : 1 | 95 % | 23 | 32 % |
| Pat Metheny | 1.56 | 12.1 | 1.6 | 1.12 : 1 | 79 % | 24 | 20 % |
| Michael Brecker | 2.00 | 9.5 | 2.0 | 1.19 : 1 | 88 % | 21 | 23 % |
| David Liebman | 1.86 | 8.5 | 3.1 | 1.24 : 1 | 84 % | 22 | 29 % |
| Joe Lovano | 2.34 | 7.5 | 1.5 | 1.31 : 1 | 88 % | 21 | 14 % |
| Steve Coleman | 2.11 | 8.1 | 1.9 | 1.19 : 1 | 90 % | 20 | 23 % |
| Branford Marsalis | 2.08 | 7.6 | 1.6 | 1.32 : 1 | 83 % | 17 | 18 % |
| Wynton Marsalis | 1.41 | 21.6 | 3.6 | 1.19 : 1 | 82 % | 20 | 21 % |
| Kenny Garrett | 2.06 | 3.5 | 1.1 | 1.32 : 1 | 85 % | 18 | 32 % |
| Joshua Redman | 2.61 | 5.6 | 1.3 | 1.22 : 1 | 85 % | 27 | 14 % |
| Chris Potter | 2.62 | 6.0 | 1.3 | 1.15 : 1 | 85 % | 25 | 25 % |
| Pat Martino | 3.61 | 7.8 | 1.1 | 1.08 : 1 | 82 % | 19 | 8 % |
| Kenny Wheeler | 2.21 | 6.7 | 1.6 | 1.02 : 1 | 88 % | 26 | 23 % |
<!-- /tongues -->

Phrase, breath and notes a beat are medians or means over each player's solos. "Out of the major scale" is the share of notes outside the major scale of a major chord's root, on and off the beat.

## The database, its licence, and how to do it again

- *Weimar Jazz Database (WJazzD)*, The Jazzomat Research Project, Hochschule für Musik Franz Liszt Weimar. [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Pfleiderer, Frieler, Abeßer, Zaddach, Burkhart (eds.): *Inside the Jazzomat*, Schott Campus, 2017.
- `scripts/nomos/measured.json` and the measured entries of `src/fx/NomosTables.h` are derived from it, so they are under the same Open Database License 1.0.
- The database itself is not in this repository.

```
python3 scripts/nomos/measure.py wjazzd.db     # measured.json
python3 scripts/nomos/build.py                 # NomosTables.h and the tables above
python3 scripts/nomos/presets.py               # the presets
python3 scripts/nomos/yenisei_presets.py
```

New tongues and scales go at the end of their lists: a session keeps them by their place.

## Yenisei

What a throat singer does is known from sound and from moving pictures of the mouth: the second and third resonances of the vocal tract are brought together into one, very narrow, over a single harmonic of the voice.

- C. Bergevin, C. Narayan, J. Williams, N. Mhatre, J. Steeves, J. Bernstein, B. Story: *Overtone focusing in biphonic Tuvan throat singing*, eLife 9:e50476, 2020 (CC BY 4.0).
- G. Bloothooft, E. Bringmann, M. van Cappellen, J. van Luipen, K. Thomassen: *Acoustics and perception of overtone singing*, J. Acoust. Soc. Am. 92, 1992.

`src/fx/YeniseiDsp.h` sums the harmonics themselves, each as loud as the throat makes it and the mouth lets it out. The figures that set the five styles apart (widths, heights, the octave under, the shake, the gallop) are Tonkori's own, set by these papers and checked by measurement (group 245). They have not been judged by ear yet.
