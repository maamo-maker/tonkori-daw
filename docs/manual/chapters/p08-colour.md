# Microphones and colour

Eight plug-ins that change what a sound is made of. Lapidary changes the microphone. Triple Point changes the temperature. Then come five animals: Milnesium stops a sound and brings it back, Pallium turns it inside out, Sepia hides it, Pompilius gives it a room to live in, and Eledone shares it out among eight arms. The last is no animal but where they live: Rumbling in the Benthos, a piece of sea bed that answers.

## Lapidary

<div data-fx="fx.lapidary"></div>

A collection of sixteen microphones and a flat reference. Each is rebuilt from what its maker published, under a name of its own, and photographed in Tonkori's own body.

**How it works.** A microphone is more than a frequency curve. Lapidary rebuilds five things:

- **The response** on axis, read from the published curve.
- **The pattern**, and how it narrows as the pitch rises, calculated from the size of the capsule, or read from the sheet where it prints the sides and the back.
- **Proximity:** a directional microphone gains bass as you come closer.
- **The electronics:** tube, FET, transformer or moving coil, each with its own distortion as it nears its limit. They run at four times the sample rate.
- **Self-noise**, at the published figure, if you want it.

The window has the microphone's portrait, its polar pattern with the source on it, the response as you have set it, and a lit display that says what it is doing. **Drag the source** around the microphone: round for the angle, in and out for the distance.

<figure class="wide" data-img="img/lapidary-portraits.jpg"><figcaption>The collection, as the plug-in shows it.</figcaption></figure>

### The collection

| Name | Kind | Character |
|---|---|---|
| Reference | Measurement | Flat and omnidirectional. The sound as it arrives |
| Moonstone | Large tube, transformer | Full-bodied, with an open top and presence |
| Carnelian | Large tube | Full-bodied and rounded |
| Jade | Large FET | Detailed and balanced, with a focused middle |
| Hematite | Large FET, transformer | Rich low end, smooth highs. Drums and amplifiers |
| Onyx | Large FET | As Hematite, with a lifted top |
| Citrine | Large FET, short body | Forward middle, controlled highs: a classic voicing |
| Topaz | Small tube, three heads | Detailed and open, with smooth highs |
| Beryl | Small FET, three heads | Natural and precise |
| Zircon | Small FET | Focused, with fast transients |
| Slate | Dynamic | A broadcast voice, with little of the room |
| Amber | Large tube, cooled body | Warm and rich, with a lifted, extended top. Cardioid or omni |
| Obsidian | Ribbon | Flat and smooth from 30 Hz to 15 kHz, the same behind as in front |
| Basalt | Dynamic, two switches | Warm up close. Bass roll-off and presence boost |
| Granite | Dynamic | Lifted presence and a tight low end. Drums, amplifiers, stage voices |
| Galena | Pressure dynamic | Non-directional: a 1930s broadcast voice, 60 Hz to 10 kHz |
| Graphite | Large FET, low cuts | Even and full range, with three low cuts for close work |

### Controls

```fx fx.lapidary
mic | Microphone | Which one. The menu groups them by kind
pattern | Pattern | The ones this microphone has. The others are not offered
angle | Angle | Where the source is: 0° in front, 90° at the side, 180° behind
dist | Distance | From 2 cm to 3 m. Closer means more bass, except with an omni
with | Recorded with | The microphone you really used. Its curve is taken out first, so the new one is not added on top of it. Leave it at Reference if you do not know
spl | Level at the capsule | How loud full scale was in front of the microphone. Higher drives the electronics harder
elec | Electronics | Switches the circuit's distortion in or out
noise | Self-noise | Adds the microphone's own noise
voicing | Switch | The microphone's own switch, where it has one: a low cut or a presence boost, with the names on its sheet
```

A control that does nothing with the chosen microphone is dimmed.

### How to use it

1. Record with the flattest microphone you own, or an omni measurement one.
2. Set Recorded with to it, if it is in the list.
3. Choose a microphone and drag the source: 20 cm and 0° for a voice, 5 cm and 30° for an amplifier.
4. Compare with Reference at the same distance.

It cannot give back what your microphone never heard: the room, the reflections and the noise in your recording stay. For the preamp after the microphone, add [Propylaea](#fx-strips--propylaea).

<div data-fxpresets="fx.lapidary"></div>

## Triple Point

<div data-fx="fx.kelvin"></div>

One temperature, from absolute zero to a million kelvin, applied to sound. Its full name is *Triple Point of specially prepared ocean water*. Sessions made when it was called Kelvin open as they were.

**How it works.** You turn one scale. Everything else follows from the physics it borrows.

| Region | Temperature | What you hear |
|---|---|---|
| Absolute zero | 0 K | All motion stops. The last 2.5 seconds hold for ever, as a frozen loop |
| Solid | to 273.15 K | Ice rings, as a bar of it would. Echoes stretch and sustain, the image narrows, the top darkens |
| Liquid | to 373.15 K | From 273.15 to 293.15 K nothing is changed, bit for bit. Above, a slow drift and a little space |
| Gas | to 10,000 K | Drift, width and a diffuse room grow. The sound brightens, then saturates |
| Plasma | to 100,000 K | The wave folds, ring sidebands appear, the room crackles |
| Corona | to 1,000,000 K | The bit depth falls toward 4 bits. The spectrum opens |

The window shows the scale in the colours of a heated body, the spectrum of what comes out, and a dashed curve of the light a body gives at that temperature, placed in the audio band. At 273.16 K, where ice, water and vapour are in balance, the three lines of its emblem meet.

### Controls

```fx fx.kelvin
temp | Temperature | The whole instrument. Drag the scale, scroll, use the arrow keys, or type an exact value. Double-click for room temperature
noise | Thermal noise | A hiss that grows with the temperature, as it does in any resistor
mix | Mix | Dry against changed
auto | Auto-gain | Keeps the level even as the temperature moves
```

Buttons under the scale jump to landmarks. Near one, the pointer lands on it exactly.

### How to use it

- **A voice that thaws:** automate from 40 K to 293 K over eight bars.
- **Warmth on a synth:** 600 K, mix 40%.
- **Hold the last chord:** automate to 0 K on the chord, and back to 293.15 K when the next section starts.
- **Destroy a drum fill:** 200,000 K for one bar.

<div data-fxpresets="fx.kelvin"></div>

## Milnesium

<div data-fx="fx.milnesium"></div>

A tardigrade, as sound. When its world dries, the animal pulls in its legs, gives up nearly all its water and stops. One drop, and it goes on from where it was. Milnesium does the same to what passes through it: the sound dries, time stops on one moment, and a drop of water lets it carry on.

**How it works.** Everything that comes in is remembered. What you hear is a place in that memory, so time can slow, stop and hurry without the pitch changing.

- **Water** is the main control. As it falls, fewer partials are kept, the strongest first, and the sound draws in to the middle. Time still runs. At 10 % and under it falls asleep: over **Drying** time slows to a stop, and one moment is held for as long as you like.
- **Reviving** is how long it takes to come back, from 50 ms to 5 minutes. Then it goes on in one of three ways: **Where it stopped**, and late from there on. **There, and hurries**: it makes up the lost time at up to one and a half times the speed, at its own pitch, until it is back in the present. Or **In the present**, as if it had never slept.
- It keeps what came after the place where it stopped, up to 20 seconds of it, and it never writes over that place. After a longer sleep it still goes on from there.
- **Dry spells** put it to sleep by itself: the last part of every beat, bar or bars.
- **Its walk.** Asleep, it can walk. Eight legs each hold a moment of their own from the stretch before it stopped, and they step in the animal's order: a wave from back to front, left and right in turn, six footfalls to a round. They go at their own pace or with a footfall to each note. A faster walk shortens the time on the ground and never the step, as in the animal.
- **Ground** is what it walks on. Hard ground gives short separate grains. Soft ground runs them together into one sound.
- **Radiation** pits the sound: holes, and scraps of what was heard a moment before, some of them backwards. **Shield** keeps the attacks as they were.

Full of water, with no radiation, what leaves is exactly what came in.

### The animal is the window

The window is a tardigrade in three dimensions, in its drop of water on the moss. Each group of controls has a line to the part of the body it belongs to. You can also take hold of the body itself.

| Take hold of | and drag up or down for |
|---|---|
| The body | Water |
| The head | Present |
| The mouth | Partials |
| The legs | Pace |
| The claws | Ground |

Two things stand beside it. **The drop** wakes it, and **the sun** dries it. Click one, or carry it over the animal.

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the moss to turn the animal, and double-click the moss to turn it back.

It also shows what the sound is doing:

- **It walks at the pace of time**: slower as time slows, quicker when it hurries.
- **Dried, it draws in** to a small barrel and shuts its eyes, and the drop round it sinks to a puddle.
- **Walking in its sleep**, each foot falls when you hear it.
- **Its belly glows** with what is heard.
- **Heavy-eyed by its puddle**, its water is out but nothing has played yet. It waits, and holds the first sound it hears.
- **Each hit of the radiation** is a spark on its skin.
- The line under the sun says how it is: awake, asleep and for how long, or how far behind the present it is.

Look through its skin and you see what is inside it: golden cells of stored food, the green of its last meal, the round of its throat.

Awake, it looks at the pointer. With **Settings > Appearance > Motion** on Reduced it stands still. When you turn it, the picture follows your hand quickly and roughly; let go, and it is drawn again in full detail over the next few seconds.

### Controls

```fx fx.milnesium
water | Water | How much is left. Less keeps fewer partials; at 10 % and under it sleeps and time stops
dry | Drying | How long time takes to stop
revive | Reviving | How long it takes to run again, 50 ms to 5 minutes
wake | It wakes | Where it stopped, and late from there; there, and hurrying after the present; or in the present
spell | Dry spells | By hand, or the last part of every beat, 2 beats, bar, 2 bars or 4 bars
spellPart | Dry part | How much of each of them it sleeps
partials | Partials | How many partials the driest sound keeps: 1 is a pure tone, 400 is nearly everything
present | Present | How much of what plays now is let through while it sleeps
steps | Walk | Stands still, walks at its own pace, or a footfall to each note of the song
pace | Pace | Footfalls a second, at its own pace
stride | Stride | How far back the legs reach into what it heard before it stopped
ground | Softness | Hard: separate grains. Soft: one unbroken sound
radiation | Radiation | How often the sound is hit
shield | Shield | How long after each attack nothing may hit it, and how much of an attack passes while it is drying
```

### How to use it

- **Stop on a chord and come back:** draw Water down to 5 % on its automation lane, and up again where the song goes on. Set it to wake *In the present* if the song must not run late.
- **A loop that catches its breath:** Dry spells on Every beat, Dry part 34 %. Preset *Beat Stutter*.
- **A pad out of the last chord:** let it walk on soft ground with a long Stride, and raise Present to play over it. Preset *Moss Bed*.
- **A lilt across the bar:** a footfall to each sixteenth. Six footfalls make a round, so the round falls on a new beat each time. Preset *Six Small Steps*.
- **One second as a landscape:** Reviving at 5 minutes. Preset *Five Minutes to Wake*.
- It delays the sound by 91 ms at 48 kHz. The app makes up for it, but you will hear it when you play through it live.

<div data-fxpresets="fx.milnesium"></div>

## Pallium

<div data-fx="fx.pallium"></div>

A vampire squid, as sound. It lives in water with almost no light. Frightened, it draws its arms and the web between them up over its body until it is inside out. It has no ink, so it lets go a cloud of light instead, and its lamps go on glowing after it has left. Pallium does these things to what passes through it. *Pallium* is Latin for a cloak.

**How it works.** Each part can be used alone. With all of them at 0, what leaves is exactly what came in.

- **Turn** pulls the cloak up. In each of 30 bands the quiet comes forward and the loud sinks. Half way, both are equally loud. All the way, the hits lie on the floor, and the room, the breath and the ends of notes stand where the hits were. The whole stays about as loud as it was.
- **Quickness** is how soon after a hit the quiet comes forward.
- **Air** is what counts as silence. Nothing under it is brought up. Lower it for clean recordings, and raise it when hiss comes too.
- **Glow** gives every note a light. While the note sounds, its light adds nothing. When the note stops, the light takes it up where it was and goes on: a pure tone at the same pitch, for up to two minutes. High ones go out sooner. However many are left, together they are never louder than the music was.
- The lights can **glow steadily**, **flash** one to three times a second as the animal's do, or flash on the song's notes.
- **Cloud** scatters each hit into sparks, up to 1,000 of them. Each is a grain of the hit, with a place of its own from left to right. **Cloud time** is how long they take to thin out.
- **Snow** gathers what the hits leave: tails, breath, dust. The animal feeds this way, on what sinks past it. For one to eight bars you hear nothing of it. Then the ball falls, an octave down as it goes.
- **Body** is the sound itself, turned or not. At 0 you hear only the lights, the sparks and the snow.

### The animal is the window

The window is a vampire squid in three dimensions, in the deep. A faint lamp shows it, and so do its own lights. Each group of controls has a line to the part of the body it belongs to. You can also take hold of the body itself.

| Take hold of | and drag up or down for |
|---|---|
| The web between its arms | Turn |
| The lights at the arms' tips | Glow |
| The two large lights by its fins | Glow time |
| The mantle, above its eyes | Cloud |
| The fins | Quickness |
| The eyes | Air |
| The thread and its ball | Snow |

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the water to turn the animal, and double-click the water to turn it back.

It also shows what the sound is doing:

- **The cloak is where Turn is.** At 100 % the web is over its head with the soft spines outside, and one eye looks out.
- **Each arm's light is a range of pitch**, low to high round the skirt, as bright as the lights you hear there.
- **Each hit throws sparks** from the arms when Cloud is up.
- **The ball on its thread** grows with what is gathered, and sinks away when it falls.
- It beats slowly while something plays, looks at the pointer, and blinks if you poke its eye.

With **Settings > Appearance > Motion** on Reduced it hangs still. When you turn it, the picture follows your hand quickly and roughly; let go, and it is drawn again in full detail in about a second.

### Controls

```fx fx.pallium
turn | Turn | 0: as it is. 50: quiet and loud are equal. 100: inside out
quick | Quickness | How soon after a hit the quiet comes forward, 5 ms to 1 s
air | Air | The quietest sound that is brought forward, -120 to -40 dBFS
glow | Glow | How bright a light each note leaves
glowTime | Glow time | How long a light takes to go out, 0.3 s to 2 minutes
flash | The lights | They glow, or flash 1, 2 or 3 times a second, or on the song's half, quarter or eighth notes
cloud | Cloud | How many sparks each hit lets go, and how loud they are
cloudTime | Cloud time | How long the sparks take to thin out, 0.1 to 10 s
sparks | The sparks | At the hit's own pitch, an octave up, in octaves, in fifths and octaves, or at any pitch
snow | Snow | How much of what the hits leave is gathered
falls | It falls | Every bar, or every 2, 4 or 8 bars
body | Body | How much of the sound itself is heard
```

### How to use it

- **Hear the room in a drum recording:** Turn at 60 %. Preset *The Room Comes Forward*.
- **A voice made of breath:** Turn near 70 %, with Air just above the hiss. Preset *Breath First*.
- **A pad out of one chord:** Glow at 50 %, Glow time at 2 minutes, then play the chord and leave it. Preset *Two Minutes of Glow*.
- **An echo that is not an echo:** let the lights flash on quarter notes. Preset *Flashing in Quarters*.
- **A drop every two bars:** Snow at 75 %. Preset *Snowfall Every Two Bars*.
- **Automate Turn** from 0 to 100 % over a bar to turn a mix inside out, and back on the downbeat.
- It delays the sound by 24 ms at 48 kHz. The app makes up for it, but you will hear it when you play through it live.

<div data-fxpresets="fx.pallium"></div>

## Sepia

<div data-fx="fx.sepia"></div>

A cuttlefish, as sound. Its skin holds a few million colour cells that open and close, and with them it takes on the sand and the weed it lies in, or stands out from them. Sepia does this to a track among other tracks. *Sepia* is the cuttlefish's Latin name, and the brown ink that is named after it.

**First, tell it who the others are.** Sepia listens to them on its key input. In the bar at the bottom of the window, choose a track, or the bus the other tracks go to. The weed in the window grows as soon as it hears them. Without them Hide or Show does nothing. The wave, the ink and the Disruptive pattern need no others.

**How it works.** With everything at rest, what leaves is exactly what came in.

- **Hide or Show** is the main control, and nothing is done in its middle.
- To the left it **hides**. At each pitch it draws in whatever stands higher than the others, until all of it lies under them. You no longer hear it by itself, only that the others are fuller.
- To the right it **shows** itself. It gives up the places the others fill and grows where they are thin. It is as loud as it was: it has only moved to where it can be heard.
- **Under** is how far under the others it lies when it hides. **Range** is the most it changes any pitch.
- **Quickness** is over how long it listens to both. Fast follows each hit; slow follows the part.
- When the others stop, it waits for a second and a half and then comes out.

**The pattern.** Every camouflage a cuttlefish makes is one of three.

| Pattern | In the animal | In the sound |
|---|---|---|
| Uniform | One even tone | One level for all of it. Hiding, it lies under the others as a whole. Showing, it goes up and down as they do |
| Mottle | Patches, light and dark | In patches of pitch, as wide as **Cell size** |
| Disruptive | Bold bars that break up its shape | Patches too, and the outline of each sound is broken: its beginning leans to one side and the rest of it to the other, and in the next patch the other way about. **Outline** is how far. On a mono track the two differ in level instead |

**The wave.** Dark bands pass over a cuttlefish's back about once a second. **Wave** sends a dip in level through the pitches the same way: from low to high, from high to low, left against right, or out from the middle. It runs at its own rate or with the song, and the sound stays as loud on the whole.

**The ink.** With **Ink** up, each hit leaves a dark copy of itself hanging where it was. Its high end goes first, and all of it is gone after **Ink time**. **Jet** is how far the sound itself darts to one side at that moment, left and right in turn, before it comes back.

### The animal is the window

The window is a cuttlefish in three dimensions, over sand under shallow water. Each group of controls has a line to its part, and you can take hold of the parts themselves.

| Take hold of | and drag up or down for |
|---|---|
| The body | Hide or Show |
| The fin along its side | Wave |
| The eyes | Quickness |
| The head | Cell size |
| The arms | Range |
| The funnel, under its head | Ink |
| The weed | Under |

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the water to turn the animal, and double-click the water to turn it back.

**Its skin is the sound.** The tail is the low end and the tips of the arms are the high end. Its left side is the left channel and its right side the right. Where Sepia turns a pitch down, the colour cells open and the skin goes dark. Where it lets one grow, they close and the skin is pale. So you see the wave pass over it as you hear it.

- **The weed is the other tracks**, low pitches at the left and high ones at the right, each blade as tall as they are loud there. Gaps in the weed are the places they leave open.
- **As it hides** it takes the colour of the sand, raises its skin in points, and more of the weed stands before it. Hidden well, you can hardly see it.
- **As it shows itself** it wears stripes, spreads its arms and raises the upper two.
- **Each hit** leaves the ink in the shape the animal had, while it darts away.
- Its pupils are a W. They widen at a hit, and when it shows itself.

With **Settings > Appearance > Motion** on Reduced it hangs still, and its skin still tells you what is done.

### Controls

```fx fx.sepia
show | Hide or Show | -100: hidden under the others. 0: as it is. 100: in the places they leave open
range | Range | The most any pitch is turned up or down, 0 to 36 dB
under | Under | Hidden, how far under the others it lies, 0 to 30 dB
quick | Quickness | Over how long it listens to itself and to the others, 5 ms to 2 s
pattern | Pattern | Uniform, Mottle or Disruptive
cell | Cell size | How wide a patch is, 0.15 to 4 octaves
outline | Outline | Disruptive: how far the beginning of a sound and the rest of it are set apart
wave | Wave | How dark the passing bands are
waveRate | Wave rate | How many pass in a second, when they come at their own rate
waveSync | The wave comes | At its own rate, every 1/4 or 1/2 note, or every 1, 2 or 4 bars
way | The wave goes | From low to high, from high to low, left against right, or out from the middle
ink | Ink | How much of itself each hit leaves hanging
inkTime | Ink time | How long the ink takes to go, 0.15 to 20 s
jet | Jet | How far the sound darts from its ink
```

### How to use it

- **A pad that fills a mix and is never noticed:** put Sepia on the pad, the other tracks' bus on its key input, and turn it to Hides 80 %. Preset *Pad Behind Everything*.
- **A voice that fights with guitars:** put it on the voice, the guitars on its key input, and turn it to Shows 70 %. Preset *Voice Through Guitars*.
- **Bass and kick:** put it on the bass, the kick on its key input, Quickness near 35 ms. Preset *Bass Round the Kick*.
- **Music under dialogue without turning it down:** preset *Music Round the Dialogue*.
- **Width from one microphone:** Disruptive, with narrow cells. Preset *Wide From One Microphone*. Listen in mono too.
- **Automate Hide or Show** from left to right as a part's turn comes.
- It delays the sound by 48 ms at 48 kHz. The app makes up for it, but you will hear it when you play through it live.

<div data-fxpresets="fx.sepia"></div>

## Pompilius

<div data-fx="fx.pompilius"></div>

A nautilus, as a room. Its shell is a row of chambers wound into a spiral. Each is larger than the last by the same amount, and the animal lives in the outermost. Pompilius is a room built that way. The sound enters the smallest chamber and winds outward, and every chamber answers after its own time. *Nautilus pompilius* is the animal's Latin name.

**What you hear.** A chamber 0.5 ms long rings as a note. One of a quarter of a second is an echo. The shell holds both and everything between, so one sound gets a ring, a room and its echoes from a single shape.

**How it works.** With **Room** at 0 %, what leaves is exactly what came in.

- **Ratio** is how much larger each chamber is than the one before it. It is also the interval between their notes: 4 : 3 is a perfect fourth, 5 : 4 a major third, 7 : 5 a tritone. A real shell widens by about 4 to 3 with each quarter turn. It is not the golden ratio, though it is often said to be.
- **Chambers** is how many there are. A few small ones ring. Twenty or more make a room with echoes in it. None grows longer than two seconds.
- **Smallest** is the note the first chamber rings on. The others follow from it, each lower by the ratio.
- **Ring** is how long the large chambers take to fall away. The small ones are quicker.
- **Pearl** is how bright the walls are. With little of it, the high end goes first.
- **Winding** places each chamber where the spiral has turned to, so the sound goes round you as it goes out. At 0 % they all stand in the middle.
- **Small or Large** turns up the chambers that ring or the ones that echo.

**The liquid.** A nautilus floats by the liquid in its chambers, which a thin tube slowly draws out. **Liquid** fills them from the outermost in, and a chamber with liquid in it is darker and shorter. It never moves at once: **Tube** is how long it takes from empty to full. Set it to twenty seconds and change Liquid at the start of a verse.

**The depth.** Pressure draws the walls in. As **Depth** goes down, every chamber shortens, and the room tightens and rises in pitch, by nearly an octave at 790 m.

**It gives way.** Living shells in a pressure chamber held to 785 and 827 m, and then collapsed in an instant. At **800 m** this one does too. From the outside in, each chamber is crushed, its sound rising as it goes, and all of it lands together. Then there is nothing, and the shell grows again from the inside out. **It gives way** can also do this before every bar, every 2, 4 or 8 bars, or at a loud hit, and **Give way now** does it once, when you press it or automate it. **Crush** is how long it takes, and it always lands on the bar. **Grow** is how long the shell takes to grow again.

**The hood.** A nautilus pulls itself in and shuts its hood over the opening. With **Hood** up, the room holds back while the sound goes on and comes out when it stops.

### The animal is the window

The window is a nautilus in three dimensions, hanging in open water. Its shell is cut open, so that you see its chambers. Each group of controls has a line to its part, and you can take hold of the parts themselves.

| Take hold of | and drag |
|---|---|
| The shell | down to go deeper |
| The hood | down to draw it in |
| The chambers | up for more Liquid |
| The tube that runs through them | up for a slower Tube |
| The eye | up for Large, down for Small |
| The arms | up for more Room |
| The funnel, under its arms | up for a slower Crush |

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put its control back. Drag the water to turn the animal, and double-click the water to turn it back.

- **Each chamber is lit by what sounds in it.** After a hit the light runs round the spiral from the middle, blue in the small chambers and amber in the large ones.
- **The shell is the room you asked for.** It has as many chambers as the room, and widens by its ratio.
- **The liquid** stands in the chambers as high as it is.
- **As it goes down** it sinks, and the water darkens. When it gives way its chambers go dark from the outside in and the last air leaves it. Then they come back one by one.
- Its arms wave three seconds to a round, and it bobs as much as **Drift** says.

With **Settings > Appearance > Motion** on Reduced it hangs still, and its chambers still show what sounds in them.

### Controls

```fx fx.pompilius
ratio | Ratio | Each chamber beside the one before it, 1.24 to 1.43. 4 : 3 as a shell has it
chambers | Chambers | How many, 1 to 32
first | Smallest | The note the smallest chamber rings on, G3 to C8
ring | Ring | How long the large chambers ring, 0.05 to 40 s
pearl | Pearl | How bright the walls are
liquid | Liquid | How full it is, from the outermost chamber in
tube | Tube | How long the liquid takes from empty to full, 0.05 to 60 s
depth | Depth | 0 to 800 m. The deeper, the smaller and higher the room. At 800 m it gives way
drift | Drift | How much it bobs, heard as a slight sway in pitch
wind | Winding | How far round the sound goes from chamber to chamber
tilt | Small or Large | -100: only the small chambers. 100: only the large ones
hood | Hood | How far the room holds back while the sound goes on
when | It gives way | Only at 800 m, before every bar, every 2, 4 or 8 bars, or at a loud hit
now | Give way now | Each press crushes it once
crush | Crush | How long it takes to be crushed, 50 ms to 8 s
grow | Grow | How long it takes to grow again, 50 ms to 16 s
room | Room | How loud the shell is
body | Body | How loud the sound itself is
```

### How to use it

- **A room for one voice or instrument:** start from *The Shell* and turn Chambers down until it is as large as you want.
- **A room that keeps out of a singer's way:** Hood near 80 %. Preset *Voice, and Then the Room*.
- **Notes from anything you hit or pluck:** a few small chambers, a long Ring, and Smallest on a note of the song. Preset *Strings Tuned in Fourths*.
- **A drop:** put it on the drum bus, choose Every 4 bars, and give Crush a full bar. Preset *Falls on the One*.
- **On a bus the tracks send to:** Body at 0 %, Room at 100 %. Preset *Shell on a Send*.
- **Automate Depth** through a build, from 100 m to 800 m on the downbeat.
- It adds no delay, so you can play through it live.

<div data-fxpresets="fx.pompilius"></div>

## Eledone

<div data-fx="fx.eledone"></div>

An octopus, as sound. Its arms hold four times as many nerve cells as its brain, and each can act by itself. Eledone takes a sound apart into eight, gives each arm a share, and lets the arms do as they like with it, as much as you allow. *Eledone* is the genus of the curled octopus, which has one row of suckers on each arm and curls the tips when it rests.

**How it works.** With every arm in the middle and nothing asked, what leaves is exactly what came in.

- **Shared out by pitch:** each arm has a band. Arm 1 has the lowest, up to **Arm 1 up to**. Arm 8 has the highest, from **Arm 8 from**. The six between are of one width. Together they are the sound again.
- **Shared out by hit:** each hit goes to another arm, and to that arm alone: the third one round from the last. That makes one loop through all eight.
- **Each arm** has a **Level**, a **Place**, a **Pitch** and a **Delay** of its own. Take hold of an arm, and its four knobs come up at the lower right.
- **The arms sit in the order of their places,** from left to right. "The next arm" is the one beside it, as you see it in the window.
- **Reach** is how far the arms go from where the sound lies. At 0 % they are all drawn in, and you hear the sound as it came. Automate it to open them.

**The will.** **Will** is how much the arms do unasked, **Stirs** how many times a second, and the menu beside them what they move: their places, their levels too, or their pitches too. As in the animal, most stirrings begin at the centre, and about a quarter of those go out into the arms beside.

**The touch.** A touch on one arm of an octopus runs through a ring of nerves to the others. With **Touch** up, a hit in one arm sets off the others, and each lets its share of its last hit be heard again. At 50 % it reaches them as often as was measured in the animal: the next arm 80 times in 100, the one after 33, the third 13. At 100 % it reaches them all. **From arm to arm** is how long it takes. In the animal that is 24 ms. Here it can be half a second, or a part of the beat.

**The cords.** Some nerves of an octopus pass by two arms and join the third. With **Cords** up, a hit or a stirring in one arm moves the third one round, that one moves the third from it, and so on through all eight.

**The grip.** With **Grip** up, an arm now and then catches a hit and holds it. It goes round and round for as long as **Hold** says, a little softer each time, while the other arms go on. **Morsel** is how much of the hit it holds, or the menu beside it gives it as a part of the beat. Morsel is also how much an arm says again when it is touched.

### The animal is the window

The window is a curled octopus in three dimensions, on the sea bed in the evening, with its arms spread before it and a shell beside it. Each group of controls has a line to its part, and you can take hold of the parts themselves.

| Take hold of | and drag |
|---|---|
| An arm | across to place its share, and up or down for its level |
| The body | up for more Reach |
| The eyes | up for more Will |
| The web between the arms | up for more Touch |
| The funnel, at the side of its neck | up for a slower touch |
| The shell | up for more Grip |

**Click an arm to touch it.** It says its last hit again, and the touch runs on, even when Touch is at 0 %. Nothing is set by a click.

Hold [[Cmd]] while you drag for fine steps. Double-click a part to put it back. Drag the water to turn the animal, and double-click the water to turn it back.

- **Each arm holds its share as a light,** as bright as the share sounds. Its colour is the app's colour for that pitch, from blue for the lowest to white for air. By hit, each arm has one of the eight colours.
- **The arm points to where you placed its share,** and lifts its tip higher the louder you hold it.
- **The light hangs where the share sounds just now.** When an arm stirs by itself, its light swings away on a thread and comes back.
- **A touch runs over its skin:** in along the arm that was hit, through the middle, and out along each arm it reaches.
- **What an arm holds in its grip** goes round its light.

With **Settings > Appearance > Motion** on Reduced it sits still, and the lights still show what each arm does.

### Controls

```fx fx.eledone
share | Shared out | By pitch: each arm has a band. By hit: each hit goes to another arm
low | Arm 1 up to | The top of the lowest arm's band, 40 to 800 Hz
high | Arm 8 from | The bottom of the highest arm's band, 1.5 to 16 kHz
reach | Reach | How far the arms go from where the sound lies
will | Will | How much the arms do unasked
stirs | Stirs | How many times a second one of them stirs, 0.05 to 20
moves | The will moves | Their places, their levels too, or their pitches too
touch | Touch | How far a hit in one arm runs on to the others
run | From arm to arm | How long the touch takes from one arm to the next, 4 to 500 ms
runs | The touch runs | In its own time, or by 1/32, 1/16 or 1/8 of a note
cords | Cords | How much each arm moves the third one round
grip | Grip | How often an arm catches a hit and holds it
hold | Hold | How long it holds it, 0.05 to 20 s
morsel | Morsel | How much of a hit an arm holds, or says again, 12 to 500 ms
bite | A morsel is | Its own length, or 1/32, 1/16, 1/8 or 1/4 of a note
a1lev | Arm 1 Level | How loud it holds its share, -60 (off) to 12 dB
a1pan | Arm 1 Place | Where, from the far left to the far right
a1pit | Arm 1 Pitch | Its share's own pitch, an octave down to an octave up
a1del | Arm 1 Delay | How late it lets its share be heard, 0 to 1,000 ms
a2lev | Arm 2 Level | How loud it holds its share, -60 (off) to 12 dB
a2pan | Arm 2 Place | Where, from the far left to the far right
a2pit | Arm 2 Pitch | Its share's own pitch, an octave down to an octave up
a2del | Arm 2 Delay | How late it lets its share be heard, 0 to 1,000 ms
a3lev | Arm 3 Level | How loud it holds its share, -60 (off) to 12 dB
a3pan | Arm 3 Place | Where, from the far left to the far right
a3pit | Arm 3 Pitch | Its share's own pitch, an octave down to an octave up
a3del | Arm 3 Delay | How late it lets its share be heard, 0 to 1,000 ms
a4lev | Arm 4 Level | How loud it holds its share, -60 (off) to 12 dB
a4pan | Arm 4 Place | Where, from the far left to the far right
a4pit | Arm 4 Pitch | Its share's own pitch, an octave down to an octave up
a4del | Arm 4 Delay | How late it lets its share be heard, 0 to 1,000 ms
a5lev | Arm 5 Level | How loud it holds its share, -60 (off) to 12 dB
a5pan | Arm 5 Place | Where, from the far left to the far right
a5pit | Arm 5 Pitch | Its share's own pitch, an octave down to an octave up
a5del | Arm 5 Delay | How late it lets its share be heard, 0 to 1,000 ms
a6lev | Arm 6 Level | How loud it holds its share, -60 (off) to 12 dB
a6pan | Arm 6 Place | Where, from the far left to the far right
a6pit | Arm 6 Pitch | Its share's own pitch, an octave down to an octave up
a6del | Arm 6 Delay | How late it lets its share be heard, 0 to 1,000 ms
a7lev | Arm 7 Level | How loud it holds its share, -60 (off) to 12 dB
a7pan | Arm 7 Place | Where, from the far left to the far right
a7pit | Arm 7 Pitch | Its share's own pitch, an octave down to an octave up
a7del | Arm 7 Delay | How late it lets its share be heard, 0 to 1,000 ms
a8lev | Arm 8 Level | How loud it holds its share, -60 (off) to 12 dB
a8pan | Arm 8 Place | Where, from the far left to the far right
a8pit | Arm 8 Pitch | Its share's own pitch, an octave down to an octave up
a8del | Arm 8 Delay | How late it lets its share be heard, 0 to 1,000 ms
```

### How to use it

- **A loop that repeats too well:** preset *Loop Comes Alive*. Turn Will down for a loop that has to stay in its place.
- **Width that leaves the low end alone:** keep arms 1 to 3 in the middle and spread the rest. Preset *Bass Stays Put*.
- **A drum fill from one bar of drums:** By hit, Touch near 80 %, by 1/32. Preset *Fill Runs Round*.
- **Music under speech:** lower arms 4 to 6. Preset *Room for a Voice*.
- **Automate Reach** from 0 to 100 % where a part should open out.
- It adds no delay of its own, so you can play through it live. Only an arm whose Pitch is moved reads a little behind, by 12 to 75 ms, the most in the low bands.

<div data-fxpresets="fx.eledone"></div>

## Rumbling in the Benthos

<div data-fx="fx.benthos"></div>

A piece of sea bed, twelve metres by nine, and who lives in it. The benthos is everything that lives on and in the bottom of the sea. Off California, mantis shrimps sit there in burrows and rumble, in low groups of two to four, loudest at dawn and dusk. This plug-in is that place. Your sound strikes the ground. The ground carries the wave, slowly, to nine burrows, and in each somebody feels it and answers.

**Where a burrow lies is when you hear it.** That is the one idea. The gold rings in the ground are times: everything on one ring is heard together. In the song's time a ring is a note of your choice, so you place a rhythm by placing burrows on a map. The line under the picture shows the pattern they make.

**How it works.**

- **Itself, Ground and Rumbles** are the three things you hear: the sound as it came in, its own wave through the ground, and the answers. With Ground and Rumbles off, what leaves is exactly what came in.
- **Soil** is what the ground is made of. Mud carries at 18 metres a second, sand at about 80, rock at 400. Low sounds run ahead of high ones, so a click that has gone through soft ground comes out as a sweep.
- **A ring is** sets the distance from one ring to the next: a note, from 1/32 to 1/4, or **The ground's own**, where the soil decides and the rings stand 50 ms apart.
- **The ears** are two hydrophones. **Apart** is the width. **Height** lifts them into the water or lowers them into the mud. Away from the border between the two, everything grows duller. A little way down in the mud, left and right change places, as they do in such a wave.
- **One below**: under this pitch both ears hear the same, so the low end stays in the middle.

**How they answer.**

- **Eager**: how often one that feels the ground move answers it.
- **Chorus**: their answers go through the ground too, and reach the others. This is how many of those answer in turn. Each round is smaller than the last, so it always comes to an end.
- **Turns**: one that wants to speak waits while a neighbour does. In the song's time it waits by rings.
- **Give way**: they make room where your sound already holds their note, as a kick or a bass does.
- **Unasked**: they rumble by themselves.
- **Hour**: a day in their life. They are loud from half past six to half past eight and from five to half past seven in the evening, silent at noon, and few at night. Automate it.
- **Colony**: another ninety-eight families, each with its own voices and manners.

**Their voice.** **Pitch** is the note of a burrow whose own **Voice** is at 0. **Falls** is how far a rumble sinks on its way. **Length**, **Rumbles** and **Between** are the length of the first, how many make a group, and the time from one to the next. The first of a group is longer than the rest and 5.1 dB louder, as was measured in the animal. **Tube** is how much the burrow itself sounds, and **Rattle** how hard they shake its walls.

### The sea bed is the window

The ground is drawn as what its wave is: a skin between the water and the mud, of glass, so that you see who lives under it. The burrows hang from it as their casts. That is how they are really seen: resin is poured in, and the mud washed away. The deeper a burrow, the lower its voice. When one rumbles, its cast lights up and the wave runs out over the skin at the speed you hear.

| Take hold of | and drag |
|---|---|
| A burrow | anywhere. In the song's time it goes from ring to ring; hold [[Cmd]] and it goes freely |
| The falling weight | to where your sound strikes the ground |
| A stem of the ears | to where you listen |
| A hydrophone on its stem | up into the water, or down into the mud |
| The lamp on the brass track | round the day |

**Click a burrow to knock there.** It answers. Nothing is set by a click. Double-click a part to put it back. Drag the ground beside the parts to turn it all.

Under the picture each burrow has a switch with its number (somebody at home, or nobody), its **Voice** in semitones, and in plain words when it is heard and on which note.

Move the weight or the ears, and the way to every burrow changes, so they leave their rings. **To the rings**, at the end of the line, puts each on the one nearest to it.

### Controls

```fx fx.benthos
own | The sound itself | What came in, -60 (off) to 6 dB
ground | The ground | Its wave through the ground, -60 (off) to 12 dB
voices | The rumbles | The answers, -60 (off) to 12 dB
shake | Strikes | How hard your sound strikes the ground, -24 to 24 dB
soil | Soil | From mud at 18 m/s to rock at 400 m/s
time | A ring is | The ground's own speed, or a note from 1/32 to 1/4
height | Height of the ears | From 1.5 m down in the mud to 1.5 m up in the water
apart | Ears apart | 0 to 4 m
mono | One ear below | Under this pitch both ears hear the same, off or up to 200 Hz
eager | Eager | How often one that feels a hit answers it
chorus | Chorus | How many of the others answer an answer
turns | Take turns | How often one waits while a neighbour speaks
give | Give way | How far they go down where your sound holds their note
unasked | Unasked | How often they rumble by themselves
hour | Hour | The time of day, 0:00 to 24:00
colony | Colony | Which family lives here, 1 to 99
pitch | Pitch | The note of a voice at 0 semitones, 20 to 200 Hz
fall | Falls | How far a rumble sinks on its way, 0 to 24 semitones
length | Length | Of the first rumble of a group, 30 ms to 2 s
gap | Between | From the end of one rumble to the next, 10 ms to 1 s
gaps | From one to the next | A time of its own, or a note from 1/32 to 1/4
count | Rumbles | How many to a group: 2 to 4 by nature, or 1 to 8
tube | Tube | How much the burrow itself sounds
rattle | Rattle | How hard they shake its walls
sx | Where it strikes, across | From 6 m left to 6 m right of the middle
sy | Where it strikes, back | From 4.5 m nearer to 4.5 m further than the middle
ex | The ears, across | From 6 m left to 6 m right of the middle
ey | The ears, back | From 4.5 m nearer to 4.5 m further than the middle
b1x | Burrow 1, across | From 6 m left to 6 m right of the middle
b1y | Burrow 1, back | From 4.5 m nearer to 4.5 m further than the middle
b1v | Burrow 1, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b1on | Burrow 1, somebody at home | On or off
b2x | Burrow 2, across | From 6 m left to 6 m right of the middle
b2y | Burrow 2, back | From 4.5 m nearer to 4.5 m further than the middle
b2v | Burrow 2, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b2on | Burrow 2, somebody at home | On or off
b3x | Burrow 3, across | From 6 m left to 6 m right of the middle
b3y | Burrow 3, back | From 4.5 m nearer to 4.5 m further than the middle
b3v | Burrow 3, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b3on | Burrow 3, somebody at home | On or off
b4x | Burrow 4, across | From 6 m left to 6 m right of the middle
b4y | Burrow 4, back | From 4.5 m nearer to 4.5 m further than the middle
b4v | Burrow 4, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b4on | Burrow 4, somebody at home | On or off
b5x | Burrow 5, across | From 6 m left to 6 m right of the middle
b5y | Burrow 5, back | From 4.5 m nearer to 4.5 m further than the middle
b5v | Burrow 5, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b5on | Burrow 5, somebody at home | On or off
b6x | Burrow 6, across | From 6 m left to 6 m right of the middle
b6y | Burrow 6, back | From 4.5 m nearer to 4.5 m further than the middle
b6v | Burrow 6, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b6on | Burrow 6, somebody at home | On or off
b7x | Burrow 7, across | From 6 m left to 6 m right of the middle
b7y | Burrow 7, back | From 4.5 m nearer to 4.5 m further than the middle
b7v | Burrow 7, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b7on | Burrow 7, somebody at home | On or off
b8x | Burrow 8, across | From 6 m left to 6 m right of the middle
b8y | Burrow 8, back | From 4.5 m nearer to 4.5 m further than the middle
b8v | Burrow 8, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b8on | Burrow 8, somebody at home | On or off
b9x | Burrow 9, across | From 6 m left to 6 m right of the middle
b9y | Burrow 9, back | From 4.5 m nearer to 4.5 m further than the middle
b9v | Burrow 9, voice | Its own pitch, 12 semitones under Pitch to 36 over it
b9on | Burrow 9, somebody at home | On or off
```

### How to use it

- **A groove from one kick:** put it on the kick, and drag burrows from ring to ring while it plays. Preset *Kick and Its Neighbours*.
- **Triplets under a straight loop:** set the ring to 1/8 T. Preset *Three Against Four*.
- **A bass line:** give each burrow a voice of the chord, a fifth, an octave, a tenth. The note is written beside it.
- **Width for a bass that stays solid:** rumbles off, Ground up, ears far apart. Preset *Bass Through the Ground*.
- **Sound for picture:** footsteps heard from under the floor. Preset *Steps on the Ceiling*. A place that is not empty: *Something Lives Here*.
- **A build:** automate **Hour** from noon to dusk, or **Chorus** from 0 to 100 %.
- It adds no delay to the sound itself, so you can play through it live.

<div data-fxpresets="fx.benthos"></div>
