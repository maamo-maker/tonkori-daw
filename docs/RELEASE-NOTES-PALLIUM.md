# Pallium: a vampire squid that turns sound inside out

A new Tonkori effect, the third of the animal series after Squilla and Milnesium. Its window is a vampire squid in three dimensions, in the deep, and its body is the controls. Pull its cloak up, and the sound turns inside out: the quiet comes forward and the hits sink. What has ended goes on glowing.

It starts from Milnesium's branch (#127), so this pull request holds that one's changes too until #127 is merged.

**Where it is:** an insert's **+**, then **Tonkori Built-in > Creative & Multi-FX > Pallium**.

**Try it:**
1. Put Pallium on a drum recording or a voice, and press Play.
2. Drag **the web** between its arms up. That is Turn. At half way the room is as loud as the hits; at the top it has taken their place.
3. Double-click the web, then drag **a light at the end of an arm** up. That is Glow. Stop the song, and the last notes go on glowing.
4. Drag **the mantle** above its eyes for a cloud of sparks from each hit, and **the thread** for the snow that falls on the bar.
5. Drag the water to turn it. Double-click the water to turn it back.
6. **Presets**: Inside Out, The Room Comes Forward, Two Minutes of Glow, Flashing in Quarters, Snowfall Every Two Bars.

## Built

| Part | What it does | How it was tested (group 277) |
|---|---|---|
| Turn, Quickness, Air | In 30 bands the quiet is raised and the loud sinks | A part 40 dB over another is 20.4, 0.8, -19.7 and -39.6 dB over it at 25, 50, 75 and 100 % (20, 0, -20 and -40 asked). At 0 the output is the input, to the bit |
| Loudness | Turned, the whole stays as loud as it was | Held chords within 0.2 dB; drums within 1.6 dB |
| Glow | Each note leaves a light at its own pitch when it stops, for up to two minutes | While the chord sounds the lights change it by 0.00 dB. After it they are within 0.2 cents, and fade within 0.04 dB of the rate asked |
| Many lights | Together never louder than the music was | Forty notes left glowing: 0.3 dB from its loudest |
| Flashing | One to three times a second, or on the song's notes | On its beat within 1 ms at 150 BPM |
| Cloud | Up to 1,000 sparks from each hit | 10, 250 and 1,000 at 10, 50 and 100 %; all 16 hits of 16 found |
| Snow | What the hits leave is gathered, and falls on the bar | Nothing heard before the bar; falls in pitch as it goes |
| The window | The animal, its lights, its cloud and its snow, drawn by the plug-in's own code on a thread of its own | See below |
| 12 presets, a manual section, a robot step | | Group 115. The robot's Pallium step, in Ink and Paper, runs on this pull request |

**64-bit throughout.** The sound is rendered in 64-bit from input to output, the transforms and the lights' oscillators too. It is delayed by 24 ms at 48 kHz, which the app makes up for.

**The animal.** Dark red skin with colour cells of every size. Eight arms joined by a web, each with two rows of soft spines, small suckers on its outer half and a light at its tip, as a real one has. Two round fins, two large lights beside them, and two threads, one of them carrying its ball. Its eyes are larger than life. Every surface comes from formulas, with no photograph, scan or model of anyone's. Its anatomy follows the Tree of Life Web Project's page on Vampyroteuthidae, and its feeding Hoving and Robison (Proceedings of the Royal Society B, 2012).

**A shared stage.** The drawing thread, the quick and fine pictures, the parts under the hand, the lines from the controls to the body and the animal's own lights are now one piece of code (`src/fx/CreatureStage.h`, `CreaturePainter.h`), for the animals that follow.

## How it was tested

On the Linux test bench, before this pull request:
- Group 277: 42 checks, all pass. It holds the picture to the same bytes each time, every part under the pointer, one gesture for each drag, each arm's light to its own range of pitch, and words that read at 6.5 to 1 or better in all 8 colour schemes.
- Groups 115 (presets), 199 (every control of every effect moved while playing) and 224 (reset): all pass. The manual's own check: 0 faults.
- The memory and undefined-behaviour checkers over the whole group: no report. The sound engine alone, 120 runs of random settings, block sizes, rates and channels under them: no report; 300 more without them: every sample finite. The thread checker over the window: nothing in its own code; five reports inside the toolkit's own thread shutdown, which its other threads give too.
- Cost of the sound (stereo, 48 kHz, one core of the test bench): 0.1 % with everything at 0, 0.8 % turned, 3.5 % with 109 lights, 6.8 % with every part on. At 192 kHz with every part on, 27 %.
- Cost of the picture: about a second for the finished one after the window opens. A round of its slow beat is drawn once and then kept, and the lights never cause it to be drawn again.

**Not tested yet:** the Mac build and the robots' steps, which run on this pull request. Nobody has listened to Pallium on the studio's speakers. At 192 kHz with every part on and blocks of 64 samples, the slowest block on the test bench took 0.35 ms of the 0.33 ms it has; the studio's Mac is faster, but that is not measured.

## Fixed on the way

- Notes left glowing for a long time added up to far more than the music's own level. They now stay under its loudest.
- Dense music came out 10 to 19 dB too quiet when turned all the way. Its loudness is now measured at the output and made up.

Both were found while the presets were measured, before they reached a build.

## Deferred

- The other animals of the series: the colossal squid (a sub bass), the cuttlefish, the nautilus and the octopus.
- A search of the Canadian Trademarks Database for the name. No audio product called Pallium was found on the plug-in market (`docs/TRADEMARKS.md`).
- The manual's own pictures of the windows: they come from the next edition's run of the app.

## Dependencies

None added. The project's licence and its non-commercial status are unchanged. No vendor licence, SDK or approval is needed.
