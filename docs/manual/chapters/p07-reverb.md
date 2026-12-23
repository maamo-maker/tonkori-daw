# Reverb

Two reverbs and a set of strings. The Reverb is made by calculation, and you shape it freely. Space is a real or a simulated place, and you change it a little. Parhelion rings with your music.

## Reverb

<div data-fx="fx.reverb"></div>

The everyday reverb: rooms, plates, halls, and things that do not exist.

**How it works.** Sixteen delay lines feed each other. In each one, three bands die at their own speed, so the bottom can last longer than the top, as in a hall. **Diffusion** smears the beginning, **Modulation** moves the lines slowly so no note rings, and a pattern of **early reflections** says how near the walls are. The display shows the decay time across the spectrum.

### Controls

```fx fx.reverb
mix | Mix | 100% on a send
predelay | Pre-delay | Silence before the reverb. 20 to 60 ms keeps a voice in front
size | Size | How far apart the walls are. Small is dense and coloured
decay | Decay | The time to fall by 60 dB in the middle of the spectrum
lowMult | Low decay | The bottom's time, as a multiple. Above 1 is warm; below 1 is clear
highMult | High decay | The top's time, as a multiple. Real rooms are between 0.3 and 0.6
lowCross | Low crossover | Where the bottom begins
highCross | High crossover | Where the top begins
diffusion | Diffusion | Low is grainy, with separate echoes; high is smooth. Lower it on voices, raise it on drums
modulation | Modulation | Movement. Keep it low on piano
early | Early reflections | More sounds closer and more like a room
late | Late reverb | The tail's level
width | Width | 0 is mono
lowCut | Low cut | Takes the rumble out of the reverb
highCut | High cut | Darkens the whole reverb
freeze | Freeze | Holds what is ringing for ever, and lets nothing new in
```

### How to use it

- **A vocal plate:** size 60, decay 1.6, pre-delay 40, diffusion 90, early −60, low cut 250, high cut 9 kHz.
- **A drum room:** size 40, decay 0.5, early 0, late −6.
- **A hall for strings:** size 150, decay 2.4, low decay 1.3, high decay 0.45, modulation 30.
- **To fit a tempo:** the pre-delay and the decay together should end just before the next bar.

<div data-fxpresets="fx.reverb"></div>

## Space

<div data-fx="fx.space"></div>

Convolution: the sound of a place, applied to yours. Three kinds of place: built in, from a file, or built from a drawing of a room.

**How it works.** An impulse response is what a place answers to a single click. Space multiplies your sound by that answer, with no delay. When you change something, the new response fades in over 20 ms.

- **Built-in spaces** are true stereo: each side of your sound reaches both ears.
- **IR file** plays any impulse response: mono, stereo, or true stereo in four channels. You can also [capture a place yourself](#fx-reverb--capture-a-space).
- **Room Simulator** calculates the response of a box from its size, what its surfaces are made of, how far the source is, and which microphones listen. Twenty-one materials have their measured absorption, from marble to a seated audience. The app writes a library of eighteen rooms from it, from a vocal booth to a stone cathedral, each checked against the decay times published for places like it.

### Controls

```fx fx.space
ir | Space | Which place. The last two entries are IR file and Room Simulator
mix | Mix | 100% on a send
predelay | Pre-delay | Added to the place's own
length | Length | Shortens the tail with a fade
damping | Damping | Makes the top die sooner as the tail goes on
early | Early | The first 70 ms: how near it sounds
late | Late | Everything after 90 ms: how large it sounds
lowCut | Low cut | Takes the rumble out of the reverb, not of your sound
highCut | High cut | Darkens the reverb
width | Width | 0 is mono, 100 as recorded, 150 wider
reverse | Reverse | Plays the response backwards, so it swells into the sound
roomLength | Room length | Room Simulator only, as are all the controls below
roomWidth | Room width | Side to side
roomHeight | Room height | Height changes the character most
floor | Floor | Its material
floorCover | Floor cover | Seats, an audience, rugs
floorCoverage | Floor covered | How much of the floor
walls | Walls | What the walls are made of
wallCover | Wall cover | Windows, panels, curtains, openings
wallCoverage | Walls covered | How much of the walls the cover hides
ceiling | Ceiling | What the ceiling is made of. A hard one gives the first strong reflection
distance | Distance | From the microphones to the source
sources | Source spread | How wide the group of players is
mics | Microphones | Spaced omnis are open, near-coincident cardioids are precise, crossed figure-eights are focused
humidity | Humidity | Dry air takes the top off a long tail
```

**Load IR...** opens an impulse response, and selects IR file. The line beside it names what is playing and how long it lasts.

<figure class="wide" data-shot="fx-fx-space-room"><figcaption>Space with the Room Simulator: the factory preset <em>Stone Church</em>. The room's controls are live only here.</figcaption></figure>

### How to use it

- Choose the place first and change nothing. If it is too much, lower Late before you lower Mix.
- For a scene in a film, open the Room Simulator, type the size of the set, and choose what the walls are made of.
- To put an audience in a hall, set Floor cover to Seated audience and raise Floor covered: the hall gets shorter and warmer.

> **Note** Long spaces cost processor time. For a track that is finished, [freeze it](#menu-track).

<div data-fxpresets="fx.space"></div>

### Capture a Space

{{Window > Capture a Space...}} records your own impulse responses, of a room, a hall, or a piece of equipment.

1. Put a loudspeaker where the source would be, and one or two microphones where the listener would be.
2. Choose the sweep: 5, 10 or 20 seconds, from 15 Hz. A longer sweep is less noisy.
3. Choose how long to record the decay: 2 to 12 seconds, longer than the room rings.
4. Run it. The app plays the sweep, records the room and works out its impulse response.

The result is saved as a 32-bit WAV in Music/Tonkori/Impulse Responses, where Space finds it. **True stereo** measures two loudspeakers in turn into both microphones, for four channels.

<figure class="wide" data-shot="win-capture"><figcaption>Capture a Space.</figcaption></figure>

## Parhelion

<div data-fx="fx.halo"></div>

Sympathetic strings. Up to 24 tuned strings ring with whatever passes through, as a sitar's or a piano's do with the pedal down. Sessions made when it was called Halo open as they were.

**How it works.** Each string is a loop of delay tuned to one note. A sound that holds energy at that note sets it ringing; others pass by. **Key and scale** tunes the strings to a scale you choose. **Listen** follows the music: it hears the pitches in use and moves the strings to them. **Chosen notes** gives you the twelve notes as buttons.

### Controls

```fx fx.halo
mode | Tuning | Key and scale, Listen, or Chosen notes
key | Key | The first note of the scale
scale | Scale | Which notes of the twelve the strings are tuned to
low | Lowest note | The strings' range
high | Highest note | The top of the range
courses | Strings | How many. They are spread evenly over the notes in range
sustain | Sustain | How long a string rings
brightness | Brightness | How long the strings' high partials last
stiffness | Stiffness | Stretches the partials, from nylon toward a bell
detune | Detune | Small differences between the strings, for a shimmer
excite | Excite tilt | Which part of the sound sets them ringing: down for the bass, up for the consonants
spread | Spread | From mono to alternate sides
duck | Duck | The strings step back while you play, and come forward when you stop
memory | Listen memory | How long it remembers the pitches it has heard
tone | Tone | Darker or brighter
mix | Mix | Dry against strings
n* | Note buttons | In Chosen notes, which of the twelve notes ring
```

### How to use it

- **Under a voice:** Listen, sustain 6 s, duck 60, mix 25%.
- **A drum kit in the song's key:** Key and scale, lowest note C2, excite −6, mix 40%.
- **A drone:** Chosen notes, root and fifth, sustain 30 s, mix 100%, on a send.

<div data-fxpresets="fx.halo"></div>
