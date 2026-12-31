# Squilla: a mantis shrimp's strike, and the mantis shrimp is the plug-in

A new Tonkori effect. Its window is a peacock mantis shrimp in three dimensions, and its body is the controls. This is the first of a series of animals.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Dynamics > Squilla**.

**Try it:**
1. Put Squilla on a drum track and press Play. Each hit throws the club.
2. Drag the club up or down for Strike. Drag the saddle above it for Load, the bubble for its size, the orange scales, the spotted shield, the abdomen or the tail for theirs.
3. Drag the water to turn the animal. Double-click the water to turn it back.
4. **Presets**: Snail Shell on a snare, Burrow on a kick, Ambush on hats, Threat Display for everything at once.

## Built

| Part | What it does | How it was tested (group 254) |
|---|---|---|
| Saddle | A spring that fills over Load (5 ms to 2 s). Each hit spends it | Load 2 s: the fourth of four quick hits is raised by what 250 ms puts back, within 1 dB |
| Dactyl | The blow: the attack raised by up to 12 dB. Smasher is blunt; Spearer is up before the hit and gone after it | Strike 100 %: +10.1 dB over a hit's first 10 ms, its sound from 150 ms on within 0.1 dB |
| Cavitation | The second blow: a bubble's ring, 0.2 to 30 ms after the hit or a note after it. Depth raises its pitch and dulls the top | It begins on the sample asked for, at 3.26 / radius in metres × √pressure hertz, within 1 % |
| Rumble | A low voice, 20 to 60 Hz or in a key, once or in groups a sixteenth apart | Second harmonic 0.6 of the first; three swells 125 ms apart at 120 BPM and no fourth |
| Fluoresce | The top of the sound given back an octave and two octaves lower | 8 kHz comes back at 4 and 2 kHz; 1 kHz does not |
| Helicoid | Up to 12 layers of turned phase: peaks lower, tone unchanged | Forty partials cresting together: 0.50 to 0.26; every partial within 0.01 dB |
| Telson | A true-peak ceiling, -12 to 0 dBTP | Read at 32 points a sample, every part at its most: never over it |
| The window | The animal, drawn by the plug-in's own code on a thread of its own | See below |
| 12 presets, a manual section, a robot step | | Groups 115 and 208; the robot's Squilla step in Ink and Paper |

**64-bit throughout.** The sound is rendered in 64-bit from input to output. With Strike and Fluoresce at 0, no layers and nothing over the ceiling, the output is the input to the bit, 300 samples later at 48 kHz (6.25 ms, which the app makes up for).

**The animal.** Modelled from the published descriptions of *Odontodactylus scyllarus*: every surface comes from formulas, with no photograph, scan or model of anyone's. The spring glows and the arm draws tight as it loads; a hit throws the arm on the nearer side; the bubble swells, falls in and rings; the shield glows with the low voice; one band of the abdomen lights for each layer; the tail lights, with the amount in dB, as the ceiling works. It follows the colour scheme: deep water in the dark ones, a pale ground in the light ones.

## How it was tested

On the Linux test bench, before this pull request:
- Group 254: 38 checks, all pass. 28 are the sound, 10 the window: the model is sound; the picture is the same to the byte each time; every part can be dragged, and each drag is one gesture for automation; the arm answers the sound; words over the picture read at 4.5 to 1 or better in all 8 colour schemes; twelve more hits draw nothing anew once three have been seen; the window shuts at once.
- With it, groups 115 (presets), 199 (every control of every effect moved while playing) and 224 (reset): 55 checks, all pass.
- The memory and undefined-behaviour checkers over group 254: no report. The sound engine alone, 480 runs of random settings, block sizes, rates and channels: no report, no sample over 0 dBFS. The thread checker over the window: nothing in Squilla's own code; seven reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound: 1.1 % of one core as it opens, 1.7 % with every part on (stereo, 48 kHz, on the test bench).

**Not tested yet:** the Mac build and the robot's step, which run on this pull request. Nobody has listened to it on the studio's speakers.

## Deferred

- The eye (choosing which sounds are struck, scanning the 12 bands, width by twist) and the picture side for video tracks: the next two stages.
- A search of the Canadian Trademarks Database for the name. No audio product called Squilla was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the window: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.
