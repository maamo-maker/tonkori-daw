# Nomos and Yenisei

Nomos writes lines. Yenisei sings them. Nomos goes before an instrument and plays it; Yenisei is an instrument, and Yenisei Mouth is the same mouth for any sound.

| Name | What it is | Where it goes |
|---|---|---|
| Nomos | The shape of a wave becomes a melody, spoken in the language of a musician | Before an instrument |
| Yenisei | A throat singer: one low note, and a melody made of its overtones | On an instrument track |
| Yenisei Mouth | Your sound through a throat singer's mouth | On any track |

## Nomos

<div data-fx="note.nomos"></div>

A playhead crosses a wave. Where the wave is high, the note is high. That is the tune. Over it, a **tongue** can speak: the way a musician chooses intervals, places rhythms and breathes. The wave then says only where the line is going.

A Greek *nomos* was both a law and a melody.

**How to read the window.** At the top is the wave, with a dot for every note it makes, and the card of the tongue. Under them is the line: the whole chapter, as it will be played. The wave's own notes are in ink, the tongue's in colour. What is drawn is exactly what sounds.

### The first minute

1. Make an instrument track with {{Track > New Instrument Track...}} and put an instrument on it.
2. Put Nomos before the instrument, from the **+** of an insert slot. Press Play.
3. You hear the wave ask and the tongue answer. Turn **Speak** to 0: the wave alone. Turn it to 100: the tongue has every phrase.
4. Click the tongue's name and choose another. The search knows them by the musician's name too.
5. Turn **Take** for other notes in the same language. When you like a line, **Write to Track** keeps it as a MIDI clip.

### The wave

```fx note.nomos
wave | Wave | 120 of them in ten families, and your own. Click the name, or step with the arrows
frame | Frame | Where in the wave's table to read. The faint lines are the shapes it can turn into
cycle | Cycle | How long the playhead takes to cross the wave once
nudgeX | Across | Starts the tune from another place in the wave. You can drag the picture
nudgeY | Up | Moves the whole tune up or down in its range. Double-click the picture to put both back
```

**Import...** takes a wavetable of your own: a WAV of 2,048-sample cycles, as wavetable synthesizers write them, or one single cycle. You can also drop it on the window. It is kept in the session.

### The four sequencers

Each goes round on its own, so four different lengths take a long time to meet again.

```fx note.nomos
gate | Gate steps | Which steps sound. Click or drag across them
gateSteps | Gate length in steps | How many before it starts again: drag the number
gateRate | Gate rate | How long each step is
tie | Tie steps | A tied step runs into the next note. With a synth set to legato, that is a slide
tieSteps | Tie length in steps | As for the Gate
tieRate | Tie rate | As for the Gate
f* | Frame steps | How far each step moves the Frame. Draw them
frameSteps | Frame length in steps | As for the Gate
frameRate | Frame rate | As for the Gate
frameSmooth | Smooth | Glides from each step to the next
m* | Mod steps | A height for each step
modSteps | Mod length in steps | As for the Gate
modRate | Mod rate | As for the Gate
modTo | Mod to | What the heights are: velocity, the odds that the note is played, or its length
```

**Clear** empties a sequencer. Click it again and what it held comes back.

### Play

```fx note.nomos
vel | Velocity | How hard each note is. Grey while Mod is sent there
len | Gate length | How much of its step each note lasts. Grey while Mod is sent there
swing | Swing | Pushes every second step later. A tongue brings its own swing
form | Form | How long a chapter is
again | Again | How many times a chapter is played before a new one is made
run | Run | Plays while the transport is stopped
```

### The quantizer

```fx note.nomos
root | Root | The root of the scale
scale | Scale | 68 of them. A raga has its own way up and its own way down
octave | Octave | Moves what is played by octaves
low | Lowest | The bottom of the wave is this note
high | Highest | The top of the wave is this note
input | MIDI in | See below
```

**MIDI in** says what the notes that arrive on the track do:

- **Pass through:** they go on to the instrument with the line.
- **Transpose before:** the last key held moves the line, measured from middle C, and it stays in the scale.
- **Transpose after:** the same, with the shape of the tune kept exactly.
- **Memory keys:** middle C and the fifteen keys above it play the memory keys.
- **Quantizer:** the keys you hold are the only notes there are. Let go and it is silent. Put your chords in a clip and the line follows them.

### The tongue

There are 99. 43 are improvisers measured from transcribed solos: how often each one goes from this interval to that, sits on this degree of a chord, plays this rhythm, and how long they wait. The others, pianists, guitarists, composers and traditions, are written by hand. Each is named for a place in its story. The bars on the card are its fingerprint: how often it falls or rises by each interval.

```fx note.nomos
tongue | Tongue | Whose language is spoken
tongueB | Second tongue | One to mix with it
blend | Blend | How much of the second is in the first
speak | Speak | How many phrases are the tongue's
follow | Follow | How closely the line goes where the wave points
outside | Outside | How far from the scale. At 0 it never leaves it, 50 is as its player did, 100 goes further
breath | Breath | How long it rests between phrases. 100 is as its player did
bend | Bend | Slides, blue notes and tunings off the piano's. One voice while it is up. The instrument needs a bend range of two semitones
take | Take | Another take: the same language, other notes
pace | Pace | With the tempo, it plays twice the notes when your tempo is well under its player's. Or as played, half or double
process | Process | What a composer does with a line, from the first tongue, the second, or not at all
ownScale | Its own scale | A raga, a mode or twelve tones brings its own scale, on your root
voices | All voices | The voices a process adds. Off for an instrument that plays one note at a time
```

A composer's tongue does something to the whole line:

| Tongue | What it does |
|---|---|
| New York | Two players of one pattern. The second slips ahead by a sixteenth every four times round |
| Baltimore | A figure of three notes grows by one to eight, and shrinks again |
| Leopoldstadt, Carinthia, Mittersill | Rows of twelve notes, none before its turn. A new row for every Take |
| Paide | A voice that walks the scale, and one that knows only three notes |
| Texarkana | A canon at five against four that begins apart and ends together |
| Avignon | Rhythms that are the same backwards |
| Ubud | Two halves of one melody, interlocked |
| Transylvania | One line at four speeds at once |
| Varanasi, Chennai | A raga, and a phrase three times over that lands on the downbeat |

### Keep, change, write

- **Memory keys.** Click an empty one to keep everything as it is. Click a full one to go back to it. Right-click to replace, copy or clear.
- **Padlocks.** A locked section stays as it is while presets, memory keys, Dice and Mutate change the rest.
- **Dice** changes everything but your key and register. **Mutate** changes a little.
- **Write to Track** puts the chapter on a new track as a MIDI clip, with a copy of the instrument. The track is muted, since Nomos is still playing the same line. To take over from it, bypass Nomos and unmute the track.

<div data-fxpresets="note.nomos"></div>

## Yenisei

<div data-fx="inst.yenisei"></div>

In Tuva a singer holds one low note and sings a melody over it, alone. The melody is made of the note's own overtones. The tongue brings two resonances of the mouth together into one, so narrow that a single harmonic stands out as a whistle.

**How it works.** The picture shows the note's harmonics, one to seventeen, and the mouth over them as a line. The tall one is the one that sings. On the right is the song so far. Its notes are those of the harmonic series, so they are not quite the piano's: the 13th falls halfway between the flat sixth and the sixth.

### Controls

```fx inst.yenisei
song | Song | What sings: a wave, step by step; the keys above the lowest; or the Overtone knob
wave | Wave | The wave whose height picks the overtone. The same 120 as Nomos'
frame | Frame | Where in the wave's table to read
step | Step | How often the overtone may change
cycle | Cycle | How long the wave takes to go round
ladder | Ladder | The harmonics a melody may use. 7 and 11 are left out, as singers do, unless you ask for them all
overtone | Overtone | By hand: whole numbers are in tune, between them is the slide
glide | Glide | How long the tongue takes from one to the next
style | Style | See below
focus | Focus | Up, it whistles. Down, it is a vowel
balance | Balance | The drone against the song
growl | Growl | An octave under, as if a second pair of folds were beating
shake | Shake | Shakes the song to the next overtone and back
drone | Drone | Where the drone's octave begins. The lowest key held is sung in it
hold | Hold the drone | The drone stays on Drone's note, and every key is a note of the song
singers | Singers | One, two or three, a little apart
attack | Attack | How the voice begins
release | Release | How it ends
breath | Breath | Air in the voice
```

| Style | What it is |
|---|---|
| Khoomei | Soft, the drone and the song even |
| Sygyt | A clear whistle over a quiet drone |
| Kargyraa | An octave under the note, open vowels |
| Borbangnadyr | Never quite at rest, like water over stones |
| Ezengileer | A gallop, in time with the session |

### How to use it

1. Put it on an instrument track and hold one low key. The wave sings over it.
2. Set Song to **The notes**. Hold the low key and play above it: each key asks for the nearest overtone, whatever its octave.
3. Put Nomos before it on the preset **Overtone Song**, or add the factory chain **Overtones on the Steppe**. Press Play.

<div data-fxpresets="inst.yenisei"></div>

## Yenisei Mouth

<div data-fx="fx.yenisei"></div>

The same mouth, with your sound where the voice was. It picks one overtone after another out of whatever goes in. Give it something with many harmonics: a distorted guitar, a saw bass, a wide pad, a loop.

Set **Drone** to the note your sound is on: its overtones are the ones that are picked. Send MIDI to the track and set Song to **The notes**, and your keys choose them.

**Nomos on audio.** Nomos writes notes, so it needs something after it that plays them. On an audio track that can be Yenisei Mouth: put Nomos before it, set Song to The notes and Drone to your recording's note, and Nomos's line is sung through the recording. To follow a recording's chords instead, use {{Clip > Convert to MIDI > Convert Harmony to MIDI}}, put Nomos on the new track and set **MIDI in** to Quantizer.

### Controls

```fx fx.yenisei
song | Song | What sings: a wave, step by step; notes sent to it; or the Overtone knob
wave | Wave | The wave whose height picks the overtone
frame | Frame | Where in the wave's table to read
step | Step | How often the overtone may change
cycle | Cycle | How long the wave takes to go round
ladder | Ladder | The harmonics a melody may use
overtone | Overtone | By hand. Automate it for a filter that clicks into tune
glide | Glide | How long it takes from one to the next
style | Style | As for Yenisei
focus | Focus | Up, it whistles. Down, it is a vowel
balance | Balance | The sound's low end against the song
growl | Growl | An octave under your sound
shake | Shake | Shakes the song to the next overtone and back
drone | Drone | Your sound's own note
hold | Hold the drone | On, notes sent to it are only the song. Off, the lowest one moves the drone
```

<div data-fxpresets="fx.yenisei"></div>
