# Factory presets (Build 57)

Every built-in plug-in's factory presets are data: one file per plug-in, `resources/presets/<plug-in id>.json`,
compiled into the app (CMake target `TonkoriPresets`). The plug-in id is the one in its `info()` (`dyn.compressor`,
`fx.reverb`, `strip.desk`). The self-test's group 115 checks every file; each family's own group (116 dynamics,
117 EQ and strips, 118 time, space and creative, 119 mastering, meters and generators) measures what its presets say
they do.

## The file

```json
{
  "plugin": "dyn.compressor",
  "format": 1,
  "presets": [
    {
      "name": "Even Clear Vocal",
      "formerly": ["Vocal: even and clear"],
      "category": "Vocals",
      "description": "Moderate ratio, medium attack: a lead vocal held level without dulling it.",
      "basis": "Tonkori's original set",
      "tags": ["lead", "gentle"],
      "values": { "thr": -22, "ratio": 3, "attack": 8, "release": 140 }
    }
  ]
}
```

- **values**: parameter id to the plain value the knob shows (dB, Hz, ms, %, a ratio; a choice by its index; a switch
  as 0 or 1). A parameter left out takes its default, so a preset says only what it means.
- **formerly**: names the preset had before; templates and saved work that use them still find it. Optional.
- **tags**: words the browser's search also finds. Optional.
- Order in the file is the order in the menu within a category, and the order Previous and Next step through.

## Categories

One of, in the menu's order: Starting Points, Vocals, Drums, Bass, Guitars, Keys & Synths, Strings & Orchestral,
Recording & Mics, Buses & Groups, Mix Bus, Mastering, Post & Dialogue, Broadcast & Delivery, Immersive, Creative,
Test & Alignment, Utility.

## Names

- 2 to 4 words in Title Case, 28 characters at most. Small words (a, and, the, of, on, in, to, for, at, by, with,
  from, or, vs, not) and units (dB, dBFS, dBTP, dBu, kHz, Hz, ms, s, fps, x, m, cm, mm, ft) may stay lower case.
- Lead with the job or the image: "Velvet Lead Vocal", "Snare Crack", "Glue the Bus 2 dB", "Air Shelf 12k". A number
  belongs in the name when it is the point ("Streaming Ceiling -1 dBTP").
- Never a person, a brand, a console, a model number, a platform (a streaming service or a format's trade name), or
  hype ("Pro", "Ultimate", "Magic", "Secret", "Legendary"). Name the target instead: "Streaming -14 LUFS".
  Commercial "signature" presets are licensed partnerships with the engineers; Tonkori's are original, built on
  documented technique, with the technique and its source in `basis`. Group 115 refuses the names it knows.
- Not twice within one plug-in. A family reads as one: "Lead Vocal Intimate", "Lead Vocal Forward".

## Each preset

- **description**: one line, 140 characters at most: what it does and what to adjust first ("set Threshold for 3 to
  5 dB of reduction").
- **basis**: where it comes from: a standard (EBU R128, ATSC A/85, AES TD1008, SMPTE RP155), a documented technique
  (parallel compression, mid-side mastering, the boost-and-cut passive EQ curve), or "Tonkori's original set". The
  family's research note in `docs/presets/` lists the sources.
- Plays the reference programme (group 115) finite and within 18 dB of the input's peak, unless it is a generator,
  a test signal or in Creative.
- Where its intent can be measured, the family's group measures it: a compressor's gain reduction on the reference
  loops, an EQ's curve on a swept sine within 0.5 dB of what the description says, a reverb's RT60 and pre-delay within
  10 %, a delay on the beat at 120 BPM, a limiter's ceiling as true peak, a delivery preset's loudness.

## How many

These are floors, not ceilings: more is welcome wherever each preset is distinct and useful (the self-test rejects
near-duplicates).

| Plug-ins | At least |
|---|---|
| Dynamics, EQ, reverb, delay, mastering, strips | 30 each (Graphic EQ, Match EQ, Limiter and De-esser 16 to 24) |
| Creative and modulation (Parhelion, Flanger) | 24 |
| Stereo and spatial (MS Encoder, Spot Aligner, Imager, Binaural) | 16 |
| Meters, generators, utilities | 8 where the controls allow, on delivery and alignment standards |
| Whole chains (track presets in the library) | about 50: vocal chains, drum and mix buses, mastering, post |

## Who writes which (Build 57)

| Family | Plug-ins | Lane | Research note |
|---|---|---|---|
| Dynamics and delays | dyn.dynamics, dyn.compressor, dyn.bridge, dyn.valve, dyn.opto, dyn.transient, dyn.deesser, dyn.limiter, fx.delay, fx.echo, fx.flanger | B | `docs/presets/RESEARCH-dynamics.md` |
| EQ, strips and stereo | eq.parametric, eq.graphic, eq.precision, eq.passive, eq.dynamic, eq.match, strip.channel, strip.desk, strip.deskEq, strip.deskDyn, spatial.ms, spatial.spot, master.imager | C | `docs/presets/RESEARCH-eq-strips.md` |
| Rooms and the IR library | fx.reverb, fx.space (and its room simulator and IR library, group 120), fx.halo, Binaural | D | `docs/presets/RESEARCH-time-space.md` |
| Mastering, meters, generators, chains | master.shaper, master.multiband, master.exciter, strip.bus, util.redither, meters, gen.tone, gen.function, track presets | Main line | `docs/presets/RESEARCH-mastering.md` |

Each lane writes only its own files, so the families never conflict.

## In the app

The plug-in window's preset button names the preset loaded, with "*" once a setting has moved from it; the arrows
either side step to the previous and next (factory, then yours, wrapping round). Its menu: Find a Preset... (search
every preset by name, category, tag, description or basis; choosing one loads it, so the arrow keys audition them),
the factory presets by category, yours, Save Preset As... (with a line about it), Rename This Preset..., Delete This
Preset, Show Presets Folder. Yours are `.tkpreset` files in `~/Library/Application Support/Tonkori DAW/Presets/<id>`.

## Renaming a preset

Session templates (`src/model/Templates.h`) and factory chains name presets. When a preset is renamed, its old name goes
into its `formerly` list, so everything that named it still finds it. Group 115 checks the templates; group 119 checks
the chains.

## Factory chains

`resources/chains/factory-chains.json`: whole insert chains for a track, named and described like presets, each a list
of Tonkori processors with the factory preset each one loads:

```json
{ "format": 1, "chains": [ { "name": "Master Streaming", "category": "Mastering", "description": "...", "basis": "AES TD1008",
  "inserts": [ { "plugin": "eq.precision", "preset": "Mastering Polish" }, { "plugin": "strip.bus", "preset": "Streaming Ceiling -1 dBTP" } ] } ] }
```

Track > Presets > Add Factory Chain... lists them by category; the chosen chain goes onto each selected audio track
before the fader, after the inserts already there, in one Undo step. Your own chains are track presets in the library.
