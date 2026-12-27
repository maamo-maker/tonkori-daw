# The mixer

The mixer is a desk of three rows, built to be read at a glance. Every strip has the same parts in the same order, and each colour means one thing.

## Open it

{{Window > Show/Hide Mixer}} [[Opt Cmd M]] opens the mixer in its own window, sized for the desk. Put it on another screen and size it as you like. It reopens where you left it. {{Window > Dock Mixer in the Main Window}} puts it back under the tracks.

If it shows long strips instead, {{Window > Classic Console}} is ticked. Click it once.

## The desk

<figure class="wide" data-shot="win-mixer"><figcaption>The mixer in its own window.</figcaption></figure>

<figure data-fig="fig/desk.svg"><figcaption>The desk in plan: three bands, the Control Room and the sidebar.</figcaption></figure>

- **Tracks and inputs** on top.
- **Buses and returns** in the middle.
- **Outputs** at the bottom.
- **The Control Room** and a **sidebar** stand at the right.

Click **Fold** on a band's header and the band becomes a row of meters. **Open** brings it back. A short window shortens the faders first, then folds the outputs and the buses. A docked mixer scrolls.

## One strip

<figure data-fig="fig/strip.svg"><figcaption>A strip in elevation, its parts in their order from the top. At 100 percent a strip is 64 points wide, 88 when wide and 20 when folded, with a fader travel of 200.</figcaption></figure>

From the top: the name tile, with the track's colour along its top edge; routing; four insert slots; sends; pan; mute and solo; record and input monitoring; the fader with its scale and meter; the level and peak figures; and the fold arrow.

Click the small arrow at the foot of a strip and it folds to its meter. No text on the desk is under 10 points.

### The fader

| To | Do this |
|---|---|
| Move the level | Drag the cap |
| Move in steps of 0.05 dB | Shift-drag |
| Return to 0 dB | Double-click the cap, or Cmd-click it |
| Type a level, to 0.01 dB | Double-click the figure under the fader |

A fader moved by automation has a little weight. Under your hand it stays exact.

### Inserts and sends

Click **+** in an insert slot to add a plug-in. See [Plug-ins](#plugins). A slot shows the effect's name, its Dry/Wet when below 100 percent, and a line for its share of the audio time. Right-click a slot for bypass, **Run in its own process**, and removal.

Sends are balanced like faders. A send is pre-fader or post-fader. {{Track > Insert Bus}} [[Opt Cmd T]] makes a bus to send to, and any other track can be sent to as well. {{Window > Routing}} shows every output and send on one sheet. See [Any track into any other](#tracks).

### Every control of a strip

| Control | What it does |
|---|---|
| The name | Double-click to rename. Right-click for the channel menu |
| > Master | Where the strip goes: click to choose the master, a bus, another track or a pair of outputs |
| An insert slot | Click opens or closes the plug-in's window. The dot, or a [[Cmd]]-click, bypasses it. Right-click for the rest |
| + | Adds an insert |
| A send | Drag for its level. Double-click for 0 dB. Right-click for pre- or post-fader, mute and removal |
| Pan | Drag up or down. Double-click for the centre |
| M, S | Mute, solo |
| R, I | Record arm, and input monitoring: automatic, on, off |
| The fader | See above |
| The meter | Click to clear its overs |
| The arrow at the foot | Folds the strip to its meter |

### The sidebar

| Control | What it does |
|---|---|
| Pan law | Linear, which leaves the centre at 0 dB and a centred track bit-exact, or a centre of −3, −4.5 or −6 dB. It belongs to the session |
| RMS +3 dB | Reads RMS so that a sine shows its peak level |
| Overs | How many full-scale samples in a row light an over: 1 to 10 |
| Wide | Wide strips, with room for longer plug-in names |
| Fold inserts, Fold sends | Folds them on every strip |

## The Classic Console

<figure class="wide" data-shot="win-classic-console"><figcaption>The Classic Console.</figcaption></figure>

{{Window > Classic Console}} turns the mixer into long strips, as on a large desk. Each channel has two modules at the top: the [Desk EQ](#fx-eq--desk-eq) and [Desk Dynamics](#fx-dynamics--desk-dynamics), with their knobs on the strip. They are bypassed until you switch them **IN**.

| Control | What it does |
|---|---|
| IN | Switches the module in or out |
| Desk EQ, Desk Dynamics | Click for the module's window, or to put another processor in its place |
| The EQ's knobs | From the top: high gain and frequency, high-mid, low-mid, low, then the two filters |
| The dynamics' knobs | Compressor threshold, ratio and release, then gate threshold, range and release |
| + send | A send to a bus or to another track, before or after the fader |
| + Bus | Makes a new bus |

## What the colours mean

One vocabulary is defined once and supplied by each scheme: mute; solo, and every other change to what you hear, input monitoring among them; cue; record; a held fader group; the bus band; the output band.

Selected strips have no hue: a brighter tile and a light rim. A state that is off keeps its shape in grey. A state that is on is a luminous fill.

## The meters

<figure data-fig="fig/meter.svg"><figcaption>A meter and its three zones. The dots light in ink below −18 dBFS, in ochre through the reference zone, and in vermilion above −3. The line is the exact peak hold.</figcaption></figure>

- A track's meter listens **before** its fader. A bus's and an output's listen **after** theirs.
- The meters hear only what plays. An export or a freeze running beside playback never reaches them.
- **Sample peak** is exact.
- **True peak** is on every output meter, in 64-bit, never under the sample itself: 16 times oversampled at 44.1, 48 and 88.2 kHz, 8 times at 96 and 176.4 kHz, 4 times from 192 kHz.
- **RMS** is exact over 300 ms, plain or with the +3 dB alignment.
- **Overs:** an over is 3 full-scale samples in a row unless you choose 1 to 10. It stays lit until you click the meter.

Bars move on every display frame. Figures change twice a second.

## The backlit display

A blue backlit display shows the state you read: near-black ink on a lit panel, in a dark bezel. A warning is a reversed block. It never takes a click.

| Where | What it shows |
|---|---|
| Top bar | Which mix the faders show |
| Control Room | The main output, its level, the meters' reference, an over |
| Sidebar | The mix, the pan law, the RMS reading, the overs setting |

The display keeps its own blue in every scheme, as a backlit display does. In Signal it is black on a lighter, flat panel.

## The sidebar

**Wide** strips, **Fold inserts**, **Fold sends**, **RMS +3 dB** and **Overs**. The same are under {{Window > Mixer Layout}}.

## The Control Room

The Control Room shows the main output and the master's loudness meter. The master's VU needles are in the [Meter Bridge](#metering) and on the Classic Console.

With an RME interface, Dim, Mono, Speaker B, Talkback and the Main Out level are in {{Window > RME TotalMix FX...}}, with a headphone mix for each musician. See [The interface and TotalMix FX](#rig).

## The Classic Console

{{Window > Classic Console}} shows long strips, each with an **EQ** and a **dynamics** module preloaded and switched out. Any processor of the Tonkori roster can go in either slot.

- The fader is long, with a console law: 0 dB sits at three quarters of the travel.
- Cap colours say what a control does.
- A long strip always keeps its full height. In a short mixer it scrolls up and down as well as across.
- A module at rest costs nothing. It stays off the signal path until you switch it in, from the console or from its own window.

The study behind the faders is in the repository's `docs/FADER-STUDY.md`.

## Relief

With {{Settings > Appearance > Relief}}, the mixer is drawn as plates under one light from above: a scribble strip, a printed fader scale, lamp meters, and a VU needle on the master.

## Presets

{{Track > Presets > Save Mixer Preset...}} keeps the whole mixer's setup, and **Recall Mixer Preset...** brings one back.

## Try it

1. Press [[Opt Cmd M]] and play a session.
2. Fold the Outputs band, then open it.
3. Shift-drag a fader, then Cmd-click it.
4. Open {{Settings > Appearance}} and pick another scheme. The desk redraws in it at once.
