# Tonkori's own plug-ins

Fifty-eight processors come with the app. Each has a section of its own in this part, with its window, how it works, every control with its range and its default, how to use it, and its presets.

They are in every insert slot: **+**, then **Tonkori Built-in**, then the category. They also answer to {{Plug-ins > Insert Plug-in...}} by name.

<div data-ref="processors"></div>

## The header

The strip along the top is the same on all of them.

<figure class="wide" data-shot="fx-dyn-compressor"><figcaption>The Compressor. The header has two lines: buttons and presets above, the description and the levels under them.</figcaption></figure>

| Control | What it does |
|---|---|
| Bypass | The sound passes unchanged, with a crossfade. The plug-in's delay is kept, so nothing shifts in time. It is the same switch as the dot on the insert slot |
| Channels | Ticks which channels are processed. The others pass through, in time |
| 1 to 5 | Quick presets. [[Cmd]]-click stores the present settings, click recalls them. Use them to compare versions |
| **<** and **>** | The previous and the next preset |
| The preset's name | Opens the preset menu. An asterisk after the name means a setting has moved since |
| Reset | Every control back to its default |
| 100% | The size of the window, up to 200%. The same menu shows or hides the machine above the controls |
| In | The level before the processor, and a switch for it |
| Out | The level after it, and a switch for it. Match the loudness here before you judge |

## The machine above the controls

Under the header of every Tonkori plug-in is a machine in three dimensions that does, with its parts, what the plug-in does with the sound. It is the plug-in's own reading of itself: when the Compressor takes 6 dB, its weights fly out as far as 6 dB takes them; the rings in the Flanger are the comb you hear; the balance in Loudness Check is level when the last three seconds are on the target.

| Do this | To |
|---|---|
| Move the pointer over the machine | See which parts are controls. The part lights up and says its name and its setting |
| Drag a part up or down | Move its control. [[Cmd]]-drag is finer |
| Drag a part sideways | On an equalizer's weight or head, move the band's frequency. On a part that slides along (the Echo's head, the De-esser's slider), move it along |
| Press a part and hold it | Hands and pads: a drum, the spring tank's kick, a phial of Noctiluca. It is on while you hold it |
| Double-click a part | Put its control back to its default |
| The wheel over a part | Move its control a little |
| Drag beside the machine | Turn it, and look at it from another side. Double-click beside it to turn it back |
| Click **100%** in the header, then **Show the Figure** | Hide the machines in every window, or show them again |

Every move is one step of undo, and is written as automation like a move of the knob.

The machine is drawn only while its window can be seen and something in it moves: in silence it costs nothing. While it moves it takes up to a third of one of the Mac's cores, at low priority: the sound always goes first. When the window with its machine would not go on your screen, the machine is left out and the controls come first.

The animals, and Lapidary's microphones, are pictures of their own and have no second one.

### EQ

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Parametric EQ | A draughtsman's spline: lead weights bend a strip of steel into one fair curve | Band 1, Band 2, Band 3, Band 4 |
| Graphic EQ | Ten reeds, each answering to its own pitch; the weight on each is how much of it is let through | Band 1, Band 2, Band 3, Band 4, Band 5, Band 6, Band 7, Band 8, Band 9, Band 10 |
| Precision EQ | Light through a gap, set to the hundredth by five micrometers: what gets through is the sound | Band 1, Band 2, Band 3, Band 4, Band 5 |
| Passive EQ | Coils and air: iron slid into copper lets a pitch through, plates turned together hold it back | Low boost, Low frequency, High boost, High frequency, Low atten, High atten, Bandwidth |
| Dynamic EQ | Each sphere hears one pitch and moves one flame: it burns taller as that pitch grows | Band 1 threshold, Band 1 dynamic, Band 2 threshold, Band 2 dynamic, Band 3 threshold, Band 3 dynamic, Band 4 threshold, Band 4 dynamic |
| Match EQ | A wheel follows the pattern, a point cuts the same line below: the shape of one sound, given to another | Amount, Smoothing, Range, To |

### Dynamics

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Compressor | The louder it is, the faster it turns: the weights fly out, and the lever closes the valve | Threshold, Ratio, Attack, Knee, Mix |
| Dynamics | Twenty guide vanes turn together and let through what the gain allows; the runner turns with the rest | Compressor 1 threshold, Gate threshold, Limiter threshold, Attack, Compressor 1 ratio |
| Limiter | However high the water comes, nothing goes over the crest: the ceiling holds, the gates let the rest down | Ceiling, Gain, Release, Look-ahead |
| Bridge Compressor | Four diodes in a square: the current that lights them leads the sound away, softly at first | Threshold, Ratio, Make-up, Color |
| Valve Limiter | The louder it is, the more the grids hold back: the light in the valves is what still gets through | Output, Input, Threshold, Color, Time constant |
| Opto Leveler | A lamp glows with the sound, a cell looks at it: what the cell sees is what is turned down, slowly, as eyes do | Peak reduction, HF emphasis, Gain, Color |
| Transient Shaper | Every hit is a drop: its crown is the attack, its rings the sustain | Attack, Sustain, Attack length, Sustain length |
| De-esser | A blade for every pitch, low at the left, high at the right: the high ones close when an s goes by | Threshold, Frequency, Range |

### Channel strips

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Channel Strip | One beam through everything: an iris that shuts on the quiet, a wedge that slides in on the loud, five tinted discs | Expander threshold, Compressor threshold, High-pass, Low, Mid, High, Low-pass, Compressor ratio |
| Desk | The channel, out of its desk: behind each knob, the part of the circuit it turns, lit by what goes through it | High-pass, Low-pass, Low gain, Low frequency, Low-mid gain, Low-mid frequency, High-mid gain, High-mid frequency, High gain, High frequency, Compressor threshold, Compressor ratio, Gate threshold, Gate range |
| Desk EQ | What is inside a knob: a ring of wound wire, and a brush that takes the sound off it where you leave it | Low gain, Low frequency, Low-mid gain, Low-mid frequency, High-mid gain, High-mid frequency, High gain, High frequency |
| Desk Dynamics | Two gold cans, opened: the chip inside lets the sound through, and the lid comes down as it is held back | Compressor threshold, Compressor ratio, Compressor release, Gate threshold, Gate range, Gate release |
| Bus Strip | Five pipes run into one, each with its wheel; where they meet, a valve lifts before the pressure is too much | High-pass, Low, Mid, High, Low-pass, Limiter threshold, Release, Anticipation |

### Mastering

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Master Shaper | The lathe that cuts the record: the last hand on the sound. In the glass, the groove as it is being cut | Input, Velocity, Amount, Width |
| Multiband Dynamics | Four cylinders, from the lowest to the highest: what is too loud pushes its piston down, and the spring gives | Low threshold, Low gain, Low ratio, Low-mid threshold, Low-mid gain, Low-mid ratio, High-mid threshold, High-mid gain, High-mid ratio, High threshold, High gain, High ratio |
| Imager | A lighthouse lens in four tiers: each part of the sound is thrown as wide as its tier is set, and the lamp stays in the middle | Low width, Low-mid width, High-mid width, High width |
| Exciter | One colour goes into the crystal, and its harmonics come out: colours that were not there before | Character, Low amount, Low-mid amount, High-mid amount, High amount |

### Stereo and space

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| MS Encoder | A differential: the cage turns with what left and right have in common, the small gears with their difference | Mid level, Side level (width), Left level, Right level |
| Spot Aligner | The wave reaches the near microphone first and the main pair later: what lies between them is the delay | Spot distance in front, Pair spacing, Spot to source, Spot level |
| Tonkori Immersive Binaural | Loudspeakers all round and above, and a thread from each to both ears: the whole room, in a pair of headphones | Room, Room decay, LFE in the ears |

### Delay, modulation and reverb

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Delay | A coil of wire that remembers: the sound goes in at the rim, and comes out in the middle when its time has come | Time, Time right, Feedback, Damping |
| Echo | A loop of tape: written at one head, read at the next. How far apart they stand is the time | Time, Feedback, Drive, Wow and flutter, Mix |
| Flanger | One light goes two ways and meets itself again, one way a hair longer: the rings are the comb you hear | Depth, Delay, Feedback, Rate, Mix |
| Reverb | A sheet of steel hung on springs: the sound runs over it and back from its edges. The felt behind it sets how long | Size, Decay, Pre-delay, Width |
| Space | A hall cut open: the sound leaves the stage, and every way to the seat is a line of light, the long ones later | Room height, Room length, Room width, Damping, Distance |

### Colour and creative

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Propylaea | A whisper goes round the iron on one side and comes off it strong on the other: the first thing a microphone meets | Gain, Calibration, Recorded at |
| Triple Point | One glass tube from absolute zero to a million kelvin: ice, water, and light. The probe stands at the temperature now | Temperature, Thermal noise, Mix |
| Parhelion | Strings nobody plays: each one waits for its own pitch to pass, and answers it | Sustain, Detune, Mix, Brightness |
| Yenisei Mouth | A throat of glass: one low note goes in, and where it is narrowed one of its overtones stands out and sings | Overtone, Drone, Focus, Growl |

### Miniatures

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Earthshine | The sound leaves the Earth and is heard from as far as you send it: a metre, a mountain, or the Moon | Distance, Weather, Return. Press and hold: Call |
| Permeance | A tape machine with its lid off: put a hand on a reel and the sound slows with it | Speed, Level, Wear. Press and hold: Brake |
| Springtide | A tank of springs: what goes in at one end runs along the coil and back, the high notes first. The tank can be kicked | Tension, Drive, Springs. Press and hold: Kick |
| Escapement | One arm hung from another. Pushed gently it swings; pushed hard it never does the same thing twice | Length, Friction, Depth, Push. Press and hold: Nudge |
| Noctiluca | Sixteen phials of night sea. Hold one, and what lives in it shines for as long as you do | Press and hold: Repeat, Double, Half, Reverse, Brake, Freeze, Shuffle, Oct Down, Oct Up, Sweep Down, Sweep Up, Pump, Chop, Crush, Spin, Throw |
| Palimpsest | Everything that was played is written on the scroll; the glass finds the place again | Back, Speed, Length. Press and hold: Loop |

### Instruments and note tools

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Nomos | A barrel set with pins and a comb of steel: the shape they make round the barrel is the shape of the melody | Frame, Velocity, Cycle, Swing |
| Yenisei | A throat of glass: one low note goes in, and where it is narrowed one of its overtones stands out and sings | Overtone, Drone, Focus, Growl |
| Quintile | Strings over one hollow body: some are plucked, and five beneath them answer without being touched | Body, Pluck, Sympathy, Decay. Press and hold: Strum |
| Nodaline | A bar, a plate, a bowl and a bell: one matter in four shapes. The mallet stands over the one that sounds | Material, Shape, Ring, Strike. Press and hold: Bow |
| Drumlin | Eight drums, one skin. Press one and it is struck; the skin moves as it sounds | Press and hold: Drum 1, Drum 2, Drum 3, Drum 4, Drum 5, Drum 6, Drum 7, Drum 8 |
| Levanter | One breath in one pipe: a reed beats at its mouth, and the air inside stands in waves | Bite, Bore, Bell. Press and hold: Breath |
| Cantoria | Six hollow vessels that say the vowels, as the first speaking machines did: each opening takes the shape of the vowel | Vowel, Singers. Press and hold: Hum |
| Volery | Every bird is a small tone. They gather on the note you play, and a start sends them all up | Scatter, Pull. Press and hold: Startle |
| Ephemeris | Planets on arms of brass round a lamp; wires are stretched from it, and each planet that crosses one rings it | Year, Spacing, Eccentricity, Lines |

### Meters and tones

| Plug-in | The machine | Parts to take hold of |
|---|---|---|
| Loudness Check | A balance: the target in brass on one side, the last three seconds of sound on the other | Custom target, Custom true-peak limit, Custom tolerance, Standard |
| Level Meter | Threads of mercury, left above and right below: the peak. The red one under each is the VU, the pointer the highest it went | 0 VU at, Range, Peak hold, Peak return |
| Phase Scope | A spot of light goes over two forks, one for each side, and draws on the screen how they agree | Interpolate, Left channel, Right channel |
| Surround Meter | A lamp where each loudspeaker stands: above, at the ear and below, as bright as it is loud | Top layer, Ear layer, Bottom layer |
| Modulometer | What is behind a needle: a coil in the jaws of a magnet, a hair spring, and a pointer as light as a straw | 0 dB at, Return, Acceleration, Integration |
| DC Meter | A wire over two compasses. Sound goes to and fro and leaves the needles alone: only an offset turns them | Averaging, Show as |
| Wordlength Meter | Twenty-four weights, each half of the one before: the bits of a sample. Those in use are lifted, and lit | Window |
| Tone | A tuning fork on its box: one pitch, and nothing else. The weights on its tines say which | Frequency, Level, Tone on |
| Generator | What goes round becomes what goes up and down: a wheel, a slot, a pen, and on the paper the wave being made | Frequency, Level, Waveform, Generator on |
| Redither | A short word makes steps of a slope; fine sand from a shaken sieve gives the slope back. That is dither | Word length, Dither, Auto-black |

## The preset menu

| Command | What it does |
|---|---|
| Find a Preset... | A list to search by name, category, description and technique. The arrow keys load each preset as you pass over it, while the song plays. Return closes the list |
| The categories | The factory presets, by what they are for |
| Your presets | The ones you saved |
| Save Preset As... | Asks for a name and a line about it |
| Rename This Preset... | Your own presets only |
| Delete This Preset | Your own presets only |
| Show Presets Folder | Opens the folder in Finder. Copy a preset from there to share it |

There are 1,119 factory presets on 56 processors. Each one has a description and names the technique it rests on, and the app's own tests measure that it does what it says. Move the pointer over the name to read it.

## Moving a control

| Do this | To |
|---|---|
| Drag a knob up or down | Move it |
| [[Opt]]-drag | Move it in steps of 0.1 |
| [[Opt Cmd]]-drag | Move it in steps of 0.01 |
| Double-click a knob | Put it back to its default |
| Double-click the number | Type a value |
| Scroll over it | Move it a little |

Every control glides to its new value, so nothing clicks. A control that does nothing in the chosen mode is dimmed.

## The key input

Compressors, gates and a few others can listen to a track other than their own. For those, a bar at the bottom of the window chooses the track. Set the processor to use its key input as well: **External key** on the Compressor, **Key source** on Dynamics and the Channel Strip.

## Dry/Wet

A bar above every effect's window has a Dry/Wet knob, also for plug-ins from other makers. The dry sound is delayed by exactly the plug-in's own delay, so the two never comb. It is separate from a Mix control inside the plug-in.

## Automation

Every control in the tables can be automated. See [Automation](#automation).

## Reading the tables

Each table gives a control's **range**, its **default** (the value when you insert the plug-in), and what it does. The ranges and defaults are read from the app itself when this manual is made. Where bands repeat, one row speaks for all of them, and the defaults are given band by band.
