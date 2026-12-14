# Build 64, item 64.2 (lane D): Tonkori Miniatures

Thirteen small plug-ins, each built on one idea, 64-bit throughout, each instance one of a kind.

The owner's request (13 December 2026): "research all of teenage engineering devices and lets create a set of plugins
inspired by their designs visually and sonically. schedule this with the next build iteration." Then: "64 bit and
make the plugins unique. One of a kind. like Teenage Engineering".

The research is `docs/RESEARCH-MINIATURES.md`. The reading taken from it:

- Their devices are admired because nothing else is like them. So the set takes how they work (one idea per
  machine, four controls, a picture that plays, things you hold) and applies it to subjects of its own.
- No Miniature looks like, is named after, or samples a device of theirs (section 5 of the research).
- The set's own subject: **each Miniature is one piece of the physical world that you can play.** Kelvin started it
  with temperature. These add distance, tape, a spring, a pendulum, held moments, memory, strings, glass, skin,
  breath, voices, a flock and orbits.

## Where it stands (main at Kelvin, b530971)

- Tonkori has 43 built-in processors (`src/fx/FxRegistry.cpp`, meters and generators included) and none is an instrument. `fx::Processor` takes no
  notes (`acceptsMidi` false, `isInstrument` false in `src/fx/FxCore.h`). A MIDI track made by importing a MIDI file
  gets the engine's stock synth (`te::FourOscPlugin`).
- It has no tape machine, no spring, no held performance effects, and no way to get back what was played and not
  recorded.
- Kelvin (`src/fx/KelvinDsp.h`, group 140) is the model: the DSP in standard C++ doubles with no JUCE, a mapping from
  one physical quantity, every number in its description measured.

## Rules for every Miniature

1. **One idea.** The name suggests it without describing it; a name that describes the product cannot be registered.
2. **Four controls on the face.** Anything else is under the lid (a second page of at most six settings).
3. **A picture that plays.** The top of the window is a stage, drawn from the DSP's own state, never a decoration:
   the reels turn at the tape's speed, the pendulum is the pendulum that moves the filter.
   - Graphics priority as the standing rule has it: fine detail, legibility and intelligibility first, then beauty.
   - Drawn on the display's refresh through `ui::Frame` (Build 63). With Settings > Appearance > Motion on Reduced,
     the picture updates without easing.
   - It never costs the audio thread anything: the DSP publishes a few numbers, lock-free.
4. **64-bit from the first sample in to the last sample out.** Every oscillator, delay line, filter, resonator, sum
   and gain is a double. `processesInDouble()` is true. The precision policy applies in full.
5. **One of a kind.** Every instance gets a serial: a 64-bit number made when it is created, saved with the session
   and shown on a small plate on its face.
   - The serial sets that instance's tolerances: a few small, stated offsets, as two real machines of one model differ.
     Each plug-in lists which, and the band each stays inside.
   - The same serial gives the same sound, sample for sample, on any Mac.
   - Under the lid: **Recast** (a new serial; one Undo step), **Match Serial...** (type another instance's), and
     **Exact** (tolerances off: every instance identical).
   - Presets never change the serial.
6. **Hands.** Every Miniature has at least one thing you hold: it acts while held and stops when released. Held with
   the mouse, a computer key while its window is in front, or (once the instrument path is in) a MIDI note. Each is a
   switch parameter, so holding it while automation records writes it to the track.
7. **Honest about what it is.** Each is a mapping from the physics it borrows, as Kelvin is. The header comment says
   which formulas are used and where the mapping stops being a simulation.
8. **One face for the family.** One window size, the stage above, the four controls in a row below, the plate at the
   lower right. Each control position has a role (how much, what shape, how long, mix) and a colour for that role
   taken from Tonkori's current colour scheme, so the colours mean the same thing on every Miniature.
9. **Presets as data** (`docs/PRESETS.md`): at least 12 each, named by the guide, each number in a description
   measured.
10. **Own code only.** No samples are shipped. No new dependency. Published formulas and standards only.

## Stage 1: six effects (no new plumbing)

Menu: Plug-ins > Tonkori Built-in > Miniatures.

| Id | Name | The idea | Face | Hands | The serial sets |
|---|---|---|---|---|---|
| `fx.earthshine` | **Earthshine** | How far away the sound is: 1 m to 384,400 km, on one control | Distance, Weather, Return, Mix | Call (the far end answers while held) | The path's fading pattern |
| `fx.permeance` | **Permeance** | A tape machine whose reels you hold | Speed, Wear, Level, Mix | Brake, Reverse, Half, Loop; drag a reel to scrub | Azimuth, wow rate, head-bump frequency (each within 5 %) |
| `fx.springtide` | **Springtide** | A spring tank you can kick | Springs, Tension, Drive, Mix | Kick | Each spring's length (within 3 %) |
| `fx.escapement` | **Escapement** | A double pendulum moves two resonant filters | Length, Push, Friction, Depth | Nudge | Where the pendulum starts |
| `fx.noctiluca` | **Noctiluca** | Sixteen things that happen only while you hold them | Rate, Depth, Tone, Mix | The sixteen pads | The order Shuffle plays its slices in |
| `fx.palimpsest` | **Palimpsest** | It remembers the last minutes, recorded or not | Back, Length, Speed, Mix | Loop, Drift; drag the reel | Drift's choice of fragments |

**Earthshine.** What the path does to the sound, stage by stage, as the control passes it:

- 1 m: nothing. The output is the input, bit for bit.
- Up to about 1 km, air: the sound arrives late by the distance beyond 1 m over the speed of sound (343.2 m/s at
  20 °C: 0.997 s at 343.2 m, 2.911 s at 1 km; counting from 1 m keeps 1 m bit for bit), and the air takes the top end by ISO 9613-1, which `RoomSim.h` already has. Weather is
  humidity and turbulence.
- 1 to 100 km, a telephone line: the 300 to 3,400 Hz voice band, 8 kHz sampling and 8-bit µ-law (ITU-T G.711).
- 100 to 10,000 km, shortwave: a narrow AM channel, two-path fading that sweeps a comb through the sound, static.
  Static is added only when Weather is above zero.
- 384,400 km, the Moon: the reply comes back 2.5644 s later (twice 384,400 km at the speed of light), thin and
  fluttering.
- Level does not fall with distance unless "Level follows distance" is on, under the lid.
- Return is how much comes back from the far end (an echo at the round-trip time).

**Permeance.** Speed runs from 4.76 to 38.1 cm/s. The head bump and the top-end loss move with it, as they do on tape.
Wear takes the machine from new to tired: wow, flutter, drop-outs and hiss together. Level is how hard the tape is
hit. Brake lets the reels coast down with their inertia and spin back up. The picture is the two reels at their true
turning rates, the full one slow and the empty one fast.

**Springtide.** One to three springs. An echo in a spring is a chirp, because a spring passes some frequencies faster than
others; Tension sets how fast and how long. Kick strikes the tank.

**Escapement.** The lower arm swings from the upper arm. A gentle Push gives a steady swing at 2π√(L/g) (2.006 s for
1 m), which can lock to the tempo. A hard Push gives chaos that never repeats but is the same every time from the same
start. Each arm's angle moves one filter. The picture is the pendulum with a fading trace of its tip.

**Noctiluca.** Sixteen pads: Repeat (its length is Rate), Double Speed, Half Speed, Reverse, Brake, Octave Down, Octave Up,
Sweep Down, Sweep Up, Pump, Chop, Throw (an echo send that stays open only while held), Crush, Spin, Freeze, Shuffle.
All locked to the tempo. Shift-click latches a pad. With nothing held, the output is the input.

**Palimpsest.** It keeps what passes through, always, playing or stopped: 2 to 30 minutes, with the memory it uses shown
in megabytes. Back winds to any point in it. **Lift to Timeline** puts the chosen stretch on the track as an audio
clip. Drift makes a slow drone out of fragments of the memory.

## Stage 2: Tonkori's first instruments

**The instrument path first.** `fx::Processor` learns to take notes: note on and off at their exact samples, sustain
pedal, pitch bend, mod wheel, channel pressure; a voice allocator; listed under Instruments; one can sit on a MIDI
track in the instrument's place. The same path lets a MIDI note hold a Hand on any Miniature.

Menu: Plug-ins > Tonkori Built-in > Instruments.

| Id | Name | The idea | Face | Hands | The serial sets |
|---|---|---|---|---|---|
| `inst.quintile` | **Quintile** | Plucked strings over one hollow body, with five open strings that ring in sympathy | Pluck, Body, Sympathy, Decay | Strum (the five open strings) | Each string's stiffness and fine tuning (within 2 cents) |
| `inst.nodaline` | **Nodaline** | Bars, plates, bowls and bells, struck or bowed | Material, Shape, Strike, Ring | Bow | Each mode's frequency (within 0.5 %) |
| `inst.drumlin` | **Drumlin** | Eight drums from one membrane | Size, Bend, Rattle, Damp (for the chosen drum) | The eight pads | Each drum's mode spread (within 1 %) |
| `inst.levanter` | **Levanter** | One breath in one pipe | Breath, Bite, Bore, Bell | Breath (hold and it blows) | The reed's stiffness (within 3 %) |
| `inst.cantoria` | **Cantoria** | Up to six singers who share out the chord you hold | Vowel, Singers, Air, Ensemble | Hum (mouths closed while held) | Each singer's vibrato and formants (within 3 %) |
| `inst.volery` | **Volery** | A flock of small tones that gathers on the note you play | Flock, Pull, Scatter, Wind | Startle (they fly apart, then come back) | Where each one starts |
| `note.ephemeris` | **Ephemeris** | Planets circle; a note sounds each time one crosses a line | Year, Spacing, Eccentricity, Lines | Hold (keep the planets when keys lift) | Each planet's starting place |

- **Quintile.** Waveguide strings. Pluck is where and how hard: a thumb near the middle to a nail by the bridge.
  The five open strings are tuned under the lid and ring when a played note shares a partial with them. It is in the
  spirit of instruments played on open strings, and does not claim to be any one of them. The tunings
  offered are researched, with sources, before they are named.
- **Nodaline.** Modal synthesis: a bank of resonators at the ratios the shape gives. A free bar rings at 1 : 2.757 :
  5.404 : 8.933. Material sets how each mode dies away, from wood to glass to bronze.
- **Drumlin.** A round membrane rings at 1 : 1.593 : 2.136 : 2.295 : 2.653 : 2.917. A harder hit stretches the skin, so
  the pitch starts high and falls. Rattle adds snares.
- **Levanter.** A reed against a pipe, one note at a time, legato. A straight Bore gives the odd harmonics, a cone gives
  them all. Below a threshold of Breath there is no tone, only air.
- **Cantoria.** Each singer has a range. Hold a chord and each takes the nearest free note in their range; change the
  chord and each moves by the smallest step. Vowels are formant filters over a voiced source; the formant tables are
  researched, with sources, before the build.
- **Volery.** Up to 64 small tones a note, flocking in pitch and position. Pull at full gives a unison; at zero, a
  cloud.
- **Ephemeris.** The notes you hold become planets. Year is the inner planet's period in bars. Spacing sets the ratios
  between the periods, so the planets make polyrhythms. With Eccentricity, each planet runs fast near the sun and slow
  far from it by Kepler's equation, which swings the rhythm between the Lines. It plays the instrument after it. If
  the audit finds no place for a note tool before an instrument, it ships as the Player page of the six instruments,
  and the stand-alone tool is Deferred.

## Audit first (no code)

Report in the pull request before building:

1. How a native processor reaches a track today (`te::ExternalPlugin` with a Tonkori description), and what has to
   change for one to be an instrument and to receive notes.
2. Whether a note tool can sit before an instrument on a MIDI track.
3. How a plug-in can put a clip on the timeline (Space's capture hook is the nearest thing), for Lift to Timeline.
4. Where the plug-in menu's categories are listed (`src/plugins/PluginLibrary.h`), to add Miniatures and Instruments.
5. The free self-test groups. This plan uses 150 to 164; take the next free block if another pull request holds them.

## Tests (written first)

Group 150, the family's rules, run on every Miniature:

- **64-bit.** A change of 1e-12 in the input reaches the output in proportion (Kelvin's test).
- **Serial.** Two instances with the same serial: the same output, sample for sample. Two different serials: the
  outputs differ, and every listed tolerance is inside its band. Exact on: any two instances are identical.
- **Serial kept.** It survives save and reopen, duplicate track, and a preset change. Recast changes it; Undo brings
  the old one back.
- **Hands.** Each held control acts within one block of being pressed and is back to rest after release within its
  stated time. Held while automation records, it is written to the track and plays back the same.
- **Safe.** Two minutes of random settings every block: finite, bounded, nothing allocated on the audio thread.
- **Mix at zero** (effects): the output is the input, exactly, at the reported latency.
- **Face.** Four controls on the face; at most six under the lid; the picture's numbers change when the sound does.

Each Miniature's own group measures what its description states:

| Group | Miniature | Measured |
|---|---|---|
| 151 | Earthshine | At 1 m, a null. Arrival at 10, 100 and 343.2 m within one sample of (distance - 1 m) over 343.2 m/s. Top-end loss at 1 km within 0.5 dB of ISO 9613-1 at 1, 2 and 4 kHz. Telephone: −3 dB at 300 and 3,400 Hz within 10 %. The Moon: 2.5644 s within 1 ms. No static at Weather zero |
| 152 | Permeance | Half is 12 semitones down, exactly. Reverse matches the input reversed (correlation above 0.99). The head bump's frequency doubles when Speed doubles. Wow and flutter on a 3,150 Hz tone within 10 % of the figure each Wear setting states. Brake's fall time as stated, within 10 % |
| 153 | Springtide | Echo spacing as each spring's length states. Later echoes are longer chirps. Decay time as Tension states, within 10 %. Kick with no input makes sound and stays under 0 dBFS |
| 154 | Escapement | A gentle swing's period within 1 % of 2π√(L/g). With no friction, energy constant within 0.1 % over 60 s. The same start gives the same 60 s, sample for sample. Each filter's centre follows its arm |
| 155 | Noctiluca | Nothing held: a null. Repeat at an eighth at 120 BPM loops 250 ms exactly. Half and the octaves within 5 cents. Release returns to the dry sound within 5 ms with no click |
| 156 | Palimpsest | After 60 s of a known signal, Back 10 s nulls against the input 10 s earlier. Memory shown equals the bytes held. Lift to Timeline's clip nulls against what passed |
| 157 | The instrument path | A note at sample k sounds at sample k. A4 is 440 Hz within 0.1 cent. Sustain, bend and all-notes-off behave. A stolen voice makes no click |
| 158 | Quintile | Tuning within 1 cent from C2 to C6. A pluck at the middle drops the even harmonics by 20 dB. An open string rings when a played note shares a partial and stays 20 dB quieter when none does. Decay as stated, within 10 % |
| 159 | Nodaline | Each shape's modes within 1 % of its stated ratios. A strike on a mode's node drops that mode by 20 dB. Decay by Material as stated |
| 160 | Drumlin | Modes within 1 % of the membrane's ratios. A harder hit starts higher by the stated amount, within 20 %. Louder never gets quieter |
| 161 | Levanter | Straight bore: even harmonics 20 dB under their odd neighbours. Cone: within 10 dB. In tune within 5 cents over three octaves. Silence below the Breath threshold |
| 162 | Cantoria | Each vowel's first two formants within 5 % of the table, for the bass and the soprano. Every singer stays in range. From one chord to the next, the total movement is the least possible |
| 163 | Volery | Pull at full: every tone within 2 cents of the note after 2 s. Level within 1 dB from one tone to 64 |
| 164 | Ephemeris | Every note within one sample of its planet's crossing. At Eccentricity 0.3 with four Lines, the quarter-turns take 0.156, 0.344, 0.344 and 0.156 of the period (Kepler's equation) |

Also:

- Group 115 checks every preset file as it lands. Each family of presets is measured in its Miniature's own group.
- Robots, in lane D's own include: open each Miniature, photograph its face in the light and dark schemes for the
  owner, hold a Hand, Recast and Undo.
- Before each push: the lane's groups, group 69, the menus, File-menu and MIDI robots, `scripts/check-mac-traps.sh`.

## Order and delivery

One pull request per stage, each carrying its release notes (Built, Deferred, how tested, the menu path, licences).

1. The audit, groups 150 to 156 written, then the six effects. Aimed at Build 64.
2. Group 157 and the instrument path, then the six instruments and Ephemeris. Aimed at Build 64; whatever is not green
   when Build 64 is cut rides in Build 65, which is open.
3. Within each stage the order is the table's. A Miniature that is measured and green is not held back by one that
   is not.

## Done when

- A session with one of every Miniature plays for ten minutes with no drop-out on the Mac Studio.
- Saved, closed and reopened, it renders the same file, sample for sample.
- Opened on a second Mac, the same again.
- Every figure in every description and preset is one a test measured.

## For the owner to try (stage 1)

1. On a track, choose Plug-ins > Tonkori Built-in > Miniatures > Earthshine. Turn Distance from 1 m to the Moon.
2. Add Permeance. Hold Brake. Then drag a reel with the mouse.
3. Add Springtide and click Kick.
4. Add Palimpsest, play for a minute without recording, turn Back, then click Lift to Timeline.
5. On any of them, open the lid and click Recast. Listen for the small difference. Edit > Undo brings the old one back.

## Deferred from the start

- Audio Unit and VST3 versions: these are Tonkori's own, as Kelvin is.
- A sampler, a vocoder and a patchable modular: each is its own piece of work.
- Radio and microphone as modulation sources.
- A hand crank or other hardware.

## Licences

No new dependency. The formulas are published physics and standards (ISO 9613-1, ITU-T G.711, Kepler's equation, the
modes of bars and membranes), written in Tonkori's own code. Nothing about the project's licence or its
non-commercial status changes.
