"""Nomos: the tongues, each the musical language of one musician, composer or tradition.

A tongue is named for a place in its story, never for the person (docs/PRESETS.md, Names). `of` says whose language was
studied: it goes into docs/NOMOS.md and into the browser's search, and is never shown in the window.

No solo, melody, row or theme is stored: a tongue holds how often things happen (intervals, degrees, rhythms, lengths)
and which devices are used, and the plug-in makes new lines from that.

Measured players take their tables from measured.json (measure.py). The others are set by hand from published analysis
and theory: `basis` says which. New tongues go at the end of ORDER (a session keeps its tongue by its place).

Devices (src/fx/NomosDsp.h, enum Device): run, arp, digital, thirds (the major-third cycle), enclosure, chrom, quartal,
penta, side (a pentatonic cell slipped a semitone away and back), sequence, repeat, turn, octave, pairs, zigzag, curl
(a blue note bent into its neighbour), dim, whole, tihai.
Processes (enum Process): phase, additive, row, bells, canon, cloud, drift, stochastic, chance, planing, two (one line
that is two), palindrome, groups, drone, interlock, modules."""

M = {}      # measured: key -> the rest of what it needs
H = {}      # by hand


def measured(key, name, of, family, blurb, **k): M[key] = dict(name=name, of=of, family=family, blurb=blurb, **k)
def tongue(key, name, of, family, blurb, **k): H[key] = dict(name=name, of=of, family=family, blurb=blurb, **k)


R, B, C, P, W = "New Orleans to Swing", "Bebop to Hard Bop", "Modal and Free", "Now", "The World"
K, V, L, T, N = "Piano", "Vienna and Twelve Tones", "Repetition", "Colour and Rhythm", "Chance and Silence"

# ---------------------------------------------------------------- improvisers, measured
measured("riverboat", "New Orleans", "Louis Armstrong", R, "Triads and rips up to a long high note, the beat leaned on: the first soloist's grammar.", dev=dict(arp=.25, curl=.15, repeat=.12, octave=.05))
measured("antibes", "Antibes", "Sidney Bechet", R, "Wide arpeggios, phrases that hardly breathe, notes scooped from below.", dev=dict(arp=.3, curl=.2, turn=.1), glide=.35)
measured("saintjoseph", "Saint Joseph", "Coleman Hawkins", R, "Every chord spelled out, up and down, with the chromatic notes between.", dev=dict(arp=.4, chrom=.15, enclosure=.1))
measured("woodville", "Woodville", "Lester Young", R, "Floating sixths and ninths over the barline: long horizontal lines, few notes.", dev=dict(penta=.15, repeat=.12, curl=.08))
measured("fiftyseventh", "57th Street", "Benny Goodman", R, "Clean arpeggios and scales in long even eighths.", dev=dict(arp=.25, run=.2, turn=.08))
measured("kansascity", "Kansas City", "Charlie Parker", B, "Chord tones on the beat, reached from both sides; 3-5-7-9 arpeggios that fall by scale.", dev=dict(enclosure=.25, arp=.2, run=.15, chrom=.08, turn=.06))
measured("cheraw", "Cheraw", "Dizzy Gillespie", B, "Long waits, then a double-time rush through flat fives and half steps.", dev=dict(run=.22, chrom=.15, enclosure=.12, octave=.06))
measured("keywest", "Key West", "Fats Navarro", B, "Bebop at its most even: long singing lines, no wasted notes.", dev=dict(arp=.18, run=.2, enclosure=.15))
measured("saginaw", "Saginaw", "Sonny Stitt", B, "Double time as a home speed: scales, thirds and turns that never stumble.", dev=dict(run=.25, enclosure=.18, sequence=.12, arp=.12))
measured("copenhagen", "Copenhagen", "Dexter Gordon", B, "Behind the beat, broad and diatonic, with a story's pacing.", dev=dict(arp=.18, run=.14, sequence=.1, repeat=.08))
measured("detroit", "Detroit", "Milt Jackson", B, "Blues turns inside bebop lines, ringing on.", dev=dict(curl=.22, enclosure=.12, turn=.1, run=.1), touch=1.0)
measured("indianapolis", "Indianapolis", "J.J. Johnson", B, "Short clear motifs, repeated and moved: every note placed.", dev=dict(sequence=.25, repeat=.12, arp=.1))
measured("alton", "Alton", "Miles Davis", C, "Few notes and long silences; half steps and one well-chosen colour.", dev=dict(repeat=.08, curl=.1, chrom=.08))
measured("amsterdam", "Amsterdam", "Chet Baker", B, "Stepwise and vocal, thirds filled in, nothing forced.", dev=dict(run=.14, turn=.06))
measured("sanfrancisco", "San Francisco", "Paul Desmond", B, "Dry, diatonic counterpoint: a line answers itself a third higher.", dev=dict(sequence=.28, arp=.1))
measured("chicago", "Chicago", "Lee Konitz", B, "Very long even lines that hide the barline; accents where none are due.", dev=dict(run=.15, enclosure=.1, sequence=.08))
measured("ipanema", "Ipanema", "Stan Getz", B, "Melody first: smooth steps, late resolutions, a breath in the tone.", dev=dict(run=.12, sequence=.12, turn=.05))
measured("queensvillage", "Queens Village", "Gerry Mulligan", B, "Easy counter-lines in the low register, one idea at a time.", dev=dict(sequence=.18, arp=.12, repeat=.06))
measured("wilmington", "Wilmington", "Clifford Brown", B, "Bright turns and long eighths, each phrase finished.", dev=dict(turn=.16, enclosure=.18, arp=.14, run=.14))
measured("williamsburg", "Williamsburg Bridge", "Sonny Rollins", B, "A small motif worked over, teased, broken and brought back.", dev=dict(sequence=.3, repeat=.14, octave=.06, arp=.1))
measured("tampa", "Tampa", "Cannonball Adderley", B, "Joyful, blues-soaked double time over a hard swing.", dev=dict(curl=.2, run=.16, enclosure=.12, arp=.1))
measured("philadelphia", "Philadelphia", "Lee Morgan", B, "Brash half-valve blues, sudden double time, stabs of one note.", dev=dict(curl=.22, repeat=.16, run=.12))
measured("hamlet", "Hamlet", "John Coltrane", C, "Sheets of sixteenths; 1-2-3-5 cells through keys a major third apart; fourths and pentatonics.",
         dev=dict(digital=.18, thirds=.16, run=.14, penta=.12, quartal=.08, sequence=.08))
measured("losangeles", "Los Angeles", "Eric Dolphy", C, "Leaps wider than an octave, bebop at speech's speed.", dev=dict(zigzag=.2, octave=.18, run=.12, pairs=.08))
measured("fortworth", "Fort Worth", "Ornette Coleman", C, "Folk-plain cells, each free to start its own key; no chord to answer to.", dev=dict(sequence=.24, repeat=.1, curl=.1), free=1)
measured("paris", "Paris", "Steve Lacy", C, "Bare intervals turned over and over, dry and exact.", dev=dict(sequence=.3, repeat=.12, zigzag=.08))
measured("newark", "Newark", "Wayne Shorter", C, "Oblique fragments, sharp elevens and silences: a sentence with words missing.", dev=dict(quartal=.12, sequence=.12, repeat=.1, whole=.05))
measured("lima", "Lima", "Joe Henderson", C, "Trills, flurries and twisting sequences inside the changes.", dev=dict(turn=.18, sequence=.16, run=.12, quartal=.08))
measured("shermanoaks", "Sherman Oaks", "Freddie Hubbard", C, "Lip-trill shakes, wide arpeggios and side-slips at full power.", dev=dict(side=.12, arp=.16, turn=.12, run=.14))
measured("laurinburg", "Laurinburg", "Woody Shaw", C, "Pentatonics in fourths and fifths that step out of the key and back.", dev=dict(side=.22, quartal=.2, penta=.16))
measured("southside", "South Side", "Herbie Hancock", K, "Crisp, chromatic lines with rhythmic games across the bar.", dev=dict(repeat=.1, chrom=.14, sequence=.14, penta=.08))
measured("leessummit", "Lee's Summit", "Pat Metheny", P, "Long legato eighths with chromatic notes tucked in, then a wide-open folk melody.", dev=dict(chrom=.14, run=.16, sequence=.14, arp=.08))
measured("cheltenham", "Cheltenham", "Michael Brecker", P, "Patterns in four keys at once: pentatonic side-slips, diminished ladders, alternate-fingered repeats.",
         dev=dict(side=.16, dim=.1, digital=.12, penta=.12, repeat=.1))
measured("stroudsburg", "Stroudsburg", "David Liebman", C, "Chromatic lines laid over a pedal, tension by design.", dev=dict(chrom=.16, zigzag=.12, pairs=.1, side=.1))
measured("cleveland", "Cleveland", "Joe Lovano", P, "Loose, breathy, sideways motion through every register.", dev=dict(run=.14, zigzag=.08, sequence=.1, turn=.08))
measured("brooklyn", "Brooklyn", "Steve Coleman", P, "Symmetrical cells round an axis, rhythms in odd groups.", dev=dict(zigzag=.16, sequence=.2, repeat=.08), process=("groups", 7, 0))
measured("breauxbridge", "Breaux Bridge", "Branford Marsalis", P, "Motifs burned through many keys, blues underneath.", dev=dict(sequence=.18, side=.1, curl=.1, run=.1))
measured("kenner", "Kenner", "Wynton Marsalis", P, "Enormous phrases: a line that keeps finding one more clause.", dev=dict(turn=.12, sequence=.14, arp=.12, curl=.08))
measured("motorcity", "Motor City", "Kenny Garrett", P, "Short pentatonic cries, bent, repeated and pushed out of the key.", dev=dict(side=.2, penta=.2, repeat=.14, curl=.1))
measured("berkeley", "Berkeley", "Joshua Redman", P, "Conversational: from the lowest honk to the highest note in one question.", dev=dict(octave=.16, sequence=.14, run=.12, curl=.06))
measured("columbia", "Columbia", "Chris Potter", P, "Dense sixteenths with wide hinges, every group of notes reharmonised.", dev=dict(pairs=.14, digital=.1, sequence=.12, zigzag=.1, run=.1))
measured("southphilly", "South Philly", "Pat Martino", P, "Unbroken sixteenths: minor lines over everything.", dev=dict(run=.2, chrom=.12, enclosure=.12, sequence=.12))
measured("toronto", "Toronto", "Kenny Wheeler", P, "Melancholy leaps to a far high note, then a slow fall.", dev=dict(octave=.16, arp=.12, whole=.04))

# ---------------------------------------------------------------- pianists, guitarists and players not in the database
tongue("toledo", "Toledo", "Art Tatum", K, "Cascades: arpeggios and pentatonic runs that fall the whole keyboard between two melody notes.",
       mel=dict(step=.4, half=.18, third=.25, fourth=.08, fifth=.05, oct=.03, persist=.86), tones={0: 3, 4: 3, 7: 3, 9: 2.4, 2: 2}, cells={'xxxxxxxx': 3, 'xxxxxx': 3, 'xx': 1.5, 'x': 1, 'xxx': 1.2, '-': .6},
       stay=1.6, phrase=(3, 6, 12), rest=(.5, 1, 2), swing=1.4, touch=.92, accent=-.5, span=34, dev=dict(penta=.25, arp=.25, run=.2, chrom=.1), basis="stride and swing piano analysis: falling pentatonic and arpeggio runs, passing harmony")
tongue("harlem", "Harlem", "Bud Powell", K, "Horn lines on a piano: hard-swung bebop with sudden stops.",
       mel=dict(step=.44, half=.24, third=.2, fourth=.06, fifth=.03, sixth=.02, persist=.66), tones={0: 2.6, 4: 3, 3: 2.4, 7: 2.6, 10: 2, 2: 1.8, 1: 1.1}, cells={'xx': 5, 'xxx': .8, '.x': .7, 'x': .6, 'xxxx': 1.2, '-': .5},
       stay=1.3, phrase=(4, 9, 18), rest=(.8, 1.6, 3), swing=1.35, touch=.8, accent=.8, span=22, dev=dict(enclosure=.24, arp=.2, chrom=.1, run=.14, turn=.08), basis="bebop piano analysis: enclosures, arpeggios from the third, off-beat accents")
tongue("rockymount", "Rocky Mount", "Thelonious Monk", K, "Bare seconds, whole-tone falls and an elbow of silence: the wrong note, exactly right.",
       mel=dict(step=.26, half=.16, third=.16, fourth=.1, tritone=.09, fifth=.08, sixth=.08, oct=.05, rep=.1, persist=.5, turn=.8), tones={0: 2.4, 4: 2, 10: 2.4, 6: 2.6, 1: 1.6, 2: 1.8, 8: 1.5, 7: 1.4},
       cells={'x': 2, '-': 2.4, '.x': 2.4, 'xx': 1.6, 'xxx': .5, '..x': .8, 'x.x': .8}, stay=1.0, phrase=(1.5, 3, 5), rest=(1, 2.4, 5), swing=1.6, touch=.55, accent=1.6, span=26,
       dev=dict(whole=.16, repeat=.2, sequence=.2, octave=.08), chord=("cluster", .3), basis="published analysis of the compositions and solos: minor seconds, whole-tone runs, displaced motifs, silence")
tongue("plainfield", "Plainfield", "Bill Evans", K, "Rootless light: lines that start after the beat and cross the bar, triplets against eighths.",
       mel=dict(step=.4, half=.18, third=.24, fourth=.08, fifth=.05, sixth=.03, persist=.6), tones={2: 3, 4: 2.6, 3: 2.6, 11: 2.4, 10: 2, 7: 2.2, 9: 2, 0: 1.2, 6: 1.2}, cells={'xx': 2.6, 'xxx': 2.6, '.xx': 1.4, '.x': 1.4, 'x': .6, '-': .8, 'xxxx': .6},
       stay=1.4, phrase=(3, 7, 13), rest=(1, 2, 3.4), swing=1.2, touch=.97, accent=.2, span=24, dev=dict(sequence=.24, arp=.18, enclosure=.1), chord=("rootless", .22), basis="published analysis: rootless voicings, motivic sequence, metric displacement in threes")
tongue("westphilly", "West Philly", "McCoy Tyner", K, "Pentatonics in hammered fours over an open fifth, slipping a half step out and home.",
       mel=dict(step=.4, half=.04, third=.3, fourth=.16, fifth=.06, oct=.03, persist=.7), tones={0: 2.6, 2: 2, 3: 2.4, 5: 2.2, 7: 2.8, 10: 2.6}, cells={'xxxx': 4, 'xx': 1.4, 'xxx': 1, 'x': .6, '-': .4, 'xx.x': .8, 'x.xx': .8},
       stay=1.7, phrase=(4, 9, 18), rest=(.6, 1.4, 2.6), swing=1.1, touch=.8, accent=.8, span=28, dev=dict(penta=.34, side=.22, quartal=.16), chord=("quartal", .16), basis="modal piano analysis: pentatonic groups of four, quartal voicings, side-slipping")
tongue("allentown", "Allentown", "Keith Jarrett", K, "A sung line: long diatonic breaths, gospel turns, grace notes into every arrival.",
       mel=dict(step=.54, half=.18, third=.16, fourth=.06, fifth=.03, sixth=.02, persist=.66), tones={0: 2.4, 2: 2.4, 4: 2.8, 3: 2.2, 7: 2.4, 9: 2.2, 11: 1.6, 10: 1.5}, cells={'xx': 3.6, 'xxx': 1, 'xxxx': 1.6, '.x': .7, 'x': .7, '-': .8},
       stay=1.4, phrase=(6, 13, 26), rest=(.8, 1.8, 3.4), swing=1.12, touch=.98, accent=.1, span=22, dev=dict(turn=.2, run=.18, curl=.1, sequence=.12), basis="published analysis: long-breathed diatonic lines, ornaments, gospel cadences")
tongue("corona", "Corona", "Cecil Taylor", C, "Energy in units: clusters, whirling cells and stops, the keyboard as eighty-eight drums.",
       mel=dict(step=.12, half=.22, third=.12, fourth=.1, tritone=.12, fifth=.1, sixth=.12, oct=.14, rep=.04, persist=.46), tones={}, free=1, cells={'xxxxxxxx': 3, 'xxxxxxx': 1.5, 'xxxxxx': 1.5, 'xxxxx': 1, 'x': .6, '-': 1},
       stay=1.2, phrase=(1.5, 3, 7), rest=(.3, .9, 2.4), swing=1.0, touch=.7, accent=1.0, span=44, dev=dict(zigzag=.2, sequence=.24, octave=.16), chord=("cluster", .34), scale="Chromatic", basis="published analysis: unit structures, cells and their transpositions, clusters")
tongue("indianaavenue", "Indiana Avenue", "Wes Montgomery", B, "Single notes, then octaves, then chords: a solo that climbs in three storeys.",
       mel=dict(step=.4, half=.14, third=.26, fourth=.08, fifth=.05, sixth=.02, rep=.05, persist=.6), tones={0: 2.6, 4: 2.4, 3: 2.2, 7: 2.6, 9: 2.2, 10: 2, 2: 2}, cells={'xx': 3.4, '.x': 1.2, 'x': .8, 'xxx': .8, '-': .8},
       stay=1.2, phrase=(3, 6, 10), rest=(.8, 1.6, 2.8), swing=1.55, touch=.82, accent=.4, span=20, dev=dict(arp=.2, curl=.18, sequence=.14, repeat=.08), chord=("octave", .45), basis="published analysis: octave doubling, block chords, blues inflection, arpeggio superimposition")
tongue("liberchies", "Liberchies", "Django Reinhardt", R, "Fast minor-sixth arpeggios with a chromatic lead-in, tremolo and a laugh at the end.",
       mel=dict(step=.24, half=.26, third=.34, fourth=.06, fifth=.03, sixth=.03, persist=.74), tones={0: 2.8, 3: 2.6, 4: 2.6, 7: 2.8, 9: 2.8, 11: 1.4}, cells={'xx': 2.6, 'xxx': 2.6, 'xxxx': 1.6, 'x': .7, '-': .5, 'xxxxxx': .8},
       stay=1.4, phrase=(3, 7, 14), rest=(.6, 1.3, 2.4), swing=1.45, touch=.75, accent=.7, span=26, dev=dict(arp=.34, chrom=.2, enclosure=.14, repeat=.1), basis="published analysis: sixth and diminished arpeggios, chromatic runs, enclosures")
tongue("bradford", "Bradford", "Allan Holdsworth", P, "Liquid legato: wide stretches inside one scale, no accent anywhere, chord after chord dissolving.",
       mel=dict(step=.4, half=.12, third=.22, fourth=.12, fifth=.09, sixth=.03, persist=.62), tones={2: 2.2, 4: 2, 6: 2, 7: 2, 9: 2, 11: 2, 0: 1.4, 10: 1.6, 3: 1.8}, cells={'xxxxxx': 2, 'xxxx': 2.4, 'xxxxx': 1.8, 'xxxxxxx': 1.2, 'x': .4, '-': .8},
       stay=1.2, phrase=(3, 7, 14), rest=(.8, 1.8, 4), swing=1.0, touch=1.0, accent=0, span=30, dev=dict(run=.24, zigzag=.18, quartal=.1), glide=.3, basis="published analysis: legato scale fragments of three and four notes a string, odd groupings")
tongue("doncaster", "Doncaster", "John McLaughlin", P, "Picked sixteenths in additive groups: blues, bop and tala in one hand.",
       mel=dict(step=.46, half=.18, third=.2, fourth=.08, fifth=.04, rep=.04, persist=.72), tones={0: 2.8, 3: 2.2, 5: 1.8, 7: 2.6, 10: 2.2, 1: 1.2, 4: 1.4}, cells={'xxxx': 4, 'xxxxx': 1.2, 'xxxxxx': 1.6, 'x': .5, '-': .5, 'xx': .8},
       stay=1.6, phrase=(3, 8, 16), rest=(.5, 1.2, 2.6), swing=1.0, touch=.68, accent=.6, span=24, dev=dict(run=.26, sequence=.2, tihai=.5, curl=.1), process=("groups", 5, 0), basis="published analysis: alternate-picked runs, Indian additive rhythm")
tongue("westhartford", "West Hartford", "Brad Mehldau", K, "Two hands thinking apart: a tenor melody crossed by odd groups of five and seven, Brahms behind the blues.",
       mel=dict(step=.44, half=.2, third=.2, fourth=.07, fifth=.04, sixth=.04, persist=.6), tones={2: 2.2, 4: 2.4, 3: 2.4, 7: 2.2, 9: 1.8, 11: 1.9, 10: 1.8, 0: 1.7, 5: 1.3, 6: 1.1}, cells={'xxxx': 2.4, 'xx': 1.6, 'xxxxx': 1.2, 'xxxxxxx': .8, 'xxx': 1, 'x..x': .6, '.x': .6, '-': .7, 'x': .5},
       stay=1.3, phrase=(4, 9, 19), rest=(.6, 1.5, 3), swing=1.08, touch=.95, accent=.2, span=27, dev=dict(sequence=.3, arp=.14, chrom=.1, enclosure=.08), process=("two", 3, 0), basis="published analysis: polyphony between the hands, motivic sequence in odd groupings across the bar")
tongue("berlin", "Berlin", "Kurt Rosenwinkel", P, "Singing legato with wide arpeggios, triads from the chord's far side.",
       mel=dict(step=.4, half=.16, third=.24, fourth=.1, fifth=.06, sixth=.03, persist=.64), tones={2: 2.2, 4: 2.2, 3: 2.2, 7: 2.2, 11: 1.8, 9: 1.8, 6: 1.6, 10: 1.8, 0: 1.6}, cells={'xx': 3, 'xxxx': 1.8, 'xxx': 1.4, '.x': .6, 'x': .5, '-': .7},
       stay=1.3, phrase=(5, 11, 22), rest=(.7, 1.6, 3), swing=1.12, touch=.98, accent=0, span=26, dev=dict(pairs=.2, arp=.18, sequence=.14, run=.12), basis="published analysis: upper-structure triads, long legato lines")
tongue("oakland", "Oakland", "Ambrose Akinmusire", P, "Half-spoken: smears, sudden leaps and hushed held notes.",
       mel=dict(step=.26, half=.26, third=.16, fourth=.08, tritone=.05, fifth=.06, sixth=.07, oct=.05, persist=.5), tones={2: 2, 4: 1.8, 3: 2, 6: 1.8, 7: 1.8, 11: 1.8, 1: 1.2, 8: 1.3, 0: 1.4}, cells={'-': 3, 'x': 1.4, '.x': 1.2, 'xxxxx': .7, 'xxx': .8, 'xxxxxx': .5, 'xx': .8},
       stay=1.0, phrase=(2, 4, 8), rest=(1.2, 2.4, 5), swing=1.0, touch=.96, accent=-.6, span=26, dev=dict(octave=.14, chrom=.14, repeat=.08), glide=.45, basis="published interviews and analysis: microtonal inflection, wide leaps, space")
tongue("houston", "Houston", "Robert Glasper", P, "A loop that nods: minor-ninth fragments behind a late beat.",
       mel=dict(step=.42, half=.08, third=.28, fourth=.12, fifth=.05, rep=.06, persist=.52), tones={2: 2.4, 3: 2.6, 7: 2.4, 10: 2.6, 0: 1.8, 5: 1.6}, cells={'x..x': 1.6, '.xx.': 1.2, 'xx': 1, '.x.x': 1.2, '..xx': 1, 'x': .7, '-': 1.2, 'xxxx': .7},
       stay=1.5, phrase=(2, 4, 7), rest=(1, 2, 3), swing=1.3, touch=.8, accent=.5, span=18, dev=dict(penta=.2, repeat=.18, sequence=.16), process=("modules", 4, 4), basis="published analysis: repeated cells, extended minor harmony, laid-back sixteenths")
tongue("albany", "Albany", "Vijay Iyer", K, "Cells counted in Fibonacci: 3, 5, 8, 13, the same shape re-timed until it locks.",
       mel=dict(step=.32, half=.18, third=.18, fourth=.12, tritone=.05, fifth=.08, rep=.05, persist=.56), tones={0: 2, 2: 1.8, 3: 1.8, 5: 1.8, 7: 2.2, 10: 1.8, 6: 1.3}, cells={'xxxx': 2, 'x.xx': 1.4, 'xx.x': 1.4, 'xxxxx': 1.2, 'x..x': 1, '-': .6, 'xx': .8},
       stay=1.6, phrase=(3, 5, 13), rest=(.5, 1, 2), swing=1.0, touch=.72, accent=.6, span=24, dev=dict(sequence=.34, repeat=.14), process=("groups", 13, 0), basis="the pianist's published writing on Fibonacci rhythm and additive cycles")
tongue("gyumri", "Gyumri", "Tigran Hamasyan", K, "Armenian modes hammered in 3+3+2+3+2, ornaments like a voice.",
       mel=dict(step=.44, half=.24, third=.14, fourth=.06, fifth=.04, rep=.12, persist=.56), tones={0: 3, 1: 1.6, 4: 2, 5: 1.8, 7: 2.6, 8: 1.6, 11: 1.6}, cells={'xxxx': 2.6, 'x.xx': 1.6, 'x..x': 1.6, 'xx.x': 1.4, '.xx.': .8, 'x': .5, '-': .5},
       stay=1.8, phrase=(3, 6, 12), rest=(.4, 1, 2), swing=1.0, touch=.66, accent=.8, span=20, dev=dict(turn=.24, repeat=.18, sequence=.16), process=("groups", 11, 0), scale="Double Harmonic", basis="published analysis: Armenian folk modes, asymmetrical cycles, vocal ornament")

# ---------------------------------------------------------------- the world
tongue("varanasi", "Varanasi", "Ravi Shankar", W, "Alap to jhala: the raga unfolded step by step, bent notes, then sixteenths over a ringing drone, and a tihai home.",
       mel=dict(step=.6, half=.6, third=.2, fourth=.06, fifth=.03, rep=.1, persist=.58), tones={0: 3, 4: 2.6, 11: 2.2, 7: 2.2, 2: 1.6}, cells={'xxxx': 2.6, 'xx': 1.6, 'x': 1.4, '-': 2, 'xxx': .8, 'x.xx': .8, 'xxxxxxxx': .6},
       stay=1.7, phrase=(3, 6, 14), rest=(.5, 1.2, 2.6), swing=1.0, touch=.98, accent=-.2, span=22, dev=dict(turn=.2, repeat=.12, sequence=.18, tihai=1.0), glide=.8, process=("drone", 0, 0), scale="Raga Yaman", land=[0, 4, 7, 11], basis="Hindustani practice: aroha and avaroha, vadi and samvadi, meend, gamak, tihai")
tongue("maihar", "Maihar", "Ali Akbar Khan", W, "Grave and slow-blooming: one note visited from every side before the next is allowed.",
       mel=dict(step=.62, half=.6, third=.14, fourth=.05, fifth=.03, rep=.16, persist=.46), tones={0: 3.2, 5: 2.4, 9: 2, 3: 2.2, 7: 1.6}, cells={'-': 4, 'x': 2, 'xx': 1.2, 'xxx': .5, 'xxxx': .7},
       stay=1.3, phrase=(4, 8, 16), rest=(1, 2, 4), swing=1.0, touch=1.0, accent=-.3, span=17, dev=dict(turn=.26, repeat=.12, tihai=.6), glide=1.0, process=("drone", 0, 0), scale="Raga Bageshri", land=[0, 5, 9], basis="Hindustani practice: alap, meend on the sarod, note-by-note unfolding")
tongue("dumraon", "Dumraon", "Bismillah Khan", W, "Dawn at the temple gate: long blown notes, shaken, sliding into the next.",
       mel=dict(step=.64, half=.6, third=.14, fourth=.06, fifth=.04, rep=.08, persist=.5), tones={0: 3, 7: 2.6, 4: 2.2, 1: 1.7}, cells={'-': 4.4, 'x': 2, 'xx': 1.4, 'xxxx': .8, 'xxxxxx': .4}, stay=1.4, phrase=(4, 9, 18), rest=(.8, 1.6, 3), swing=1.0, touch=1.0, accent=-.4, span=16,
       dev=dict(turn=.34, run=.1), glide=.9, process=("drone", 0, 0), scale="Raga Bhairav", land=[0, 7, 4], basis="Hindustani practice: shehnai ornament, long tones, morning raga")
tongue("chennai", "Chennai", "L. Subramaniam", W, "Carnatic arithmetic: oscillated notes, then five, seven and nine inside the beat and a korvai to land.",
       mel=dict(step=.6, half=.55, third=.18, fourth=.05, rep=.1, persist=.62), tones={0: 3, 7: 2.6, 4: 2, 3: 1.6, 9: 1.6}, cells={'xxxx': 3.2, 'xxxxx': 1.4, 'xxxxxxx': 1, 'xxxxxxxx': 1.4, 'xx': .8, '-': .8}, stay=1.9, phrase=(4, 8, 16), rest=(.3, .8, 1.6), swing=1.0, touch=.94, accent=.3, span=24,
       dev=dict(turn=.24, sequence=.24, run=.12, tihai=1.0), glide=.7, process=("drone", 0, 0), scale="Raga Charukeshi", land=[0, 7], basis="Carnatic practice: gamaka, kalpanaswara, nadai (3, 4, 5, 7, 9) and korvai")
tongue("faisalabad", "Faisalabad", "Nusrat Fateh Ali Khan", W, "Sargam at full flight: scale cells thrown up and caught, faster each time.",
       mel=dict(step=.66, half=.6, third=.14, fourth=.05, rep=.14, persist=.64), tones={0: 3, 4: 2.2, 7: 2.4, 10: 1.8, 11: 1.6}, cells={'xxxx': 3, 'xxxxxxxx': 1.2, 'xx': 1.4, 'x': 1, '-': 1}, stay=1.8, phrase=(2.5, 5, 10), rest=(.5, 1, 2), swing=1.0, touch=.9, accent=.5, span=18,
       dev=dict(sequence=.38, repeat=.14, run=.14, tihai=.8), glide=.6, process=("drone", 0, 0), scale="Raga Khamaj", land=[0, 7], basis="qawwali practice: sargam cells in sequence, taan, accelerating density")
tongue("mosul", "Mosul", "Munir Bashir", W, "One oud in a quiet room: a tetrachord explored, a silence, the next one opened.",
       mel=dict(step=.56, half=.55, third=.16, fourth=.08, fifth=.04, rep=.16, persist=.5), tones={0: 3, 5: 2.4, 7: 2.4, 3: 1.6}, cells={'x': 1.4, 'xx': 2, '-': 2.2, 'xxxx': 1.4, 'xxx': .8, 'xxxxxx': .7}, stay=1.1, phrase=(3, 6, 12), rest=(1.5, 3, 5.5), swing=1.0, touch=.9, accent=.2, span=19,
       dev=dict(turn=.22, repeat=.2, sequence=.14), glide=.35, scale="Maqam Bayati", land=[0, 5, 7], basis="maqam taqsim practice: jins by jins, tremolo, cadence (qafla), silence")
tongue("bamako", "Bamako", "Toumani Diabate", W, "Kora: thumbs keep a cycle while the fingers pour a scale down over it.",
       mel=dict(step=.44, half=.12, third=.22, fourth=.1, fifth=.05, oct=.04, persist=.76, fall=.68), tones={0: 2.6, 4: 2.2, 7: 2.6, 2: 1.8, 9: 1.8}, cells={'xxx': 2.6, 'xxxxxx': 2, 'xx': 1, 'x.x': 1, 'xxxx': 1, '-': .4}, stay=2.0, phrase=(4, 8, 16), rest=(.3, .6, 1.4), swing=1.0, touch=1.0, accent=.1, span=26,
       dev=dict(run=.3, repeat=.12, octave=.1), process=("two", 4, 0), scale="Lydian", basis="kora practice: kumbengo (cycle) and birimintingo (falling runs)")
tongue("niafunke", "Niafunke", "Ali Farka Toure", W, "Desert blues: one pentatonic cell circling a drone string.",
       mel=dict(step=.44, half=.02, third=.36, fourth=.1, fifth=.03, rep=.12, persist=.48), tones={0: 3.2, 3: 2.2, 7: 2.4, 10: 2.4, 5: 1.8}, cells={'x.x': 2, 'xxx': 1.8, 'xx': 1.4, 'x': .8, '-': .7, '.xx': .9}, stay=1.9, phrase=(2, 4, 8), rest=(.4, .9, 1.8), swing=1.3, touch=.86, accent=.3, span=15,
       dev=dict(repeat=.3, turn=.2, curl=.1), glide=.2, process=("drone", 0, 0), scale="Minor Pentatonic", basis="Songhai and Tamasheq guitar practice: cells round a drone, hammered ornaments")
tongue("jimma", "Jimma", "Mulatu Astatke", W, "Ethiopian five-note modes over a twelve-eight sway.",
       mel=dict(step=.5, half=.4, third=.22, fourth=.18, fifth=.04, rep=.08, persist=.58), tones={0: 2.8, 7: 2.4, 3: 2, 8: 1.8, 2: 1.8}, cells={'xxx': 2, 'x.x': 1.8, 'xx': 1, 'x': 1, '-': 1, '.xx': .9}, stay=1.7, phrase=(3, 6, 10), rest=(1, 2, 3.4), swing=1.4, touch=.86, accent=.2, span=17,
       dev=dict(sequence=.2, turn=.2, repeat=.12), scale="Tizita Minor", basis="Ethio-jazz practice: qenet modes in five notes, 12/8")
tongue("algeciras", "Algeciras", "Paco de Lucia", W, "Picado: Phrygian scales at the edge of the possible, cut dead on the accent of twelve.",
       mel=dict(step=.6, half=.55, third=.14, fourth=.04, rep=.06, persist=.8), tones={0: 3.2, 1: 2, 4: 2, 5: 1.6, 7: 2}, cells={'xxxx': 3, 'xxxxxx': 1.8, 'xxx': 1.4, 'x': .8, '-': .8, 'xxxxxxxx': .8}, stay=1.9, phrase=(2.5, 5, 10), rest=(.5, 1.2, 2.4), swing=1.0, touch=.55, accent=.6, span=24,
       dev=dict(run=.4, turn=.14, repeat=.1), process=("groups", 12, 0), scale="Phrygian Dominant", land=[0, 1, 5], basis="flamenco practice: picado, the Andalusian cadence, compas of twelve")
tongue("mardelplata", "Mar del Plata", "Astor Piazzolla", W, "3+3+2 with teeth: chromatic slides, suspended sevenths, a fugue under a tango.",
       mel=dict(step=.34, half=.34, third=.16, fourth=.06, fifth=.04, sixth=.04, rep=.06, persist=.6), tones={0: 2.4, 3: 2.6, 7: 2.4, 2: 2, 11: 1.8, 8: 1.6}, cells={'x..x': 2.2, '..x.': 1, 'xxxx': 1.8, 'xx': 1.4, 'x': 1, '-': .8}, stay=1.5, phrase=(3, 7, 12), rest=(.4, 1, 2), swing=1.0, touch=.8, accent=.8, span=22,
       dev=dict(sequence=.3, chrom=.18, turn=.12), glide=.3, process=("groups", 8, 0), scale="Harmonic Minor", basis="published analysis: 3+3+2, descending chromatic basses, fugal sequence")
tongue("ubud", "Ubud", "Balinese gamelan", W, "Two halves of one melody, interlocked faster than either could play it.",
       mel=dict(step=.7, half=.7, third=.2, fourth=.06, rep=.02, persist=.5), tones={0: 2.4, 7: 2, 3: 1.8, 1: 1.6, 8: 1.4}, cells={'xxxx': 6, 'xx': .6}, stay=2.0, phrase=(16, 32, 64), rest=(0, .1, .2), swing=1.0, touch=.9, accent=0, span=14, loop=4,
       dev=dict(turn=.2, repeat=.05), process=("interlock", 0, 0), scale="Pelog", basis="Balinese practice: kotekan, polos and sangsih")
tongue("kyoto", "Kyoto", "Shakuhachi honkyoku", N, "One breath, one phrase: a note that arrives bent, blooms and is gone.",
       mel=dict(step=.5, half=.5, third=.14, fourth=.16, fifth=.06, oct=.03, rep=.08, persist=.5, fall=.58), tones={0: 2.8, 7: 2.6, 5: 1.8, 1: 1.6}, cells={'-': 8, 'x': 2, '.x': .8, 'xxx': .3}, stay=1.0, phrase=(3, 6, 9), rest=(2, 3.5, 6), swing=1.0, touch=1.0, accent=-.8, span=19,
       dev=dict(turn=.12), glide=1.0, scale="Miyako-bushi", land=[0, 7], basis="honkyoku practice: one breath to a phrase, meri and kari bends, ma")
tongue("kyzyl", "Kyzyl", "Tuvan throat singing", W, "A melody made only of overtones, whistled above one unmoving note. Made for Yenisei.",
       mel=dict(step=.6, half=0, third=.3, fourth=.14, fifth=.03, rep=.1, persist=.52), tones={0: 2.8, 2: 2.2, 4: 2.2, 7: 3, 8: .8}, cells={'xx': 1.6, 'x': 2.2, '-': 2, 'x.x': 1, 'xxx': .9, 'xxxx': .5}, stay=1.4, phrase=(5, 9, 14), rest=(1, 1.8, 3), swing=1.0, touch=1.0, accent=0, span=16,
       dev=dict(turn=.24, repeat=.14), glide=.25, process=("drone", 0, 0), scale="Throat Harmonics", land=[0, 7], basis="overtone singing practice and acoustics: melodies on harmonics 6, 8, 9, 10, 12 and 13")

# ---------------------------------------------------------------- composers: twelve tones
tongue("leopoldstadt", "Leopoldstadt", "Arnold Schoenberg", V, "Twelve notes, none before its turn: a row whose halves mirror each other, sung in long expressive leaps.",
       mel=dict(half=.2, step=.16, third=.2, fourth=.12, tritone=.1, fifth=.08, sixth=.08, seventh=.06, persist=.5), tones={}, free=1, cells={'x': 1, 'xx': 1.6, 'xxx': 1.2, '-': 1.4, 'xxxx': 1.2, '.xx.': .5, 'x..x': .8, '.x': .6}, stay=1.1, phrase=(2.5, 5, 9), rest=(.5, 1.2, 2.4), swing=1.0, touch=.92, accent=0, span=26,
       process=("row", 0, 6), scale="Chromatic", basis="twelve-tone theory: hexachordal combinatoriality, the four row forms, developing variation")
tongue("carinthia", "Carinthia", "Alban Berg", V, "A row with triads hidden inside: twelve tones that remember a waltz.",
       mel=dict(half=.16, step=.2, third=.36, fourth=.1, tritone=.04, fifth=.07, sixth=.05, persist=.62), tones={}, free=1, cells={'xx': 1.8, 'x': 1.4, 'xxx': 1.4, '-': 1.6, 'x.x': .7, 'xxxx': .6}, stay=1.2, phrase=(4, 8, 15), rest=(.4, 1, 2.2), swing=1.0, touch=.98, accent=-.2, span=24,
       process=("row", 1, 3), scale="Chromatic", basis="twelve-tone theory: rows of overlapping minor and major triads with a whole-tone tail")
tongue("mittersill", "Mittersill", "Anton Webern", V, "Three-note atoms, each a mirror of the last, flung across five octaves and surrounded by silence.",
       mel=dict(half=.4, third=.3, sixth=.1, seventh=.2, persist=.4), tones={}, free=1, cells={'x': 1.4, '.x': 1.6, '-': 2.4, 'xx': .8, '..x': 1, 'xxx': .6, '.x.': .6}, stay=.9, phrase=(.8, 1.6, 3), rest=(1, 2, 4), swing=1.0, touch=.45, accent=1.6, span=44,
       process=("row", 2, 20), scale="Chromatic", basis="twelve-tone theory: rows derived from one trichord, octave displacement, symmetrical forms")
tongue("montbrison", "Montbrison", "Pierre Boulez", V, "Row, length and loudness each counted separately: brilliant fragments with an edge.",
       mel=dict(half=.3, step=.1, third=.16, fourth=.1, tritone=.12, fifth=.06, sixth=.06, seventh=.1, persist=.4), tones={}, free=1, cells={'xxxxx': 1.4, 'xxxxxxx': 1, 'x..x': 1, '.x': .8, '-': 1.2, 'xxx': .9, '..xx': .8}, stay=.7, phrase=(1, 2.2, 4.5), rest=(.4, 1.2, 2.6), swing=1.0, touch=.6, accent=2.0, span=48,
       process=("row", 0, 24), scale="Chromatic", basis="integral serialism: ordered series of pitch, duration and dynamics")
tongue("cologne", "Cologne", "Karlheinz Stockhausen", V, "Points become groups: each burst has its own speed, register and loudness.",
       mel=dict(half=.22, step=.12, third=.16, fourth=.12, tritone=.1, fifth=.1, sixth=.08, seventh=.1, persist=.5), tones={}, free=1, cells={'xxxxx': 1.2, 'xxxxxx': 1.2, 'xxxxxxx': 1.2, 'x': .6, '-': 1.6, 'xxx': .8}, stay=1.6, phrase=(1.5, 3, 7), rest=(.5, 1.4, 4), swing=1.0, touch=.75, accent=1.2, span=50,
       process=("stochastic", 1, 0), scale="Chromatic", basis="the composer's writing on group composition")

# ---------------------------------------------------------------- composers: repetition
tongue("newyork", "New York", "Steve Reich", L, "Two players, one pattern: one of them slips ahead by a sixteenth, and new tunes appear between them.",
       mel=dict(step=.42, half=.1, third=.26, fourth=.14, fifth=.08, rep=.02, persist=.44), tones={2: 2, 4: 2, 0: 1.8, 7: 2.2, 9: 2, 11: 1.4}, cells={'xxxx': 6}, stay=2.0, phrase=(16, 32, 64), rest=(0, 0, .1), swing=1.0, touch=.78, accent=.1, span=13, loop=3,
       process=("phase", 4, 2), scale="Dorian", basis="published analysis of phase process: a twelve-step pattern of few pitches, one part drifting a step at a time")
tongue("baltimore", "Baltimore", "Philip Glass", L, "A figure grows by one note, then another, then shrinks: arithmetic that turns into weather.",
       mel=dict(step=.3, half=.14, third=.34, fourth=.12, fifth=.06, rep=.04, persist=.6), tones={0: 2.6, 3: 2.2, 4: 2.2, 7: 2.6, 2: 1.4}, cells={'xxxx': 4, 'xxx': 1}, stay=2.0, phrase=(16, 32, 64), rest=(0, 0, .1), swing=1.0, touch=.95, accent=0, span=15, loop=2,
       process=("additive", 3, 8), scale="Minor", basis="published analysis of additive process: a cell of 3 to 8 notes, each length played twice")
tongue("colfax", "Colfax", "Terry Riley", L, "Small modules, each repeated until it is time to move on, a pulse above.",
       mel=dict(step=.44, half=.1, third=.26, fourth=.12, fifth=.05, rep=.06, persist=.56), tones={0: 2.2, 4: 2.4, 7: 2.4, 5: 1.4, 11: 1.3, 2: 1.4}, cells={'xxxx': 2, 'xx': 2, 'x': 1, '-': 1, 'x.xx': .8, '.xx.': .8}, stay=1.6, phrase=(16, 32, 64), rest=(0, .1, .3), swing=1.0, touch=.85, accent=0, span=14,
       process=("modules", 3, 6), scale="Major", basis="published analysis: short modules repeated freely over a common pulse")
tongue("worcester", "Worcester", "John Adams", L, "Pulsing chords that swing onto a new harmony like a gate.",
       mel=dict(step=.28, half=.08, third=.3, fourth=.16, fifth=.1, oct=.05, rep=.04, persist=.6), tones={0: 2.2, 4: 2.4, 7: 2.4, 11: 1.6, 6: 1.4, 9: 1.6}, cells={'xxxx': 3, 'x.xx': 1.2, 'xx.x': 1.2, 'xx': 1.2, '.x.x': 1}, stay=1.7, phrase=(8, 16, 32), rest=(0, .3, .8), swing=1.0, touch=.75, accent=.3, span=20, loop=5,
       dev=dict(arp=.2, repeat=.1), process=("phase", 6, 1), scale="Lydian", chord=("thirds", .3), basis="published analysis: pulse, layered cycles of unequal length, gated harmony")
tongue("bern", "Bern", "La Monte Young", N, "A fifth, held for a long time.",
       mel=dict(fourth=.4, fifth=.4, step=.2, oct=.1, persist=.4), tones={0: 4, 7: 4, 5: .6, 2: .4}, cells={'-': 12, 'x': .6}, stay=1.0, phrase=(12, 24, 48), rest=(0, .5, 2), swing=1.0, touch=1.0, accent=0, span=14,
       process=("drone", 0, 0), scale="Harmonics 8 to 15", basis="sustained just intervals, published theory of just intonation")
tongue("paide", "Paide", "Arvo Part", N, "Two voices as one: a scale that walks, and a bell that only knows three notes.",
       mel=dict(step=.86, half=.8, third=.04, rep=.02, persist=.8), tones={0: 2.6, 7: 1.8, 3: 1.8}, cells={'x': 4, '-': 3.4, 'xx': .5}, stay=1.0, phrase=(4, 7, 11), rest=(1, 2, 3), swing=1.0, touch=1.0, accent=-.3, span=14,
       process=("bells", 0, 0), scale="Minor", land=[0], basis="published theory of tintinnabuli: a stepwise voice and a triad voice bound to it")

# ---------------------------------------------------------------- composers: colour and rhythm
tongue("eisenach", "Eisenach", "Johann Sebastian Bach", T, "One line that is two: sequences falling by fifths, a bass note and a melody taking turns.",
       mel=dict(step=.52, half=.5, third=.24, fourth=.08, fifth=.05, sixth=.05, oct=.02, persist=.62), tones={0: 2.8, 4: 2.6, 3: 2.6, 7: 2.4, 11: 1.4}, cells={'xxxx': 6, 'xx': .8, 'x.xx': .5}, stay=2.0, phrase=(8, 16, 32), rest=(0, .3, .8), swing=1.0, touch=.82, accent=-.4, span=24,
       dev=dict(sequence=.4, arp=.18, turn=.1), process=("two", 2, 1), scale="Harmonic Minor", basis="counterpoint: compound melody, the sequence by falling fifths")
tongue("honfleur", "Honfleur", "Erik Satie", N, "Slow, modal, unhurried: a melody with its coat on.",
       mel=dict(step=.6, half=.5, third=.18, fourth=.1, fifth=.04, rep=.06, persist=.58), tones={0: 2.2, 4: 2, 7: 2.4, 11: 2, 2: 1.8, 9: 1.8}, cells={'x': 5, '-': 3, 'xx': .4}, stay=1.0, phrase=(6, 10, 15), rest=(2, 3, 5), swing=1.0, touch=1.0, accent=-.3, span=14,
       scale="Lydian", chord=("sevenths", .2), basis="published analysis: modal melody, unresolved sevenths, even quarters")
tongue("saintgermain", "Saint-Germain", "Claude Debussy", T, "Whole tones and pentatonics in parallel chords: harmony as weather, not grammar.",
       mel=dict(step=.6, half=.08, third=.24, fourth=.08, fifth=.04, rep=.04, persist=.72), tones={0: 1.8, 2: 1.8, 4: 1.8, 6: 1.6, 7: 1.4, 9: 1.8, 10: 1.6}, cells={'xxx': 1.8, 'x': 1.4, '-': 2, 'xx': 1.4, 'xxxxxx': .9, '.xx': .8, 'xxxx': .7}, stay=1.2, phrase=(3, 6, 12), rest=(.6, 1.4, 3), swing=1.0, touch=1.0, accent=-.4, span=26,
       dev=dict(whole=.22, penta=.2, repeat=.12, arp=.1), process=("planing", 1, 0), scale="Lydian Dominant", basis="published analysis: parallel chords, whole-tone and pentatonic fields, repeated fragments")
tongue("ciboure", "Ciboure", "Maurice Ravel", T, "Clockwork and water: ninth-chord arpeggios, a modal tune, everything exact.",
       mel=dict(step=.38, half=.12, third=.3, fourth=.12, fifth=.06, sixth=.02, persist=.72), tones={0: 2, 2: 2.2, 4: 2, 7: 2.2, 11: 1.8, 9: 1.8, 10: 1.4}, cells={'xxxxxx': 1.8, 'xxxx': 2, 'xxx': 1.2, 'xx': 1, 'x': 1, '-': 1, 'xxxxxxxx': .7}, stay=1.6, phrase=(4, 8, 14), rest=(.4, 1, 2), swing=1.0, touch=.96, accent=-.2, span=30,
       dev=dict(arp=.3, turn=.14, pairs=.12, penta=.1), process=("planing", 0, 0), scale="Dorian", basis="published analysis: added ninths, modal melody, precise ornament")
tongue("moscow", "Moscow", "Alexander Scriabin", T, "One six-note chord, turned until it glows; leaps like sparks.",
       mel=dict(step=.3, half=.14, third=.2, fourth=.14, tritone=.12, fifth=.05, sixth=.06, seventh=.05, persist=.56), tones={0: 1.8, 6: 2, 10: 2, 4: 2, 9: 1.8, 2: 1.8}, cells={'xxx': 1.4, 'x': 1, '-': 1.4, 'x..x': 1.2, 'xxxxx': 1, 'xx': 1, '.xx': .7}, stay=1.0, phrase=(2, 5, 9), rest=(.4, 1, 2.2), swing=1.0, touch=.95, accent=.4, span=34,
       dev=dict(quartal=.24, turn=.14, sequence=.16), scale="Mystic", chord=("quartal", .2), basis="published analysis: the mystic chord as scale and harmony, dotted flight figures")
tongue("oranienbaum", "Oranienbaum", "Igor Stravinsky", T, "Tiny folk cells, chopped and re-barred; the accent is never where it was.",
       mel=dict(step=.5, half=.36, third=.18, fourth=.1, fifth=.03, rep=.12, persist=.42), tones={0: 2.4, 1: 1.2, 3: 1.8, 4: 1.8, 7: 2.2, 6: 1.4}, cells={'xx': 2.4, 'xxxx': 1.6, 'x': 1.2, '.x': .8, 'xx.x': .8, 'x.xx': .8, '-': .4}, stay=1.3, phrase=(2, 4, 7), rest=(.3, .8, 1.6), swing=1.0, touch=.55, accent=1.0, span=14,
       dev=dict(repeat=.26, sequence=.12), process=("groups", 5, 1), scale="Diminished Half-Whole", basis="published analysis: octatonic cells, shifting accents, block form")
tongue("banat", "Banat", "Bela Bartok", T, "Peasant song and golden section: major against minor third, bars of 2+2+3.",
       mel=dict(step=.4, half=.34, third=.16, fourth=.12, tritone=.05, fifth=.03, rep=.08, persist=.54), tones={0: 2.6, 3: 1.8, 4: 1.8, 6: 1.6, 7: 2.2, 10: 1.6}, cells={'xx': 3, 'xxxx': 1.2, 'x': 1, '-': .6, 'xxx': .4}, stay=1.5, phrase=(3, 5, 8), rest=(.5, 1, 2), swing=1.0, touch=.68, accent=.6, span=19,
       dev=dict(sequence=.24, repeat=.12, turn=.1), process=("groups", 7, 1), scale="Lydian Dominant", basis="published analysis: axis system, Fibonacci proportion, additive metres, the acoustic scale")
tongue("avignon", "Avignon", "Olivier Messiaen", T, "Birds and stained glass: modes that cannot be moved, rhythms the same backwards.",
       mel=dict(step=.3, half=.22, third=.2, fourth=.08, tritone=.12, fifth=.04, sixth=.05, rep=.06, persist=.44), tones={0: 1.8, 4: 2, 7: 1.8, 6: 1.8, 10: 1.6, 3: 1.6}, cells={'xxxx': 1.6, 'x.xx': 1.2, 'xx.x': 1.2, 'xxx.': .9, 'x..x': 1, 'x': .8, '-': .8, 'xxxxx': .5}, stay=.9, phrase=(2, 4, 8), rest=(.5, 1.2, 2.8), swing=1.0, touch=.85, accent=.6, span=28,
       dev=dict(repeat=.18, turn=.16, zigzag=.12), process=("palindrome", 0, 0), scale="Limited Mode 3", chord=("mode", .25), basis="the composer's own treatise: modes of limited transposition, non-retrogradable rhythm, added values, birdsong")
tongue("tokyo", "Tokyo", "Toru Takemitsu", N, "A garden walked slowly: a rising three-note motif, resonance, and the space between.",
       mel=dict(step=.24, half=.3, third=.14, fourth=.22, tritone=.05, fifth=.05, sixth=.04, persist=.56), tones={0: 1.8, 1: 1.6, 6: 1.8, 7: 1.6, 3: 1.6, 9: 1.4}, cells={'-': 5, 'x': 1.8, '.xx': .8, 'xxx': .8, '.x': .8, 'xxxxx': .3}, stay=1.0, phrase=(2, 4, 7), rest=(2, 3.6, 7), swing=1.0, touch=1.0, accent=-.5, span=28,
       dev=dict(sequence=.24, quartal=.08), scale="Diminished Half-Whole", chord=("mode", .2), basis="published analysis: octatonic harmony, a semitone and a fourth as motif, ma")
tongue("transylvania", "Transylvania", "Gyorgy Ligeti", T, "Four voices, one tune, four speeds: a cloud with a melody inside it.",
       mel=dict(step=.3, half=.56, third=.08, rep=.06, persist=.5), tones={}, free=1, cells={'xxxx': 2, 'xxxxx': 1.6, 'xxxxxx': 1.6, 'xxx': 1}, stay=1.4, phrase=(12, 24, 48), rest=(0, .3, 1), swing=1.0, touch=1.0, accent=0, span=9,
       process=("cloud", 0, 0), scale="Chromatic", basis="published analysis of micropolyphony: canons too close to hear as canons")
tongue("texarkana", "Texarkana", "Conlon Nancarrow", T, "A canon at five against four: the follower starts late and arrives together.",
       mel=dict(step=.36, half=.16, third=.26, fourth=.1, fifth=.06, sixth=.03, persist=.62), tones={0: 2.4, 4: 2.2, 3: 1.4, 7: 2.4, 10: 1.6, 6: 1.1}, cells={'xx': 2, 'xxxx': 2, 'x': 1, 'x.xx': .8, '.x': .7, '-': .6, 'xxxxxx': .5}, stay=1.5, phrase=(3, 6, 12), rest=(.5, 1, 2), swing=1.0, touch=.4, accent=.4, span=20,
       dev=dict(sequence=.2, arp=.2, run=.1), process=("canon", 5, 4), basis="published analysis of the tempo canons: voices at simple ratios with a point of convergence")
tongue("braila", "Braila", "Iannis Xenakis", T, "A gas of notes: speeds and leaps drawn from laws, held in a sieve.",
       mel=dict(half=.14, step=.14, third=.16, fourth=.12, tritone=.1, fifth=.1, sixth=.1, seventh=.08, oct=.06, persist=.54), tones={}, free=1, cells={'xxxx': 1, 'xxxxx': 1, 'xxxxxx': 1, 'xxxxxxx': 1, 'x': 1}, stay=.8, phrase=(4, 9, 20), rest=(.2, .8, 2.4), swing=1.0, touch=.7, accent=.2, span=48,
       process=("stochastic", 0, 0), scale="Limited Mode 7", basis="the composer's own theory: exponential durations, random walks, sieves")

# ---------------------------------------------------------------- composers: chance and silence
tongue("stonypoint", "Stony Point", "John Cage", N, "Coins decide. Between two sounds, everything else in the room.",
       mel=dict(half=.1, step=.1, third=.12, fourth=.1, tritone=.1, fifth=.1, sixth=.12, seventh=.12, oct=.1, rep=.04, persist=.5), tones={}, free=1, cells={'-': 6, 'x': 1, '.x': .6, '..x': .4, 'xxxxx': .2}, stay=.8, phrase=(.5, 1, 3), rest=(2, 5, 11), swing=1.0, touch=.8, accent=0, span=46,
       process=("chance", 0, 0), scale="Chromatic", basis="the composer's own writing: chance operations by hexagram, durations including silence")
tongue("buffalo", "Buffalo", "Morton Feldman", N, "Very soft, very slow: almost the same thing again, with one stitch changed.",
       mel=dict(half=.4, step=.18, third=.1, sixth=.06, seventh=.2, rep=.06, persist=.42), tones={}, free=1, cells={'-': 4, 'x': 1.8, '.x': .9, 'x.x': .5}, stay=1.0, phrase=(2, 3.5, 6), rest=(1.4, 2.6, 4), swing=1.0, touch=1.0, accent=-.4, span=24, soft=.45,
       dev=dict(repeat=.1), process=("drift", 4, 0), scale="Chromatic", basis="published analysis: quiet patterns repeated with one change at a time, as in woven rugs")

ORDER = list(M) + list(H)
