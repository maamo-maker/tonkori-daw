# Instruments

Eleven instruments and one that plays them. Each is a physical idea made to sound. All but Mesonych, Chelys, Donax, Charonia and Praya are Miniatures too: the [same face](#fx-miniatures--what-they-share), the same lid, the same serial. Those five have windows of their own.

Put one on a track with {{Track > New Instrument Track...}}, or from the **+** of a MIDI track's insert slots. An instrument you pick takes the place of the one that is there. Effects go after it, and Ephemeris goes before it.

| Name | What it is |
|---|---|
| Quintile | Plucked strings over one hollow body |
| Nodaline | Bars, plates, bowls and bells, struck or bowed |
| Drumlin | Eight drums from one membrane |
| Levanter | One breath in one pipe |
| Cantoria | Up to six singers who share a chord |
| Volery | A flock of small tones |
| Mesonych | A colossal squid that is a sub bass |
| Chelys | The strings: violin, viola, cello and contrabass, one player or up to ten |
| Donax | The woodwinds, from piccolo to contrabassoon: a soloist, up to four in line, or a player for each note of a chord |
| Charonia | The brass, from piccolo trumpet to contrabass tuba, with mutes |
| Praya | An orchestra on one keyboard: strings, woodwinds and brass in thirteen sections |
| Ephemeris | Planets that play an instrument |

## Quintile

<div data-fx="inst.quintile"></div>

Plucked strings over one hollow body, with five open strings that ring in sympathy.

**How it works.** Each string is a wave that runs back and forth in a loop, a little weaker each time, and its top fades first. The pluck gives the string its first shape: near the bridge it is thin and bright, in the middle it is round and has no even harmonics. A thumb rounds the point, a nail keeps it sharp. The five open strings take their energy from the bridge. A note that shares a harmonic with one makes it ring; others hardly move it. The stage shows each string as it moves.

### Controls

```fx inst.quintile
body | Body | How much of the hollow body you hear
pluck | Pluck | From a thumb in the middle to a nail near the bridge
decay | Decay | How long a string rings
sympathy | Sympathy | How much the open strings answer
tuning | Open strings | Under the lid. Four tunings of the five-string banjo
key | Key | Under the lid. Moves the open strings up or down with your song
strum | Strum | A hand: strums the open strings, low to high, and lets them ring while you hold it
exact | Exact | Under the lid
```

### How to use it

Set Key to the song. Play single lines with Sympathy at 50, and hold Strum on the first beat of a section. Eight notes at once.

<div data-fxpresets="inst.quintile"></div>

## Nodaline

<div data-fx="inst.nodaline"></div>

Bars, plates, bowls and bells, struck or bowed.

**How it works.** A struck object moves in several ways at once, each with its own pitch. Those pitches come from its shape. Where the mallet lands decides which you hear: on a point that does not move, a mode stays silent. The material decides how they die. In wood, the high ones die fast. In bronze, they last nearly as long as the low ones. The stage shows the object bending, the still points, and a ladder of its modes.

### Controls

```fx inst.nodaline
material | Material | From wood to bronze
shape | Shape | Which object: this sets the pitches of the modes
strike | Strike | Where the mallet lands
ring | Ring | How long the note lasts
mallet | Mallet | Under the lid. From felt to steel
bowforce | Bow force | Under the lid
bow | Bow | A hand: bows every note you hold, and lets them ring when you let go
exact | Exact | Under the lid
```

### How to use it

A marimba is a tuned bar, wood, soft mallet, Ring 1 s. A singing bowl is the bowl, bronze, and Bow. The free bar is not in tune with itself, which is what makes it sound like a glockenspiel.

<div data-fxpresets="inst.nodaline"></div>

## Drumlin

<div data-fx="inst.drumlin"></div>

Eight drums from one membrane.

**How it works.** A drum skin has many modes too, at pitches that are not harmonics. In the middle of the skin you excite the low ones, near the rim the high ones. A hard hit stretches the skin, so the note starts sharp and falls. **Rattle** lays snares under the head, which buzz only while it moves enough. Notes from C1 to G1, and the same in each octave above, play drums 1 to 8. A new instance opens as a kit: a low drum, a snare, four toms, a small drum with a little rattle, and a large one.

### Controls

```fx inst.drumlin
drum | Drum | Which drum the four knobs show. Under the lid, or click a drum on the stage
size | Size | The skin's diameter, for the chosen drum. Larger is lower
bend | Bend | How far a full hit bends the pitch
rattle | Rattle | The snares
damp | Damp | How long it rings
hit | Hit point | Under the lid. From the centre to the rim
size* | Each drum's size | One for each drum, to automate
bend* | Each drum's bend | One for each drum
rattle* | Each drum's rattle | One for each drum
damp* | Each drum's ring | One for each drum
pad* | The pads | Eight hands: a firm hit on each drum
exact | Exact | Under the lid
```

### How to use it

Draw a pattern in the drum editor on notes C1 to G1. Choose each drum and tune Size until the kit sits in the song. For a kick: Size 24, Bend 4, Damp 0.4. Velocity changes the pitch as well as the level, as it does on a real drum.

<div data-fxpresets="inst.drumlin"></div>

## Levanter

<div data-fx="inst.levanter"></div>

One breath in one pipe. A reed instrument that nobody has built.

**How it works.** A reed opens and closes against the pressure that returns from the pipe. Below a certain breath there is only air. Above it the reed locks to the pipe and speaks. A straight pipe gives the odd harmonics, like a clarinet. A cone gives all of them, like a saxophone. **Bore** moves between the two. One note at a time, legato: hold one key and press another, and the pipe moves to it without a new breath.

### Controls

```fx inst.levanter
breath | Breath | How hard you blow. Follow the mark on the stage: it shows where the reed begins to speak
bite | Bite | How firmly you hold the reed. Firmer is brighter
bore | Bore | From straight to cone
bell | Bell | How much of the top leaves the pipe
glide | Glide | Under the lid. How long the pipe takes to reach the next note
air | Air | Under the lid. The sound of the breath itself
blow | Breath (hand) | A hand: blows at full breath while you hold it, on the last note played
exact | Exact | Under the lid
```

### How to use it

Automate Breath, or give it to a wheel or a breath controller with [MIDI Learn](#menu-window). A line played at a constant breath sounds like a machine; one that rises into each phrase sounds like a player.

<div data-fxpresets="inst.levanter"></div>

## Cantoria

<div data-fx="inst.cantoria"></div>

Up to six singers who share out the chord you hold.

**How it works.** Bass, baritone, tenor, countertenor, alto and soprano, each with a real range. Hold a chord and each takes a note of it that is in reach. Change the chord, and they move so that the whole choir travels the least, which is what a good arranger writes. The vowel is five resonances of the mouth and throat, from published tables. The stage shows who sings what, and the step each took.

### Controls

```fx inst.cantoria
vowel | Vowel | Passes smoothly through a, e, i, o and u
singers | Singers | From one to six
air | Air | How breathy they are
ensemble | Ensemble | How far they differ in time and pitch
glide | Glide | Under the lid. How long they take to the next note
vibrato | Vibrato | Under the lid
hum | Hum | A hand: closes every mouth while you hold it
exact | Exact | Under the lid
```

### How to use it

Play plain triads and let them do the voicing. Automate Vowel slowly. Add the Stone Church from [Space](#fx-reverb--space). Hold Hum under a verse and open it for the chorus.

<div data-fxpresets="inst.cantoria"></div>

## Volery

<div data-fx="inst.volery"></div>

A flock of small tones that gathers on the note you play.

**How it works.** Each tone is a point that flies in pitch and in stereo, by the rules used to model birds. **Pull** draws it to the note. **Scatter** keeps it away from its neighbours. **Wind** is a gust they all feel. At full Pull they land together in a unison. At none they are a cloud. One tone or sixty-four are equally loud.

### Controls

```fx inst.volery
flock | Flock | How many tones each note has
pull | Pull | From a cloud to a unison
scatter | Scatter | How much room each one wants
wind | Wind | How much they are blown about
attack | Attack | Under the lid
release | Release | Under the lid
startle | Startle | A hand: throws every flock apart. Let go and they gather again
exact | Exact | Under the lid
```

### How to use it

For strings, 24 tones, Pull 75, Attack 300 ms. For a rise, hold a note, start at Pull 0, and automate it to 100 over eight bars. For a scare, Startle.

<div data-fxpresets="inst.volery"></div>

## Mesonych

<div data-fx="inst.mesonych"></div>

A colossal squid, as a bass. It is the heaviest animal without a backbone, and has the largest eyes of any. It hangs in cold dark water and moves little. Mesonych is a bass synthesizer of the classic kind, two voices into a filter, over a sub that nothing can thin out. It plays one note at a time.

**How it works.** Each part of the sound is a part of the animal.

- **The mantle is the sub:** one pure sine, at the note or one or two octaves under it. It goes round the filter, so it stays exactly as loud whatever the filter does. It is locked to the first voice, so the two never cancel.
- **The hooks** are the sub's harmonics, from the second to the seventh. Small speakers cannot play 40 Hz, but they play these, and the ear hears the note under them. Each one turns slowly against the sub, so the colour moves and the level does not.
- **The fins are two voices.** **Wave** goes from triangle through saw and square to a thin pulse, with everything between. **Apart** is how far beside the first the second lies. **Drift** lets both wander a little.
- **The beak bites:** how hard the voices are pressed into the filter. It thickens first, then growls.
- **The eyes are the filter:** a ladder of four low-passes, 24 dB an octave. At full **Resonance** it whistles by itself, and with **Track** at 100 % it whistles in tune with the keys.
- **The arms reach out on every note:** the filter opens by up to six octaves, and closes over **Draw back**.
- **The funnel is its breath:** attack, decay, sustain and release.

**Playing it.** The key pressed last is the one that sounds. Let it go while another is held, and the note goes back to that one. Pitch bend is two semitones. The mod wheel opens the filter by up to four octaves. The sustain pedal holds.

### The animal is the window

| Take hold of | and drag up or down for |
|---|---|
| The mantle | Sub |
| The fins | Apart |
| The eyes | Cutoff |
| The lights under the eyes | Resonance |
| The arms | Reach |
| The clubs, with their hooks | Hooks |
| The beak, where the arms meet | Bite |
| The funnel under its head | Release |

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the water to turn the animal, and double-click the water to turn it back.

It is clear as glass, as the young ones are: you see the long coppery gland of its gut, its two gills, and the pen along its back. It also shows what the sound is doing:

- **Its pupils are as wide as the filter is open.** They widen with each note and close again.
- **Its arms reach out** while a key is down.
- **The crescents under its eyes** shine with the resonance, and it blushes with the bite.
- **Bands of light run along it** with the sub, and rings go out through the water.
- **Each strike** throws it back with a jet of bubbles. It hangs deeper for a deeper note.

With **Settings > Appearance > Motion** on Reduced it hangs still.

### Controls

```fx inst.mesonych
octave | It sounds | As played, or one or two octaves down
sub | Sub | How loud the sine is
under | The sub lies | At the note, or an octave or two under it
hooks | Hooks | Harmonics of the sub, for small speakers
voices | Voices | How much of the two voices goes into the filter. 0 leaves the sub alone
wave | Wave | Triangle, saw, square, thin pulse, and all between
second | Second | How loud the second voice is
interval | The second is | In unison, a fifth up, an octave up or an octave down
detune | Apart | How far beside that the second voice lies
drift | Drift | How far both wander by themselves
drive | Bite | How hard the voices are pressed into the filter
cutoff | Cutoff | Where the filter closes
resonance | Resonance | Its emphasis there, up to a whistle of its own
track | Track | How far the filter follows the keys
reach | Reach | How far each note opens the filter, up to six octaves
fall | Draw back | How long that takes to close again
attack | Attack | How long a note takes to be full
decay | Decay | How long it takes to settle at Sustain
sustain | Sustain | How loud it is while the key is held
release | Release | How long it takes to go after the key is up
glide | Glide | How long the pitch takes from one key to the next
strikes | A new note strikes | Only after a rest, so held keys glide into each other; or every time
touch | Touch | How much a soft key is softer and darker
```

### How to use it

- **Under a kick:** preset *Straight Down*, Release at 60 ms, and the bass line written between the kicks.
- **A line heard on a phone:** raise Hooks until it speaks on a small speaker, then stop. Preset *Small Speakers Too*.
- **A sliding line:** hold each key until the next is down. Preset *Rubber Line*.
- **A growl that keeps its floor:** Bite above 70 %, Resonance above 50 %. The sub does not change. Preset *Growl in the Dark*.
- **A second instrument in the filter:** full Resonance and full Track, with Voices nearly off. Preset *Whistle Over the Floor*.
- It has no latency.

<div data-fxpresets="inst.mesonych"></div>

## Chelys

<div data-fx="inst.chelys"></div>

A violin, a viola, a cello and a contrabass, one player or up to ten. *Chelys* is the Greek for the tortoise, and for the lyre made from its shell.

**How it works.** It is made of recordings, and does not play them back. From 1,193 recorded notes it knows how strong each harmonic is at every pitch on every string, soft and loud, how a bow moves and how the hair sounds on the string. A note is made from that as you play it. So a bow goes on for as long as you hold the key, a swell changes the colour and not only the level, and a slur is one bow with the finger coming down. Short notes, plucked notes and knocks are the recordings themselves.

**The instrument, and its recordings.** Four buttons at the top choose it. The app holds a small set of each, which plays at once. **Get the full violin** (or viola, cello, contrabass) fetches all of its recordings: 47, 56, 67 and 65 MB. They are checked before they are kept, and what is open takes them up as it plays. With the small set the strokes of the bow come round again sooner; the pitch, the colour and the body are the same. With **Unplugged** on nothing is fetched, and the small set plays.

**Playing it.**

- **Two keys that overlap are one bow.** Let go before the next, and the bow lifts.
- **The modulation wheel is the bow's weight and speed.** Until you move it, how hard you strike sets how loud the note is. The list under **Play** chooses one or the other for good.
- **Chords** go on neighbouring strings, and three and four notes are rolled as a bow rolls them. At most four notes sound at once, one to a string.
- **The sustain pedal** holds what sounds.

| To change | Move |
|---|---|
| Dynamics | The modulation wheel, or controller 2 |
| Slides | Controller 5 |
| Expression | Controller 11 |
| Vibrato | Controller 21 |
| Where the bow is | Controller 74 |
| The way it is played | Controller 32, a program change, or a key outside the instrument's range |

**Fifteen ways to play.** The row under the picture: Legato, Long, Marcato, Flautando, Sul ponticello, Tremolo, Trill, Harmonics, Staccato, Spiccato, Pizzicato, Snap pizzicato, Col legno, Harmonic slide and Body taps. The small letters under each name are its key. Those keys lie under the violin, the viola and the cello, and over the contrabass. They make no sound.

### The instrument is the window

Press on the fingerboard, and that string plays there. Drag along it to slide. Drag the bow towards the bridge or the board to move **Bow place**, and double-click it to put it back. What the picture shows is what the sound does: the string that plays, where the finger is, the way the bow goes.

### The room

**Reverb** is on or off. Off, you hear the instrument alone, and can put a room of your own after it. On, it is in one of four places, and four pairs of microphones hear it: **Near**, **Tree**, **Wide** and **Far**, each with its own level. The places were worked out and not recorded.

| Room | It dies away in about |
|---|---|
| Scoring stage | 2.1 s |
| Chamber hall | 1.5 s |
| Wood studio | 0.4 s |
| Stone chapel | 3.7 s |

### Controls

```fx inst.chelys
instrument | The four buttons | Violin, viola, cello or contrabass
art | The fifteen ways to play | The row under the picture
dyn | Dynamics | How loud and how bright, from ppp to fff
expr | Expression | The level alone, without a change of colour
vib | Vibrato | How far the finger sways
pos | Bow place | Towards the bridge it is thin and hard, towards the board it is soft
dynFrom | Under Play, the list | What sets the dynamics: your touch until the wheel moves, the wheel, or your touch
vibRate | Speed | How fast the vibrato is, next to what is usual
vibDelay | Onset | How long a note waits for its vibrato
slides | Slides | How readily a softly slurred note is slid to
slur | Slur | How fast the finger comes down in a slur
inton | Drift | How far from the note a finger lands before it is heard and put right
trillRate | Trill | How fast a trill is
string | Any string | The string to play on, where it has the note
trillInt | Whole step | The note a trill goes to
open | No open strings | A finger rather than an open string, where there is one
vibAuto | Swells | The vibrato is wider when a note is louder and higher up
players | Players | A soloist, or up to ten, each with an instrument and a sense of time of their own
loose | Loose | How far apart they come in
width | Width | How wide they sit
close | Near | The pair a metre from the instrument
tree | Tree | The pair over the conductor
wide | Wide | The pair far to each side
far | Far | The pair at the back of the room
reverb | Reverb | The room, on or off
room | The list beside Reverb | Which room
phrase | Phrase | How much a note swells as it begins, and eases
bite | Bite | The scratch of a bow that catches the string
attack | Attack | How fast a note speaks
press | Weight | How heavily the bow lies: more of the upper harmonics
noise | Noise | The hair on the string
bowLen | Length | How long a bow lasts before it must turn
ring | Ring | How long a string rings once the bow has left it
chord | Roll | How slowly three and four notes together are rolled
trem | Tremolo | How fast a tremolo is
tight | Tight | How much of a staccato's beginning is passed over, to be on time
bowing | Bow as needed | When the bow turns between slurred notes
tone | Tone | Darker, or brighter
size | Size | A smaller body, or a larger one
symp | Answer | How much the open strings answer the one that is played
human | Human | How much a stroke varies from the last
tune | Tuning | What A is, in hertz
transp | Transpose | In semitones
wolf | Wolf | The note the body fights
mute | Mute | A mute on the bridge
velCurve | Touch | Whether a light touch is already loud, or only a heavy one
bendRange | Bend | How far the pitch wheel goes
keys | Switches | Whether keys outside the range choose the way it is played
mpe | MPE | For a keyboard whose every finger bends on its own
```

### How to use it

- **A line that sings:** overlap the keys, and draw the swell with the modulation wheel. Presets *Singing Violin* and *Cello Cantabile*.
- **A section:** Players at 6 or more, Loose at 50 %. Presets *First Violins*, *Viola Section*, *Cello Section* and *Contrabass Section*. For divided parts, one Chelys for each.
- **Your own reverb:** Reverb off, and one room on a send for all the strings. Preset *Dry for Your Own Room*.
- **Short notes on the beat:** Tight at 100 %. Preset *Short Strokes on the Beat*.
- **Under a scene:** presets *Tension at the Bridge* and *High Glass Harmonics*.
- It has no latency. Ten players in a room are a good deal more work than one: freeze the track if the session is heavy.

The recordings are TinySOL's (Creative Commons Attribution 4.0), with short notes from three libraries given to everyone (CC0). Whose they are is in {{Help > Licences...}}.

<div data-fxpresets="inst.chelys"></div>

## Donax

<div data-fx="inst.donax"></div>

Nine woodwinds: piccolo, flute, alto flute, oboe, cor anglais, clarinet, bass clarinet, bassoon and contrabassoon. *Arundo donax* is the cane their reeds are cut from.

**How it works.** It is made as [Chelys](#fx-instruments--chelys) is: of recordings, without playing them back. From 477 recorded notes it knows how strong each harmonic is at every fingering, soft and loud, how a note begins, and how the breath sounds in the tube. A note is made from that as you play it. So a breath lasts as long as the key, a swell opens the sound and not only the level, and a slur is one breath with the fingers changing. Staccato is the recordings themselves.

**Four are recorded, five are made.** The flute, the oboe, the clarinet and the bassoon were recorded. The other five are the same tube, longer or shorter, and are fingered as the instrument they come from: an alto flute is a flute a fourth longer, a bass clarinet a clarinet twice as long. The window says which one it is.

| Instrument | Made from | It sounds from |
|---|---|---|
| Piccolo | The flute, half as long | D5 to C8 |
| Flute | Recorded | B3 to D7 |
| Alto flute | The flute, a fourth lower | G3 to G6 |
| Oboe | Recorded | A#3 to A6 |
| Cor anglais | The oboe, a fifth lower | E3 to A5 |
| Clarinet | Recorded | D3 to G6 |
| Bass clarinet | The clarinet, an octave lower | A#1 to F5 |
| Bassoon | Recorded | A#1 to D#5 |
| Contrabassoon | The bassoon, an octave lower | A#0 to A#3 |

All of them sound at the pitch you play: none is transposed.

**The recordings.** The app holds a small set of each, which plays at once. **Get the full flute** (or oboe, clarinet, bassoon) fetches all of its recordings: 33, 29, 36 and 27 MB. An instrument that is made from another takes that one's. They are checked before they are kept, and what is open takes them up as it plays. With **Unplugged** on nothing is fetched, and the small set plays.

**Playing it.**

- **Two keys that overlap are one breath.** Let go before the next, and it is tongued.
- **The modulation wheel or a breath controller is how hard you blow.** Until you move one, how hard you strike sets how loud the note is. The list under **Play** chooses one or the other for good.
- **One line, or chords.** A wind instrument plays one note at a time, and so does Donax: with two keys down it plays the last, and goes back when you let it go. Under **Players**, **A player for each note** gives every key a player of its own, up to twelve.
- **The sustain pedal** holds what sounds.

| To change | Move |
|---|---|
| Dynamics | The modulation wheel, or a breath controller (controller 2) |
| Slides | Controller 5 |
| Expression | Controller 11 |
| Vibrato | Controller 21 |
| Edge | Controller 74 |
| The way it is played | Controller 32, a program change, or a key outside the instrument's range |

**Fourteen ways to play.** The row under the picture: Legato, Long, Portato, Accent, Echo, Flutter tongue, Growl, Trill, Bisbigliando, Staccato, Double tongue, Glissando, Fall and Breath. The small letters under each name are its key. Those keys lie under the high instruments and over the low ones: the bass clarinet, the bassoon and the contrabassoon. They make no sound.

### The air in the tube

The picture shows the wave that stands in the instrument. It begins at your lips or the reed and ends at the first open hole, where the ring is. A higher note is a shorter wave. Past the end of a register the same fingering is used again and the wave has one more loop: that is the harmonic the words at the top name. A flute, an oboe and a bassoon go up by an octave there. A clarinet is closed at the reed, so it has no second harmonic to go to, and goes up by a twelfth.

Press on the tube to play the note of that hole. Press above it for the next register. Drag along it to slur.

### Controls

```fx inst.donax
instrument | The nine buttons | Which instrument
art | The fourteen ways to play | The row under the picture
dyn | Dynamics | How hard you blow, from ppp to fff
expr | Expression | The level alone, without a change of colour
vib | Vibrato | How wide it is, next to how this instrument is usually played. A clarinet has next to none
edge | Edge | The sound of a harder breath, or of a covered one, at the same loudness
dynFrom | Under Play, the list | What sets the dynamics: your touch until the wheel moves, the wheel or the breath, or your touch
vibRate | Speed | How fast the vibrato is, next to what is usual
vibDelay | Onset | How long a note waits for its vibrato
slides | Slides | How readily a softly slurred note is slid to
slur | Slur | How fast the fingers change in a slur
inton | Drift | How far from the note it begins before it is heard and put right
trillRate | Trill | How fast a trill or a bisbigliando is
trillInt | Whole step | The note a trill goes to
vibAuto | Swells | The vibrato is wider when a note is louder
players | Players | One, or up to four on every note, each with an instrument and a sense of time of their own
chords | One line | One note at a time, or a player for each note
loose | Loose | How far apart they come in
width | Width | How wide they sit
close | Near | The pair a metre from the instrument
tree | Tree | The pair over the conductor
wide | Wide | The pair far to each side
far | Far | The pair at the back of the room
reverb | Reverb | The room, on or off
room | The list beside Reverb | Which room. They are [Chelys' four](#fx-instruments--the-room)
phrase | Phrase | How much a note swells as it begins, and eases
tongue | Tongue | How hard the tongue is on the reed or the lips
attack | Attack | How fast a note speaks
breath | Breath | How much of the breath itself is heard
release | Release | How long a note takes to die when the breath stops
tight | Tight | How much of a staccato's beginning is passed over, to be on time
flutRate | Flutter | How fast the tongue flutters
tongRate | Double | How fast double tongue goes
tone | Tone | Darker, or brighter
size | Bore | A smaller instrument than this, or a larger one, at the same pitch
human | Human | How much a note varies from the last
tune | Tuning | What A is, in hertz
transp | Transpose | In semitones
velCurve | Touch | Whether a light touch is already loud, or only a heavy one
bendRange | Bend | How far the pitch wheel goes
keys | Switches | Whether keys outside the range choose the way it is played
mpe | MPE | For a keyboard whose every finger bends on its own
```

### How to use it

- **A line that breathes:** overlap the keys, draw the swell with the wheel or a breath controller, and leave a gap where a player would breathe. Presets *Flute at Noon* and *Oboe Lament*.
- **Chords:** A player for each note. Presets *Clarinets in Chords*, *Flute Choir* and *Reeds at Dawn*.
- **A wind section:** one Donax for each instrument, in the same room, each panned to its seat.
- **With the strings:** both have the same four rooms. Choose the same one in Chelys and in Donax, and they sit in one place.
- **Your own reverb:** Reverb off, and one room on a send. Preset *Dry for Your Own Room*.
- **Under a scene:** presets *Something in the Cellar* and *Under the Floorboards*.
- It has no latency.

The recordings are TinySOL's (Creative Commons Attribution 4.0), with the short notes of a library given to everyone (CC0). Whose they are is in {{Help > Licences...}}.

<div data-fxpresets="inst.donax"></div>

## Charonia

<div data-fx="inst.charonia"></div>

Seven brass instruments: piccolo trumpet, trumpet, horn, trombone, bass trombone, tuba and contrabass tuba. *Charonia* is the triton, a sea snail whose shell was the first trumpet.

**How it works.** As [Donax](#fx-instruments--donax) does: from 455 recorded notes it knows how strong each harmonic is at every pitch, soft and loud, how a note begins, and how the breath sounds. A note is made from that as you play it, so it lasts as long as the key, and a swell goes from round to brassy and not only from soft to loud. Staccato is the recordings themselves.

**Four are recorded, three are made.** The trumpet, the horn, the trombone and the tuba were recorded. The piccolo trumpet is the trumpet half as long, the bass trombone the trombone a fourth longer, and the contrabass tuba the tuba a fifth longer.

| Instrument | It sounds from |
|---|---|
| Piccolo trumpet | F#4 to A6 |
| Trumpet | F#3 to D6 |
| Horn | A#1 to F5 |
| Trombone | A#1 to C5 |
| Bass trombone | F1 to F4 |
| Tuba | F#1 to F4 |
| Contrabass tuba | B0 to A#3 |

All of them sound at the pitch you play: none is transposed.

**The recordings.** The app holds a small set of each, which plays at once. **Get the full trumpet** (or horn, trombone, tuba) fetches the rest: 28, 33, 26 and 15 MB. They are checked before they are kept. With **Unplugged** on nothing is fetched, and the small set plays.

**Playing it** is as in [Donax](#fx-instruments--donax): keys that overlap are one breath, the modulation wheel or a breath controller is how hard you blow, and **A player for each note** under **Players** makes chords. The same controllers move the same things. Edge, controller 74, is the brassy tear of a loud note, or a covered sound, at the same loudness.

**Fourteen ways to play.** Legato, Long, Portato, Marcato, Fortepiano, Swell, Flutter tongue, Growl, Lip trill, Staccato, Double tongue, Glissando, Rip and Fall. **Fortepiano** is struck and at once soft. **Swell** grows from nothing to loud in the time you set. **Rip** tears up through the tube's harmonics to the note. Their keys lie under the trumpets and over the others.

**Mutes.** The second list under **Play**: a straight mute, a harmon mute, or stopped, which is a horn player's hand closing the bell. They go in and out while a note sounds.

### Lips, valves and slide

A brass instrument has no holes. The tube sounds a row of harmonics, and the lips choose one of them. The valves or the slide make the whole tube longer, to reach the notes in between. The picture shows both. The wave has a loop for each harmonic, the valves that are down are lit, and a trombone's slide is where a player would have it. The words at the top say it: *5th harmonic, valve 1*.

Press on the picture to play. Higher up is a higher harmonic. Further right is more valves, or a longer slide. Drag to go from note to note. On a trombone, drag to the side and the note slides with you.

### Controls

```fx inst.charonia
instrument | The seven buttons | Which instrument
art | The fourteen ways to play | The row under the picture
dyn | Dynamics | How hard you blow, from ppp to fff
expr | Expression | The level alone, without a change of colour
vib | Vibrato | How wide it is, next to how this instrument is usually played. Brass has little
edge | Edge | The brassy sound of a harder breath, or a covered one, at the same loudness
dynFrom | Under Play, the first list | What sets the dynamics: your touch until the wheel moves, the wheel or the breath, or your touch
mute | Under Play, the second list | Open, a straight mute, a harmon mute, or stopped
vibRate | Speed | How fast the vibrato is, next to what is usual
vibDelay | Onset | How long a note waits for its vibrato
slides | Slides | How readily a softly slurred note is slid to
slur | Slur | How fast a slur is
inton | Drift | How far from the note it begins before it is heard and put right
trillRate | Trill | How fast a lip trill is
trillInt | Whole step | The note a trill goes to
vibAuto | Swells | The vibrato is wider when a note is louder
players | Players | One, or up to four on every note, each with an instrument and a sense of time of their own
chords | One line | One note at a time, or a player for each note
loose | Loose | How far apart they come in
width | Width | How wide they sit
close | Near | The pair a metre from the instrument
tree | Tree | The pair over the conductor
wide | Wide | The pair far to each side
far | Far | The pair at the back of the room
reverb | Reverb | The room, on or off
room | The list beside Reverb | Which room. They are [Chelys' four](#fx-instruments--the-room)
phrase | Phrase | How much a note swells as it begins, and eases
swell | Swell | How long a Swell takes from soft to loud
tongue | Tongue | How hard the tongue is on the lips
attack | Attack | How fast a note speaks
breath | Breath | How much of the breath itself is heard
release | Release | How long a note takes to die when the breath stops
tight | Tight | How much of a staccato's beginning is passed over, to be on time
flutRate | Flutter | How fast the tongue flutters
tongRate | Double | How fast double tongue goes
tone | Tone | Darker, or brighter
size | Bore | A smaller instrument than this, or a larger one, at the same pitch
human | Human | How much a note varies from the last
tune | Tuning | What A is, in hertz
transp | Transpose | In semitones
velCurve | Touch | Whether a light touch is already loud, or only a heavy one
bendRange | Bend | How far the pitch wheel goes
keys | Switches | Whether keys outside the range choose the way it is played
mpe | MPE | For a keyboard whose every finger bends on its own
```

### How to use it

- **The big tune:** four horns on one line, the wheel high. Preset *Four Horns As One*.
- **Chords:** A player for each note. Presets *Horns in Chords*, *Trombone Chorale* and *Trumpets in Chords*.
- **Into a downbeat:** the Swell, set to the time there is until it. Preset *Swell to the Downbeat*.
- **Small and close:** a harmon mute, the Near pair up, the Breath up. Preset *After Hours, Harmon*.
- **With the strings and the woodwinds:** all three have the same four rooms. Choose the same one in each, turn **Near** down and **Far** up for the brass, and it sits behind them.
- It has no latency.

The recordings are TinySOL's (Creative Commons Attribution 4.0), with the short notes and the mutes of a library given to everyone (CC0). Whose they are is in {{Help > Licences...}}.

<div data-fxpresets="inst.charonia"></div>

## Praya

<div data-fx="inst.praya"></div>

An orchestra on one keyboard: thirteen sections, from the first violins to the tuba, each in its seat. *Praya* is a siphonophore of the deep sea, longer than a whale: a colony in which each body does one thing, and together they swim as one.

**How it works.** The players are [Chelys](#fx-instruments--chelys)', [Donax](#fx-instruments--donax)' and [Charonia](#fx-instruments--charonia)'s. Praya seats them, deals your keys out among them, and lets each come in when he does. It has no recordings of its own: when you have fetched the full violin, trumpet or any other in those three, Praya plays it too. The words at the top right say what it plays.

**How many.** **Chamber** is 17 players, **Studio** 31 and **Symphony** 45. More players are a thicker sound and not a louder one, and they cost more of the Mac.

**Who plays what.** The list beside them has two ways:

- **Divided, top to bottom:** a chord is dealt out. The strings share its notes, and so do the woodwinds and the brass: violins and flutes on the top, cellos, bassoons and trombones at the bottom, and the basses and the tuba an octave under. Play chords of three to seven notes.
- **All play what they reach:** every key goes to everyone who has it. Play one line, or two.

Keys that overlap are slurred: whoever had the note you let go of takes the new one. The pedal holds.

**The stage** shows who is there and who is playing, and lights the keys they have. Click a section to send it out or call it back. Its name in the row below does the same, and a section that is out costs nothing.

**Ten ways to play.** Legato, Long, Marcato, Hushed, Tremolo, Trill, Staccato, Pizzicato, Fortepiano and Swell, by their buttons, the keys from C0 to A0, controller 32 or a program change. Each family does what it can: in Pizzicato the winds play short, in Tremolo the woodwinds flutter and the brass holds.

### Controls

```fx inst.praya
art | The ten ways to play | The row under the keyboard
dyn | Dynamics | How loud, from ppp to fff. The wheel (controller 1) or a breath controller (2) moves it
expr | Expression | The level alone, without a change of colour
vib | Vibrato | How wide it is, next to how these instruments are usually played
dynFrom | The list under Play | What sets the dynamics: your touch until the wheel moves, the wheel or the breath, or your touch
deal | The list beside the sizes | Who plays what: a chord dealt out, or everyone on every key
size | Chamber, Studio, Symphony | How many players
loose | Loose | How far apart they come in
phrase | Phrase | How much a note swells as it begins, and eases
attack | Attack | How fast a note speaks
tight | Tight | How much of a short note's beginning is passed over, to be on time
swell | Swell | How long a Swell takes from soft to loud
human | Human | How much a note varies from the last
width | Width | How wide they sit
depth | Depth | How much further off the winds and the brass are
tone | Tone | Darker, or brighter, all of them
reverb | Reverb | The room, on or off
room | The list beside Reverb | Which room. They are [Chelys' four](#fx-instruments--the-room)
close | Near | The pair a metre away
tree | Tree | The pair over the conductor
wide | Wide | The pair far to each side
far | Far | The pair at the back of the room
tune | Tuning | What A is, in hertz
transp | Transpose | In semitones
velCurve | Touch | Whether a light touch is already loud, or only a heavy one
bendRange | Bend | How far the pitch wheel goes
keys | Switches | Whether the keys from C0 to A0 choose the way it is played
s1.on | Violins I | This section, there or sent out
s1.lvl | Violins I, Level | Louder or softer than its place in the orchestra
s1.oct | Violins I, the list under it | An octave under what you play, at pitch, or an octave over
s2.on | Violins II | This section, there or sent out
s2.lvl | Violins II, Level | Louder or softer than its place in the orchestra
s2.oct | Violins II, the list under it | An octave under what you play, at pitch, or an octave over
s3.on | Violas | This section, there or sent out
s3.lvl | Violas, Level | Louder or softer than its place in the orchestra
s3.oct | Violas, the list under it | An octave under what you play, at pitch, or an octave over
s4.on | Cellos | This section, there or sent out
s4.lvl | Cellos, Level | Louder or softer than its place in the orchestra
s4.oct | Cellos, the list under it | An octave under what you play, at pitch, or an octave over
s5.on | Basses | This section, there or sent out
s5.lvl | Basses, Level | Louder or softer than its place in the orchestra
s5.oct | Basses, the list under it | An octave under what you play, at pitch, or an octave over
s6.on | Flutes | This section, there or sent out
s6.lvl | Flutes, Level | Louder or softer than its place in the orchestra
s6.oct | Flutes, the list under it | An octave under what you play, at pitch, or an octave over
s7.on | Oboes | This section, there or sent out
s7.lvl | Oboes, Level | Louder or softer than its place in the orchestra
s7.oct | Oboes, the list under it | An octave under what you play, at pitch, or an octave over
s8.on | Clarinets | This section, there or sent out
s8.lvl | Clarinets, Level | Louder or softer than its place in the orchestra
s8.oct | Clarinets, the list under it | An octave under what you play, at pitch, or an octave over
s9.on | Bassoons | This section, there or sent out
s9.lvl | Bassoons, Level | Louder or softer than its place in the orchestra
s9.oct | Bassoons, the list under it | An octave under what you play, at pitch, or an octave over
s10.on | Trumpets | This section, there or sent out
s10.lvl | Trumpets, Level | Louder or softer than its place in the orchestra
s10.oct | Trumpets, the list under it | An octave under what you play, at pitch, or an octave over
s11.on | Horns | This section, there or sent out
s11.lvl | Horns, Level | Louder or softer than its place in the orchestra
s11.oct | Horns, the list under it | An octave under what you play, at pitch, or an octave over
s12.on | Trombones | This section, there or sent out
s12.lvl | Trombones, Level | Louder or softer than its place in the orchestra
s12.oct | Trombones, the list under it | An octave under what you play, at pitch, or an octave over
s13.on | Tuba | This section, there or sent out
s13.lvl | Tuba, Level | Louder or softer than its place in the orchestra
s13.oct | Tuba, the list under it | An octave under what you play, at pitch, or an octave over
```

### How to use it

- **To sketch:** *Everyone*, chords in both hands, and the wheel. It opens from a whisper to the full brass.
- **Strings under a song:** *Strings Only* or *Serenade for Few*, with the wheel low.
- **A tune in octaves:** **All play what they reach**, and the octave of a section in the list under its level. Preset *Octaves for the Big Tune*.
- **Into a cut:** the Swell, set to the time there is until it. Preset *Something Is Coming*.
- **On the grid:** Staccato or Pizzicato, **Tight** at 100 and **Loose** at 20 or less.
- **To write it out properly:** put Chelys, Donax and Charonia on tracks of their own, in the same room. A player's own line is better in an instrument of his own.
- Nobody is exactly on the beat, as in any orchestra. It has no latency, and a symphony orchestra is heavy: make the buffer larger, or freeze the track.

There are no drums in it yet. Whose the recordings are is in {{Help > Licences...}}.

<div data-fxpresets="inst.praya"></div>

## Ephemeris

<div data-fx="note.ephemeris"></div>

Planets circle, and a note sounds each time one crosses a line. It makes no sound of its own: put it before an instrument on the same track, and it plays it.

**How it works.** Each key you hold becomes a planet, the lowest on the inside. They move as planets do: on ellipses, fast near the sun and slow far from it. Lines go out from the sun, and a planet that crosses one plays its note. Because the periods are related but not equal, the pattern shifts and comes back. The timing is exact to the sample, and follows the tempo.

### Controls

```fx note.ephemeris
year | Year | The inner planet's time around the sun, in bars
spacing | Spacing | How much longer each next planet takes. At 0 they move together
ecc | Eccentricity | 0 is a circle, with even notes. Higher bunches them
lines | Lines | How many lines there are to cross
length | Length | Under the lid. How long each note is held
near | Near and far | Under the lid. How much louder a note is near the sun
hold | Hold | A hand: keeps the planets circling after you lift the keys
exact | Exact | Under the lid. Every planet starts at the point nearest the sun
```

### How to use it

1. Insert Ephemeris, then Quintile or Nodaline after it.
2. Hold a chord of three or four notes. Year 1, Lines 4, Spacing 0.5, Eccentricity 0.3.
3. Turn Spacing to 1: the second planet takes two bars, the third three. The pattern repeats after six.
4. Hold the Hold hand, let go of the keys, and play over it.

<div data-fxpresets="note.ephemeris"></div>
