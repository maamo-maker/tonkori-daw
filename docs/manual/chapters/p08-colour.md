# Microphones and colour

Two plug-ins that change what a sound is made of. Lapidary changes the microphone. Triple Point changes the temperature.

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
