# Rumbling in the Benthos: a piece of sea bed that answers

A new Tonkori effect. The title is that of a field study of mantis shrimps off California, which sit in burrows in the sea bed and rumble in low groups of two to four. Squilla is already the animal. This one is the place.

Your sound strikes the ground. The ground carries the wave, slowly, to nine burrows, and in each somebody feels it and answers in a low voice of its own. **Where a burrow lies is when you hear it:** you make a rhythm by placing burrows on a map. They hear each other too, take turns, and make room for your kick and your bass. The hour of the day is a control.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Rumbling in the Benthos**.

**Try it:**
1. Put it on a kick or a drum loop and press Play. The weight falls with each hit, the wave runs out over the ground, and each cast lights up when its turn comes.
2. **Drag a burrow.** It goes from gold ring to gold ring. Each ring is a sixteenth, and the line under the picture shows the pattern. Hold Cmd to leave the rings.
3. **Click a burrow.** It answers by itself.
4. Turn **Chorus** up: their answers set off others. Then drag **the lamp** round the brass track to noon, and they fall silent.
5. Set **A ring is** to **The ground's own** and turn **Soil** from rock down to mud. The same burrows now answer as late as such a ground would have it.
6. **Presets:** Kick and Its Neighbours, Three Against Four, Bass Through the Ground, Steps on the Ceiling, Something Lives Here, The Ground Hums.

## Built

| Part | What it does | How it was tested (group 285) |
|---|---|---|
| When each is heard | In the song's time a ring is a note from 1/32 to 1/4, with triplets. Or the ground's own speed decides | Six burrows answer on their own sixteenths, for a click, a soft stroke and a drum: between 2 ms before and 3.5 ms after. At 44.1, 48 and 96 kHz and at another tempo too |
| The ground | Mud at 18 m/s to rock at 400. Low sounds run ahead of high ones, and your own sound goes through it too | A click ten metres away in soft ground comes as a sweep: 30 Hz after 320 ms, 110 Hz after 440. The ground's own speeds say 316 and 476 |
| The ears | Two hydrophones, from 1.5 m down in the mud to 1.5 m up in the water, up to 4 m apart | A quarter of a wavelength down, to and fro have changed places, as they do in such a wave |
| A rumble | Five harmonics, a pitch that falls and quavers, the burrow's own tube, and its walls rattling | At its pitch within 12 cents. The first of a group is 5.10 dB louder than the next and 91 ms longer. In the animal: 5.1 dB and 92 ms |
| The colony | They set each other off, take turns, give way to what you play, and have a day | Taking turns, no two of 238 rumbles overlap. A full chorus after one knock: 37 groups, then silence, to the bit. At noon: none |
| The window | The sea bed on a stand, in three dimensions, drawn by the plug-in's own code. Every part in it is a control | See below |
| 14 presets, a manual section, a robot step | | Groups 115 and 208; the robot's step runs on this pull request |

**64-bit throughout,** and no delay of its own. With the ground and the rumbles off, the output is the input to the bit. The same song gives the same rumbles every time, in blocks of any length.

**The ground is a wave you can see.** What is drawn is the border between water and mud: a skin of glass, with the wave on it that you hear, at the speed you hear it. The burrows hang from it as casts, as they are really seen: resin is poured in and the mud washed away. Every shape comes from formulas, with no photograph, scan or model of anyone's.

**In plain words under it:** which burrow is at home, its voice and its note, and when it is heard, as a note and in milliseconds. A line of sixteen steps shows the pattern. **To the rings** puts everybody back in time after the weight or the ears were moved.

**What is true of it.** The rumbles, their groups, their day and how far apart the burrows lie are from two field studies of the California mantis shrimp (Biology Letters, 2006; Aquatic Biology, 2011). The ground is a Scholte wave, as it is measured on sea beds: nine tenths of the mud's own shear speed, faster for low sounds because they reach deeper.

## Found and mended on the way

- **In the song's time the two ears stood up to 90 ms apart**, as they would with so slow a wave. On a beat that is two strokes and not one. Now the nearer ear hears each answer on its ring, and the other one later only by what real ground takes, at most 19 ms as the plug-in opens. The second of the three sounds sent on 1 January still had the fault.

## Changed for all the machines in the windows

- A part that lies on a plane can be put where the pointer is, and a picture can carry words. The other machines look and move as before.
- A double click puts a part that moves two ways back in both.

## Deferred

- **Your ears.** It was measured, and looked at as spectrograms. Nobody has listened to it here.
- **How smoothly it moves on your screen.** The picture costs about 120 ms on this bench, which is slow; the Mac is several times faster.
- One ground under the whole session, so that what you play on one track is heard by burrows on another. MIDI out of the answers. A boat that passes at noon.
- The name is the phrase you gave. It is not yet searched in the Canadian Trademarks Database (docs/TRADEMARKS.md).

**Licences:** nothing new. No code, sound or picture of anyone else's.

## How it was tested

On the Linux test bench, before this pull request:
- Group 285: 29 checks, all pass. They hold the sound to the numbers above. In the window, a burrow goes with the hand in one gesture and from ring to ring, a click knocks there and nowhere else, a double click puts it back, the same moment gives the same picture, and the window shuts at once.
- Groups 115 (presets), 199 (every control moved while playing), 208 (the manual), 224 (reset), 250 and 251 (every plug-in's window, Bypass and every control), 255 and 284 (the other machines): all pass.
- The photographing robot: 49 of 49 steps, the sea bed in Ink and in Paper among them.
- The manual's own check: 0 faults.

