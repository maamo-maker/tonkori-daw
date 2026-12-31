# Milnesium: a tardigrade that puts time to sleep, and Squilla drawn anew

A new Tonkori effect, the second of the animal series. Its window is a tardigrade in three dimensions, and its body is the controls. When its water runs out it dries, sleeps, and holds one moment of the sound for as long as you like. A drop of water, and the sound goes on from where it stopped.

Squilla (#124) is in the app already. This pull request gives it its new picture.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Milnesium**.

**Try it:**
1. Put Milnesium on a track with a voice, strings or a pad, and press Play.
2. Click **the sun** beside the animal. It dries, and one moment of the sound is held.
3. Click **the drop**. It wakes, and the sound goes on from where it stopped.
4. Drag the body up or down for Water, the head for Present, the mouth for Partials, the legs for Pace, the claws for Ground.
5. Drag the moss to turn it. Double-click the moss to turn it back.
6. **Presets**: Drop of Water, Asleep in the Moss, Beat Stutter, Sleepwalk in Eighths, Cosmic Rays.

## Built

| Part | What it does | How it was tested (group 275) |
|---|---|---|
| Water | Less of it keeps fewer partials and draws the sides in. At 10 % and under, time stops over Drying | Full, the output is the input to the bit. Asleep, a held chord stays within 0.09 cents and 0.06 dB for half a minute |
| Waking | Where it stopped, and late from there; there, and hurrying after the present; or in the present | After 32 seconds asleep it still goes on from its place. Hurrying at 1.5 times the speed, each note is within 0.4 cents |
| Its walk, asleep | Eight legs, each with a moment of its own, in the animal's order: back to front, six footfalls to a round | At 3 footfalls a second, within 0.7 ms; on eighth notes, within 1.8 ms of the song's grid |
| Ground | Hard: separate grains. Soft: one sound | -94.5 dB between steps on hard ground; -8.1 dB at the thinnest on soft |
| Radiation, Shield | Holes and scraps, some backwards; attacks kept as they were | With the shield full, the first tenth of a second of every hit is untouched, to the bit |
| Dry spells | It sleeps by itself through the last part of every beat, bar or bars | Asleep there and only there; the rest is the input, to the bit |
| The window | The animal, the drop and the sun, drawn by the plug-in's own code on a thread of its own | See below |
| 12 presets, a manual section, a robot step | | Group 115. Group 208 and the robot's Milnesium step, in Ink and Paper, run on this pull request |

**64-bit throughout.** The sound is rendered in 64-bit from input to output, the transforms too. It is delayed by 91 ms at 48 kHz, which the app makes up for.

**The pictures of both animals are drawn anew, in far finer detail.**
- **Milnesium:** pores, folds and freckles in its skin, and through it the golden cells, green gut and round throat a real one shows. Six soft flaps and six feelers round its mouth; two long and two short claws on each foot. It stands on moss, leaf by leaf, with dew. The drop bends the moss behind it and gathers the light. Dried, its skin folds deep.
- **Squilla:** pits and marbling in its shell, facets in its eyes, veins in its paddles, soft shadows. Its eyes are larger than life. It stands on sand drawn grain by grain, with shells, stones, starfish and corals, under the net of light a rippled surface throws.
- **Quick, then fine:** a picture follows the hand at once, and is drawn again in full detail when the hand rests. Every surface comes from formulas, with no photograph, scan or model of anyone's.

## How it was tested

On the Linux test bench, before this pull request:
- Group 275 (Milnesium): 45 checks, all pass. Group 254 (Squilla): 40 checks, all pass. Both hold the picture to the same bytes each time, every part under the pointer, one gesture for each drag, and words that read at 4.5 to 1 or better in all 8 colour schemes.
- New for the pictures: a quick one within a quarter of a second of a turn on the test bench, then the fine one; the sea floor the same to the bit when its drawing is broken off and taken up again; the windows shut at once whatever they are drawing.
- With them, groups 115 (presets), 199 (every control of every effect moved while playing) and 224 (reset): 17 checks, all pass. The manual's own check: 0 faults.
- The memory and undefined-behaviour checkers over both groups: no report. Milnesium's sound engine alone, 320 runs of random settings, block sizes, rates and channels: no report. The thread checker over both windows: nothing in their own code; five or six reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound: 0.1 % of one core awake, 0.4 % asleep, 2.9 % walking fast with radiation (stereo, 48 kHz, on the test bench).
- Cost of the picture: on the test bench's two slow cores the full detail takes about 15 seconds to finish after the window opens. A steady walk is drawn once and then kept.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Milnesium on the studio's speakers.

## Fixed on the way

- A pass of the moss or the sea floor that was broken off and taken up again lost part of its blur. Found by its test, before it reached a build.

## Deferred

- The other animals of the series (vampire squid, cuttlefish, nautilus, octopus), which start from the same studio.
- A search of the Canadian Trademarks Database for the name. No audio product called Milnesium was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.
