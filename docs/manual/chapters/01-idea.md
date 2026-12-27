# The idea

Tonkori DAW began as one studio's own workstation. It was built for one rig, a Mac Studio and an RME MADIface, and it is tested on that rig before every release. It is a personal tool and not a commercial product. This chapter says what it is trying to be, because the rest of the manual follows from it.

## One object model, several views

A session holds one set of tracks and clips. The arrangement, the mixer, the MIDI editor, the take lanes and the note editor are views of those same objects. Nothing is copied from one view to another, so an edit made in one is already made in all of them.

Every capability comes from a mechanism borrowed from one of five DAWs. Each chapter of this manual names where its mechanism comes from, under its title.

| From | The mechanism | Where it sits |
|---|---|---|
| Reaper | One uniform track type, any routing, every action a command that a macro or a script can run | The spine |
| Pyramix | A high-rate engine up to DXD, source-destination editing, immersive buses | The engine |
| Pro Tools | The edit grammar: Shuffle, Slip, Spot and Grid, playlists and comping | Editing |
| Ableton Live | Warp and the default keys. The clip launcher, a second view of the same clips | The view |
| RipX | Audio decomposed into note objects you can edit | The data |

## Transparent until touched

The new idea is how decomposition is kept honest. The original audio is always the source of truth. The notes found inside it are a layer derived from it. What plays is worked out by one rule:

    output = original − (edited notes, as they were) + (edited notes, resynthesized)

<figure data-fig="fig/render-rule.svg"><figcaption>The render rule. Audio you have not edited plays bit for bit, so an artifact can only appear where a note was actually changed.</figcaption></figure>

Untouched audio stays bit-identical, and the app proves it: a null test of unedited material is part of every build's self-test. You meet this rule in [Notes inside audio](#notes).

## The engine

The engine follows the Pyramix profile and goes past it where the arithmetic allows.

- **64-bit float from end to end.** Every buffer between processors, every Tonkori processor, the faders, sends, returns, buses and the master. Audio is 32-bit only where it meets the outside: the audio device, a take being recorded, and a file written as 32-bit.
- **A unity path.** The master sits at 0 dB, the pan law is linear, and no fade is added on its own. An untouched clip renders bit-identical.
- **Recording** as 32-bit float WAV at the device's rate, up to 384 kHz (DXD).
- **Conversion on import.** A file at another rate than the session's is converted once, by a 140 dB converter, so playback never resamples.
- **DSD** comes in as DXD, the way Pyramix edits it, and goes out again as DSF or DSDIFF.
- **Real-time threads** join Core Audio's audio workgroup, so helper threads are scheduled against the device's deadline.

> **Note** What 64-bit buys is headroom in the arithmetic of a mix: long plug-in chains, many buses, tighter null tests. Recording quality is set by your converters. The figures are in the repository's `docs/PRECISION.md`.

## An interface designed as a building

The look has a name in the source code: the Fourth Pavilion, after Le Corbusier, Toyo Ito and Peter Zumthor. It has a few rules, and this manual is laid out by the same ones.

- **One measure.** Every size comes from Le Corbusier's two Modulor ladders. A track is 33, 53, 86 or 140 high. A track header is 226 wide, the Inspector 296, the ruler 53, the status bar 27.
- **One light, from above.** A raised part catches it along its top edge. A sunk part is shaded under its upper edge.
- **Three heights only:** the floor, the plate and the control.
- **Shadow joints.** Parts meet at a dark hairline with a lit lip, never at a drawn border.
- **What is on gives light.** Meters, lamps and the lit edge of a selection glow. What is off is a dark aperture.
- **Colour has a job.** Vermilion means recording, the top 3 dB of a meter, and overs. Ochre means the reference zone and warnings. Neither is used for anything else.

<div data-ref="measures"></div>

The two ladders, in points. [Appearance and settings](#appearance) shows the eight colour schemes built on them.

## How this manual is arranged

It follows the work: begin, edit, record, notes and MIDI, mix, picture and space, deliver. Then come the chapters that keep a session safe, and the reference: [every menu](#menus) and [every key](#shortcuts).

Three conventions are used throughout.

- A menu path reads {{Window > Show/Hide Mixer}}.
- A key reads [[Opt Cmd M]]. Keys are those of the Ableton Live set, the default. The reference chapters show the other three sets.
- "Right-click" also means Control-click or a two-finger tap.
