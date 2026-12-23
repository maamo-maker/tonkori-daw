# Instruments

Six instruments and one that plays them. Each is a physical idea made to sound. They are Miniatures too: the [same face](#fx-miniatures--what-they-share), the same lid, the same serial. 

Put one on a track with {{Track > New Instrument Track...}}, or from the **+** of a MIDI track's insert slots. An instrument you pick takes the place of the one that is there. Effects go after it, and Ephemeris goes before it.

| Name | What it is |
|---|---|
| Quintile | Plucked strings over one hollow body |
| Nodaline | Bars, plates, bowls and bells, struck or bowed |
| Drumlin | Eight drums from one membrane |
| Levanter | One breath in one pipe |
| Cantoria | Up to six singers who share a chord |
| Volery | A flock of small tones |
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
